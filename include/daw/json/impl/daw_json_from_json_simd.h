// Copyright (c) Darrell Wright
// Distributed under the Boost Software License, Version 1.0.
#pragma once

#include "daw/json/impl/daw_json_arrow_proxy.h"
#include "daw/json/impl/daw_json_assert.h"
#include "daw/json/impl/daw_json_lexer_cursor.h"
#include "daw/json/impl/daw_json_parse_policy.h"
#include "daw/json/impl/daw_json_parse_value.h"
#include "daw/json/impl/daw_json_simd_digits.h"

#include <daw/daw_assume.h>
#include <daw/daw_attributes.h>
#include <daw/daw_construct_at.h>
#include <daw/daw_span.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>

#if defined( DAW_HAS_SIMD )
namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details::simd_parse {
			using index_type = std::uint32_t;

/// The structural index entries from_json_simd keeps at a time.  They are on
/// the stack, 4 bytes each
#if not defined( DAW_JSON_SIMD_INDEX_CAPACITY )
#define DAW_JSON_SIMD_INDEX_CAPACITY 4096
#endif

			template<typename ParseState>
			inline constexpr bool policy_supports_simd_v =
			  std::is_same_v<typename ParseState::CommentPolicy,
				               NoCommentSkippingPolicy> and
			  not ParseState::has_allocator;

			template<typename State>
			[[noreturn]] DAW_ATTRIB_NOINLINE inline void
			index_error( char const *position, char const *last,
			             ErrorReason reason ) {
				using error_state = typename State::without_string_mutation_type;
				daw_json_error( true, reason, error_state( position, last ) );
			}

			/// The entries in an index window, which is part of the reader
			inline constexpr std::size_t index_window_capacity =
			  DAW_JSON_SIMD_INDEX_CAPACITY;
			static_assert( index_window_capacity >= 256U );

			/// The most entries that can be ensured at once
			inline constexpr std::size_t max_ensured_entries =
			  index_window_capacity / 4U;

			/// The entries ensured before an element of a container is read.  The
			/// grammar between two values, a comma, name, and colon, the next
			/// value's first entry, and the entry that bounds it all fit
			inline constexpr index_type entry_headroom = 8;

			// A forward cursor over a minified structural view of the document.
			// Strings occupy one entry at their opening quote; all other entries are
			// structural characters or scalar starts. A scalar ends before the next
			// entry. Scalar validation stays lazy.
			//
			// Only a window of the entries is kept, filled from the document as they
			// are consumed, so the memory used does not depend on the document's
			// size.  Positions count entries from the start of the document and stay
			// valid over a refill.  Filling only happens in ensure_filled, which the
			// containers call between their elements, so reading an entry never
			// checks for it.  A value can be read when its first entry and the one
			// after it are in the window.
			//
			// A consumer owns the grammar for its mapped type and leaves position at
			// the first event after its value.  The document is the policy's
			// iterator, so a policy allowing string mutation can decode in-situ
			// strings in place.  A string is only decoded once the entry after it is
			// in the window, and a decoded string never grows, so bytes that are not
			// yet indexed are never changed
			//
			// A value behind the window is indexed again from its first byte when it
			// is read, see seek_value.  Nothing is allocated
			template<typename ParseState>
			struct reader {
				using iterator = typename ParseState::iterator;

				struct byte_bounds {
					iterator first;
					iterator last;
				};

				iterator document;
				// The address entry 0 would have.  The window may start after it, so
				// it is not a pointer
				std::uintptr_t entries = 0;
				// One past the last entry in the window
				index_type size = 0;
				index_type position = 0;
				iterator last;
				bool source_is_zero_terminated = false;
				// Everything before m_limit is indexed
				bool finished = false;

			private:
				static constexpr index_type no_keep = daw::max_value<index_type>;

				// The first entry a class will come back to.  Refills keep it while
				// that takes at most half of the window, afterwards it is indexed
				// again when it is read
				index_type m_keep = no_keep;
				// The first entry in the window
				index_type m_window_first = 0;
				// Bytes of the document indexed so far
				index_type m_indexed = 0;
				// Where indexing stops, the end of the document or of the value that
				// is indexed again
				index_type m_limit;
				lexer_cursor::chunk_carry m_carry{ };
				// Only [0, size - m_window_first] is read, so it is not initialized
				index_type m_window[index_window_capacity +
				                    lexer_cursor::structural_index_padding];

				/// Move the entries still needed to the front and index more, until
				/// need are in the window from position or m_limit is reached
				DAW_ATTRIB_NOINLINE void refill( index_type need ) {
					auto keep = position;
					if( m_keep < position ) {
						if( m_keep >= m_window_first and
						    size - m_keep <= index_window_capacity / 2U ) {
							keep = m_keep;
						} else {
							m_keep = no_keep;
						}
					}
					auto const consumed = static_cast<std::size_t>( position - keep );
					auto count = static_cast<std::size_t>( size - keep );
					if( count != 0U ) {
						std::memmove( m_window,
						              m_window + ( keep - m_window_first ),
						              count * sizeof( index_type ) );
					}
					auto const filled = lexer_cursor::fill_structural_index(
					  document,
					  m_indexed,
					  m_limit,
					  m_carry,
					  m_window,
					  static_cast<index_type>( count ),
					  static_cast<index_type>( consumed + need ),
					  static_cast<index_type>( index_window_capacity ) );
					count = filled.size;
					m_indexed = static_cast<index_type>( filled.indexed );
					m_window_first = keep;
					size = static_cast<index_type>( keep + count );
					entries = reinterpret_cast<std::uintptr_t>( &m_window[0] ) -
					          std::uintptr_t{ keep } * sizeof( index_type );
					if( m_indexed == m_limit ) {
						finished = true;
						// The entry after the last is the end of the indexed bytes
						m_window[count] = m_limit;
						if( DAW_UNLIKELY( m_carry.in_string != 0 ) ) {
							DAW_UNLIKELY_BRANCH
							index_error<ParseState>(
							  document, last, ErrorReason::UnexpectedEndOfData );
						}
					}
				}

				/// Index from the entry at token again, which starts at byte first
				DAW_ATTRIB_NOINLINE void reindex( index_type token, index_type first,
				                                  index_type limit ) {
					position = token;
					size = token;
					m_window_first = token;
					m_keep = no_keep;
					m_indexed = first;
					m_limit = limit;
					// No entry starts in a string, escape or other token
					m_carry = { };
					finished = false;
					refill( entry_headroom );
				}

			public:
				explicit inline reader( iterator doc, std::size_t doc_size,
				                        bool is_zero_terminated )
				  : document( doc )
				  , last( doc + static_cast<std::ptrdiff_t>( doc_size ) )
				  , source_is_zero_terminated( is_zero_terminated )
				  , m_limit( static_cast<index_type>( doc_size ) ) {

					if( DAW_UNLIKELY( doc_size > daw::max_value<index_type> ) ) {
						DAW_UNLIKELY_BRANCH
						index_error<ParseState>( doc, last, ErrorReason::DocumentTooLarge );
					}
					refill( entry_headroom );
					if( DAW_UNLIKELY( size == 0 ) ) {
						DAW_UNLIKELY_BRANCH
						index_error<ParseState>(
						  doc, last, ErrorReason::EmptyJSONDocument );
					}
				}

				reader( reader const & ) = delete;
				reader &operator=( reader const & ) = delete;

				/// Have need entries from position in the window, or all there are
				DAW_ATTRIB_INLINE void ensure_filled( index_type need ) {
					if( DAW_UNLIKELY( size - position < need ) and not finished ) {
						DAW_UNLIKELY_BRANCH
						refill( need );
					}
				}

				/// Try to keep the entries from position until release.  Returns false
				/// when an enclosing value already does
				[[nodiscard]] DAW_ATTRIB_INLINE bool keep( ) noexcept {
					if( m_keep != no_keep ) {
						return false;
					}
					m_keep = position;
					return true;
				}

				DAW_ATTRIB_INLINE void release( ) noexcept {
					m_keep = no_keep;
				}

				/// What operator[] needs, valid until the next fill
				struct window_view {
					iterator document;
					std::uintptr_t entries;

					[[nodiscard]] DAW_ATTRIB_INLINE iterator
					operator[]( index_type token ) const noexcept {
						return document +
						       *reinterpret_cast<index_type const *>(
						         entries + std::uintptr_t{ token } * sizeof( index_type ) );
					}
				};

				[[nodiscard]] DAW_ATTRIB_INLINE window_view window( ) const noexcept {
					return { document, entries };
				}

				/// The byte the entry at token starts at
				[[nodiscard]] DAW_ATTRIB_INLINE index_type
				offset( index_type token ) const noexcept {
					return static_cast<index_type>( ( *this )[token] - document );
				}

				/// Where indexing stops
				[[nodiscard]] DAW_ATTRIB_INLINE index_type limit( ) const noexcept {
					return m_limit;
				}

				/// Move back to a value that was skipped.  Its first entry is token,
				/// at byte first, and the entry after it is at byte after.  Only its
				/// bytes are indexed again, the ones after it may be strings that were
				/// decoded in place
				DAW_ATTRIB_INLINE void seek_value( index_type token, index_type first,
				                                   index_type after ) {
					if( DAW_LIKELY( token >= m_window_first and token < size ) ) {
						position = token;
						return;
					}
					reindex( token, first, after < m_limit ? after + 1U : after );
				}

				/// Move to the entry at token, which starts at byte first, with
				/// indexing stopping at until
				DAW_ATTRIB_INLINE void resume( index_type token, index_type first,
				                               index_type until ) {
					if( DAW_LIKELY( token >= m_window_first and token < size and
					                m_limit == until ) ) {
						position = token;
						return;
					}
					reindex( token, first, until );
				}

				[[nodiscard]] DAW_ATTRIB_INLINE iterator
				operator[]( index_type token ) const noexcept {
					daw_dbg_ensure( token >= m_window_first and
					                ( token < size or ( finished and token == size ) ) );
					auto const result = document + *reinterpret_cast<index_type const *>(
					                                 entries + std::uintptr_t{ token } *
					                                             sizeof( index_type ) );
					// peek uses nullptr for the end, so without this it is tested for
					DAW_ASSUME( result != nullptr );
					return result;
				}

				/// A token's first byte and the first byte of the entry after it
				[[nodiscard]] DAW_ATTRIB_INLINE byte_bounds
				bounds( index_type token ) const noexcept {
					return { ( *this )[token],
					         ( *this )[static_cast<index_type>( token + 1 )] };
				}

				[[nodiscard]] static inline ParseState state_at( iterator f,
				                                                 iterator l ) {
					return ParseState( f, l );
				}

				[[nodiscard]] DAW_ATTRIB_INLINE iterator peek( ) const noexcept {
					daw_dbg_ensure( position < size or finished );
					return position < size ? ( *this )[position] : nullptr;
				}

				[[nodiscard]] DAW_ATTRIB_INLINE iterator end( ) const noexcept {
					return last;
				}

				DAW_ATTRIB_INLINE void pop( ) noexcept {
					++position;
				}
			};

			/// Errors only report a position, so they are given without mutation
			template<typename ParseState>
			[[nodiscard]] inline auto error_state_at( reader<ParseState> const &r,
			                                          char const *position ) {
				using error_state = typename ParseState::without_string_mutation_type;
				return error_state( position == nullptr ? r.end( ) : position,
				                    r.end( ) );
			}

			template<typename ParseState>
			[[noreturn]] DAW_ATTRIB_NOINLINE inline void
			error_at( reader<ParseState> const &r, char const *position,
			          ErrorReason reason ) {
				daw_json_error( true, reason, error_state_at( r, position ) );
			}

			template<typename ParseState>
			[[noreturn]] DAW_ATTRIB_NOINLINE inline void
			missing_member_at( reader<ParseState> const &r, char const *position,
			                   daw::string_view name ) {
				daw_json_error( true,
				                missing_member( std::string_view( std::data( name ),
				                                                  std::size( name ) ) ),
				                error_state_at( r, position ) );
			}

			/// The members of a json_member_list mapping
			template<typename T>
			struct member_list_of {
				static constexpr bool value = false;
			};

			template<typename... Members>
			struct member_list_of<json_member_list<Members...>> {
				static constexpr bool value = true;
				static constexpr std::size_t size = sizeof...( Members );

				template<std::size_t N>
				using member = daw::traits::nth_element<N, Members...>;
			};

			template<typename JsonMember, typename = void>
			struct class_members {
				static constexpr bool value = false;
			};

			template<typename JsonMember>
			struct DAW_ATTRIB_HIDDEN
			  class_members<JsonMember,
				              std::void_t<typename JsonMember::wrapped_type,
				                          json_class_member_list_t<JsonMember>>>
			  : member_list_of<json_class_member_list_t<JsonMember>> {};

			/// A class whose json_data_contract is a json_type_alias, it parses as
			/// the member it aliases and is constructed from that result.
			template<typename JsonMember, typename = void>
			inline constexpr bool is_type_alias_class_v = false;

			template<typename JsonMember>
			inline constexpr bool is_type_alias_class_v<
			  JsonMember, std::void_t<json_data_contract_trait_t<
			                typename JsonMember::wrapped_type>>> =
			  is_a_json_map_alias_v<
			    json_data_contract_trait_t<typename JsonMember::wrapped_type>>;

			template<typename JsonMember>
			using aliased_member_t = typename json_data_contract_trait_t<
			  typename JsonMember::wrapped_type>::json_member;

			template<typename Members, std::size_t... Is>
			[[nodiscard]] inline constexpr bool
			walkable_members( std::index_sequence<Is...> ) {
				return (
				  not has_class_dependent_v<typename Members::template member<Is>> and
				  ... );
			}

			/// Independent json_member_list mappings can be consumed in input order.
			template<typename JsonMember>
			[[nodiscard]] DAW_CONSTEVAL bool is_walkable_class( ) {
				if constexpr( not is_json_class_mapping_v<JsonMember> ) {
					return false;
				} else if constexpr( not class_members<JsonMember>::value ) {
					return false;
				} else if constexpr( is_deduced_empty_class_v<JsonMember> ) {
					return false;
				} else {
					using members = class_members<JsonMember>;
					return walkable_members<members>(
					  std::make_index_sequence<members::size>{ } );
				}
			}

			// Name has fixed length at each instantiation, allowing the compiler
			// to lower short names to byte/word comparisons.
			template<typename Member>
			[[nodiscard]] inline bool matches_member( daw::string_view name ) {
				constexpr auto size = std::size( Member::name );
				return name.size( ) == size and
				       std::memcmp( name.data( ), std::data( Member::name ), size ) ==
				         0;
			}

			template<typename Members, std::size_t... Is>
			[[nodiscard]] constexpr std::size_t
			find_member_index( daw::string_view name, std::index_sequence<Is...> ) {
				std::size_t result = sizeof...( Is );
				(void)( ( matches_member<typename Members::template member<Is>>( name )
				            ? ( static_cast<void>( result = Is ), true )
										: false ) or
				        ... );
				return result;
			}

			template<typename List>
			struct tuple_list_of {
				static constexpr bool value = false;
			};

			template<typename... Members>
			struct tuple_list_of<json_tuple_member_list<Members...>> {
				static constexpr bool value = true;
				using types = std::tuple<json_deduced_type<Members>...>;
			};

			template<typename Member, JsonParseTypes Type = Member::expected_type,
			         typename = void>
			struct tuple_members {
				static constexpr bool value = false;
			};

			template<typename Member>
			struct tuple_members<Member, JsonParseTypes::Tuple> {
				static constexpr bool value = true;
				using types = typename Member::sub_member_list;
			};

			template<typename Member>
			struct DAW_ATTRIB_HIDDEN tuple_members<
			  Member, JsonParseTypes::Class,
			  std::void_t<json_data_contract_trait_t<typename Member::wrapped_type>>>
			  : tuple_list_of<
			      json_data_contract_trait_t<typename Member::wrapped_type>> {};

#if defined( DAW_JSON_BUGFIX_MSVC_EVAL_ORDER_002 )
			// MSVC does not always evaluate a braced list in order, so tuples keep
			// their members in slots and positions are left to the scalar parser
			template<typename Members, std::size_t... Is>
			DAW_CONSTEVAL bool independent_tuple( std::index_sequence<Is...> ) {
				return (
				  ( not is_an_ordered_member_v<std::tuple_element_t<Is, Members>> and
					  not has_class_dependent_v<std::tuple_element_t<Is, Members>> ) and
				  ... );
			}
#else
			template<typename Members, std::size_t I>
			DAW_CONSTEVAL std::size_t tuple_position( );

			/// The array position just after the tuple member before I
			template<typename Members, std::size_t I>
			DAW_CONSTEVAL std::size_t tuple_start( ) {
				if constexpr( I == 0 ) {
					return 0;
				} else {
					return tuple_position<Members, I - 1>( ) + 1;
				}
			}

			/// The array position of the tuple member at I.  A json_tuple_member
			/// gives its own, the others follow the member before them
			template<typename Members, std::size_t I>
			DAW_CONSTEVAL std::size_t tuple_position( ) {
				using member = std::tuple_element_t<I, Members>;
				if constexpr( is_an_ordered_member_v<member> ) {
					return member::member_index;
				} else {
					return tuple_start<Members, I>( );
				}
			}

			/// The members are read in order, so their positions must increase
			template<typename Members, std::size_t... Is>
			DAW_CONSTEVAL bool independent_tuple( std::index_sequence<Is...> ) {
				return (
				  ( not has_class_dependent_v<
				      ordered_member_subtype_t<std::tuple_element_t<Is, Members>>> and
					  tuple_position<Members, Is>( ) >= tuple_start<Members, Is>( ) ) and
				  ... );
			}
#endif

			template<typename Member>
			DAW_CONSTEVAL bool is_walkable_tuple( ) {
				if constexpr( not tuple_members<Member>::value ) {
					return false;
				} else {
					using members = typename tuple_members<Member>::types;
					return independent_tuple<members>(
					  std::make_index_sequence<std::tuple_size_v<members>>{ } );
				}
			}

			/// Ensured is whether opening_entries are already in the window
			template<typename JsonMember, bool Ensured = false, typename ParseState>
			inline json_result_t<JsonMember> consume_value( reader<ParseState> &r );

			template<typename T>
			struct raw_value_slot {
				alignas( T ) std::byte storage[sizeof( T )];

				[[nodiscard]] T *get( ) noexcept {
					return std::launder( reinterpret_cast<T *>( storage ) );
				}
			};

			template<typename... Ts>
			class value_slots {
				static constexpr std::size_t count = sizeof...( Ts );
				std::tuple<raw_value_slot<Ts>...> m_slots;
				std::array<std::uint64_t, ( count + 63U ) / 64U> m_built{ };

				template<std::size_t I>
				using value_t = std::tuple_element_t<I, std::tuple<Ts...>>;

				template<std::size_t... Is>
				void destroy_all( std::index_sequence<Is...> ) noexcept {
					( ( built<Is>( )
					      ? ( std::destroy_at( std::get<Is>( m_slots ).get( ) ), void( ) )
								: void( ) ),
					  ... );
				}

			public:
				value_slots( ) = default;
				value_slots( value_slots const & ) = delete;
				value_slots &operator=( value_slots const & ) = delete;

				~value_slots( ) {
					destroy_all( std::index_sequence_for<Ts...>{ } );
				}

				template<std::size_t I>
				[[nodiscard]] bool built( ) const noexcept {
					return built( I );
				}

				[[nodiscard]] bool built( std::size_t index ) const noexcept {
					return ( m_built[index / 64U] &
					         ( std::uint64_t{ 1 } << ( index % 64U ) ) ) != 0;
				}

				template<std::size_t I, typename U>
				void emplace( U &&value ) {
					auto const bit = std::uint64_t{ 1 } << ( I % 64U );
					auto &word = m_built[I / 64U];
					if( ( word & bit ) != 0 ) {
						std::destroy_at( std::get<I>( m_slots ).get( ) );
						word &= ~bit;
					}
					daw::construct_at<value_t<I>>( std::get<I>( m_slots ).get( ),
					                               DAW_FWD( value ) );
					word |= bit;
				}

				template<std::size_t I>
				[[nodiscard]] value_t<I> &&take( ) noexcept {
					return std::move( *std::get<I>( m_slots ).get( ) );
				}
			};

#if defined( DAW_JSON_BUGFIX_MSVC_EVAL_ORDER_002 )
			template<typename Members, std::size_t... Is>
			auto make_tuple_slots( std::index_sequence<Is...> )
			  -> value_slots<json_result_t<std::tuple_element_t<Is, Members>>...>;
#endif

			template<typename JsonMember>
			DAW_CONSTEVAL bool forward_supported( );

			template<typename T>
			inline constexpr bool is_storable_result_v =
			  std::is_object_v<T> and std::is_move_constructible_v<T> and
			  std::is_destructible_v<T>;

			/// Members that read another member of their class or tuple, so only
			/// the scalar parser, given the whole class, can parse them
			template<typename JsonMember, typename = void>
			inline constexpr bool needs_parent_v =
			  JsonMember::expected_type == JsonParseTypes::VariantTagged or
			  JsonMember::expected_type == JsonParseTypes::SizedArray;

			template<typename JsonMember>
			inline constexpr bool needs_parent_v<
			  JsonMember, std::void_t<json_nullable_member_type_t<JsonMember>>> =
			  needs_parent_v<json_nullable_member_type_t<JsonMember>>;

			template<typename Member>
			inline constexpr bool walkable_member_v =
			  is_storable_result_v<json_result_t<Member>> and
			  not needs_parent_v<Member>;

			template<typename Members, std::size_t... Is>
			DAW_CONSTEVAL bool forward_class_members( std::index_sequence<Is...> ) {
				return ( walkable_member_v<
				           without_name<typename Members::template member<Is>>> and
				         ... );
			}

			template<typename Members, std::size_t... Is>
			DAW_CONSTEVAL bool forward_tuple_members( std::index_sequence<Is...> ) {
				return (
				  walkable_member_v<
				    ordered_member_subtype_t<std::tuple_element_t<Is, Members>>> and
				  ... );
			}

			template<typename JsonMember>
			using variant_alternatives_t =
			  typename JsonMember::json_elements::element_map_t;

			/// Whether this value is walked from the index.  Its members and
			/// elements are checked when they are consumed, so a value that is not
			/// is parsed by the scalar parser within its bounds.  See consume_scalar
			template<typename JsonMember>
			DAW_CONSTEVAL bool forward_supported( ) {
				constexpr auto type = JsonMember::expected_type;
				if constexpr( not is_storable_result_v<json_result_t<JsonMember>> ) {
					return false;
				} else if constexpr( type == JsonParseTypes::Null ) {
					return is_storable_result_v<
					  json_result_t<typename JsonMember::member_type>>;
				} else if constexpr( is_walkable_tuple<JsonMember>( ) ) {
					using members = typename tuple_members<JsonMember>::types;
					return forward_tuple_members<members>(
					  std::make_index_sequence<std::tuple_size_v<members>>{ } );
				} else if constexpr( is_json_class_mapping_v<JsonMember> ) {
					if constexpr( is_type_alias_class_v<JsonMember> ) {
						return is_storable_result_v<
						  json_result_t<aliased_member_t<JsonMember>>>;
					} else if constexpr( not is_walkable_class<JsonMember>( ) ) {
						return false;
					} else {
						using members = class_members<JsonMember>;
						return forward_class_members<members>(
						  std::make_index_sequence<members::size>{ } );
					}
				} else if constexpr( type == JsonParseTypes::Custom ) {
					// A JsonCustomTypes::Any value may be a class or array
					return JsonMember::custom_json_type != options::JsonCustomTypes::Any;
				} else {
					return type == JsonParseTypes::Real or
					       type == JsonParseTypes::Signed or
					       type == JsonParseTypes::Unsigned or
					       type == JsonParseTypes::Bool or
					       type == JsonParseTypes::StringRaw or
					       type == JsonParseTypes::StringEscaped or
					       type == JsonParseTypes::StringInsitu or
					       type == JsonParseTypes::Date or
					       type == JsonParseTypes::Array or
					       type == JsonParseTypes::KeyValue or
					       type == JsonParseTypes::KeyValueArray or
					       type == JsonParseTypes::Variant or
					       type == JsonParseTypes::Unknown;
				}
			}

			/// Whether reading this value always consumes exactly one entry
			template<typename JsonMember>
			DAW_CONSTEVAL bool is_single_entry( ) {
				constexpr auto type = JsonMember::expected_type;
				if constexpr( not forward_supported<JsonMember>( ) ) {
					return false;
				} else if constexpr( type == JsonParseTypes::Null ) {
					return is_single_entry<typename JsonMember::member_type>( );
				} else {
					return type == JsonParseTypes::Real or
					       type == JsonParseTypes::Signed or
					       type == JsonParseTypes::Unsigned or
					       type == JsonParseTypes::Bool or
					       type == JsonParseTypes::StringRaw or
					       type == JsonParseTypes::StringEscaped or
					       type == JsonParseTypes::StringInsitu or
					       type == JsonParseTypes::Date or type == JsonParseTypes::Custom;
				}
			}

			template<typename State>
			DAW_ATTRIB_INLINE daw::string_view
			consume_member_name( reader<State> &r ) {
				auto const first = r.peek( );
				daw_json_ensure_at( first != nullptr and *first == '"' and
				                      r.position + 1 < r.size and
				                      *r[r.position + 1] == ':',
				                    ErrorReason::MissingMemberNameOrEndOfClass,
				                    r,
				                    first );
				auto const colon = r[r.position + 1];
				auto last = colon;
				while( last > first and
				       static_cast<unsigned char>( last[-1] ) - 1U < 0x20U ) {
					--last;
				}
				daw_json_ensure_at( last > first + 1 and last[-1] == '"',
				                    ErrorReason::InvalidMemberName,
				                    r,
				                    first );
				r.position = static_cast<index_type>( r.position + 2 );
				return daw::string_view( first + 1,
				                         static_cast<std::size_t>( last - first - 2 ) );
			}

			/// With options::StrictSkipChecks::yes, check the spelling of the
			/// skipped number or literal entry token, as the scalar checked skips do
			/// with skip_scalar_token_checked.  The entry after it bounds it, only
			/// whitespace is between them.  A string is not checked
			template<typename State>
			DAW_ATTRIB_INLINE void check_skipped_scalar( reader<State> const &r,
			                                             index_type token ) {
				auto const bounds = r.bounds( token );
				if( *bounds.first == '"' ) {
					return;
				}
				// The entry after the last one is the end of the document
				(void)parse_policy_details::skip_scalar_token_checked(
				  bounds.first, bounds.last, error_state_at( r, bounds.first ) );
			}

			/// Skip a value.  By default, like simdjson's On-Demand, a class or
			/// array only has its depth counted: { and [ add one, } and ] take one
			/// away.  With options::StrictSkipChecks::yes the bracket kinds, member
			/// names, colons and commas are checked too, nesting at most
			/// DAW_JSON_STRICT_SKIP_MAX_DEPTH deep, and so is the spelling of the
			/// numbers and literals.  A string is one entry and its spelling is not
			/// checked.  Both are loops, so deep input cannot exhaust the stack.
			/// CheckGrammar is false when the value is checked after, so only its
			/// depth is counted.  entry_headroom entries are ensured after it
			template<bool CheckGrammar = true, typename State>
			inline void skip_indexed_value( reader<State> &r ) {
				auto event = r.peek( );
				daw_json_ensure_at( event != nullptr and *event != ',' and
				                      *event != ':' and *event != '}' and *event != ']',
				                    ErrorReason::InvalidStartOfValue,
				                    r,
				                    event );
				r.pop( );
				if( *event != '{' and *event != '[' ) {
					if constexpr( CheckGrammar and State::strict_skip_checks ) {
						check_skipped_scalar( r,
						                      static_cast<index_type>( r.position - 1U ) );
					}
					r.ensure_filled( entry_headroom );
					return;
				}
				if constexpr( not( CheckGrammar and State::strict_skip_checks ) ) {
					auto depth = std::size_t{ 1 };
					do {
						if( DAW_UNLIKELY( r.position == r.size ) ) {
							DAW_UNLIKELY_BRANCH
							r.ensure_filled( entry_headroom );
							daw_json_ensure_at( r.position != r.size,
							                    ErrorReason::UnexpectedEndOfData,
							                    r,
							                    nullptr );
						}
						// Nothing is filled while in the window, so its state can stay in
						// registers
						auto const window = r.window( );
						auto position = r.position;
						auto const size = r.size;
						// 0 for { and [, 2 for } and ].  Nothing gives 1, no entry starts
						// with a char that would
						auto const bracket_at = [window]( index_type token ) {
							return static_cast<unsigned char>(
							  ( static_cast<unsigned char>( *window[token] ) & 0xDFU ) -
							  0x5BU );
						};
						do {
							// Finding the next bracket on its own keeps the depth from
							// being a dependency of every entry
							auto bracket = bracket_at( position );
							++position;
							while( bracket > 2U and position != size ) {
								bracket = bracket_at( position );
								++position;
							}
							if( bracket <= 2U ) {
								depth += std::size_t{ 1 } - bracket;
							}
						} while( depth != 0U and position != size );
						r.position = position;
					} while( depth != 0U );
					r.ensure_filled( entry_headroom );
				} else {
					auto brackets = strict_skip_brackets{ };
					(void)brackets.push( *event == '{' );
					// After an opening bracket or a comma, where the close may come
					auto item_start = true;
					for( ;; ) {
						r.ensure_filled( entry_headroom );
						event = r.peek( );
						auto const in_class = brackets.in_class( );
						if( event != nullptr and *event == ( in_class ? '}' : ']' ) ) {
							r.pop( );
							if( brackets.pop( ) ) {
								r.ensure_filled( entry_headroom );
								return;
							}
							item_start = false;
							continue;
						}
						if( not item_start ) {
							daw_json_ensure_at( event != nullptr and *event == ',',
							                    ErrorReason::InvalidEndOfValue,
							                    r,
							                    event );
							r.pop( );
							item_start = true;
							continue;
						}
						if( in_class ) {
							(void)consume_member_name( r );
							event = r.peek( );
						}
						daw_json_ensure_at( event != nullptr and *event != ',' and
						                      *event != ':' and *event != '}' and
						                      *event != ']',
						                    ErrorReason::InvalidStartOfValue,
						                    r,
						                    event );
						r.pop( );
						item_start = *event == '{' or *event == '[';
						if( not item_start ) {
							check_skipped_scalar(
							  r, static_cast<index_type>( r.position - 1U ) );
						}
						if( item_start and
						    DAW_UNLIKELY( not brackets.push( *event == '{' ) ) ) {
							DAW_UNLIKELY_BRANCH
							error_at( r, event, ErrorReason::MaxDepthExceeded );
						}
					}
				}
			}

			template<typename Members, std::size_t... Is>
			inline std::size_t find_forward_member( daw::string_view name,
			                                        std::size_t expected,
			                                        std::index_sequence<Is...> ) {
				std::size_t found = Members::size;
				(void)( ( expected == Is and
				              matches_member<typename Members::template member<Is>>(
				                name )
				            ? ( static_cast<void>( found = Is ), true )
										: false ) or
				        ... );
				if( found == Members::size ) {
					found =
					  find_member_index<Members>( name, std::index_sequence<Is...>{ } );
				}
				return found;
			}

			/// The size of the longest mapped name.  A decoded member name longer
			/// than this cannot be any of them
			template<typename Members, std::size_t... Is>
			[[nodiscard]] DAW_CONSTEVAL std::size_t
			longest_member_name( std::index_sequence<Is...> ) {
				std::size_t result = 0;
				(void)( ( result =
				            std::size( Members::template member<Is>::name ) > result
				              ? std::size( Members::template member<Is>::name )
				              : result ),
				        ... );
				return result;
			}

			/// The member whose name has escapes in the input.  The mapped names
			/// are decoded text, so the name is decoded before it is compared, into
			/// a buffer the size of the longest mapped name
			template<typename Members, typename State, std::size_t... Is>
			[[nodiscard]] DAW_ATTRIB_NOINLINE std::size_t find_escaped_forward_member(
			  reader<State> const &r, char const *name_event, daw::string_view raw,
			  std::size_t expected, std::index_sequence<Is...> indices ) {
				auto buffer =
				  json_details::name::name_buffer<longest_member_name<Members>(
				    indices )>{ };
				if( not json_details::name::decode_name(
				      raw, buffer, error_state_at( r, name_event ) ) ) {
					// Longer than any mapped name
					return Members::size;
				}
				return find_forward_member<Members>(
				  buffer.view( ), expected, indices );
			}

			/// The member named raw, decoding it first when names can have escapes
			/// and it has one
			template<typename Members, typename State, std::size_t... Is>
			[[nodiscard]] DAW_ATTRIB_INLINE std::size_t
			find_named_member( reader<State> const &r, char const *name_event,
			                   daw::string_view raw, std::size_t expected,
			                   std::index_sequence<Is...> indices ) {
				if constexpr( State::allow_escaped_names ) {
					for( char const c : raw ) {
						if( c == '\\' ) {
							return find_escaped_forward_member<Members>(
							  r, name_event, raw, expected, indices );
						}
					}
				}
				return find_forward_member<Members>( raw, expected, indices );
			}

			/// Where the members of a class are.  Values are read in constructor
			/// order; a member found before its turn has its value's position
			/// recorded and is skipped, then read when its turn comes
			template<std::size_t N, bool Exact>
			struct class_locations {
				static constexpr bool exact = Exact;
				char const *opening;
				// 0 is never a value's position, as the { comes first
				std::array<index_type, N> value_at{ };
				// Just after the last value scanned past, or the {
				index_type frontier = 0;
				bool reader_at_frontier = true;
				bool first = true;
				bool closed = false;
				// This class had the reader keep its recorded values
				bool keeping = false;
				// The bytes that the recorded values and the entries after them start
				// at, for when they are no longer in the window.  Only set for the
				// values that were skipped
				std::array<index_type, N> value_first;
				std::array<index_type, N> value_after;
				// As above for the frontier, and where indexing stopped there
				index_type frontier_first;
				index_type frontier_limit;

				// Not an aggregate, that would zero the arrays above
				DAW_ATTRIB_INLINE explicit class_locations(
				  char const *class_opening ) noexcept
				  : opening( class_opening ) {}
			};

			/// Whether the entries of all the members can be ensured at once.  When
			/// they cannot they are ensured before each member
			template<typename Members>
			inline constexpr bool class_is_batched =
			  4U * Members::size + entry_headroom <= max_ensured_entries;

			/// The entries ensured before member I is looked for, so that the rest
			/// can be read without checking again while each is the next one in the
			/// input and a single entry: a comma, name, colon and value
			template<typename Members, std::size_t I>
			inline constexpr index_type class_entries =
			  static_cast<index_type>(
			    4U * ( class_is_batched<Members> ? Members::size - I : 1U ) ) +
			  entry_headroom;

			template<typename Members, std::size_t I>
			DAW_CONSTEVAL bool member_is_single_entry( ) {
				return is_single_entry<
				  without_name<typename Members::template member<I>>>( );
			}

			/// Move to the next member name from the frontier, or close the class.
			/// Returns false when the class is closed
			template<typename State, typename Locations>
			DAW_ATTRIB_INLINE bool next_member( reader<State> &r, Locations &locs ) {
				auto event = r.peek( );
				if( locs.first ) {
					locs.first = false;
				} else {
					if( event != nullptr and *event == '}' ) {
						r.pop( );
						locs.closed = true;
						return false;
					}
					daw_json_ensure_at( event != nullptr and *event == ',',
					                    ErrorReason::InvalidEndOfValue,
					                    r,
					                    event );
					r.pop( );
					event = r.peek( );
				}
				if( event != nullptr and *event == '}' ) {
					r.pop( );
					locs.closed = true;
					return false;
				}
				return true;
			}

			/// Read member names from the frontier until member I is found,
			/// recording the others' values and skipping them.  Returns false when
			/// the class closes first
			template<typename Members, std::size_t I, bool Exact, typename State,
			         typename Locations, std::size_t... Is>
			DAW_ATTRIB_INLINE bool
			scan_to_member( reader<State> &r, Locations &locs,
			                std::index_sequence<Is...> indices ) {
				while( not locs.closed and next_member( r, locs ) ) {
					auto const name_event = r.peek( );
					auto const name = consume_member_name( r );
					auto const found =
					  find_named_member<Members>( r, name_event, name, I, indices );
					bool const known =
					  found < Members::size and locs.value_at[found] == 0;
					if constexpr( Exact ) {
						daw_json_ensure_at(
						  known, ErrorReason::UnknownMember, r, name_event );
					}
					if( known ) {
						locs.value_at[found] = r.position;
						if( found == I ) {
							r.ensure_filled( class_entries<Members, I> );
							return true;
						}
						if( not locs.keeping ) {
							locs.keeping = r.keep( );
						}
						locs.value_first[found] = r.offset( r.position );
						skip_indexed_value( r );
						locs.value_after[found] = r.offset( r.position );
					} else {
						skip_indexed_value( r );
					}
				}
				return false;
			}

			/// When the next member at the frontier is spelled exactly as Member,
			/// with only whitespace between its closing quote and the colon, move
			/// to its value.  Anything else is left to scan_to_member.  When names
			/// are decoded, a name with a char that has to be escaped is never in
			/// the input as written
			template<typename Member, typename State, typename Locations>
			DAW_ATTRIB_INLINE bool at_expected_member( reader<State> &r,
			                                           Locations &locs ) {
				constexpr auto size = std::size( Member::name );
				if constexpr( State::allow_escaped_names and
				              name_needs_escaping( daw::string_view(
				                std::data( Member::name ), size ) ) ) {
					(void)r;
					(void)locs;
					return false;
				} else {
					if( locs.closed ) {
						return false;
					}
					auto name = r.position;
					if( not locs.first ) {
						auto const comma = r.peek( );
						if( comma == nullptr or *comma != ',' ) {
							return false;
						}
						++name;
					}
					if( name + 1U >= r.size ) {
						return false;
					}
					auto const first = r[name];
					auto const colon = r[name + 1U];
					auto last = first + size + 2U;
					if( colon < last or *colon != ':' or *first != '"' or
					    first[size + 1U] != '"' or
					    std::memcmp( first + 1, std::data( Member::name ), size ) != 0 ) {
						return false;
					}
					for( ; last < colon; ++last ) {
						if( static_cast<unsigned char>( *last ) - 1U >= 0x20U ) {
							return false;
						}
					}
					locs.first = false;
					r.position = static_cast<index_type>( name + 2U );
					return true;
				}
			}

			/// Go back to the frontier after reading a recorded value
			template<typename State, typename Locations>
			DAW_ATTRIB_INLINE void resume_at_frontier( reader<State> &r,
			                                           Locations &locs ) {
				r.resume( locs.frontier, locs.frontier_first, locs.frontier_limit );
				locs.reader_at_frontier = true;
			}

			[[nodiscard]] constexpr bool is_string_type( JsonParseTypes type ) {
				return type == JsonParseTypes::StringRaw or
				       type == JsonParseTypes::StringEscaped or
				       type == JsonParseTypes::StringInsitu;
			}

#if defined( __aarch64__ )
			template<typename JsonMember>
			[[nodiscard]] DAW_CONSTEVAL bool is_whole_integer_member( );

			template<typename JsonMember, typename ParseState>
			DAW_ATTRIB_INLINE json_result_t<JsonMember>
			consume_string_value( reader<ParseState> const &r,
			                      typename ParseState::iterator first,
			                      typename ParseState::iterator last );

			template<typename JsonMember, typename ParseState>
			DAW_ATTRIB_INLINE json_result_t<JsonMember>
			consume_bool_value( reader<ParseState> const &r,
			                    typename ParseState::iterator first,
			                    typename ParseState::iterator last );

			template<bool IsSigned>
			[[nodiscard]] DAW_ATTRIB_INLINE bool
			try_whole_integer( char const *document, char const *first,
			                   char const *last, std::uint64_t &value ) noexcept;

			template<typename JsonMember, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_NOINLINE json_result_t<JsonMember>
			consume_bounded_integer( reader<ParseState> const &r, index_type token );

			/// A value a single step reads: a real number with the default literal
			/// option, without comments to skip, an integer that try_whole_integer
			/// parses, a string, a bool, or a nullable of one.  All are read as
			/// consume_value does
			template<typename Value, typename State>
			DAW_CONSTEVAL bool is_step_value( ) {
				if constexpr( not forward_supported<Value>( ) ) {
					return false;
				} else if constexpr( Value::expected_type == JsonParseTypes::Null ) {
					return is_step_value<typename Value::member_type, State>( );
				} else if constexpr( Value::expected_type == JsonParseTypes::Real ) {
					return Value::literal_as_string ==
					         options::LiteralAsStringOpt::Never and
					       std::is_same_v<typename State::CommentPolicy,
					                      NoCommentSkippingPolicy>;
				} else if constexpr( is_string_type( Value::expected_type ) or
				                     Value::expected_type == JsonParseTypes::Bool ) {
					return true;
				} else {
					return is_whole_integer_member<Value>( );
				}
			}

			template<typename Member, typename State>
			DAW_CONSTEVAL bool is_step_member( ) {
				return is_step_value<without_name<Member>, State>( );
			}

			/// When the next member at the frontier is Member, spelled exactly with
			/// its colon right after the closing quote, and the entry after its
			/// value is in the window, move past the value and return its first
			/// byte, with next the entry after it.  Otherwise nothing is changed
			/// and nullptr is returned, for at_expected_member and consume_value
			template<typename Member, typename State, typename Locations>
			DAW_ATTRIB_INLINE typename State::iterator
			step_member_value( reader<State> &r, Locations &locs,
			                   typename State::iterator &next ) {
				constexpr auto size = std::size( Member::name );
				auto position = r.position;
				// A comma, name, colon, value and the entry after it
				if( r.size - position < 5U or locs.closed ) {
					return nullptr;
				}
				auto const window = r.window( );
				if( not locs.first ) {
					if( *window[position] != ',' ) {
						return nullptr;
					}
					++position;
				}
				auto const key = window[position];
				auto const colon = window[position + 1U];
				if( colon - key != static_cast<std::ptrdiff_t>( size + 2U ) or
				    *colon != ':' or *key != '"' or key[size + 1U] != '"' or
				    std::memcmp( key + 1, std::data( Member::name ), size ) != 0 ) {
					return nullptr;
				}
				auto const value = window[position + 2U];
				next = window[position + 3U];
				if( next == r.end( ) and not r.source_is_zero_terminated ) {
					return nullptr;
				}
				locs.first = false;
				r.position = position + 3U;
				return value;
			}

			/// Read the value step_member_value found at first, with next the entry
			/// after it, as consume_value does
			template<typename Value, typename State>
			DAW_ATTRIB_INLINE json_result_t<Value>
			consume_step_value( reader<State> &r, typename State::iterator first,
			                    typename State::iterator next ) {
				if constexpr( Value::expected_type == JsonParseTypes::Null ) {
					// As consume_value does for a nullable
					if( *first == 'n' ) {
						auto state = State( first, next );
						auto result =
						  parse_value<Value, false, JsonParseTypes::Null>( state );
						check_value_end( r, state.first, next );
						return result;
					}
					using base_member = typename Value::member_type;
					auto value = consume_step_value<base_member>( r, first, next );
					auto state =
					  r.state_at( first, r.peek( ) == nullptr ? r.end( ) : r.peek( ) );
					return construct_value<base_member, json_constructor_t<Value>>(
					  state, std::move( value ) );
				} else if constexpr( is_string_type( Value::expected_type ) ) {
					return consume_string_value<Value>( r, first, next );
				} else if constexpr( Value::expected_type == JsonParseTypes::Bool ) {
					return consume_bool_value<Value>( r, first, next );
				} else if constexpr( Value::expected_type != JsonParseTypes::Real ) {
					// As consume_value does for an integer
					std::uint64_t integer = 0;
					if( DAW_LIKELY(
					      try_whole_integer<Value::expected_type == JsonParseTypes::Signed>(
					        r.document, first, next, integer ) ) ) {
						auto state = State( next, next );
						return construct_value<json_result_t<Value>,
						                       json_constructor_t<Value>>(
						  state, static_cast<json_base_type_t<Value>>( integer ) );
					}
					return consume_bounded_integer<Value>(
					  r, static_cast<index_type>( r.position - 1U ) );
				} else {
					// As consume_value does for a real
					using ParseState = State;
					using number_state = json_details::zstring_policy_t<State>;
					auto state = number_state( first, r.end( ) );
					daw_json_assert_weak(
					  parse_policy_details::is_number_start( *state.first ),
					  ErrorReason::InvalidNumberStart,
					  state );
					auto result =
					  construct_value<json_result_t<Value>, json_constructor_t<Value>>(
					    state, parse_real<json_base_type_t<Value>, false>( state ) );
					daw_json_ensure_at(
					  state.first == next or
					    parse_policy_details::at_end_of_item( *state.first ),
					  ErrorReason::InvalidEndOfValue,
					  r,
					  state.first );
					check_value_end( r, state.first, next );
					return result;
				}
			}
#endif

			// A missing member is reported at the opening brace of its class
			template<typename Members, std::size_t I, typename State,
			         typename Locations, std::size_t... Is>
			DAW_ATTRIB_INLINE
			  json_result_t<without_name<typename Members::template member<I>>>
			  consume_class_member( reader<State> &r, Locations &locs,
				                      std::index_sequence<Is...> indices ) {
				using member = typename Members::template member<I>;
				using value = without_name<member>;
				if( auto const at = locs.value_at[I]; at != 0 ) {
					if( locs.reader_at_frontier ) {
						locs.frontier = r.position;
						locs.reader_at_frontier = false;
						locs.frontier_first = r.offset( r.position );
						locs.frontier_limit = r.limit( );
					}
					r.seek_value( at, locs.value_first[I], locs.value_after[I] );
					return consume_value<value>( r );
				}
				if( not locs.reader_at_frontier ) {
					resume_at_frontier( r, locs );
					r.ensure_filled( class_entries<Members, I> );
				} else if constexpr( I != 0 ) {
					if constexpr( not class_is_batched<Members> or
					              not member_is_single_entry<Members, I - 1U>( ) ) {
						r.ensure_filled( class_entries<Members, I> );
					}
				}
#if defined( __aarch64__ )
				// The member is read in one step from the window.  Reals are 5%
				// faster on kostya with Apple silicon, other scalars 2-13% on files of
				// only that type, not measured elsewhere
				if constexpr( is_step_member<member, State>( ) and
				              not( State::allow_escaped_names and
				                   name_needs_escaping( daw::string_view(
				                     std::data( member::name ),
				                     std::size( member::name ) ) ) ) ) {
					typename State::iterator next = nullptr;
					if( auto const first =
					      step_member_value<member>( r, locs, next );
					    DAW_LIKELY( first != nullptr ) ) {
						locs.value_at[I] = r.position - 1U;
						return consume_step_value<value>( r, first, next );
					}
				}
#endif
				if( DAW_LIKELY( at_expected_member<member>( r, locs ) ) ) {
					locs.value_at[I] = r.position;
					return consume_value<value>( r );
				}
				if( DAW_LIKELY( scan_to_member<Members, I, Locations::exact>(
				      r, locs, indices ) ) ) {
					return consume_value<value>( r );
				}
				if constexpr( is_json_nullable_v<value> ) {
					auto state = State( );
					return parse_value_null<value, true>( state );
				} else {
					missing_member_at( r,
					                   locs.opening,
					                   daw::string_view( std::data( member::name ),
					                                     std::size( member::name ) ) );
				}
			}

#if defined( __aarch64__ )
			/// Skip the members after the last one read while they are in the
			/// window, checking what scan_to_member would: a comma or the close, a
			/// name and its colon, the start of a value, and the depth of brackets.
			/// The index makes the name check two entries: an entry starting with a
			/// quote is a whole string, and only whitespace is between it and the
			/// next entry.  Stops at the start of a member it cannot finish, for
			/// scan_to_member to read or report.  Returns true when the class closed
			template<typename State, typename Locations>
			DAW_ATTRIB_INLINE bool skip_tail_members( reader<State> &r,
			                                          Locations &locs ) {
				auto const window = r.window( );
				auto const size = r.size;
				auto position = r.position;
				auto first = locs.first;
				auto member_start = position;
				auto was_first = first;
				for( ;; ) {
					member_start = position;
					was_first = first;
					// The close, or a comma, name, colon and value
					if( size - position < 4U ) {
						r.position = member_start;
						locs.first = was_first;
						return false;
					}
					auto event = *window[position];
					if( not first ) {
						if( event == '}' ) {
							r.position = position + 1U;
							return true;
						}
						if( event != ',' ) {
							break;
						}
						++position;
						event = *window[position];
					}
					first = false;
					if( event == '}' ) {
						r.position = position + 1U;
						return true;
					}
					if( event != '"' or *window[position + 1U] != ':' ) {
						break;
					}
					position += 2U;
					auto const value = *window[position];
					++position;
					if( value == '{' or value == '[' ) {
						// As skip_indexed_value
						auto depth = std::size_t{ 1 };
						while( depth != 0U and position != size ) {
							auto const bracket = static_cast<unsigned char>(
							  ( static_cast<unsigned char>( *window[position] ) & 0xDFU ) -
							  0x5BU );
							++position;
							if( bracket <= 2U ) {
								depth += std::size_t{ 1 } - bracket;
							}
						}
						if( depth != 0U ) {
							r.position = member_start;
							locs.first = was_first;
							return false;
						}
					} else if( value == ',' or value == ':' or value == '}' or
					           value == ']' ) {
						break;
					}
					continue;
				}
				// Something scan_to_member reports, from the start of its member
				r.position = member_start;
				locs.first = was_first;
				return false;
			}
#endif

			/// Check the members after the last one read and move past the }
			template<typename Members, typename State, typename Locations,
			         std::size_t... Is>
			inline void finish_class( reader<State> &r, Locations &locs,
			                          std::index_sequence<Is...> indices ) {
				if( not locs.reader_at_frontier ) {
					resume_at_frontier( r, locs );
					r.ensure_filled( entry_headroom );
				} else if constexpr( not class_is_batched<Members> or
				                     not member_is_single_entry<Members,
				                                                Members::size -
				                                                  1U>( ) ) {
					r.ensure_filled( entry_headroom );
				}
#if defined( __aarch64__ )
				// The members are skipped in one loop while they are in the window.
				// 7% faster on kostya with Apple silicon, not measured elsewhere
				if constexpr( not Locations::exact and
				              not State::strict_skip_checks ) {
					if( not locs.closed and skip_tail_members( r, locs ) ) {
						locs.closed = true;
						r.ensure_filled( entry_headroom );
						if( locs.keeping ) {
							r.release( );
						}
						return;
					}
					// As after each value skip_indexed_value skips
					r.ensure_filled( entry_headroom );
				}
#endif
				(void)scan_to_member<Members, Members::size, Locations::exact>(
				  r, locs, indices );
				if( locs.keeping ) {
					r.release( );
				}
			}

			template<typename Member, bool Ensured, typename State, std::size_t... Is>
			inline json_result_t<Member>
			consume_class( reader<State> &r, std::index_sequence<Is...> indices ) {
				using members = class_members<Member>;
				using T = json_result_t<Member>;
				using Constructor = json_constructor_t<Member>;
				static_assert(
				  State::allow_escaped_names or
				    not( name_needs_escaping( daw::string_view(
				           std::data( members::template member<Is>::name ),
				           std::size( members::template member<Is>::name ) ) ) or
						     ... ),
				  "A member name has a \", \\ or control char, which JSON input must "
				  "escape.  Names are only decoded before they are compared when "
				  "parsing with options::AllowEscapedNames::yes" );
				auto const opening = r.peek( );
				daw_json_ensure_at( opening != nullptr and *opening == '{',
				                    ErrorReason::InvalidClassStart,
				                    r,
				                    opening );
				r.pop( );
				if constexpr( not Ensured ) {
					r.ensure_filled( class_entries<members, 0> );
				}
				auto locs =
				  class_locations<members::size,
					                all_json_members_must_exist_v<T, State>>( opening );
				if constexpr( should_construct_explicitly_v<Constructor, T, State> ) {
					auto result =
					  T{ consume_class_member<members, Is>( r, locs, indices )... };
					finish_class<members>( r, locs, indices );
					return result;
				} else {
					auto state = r.state_at( opening, r.end( ) );
					auto result = construct_value_tp<T, Constructor>(
					  state,
					  fwd_pack{
					    consume_class_member<members, Is>( r, locs, indices )... } );
					finish_class<members>( r, locs, indices );
					return result;
				}
			}

			/// As class_is_batched
			template<typename Members>
			inline constexpr bool tuple_is_batched =
			  2U * std::tuple_size_v<Members> + entry_headroom <= max_ensured_entries;

			/// As class_entries, for a value and comma per element
			template<typename Members, std::size_t I>
			inline constexpr index_type tuple_entries =
			  static_cast<index_type>( 2U * ( tuple_is_batched<Members>
			                                    ? std::tuple_size_v<Members> - I
			                                    : 1U ) ) +
			  entry_headroom;

			/// The entries that opening this value ensures, with its first.  0 when
			/// it does not ensure any
			template<typename JsonMember>
			DAW_CONSTEVAL index_type opening_entries( ) {
				if constexpr( not forward_supported<JsonMember>( ) ) {
					return 0;
				} else if constexpr( is_walkable_tuple<JsonMember>( ) ) {
					return 1U +
					       tuple_entries<typename tuple_members<JsonMember>::types, 0>;
				} else if constexpr( is_json_class_mapping_v<JsonMember> ) {
					if constexpr( is_type_alias_class_v<JsonMember> ) {
						return 0;
					} else {
						return 1U + class_entries<class_members<JsonMember>, 0>;
					}
				} else {
					return 0;
				}
			}

			template<typename Element, typename State>
			struct forward_array_iterator {
				using iterator_category = std::input_iterator_tag;
				using iterator_concept = std::input_iterator_tag;
				using value_type = json_result_t<Element>;
				using reference = value_type;
				using pointer = arrow_proxy<value_type>;
				using difference_type = std::ptrdiff_t;
				reader<State> *r = nullptr;
				// A comma and all that the element ensures when it is opened, so
				// that each element is checked for once
				static constexpr index_type element_entries =
				  entry_headroom + opening_entries<Element>( );

				forward_array_iterator( ) = default;
				explicit forward_array_iterator( reader<State> &input )
				  : r( &input ) {
					r->ensure_filled( element_entries );
					if( auto event = r->peek( ); event != nullptr and *event == ']' ) {
						r->pop( );
						r = nullptr;
					}
				}

				value_type operator*( ) const {
					return consume_value<Element, true>( *r );
				}

				DAW_ATTRIB_INLINE forward_array_iterator &operator++( ) {
					r->ensure_filled( element_entries );
					auto event = r->peek( );
					if( event != nullptr and *event == ']' ) {
						r->pop( );
						r = nullptr;
						return *this;
					}
					daw_json_ensure_at( event != nullptr and *event == ',',
					                    ErrorReason::InvalidEndOfValue,
					                    *r,
					                    event );
					r->pop( );
					event = r->peek( );
					if( event != nullptr and *event == ']' ) {
						r->pop( );
						r = nullptr;
					}
					return *this;
				}

				void operator++( int ) {
					(void)operator++( );
				}

				[[nodiscard]] std::size_t size_hint( ) const noexcept {
					return State::array_reserve_amount;
				}

				friend bool operator==( forward_array_iterator const &lhs,
				                        forward_array_iterator const &rhs ) {
					return lhs.r == rhs.r;
				}

				friend bool operator!=( forward_array_iterator const &lhs,
				                        forward_array_iterator const &rhs ) {
					return not( lhs == rhs );
				}
			};

			/// The members of a json_key_value object as key/value pairs, read from
			/// the index in document order.  The reader starts after the opening
			/// brace.  Each key goes through consume_value as its own token, so
			/// escaped and literal as string keys are parsed as they are elsewhere.
			template<typename Member, typename State>
			struct forward_kv_iterator {
				using key_t = typename Member::json_key_t;
				using value_t = typename Member::json_element_t;
				using iterator_category = std::input_iterator_tag;
				using iterator_concept = std::input_iterator_tag;
				using value_type =
				  kv_class_iter_impl::container_value_type_or<Member,
					                                            json_base_type_t<Member>>;
				using reference = value_type;
				using pointer = arrow_proxy<value_type>;
				using difference_type = std::ptrdiff_t;
				reader<State> *r = nullptr;

				forward_kv_iterator( ) = default;
				explicit forward_kv_iterator( reader<State> &input )
				  : r( &input ) {
					r->ensure_filled( entry_headroom );
					if( auto event = r->peek( ); event != nullptr and *event == '}' ) {
						r->pop( );
						r = nullptr;
					}
				}

				value_type operator*( ) const {
					auto const name = r->peek( );
					daw_json_ensure_at( name != nullptr and *name == '"',
					                    ErrorReason::MissingMemberNameOrEndOfClass,
					                    *r,
					                    name );
					auto key = consume_value<key_t>( *r );
					if constexpr( not is_single_entry<key_t>( ) ) {
						r->ensure_filled( entry_headroom );
					}
					auto const colon = r->peek( );
					daw_json_ensure_at( colon != nullptr and *colon == ':',
					                    ErrorReason::InvalidMemberName,
					                    *r,
					                    name );
					r->pop( );
					return json_class_constructor<value_type,
					                              default_constructor<value_type>>(
					  std::move( key ), consume_value<value_t>( *r ) );
				}

				DAW_ATTRIB_INLINE forward_kv_iterator &operator++( ) {
					r->ensure_filled( entry_headroom );
					auto event = r->peek( );
					if( event != nullptr and *event == '}' ) {
						r->pop( );
						r = nullptr;
						return *this;
					}
					daw_json_ensure_at( event != nullptr and *event == ',',
					                    ErrorReason::InvalidEndOfValue,
					                    *r,
					                    event );
					r->pop( );
					event = r->peek( );
					if( event != nullptr and *event == '}' ) {
						r->pop( );
						r = nullptr;
					}
					return *this;
				}

				void operator++( int ) {
					(void)operator++( );
				}

				friend bool operator==( forward_kv_iterator const &lhs,
				                        forward_kv_iterator const &rhs ) {
					return lhs.r == rhs.r;
				}

				friend bool operator!=( forward_kv_iterator const &lhs,
				                        forward_kv_iterator const &rhs ) {
					return not( lhs == rhs );
				}
			};

			/// A std::vector with the default constructor of integers that
			/// try_whole_integer parses, which consume_integer_vector reads
			template<typename Member>
			[[nodiscard]] DAW_CONSTEVAL bool is_whole_integer_vector( );

			template<typename Member, typename State>
			[[nodiscard]] json_result_t<Member>
			consume_integer_vector( reader<State> &r );

			template<typename>
			inline constexpr bool is_std_array_v = false;

			template<typename T, std::size_t N>
			inline constexpr bool is_std_array_v<std::array<T, N>> = true;

			/// A std::array with the default constructor whose elements are the
			/// element member's result, which consume_fixed_array reads in place
			template<typename Member>
			[[nodiscard]] DAW_CONSTEVAL bool is_fixed_std_array( ) {
				if constexpr( Member::expected_type == JsonParseTypes::Array ) {
					using result_t = json_result_t<Member>;
					if constexpr( is_std_array_v<result_t> ) {
						using element = typename Member::json_element_t;
						return std::is_same_v<json_constructor_t<Member>,
						                      default_constructor<result_t>> and
						       std::is_same_v<json_result_t<element>,
						                      typename result_t::value_type> and
						       std::is_default_constructible_v<
						         typename result_t::value_type>;
					} else {
						return false;
					}
				} else {
					return false;
				}
			}

			/// A real number that consume_value parses with the document end as the
			/// digit bound, which consume_real_in_window can read from its bounds
			template<typename JsonMember, typename State>
			[[nodiscard]] DAW_CONSTEVAL bool is_window_real( ) {
				if constexpr( JsonMember::expected_type == JsonParseTypes::Real ) {
					return JsonMember::literal_as_string ==
					         options::LiteralAsStringOpt::Never and
					       std::is_same_v<typename State::CommentPolicy,
					                      NoCommentSkippingPolicy>;
				} else {
					return false;
				}
			}

			/// The real branch of consume_value for a number at first with the next
			/// entry at next, which is a ',' or ']' in the window.  The reader is
			/// only read for errors, so the caller's locals stay in registers
			template<typename JsonMember, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE json_result_t<JsonMember>
			consume_real_in_window( reader<ParseState> const &r,
			                        typename ParseState::iterator first,
			                        typename ParseState::iterator next,
			                        typename ParseState::iterator doc_end ) {
				using number_state = json_details::zstring_policy_t<ParseState>;
				auto state = number_state( first, doc_end );
				daw_json_assert_weak(
				  parse_policy_details::is_number_start( *state.first ),
				  ErrorReason::InvalidNumberStart,
				  state );
				auto result =
				  construct_value<json_result_t<JsonMember>,
				                  json_constructor_t<JsonMember>>(
				    state, parse_real<json_base_type_t<JsonMember>, false>( state ) );
				daw_json_ensure_at( state.first == next or
				                      parse_policy_details::at_end_of_item( *state.first ),
				                    ErrorReason::InvalidEndOfValue,
				                    r,
				                    state.first );
				check_value_end( r, state.first, next );
				return result;
			}

// MSVC will not force inline consume_fixed_array when the elements need unwinding, such as
// std::string, and warns with C4714
#if defined( DAW_HAS_MSVC )
#define DAW_JSON_FIXED_ARRAY_INLINE inline
#else
#define DAW_JSON_FIXED_ARRAY_INLINE DAW_ATTRIB_INLINE
#endif
			/// As consume_array with default_constructor<std::array>, after the
			/// '['.  Elements go straight into the result.  As the iterator
			/// construction does, missing elements are value initialized and more
			/// than N elements are an error
			template<typename Member, typename State>
			[[nodiscard]] DAW_JSON_FIXED_ARRAY_INLINE json_result_t<Member>
			consume_fixed_array( reader<State> &r ) {
				using element = typename Member::json_element_t;
				using result_t = json_result_t<Member>;
				constexpr std::size_t N = std::tuple_size_v<result_t>;
				auto result = result_t{ };
				if constexpr( is_single_entry<element>( ) ) {
					// Each element and the separator after it, the ']' and the entry
					// that would hold an element past N
					constexpr index_type need = static_cast<index_type>( 2U * N + 2U );
					r.ensure_filled( need );
					if constexpr( is_window_real<element, State>( ) ) {
						if( DAW_LIKELY( r.size - r.position >= need ) ) {
							// The window and position in locals, so the number parse calls
							// do not make them reload
							auto const window = r.window( );
							auto const doc_end = r.end( );
							auto position = r.position;
							std::size_t n = 0;
							for( ;; ) {
								auto const first = window[position];
								if( *first == ']' ) {
									r.position = position + 1U;
									return result;
								}
								if( DAW_UNLIKELY( n == N ) ) {
									r.position = position;
									error_at( r, first, ErrorReason::InvalidEndOfValue );
								}
								auto const next = window[position + 1U];
								result[n] =
								  consume_real_in_window<element>( r, first, next, doc_end );
								++n;
								++position;
								if( DAW_LIKELY( *next == ',' ) ) {
									++position;
								} else if( *next == ']' ) {
									r.position = position + 1U;
									return result;
								} else {
									r.position = position;
									error_at( r, next, ErrorReason::InvalidEndOfValue );
								}
							}
						}
					}
					if( DAW_LIKELY( r.size - r.position >= need ) ) {
						std::size_t n = 0;
						for( ;; ) {
							auto event = r.peek( );
							if( *event == ']' ) {
								// Empty, short, or after a trailing comma
								r.pop( );
								return result;
							}
							if( DAW_UNLIKELY( n == N ) ) {
								error_at( r, event, ErrorReason::InvalidEndOfValue );
							}
							result[n] = consume_value<element, true>( r );
							++n;
							event = r.peek( );
							if( DAW_LIKELY( *event == ',' ) ) {
								r.pop( );
							} else if( *event == ']' ) {
								r.pop( );
								return result;
							} else {
								error_at( r, event, ErrorReason::InvalidEndOfValue );
							}
						}
					}
				}
				// Near the end of the document, or elements of more than one entry
				using array_iterator = forward_array_iterator<element, State>;
				std::size_t n = 0;
				for( auto it = array_iterator( r ); it != array_iterator( ); ++it ) {
					daw_json_ensure_at( n < N, ErrorReason::InvalidEndOfValue, r,
					                    r.peek( ) );
					result[n] = *it;
					++n;
				}
				return result;
			}
#undef DAW_JSON_FIXED_ARRAY_INLINE

			/// A std::vector with the default constructor of std::arrays that
			/// consume_fixed_array reads with local positions, which
			/// consume_fixed_array_vector reads
			template<typename Member, typename State>
			[[nodiscard]] DAW_CONSTEVAL bool is_fixed_array_vector( );

			template<typename Member, typename State>
			[[nodiscard]] json_result_t<Member>
			consume_fixed_array_vector( reader<State> &r );

			template<typename Member, typename State>
			inline json_result_t<Member> consume_array( reader<State> &r ) {
				using Constructor = json_constructor_t<Member>;
				auto const opening = r.peek( );
				daw_json_ensure_at( opening != nullptr and *opening == '[',
				                    ErrorReason::InvalidArrayStart,
				                    r,
				                    opening );
				r.pop( );
				if constexpr( is_whole_integer_vector<Member>( ) ) {
					return consume_integer_vector<Member>( r );
				} else if constexpr( is_fixed_array_vector<Member, State>( ) ) {
					return consume_fixed_array_vector<Member>( r );
				} else if constexpr( is_fixed_std_array<Member>( ) ) {
					return consume_fixed_array<Member>( r );
				} else {
					auto state = r.state_at( opening, r.end( ) );
					using array_iterator =
					  forward_array_iterator<typename Member::json_element_t, State>;
					return construct_value<json_result_t<Member>, Constructor>(
					  state, array_iterator( r ), array_iterator( ) );
				}
			}

			template<typename Member, typename State>
			inline json_result_t<Member> consume_kv( reader<State> &r ) {
				using Constructor = json_constructor_t<Member>;
				auto const opening = r.peek( );
				daw_json_ensure_at( opening != nullptr and *opening == '{',
				                    ErrorReason::ExpectedKeyValueToStartWithBrace,
				                    r,
				                    opening );
				r.pop( );
				auto state = r.state_at( opening, r.end( ) );
				using kv_iterator = forward_kv_iterator<Member, State>;
				return construct_value<json_result_t<Member>, Constructor>(
				  state, kv_iterator( r ), kv_iterator( ) );
			}

			/// The elements of a json_key_value_array as key/value pairs.  Each
			/// element is the key and value class json_parse_kv_array_iterator
			/// parses, so its members may come in either order
			template<typename Member, typename State>
			struct forward_kv_array_iterator
			  : forward_array_iterator<typename Member::json_class_t, State> {
				using base =
				  forward_array_iterator<typename Member::json_class_t, State>;
				using value_type =
				  std::pair<json_result_t<typename Member::json_key_t> const,
					          json_result_t<typename Member::json_value_t>>;
				using reference = value_type;
				using pointer = arrow_proxy<value_type>;

				using base::base;

				value_type operator*( ) const {
					auto kv = base::operator*( );
					return value_type( std::get<0>( std::move( kv.members ) ),
					                   std::get<1>( std::move( kv.members ) ) );
				}

				forward_kv_array_iterator &operator++( ) {
					(void)base::operator++( );
					return *this;
				}

				void operator++( int ) {
					(void)operator++( );
				}
			};

			template<typename Member, typename State>
			inline json_result_t<Member> consume_kv_array( reader<State> &r ) {
				using Constructor = json_constructor_t<Member>;
				auto const opening = r.peek( );
				daw_json_ensure_at(
				  opening != nullptr and *opening == '[',
				  ErrorReason::ExpectedKeyValueArrayToStartWithBracket,
				  r,
				  opening );
				r.pop( );
				auto state = r.state_at( opening, r.end( ) );
				using kv_array_iterator = forward_kv_array_iterator<Member, State>;
				return construct_value<json_result_t<Member>, Constructor>(
				  state, kv_array_iterator( r ), kv_array_iterator( ) );
			}

			/// As parse_value_variant does, the alternative is chosen by the first
			/// byte of the value
			template<JsonBaseParseTypes BPT, typename Member, typename State>
			inline json_result_t<Member> consume_variant_value( reader<State> &r ) {
				using alternatives = variant_alternatives_t<Member>;
				constexpr auto idx = static_cast<std::size_t>(
				  Member::base_map::base_map[static_cast<std::int_fast8_t>( BPT )] );
				if constexpr( idx < pack_size_v<alternatives> ) {
					return consume_value<pack_element_t<idx, alternatives>>( r );
				} else {
					error_at( r, r.peek( ), ErrorReason::UnexpectedJSONVariantType );
				}
			}

			template<typename Member, typename State>
			inline json_result_t<Member> consume_variant( reader<State> &r ) {
				auto const first = r.peek( );
				daw_json_ensure_at(
				  first != nullptr, ErrorReason::UnexpectedEndOfData, r, first );
				switch( *first ) {
				case '{':
					return consume_variant_value<JsonBaseParseTypes::Class, Member>( r );
				case '[':
					return consume_variant_value<JsonBaseParseTypes::Array, Member>( r );
				case 't':
				case 'f':
					return consume_variant_value<JsonBaseParseTypes::Bool, Member>( r );
				case '"':
					return consume_variant_value<JsonBaseParseTypes::String, Member>( r );
				case '0':
				case '1':
				case '2':
				case '3':
				case '4':
				case '5':
				case '6':
				case '7':
				case '8':
				case '9':
				case '+':
				case '-':
					return consume_variant_value<JsonBaseParseTypes::Number, Member>( r );
				}
				error_at( r, first, ErrorReason::InvalidStartOfValue );
			}

			/// The scalar parsers end a value at a 0x00, as it can be the end of the
			/// document.  Before the next entry, at next, it is not
			template<typename State>
			DAW_ATTRIB_INLINE void check_value_end( reader<State> const &r,
			                                        char const *position,
			                                        char const *next ) {
				if constexpr( not State::is_unchecked_input ) {
					daw_json_ensure_at( position >= next or *position != '\0' or
					                      next == r.end( ),
					                    ErrorReason::InvalidEndOfValue,
					                    r,
					                    position );
				}
			}

			/// For a value whose contents are given away unparsed.  The skip that
			/// moves past the number or literal at first must end at the next
			/// entry, at next, or there is something else attached to it.  Other
			/// values have their own entries after them.  At the end of the
			/// document it is the caller's to check, as with the scalar parser
			template<typename State>
			DAW_ATTRIB_INLINE void
			check_unparsed_end( reader<State> const &r,
			                    typename State::iterator first,
			                    typename State::iterator next ) {
				if constexpr( not State::is_unchecked_input ) {
					if( *first == '{' or *first == '[' or *first == '"' or
					    next == r.end( ) ) {
						return;
					}
					auto state = r.state_at( first, next );
					(void)skip_value<true>( state );
					state.trim_left( );
					daw_json_ensure_at( state.first == next,
					                    ErrorReason::InvalidEndOfValue,
					                    r,
					                    state.first );
				}
			}

			template<typename Member, typename State>
			inline json_result_t<Member> consume_raw( reader<State> &r ) {
				using Constructor = json_constructor_t<Member>;
				auto const first = r.peek( );
				daw_json_ensure_at(
				  first != nullptr, ErrorReason::UnexpectedEndOfData, r, first );
				auto state = r.state_at( first, r.end( ) );
				auto value = skip_value<true>( state );
				skip_indexed_value( r );
				if constexpr( not State::is_unchecked_input ) {
					// As check_unparsed_end, with the skip above
					auto const next = r.peek( );
					state.trim_left( );
					daw_json_ensure_at( next == nullptr or state.first == next,
					                    ErrorReason::InvalidEndOfValue,
					                    r,
					                    state.first );
				}
				return construct_value<json_result_t<Member>, Constructor>(
				  state, std::data( value ), std::size( value ) );
			}

			/// A value that is not walked from the index is given to the scalar
			/// parser, bounded by the index to the value and the whitespace after
			/// it.  The scalar parser checks it, so the skip only counts depth
			template<typename Member, typename State>
			inline json_result_t<Member> consume_scalar( reader<State> &r ) {
				auto const first = r.peek( );
				daw_json_ensure_at(
				  first != nullptr, ErrorReason::UnexpectedEndOfData, r, first );
				skip_indexed_value<false>( r );
				auto const next = r.peek( ) == nullptr ? r.end( ) : r.peek( );
				check_unparsed_end( r, first, next );
				auto state = r.state_at( first, next );
				return parse_value<Member, false, Member::expected_type>( state );
			}

#if defined( DAW_JSON_BUGFIX_MSVC_EVAL_ORDER_002 )
			template<typename Members, typename Slots, typename State,
			         std::size_t... Is>
			inline void consume_tuple_member( std::size_t member, reader<State> &r,
			                                  Slots &slots,
			                                  std::index_sequence<Is...> ) {
				(void)( ( member == Is
				            ? ( slots.template emplace<Is>(
				                  consume_value<std::tuple_element_t<Is, Members>>(
				                    r ) ),
										    true )
										: false ) or
				        ... );
			}

			// A missing element is reported at the opening bracket of its tuple
			template<std::size_t I, typename Members, typename Slots, typename State>
			inline void finish_tuple_slot( Slots &slots, reader<State> const &r,
			                               char const *opening ) {
				using value = std::tuple_element_t<I, Members>;
				if( slots.template built<I>( ) ) {
					return;
				}
				if constexpr( is_json_nullable_v<value> ) {
					auto state = State( );
					slots.template emplace<I>( parse_value_null<value, true>( state ) );
				} else {
					error_at( r, opening, ErrorReason::UnexpectedEndOfData );
				}
			}

			template<typename Member, bool Ensured, typename State, std::size_t... Is>
			inline json_result_t<Member>
			consume_tuple( reader<State> &r, std::index_sequence<Is...> indices ) {
				using members = typename tuple_members<Member>::types;
				using T = json_base_type_t<Member>;
				using Constructor = json_constructor_t<Member>;
				using slots_t = decltype( make_tuple_slots<members>( indices ) );
				auto const opening = r.peek( );
				daw_json_ensure_at( opening != nullptr and *opening == '[',
				                    ErrorReason::InvalidArrayStart,
				                    r,
				                    opening );
				r.pop( );
				r.ensure_filled( entry_headroom );
				auto slots = slots_t{ };
				auto member = std::size_t{ 0 };
				if( auto first_event = r.peek( );
				    first_event != nullptr and *first_event == ']' ) {
					r.pop( );
				} else {
					for( ;; ++member ) {
						if( member < sizeof...( Is ) ) {
							consume_tuple_member<members>( member, r, slots, indices );
						} else {
							if constexpr( all_json_members_must_exist_v<T, State> ) {
								error_at( r, r.peek( ), ErrorReason::UnknownMember );
							} else {
								skip_indexed_value( r );
							}
						}
						r.ensure_filled( entry_headroom );
						auto event = r.peek( );
						if( event != nullptr and *event == ']' ) {
							r.pop( );
							break;
						}
						daw_json_ensure_at( event != nullptr and *event == ',',
						                    ErrorReason::InvalidEndOfValue,
						                    r,
						                    event );
						r.pop( );
						event = r.peek( );
						if( event != nullptr and *event == ']' ) {
							r.pop( );
							break;
						}
					}
				}
				( finish_tuple_slot<Is, members>( slots, r, opening ), ... );
				auto state =
				  r.state_at( opening, r.peek( ) == nullptr ? r.end( ) : r.peek( ) );
				if constexpr( should_construct_explicitly_v<Constructor, T, State> ) {
					return T{ slots.template take<Is>( )... };
				} else {
					return construct_value_tp<T, Constructor>(
					  state, fwd_pack{ slots.template take<Is>( )... } );
				}
			}
#else
			/// Where the elements of a tuple are read from
			struct tuple_cursor {
				char const *opening;
				bool closed = false;
			};

			/// Move past the separator after a tuple element, closing the tuple at
			/// its ']'.  A trailing comma is accepted
			template<typename State>
			inline void end_tuple_element( reader<State> &r, tuple_cursor &c ) {
				auto event = r.peek( );
				if( event != nullptr and *event == ']' ) {
					r.pop( );
					c.closed = true;
					return;
				}
				daw_json_ensure_at( event != nullptr and *event == ',',
				                    ErrorReason::InvalidEndOfValue,
				                    r,
				                    event );
				r.pop( );
				event = r.peek( );
				if( event != nullptr and *event == ']' ) {
					r.pop( );
					c.closed = true;
				}
			}

			/// The tuple member at I after skipping the elements before its
			/// position.  A missing element is null when nullable, otherwise it is
			/// reported at the opening bracket of its tuple
			template<typename Members, std::size_t I, typename State>
			inline json_result_t<
			  ordered_member_subtype_t<std::tuple_element_t<I, Members>>>
			consume_tuple_element( reader<State> &r, tuple_cursor &c ) {
				using value =
				  ordered_member_subtype_t<std::tuple_element_t<I, Members>>;
				for( auto n = tuple_start<Members, I>( );
				     n < tuple_position<Members, I>( ) and not c.closed;
				     ++n ) {
					skip_indexed_value( r );
					r.ensure_filled( tuple_entries<Members, I> );
					end_tuple_element( r, c );
				}
				if( c.closed ) {
					if constexpr( is_json_nullable_v<value> ) {
						auto state = State( );
						return parse_value_null<value, true>( state );
					} else {
						error_at( r, c.opening, ErrorReason::UnexpectedEndOfData );
					}
				}
				auto result = consume_value<value>( r );
				if constexpr( not tuple_is_batched<Members> or
				              not is_single_entry<value>( ) ) {
					r.ensure_filled( tuple_entries<Members, I> );
				}
				end_tuple_element( r, c );
				return result;
			}

			/// Skip the elements past the last member, which exact mappings reject
			template<typename T, typename State>
			inline void finish_tuple( reader<State> &r, tuple_cursor &c ) {
				while( not c.closed ) {
					if constexpr( all_json_members_must_exist_v<T, State> ) {
						error_at( r, r.peek( ), ErrorReason::UnknownMember );
					}
					skip_indexed_value( r );
					end_tuple_element( r, c );
				}
			}

			/// The members are read in mapping order, which is array order, straight
			/// into the result's construction.  The elements of a braced list are
			/// evaluated in order
			template<typename Member, bool Ensured, typename State, std::size_t... Is>
			inline json_result_t<Member> consume_tuple( reader<State> &r,
			                                            std::index_sequence<Is...> ) {
				using members = typename tuple_members<Member>::types;
				using T = json_base_type_t<Member>;
				using Constructor = json_constructor_t<Member>;
				auto const opening = r.peek( );
				daw_json_ensure_at( opening != nullptr and *opening == '[',
				                    ErrorReason::InvalidArrayStart,
				                    r,
				                    opening );
				r.pop( );
				if constexpr( not Ensured ) {
					r.ensure_filled( tuple_entries<members, 0> );
				}
				auto c = tuple_cursor{ opening };
				if( auto const first_event = r.peek( );
				    first_event != nullptr and *first_event == ']' ) {
					r.pop( );
					c.closed = true;
				}
				if constexpr( should_construct_explicitly_v<Constructor, T, State> ) {
					auto result = T{ consume_tuple_element<members, Is>( r, c )... };
					finish_tuple<T>( r, c );
					return result;
				} else {
					auto state = r.state_at( opening, r.end( ) );
					auto result = construct_value_tp<T, Constructor>(
					  state, fwd_pack{ consume_tuple_element<members, Is>( r, c )... } );
					finish_tuple<T>( r, c );
					return result;
				}
			}
#endif

			/// Reject a byte below 0x20 in [first, last), the inside of a string.
			/// Without an early exit the loop vectorizes; the error path finds the
			/// byte to report
			template<typename State>
			DAW_ATTRIB_INLINE void check_no_control_chars( reader<State> const &r,
			                                               char const *first,
			                                               char const *const last ) {
				unsigned found = 0;
				for( auto p = first; p < last; ++p ) {
					found |=
					  static_cast<unsigned>( static_cast<unsigned char>( *p ) < 0x20U );
				}
				if( DAW_UNLIKELY( found != 0 ) ) {
					DAW_UNLIKELY_BRANCH
					while( static_cast<unsigned char>( *first ) >= 0x20U ) {
						++first;
					}
					error_at( r, first, ErrorReason::InvalidString );
				}
			}

			/// Reject an escape JSON does not have in [first, last), the inside of a
			/// string.  The byte at last is an unescaped quote, so a byte follows
			/// every backslash
			template<typename State>
			DAW_ATTRIB_INLINE void check_escapes( reader<State> const &r,
			                                      char const *first,
			                                      char const *const last ) {
				while( first < last ) {
					first = static_cast<char const *>( std::memchr(
					  first, '\\', static_cast<std::size_t>( last - first ) ) );
					if( first == nullptr ) {
						return;
					}
					switch( first[1] ) {
					case '"':
					case '\\':
					case '/':
					case 'b':
					case 'f':
					case 'n':
					case 'r':
					case 't':
					case 'u':
						break;
					default:
						error_at( r, first, ErrorReason::InvalidString );
					}
					first += 2;
				}
			}

			/// An integer that try_whole_integer can parse: at most 64 bits, not
			/// range checked, and never in a string
			template<typename JsonMember>
			[[nodiscard]] DAW_CONSTEVAL bool is_whole_integer_member( ) {
				if constexpr( JsonMember::expected_type == JsonParseTypes::Signed or
				              JsonMember::expected_type == JsonParseTypes::Unsigned ) {
					using integer_t = json_base_type_t<JsonMember>;
					return std::is_integral_v<integer_t> and
					       sizeof( integer_t ) <= sizeof( std::uint64_t ) and
					       JsonMember::range_check == options::JsonRangeCheck::Never and
					       JsonMember::literal_as_string ==
					         options::LiteralAsStringOpt::Never;
				} else {
					return false;
				}
			}

			/// When [first, last) is all of an integer with at most 16 digits, set
			/// value to it and return true.  The entry after the integer gives last,
			/// so its digits do not have to be searched for their end.  Anything
			/// else returns false, e.g. an invalid number, or whitespace before
			/// last.  Only bytes of the document are read
			template<bool IsSigned>
			[[nodiscard]] DAW_ATTRIB_INLINE bool
			try_whole_integer( char const *document, char const *first,
			                   char const *last, std::uint64_t &value ) noexcept {
				bool const is_negative = IsSigned and *first == '-';
				first += static_cast<std::ptrdiff_t>( is_negative );
				// size - 1 wraps when there are no digits
				auto const size = static_cast<std::size_t>( last - first );
				if( DAW_UNLIKELY( size - 1U >= 16U or last - document < 16 ) or
				    ( *first == '0' and size != 1U ) or
				    not simd_try_parse_last_digits( last, size, value ) ) {
					return false;
				}
				if( is_negative ) {
					value = std::uint64_t{ 0 } - value;
				}
				return true;
			}

			/// The integers try_whole_integer does not parse, and all the errors.
			/// Out of line, inline it has the common case save registers for it
			template<typename JsonMember, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_NOINLINE json_result_t<JsonMember>
			consume_bounded_integer( reader<ParseState> const &r, index_type token ) {
				constexpr auto type = JsonMember::expected_type;
				auto const bounds = r.bounds( token );
				// See the numbers in consume_value
				if( bounds.last != r.end( ) or r.source_is_zero_terminated ) {
					auto state = json_details::zstring_policy_t<ParseState>(
					  bounds.first, bounds.last );
					auto result = parse_value<JsonMember, false, type>( state );
					check_value_end( r, state.first, bounds.last );
					return result;
				}
				auto state = ParseState( bounds.first, bounds.last );
				return parse_value<JsonMember, false, type>( state );
			}

			template<typename>
			inline constexpr bool is_default_std_vector_constructor_v = false;

			template<typename T>
			inline constexpr bool is_default_std_vector_constructor_v<
			  default_constructor<std::vector<T, std::allocator<T>>>> = true;

			template<typename Member>
			[[nodiscard]] DAW_CONSTEVAL bool is_whole_integer_vector( ) {
				if constexpr( Member::expected_type == JsonParseTypes::Array ) {
					using element = typename Member::json_element_t;
					if constexpr( is_whole_integer_member<element>( ) ) {
						using element_value_t = json_base_type_t<element>;
						return is_default_std_vector_constructor_v<
						         json_constructor_t<Member>> and
						       std::is_same_v<json_result_t<Member>, std::vector<element_value_t>> and
						       std::is_same_v<json_result_t<element>, element_value_t> and
						       std::is_same_v<json_constructor_t<element>,
						                      default_constructor<element_value_t>>;
					} else {
						return false;
					}
				} else {
					return false;
				}
			}

			/// As consume_array with forward_array_iterator, after the '['.  The
			/// position and window are kept in locals while at least 4 entries are
			/// in the window, so storing an element does not make them reload.
			/// Near the end of the window the iterator reads the rest
			template<typename Member, typename State>
			[[nodiscard]] DAW_ATTRIB_INLINE json_result_t<Member>
			consume_integer_vector( reader<State> &r ) {
				using element = typename Member::json_element_t;
				using element_value_t = json_base_type_t<element>;
				using array_iterator = forward_array_iterator<element, State>;
				constexpr bool is_signed =
				  element::expected_type == JsonParseTypes::Signed;
				// The element, the entry after it and the one after a comma, and the
				// next element's first, so each step reads within the window
				constexpr index_type step_entries = 4;
				constexpr index_type fill_entries =
				  array_iterator::element_entries > step_entries ? array_iterator::element_entries
				                                           : step_entries;
				auto result = std::vector<element_value_t>( );
				if constexpr( State::array_reserve_amount != 0 ) {
					result.reserve( State::array_reserve_amount );
				}
				r.ensure_filled( fill_entries );
				if( auto const event = r.peek( ); event != nullptr and *event == ']' ) {
					r.pop( );
					return result;
				}
				auto const document = r.document;
				for( ;; ) {
					if( DAW_UNLIKELY( r.size - r.position < step_entries ) ) {
						DAW_UNLIKELY_BRANCH
						r.ensure_filled( fill_entries );
						if( r.size - r.position < step_entries ) {
							// The last entries of the document
							auto it = array_iterator( );
							it.r = &r;
							for( ; it != array_iterator( ); ++it ) {
								result.push_back( *it );
							}
							return result;
						}
					}
					auto const window = r.window( );
					auto const size = r.size;
					auto position = r.position;
					do {
						auto const first = window[position];
						auto const last = window[position + 1U];
						std::uint64_t value = 0;
						if( DAW_LIKELY( try_whole_integer<is_signed>( document, first,
						                                              last, value ) ) ) {
							result.push_back( static_cast<element_value_t>( value ) );
						} else {
							r.position = position + 1U;
							result.push_back(
							  consume_bounded_integer<element>( r, position ) );
						}
						++position;
						if( DAW_LIKELY( *last == ',' ) ) {
							++position;
							if( DAW_UNLIKELY( *window[position] == ']' ) ) {
								// A trailing comma
								r.position = position + 1U;
								return result;
							}
						} else if( *last == ']' ) {
							r.position = position + 1U;
							return result;
						} else {
							r.position = position;
							error_at( r, last, ErrorReason::InvalidEndOfValue );
						}
					} while( DAW_LIKELY( size - position >= step_entries ) );
					r.position = position;
				}
			}

			template<typename Member, typename State>
			[[nodiscard]] DAW_CONSTEVAL bool is_fixed_array_vector( ) {
				if constexpr( Member::expected_type == JsonParseTypes::Array ) {
					using element = typename Member::json_element_t;
					if constexpr( is_fixed_std_array<element>( ) ) {
						using array_t = json_result_t<element>;
						return is_window_real<typename element::json_element_t,
						                      State>( ) and
						       is_default_std_vector_constructor_v<
						         json_constructor_t<Member>> and
						       std::is_same_v<json_result_t<Member>, std::vector<array_t>>;
					} else {
						return false;
					}
				} else {
					return false;
				}
			}

			/// As consume_array with forward_array_iterator, after the '['.  Each
			/// element is a std::array of reals read as consume_fixed_array does.
			/// The position and window are kept in locals while a whole element,
			/// its separator and the entry after it are in the window.  Near the
			/// end of the window the iterator reads the rest
			template<typename Member, typename State>
			[[nodiscard]] json_result_t<Member>
			consume_fixed_array_vector( reader<State> &r ) {
				using element = typename Member::json_element_t;
				using real_member = typename element::json_element_t;
				using array_t = json_result_t<element>;
				using array_iterator = forward_array_iterator<element, State>;
				constexpr std::size_t N = std::tuple_size_v<array_t>;
				// '[', N values with their separators, ']', the separator after
				// it, and the entry after that
				constexpr index_type step_entries =
				  static_cast<index_type>( 2U * N + 4U );
				constexpr index_type fill_entries =
				  array_iterator::element_entries > step_entries ? array_iterator::element_entries
				                                           : step_entries;
				auto result = std::vector<array_t>( );
				if constexpr( State::array_reserve_amount != 0 ) {
					result.reserve( State::array_reserve_amount );
				}
				r.ensure_filled( fill_entries );
				if( auto const event = r.peek( ); event != nullptr and *event == ']' ) {
					r.pop( );
					return result;
				}
				auto const doc_end = r.end( );
				for( ;; ) {
					if( DAW_UNLIKELY( r.size - r.position < step_entries ) ) {
						DAW_UNLIKELY_BRANCH
						r.ensure_filled( fill_entries );
						if( r.size - r.position < step_entries ) {
							// The last entries of the document
							auto it = array_iterator( );
							it.r = &r;
							for( ; it != array_iterator( ); ++it ) {
								result.push_back( *it );
							}
							return result;
						}
					}
					auto const window = r.window( );
					auto const size = r.size;
					auto position = r.position;
					do {
						auto const opening = window[position];
						if( DAW_UNLIKELY( *opening != '[' ) ) {
							r.position = position;
							error_at( r, opening, ErrorReason::InvalidArrayStart );
						}
						++position;
						auto value = array_t{ };
						std::size_t n = 0;
						for( ;; ) {
							auto const first = window[position];
							if( *first == ']' ) {
								// Empty, short, or after a trailing comma
								++position;
								break;
							}
							if( DAW_UNLIKELY( n == N ) ) {
								r.position = position;
								error_at( r, first, ErrorReason::InvalidEndOfValue );
							}
							auto const next = window[position + 1U];
							value[n] = consume_real_in_window<real_member>( r, first, next,
							                                                doc_end );
							++n;
							++position;
							if( DAW_LIKELY( *next == ',' ) ) {
								++position;
							} else if( DAW_LIKELY( *next == ']' ) ) {
								++position;
								break;
							} else {
								r.position = position;
								error_at( r, next, ErrorReason::InvalidEndOfValue );
							}
						}
						result.push_back( value );
						auto const separator = window[position];
						if( DAW_LIKELY( *separator == ',' ) ) {
							++position;
							if( DAW_UNLIKELY( *window[position] == ']' ) ) {
								// A trailing comma
								r.position = position + 1U;
								return result;
							}
						} else if( *separator == ']' ) {
							r.position = position + 1U;
							return result;
						} else {
							r.position = position;
							error_at( r, separator, ErrorReason::InvalidEndOfValue );
						}
					} while( DAW_LIKELY( size - position >= step_entries ) );
					r.position = position;
				}
			}

			/// The string whose opening quote is first, with the next entry at last
			template<typename JsonMember, typename ParseState>
			DAW_ATTRIB_INLINE json_result_t<JsonMember>
			consume_string_value( reader<ParseState> const &r,
			                      typename ParseState::iterator first,
			                      typename ParseState::iterator last ) {
				constexpr auto type = JsonMember::expected_type;
				auto state = ParseState( first, last );
				daw_json_assert_weak( *state.first == '"', ErrorReason::InvalidString );
				++state.first;
				do {
					--state.last;
				} while( *state.last != '"' );
				if constexpr( ParseState::exclude_special_escapes ) {
					// As the scalar string scan does in the strict modes, a control char
					// must be escaped.  The index gives the bounds, so that scan never
					// runs
					check_no_control_chars( r, state.first, state.last );
					if constexpr( type == JsonParseTypes::StringRaw and
					              not ParseState::is_unchecked_input ) {
						// The others reject these when they are decoded
						check_escapes( r, state.first, state.last );
					}
				}
				if constexpr( type != JsonParseTypes::StringRaw ) {
					auto const slash = static_cast<char const *>( std::memchr(
					  +state.first,
					  '\\',
					  static_cast<std::size_t>( state.last - state.first ) ) );
					state.counter = slash == nullptr
					                  ? static_cast<std::size_t>( -1 )
					                  : static_cast<std::size_t>( slash - state.first );
				}
				return parse_value<JsonMember, true, type>( state );
			}

			/// The bool that starts at first, with the next entry at last
			template<typename JsonMember, typename ParseState>
			DAW_ATTRIB_INLINE json_result_t<JsonMember>
			consume_bool_value( reader<ParseState> const &r,
			                    typename ParseState::iterator first,
			                    typename ParseState::iterator last ) {
				auto state = ParseState( first, last );
				auto result =
				  parse_value<JsonMember, false, JsonParseTypes::Bool>( state );
				check_value_end( r, state.first, last );
				return result;
			}

			template<typename JsonMember, bool Ensured, typename ParseState>
			inline json_result_t<JsonMember> consume_value( reader<ParseState> &r ) {
				constexpr auto type = JsonMember::expected_type;
				if constexpr( not forward_supported<JsonMember>( ) ) {
					return consume_scalar<JsonMember>( r );
				} else if constexpr( type == JsonParseTypes::Null ) {
					auto const first = r.peek( );
					daw_json_ensure_at(
					  first != nullptr, ErrorReason::UnexpectedEndOfData, r, first );
					if( *first == 'n' ) {
						auto const token = r.position++;
						auto bounds = r.bounds( token );
						auto state = ParseState( bounds.first, bounds.last );
						auto result = parse_value<JsonMember, false, type>( state );
						check_value_end( r, state.first, bounds.last );
						return result;
					}
					using base_member = typename JsonMember::member_type;
					using constructor = json_constructor_t<JsonMember>;
					auto value = consume_value<base_member>( r );
					if constexpr( not is_single_entry<base_member>( ) ) {
						r.ensure_filled( entry_headroom );
					}
					auto state =
					  r.state_at( first, r.peek( ) == nullptr ? r.end( ) : r.peek( ) );
					return construct_value<base_member, constructor>(
					  state, std::move( value ) );
				} else if constexpr( is_walkable_tuple<JsonMember>( ) ) {
					using members = typename tuple_members<JsonMember>::types;
					return consume_tuple<JsonMember, Ensured>(
					  r, std::make_index_sequence<std::tuple_size_v<members>>{ } );
				} else if constexpr( type == JsonParseTypes::Class and
				                     is_type_alias_class_v<JsonMember> ) {
					// As json_type_alias::parse_to_class does, construct the result
					// from the aliased member's
					auto const first = r.peek( );
					auto value = consume_value<aliased_member_t<JsonMember>>( r );
					r.ensure_filled( entry_headroom );
					auto state =
					  r.state_at( first, r.peek( ) == nullptr ? r.end( ) : r.peek( ) );
					return construct_value<JsonMember,
					                       daw::construct_a_t<json_result_t<JsonMember>>>(
					  state, std::move( value ) );
				} else if constexpr( is_json_class_mapping_v<JsonMember> ) {
					using members = class_members<JsonMember>;
					return consume_class<JsonMember, Ensured>(
					  r, std::make_index_sequence<members::size>{ } );
				} else if constexpr( type == JsonParseTypes::Array ) {
					return consume_array<JsonMember>( r );
				} else if constexpr( type == JsonParseTypes::KeyValue ) {
					return consume_kv<JsonMember>( r );
				} else if constexpr( type == JsonParseTypes::KeyValueArray ) {
					return consume_kv_array<JsonMember>( r );
				} else if constexpr( type == JsonParseTypes::Variant ) {
					return consume_variant<JsonMember>( r );
				} else if constexpr( type == JsonParseTypes::Unknown ) {
					return consume_raw<JsonMember>( r );
				} else {
					daw_json_ensure_at( r.peek( ) != nullptr,
					                    ErrorReason::UnexpectedEndOfData,
					                    r,
					                    nullptr );
					auto const token = r.position++;
					auto bounds = r.bounds( token );
					if constexpr( is_whole_integer_member<JsonMember>( ) ) {
						std::uint64_t value = 0;
						if( DAW_LIKELY( try_whole_integer<type == JsonParseTypes::Signed>(
						      r.document, bounds.first, bounds.last, value ) ) ) {
							auto state = ParseState( bounds.last, bounds.last );
							return construct_value<json_result_t<JsonMember>,
							                       json_constructor_t<JsonMember>>(
							  state, static_cast<json_base_type_t<JsonMember>>( value ) );
						}
						return consume_bounded_integer<JsonMember>( r, token );
					} else {
						if constexpr( type == JsonParseTypes::Real or
						              type == JsonParseTypes::Signed or
						              type == JsonParseTypes::Unsigned ) {
							// A number in a container is followed by a structural byte, so
							// the zero-terminated policy can scan until that non-digit without
							// checking the token bound on every character. A root number may
							// end at the document sentinel and still needs bounded parsing.
							if( bounds.last != r.end( ) or r.source_is_zero_terminated ) {
								using number_state = json_details::zstring_policy_t<ParseState>;
								if constexpr( type == JsonParseTypes::Real and
								              JsonMember::literal_as_string ==
								                options::LiteralAsStringOpt::Never and
								              std::is_same_v<typename ParseState::CommentPolicy,
								                             NoCommentSkippingPolicy> ) {
									// The digit runs may read up to the end of the document,
									// so that a run shorter than 8 digits is still converted
									// in one step.  The end of value check is parse_value's,
									// with the token bound: a number usually ends exactly at
									// it, otherwise the next byte must end the value
									auto state = number_state( bounds.first, r.end( ) );
									daw_json_assert_weak(
									  parse_policy_details::is_number_start( *state.first ),
									  ErrorReason::InvalidNumberStart,
									  state );
									auto result = construct_value<json_result_t<JsonMember>,
									                              json_constructor_t<JsonMember>>(
									  state,
									  parse_real<json_base_type_t<JsonMember>, false>( state ) );
									daw_json_ensure_at(
									  state.first == bounds.last or
									    parse_policy_details::at_end_of_item( *state.first ),
									  ErrorReason::InvalidEndOfValue,
									  r,
									  state.first );
									check_value_end( r, state.first, bounds.last );
									return result;
								} else {
									auto state = number_state( bounds.first, bounds.last );
									auto result = parse_value<JsonMember, false, type>( state );
									check_value_end( r, state.first, bounds.last );
									return result;
								}
							}
						}
						if constexpr( is_string_type( type ) ) {
							return consume_string_value<JsonMember>( r, bounds.first,
							                                         bounds.last );
						} else if constexpr( type == JsonParseTypes::Bool ) {
							return consume_bool_value<JsonMember>( r, bounds.first,
							                                       bounds.last );
						} else {
							auto state = ParseState( bounds.first, bounds.last );
							if constexpr( type == JsonParseTypes::Custom ) {
								check_unparsed_end( r, bounds.first, bounds.last );
							}
							return parse_value<JsonMember, false, type>( state );
						}
					}
				}
			}

			/// The document, writable when the policy allows string mutation
			template<typename ParseState>
			using document_span_t =
			  daw::span<std::remove_pointer_t<typename ParseState::iterator>>;

			template<typename JsonMember, typename ParseState>
			inline json_result_t<JsonMember>
			scalar_fallback( document_span_t<ParseState> doc ) {
				auto state = ParseState( doc.data( ), daw::data_end( doc ) );
				DAW_ASSUME( state.first != nullptr );
				DAW_ASSUME( state.last != nullptr );
				DAW_ASSUME( state.class_first != nullptr );
				DAW_ASSUME( state.class_last != nullptr );
				if constexpr( ParseState::must_verify_end_of_data_is_valid ) {
					auto result =
					  parse_value<JsonMember, false, JsonMember::expected_type>( state );
					state.trim_left( );
					daw_json_ensure(
					  state.empty( ), ErrorReason::InvalidEndOfValue, state );
					return result;
				} else {
					return parse_value<JsonMember, false, JsonMember::expected_type>(
					  state );
				}
			}

			template<typename JsonMember, typename ParseState>
			inline json_result_t<JsonMember>
			from_json_simd_impl( document_span_t<ParseState> doc ) {
				// A root json_raw/json_value would only be given the whole document
				if constexpr( not forward_supported<JsonMember>( ) or
				              JsonMember::expected_type == JsonParseTypes::Unknown ) {
					return scalar_fallback<JsonMember, ParseState>( doc );
				} else {
					using indexed_state = json_details::apply_policy_option_t<
					  ParseState,
					  options::ZeroTerminatedString::no>;
					auto r = reader<indexed_state>(
					  doc.data( ), doc.size( ), ParseState::is_zero_terminated_string );
					auto result = consume_value<JsonMember>( r );
					if constexpr( ParseState::must_verify_end_of_data_is_valid ) {
						r.ensure_filled( 1 );
						daw_json_ensure_at( r.position == r.size,
						                    ErrorReason::InvalidEndOfValue,
						                    r,
						                    r.peek( ) );
					}
					return result;
				}
			}
		} // namespace json_details::simd_parse
	} // namespace DAW_JSON_VER
} // namespace daw::json
#endif

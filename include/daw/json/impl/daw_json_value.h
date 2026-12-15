// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include "daw/json/daw_json_data_contract.h"
#include "daw/json/impl/daw_json_arrow_proxy.h"
#include "daw/json/impl/daw_json_assert.h"
#include "daw/json/impl/daw_json_parse_common.h"
#include "daw/json/impl/daw_json_parse_name.h"
#include "daw/json/impl/daw_json_parse_policy.h"
#include "daw/json/impl/daw_json_parse_unsigned_int.h"
#include "daw/json/impl/daw_json_parse_value_fwd.h"
#include "daw/json/impl/daw_json_skip.h"
#include "daw/json/impl/daw_json_traits.h"
#include "daw/json/impl/daw_json_value_fwd.h"

#include <daw/daw_algorithm.h>
#include <daw/daw_attributes.h>
#include <daw/daw_move.h>
#include <daw/daw_utility.h>

#include <cassert>
#include <cstddef>
#include <daw/stdinc/tuple_traits.h>
#include <optional>
#include <string>
#include <string_view>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		/// @brief A name/value pair of string_view/json_value
		/// @tparam ParseState see IteratorRange
		template<json_options_t PolicyFlags = json_details::json_value_policy_flag,
		         typename Allocator = json_details::NoAllocator>
		struct basic_json_pair {
			using ParseState =
			  TryDefaultParsePolicy<BasicParsePolicy<PolicyFlags, Allocator>>;

			std::optional<std::string_view> name;
			basic_json_value<PolicyFlags, Allocator> value;

			/// @brief The name with its escapes decoded, or nullopt when the value
			/// is not a class member.  name is as written in the JSON document.
			/// Invalid escapes are errors
			[[nodiscard]] std::optional<std::string> decoded_name( ) const {
				if( not name ) {
					return std::nullopt;
				}
				auto const raw = daw::string_view( std::data( *name ), std::size( *name ) );
				auto result = std::string( );
				result.reserve( std::size( raw ) );
				auto app =
				  json_details::name::name_string_appender<std::string>{ &result };
				(void)json_details::name::decode_name(
				  raw, app, ParseState( std::data( raw ), daw::data_end( raw ) ) );
				return result;
			}
		};

		template<std::size_t Idx, json_options_t PolicyFlags, typename Allocator>
		constexpr decltype( auto )
		get( basic_json_pair<PolicyFlags, Allocator> const &parse_state ) {
			static_assert(
			  Idx < 2,
			  "Invalid index. Valid values are 0 for name, and 1 for value" );
			if constexpr( Idx == 0 ) {
				return parse_state.name;
			} else {
				return parse_state.value;
			}
		}

		template<std::size_t Idx, json_options_t PolicyFlags, typename Allocator>
		constexpr decltype( auto )
		get( basic_json_pair<PolicyFlags, Allocator> &parse_state ) {
			static_assert(
			  Idx < 2,
			  "Invalid index. Valid values are 0 for name, and 1 for value" );
			if constexpr( Idx == 0 ) {
				return parse_state.name;
			} else {
				return parse_state.value;
			}
		}

		template<std::size_t Idx, json_options_t PolicyFlags, typename Allocator>
		constexpr decltype( auto )
		get( basic_json_pair<PolicyFlags, Allocator> &&parse_state ) {
			static_assert(
			  Idx < 2,
			  "Invalid index. Valid values are 0 for name, and 1 for value" );
			if constexpr( Idx == 0 ) {
				return std::move( parse_state.name );
			} else {
				return std::move( parse_state.value );
			}
		}
	} // namespace DAW_JSON_VER
} // namespace daw::json

namespace std {
	template<daw::json::json_options_t PolicyFlags, typename Allocator>
	class tuple_element<0, daw::json::basic_json_pair<PolicyFlags, Allocator>> {
	public:
		using type = std::optional<std::string_view>;
	};

	template<daw::json::json_options_t PolicyFlags, typename Allocator>
	class tuple_element<1, daw::json::basic_json_pair<PolicyFlags, Allocator>> {
	public:
		using type = daw::json::basic_json_value<PolicyFlags, Allocator>;
	};

	template<daw::json::json_options_t PolicyFlags, typename Allocator>
	class tuple_size<daw::json::basic_json_pair<PolicyFlags, Allocator>> {
	public:
		static constexpr std::size_t value = 2;
	};
} // namespace std

namespace daw::json {
	inline namespace DAW_JSON_VER {
		/// @brief Iterator for iterating over arbitrary JSON members and array
		/// elements
		/// @tparam ParseState see IteratorRange
		template<json_options_t PolicyFlags = json_details::json_value_policy_flag,
		         typename Allocator = json_details::NoAllocator>
		struct basic_json_value_iterator {
			using key_type = std::string_view;
			using mapped_type = basic_json_value<PolicyFlags, Allocator>;

			using json_pair = basic_json_pair<PolicyFlags, Allocator>;
			using value_type = json_pair;
			using reference = value_type;
			using pointer = json_details::arrow_proxy<value_type>;
			using difference_type = std::ptrdiff_t;
			using iterator_category = std::forward_iterator_tag;
			using parse_policy =
			  TryDefaultParsePolicy<BasicParsePolicy<PolicyFlags, Allocator>>;

		private:
			using ParseState = parse_policy;
			ParseState m_state{ };

		public:
			explicit basic_json_value_iterator( ) = default;

			explicit constexpr basic_json_value_iterator(
			  parse_policy const &parse_state )
			  : m_state( parse_state ) {}

			explicit basic_json_value_iterator( daw::string_view json_doc )
			  : m_state( std::data( json_doc ), daw::data_end( json_doc ) ) {}

			explicit basic_json_value_iterator( daw::string_view json_doc,
			                                    Allocator const &alloc )
			  : m_state( std::data( json_doc ), daw::data_end( json_doc ),
			             std::data( json_doc ), daw::data_end( json_doc ), alloc ) {}

			explicit basic_json_value_iterator(
			  basic_json_value<PolicyFlags, Allocator> const &jv )
			  : m_state( jv.get_raw_state( ) ) {}

			/// @brief Name of member
			/// @return The name, if any, of the current member
			[[nodiscard]] constexpr std::optional<std::string_view> name( ) const {
				if( is_array( ) ) {
					return { };
				}
				auto parse_state = m_state;
				auto result = json_details::parse_name( parse_state );
				return std::string_view( std::data( result ), std::size( result ) );
			}

			/// @brief Get the value currently being referenced
			/// @return A basic_json_value representing the currently referenced
			/// element in the range
			[[nodiscard]] constexpr basic_json_value<PolicyFlags, Allocator>
			value( ) const {
				if( is_array( ) ) {
					return ParseState( m_state );
				}
				auto parse_state = m_state;
				(void)json_details::parse_name( parse_state );
				return ParseState( parse_state.first,
				                   parse_state.last,
				                   parse_state.first,
				                   parse_state.last,
				                   parse_state.get_allocator( ) );
			}

			/// @brief Get the name/value pair of the currently referenced element
			/// @return a json_pair with the name, if any, and json_value
			[[nodiscard]] constexpr basic_json_pair<PolicyFlags, Allocator>
			operator*( ) {
				if( is_array( ) ) {
					return { { },
					         basic_json_value( ParseState( m_state.first,
					                                       m_state.last,
					                                       m_state.first,
					                                       m_state.last,
					                                       m_state.get_allocator( ) ) ) };
				}
				auto parse_state = m_state;
				auto name = json_details::parse_name( parse_state );
				return {
				  std::string_view( std::data( name ), std::size( name ) ),
				  basic_json_value( ParseState( parse_state.first,
				                                parse_state.last,
				                                parse_state.first,
				                                parse_state.last,
				                                parse_state.get_allocator( ) ) ) };
			}

			/// @brief Return an arrow_proxy object containing the result of operator*
			/// Should not use this method unless you must(std algorithms), it is here
			/// for Iterator compatibility
			/// @return arrow_proxy object containing the result of operator*
			[[nodiscard]] constexpr pointer operator->( ) {
				return { operator*( ) };
			}

			/// @brief Move the parser to the next value
			/// @return A reference to the iterator
			constexpr basic_json_value_iterator &operator++( ) {
				if( good( ) ) {
					if( is_class( ) ) {
						(void)json_details::parse_name( m_state );
					}
					(void)json_details::skip_value( m_state );
					m_state.move_next_member_or_end_after_value( );
				}
				return *this;
			}

			/// @brief Move parser to next value
			constexpr void operator++( int ) & {
				operator++( );
			}

			/// @brief Is the value this iterator iterates over an array
			/// @return true if the value is an array
			[[nodiscard]] constexpr bool is_array( ) const {
				return *m_state.class_first == '[';
			}

			/// @brief Is the value this iterator iterates over an class
			/// @return true if the value is an class
			[[nodiscard]] constexpr bool is_class( ) const {
				return *m_state.class_first == '{';
			}

			/// @brief Can we increment more
			/// @return True if safe to increment more
			[[nodiscard]] constexpr bool good( ) const {
				if( m_state.is_null( ) or not m_state.has_more( ) ) {
					return false;
				}
				switch( m_state.front( ) ) {
				case '[':
				case '{':
				case '"':
				case '-':
				case '+':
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
				case 't':
				case 'f':
				case 'n':
					return true;
				case '}':
				case ']':
					return false;
				default:
					DAW_UNLIKELY_BRANCH
					daw_json_error( true, ErrorReason::ExpectedTokenNotFound, m_state );
				}
			}

			/// @brief Can we increment more
			/// @return True if safe to increment more
			[[nodiscard]] constexpr explicit operator bool( ) const {
				return good( );
			}

			/// Get access to the internal state.  Should not be used as part of
			/// public API
			[[nodiscard]] constexpr parse_policy const &get_raw_state( ) const {
				return m_state;
			}

			/// @brief Check for equivalence with rhs iterator
			/// @param rhs iterator to compare for equivalence with
			/// @return true if both are equivalent
			template<json_options_t P, typename A>
			[[nodiscard]] constexpr bool
			operator==( basic_json_value_iterator<P, A> const &rhs ) const {
				if( good( ) ) {
					if( rhs.good( ) ) {
						return m_state.first == rhs.m_state.first;
					}
					return false;
				}
				return not rhs.good( );
			}

			/// @brief Check if rhs is not equivalent to self
			/// @param rhs iterator to compare for equivalence with
			/// @return true if the rhs is not equivalent
			template<json_options_t P, typename A>
			[[nodiscard]] constexpr bool
			operator!=( basic_json_value_iterator<P, A> const &rhs ) const {
				return not operator==( rhs );
			}
		};

		template<json_options_t PolicyFlags, typename Allocator>
		basic_json_value_iterator(
		  BasicParsePolicy<PolicyFlags, Allocator> const & )
		  -> basic_json_value_iterator<PolicyFlags, Allocator>;

		basic_json_value_iterator( daw::string_view )
		  -> basic_json_value_iterator<>;

		template<typename Allocator>
		basic_json_value_iterator( daw::string_view, Allocator const & )
		  -> basic_json_value_iterator<daw::json::json_details::json_value_policy_flag,
		                               Allocator>;

		template<json_options_t PolicyFlags, typename Allocator>
		basic_json_value_iterator(
		  basic_json_value<PolicyFlags, Allocator> const & )
		  -> basic_json_value_iterator<PolicyFlags, Allocator>;

		/// @brief a rudimentary range object for holding
		/// basic_json_value_iterator
		template<json_options_t PolicyFlags = json_details::json_value_policy_flag,
		         typename Allocator = json_details::NoAllocator>
		struct basic_json_value_iterator_range {
			using iterator = basic_json_value_iterator<PolicyFlags, Allocator>;
			iterator first;
			iterator last;

			[[nodiscard]] constexpr iterator begin( ) {
				return first;
			}
			[[nodiscard]] constexpr iterator end( ) {
				return last;
			}
		};

		template<json_options_t PolicyFlags, typename Allocator>
		basic_json_value_iterator_range(
		  basic_json_value_iterator<PolicyFlags, Allocator>,
		  basic_json_value_iterator<PolicyFlags, Allocator> )
		  -> basic_json_value_iterator_range<PolicyFlags, Allocator>;

		namespace json_details {
			/// @brief Find the class member/array element at json_path from jv.
			/// find_class( jv, name ) finds a member of the class jv by a path
			/// component
			template<json_options_t PolicyFlags, typename Allocator,
			         typename FindClassMember>
			[[nodiscard]] constexpr basic_json_value<PolicyFlags, Allocator>
			find_json_value_path( basic_json_value<PolicyFlags, Allocator> jv,
			                      daw::string_view json_path,
			                      FindClassMember find_class ) {
				while( not json_path.empty( ) and jv ) {
					auto member = [&] {
						if( json_path.front( ) == '[' ) {
							return json_path.pop_front_until( ']' );
						}
						return json_path.pop_front_until( escaped_any_of<'.', '['>{ },
						                                  nodiscard );
					}( );
					if( not json_path.empty( ) and json_path.front( ) == '.' ) {
						json_path.remove_prefix( );
					}
					// An empty component, as in ".x" or "a..b", is the member named ""
					if( not member.empty( ) and member.front( ) == '[' ) {
						member.remove_prefix( );
						auto index_ps =
						  TryDefaultParsePolicy<BasicParsePolicy<PolicyFlags>>(
						    std::data( member ), daw::data_end( member ) )
						    .with_allocator( jv.m_parse_state.get_allocator( ) );
						auto const index =
						  json_details::unsigned_parser<std::size_t,
						                                options::JsonRangeCheck::Never,
						                                true>( index_ps );

						jv = jv.find_element( index );
						if( not json_path.empty( ) and json_path.front( ) == '.' ) {
							json_path.remove_prefix( );
						}
						continue;
					}
					jv = find_class( jv, member );
				}
				return jv;
			}
		} // namespace json_details

		/// @brief A non-owning container for arbitrary JSON values that allows
		/// movement/iteration through
		/// @tparam ParseState see IteratorRange
		template<json_options_t PolicyFlags, typename Allocator>
		struct basic_json_value {
			using ParseState =
			  TryDefaultParsePolicy<BasicParsePolicy<PolicyFlags, Allocator>>;
			ParseState m_parse_state{ };
			using iterator = basic_json_value_iterator<PolicyFlags, Allocator>;
			using value_type = basic_json_pair<PolicyFlags, Allocator>;
			using size_type = std::size_t;
			using difference_type = std::ptrdiff_t;

			basic_json_value( ) = default;

			/// @brief Construct from IteratorRange
			/// @param parse_state string data where start is the start of our value
			template<json_options_t P, typename A>
			explicit constexpr basic_json_value( BasicParsePolicy<P, A> parse_state )
			  : m_parse_state( std::move( parse_state ) ) {
				// Ensure we are at the actual value.
				if( DAW_LIKELY( not m_parse_state.empty( ) ) ) {
					m_parse_state.trim_left( );
				}
			}

			/// @brief Construct from string_view
			explicit constexpr basic_json_value( daw::string_view sv )
			  : m_parse_state( std::data( sv ), daw::data_end( sv ) ) {
				if( DAW_LIKELY( not m_parse_state.empty( ) ) ) {
					m_parse_state.trim_left( );
				}
			}

			/// @brief Construct from char const *, std::size_t
			explicit constexpr basic_json_value( char const *first DAW_LIFETIME_BOUND,
			                                     std::size_t sz )
			  : m_parse_state(
			      first, first ? first + static_cast<std::ptrdiff_t>( sz ) : first ) {
				if( DAW_LIKELY( not m_parse_state.empty( ) ) ) {
					m_parse_state.trim_left( );
				}
			}

			/// @brief Construct from char const *, char const *
			explicit constexpr basic_json_value( char const *first DAW_LIFETIME_BOUND,
			                                     char const *last )
			  : m_parse_state( first, last ) {
				if( DAW_LIKELY( not m_parse_state.empty( ) ) ) {
					m_parse_state.trim_left( );
				}
			}

			/// @brief Get a copy of the underlying parse state
			/// @return IteratorRange containing values JSON data
			[[nodiscard]] constexpr ParseState get_raw_state( ) const {
				return m_parse_state;
			}

			[[nodiscard]] constexpr std::string_view get_raw_json_document( ) const {
				return std::string_view( m_parse_state.first, m_parse_state.size( ) );
			}

			/// @brief Get the first member/item
			/// @pre type of value is class or array
			/// @return basic_json_value_iterator to the first item/member
			[[nodiscard]] constexpr iterator begin( ) const {
				auto parse_state = ParseState( m_parse_state.first,
				                               m_parse_state.last,
				                               m_parse_state.first,
				                               m_parse_state.last,
				                               m_parse_state.get_allocator( ) );
				if( DAW_LIKELY( not m_parse_state.empty( ) ) ) {
					parse_state.remove_prefix( );
					parse_state.trim_left( );
				}
				return iterator( parse_state );
			}

			/// @brief End of range over class/arrays members/items
			/// @return default constructed basic_json_value_iterator
			[[nodiscard]] constexpr iterator end( ) const {
				return iterator( );
			}

			/// @brief Query the current class for a named member.  Names are
			/// compared as written in the document.  In name, a backslash makes the
			/// next char literal, so two of them are a backslash
			/// @param name Name of member to find
			/// @return The first member with matching name or an empty
			/// basic_json_value
			[[nodiscard]] constexpr basic_json_value
			find_class_member( daw::string_view name ) const {
				if( type( ) != JsonBaseParseTypes::Class ) {
					return basic_json_value{ };
				}
				bool const has_escape = name.contains( '\\' );
				auto pos = [&] {
					if( has_escape ) {
						return daw::algorithm::find_if(
						  begin( ), end( ), [name]( auto const &jp ) {
							  assert( jp.name );
							  return json_details::json_path_compare(
							    name, daw::string_view( std::data( *jp.name ),
							                            std::size( *jp.name ) ) );
						  } );
					} else {
						return daw::algorithm::find_if(
						  begin( ), end( ), [name]( auto const &jp ) {
							  assert( jp.name );
							  return jp.name == name;
						  } );
					}
				}( );

				if( pos == end( ) ) {
					return basic_json_value( );
				}
				return ( *pos ).value;
			}

			/// @brief find a class member/array element as specified by the
			/// json_path
			[[nodiscard]] constexpr basic_json_value
			find_member( daw::string_view json_path ) const {
				return json_details::find_json_value_path(
				  *this, json_path, []( basic_json_value const &jv, daw::string_view name ) {
					  return jv.find_class_member( name );
				  } );
			}

			/// @brief Query the current class for the member whose decoded name is
			/// decoded_name.  Escapes in the document's names are decoded as they
			/// are compared, and invalid ones are errors, so "a\"b" and
			/// "a" in the document match a"b and a.  decoded_name is literal
			/// text and has no escapes of its own
			/// @return The first member with matching name or an empty
			/// basic_json_value
			[[nodiscard]] constexpr basic_json_value
			find_class_member_decoded( daw::string_view decoded_name ) const {
				if( type( ) != JsonBaseParseTypes::Class ) {
					return basic_json_value{ };
				}
				auto const &parse_state = m_parse_state;
				auto pos = daw::algorithm::find_if(
				  begin( ), end( ), [&]( auto const &jp ) {
					  assert( jp.name );
					  return json_details::name::decoded_name_equal(
					    daw::string_view( std::data( *jp.name ), std::size( *jp.name ) ),
					    decoded_name,
					    parse_state );
				  } );
				if( pos == end( ) ) {
					return basic_json_value( );
				}
				return ( *pos ).value;
			}

			/// @brief find a class member/array element as specified by the
			/// json_path, comparing member names by their decoded text.  Path
			/// components use the escapes of a JSON string, plus "\.", "\[" and "\]"
			/// for the path delimiters, so a name can be given escaped or as is,
			/// e.g. a\"b, a"b and \u0061\"b all find the member a"b.  The path is
			/// taken by value and each component is decoded once, in place, in its
			/// storage.  A component with an invalid escape finds nothing
			/// @return The member/element found or an empty basic_json_value
			[[nodiscard]] DAW_CPP20_CX_ALLOC basic_json_value
			find_member_decoded( std::string json_path ) const {
				auto jv = *this;
				char *first = std::data( json_path );
				char *const last = first + std::size( json_path );
				auto const remaining = [&] {
					return daw::string_view(
					  first, static_cast<std::size_t>( last - first ) );
				};
				while( first != last and jv ) {
					if( *first == '[' ) {
						auto rest = remaining( );
						rest.remove_prefix( );
						auto const index_str = rest.pop_front_until( ']' );
						first = last - std::size( rest );
						auto index_ps =
						  TryDefaultParsePolicy<BasicParsePolicy<PolicyFlags>>(
						    std::data( index_str ), daw::data_end( index_str ) )
						    .with_allocator( m_parse_state.get_allocator( ) );
						auto const index =
						  json_details::unsigned_parser<std::size_t,
						                                options::JsonRangeCheck::Never,
						                                true>( index_ps );
						jv = jv.find_element( index );
					} else {
						auto rest = remaining( );
						auto const raw =
						  rest.pop_front_until( escaped_any_of<'.', '['>{ }, nodiscard );
						char *const raw_last = first + std::size( raw );
						char *const name_last =
						  json_details::name::decode_path_component_in_place( first,
						                                                      raw_last );
						if( name_last == nullptr ) {
							return basic_json_value( );
						}
						jv = jv.find_class_member_decoded( daw::string_view(
						  first, static_cast<std::size_t>( name_last - first ) ) );
						first = raw_last;
					}
					if( first != last and *first == '.' ) {
						++first;
					}
				}
				return jv;
			}

			/// @brief Parse the current json member as a Result.  The Result type
			/// must be supported or mapped via a json_data_contract
			template<typename Result>
			[[nodiscard]] constexpr auto as( ) const {
				using result_t = json_details::json_deduced_type<Result>;
				auto state = m_parse_state;
				return json_details::
				  parse_value<result_t, false, result_t::expected_type>( state );
			}

			template<typename Result>
			[[nodiscard]] explicit operator Result( ) const {
				return as<Result>( );
			}

			/// @brief Query the current class for a named member.
			/// @param name Name of member to find
			/// @return The first member with matching name or an empty
			/// basic_json_value
			[[nodiscard]] constexpr basic_json_value
			operator[]( daw::string_view json_path ) const {
				return find_member( json_path );
			}

			/// @brief Find the nth element/submember of the current json array or
			/// class.
			/// @return The specified member/element or an empty basic_json_value
			[[nodiscard]] constexpr basic_json_value
			find_element( std::size_t index ) const {
				auto first = begin( );
				auto const last = end( );
				while( nsc_and( index > 0, first != last ) ) {
					--index;
					++first;
				}
				if( index == 0 ) {
					return ( *first ).value;
				}
				return basic_json_value( );
			}

			/// @brief Find the nth element of the current json array
			/// @return The specified element or an empty basic_json_value
			[[nodiscard]] constexpr basic_json_value
			find_array_element( std::size_t index ) const {
				assert( type( ) == JsonBaseParseTypes::Array );
				return find_element( index );
			}

			/// @brief Find the nth element/submember of the current json array or
			/// class.
			/// @return The specified member/element or an empty basic_json_value
			[[nodiscard]] constexpr basic_json_value
			operator[]( std::size_t index ) const {
				return find_element( index );
			}

			/// @brief Get the type of JSON value
			/// @return a JSONBaseParseTypes enum value with the type of this JSON
			/// value
			[[nodiscard]] constexpr JsonBaseParseTypes type( ) const {
				if( m_parse_state.empty( ) ) {
					return JsonBaseParseTypes::None;
				}
				switch( m_parse_state.front( ) ) {
				case '"':
					return JsonBaseParseTypes::String;
				case '{':
					return JsonBaseParseTypes::Class;
				case '[':
					return JsonBaseParseTypes::Array;
				case '-':
				case '+':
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
					return JsonBaseParseTypes::Number;
				case 't':
					if constexpr( not ParseState::is_unchecked_input ) {
						if( m_parse_state.starts_with( "true" ) ) {
							return JsonBaseParseTypes::Bool;
						}
						return JsonBaseParseTypes::None;
					} else {
						return JsonBaseParseTypes::Bool;
					}
				case 'f':
					if constexpr( not ParseState::is_unchecked_input ) {
						if( m_parse_state.starts_with( "false" ) ) {
							return JsonBaseParseTypes::Bool;
						}
						return JsonBaseParseTypes::None;
					} else {
						return JsonBaseParseTypes::Bool;
					}
				case 'n':
					daw_json_assert_weak( m_parse_state.starts_with( "null" ),
					                      ErrorReason::InvalidNull,
					                      m_parse_state );
					return JsonBaseParseTypes::Null;
				}
				return JsonBaseParseTypes::None;
			}

			/// @brief Construct a string range of the current value.
			/// @return the JSON data as a ParseState
			[[nodiscard]] constexpr ParseState get_state( ) const {
				auto parse_state = m_parse_state;
				auto result = json_details::skip_value( parse_state );
				if( is_string( ) ) {
					--result.first;
					++result.last;
				}
				return result;
			}

			/// @brief Construct a string range of the current value.  Strings start
			/// inside the quotes
			/// @return the JSON data as a std::string_view
			[[nodiscard]] constexpr std::string_view get_string_view( ) const {
				auto parse_state = m_parse_state;
				auto result = json_details::skip_value( parse_state );
				return { std::data( result ), std::size( result ) };
			}

			/// @brief Construct a string range of the current value.  Strings start
			/// inside the quotes
			/// @return the JSON data as a std::string
			template<typename Alloc = std::allocator<char>,
			         typename Traits = std::char_traits<char>>
			[[nodiscard]] std::basic_string<char, Traits, Alloc>
			get_string( Alloc const &alloc = Alloc( ) ) const {
				auto parse_state = m_parse_state;
				auto result = json_details::skip_value( parse_state );
				return { std::data( result ), std::size( result ), alloc };
			}

			/// @brief Is the JSON value a null literal
			/// @return true if the value is a null literal
			[[nodiscard]] constexpr bool is_null( ) const {
				return type( ) == JsonBaseParseTypes::Null;
			}

			/// @brief Is the JSON value a class
			/// @return true if the value is a class
			[[nodiscard]] constexpr bool is_class( ) const {
				return type( ) == JsonBaseParseTypes::Class;
			}

			/// @brief Is the JSON value a array
			/// @return true if the value is a array
			[[nodiscard]] constexpr bool is_array( ) const {
				return type( ) == JsonBaseParseTypes::Array;
			}

			/// @brief Is the JSON value a number literal
			/// @return true if the value is a number literal
			[[nodiscard]] constexpr bool is_number( ) const {
				return type( ) == JsonBaseParseTypes::Number;
			}

			/// @brief Is the JSON value a string
			/// @return true if the value is a string
			[[nodiscard]] constexpr bool is_string( ) const {
				return type( ) == JsonBaseParseTypes::String;
			}

			/// @brief Is the JSON value a boolean
			/// @return true if the value is a boolean
			[[nodiscard]] constexpr bool is_bool( ) const {
				return type( ) == JsonBaseParseTypes::Bool;
			}

			/// @brief Is the JSON data unrecognizable. JSON members will start with
			/// one of ",[,{,0,1,2,3,4,5,6,7,8,9,-,t,f, or n.  This is generally an
			/// error
			/// @return true if the parser is unsure what the data is
			[[nodiscard]] constexpr bool is_unknown( ) const {
				return type( ) == JsonBaseParseTypes::None;
			}

			/// @brief Copy state to another type of basic_json_value types.
			template<json_options_t P, typename A>
			[[nodiscard]] constexpr
			operator basic_json_value<P, A>( ) const noexcept {
				auto new_range =
				  BasicParsePolicy<P, A>( m_parse_state.first, m_parse_state.last );
				new_range.class_first = m_parse_state.class_first;
				new_range.class_last = m_parse_state.class_last;
				return basic_json_value<P, A>( std::move( new_range ) );
			}

			/// @brief Check if state is known or not in error
			[[nodiscard]] explicit constexpr operator bool( ) const {
				return type( ) != JsonBaseParseTypes::None;
			}
		};

		template<json_options_t PolicyFlags, typename Allocator>
		basic_json_value( BasicParsePolicy<PolicyFlags, Allocator> )
		  -> basic_json_value<PolicyFlags, Allocator>;

		basic_json_value( daw::string_view ) -> basic_json_value<>;

		basic_json_value( char const *first, std::size_t sz ) -> basic_json_value<>;

		basic_json_value( char const *first, char const *last )
		  -> basic_json_value<>;

		template<typename Result, json_options_t PolicyFlags, typename Allocator>
		[[nodiscard]] constexpr Result
		as( basic_json_value<PolicyFlags, Allocator> const &jv ) {
			return jv.template as<Result>( );
		}

		namespace json_details {
			// Will be specialized
			template<typename>
			inline constexpr bool is_json_value = false;

			template<json_options_t PolicyFlags, typename Allocator>
			inline constexpr bool
			  is_json_value<basic_json_value<PolicyFlags, Allocator>> = true;

			template<json_options_t PolicyFlags, typename Allocator>
			inline constexpr bool
			  is_string_view_like_v<basic_json_value<PolicyFlags, Allocator>> = false;

			/// @brief The first member of the class jv whose name matches the JSON
			/// path component name, compared by json_path_compare.  The document's
			/// names are decoded first with options::AllowEscapedNames::yes
			template<json_options_t PolicyFlags, typename Allocator>
			[[nodiscard]] constexpr basic_json_value<PolicyFlags, Allocator>
			find_class_member_by_path( basic_json_value<PolicyFlags, Allocator> const &jv,
			                           daw::string_view name ) {
				if( jv.type( ) != JsonBaseParseTypes::Class ) {
					return basic_json_value<PolicyFlags, Allocator>{ };
				}
				auto const &parse_state = jv.m_parse_state;
				auto pos = daw::algorithm::find_if(
				  jv.begin( ), jv.end( ), [&]( auto const &jp ) {
					  assert( jp.name );
					  return json_path_compare(
					    name,
					    daw::string_view( std::data( *jp.name ), std::size( *jp.name ) ),
					    parse_state );
				  } );
				if( pos == jv.end( ) ) {
					return basic_json_value<PolicyFlags, Allocator>( );
				}
				return ( *pos ).value;
			}

			/// @brief jv.find_member( json_path ), except that with
			/// options::AllowEscapedNames::yes the document's member names are
			/// decoded before they are compared with the path.  For lookups whose
			/// parse flags come from the caller, as in the from_json path overloads.
			/// The path's syntax is the same either way
			template<json_options_t PolicyFlags, typename Allocator>
			[[nodiscard]] constexpr basic_json_value<PolicyFlags, Allocator>
			find_member_by_path( basic_json_value<PolicyFlags, Allocator> const &jv,
			                     daw::string_view json_path ) {
				using json_value_t = basic_json_value<PolicyFlags, Allocator>;
				if constexpr( json_value_t::ParseState::allow_escaped_names ) {
					return find_json_value_path(
					  jv, json_path, []( json_value_t const &v, daw::string_view name ) {
						  return find_class_member_by_path( v, name );
					  } );
				} else {
					return jv.find_member( json_path );
				}
			}
		} // namespace json_details
	} // namespace DAW_JSON_VER
} // namespace daw::json

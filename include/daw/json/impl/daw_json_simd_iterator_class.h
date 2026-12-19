// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/daw_json_simd_iterator_common.h"
#include "daw/json/impl/version.h"

#if defined( DAW_HAS_SIMD )

#include "daw/json/daw_json_link_types.h"
#include "daw/json/impl/daw_json_lexer_cursor.h"
#include "daw/json/impl/daw_json_location_info.h"
#include "daw/json/impl/daw_json_parse_class.h"
#include "daw/json/impl/daw_json_parse_value.h"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <type_traits>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details::simd_details {
			/// Whether a comma may come before the closing bracket of a class or of
			/// the array.  Trailing commas are always allowed, as in the scalar
			/// parser
			inline constexpr bool simd_class_allows_trailing_comma = true;

			/**
			 * Streaming stage 1 for class iteration.  The input is indexed a chunk at
			 * a time into a fixed buffer of structural offsets, see
			 * lexer_cursor::build_structural_chunk.  The events are the structural
			 * characters, the opening quote of each string and the first byte of each
			 * number or literal, so a string or scalar ends before the next event.
			 * Walking the buffer only branches on running out of a chunk, not on each
			 * block.
			 */
			struct simd_class_event_buffer {
				/// Blocks of input indexed by a refill.  On Apple silicon 64 blocks are
				/// 5% faster on kostya than 16, as classes are less often split
				/// between chunks, where the walk leaves its fast paths
#if defined( __aarch64__ )
				static constexpr std::size_t chunk_blocks = 64U;
#else
				static constexpr std::size_t chunk_blocks = 16U;
#endif
				/// Bytes of input indexed by a refill
				static constexpr std::size_t chunk_size =
				  chunk_blocks * lexer_cursor::block_size;
				static constexpr std::size_t capacity =
				  chunk_size + lexer_cursor::structural_index_padding;

				char const *chunk_first = nullptr;
				char const *next_chunk = nullptr;
				char const *last = nullptr;
				std::uint32_t position = 0U;
				std::uint32_t size = 0U;
				lexer_cursor::chunk_carry carry{ };
#if defined( __aarch64__ ) and defined( DAW_SIMD_HAS_FLATTEN_BITS_DENSE )
				// Whether the last run of blocks indexed was dense, see
				// build_structural_chunk_adaptive
				bool dense = false;
#endif
				// Only [0, size) is read, so it is not initialized
				std::uint32_t offsets[capacity];

				/// first must be outside of a string
				void reset( char const *first, char const *last_ptr ) {
					next_chunk = first;
					last = last_ptr;
					carry = { };
#if defined( __aarch64__ ) and defined( DAW_SIMD_HAS_FLATTEN_BITS_DENSE )
					dense = false;
#endif
					refill( );
				}

				/// Index the next chunk that has events.  At the end of the data the
				/// buffer holds only the end event
				DAW_ATTRIB_NOINLINE void refill( ) {
					position = 0U;
					while( next_chunk < last ) {
						auto const remaining =
						  static_cast<std::size_t>( last - next_chunk );
						auto const count = remaining < chunk_size ? remaining : chunk_size;
						chunk_first = next_chunk;
#if defined( __aarch64__ ) and defined( DAW_SIMD_HAS_FLATTEN_BITS_DENSE )
						size = lexer_cursor::build_structural_chunk_adaptive(
						  next_chunk, count, carry, offsets, dense );
#else
						size = lexer_cursor::build_structural_chunk(
						  next_chunk, count, carry, offsets );
#endif
						next_chunk += count;
						if( size != 0U ) {
							return;
						}
					}
					chunk_first = &end_event;
					offsets[0] = 0U;
					size = 1U;
				}

				/// The event of an exhausted buffer, a closing bracket outside of the
				/// data.  Skips end on it without checking for the end, and every
				/// other expected character differs from it
				static constexpr char end_event = ']';

				[[nodiscard]] static constexpr bool
				is_end( char const *event ) noexcept {
					return event == &end_event;
				}

				/// UnexpectedEndOfData when event is the end event, otherwise reason
				[[nodiscard]] static constexpr ErrorReason
				event_reason( char const *event, ErrorReason reason ) noexcept {
					return is_end( event ) ? ErrorReason::UnexpectedEndOfData : reason;
				}

				/// The current event, the end event once the data is exhausted
				[[nodiscard]] DAW_ATTRIB_INLINE char const *operator*( ) const {
					return chunk_first + offsets[position];
				}

				/// Move to the next event.  Past the end it stays on the end event
				DAW_ATTRIB_INLINE simd_class_event_buffer &operator++( ) {
					if( DAW_UNLIKELY( ++position == size ) ) {
						refill( );
					}
					return *this;
				}

				/// The current event, moving past it
				[[nodiscard]] DAW_ATTRIB_INLINE char const *take( ) {
					auto const event = operator*( );
					operator++( );
					return event;
				}

#if defined( __aarch64__ )
				/// Skip the members of a class from name, the name event of one that
				/// was taken, while they are in this chunk, checking what
				/// skip_class_tail does except for an unusual name, which it scans.
				/// Returns the closing brace, moving past it.  Otherwise returns
				/// nullptr with name and the position at the start of the member that
				/// was not finished, for skip_class_tail to read or report
				[[nodiscard]] DAW_ATTRIB_INLINE char const *
				skip_tail_members( char const *&name ) {
					auto const sz = size;
					auto const base = chunk_first;
					auto pos = position;
					auto member = name;
					auto member_pos = pos;
					for( ;; ) {
						member = name;
						member_pos = pos;
						// The colon, value, delimiter and next name or brace
						if( sz - pos < 4U or *name != '"' ) {
							break;
						}
						auto const colon = base + offsets[pos];
						if( *colon != ':' or colon[-1] != '"' or colon - 1 == name ) {
							break;
						}
						auto const value = *( base + offsets[pos + 1U] );
						pos += 2U;
						if( value == '{' or value == '[' ) {
							auto depth = std::size_t{ 1 };
							while( depth != 0U and pos != sz ) {
								auto const c = *( base + offsets[pos] );
								++pos;
								if( c == '{' or c == '[' ) {
									++depth;
								} else if( c == '}' or c == ']' ) {
									--depth;
								}
							}
							if( depth != 0U or pos == sz ) {
								break;
							}
						} else if( value == ',' or value == '}' or value == ']' or
						           value == ':' ) {
							break;
						}
						auto const delimiter = base + offsets[pos];
						if( *delimiter == '}' ) {
							position = pos;
							operator++( );
							return delimiter;
						}
						if( *delimiter != ',' or pos + 1U == sz ) {
							break;
						}
						name = base + offsets[pos + 1U];
						pos += 2U;
						if( *name == '}' and simd_class_allows_trailing_comma ) {
							position = pos - 1U;
							operator++( );
							return name;
						}
						if( pos == sz ) {
							break;
						}
					}
					name = member;
					position = member_pos;
					return nullptr;
				}
#endif

				/// Take events up to and including the closing bracket at depth 0,
				/// starting inside a container whose opening event was taken, and
				/// return it.  Strings and scalars are one event, so only brackets
				/// count.  The end event is a closing bracket, so the walk ends there
				/// too.  The position, size and chunk are kept in locals, so they stay
				/// in registers between refills
				[[nodiscard]] DAW_ATTRIB_INLINE char const *take_to_close( ) {
					auto pos = position;
					auto sz = size;
					auto base = chunk_first;
					auto depth = std::size_t{ 1 };
					while( true ) {
						auto const event = base + offsets[pos];
						if( DAW_UNLIKELY( ++pos == sz ) ) {
							refill( );
							pos = 0U;
							sz = size;
							base = chunk_first;
						}
						auto const c = *event;
						if( c == '{' or c == '[' ) {
							++depth;
						} else if( ( c == '}' or c == ']' ) and --depth == 0U ) {
							position = pos;
							return event;
						}
					}
				}
			};

			/// The whitespace of the lexer_cursor stage 1, 0x01 to 0x20
			[[nodiscard]] constexpr bool is_json_whitespace( char value ) noexcept {
				return static_cast<unsigned char>( value ) - 1U < 0x20U;
			}

			[[nodiscard]] constexpr char const *
			trim_value_right( char const *first, char const *last ) noexcept {
				while( last > first and is_json_whitespace( last[-1] ) ) {
					--last;
				}
				return last;
			}

			template<std::size_t N>
			[[nodiscard]] constexpr bool
			matches_literal( char const *first, char const *last,
			                 char const ( &literal )[N] ) noexcept {
				if( static_cast<std::size_t>( last - first ) != N - 1U ) {
					return false;
				}
				for( std::size_t n = 0; n < N - 1U; ++n ) {
					if( first[n] != literal[n] ) {
						return false;
					}
				}
				return true;
			}

			/// The name of the member whose opening quote is before name_first, with
			/// colon the event after it.  Stage 1 found the real closing quote, so
			/// escaped quotes need no handling here.  Like the scalar parser, names
			/// are compared as written, AllowEscapedNames is about the mapped names
			template<typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE daw::string_view
			scan_member_name( char const *name_first, char const *colon,
			                  ParseState const &parse_state ) {
				// Only whitespace is between the closing quote and the colon
				auto const name_last = trim_value_right( name_first, colon ) - 1;
				daw_json_assert_weak( name_last >= name_first and *name_last == '"',
				                      ErrorReason::InvalidMemberName,
				                      parse_state );
				return daw::string_view(
				  name_first, static_cast<std::size_t>( name_last - name_first ) );
			}

			/// The event after the value of a mapped member starting at value_first.
			/// The value is parsed and validated when the class is constructed, only
			/// the spelling of literals is checked here
			template<typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE char const *
			scan_mapped_value( char const *value_first,
			                   simd_class_event_buffer &events,
			                   ParseState const &parse_state ) {
				switch( *value_first ) {
				case '{':
				case '[': {
					auto const close = events.take_to_close( );
					daw_json_assert_weak( not simd_class_event_buffer::is_end( close ),
					                      ErrorReason::UnexpectedEndOfData,
					                      parse_state );
					return events.take( );
				}
				case 't':
				case 'f':
				case 'n': {
					auto const delimiter = events.take( );
					if constexpr( not ParseState::is_unchecked_input ) {
						auto const value_last = trim_value_right(
						  value_first,
						  simd_class_event_buffer::is_end( delimiter ) ? parse_state.last
						                                               : delimiter );
						switch( *value_first ) {
						case 't':
							daw_json_assert_weak(
							  matches_literal( value_first, value_last, "true" ),
							  ErrorReason::InvalidTrue,
							  parse_state );
							break;
						case 'f':
							daw_json_assert_weak(
							  matches_literal( value_first, value_last, "false" ),
							  ErrorReason::InvalidFalse,
							  parse_state );
							break;
						default:
							daw_json_assert_weak(
							  matches_literal( value_first, value_last, "null" ),
							  ErrorReason::InvalidNull,
							  parse_state );
							break;
						}
					}
					return delimiter;
				}
				default:
					// A string or a number ends before the next event
					return events.take( );
				}
			}

			/// With options::StrictSkipChecks::yes, check the spelling of the
			/// skipped number or literal at event, whose event has been taken, as the
			/// scalar checked skips do with skip_scalar_token_checked.  The next
			/// event, or the end of the data, bounds it.  A string is not checked
			template<typename ParseState>
			DAW_ATTRIB_INLINE void
			check_skipped_scalar_event( char const *event,
			                            simd_class_event_buffer const &events,
			                            ParseState const &value_state ) {
				if( *event == '"' ) {
					return;
				}
				auto const next = *events;
				auto const last =
				  simd_class_event_buffer::is_end( next ) ? value_state.last : next;
				(void)parse_policy_details::skip_scalar_token_checked(
				  event, last, value_state.copy( event ) );
			}

			/// Walk the events of the class or array at value_state.first, whose
			/// event has been taken, to its closing bracket, which is returned.  By
			/// default, like simdjson's On-Demand, only the depth is counted.  With
			/// options::StrictSkipChecks::yes the bracket kinds, member names, colons
			/// and commas are checked too, nesting at most
			/// DAW_JSON_STRICT_SKIP_MAX_DEPTH deep, and so is the spelling of the
			/// numbers and literals.  A string is one event and its spelling is not
			/// checked
			template<typename ParseState>
			[[nodiscard]] char const *
			skip_container_events( ParseState const &value_state,
			                       simd_class_event_buffer &events ) {
				if constexpr( ParseState::is_unchecked_input or
				              not ParseState::strict_skip_checks ) {
					auto const event = events.take_to_close( );
					if( DAW_UNLIKELY( simd_class_event_buffer::is_end( event ) ) ) {
						DAW_UNLIKELY_BRANCH
						daw_json_error(
						  false, ErrorReason::UnexpectedEndOfData, value_state );
					}
					return event;
				} else {
					enum class expect { first_item, item, separator };
					auto brackets = strict_skip_brackets{ };
					(void)brackets.push( *value_state.first == '{' );
					auto state = expect::first_item;
					while( true ) {
						auto event = events.take( );
						daw_json_assert_weak( not simd_class_event_buffer::is_end( event ),
						                      ErrorReason::UnexpectedEndOfData,
						                      value_state );
						auto c = *event;
						auto const in_class = brackets.in_class( );
						if( state == expect::separator and c == ',' ) {
							state = expect::item;
							continue;
						}
						if( c == '}' or c == ']' ) {
							daw_json_assert_weak( state != expect::item or
							                        simd_class_allows_trailing_comma,
							                      ErrorReason::TrailingComma,
							                      value_state );
							daw_json_assert_weak( c == ( in_class ? '}' : ']' ),
							                      ErrorReason::InvalidBracketing,
							                      value_state );
							if( brackets.pop( ) ) {
								return event;
							}
							state = expect::separator;
							continue;
						}
						daw_json_assert_weak( state != expect::separator,
						                      ErrorReason::ExpectedTokenNotFound,
						                      value_state );
						if( in_class ) {
							daw_json_assert_weak(
							  c == '"', ErrorReason::InvalidMemberName, value_state );
							auto const colon = events.take( );
							daw_json_assert_weak(
							  *colon == ':',
							  simd_class_event_buffer::event_reason(
							    colon, ErrorReason::InvalidMemberName ),
							  value_state );
							event = events.take( );
							daw_json_assert_weak( not simd_class_event_buffer::is_end( event ),
							                      ErrorReason::UnexpectedEndOfData,
							                      value_state );
							c = *event;
						}
						state = expect::separator;
						switch( c ) {
						case '{':
						case '[': {
							auto const pushed = brackets.push( c == '{' );
							daw_json_assert_weak(
							  pushed, ErrorReason::MaxDepthExceeded, value_state );
						}
							state = expect::first_item;
							break;
						case ',':
						case ':':
						case '}':
						case ']':
							daw_json_error(
							  true, ErrorReason::InvalidStartOfValue, value_state );
						default:
							// A string, number or literal
							check_skipped_scalar_event( event, events, value_state );
							break;
						}
					}
				}
			}

			/// Skip a member value that is not parsed and return the event after
			/// it, see skip_container_events
			template<typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE char const *
			skip_unmapped_value( ParseState const &value_state,
			                     simd_class_event_buffer &events ) {
				auto const c = *value_state.first;
				if( c == '{' or c == '[' ) {
					(void)skip_container_events( value_state, events );
				} else if constexpr( not ParseState::is_unchecked_input and
				                     ParseState::strict_skip_checks ) {
					check_skipped_scalar_event( value_state.first, events, value_state );
				}
				return events.take( );
			}

#if defined( __aarch64__ )
			/// Whether Value, a number or bool, is never in a string.  Types without
			/// the option are not literals that may be
			template<typename Value, typename = void>
			inline constexpr bool literal_never_as_string_v = true;

			template<typename Value>
			inline constexpr bool literal_never_as_string_v<
			  Value, std::void_t<decltype( Value::literal_as_string )>> =
			  Value::literal_as_string == options::LiteralAsStringOpt::Never;
#endif

			template<typename JsonMemberList>
			struct simd_class_parser;

			template<typename... JsonMembers>
			struct simd_class_parser<json_member_list<JsonMembers...>> {
				// Members are parsed from the positions found by one scan of the
				// class, the members they depend on are not looked up
				static_assert( not( has_class_dependent_v<JsonMembers> or ... ),
				               "json_simd_block_iterator does not support members that "
				               "depend on another member, like tagged variants and "
				               "sized arrays.  Use json_array_iterator for these "
				               "classes" );

				/// How many members, from the first, are mapped as numbers.  Nullable
				/// and custom members are not counted
				[[nodiscard]] static DAW_CONSTEVAL std::size_t
				leading_number_count( ) {
					bool const is_number[] = {
					  ( JsonMembers::expected_type == JsonParseTypes::Real or
					    JsonMembers::expected_type == JsonParseTypes::Signed or
					    JsonMembers::expected_type == JsonParseTypes::Unsigned )... };
					std::size_t result = 0;
					while( result < sizeof...( JsonMembers ) and is_number[result] ) {
						++result;
					}
					return result;
				}

				template<typename ParseState>
				using locations_type =
				  decltype( make_locations_info<ParseState, JsonMembers...>( ) );

				template<typename ParseState>
				[[nodiscard]] static constexpr locations_type<ParseState>
				make_locations( ) {
					return make_locations_info<ParseState, JsonMembers...>( );
				}

#if defined( __aarch64__ )
				/// How many of the leading number members construct_class reads from
				/// the positions scan_class saved, those parse_member scans with the
				/// zero-terminated policy
				template<typename ParseState>
				[[nodiscard]] static DAW_CONSTEVAL std::size_t fast_number_count( ) {
					if constexpr( ParseState::is_zero_terminated_string or
					              ParseState::is_unchecked_input or
					              ParseState::has_allocator ) {
						return 0;
					} else {
						return leading_number_count( );
					}
				}

				template<std::size_t N>
				struct fast_numbers {
					// The delimiter after the value of leading member n
					char const *delimiters[N]{ };
					// The leading members located by the first loop of scan_class
					std::size_t count = 0;
				};
				struct no_fast_numbers {};

				template<typename ParseState>
				using scanned_type =
				  std::conditional_t<( fast_number_count<ParseState>( ) > 0 ),
				                     fast_numbers<( fast_number_count<ParseState>( ) > 0
				                                      ? fast_number_count<ParseState>( )
				                                      : 1 )>,
				                     no_fast_numbers>;
#endif

				/// Record where the members of the class whose opening brace is
				/// parse_state.first start, the brace's event was taken from events.
				/// Returns one past the closing brace.  Members not mapped, and repeats
				/// of mapped ones, are skipped, see skip_container_events
				template<typename JsonClass, typename ParseState>
				[[nodiscard]] static char const *
				scan_class( ParseState &parse_state,
				            locations_type<ParseState> &locations,
#if defined( __aarch64__ )
				            scanned_type<ParseState> &scanned,
#endif
				            simd_class_event_buffer &events ) {
					using result_t = json_result_t<JsonClass>;
					DAW_CPP23_STATIC_LOCAL constexpr bool must_exist =
					  all_json_members_must_exist_v<result_t, ParseState>;

					auto const class_first = parse_state.first;
					auto const last = parse_state.last;
					// The end event, a ']', fails each of the checks below, which only
					// look at it to name the error
					using events_t = simd_class_event_buffer;
					// The mapped members located so far.  Once all are, the rest of the
					// class is skipped by skip_class_tail
					auto found = std::size_t{ 0 };
					// Consume the leading numeric members directly from this chunk while
					// they are in mapped order.  An event must remain after the comma,
					// so that position stays below size.  What it is gets checked by
					// the next iteration or the loop below
					DAW_CPP23_STATIC_LOCAL constexpr std::size_t number_count =
					  leading_number_count( );
					if constexpr( number_count != 0U ) {
						for( std::size_t n = 0;
						     n < number_count and events.size - events.position > 4U;
						     ++n ) {
							auto const offsets = events.offsets + events.position;
							auto const key = events.chunk_first + offsets[0];
							auto const colon = events.chunk_first + offsets[1];
							auto const value = events.chunk_first + offsets[2];
							auto const delimiter = events.chunk_first + offsets[3];
							auto const name = locations.name( n );
							if( *key != '"' or *colon != ':' or
							    colon - key !=
							      static_cast<std::ptrdiff_t>( name.size( ) + 2 ) or
							    colon[-1] != '"' or
							    not names_equal( daw::string_view( key + 1, name.size( ) ),
							                     name ) or
							    ( *value != '-' and parse_digit( *value ) >= 10U ) or
							    *delimiter != ',' ) {
								break;
							}
							if constexpr( not simd_class_allows_trailing_comma ) {
								// The loop below reports the trailing comma
								if( events.chunk_first[offsets[4]] == '}' ) {
									break;
								}
							}
							locations[n].set_range(
							  ParseState( value, last, class_first, last ) );
#if defined( __aarch64__ )
							if constexpr( fast_number_count<ParseState>( ) != 0U ) {
								scanned.delimiters[n] = delimiter;
							}
#endif
							events.position += 4U;
							++found;
						}
#if defined( __aarch64__ )
						if constexpr( fast_number_count<ParseState>( ) != 0U ) {
							scanned.count = found;
						}
#endif
					}
#if defined( __aarch64__ )
					(void)scanned;
					// The other members in mapped order are located in one step each,
					// while they are in this chunk.  Any member qualifies, its value is
					// parsed when the class is constructed.  A container, or anything
					// unusual, is left to the loop below.  9-12% faster with Apple
					// silicon on classes of strings, bools or nullables, not measured
					// elsewhere
					found =
					  step_members<ParseState>( locations, events, class_first, last, found );
#endif
					auto event = events.take( );
					while( true ) {
						if( *event == '}' ) {
							break;
						}
						if( found == sizeof...( JsonMembers ) ) {
							event = skip_class_tail<must_exist>(
							  event, parse_state, class_first, events );
							break;
						}
						daw_json_assert_weak(
						  *event == '"',
						  events_t::event_reason( event, ErrorReason::InvalidMemberName ),
						  parse_state );
						auto const colon = events.take( );
						daw_json_assert_weak(
						  *colon == ':',
						  events_t::event_reason( colon, ErrorReason::InvalidMemberName ),
						  parse_state );
						auto const name = scan_member_name( event + 1, colon, parse_state );
						auto const value_first = events.take( );
						daw_json_assert_weak(
						  *value_first != ',' and *value_first != '}' and
						    *value_first != ']' and *value_first != ':',
						  events_t::event_reason( value_first,
						                          ErrorReason::InvalidStartOfValue ),
						  parse_state );

						auto const name_pos = locations.template find_name<0>( name );
						char const *delimiter = nullptr;
						if( name_pos < locations.size( ) and
						    locations[name_pos].missing( ) ) {
							locations[name_pos].set_range(
							  ParseState( value_first, last, class_first, last ) );
							++found;
							delimiter = scan_mapped_value( value_first, events, parse_state );
						} else {
							if constexpr( must_exist ) {
								daw_json_error( true, ErrorReason::UnknownMember, parse_state );
							}
							delimiter = skip_unmapped_value(
							  ParseState( value_first, last, class_first, last ), events );
						}

						if( *delimiter == '}' ) {
							event = delimiter;
							break;
						}
						daw_json_assert_weak(
						  *delimiter == ',',
						  events_t::event_reason( delimiter,
						                          ErrorReason::ExpectedTokenNotFound ),
						  parse_state );
						event = events.take( );
						if( *event == '}' ) {
							daw_json_assert_weak( simd_class_allows_trailing_comma,
							                      ErrorReason::TrailingComma,
							                      parse_state );
							break;
						}
					}
					return event + 1;
				}

			private:
#if defined( __aarch64__ )
				/// How step_members checks the first byte of a member's value: a digit
				/// or '-' for a number, a quote for a string, anything that is not a
				/// container or structural for the others, with literals spelled
				/// correctly
				enum class step_kind : unsigned char { number, string, other };

				template<typename Value>
				static constexpr step_kind step_kind_v =
				  ( Value::expected_type == JsonParseTypes::Real or
				    Value::expected_type == JsonParseTypes::Signed or
				    Value::expected_type == JsonParseTypes::Unsigned ) and
				      literal_never_as_string_v<Value>
				    ? step_kind::number
				  : Value::expected_type == JsonParseTypes::StringRaw or
				      Value::expected_type == JsonParseTypes::StringEscaped or
				      Value::expected_type == JsonParseTypes::StringInsitu
				    ? step_kind::string
				    : step_kind::other;

				static constexpr step_kind step_kinds[] = {
				  step_kind_v<without_name<JsonMembers>>... };

				/// Locate the members from member n, in mapped order, while each is
				/// spelled exactly, with its colon right after the closing quote, has a
				/// value its step_kind allows, and is followed by a comma, or by the
				/// closing brace.  The event after the delimiter must be in the chunk.
				/// Returns how many are located, n included, with the position at the
				/// next member's name or at the closing brace.  A member that was not
				/// located is read by the scan_class loop
				template<typename ParseState>
				[[nodiscard]] DAW_ATTRIB_INLINE static std::size_t
				step_members( locations_type<ParseState> &locations,
				              simd_class_event_buffer &events, char const *class_first,
				              char const *last, std::size_t n ) {
					auto const base = events.chunk_first;
					auto const offsets = +events.offsets;
					auto const sz = events.size;
					auto pos = events.position;
					for( ; n < sizeof...( JsonMembers ); ++n ) {
						// The name, colon, value, delimiter and the event after it
						if( sz - pos <= 4U ) {
							break;
						}
						auto const key = base + offsets[pos];
						auto const colon = base + offsets[pos + 1U];
						auto const value = base + offsets[pos + 2U];
						auto const delimiter = base + offsets[pos + 3U];
						auto const name = locations.name( n );
						if( *key != '"' or *colon != ':' or
						    colon - key != static_cast<std::ptrdiff_t>( name.size( ) + 2 ) or
						    colon[-1] != '"' or
						    not names_equal( daw::string_view( key + 1, name.size( ) ),
						                     name ) ) {
							break;
						}
						auto const c = *value;
						auto const kind = step_kinds[n];
						if( kind == step_kind::number ) {
							if( c != '-' and parse_digit( c ) >= 10U ) {
								break;
							}
						} else if( kind == step_kind::string ) {
							if( c != '"' ) {
								break;
							}
						} else {
							if( c == '{' or c == '[' or c == ',' or c == '}' or c == ']' or
							    c == ':' ) {
								break;
							}
							if constexpr( not ParseState::is_unchecked_input ) {
								// As scan_mapped_value does
								if( c == 't' or c == 'f' or c == 'n' ) {
									auto const value_last = trim_value_right( value, delimiter );
									if( not( c == 't'   ? matches_literal( value, value_last, "true" )
									         : c == 'f' ? matches_literal( value, value_last, "false" )
									                    : matches_literal( value, value_last, "null" ) ) ) {
										break;
									}
								}
							}
						}
						if( *delimiter == ',' ) {
							locations[n].set_range( ParseState( value, last, class_first, last ) );
							pos += 4U;
							continue;
						}
						if( *delimiter == '}' ) {
							locations[n].set_range( ParseState( value, last, class_first, last ) );
							pos += 3U;
							++n;
						}
						break;
					}
					events.position = pos;
					return n;
				}
#endif

				/// Skip the members left in the class once every mapped member has been
				/// located, from event, the event of the next member's name, to the
				/// closing brace, which is returned.  The checks are those of the
				/// scan_class loop, whose members would all be skipped now, without
				/// looking up the names
				template<bool MustExist, typename ParseState>
				[[nodiscard]] static char const *
				skip_class_tail( char const *event, ParseState const &parse_state,
				                 char const *class_first,
				                 simd_class_event_buffer &events ) {
					using events_t = simd_class_event_buffer;
					auto const last = parse_state.last;
#if defined( __aarch64__ )
					// The members are skipped in one loop while they are in the chunk.
					// 3% faster on kostya with Apple silicon, not measured elsewhere
					if constexpr( not MustExist and
					              ( ParseState::is_unchecked_input or
					                not ParseState::strict_skip_checks ) ) {
						if( auto const close = events.skip_tail_members( event ) ) {
							return close;
						}
					}
#endif
					while( true ) {
						daw_json_assert_weak(
						  *event == '"',
						  events_t::event_reason( event, ErrorReason::InvalidMemberName ),
						  parse_state );
						auto const colon = events.take( );
						daw_json_assert_weak(
						  *colon == ':',
						  events_t::event_reason( colon, ErrorReason::InvalidMemberName ),
						  parse_state );
						// Usually the closing quote is right before the colon
						if( DAW_UNLIKELY( colon[-1] != '"' or colon - 1 == event ) ) {
							(void)scan_member_name( event + 1, colon, parse_state );
						}
						auto const value_first = events.take( );
						daw_json_assert_weak(
						  *value_first != ',' and *value_first != '}' and
						    *value_first != ']' and *value_first != ':',
						  events_t::event_reason( value_first,
						                          ErrorReason::InvalidStartOfValue ),
						  parse_state );
						if constexpr( MustExist ) {
							daw_json_error( true, ErrorReason::UnknownMember, parse_state );
						}
						auto const delimiter = skip_unmapped_value(
						  ParseState( value_first, last, class_first, last ), events );
						if( *delimiter == '}' ) {
							return delimiter;
						}
						daw_json_assert_weak(
						  *delimiter == ',',
						  events_t::event_reason( delimiter,
						                          ErrorReason::ExpectedTokenNotFound ),
						  parse_state );
						event = events.take( );
						if( *event == '}' ) {
							daw_json_assert_weak( simd_class_allows_trailing_comma,
							                      ErrorReason::TrailingComma,
							                      parse_state );
							return event;
						}
					}
				}

				/// After a number or literal that is a member's value only the next
				/// member or the end of the class can come.  The scalar parsers also
				/// end it at a 0x00, as it can be the end of the data, and one that is
				/// given away unparsed is not checked by them.  The scan found the
				/// closing brace, so there is a byte to look at
				template<typename ParseState>
				DAW_ATTRIB_INLINE static constexpr void
				check_member_end( ParseState &parse_state ) {
					if constexpr( not ParseState::is_unchecked_input ) {
						parse_state.trim_left( );
						daw_json_assert_weak( *parse_state.first == ',' or
						                        *parse_state.first == '}',
						                      ErrorReason::InvalidEndOfValue,
						                      parse_state );
					}
				}

				template<typename JsonMember, typename ParseState, typename Location>
				[[nodiscard]] static constexpr json_result_t<JsonMember>
				parse_member( ParseState &parse_state, Location const &location ) {
					auto member_state = [&] {
						if constexpr( ParseState::has_allocator ) {
							return location.template get_range<ParseState>( ).with_allocator(
							  parse_state );
						} else {
							return location.template get_range<ParseState>( );
						}
					}( );
					if( member_state.is_null( ) ) {
						// A missing member, which may be nullable
						return parse_class_member_impl<JsonMember, false>(
						  parse_state, find_result<ParseState>{ member_state, true } );
					}
					constexpr auto type = JsonMember::expected_type;
					if constexpr( ( type == JsonParseTypes::Real or
					                type == JsonParseTypes::Signed or
					                type == JsonParseTypes::Unsigned ) and
					              not ParseState::is_zero_terminated_string and
					              not ParseState::is_unchecked_input and
					              not ParseState::has_allocator ) {
						// The scan found the closing brace of the class, so a ',' or '}' in
						// the data follows every member value.  Like from_json_simd, a
						// number is scanned with the zero-terminated policy up to that
						// non-digit without checking for the end of the data
						using number_state = zstring_policy_t<ParseState>;
						auto state = number_state( member_state.first,
						                           member_state.last,
						                           member_state.class_first,
						                           member_state.class_last,
						                           member_state.counter );
						auto result =
						  parse_value<without_name<JsonMember>, false, type>( state );
						check_member_end( state );
						return result;
					} else if constexpr( type == JsonParseTypes::Real or
					                     type == JsonParseTypes::Signed or
					                     type == JsonParseTypes::Unsigned or
					                     type == JsonParseTypes::Null or
					                     type == JsonParseTypes::Variant ) {
						auto const c = *member_state.first;
						auto result =
						  parse_value<without_name<JsonMember>, false, type>( member_state );
						// The events after the others were checked by the scan
						if( c != '"' and c != '{' and c != '[' ) {
							check_member_end( member_state );
						}
						return result;
					} else if constexpr( ( type == JsonParseTypes::Custom or
					                       type == JsonParseTypes::Unknown ) and
					                     not ParseState::is_unchecked_input ) {
						// Before it is parsed, the result may not be movable
						auto const c = *member_state.first;
						if( c != '"' and c != '{' and c != '[' ) {
							auto after = member_state;
							(void)skip_value<true>( after );
							check_member_end( after );
						}
						// The value is parsed in place, as the scalar parser does for a
						// member in order
						return parse_value<without_name<JsonMember>, false, type>(
						  member_state );
					} else {
						return parse_value<without_name<JsonMember>, false, type>(
						  member_state );
					}
				}

#if defined( __aarch64__ )
				/// Member I.  A leading number located by the first loop of scan_class
				/// is parsed from its position, with the end checked against the
				/// delimiter found then.  6.6% faster on kostya with Apple silicon,
				/// not measured elsewhere.  Parsing it in scan_class instead was
				/// slower
				template<std::size_t I, typename ParseState>
				[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<
				  std::tuple_element_t<I, std::tuple<JsonMembers...>>>
				member_value( ParseState &parse_state,
				              locations_type<ParseState> const &locations,
				              scanned_type<ParseState> const &scanned ) {
					using member_t = std::tuple_element_t<I, std::tuple<JsonMembers...>>;
					if constexpr( I < fast_number_count<ParseState>( ) ) {
						if( DAW_LIKELY( I < scanned.count ) ) {
							auto const &location = locations[I];
							using number_state = zstring_policy_t<ParseState>;
							auto state = number_state( location.first,
							                           location.last,
							                           location.class_first,
							                           location.class_last );
							auto result = parse_value<without_name<member_t>, false,
							                          member_t::expected_type>( state );
							if( state.first != scanned.delimiters[I] ) {
								check_member_end( state );
							}
							return result;
						}
					}
					return parse_member<member_t>( parse_state, locations[I] );
				}
#endif

				template<typename JsonClass, typename ParseState, std::size_t... Is>
				[[nodiscard]] static constexpr json_result_t<JsonClass>
				construct_class_impl( ParseState &parse_state,
				                      locations_type<ParseState> const &locations,
#if defined( __aarch64__ )
				                      scanned_type<ParseState> const &scanned,
#endif
				                      std::index_sequence<Is...> ) {
					using result_t = json_result_t<JsonClass>;
					using constructor_t = json_constructor_t<JsonClass>;
					if constexpr( should_construct_explicitly_v<constructor_t,
					                                            result_t,
					                                            ParseState> ) {
#if defined( __aarch64__ )
						return result_t{
						  member_value<Is>( parse_state, locations, scanned )... };
#else
						return result_t{
						  parse_member<JsonMembers>( parse_state, locations[Is] )... };
#endif
					} else {
#if defined( __aarch64__ )
						return construct_value_tp<result_t, constructor_t>(
						  parse_state,
						  fwd_pack{ member_value<Is>( parse_state, locations, scanned )... } );
#else
						return construct_value_tp<result_t, constructor_t>(
						  parse_state,
						  fwd_pack{
						    parse_member<JsonMembers>( parse_state, locations[Is] )... } );
#endif
					}
				}

			public:
				template<typename JsonClass, typename ParseState>
				[[nodiscard]] static constexpr json_result_t<JsonClass>
				construct_class( ParseState &parse_state,
				                 locations_type<ParseState> const &locations
#if defined( __aarch64__ )
				                 ,
				                 scanned_type<ParseState> const &scanned
#endif
				                 ) {
					return construct_class_impl<JsonClass>(
					  parse_state,
					  locations,
#if defined( __aarch64__ )
					  scanned,
#endif
					  std::index_sequence_for<JsonMembers...>{ } );
				}
			};

			template<>
			struct simd_class_parser<json_member_list<>> {
				struct empty_locations {};

				template<typename ParseState>
				using locations_type = empty_locations;

#if defined( __aarch64__ )
				template<typename ParseState>
				using scanned_type = empty_locations;
#endif

				template<typename ParseState>
				[[nodiscard]] static constexpr locations_type<ParseState>
				make_locations( ) {
					return { };
				}

				template<typename JsonClass, typename ParseState>
				[[nodiscard]] static char const *
				scan_class( ParseState &parse_state, empty_locations &,
#if defined( __aarch64__ )
				            empty_locations &,
#endif
				            simd_class_event_buffer &events ) {
					using result_t = json_result_t<JsonClass>;
					if constexpr( all_json_members_must_exist_v<result_t, ParseState> ) {
						auto const event = events.take( );
						daw_json_assert_weak(
						  *event == '}',
						  simd_class_event_buffer::event_reason(
						    event, ErrorReason::UnknownMember ),
						  parse_state );
						return event + 1;
					} else {
						// Every member is skipped, see skip_container_events
						return skip_container_events( parse_state, events ) + 1;
					}
				}

				template<typename JsonClass, typename ParseState>
				[[nodiscard]] static constexpr json_result_t<JsonClass>
				construct_class( ParseState &parse_state, empty_locations const &
#if defined( __aarch64__ )
				                 ,
				                 empty_locations const &
#endif
				                 ) {
					using result_t = json_result_t<JsonClass>;
					using constructor_t = json_constructor_t<JsonClass>;
					if constexpr( should_construct_explicitly_v<constructor_t,
					                                            result_t,
					                                            ParseState> ) {
						return result_t{ };
					} else {
						return construct_value_tp<result_t, constructor_t>( parse_state,
						                                                    fwd_pack{ } );
					}
				}
			};

			template<typename Locations, typename Scanned = void>
			struct simd_class_value_state {
				char const *first = nullptr;
				char const *last = nullptr;
				Locations locations;
#if defined( __aarch64__ )
				Scanned scanned{ };
#endif
			};

			template<typename JsonMember, typename CharT, auto... PolicyFlags>
			class json_simd_block_iterator_class {
				static_assert( JsonMember::underlying_json_type ==
				               JsonBaseParseTypes::Class );
				static_assert(
				  std::is_same_v<CharT, char>,
				  "SIMD class iteration currently supports char input only" );

				using ParseState = TryDefaultParsePolicy<BasicParsePolicy<
				  options::details::make_parse_flags<PolicyFlags...>( ).value>>;
				using parser_type =
				  simd_class_parser<typename JsonMember::json_member_list>;
				using locations_type =
				  typename parser_type::template locations_type<ParseState>;
#if defined( __aarch64__ )
				// What scan_class saves for construct_class besides the locations
				using scanned_type =
				  typename parser_type::template scanned_type<ParseState>;
				using value_state_type =
				  simd_class_value_state<locations_type, scanned_type>;
#else
				using value_state_type = simd_class_value_state<locations_type>;
#endif

			public:
				using json_member = JsonMember;
				using value_type = typename json_member::parse_to_t;
				using reference = value_type;
				using pointer = void;
				using difference_type = std::ptrdiff_t;
				using iterator_category = std::input_iterator_tag;

			private:
				// nullptr once the closing bracket of the array was taken
				char const *m_first = nullptr;
				char const *m_last = nullptr;
				bool m_previous_value = false;
				value_state_type m_current{
				  nullptr,
				  nullptr,
				  parser_type::template make_locations<ParseState>( ) };
				simd_class_event_buffer m_events;

				void move_to_next_value( ) {
					m_current.first = nullptr;
					m_current.last = nullptr;
					if( m_first == nullptr ) {
						return;
					}
					using events_t = simd_class_event_buffer;
					auto const error_state = ParseState( m_first, m_last );
					// Whether event closes the array.  The end event is a ']' too, the
					// data ended before the array did
					auto const closes_array = [&]( char const *e ) {
						if( *e != ']' ) {
							return false;
						}
						daw_json_assert_weak( not events_t::is_end( e ),
						                      ErrorReason::UnexpectedEndOfData,
						                      error_state );
						return true;
					};
					auto event = m_events.take( );
					if( m_previous_value ) {
						if( closes_array( event ) ) {
							m_first = nullptr;
							return;
						}
						daw_json_assert_weak(
						  *event == ',',
						  events_t::event_reason( event, ErrorReason::InvalidEndOfValue ),
						  error_state );
						event = m_events.take( );
						if( closes_array( event ) ) {
							daw_json_assert_weak( simd_class_allows_trailing_comma,
							                      ErrorReason::TrailingComma,
							                      error_state );
							m_first = nullptr;
							return;
						}
					} else if( closes_array( event ) ) {
						m_first = nullptr;
						return;
					}

					// event is in the data, the end event is a ']'
					auto parse_state = ParseState( event, m_last );
					daw_json_assert_weak(
					  *event == '{', ErrorReason::InvalidClassStart, parse_state );
					m_current.first = event;
					m_current.locations =
					  parser_type::template make_locations<ParseState>( );
#if defined( __aarch64__ )
					m_current.last = parser_type::template scan_class<JsonMember>(
					  parse_state, m_current.locations, m_current.scanned, m_events );
#else
					m_current.last = parser_type::template scan_class<JsonMember>(
					  parse_state, m_current.locations, m_events );
#endif
					m_previous_value = true;
				}

			public:
				json_simd_block_iterator_class( ) = default;

				explicit json_simd_block_iterator_class( std::string_view document )
				  : m_first( document.data( ) )
				  , m_last( std::next( document.data( ), static_cast<std::ptrdiff_t>(
				                                           document.size( ) ) ) ) {
					// An empty document is not an array either
					daw_json_assert_weak( m_first != m_last, ErrorReason::InvalidArrayStart );
					auto parse_state = ParseState( m_first, m_last );
					parse_state.trim_left( );
					daw_json_assert_weak( parse_state.is_opening_bracket_checked( ),
					                      ErrorReason::InvalidArrayStart,
					                      parse_state );
					parse_state.remove_prefix( );
					m_first = parse_state.data( );
					// Even with no data left the closing bracket is looked for
					m_events.reset( m_first, m_last );
					move_to_next_value( );
				}

				explicit json_simd_block_iterator_class( std::string_view document,
				                                         daw::string_view start_path )
				  : json_simd_block_iterator_class(
				      find_array_range<ParseState>( document, start_path ) ) {}

				[[nodiscard]] reference operator*( ) const {
					auto parse_state = ParseState( m_current.first, m_current.last );
					parse_state.first = m_current.last;
#if defined( __aarch64__ )
					return parser_type::template construct_class<json_member>(
					  parse_state, m_current.locations, m_current.scanned );
#else
					return parser_type::template construct_class<json_member>(
					  parse_state, m_current.locations );
#endif
				}

				json_simd_block_iterator_class &operator++( ) {
					move_to_next_value( );
					return *this;
				}

				void operator++( int ) {
					(void)operator++( );
				}

				[[nodiscard]] explicit operator bool( ) const noexcept {
					return m_current.first != nullptr;
				}

				[[nodiscard]] json_simd_block_iterator_class begin( ) const {
					return *this;
				}

				[[nodiscard]] static json_simd_block_iterator_class end( ) noexcept {
					return { };
				}

				friend bool
				operator==( json_simd_block_iterator_class const &lhs,
				            json_simd_block_iterator_class const &rhs ) noexcept {
					auto const lhs_at_end = not lhs;
					auto const rhs_at_end = not rhs;
					if( lhs_at_end or rhs_at_end ) {
						return lhs_at_end == rhs_at_end;
					}
					return lhs.m_current.first == rhs.m_current.first;
				}

				friend bool
				operator!=( json_simd_block_iterator_class const &lhs,
				            json_simd_block_iterator_class const &rhs ) noexcept {
					return not( lhs == rhs );
				}
			};
		} // namespace json_details::simd_details
	} // namespace DAW_JSON_VER
} // namespace daw::json

#endif

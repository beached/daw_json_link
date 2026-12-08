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
#include "daw/json/impl/daw_json_assert.h"
#include "daw/json/impl/daw_json_parse_iso8601_utils.h"
#include "daw/json/impl/daw_json_serialize_options_impl.h"
#include "daw/json/impl/daw_json_serialize_policy.h"
#include "daw/json/impl/daw_json_serialize_string_simd.h"
#include "daw/json/impl/daw_json_value.h"

#include <daw/daw_algorithm.h>
#include <daw/daw_arith_traits.h>
#include <daw/daw_attributes.h>
#include <daw/daw_callable.h>
#include <daw/daw_constant.h>
#include <daw/daw_cpp_feature_check.h>
#include <daw/daw_cxmath.h>
#include <daw/daw_enable_requires.h>
#include <daw/daw_likely.h>
#include <daw/daw_move.h>
#include <daw/daw_simple_array.h>
#include <daw/daw_traits.h>
#include <daw/daw_utility.h>
#include <daw/daw_visit.h>
#include <daw/third_party/dragonbox/dragonbox.h>
#include <daw/traits/daw_traits_is_explicitly_convertible.h>

#include <array>
#if defined( DAW_HAS_CPP20_CONCEPTS )
#include <concepts>
#endif
#include <cstddef>
#include <cstdint>
#include <daw/stdinc/move_fwd_exch.h>
#include <daw/stdinc/tuple_traits.h>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details {
			template<options::FPOutputFormat fp_output_format,
			         unsigned Precision = daw::max_value<unsigned>, typename Real,
			         typename WriteableType>
			constexpr WriteableType to_chars( Real const &value,
			                                  WriteableType out_it );
		} // namespace json_details

		namespace json_details::to_strings {
			using std::to_string;
			// Need to use ADL to_string in unevaluated contexts.  Limiting to it's
			// own namespace
			template<typename T>
			[[nodiscard]] static constexpr auto to_string( std::optional<T> const &v )
			  -> decltype( to_string( *v ) ) {
				if( not has_value( v ) ) {
					return { "null" };
				}
				return to_string( *v );
			}

			DAW_JSON_MAKE_REQ_TRAIT( has_to_string_v,
			                         to_string( std::declval<T>( ) ) );

		} // namespace json_details::to_strings
		namespace json_details {
			DAW_JSON_MAKE_REQ_TRAIT(
			  has_from_string_v, from_string( std::declval<daw::tag_t<T>>( ),
			                                  std::declval<std::string_view>( ) ) );

			DAW_JSON_MAKE_REQ_TRAIT(
			  has_ostream_op_v, operator<<( std::declval<std::stringstream &>( ),
			                                std::declval<T const &>( ) ) );

			DAW_JSON_MAKE_REQ_TRAIT(
			  has_istream_op_v, operator>>( std::declval<std::stringstream &>( ),
			                                std::declval<T const &>( ) ) );
		} // namespace json_details

		/***
		 * This is the default ToJsonConverter for json_custom. By default is will
		 * return the stringified version of the value if, to_string( T ) exists.
		 * Otherwise it will fallback to an std::ostream converter for T if it
		 * exists.
		 * @tparam T type of value to convert to a string
		 */
		template<typename T>
		struct default_to_json_converter_t {
			template<typename U>
			[[nodiscard]] static std::string use_stream( U const &v ) {
				std::stringstream ss{ };
				ss << v;
				return std::move( ss ).str( );
			}

			template<typename U>
			[[nodiscard]] DAW_JSON_CPP23_STATIC_CALL_OP constexpr auto
			operator( )( U const &value ) DAW_JSON_CPP23_STATIC_CALL_OP_CONST {
				if constexpr( json_details::is_string_view_like_v<U> ) {
					return std::string_view( std::data( value ), std::size( value ) );
				} else if constexpr( json_details::to_strings::has_to_string_v<U> ) {
					using json_details::to_strings::to_string;
					return to_string( value );
				} else if constexpr( json_details::has_ostream_op_v<U> ) {
					return use_stream( value );
				} else if constexpr( std::is_convertible_v<U, std::string_view> ) {
					return static_cast<std::string_view>( value );
				} else if constexpr( std::is_convertible_v<U, std::string> ) {
					return static_cast<std::string>( value );
				} else if constexpr( daw::is_arithmetic_v<U> ) {
					return to_string( value );
				} else if constexpr( std::is_enum_v<U> ) {
					return to_string( static_cast<std::underlying_type_t<U>>( value ) );
				} else if constexpr( concepts::is_nullable_value_v<U> ) {
					using value_type = concepts::nullable_value_type_t<U>;
					if constexpr( json_details::is_string_view_like_v<value_type> ) {
						if constexpr( std::is_reference_v<DAW_TYPEOF(
						                concepts::nullable_value_read( value ) )> ) {
							if( concepts::nullable_value_has_value( value ) ) {
								return daw::string_view(
								  concepts::nullable_value_read( value ) );
							}
							return daw::string_view( "null" );
						} else {
							if( concepts::nullable_value_has_value( value ) ) {
								auto const &v = concepts::nullable_value_read( value );
								return std::string( std::data( v ), std::size( v ) );
							}
							return std::string( "null", 4 );
						}
					} else if constexpr( json_details::to_strings::has_to_string_v<
					                       value_type> ) {
						if( concepts::nullable_value_has_value( value ) ) {
							using json_details::to_strings::to_string;
							return to_string( concepts::nullable_value_read( value ) );
						} else {
							using result_t = DAW_TYPEOF(
							  to_string( concepts::nullable_value_read( value ) ) );
							return result_t{ "null" };
						}
					} else if constexpr( std::is_convertible_v<value_type,
					                                           std::string_view> ) {
						if( concepts::nullable_value_has_value( value ) ) {
							return static_cast<std::string_view>(
							  concepts::nullable_value_read( value ) );
						}
						return std::string_view{ "null" };
					} else if constexpr( std::is_convertible_v<value_type,
					                                           std::string> ) {
						if( concepts::nullable_value_has_value( value ) ) {
							return static_cast<std::string>(
							  concepts::nullable_value_read( value ) );
						}
						return std::string( "null" );
					} else {
						if( concepts::nullable_value_has_value( value ) ) {
							return use_stream( concepts::nullable_value_has_value( value ) );
						} else {
							return std::string( "null" );
						}
					}
				}
			}
		};

		namespace from_json_conv_details {
			template<typename T>
			[[nodiscard]] static auto use_stream( std::string_view sv ) {
				std::stringstream ss{ };
				ss << sv;
				T result;
				ss >> result;
				return result;
			}
		} // namespace from_json_conv_details

		template<typename T>
		struct default_from_json_converter_t {
			[[nodiscard]] DAW_JSON_CPP23_STATIC_CALL_OP constexpr decltype( auto )
			operator( )( std::string_view sv ) DAW_JSON_CPP23_STATIC_CALL_OP_CONST {
				if constexpr( std::is_same_v<T, std::string_view> or
				              std::is_same_v<T, std::optional<std::string_view>> ) {
					return sv;
				} else if constexpr( json_details::has_from_string_v<T> ) {
					return from_string( daw::tag<T>, sv );
				} else if constexpr( std::is_convertible_v<std::string_view, T> ) {
					return static_cast<T>( sv );
				} else if constexpr( std::is_convertible_v<std::string, T> ) {
					return static_cast<T>( static_cast<std::string>( sv ) );
				} else {
					static_assert( json_details::has_istream_op_v<T>,
					               "Unsupported type in default to converter.  Must "
					               "supply a custom one" );
					static_assert( std::is_default_constructible_v<T>,
					               "Unsupported type in default to converter.  Must "
					               "supply a custom one" );
					return from_json_conv_details::use_stream<T>( sv );
				}
			}
		};

		namespace json_details {

			template<typename Char>
			static constexpr char to_nibble_char( Char c ) {
				auto const u = static_cast<unsigned>( static_cast<unsigned char>( c ) );
				daw_json_ensure( u < 16, ErrorReason::InvalidUTFEscape );
				if( u < 10 ) {
					return static_cast<char>( u + static_cast<unsigned char>( '0' ) );
				} else {
					return static_cast<char>( ( u - 10U ) +
					                          static_cast<unsigned char>( 'A' ) );
				}
			}

			template<typename WritableType>
			static constexpr WritableType output_hex( std::uint16_t c,
			                                          WritableType it ) {
				char const nibbles[] = { '\\',
				                         'u',
				                         to_nibble_char( ( c >> 12U ) & 0xFU ),
				                         to_nibble_char( ( c >> 8U ) & 0xFU ),
				                         to_nibble_char( ( c >> 4U ) & 0xFU ),
				                         to_nibble_char( c & 0xFU ),
				                         '\0' };

				it.write( nibbles );
				return it;
			}

			template<typename WritableType>
			static constexpr void utf32_to_utf8( std::uint32_t cp,
			                                     WritableType &it ) {
				if( cp <= 0x7FU ) {
					it.put( static_cast<char>( cp ) );
					return;
				}
				if( cp <= 0x7FFU ) {
					char const tmp[] = {
					  static_cast<char>( ( cp >> 6U ) | 0b11000000U ),
					  static_cast<char>( ( cp & 0b00111111U ) | 0b10000000U ),
					  '\0' };
					it.write( tmp );
					return;
				}
				if( cp <= 0xFFFFU ) {
					char const tmp[]{
					  static_cast<char>( ( cp >> 12U ) | 0b11100000U ),
					  static_cast<char>( ( ( cp >> 6U ) & 0b00111111U ) | 0b10000000U ),
					  static_cast<char>( ( cp & 0b00111111U ) | 0b10000000U ),
					  '\0' };
					it.write( tmp );
					return;
				}
				if( cp <= 0x10FFFFU ) {
					char const tmp[]{
					  static_cast<char>( ( cp >> 18U ) | 0b11110000U ),
					  static_cast<char>( ( ( cp >> 12U ) & 0b00111111U ) | 0b10000000U ),
					  static_cast<char>( ( ( cp >> 6U ) & 0b00111111U ) | 0b10000000U ),
					  static_cast<char>( ( cp & 0b00111111U ) | 0b10000000U ),
					  '\0' };
					it.write( tmp );
					return;
				}
				daw_json_error( true, ErrorReason::InvalidUTFCodepoint );
			}

			/// Strings with chars that are contiguous in memory
			template<typename T, typename = void>
			inline constexpr bool is_contiguous_chars_v = false;

			template<typename T>
			inline constexpr bool is_contiguous_chars_v<
			  T, std::void_t<decltype( std::data( std::declval<T const &>( ) ) ),
			                 decltype( std::size( std::declval<T const &>( ) ) )>> =
			  std::is_convertible_v<decltype( std::data(
			                          std::declval<T const &>( ) ) ),
			                        char const *>;

			struct utf8_codepoint {
				std::uint32_t codepoint;
				/// Number of bytes in the sequence, 0 when it is not valid
				std::uint32_t size;
			};

			/// Parse the UTF-8 sequence at the start of [ptr, ptr + size). size must
			/// not be 0. A sequence that does not end within size bytes is not valid.
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr utf8_codepoint
			parse_utf8_codepoint( char const *ptr, std::size_t size ) {
				DAW_JSON_CPP23_STATIC_CALL_OP_DISABLE_WARNING
				DAW_CPP23_STATIC_LOCAL constexpr auto u8 =
				  []( char c ) DAW_JSON_CPP23_STATIC_CALL_OP {
					  return static_cast<std::uint32_t>(
					    static_cast<unsigned char>( c ) );
				  };
				DAW_JSON_CPP23_STATIC_CALL_OP_ENABLE_WARNING
				auto const b0 = u8( ptr[0] );
				if( b0 < 0x80U ) {
					return { b0, 1 };
				}
				// Below 0xC2 is a trailing byte or an overlong lead
				if( DAW_UNLIKELY( b0 < 0xC2U or size < 2 ) ) {
					return { 0, 0 };
				}
				// A valid trailing byte ^ 0x80 is at most 0x3F
				auto const c1 = u8( ptr[1] ) ^ 0x80U;
				if( b0 < 0xE0U ) {
					if( DAW_UNLIKELY( c1 > 0x3FU ) ) {
						return { 0, 0 };
					}
					return { ( ( b0 & 0x1FU ) << 6U ) | c1, 2 };
				}
				if( DAW_UNLIKELY( size < 3 ) ) {
					return { 0, 0 };
				}
				auto const c2 = u8( ptr[2] ) ^ 0x80U;
				if( b0 < 0xF0U ) {
					auto const cp = ( ( b0 & 0x0FU ) << 12U ) | ( c1 << 6U ) | c2;
					// Below 0x800 is overlong, 0xD800-0xDFFF are surrogates
					if( DAW_UNLIKELY( ( c1 | c2 ) > 0x3FU or cp < 0x800U or ( cp >> 11U ) == 0x1BU ) ) {
						return { 0, 0 };
					}
					return { cp, 3 };
				}
				if( DAW_UNLIKELY( b0 > 0xF4U or size < 4 ) ) {
					return { 0, 0 };
				}
				auto const c3 = u8( ptr[3] ) ^ 0x80U;
				auto const cp =
				  ( ( b0 & 0x07U ) << 18U ) | ( c1 << 12U ) | ( c2 << 6U ) | c3;
				// Must be in 0x10000-0x10FFFF, below that is overlong
				if( DAW_UNLIKELY( ( c1 | c2 | c3 ) > 0x3FU or cp - 0x1'0000U > 0xF'FFFFU ) ) {
					return { 0, 0 };
				}
				return { cp, 4 };
			}
		} // namespace json_details

		namespace utils {
			template<bool RestrictHigh, typename WriteableType>
			[[nodiscard]] static constexpr WriteableType
			escape_codepoint_to_iterator( WriteableType it, std::uint32_t cp ) {
				switch( cp ) {
				case '"':
					it.write( "\\\"" );
					break;
				case '\\':
					it.write( "\\\\" );
					break;
				case '\b':
					it.write( "\\b" );
					break;
				case '\f':
					it.write( "\\f" );
					break;
				case '\n':
					it.write( "\\n" );
					break;
				case '\r':
					it.write( "\\r" );
					break;
				case '\t':
					it.write( "\\t" );
					break;
				default:
					if( cp < 0x20U ) {
						it =
						  json_details::output_hex( static_cast<std::uint16_t>( cp ), it );
						break;
					}
					if constexpr( RestrictHigh ) {
						if( cp >= 0x80U and cp <= 0xFFFFU ) {
							it = json_details::output_hex( static_cast<std::uint16_t>( cp ),
							                               it );
							break;
						}
						if( cp > 0xFFFFU ) {
							it = json_details::output_hex(
							  static_cast<std::uint16_t>( 0xD7C0U + ( cp >> 10U ) ), it );
							it = json_details::output_hex(
							  static_cast<std::uint16_t>( 0xDC00U + ( cp & 0x3FFU ) ), it );
							break;
						}
					}
					json_details::utf32_to_utf8( cp, it );
					break;
				}
				return it;
			}

			/// Write the codepoint from a string. When it was not valid, it is an
			/// error or the byte at the start of it is used as the codepoint
			template<bool RestrictHigh, typename WritableType>
			[[nodiscard]] static constexpr WritableType
			escape_codepoint_to_iterator( WritableType it,
			                              json_details::utf8_codepoint &cp,
			                              char first_byte ) {
				if( cp.size == 0 ) {
					// Not a valid unicode cp
					if constexpr( WritableType::restricted_string_output ==
					              options::RestrictedStringOutput::ErrorInvalidUTF8 ) {
						daw_json_error( true, ErrorReason::InvalidUTFCodepoint );
					} else {
						cp = { static_cast<unsigned char>( first_byte ), 1 };
					}
				}
				return escape_codepoint_to_iterator<RestrictHigh>( it, cp.codepoint );
			}

			/// Escape the codepoints that start in [first, stop), nothing is read at
			/// or after last. Runs that do not need an escape are written as one
			/// block. first is moved past the codepoints written
			template<bool RestrictHigh, typename WritableType>
			[[nodiscard]] static constexpr WritableType
			copy_escaped_utf8( WritableType it, char const *&first,
			                   char const *const stop, char const *const last ) {
				constexpr bool only_7bit =
				  WritableType::restricted_string_output ==
				  options::RestrictedStringOutput::OnlyAllow7bitStrings;
				auto const *run_first = first;
				while( first < stop ) {
					auto const c = static_cast<unsigned char>( *first );
					if( c < 0x80U and c >= 0x20U and c != '"' and c != '\\' ) {
						++first;
						continue;
					}
					if constexpr( only_7bit ) {
						// Only the high bit matters, it isn't parsed as UTF-8
						daw_json_ensure( c < 0x80U, ErrorReason::InvalidStringHighASCII );
					}
					auto cp = json_details::parse_utf8_codepoint(
					  first, static_cast<std::size_t>( last - first ) );
					if constexpr( not RestrictHigh ) {
						if( c >= 0x80U and cp.size != 0 ) {
							first += cp.size;
							continue;
						}
					}
					if( run_first != first ) {
						it.write( daw::string_view(
						  run_first, static_cast<std::size_t>( first - run_first ) ) );
					}
					it = escape_codepoint_to_iterator<RestrictHigh>( it, cp, *first );
					first += cp.size;
					run_first = first;
				}
				if( run_first != first ) {
					it.write( daw::string_view(
					  run_first, static_cast<std::size_t>( first - run_first ) ) );
				}
				return it;
			}

#if defined( DAW_JSON_HAS_SERIALIZE_STRING_SIMD )
			/// Escape [first, last) for output that allows 8-bit strings, using a
			/// SIMD scan to find each byte that needs work.  Runs between them are
			/// written as one block.  ASCII escapes and non-ASCII sequences go
			/// through the same codepoint path as the scalar code so the output is
			/// unchanged.
			template<typename WritableType>
			[[nodiscard]] DAW_ATTRIB_NOINLINE static WritableType
			copy_escaped_string_simd( WritableType it, char const *first,
			                          char const *const last ) {
				if( first >= last ) {
					return it;
				}
				auto scanner =
				  json_details::serialize_string_simd::escape_scanner( first, last );
				while( first < last ) {
					auto const hit = scanner.next( first );
					if( hit != first ) {
						it.write( daw::string_view(
						  first, static_cast<std::size_t>( hit - first ) ) );
					}
					if( hit == last ) {
						break;
					}
					auto const c = static_cast<unsigned char>( *hit );
					if( c < 0x80U ) {
						it = escape_codepoint_to_iterator<false>( it, c );
						first = hit + 1;
						continue;
					}
					// Text with non-ASCII characters usually has many of them.  Rather
					// than a scan per character, finish the block one codepoint at a
					// time like the scalar code does, then resume scanning.
					constexpr auto block_mask = static_cast<std::uintptr_t>(
					  json_details::serialize_string_simd::block_size - 1U );
					auto const block_end_addr =
					  ( reinterpret_cast<std::uintptr_t>( hit ) | block_mask ) + 1U;
					auto const block_end =
					  block_end_addr < reinterpret_cast<std::uintptr_t>( last )
					    ? hit +
					        ( block_end_addr - reinterpret_cast<std::uintptr_t>( hit ) )
					    : last;
					first = hit;
					it = copy_escaped_utf8<false>( it, first, block_end, last );
				}
				return it;
			}
#endif

			template<
			  bool do_escape = false,
			  options::EightBitModes EightBitMode = options::EightBitModes::AllowFull,
			  bool use_scanned_write = false, typename WritableType,
			  typename Container DAW_ENABLEIF(
			    daw::traits::is_container_like_v<daw::remove_cvref_t<Container>> )>
			DAW_REQUIRES(
			  daw::traits::is_container_like_v<daw::remove_cvref_t<Container>> )
			[[nodiscard]] static constexpr WritableType
			  copy_to_iterator( WritableType it, Container const &container ) {
				using restrict_high = std::bool_constant<
				  EightBitMode != options::EightBitModes::AllowFull or
				  ( WritableType::restricted_string_output ==
				    options::RestrictedStringOutput::OnlyAllow7bitStrings )>;
				if constexpr( do_escape ) {
					if constexpr( use_scanned_write and
					              json_details::is_string_view_like_v<Container> ) {
						auto const *const data = std::data( container );
						auto const size = std::size( container );
#if defined( DAW_JSON_HAS_SERIALIZE_STRING_SIMD )
						// Restricted 7-bit output is uncommon, it keeps the scalar code
						if constexpr( not restrict_high::value and
						              std::is_same_v<daw::remove_cvref_t<decltype( *data )>,
						                             char> ) {
							// Strings shorter than a block are faster with the scalar code
							if( not DAW_IS_CONSTANT_EVALUATED_COMPAT( ) and
							    size >= json_details::serialize_string_simd::block_size ) {
								return copy_escaped_string_simd( it, data, data + size );
							}
						}
#endif
						bool is_ascii = true;
						for( std::size_t n = 0; n < size; ++n ) {
							if( static_cast<unsigned char>( data[n] ) >= 0x80U ) {
								is_ascii = false;
								break;
							}
						}
						if( is_ascii ) {
							auto const *first = data;
							auto const *pos = data;
							auto const *const last = data + size;
							while( pos != last ) {
								auto const c = static_cast<unsigned char>( *pos );
								if( c != '"' and c != '\\' and c >= 0x20U ) {
									++pos;
									continue;
								}
								if( first != pos ) {
									it.write( daw::string_view(
									  first, static_cast<std::size_t>( pos - first ) ) );
								}
								switch( c ) {
								case '"':
									it.write( "\\\"" );
									break;
								case '\\':
									it.write( "\\\\" );
									break;
								case '\b':
									it.write( "\\b" );
									break;
								case '\f':
									it.write( "\\f" );
									break;
								case '\n':
									it.write( "\\n" );
									break;
								case '\r':
									it.write( "\\r" );
									break;
								case '\t':
									it.write( "\\t" );
									break;
								default:
									it = json_details::output_hex(
									  static_cast<std::uint16_t>( c ), it );
									break;
								}
								++pos;
								first = pos;
							}
							if( first != last ) {
								it.write( daw::string_view(
								  first, static_cast<std::size_t>( last - first ) ) );
							}
							return it;
						}
					}
					if constexpr( json_details::is_contiguous_chars_v<Container> ) {
						char const *first = std::data( container );
						auto const *const last = first + std::size( container );
						return copy_escaped_utf8<restrict_high::value>( it, first, last,
						                                                last );
					} else {
						auto first = std::begin( container );
						auto const last = std::end( container );
						while( first != last ) {
							if constexpr( WritableType::restricted_string_output ==
							              options::RestrictedStringOutput::
							                OnlyAllow7bitStrings ) {
								daw_json_ensure( static_cast<unsigned char>( *first ) < 0x80U,
								                 ErrorReason::InvalidStringHighASCII );
							}
							// The longest sequence is 4 bytes
							char buff[4]{ };
							std::size_t size = 0;
							for( auto pos = first; size < 4 and pos != last; ++pos ) {
								buff[size] = static_cast<char>( *pos );
								++size;
							}
							auto cp = json_details::parse_utf8_codepoint( buff, size );
							it = escape_codepoint_to_iterator<restrict_high::value>(
							  it, cp, buff[0] );
							for( std::uint32_t n = 0; n < cp.size; ++n ) {
								++first;
							}
						}
						return it;
					}
				} else {
					if constexpr( json_details::is_string_view_like_v<Container> ) {
						if constexpr( restrict_high::value ) {
							for( auto c : container ) {
								daw_json_ensure( ( static_cast<unsigned char>( c ) >= 0x20U and
								                   static_cast<unsigned char>( c ) <= 0x7FU ),
								                 ErrorReason::InvalidStringHighASCII );
							}
						}
						it.write( daw::string_view( std::data( container ),
						                            std::size( container ) ) );
						return it;
					} else {
						for( auto c : container ) {
							if constexpr( restrict_high::value ) {
								daw_json_ensure( ( static_cast<unsigned char>( c ) >= 0x20U and
								                   static_cast<unsigned char>( c ) <= 0x7FU ),
								                 ErrorReason::InvalidStringHighASCII );
							}
							it.put( c );
						}
						return it;
					}
				}
			}

			template<
			  bool do_escape = false,
			  options::EightBitModes EightBitMode = options::EightBitModes::AllowFull,
			  typename WriteableType>
			[[nodiscard]] static constexpr WriteableType
			copy_to_iterator( WriteableType it, char const *ptr ) {
				if( ptr == nullptr ) {
					return it;
				}
				using restrict_high = std::bool_constant<
				  EightBitMode != options::EightBitModes::AllowFull or
				  ( WriteableType::restricted_string_output ==
				    options::RestrictedStringOutput::OnlyAllow7bitStrings )>;

				if constexpr( do_escape ) {
					auto const sv = daw::string_view( ptr );
					char const *first = std::data( sv );
					auto const *const last = first + std::size( sv );
					it = copy_escaped_utf8<restrict_high::value>( it, first, last, last );
				} else if constexpr( restrict_high::value ) {
					auto const *const first = ptr;
					while( *ptr != '\0' ) {
						daw_json_ensure( ( static_cast<unsigned char>( *ptr ) >= 0x20U and
						                   static_cast<unsigned char>( *ptr ) <= 0x7FU ),
						                 ErrorReason::InvalidStringHighASCII );
						++ptr;
					}
					it.write( daw::string_view(
					  first, static_cast<std::size_t>( ptr - first ) ) );
				} else {
					it.write( ptr );
				}
				return it;
			}

			template<
			  bool do_escape = false,
			  options::EightBitModes EightBitMode = options::EightBitModes::AllowFull,
			  typename WriteableType, json_options_t P, typename A>
			[[nodiscard]] static constexpr WriteableType
			copy_to_iterator( WriteableType it, basic_json_value<P, A> const &jv ) {
				if( jv.is_null( ) ) {
					return copy_to_iterator<do_escape, EightBitMode>( it, "null" );
				} else {
					return copy_to_iterator<do_escape, EightBitMode>(
					  it, jv.get_string_view( ) );
				}
			}
		} // namespace utils

		namespace json_details {
			template<typename Writer, typename Name>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr Writer
			encode_name( Writer it, Name &&name ) {
				if constexpr( Writer::allow_escaped_names ) {
					return utils::copy_to_iterator<true>( it, DAW_FWD( name ) );
				} else {
					it.write( name );
					return it;
				}
			}

			namespace enc_name_impl {
				/// Write name to buf through a serialization_policy, escaping it when
				/// do_escape is true.  Returns the number of chars written
				template<bool do_escape, typename Name>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr std::size_t
				encode_name_to_buffer( char *buf, Name const &name ) {
					char *ptr = buf;
					// Copies of the policy share ptr, so it is where the writes ended
					(void)utils::copy_to_iterator<do_escape>(
					  serialization_policy<char *>( ptr ), name );
					return static_cast<std::size_t>( ptr - buf );
				}

				/// The member's name as it is written between the quotes, encoded at
				/// compile time, followed by a nul
				template<typename JsonMember>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr auto encode_member_name( ) {
					// TODO use reflection if there
					constexpr std::size_t len = [] {
						// \u escapes are at most 6 chars per byte of the name
						auto r = std::array<char, JsonMember::name.size( ) * 6U>{ };
						return encode_name_to_buffer<true>( r.data( ), JsonMember::name );
					}( );
					struct result_t {
						char buff[len + 1];

						[[nodiscard]] constexpr static std::size_t size( ) {
							return len;
						}
						[[nodiscard]] constexpr char const *data( ) const {
							return buff;
						}
						[[nodiscard]] constexpr char const *c_str( ) const {
							return buff;
						}
						[[nodiscard]] explicit constexpr
						operator daw::string_view( ) const {
							return daw::string_view( data( ), size( ), zero_terminated );
						}
					};
					result_t result{ };
					(void)encode_name_to_buffer<true>( result.buff, JsonMember::name );
					return result;
				}

				template<JSONNAMETYPE Name>
				struct fake_member {
					static constexpr daw::string_view name = Name;
				};

				template<JSONNAMETYPE Name>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr auto encode_json_name( ) {
					return encode_member_name<fake_member<Name>>( );
				}
			} // namespace enc_name_impl
			template<typename JsonMember>
			inline constexpr auto encode_member_name_v =
			  enc_name_impl::encode_member_name<JsonMember>( );

			template<JSONNAMETYPE Name>
			inline constexpr auto encode_json_name_v =
			  enc_name_impl::encode_json_name<Name>( );

			template<typename JsonMember, JsonParseTypes Tag, typename WriteableType,
			         typename parse_to_t>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr WriteableType
			to_daw_json_string( WriteableType it, parse_to_t const &value );

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_bool( WriteableType it, parse_to_t const &value ) {

				if constexpr( JsonMember::literal_as_string ==
				              options::LiteralAsStringOpt::Always ) {
					if( value ) {
						it.write( "\"true\"" );
					} else {
						it.write( "\"false\"" );
					}
				} else {
					if( value ) {
						it.write( "true" );
					} else {
						it.write( "false" );
					}
				}
				return it;
			}

			template<std::size_t idx, typename JsonMembers, typename WriteableType,
			         typename parse_to_t>
			static constexpr void to_variant_string( WriteableType &it,
			                                         parse_to_t const &value ) {
				if constexpr( idx < std::variant_size_v<parse_to_t> ) {
					if( value.index( ) != idx ) {
						to_variant_string<idx + 1, JsonMembers>( it, value );
						return;
					}
					using element_t = typename JsonMembers::json_elements;
					using JsonMember =
					  typename pack_element<idx, typename element_t::element_map_t>::type;
					it = to_daw_json_string<JsonMember, JsonMember::expected_type>(
					  it, daw::get_nt<idx>( value ) );
				}
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_variant( WriteableType it, parse_to_t const &value ) {

				assert( value.index( ) >= 0 );
				to_variant_string<0, JsonMember>( it, value );
				return it;
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_variant_tagged( WriteableType it,
			                               parse_to_t const &value ) {

				to_variant_string<0, JsonMember>( it, value );
				return it;
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_variant_intrusive( WriteableType it,
			                                  parse_to_t const &value ) {

				to_variant_string<0, JsonMember>( it, value );
				return it;
			}

			template<typename /*JsonMember*/, typename = void>
			inline constexpr bool has_null_checker_v = false;

			template<typename JsonMember>
			inline constexpr bool has_null_checker_v<
			  JsonMember, std::void_t<typename JsonMember::is_null_checker>> =
			  not std::is_same_v<use_default, typename JsonMember::is_null_checker>;

			template<typename JsonMember, typename WriteableType, typename Optional>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_null( WriteableType it, Optional const &value ) {

				if constexpr( has_null_checker_v<JsonMember> ) {
					// Null checker specified
					using is_null_checker_t = typename JsonMember::is_null_checker;
					if( is_null_checker_t{ }( value ) ) {
						it.write( "null" );
						return it;
					}
				} else if constexpr( has_op_bool_v<Optional> ) {
					if( not static_cast<bool>( value ) ) {
						it.write( "null" );
						return it;
					}
				} else {
					// has_value defaults to true for non-nullable.  This allows types
					// like containers to accept null/missing on parsing but just be empty
					// when serialized
					if( not concepts::nullable_value_has_value( value ) ) {
						it.write( "null" );
						return it;
					}
				}
				using member_type = typename JsonMember::member_type;
				return to_daw_json_string<member_type, member_type::expected_type>(
				  it, [&] {
					  if constexpr( is_char_pointer_v<Optional> and
					                member_type::underlying_json_type ==
					                  JsonBaseParseTypes::String ) {
						  // The pointer is a nul terminated string, not a nullable char
						  return daw::string_view( value );
					  } else if constexpr( concepts::is_nullable_value_v<Optional> ) {
						  return concepts::nullable_value_traits<Optional>::read( value );
					  } else if constexpr( json_details::has_op_star_v<Optional> ) {
						  return *value;
					  } else {
						  return value;
					  }
				  }( ) );
			}

			DAW_JSON_MAKE_REQ_TRAIT( has_fp_precision_v, T::precision );

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_real( WriteableType it, parse_to_t const &value ) {

				static_assert(
				  std::is_convertible_v<parse_to_t, json_result_t<JsonMember>>,
				  "value must be convertible to specified type in class contract" );

				if constexpr( std::is_floating_point_v<json_result_t<JsonMember>> ) {
					if( daw::cxmath::is_nan( value ) ) {
						if constexpr( JsonMember::literal_as_string ==
						                options::LiteralAsStringOpt::Never or
						              JsonMember::allow_number_errors ==
						                options::JsonNumberErrors::None or
						              JsonMember::allow_number_errors ==
						                options::JsonNumberErrors::AllowInf ) {
							daw_json_error( true, ErrorReason::NumberIsNaN );
						} else {
							it.write( "\"NaN\"" );
							return it;
						}
					} else if( daw::cxmath::is_inf( value ) ) {
						if constexpr( JsonMember::literal_as_string ==
						                options::LiteralAsStringOpt::Never or
						              JsonMember::allow_number_errors ==
						                options::JsonNumberErrors::None or
						              JsonMember::allow_number_errors ==
						                options::JsonNumberErrors::AllowNaN ) {
							daw_json_error( true, ErrorReason::NumberIsInf );
						} else {
							if( value < 0 ) {
								it.write( "\"-Infinity\"" );
							} else {
								it.write( "\"Infinity\"" );
							}
							return it;
						}
					}
				}

				if constexpr( JsonMember::literal_as_string ==
				              options::LiteralAsStringOpt::Always ) {
					it.put( '"' );
				}
				if constexpr( daw::is_floating_point_v<parse_to_t> ) {
					static_assert( sizeof( parse_to_t ) <= sizeof( double ) );
					if constexpr( has_fp_precision_v<JsonMember> ) {
						it = to_chars<JsonMember::fp_output_format, JsonMember::precision>(
						  value, it );
					} else {
						it = to_chars<JsonMember::fp_output_format>( value, it );
					}
				} else {
					using std::to_string;
					using to_strings::to_string;
					it = utils::copy_to_iterator( it, to_string( value ) );
				}
				if constexpr( JsonMember::literal_as_string ==
				              options::LiteralAsStringOpt::Always ) {
					it.put( '"' );
				}
				return it;
			}

			template<typename T>
			using base_int_type_impl = std::underlying_type<T>;

			template<typename T>
			using base_int_type_t =
			  typename daw::conditional_t<std::is_enum_v<T>, base_int_type_impl<T>,
			                              daw::traits::identity<T>>::type;

			DAW_ATTRIB_INLINE DAW_CONSTEVAL std::array<char[2], 100>
			make_digits100( ) {
				auto result = std::array<char[2], 100>{ };
				for( std::size_t n = 0; n < 100; ++n ) {
					result[n][0] =
					  static_cast<char>( ( n % 10 ) + static_cast<unsigned char>( '0' ) );
					result[n][1] =
					  static_cast<char>( ( n / 10 ) + static_cast<unsigned char>( '0' ) );
				}
				return result;
			}
			inline constexpr auto digits100 = make_digits100( );

			template<typename T>
			static constexpr void reverse( T *first, T *last ) {
				// Assume preconditions. This helps on CE in codegen but may
				// not matter here with inlining
				DAW_ASSUME( first and last );
				DAW_ASSUME( first <= last );
				auto rpos = last - first;
				auto lpos = 0;
				while( lpos < rpos ) {
					--rpos;
					auto tmp = std::move( first[lpos] );
					first[lpos] = std::move( first[rpos] );
					first[rpos] = std::move( tmp );
					++lpos;
				}
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_signed( WriteableType it, parse_to_t const &value ) {

				static_assert(
				  daw::is_explicitly_convertible_v<parse_to_t,
				                                   json_base_type_t<JsonMember>>,
				  "value must be convertible to specified type in class contract" );

				using std::to_string;
				using to_strings::to_string;
				using under_type = base_int_type_t<parse_to_t>;

				if constexpr( std::is_enum_v<parse_to_t> or
				              daw::is_integral_v<parse_to_t> ) {
					auto v = static_cast<under_type>( value );

					char buff[daw::digits10<under_type> + 10]{ };
					char *num_start = buff;
					char *ptr = buff;
					if constexpr( JsonMember::literal_as_string ==
					              options::LiteralAsStringOpt::Always ) {
						*ptr++ = '"';
						++num_start;
					}
					if( v < 0 ) {
						*ptr++ = '-';
						++num_start;
						// Do 1 round here just in case we are
						// daw::min_value<intmax_t> and cannot negate
						// This is a subtraction because when v < 0, v % 100 is negative
						auto const tmp = -static_cast<std::size_t>( v % 10 );
						v /= -10;
						*ptr++ = digits100[tmp][0];
						if( v == 0 ) {
							if constexpr( JsonMember::literal_as_string ==
							              options::LiteralAsStringOpt::Always ) {
								*ptr++ = '"';
							}
							it.copy_buffer( buff, ptr );
							return it;
						}
					}

					if( v == 0 ) {
						*ptr++ = '0';
					}
					while( v >= 10 ) {
						auto const tmp = static_cast<std::size_t>( v % 100 );
						v /= 100;
						ptr[0] = digits100[tmp][0];
						ptr[1] = digits100[tmp][1];
						ptr += 2;
					}
					if( v > 0 ) {
						*ptr++ = static_cast<char>( '0' + static_cast<char>( v ) );
					}

					reverse( num_start, ptr );
					if constexpr( JsonMember::literal_as_string ==
					              options::LiteralAsStringOpt::Always ) {
						*ptr++ = '"';
					}
					it.copy_buffer( buff, ptr );
					return it;
				} else {
					if constexpr( JsonMember::literal_as_string ==
					              options::LiteralAsStringOpt::Always ) {
						it.put( '"' );
					}
					// Fallback to ADL
					it = utils::copy_to_iterator( it, to_string( value ) );
					if constexpr( JsonMember::literal_as_string ==
					              options::LiteralAsStringOpt::Always ) {
						it.put( '"' );
					}
					return it;
				}
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_unsigned( WriteableType it, parse_to_t const &value ) {

				static_assert(
				  daw::is_explicitly_convertible_v<parse_to_t,
				                                   json_result_t<JsonMember>>,
				  "value must be convertible to specified type in class contract" );

				using std::to_string;
				using to_strings::to_string;
				using under_type = base_int_type_t<parse_to_t>;
				if constexpr( JsonMember::literal_as_string ==
				              options::LiteralAsStringOpt::Always ) {
					it.put( '"' );
				}
				if constexpr( std::is_same_v<under_type, bool> ) {
					if( static_cast<bool>( value ) ) {
						it.put( '1' );
					} else {
						it.put( '0' );
					}
				} else if constexpr( std::is_enum_v<parse_to_t> or
				                     daw::is_integral_v<parse_to_t> ) {
					auto v = static_cast<under_type>( value );

					if( DAW_UNLIKELY( v == 0 ) ) {
						it.put( '0' );
					} else {
						daw_json_ensure( v > 0, ErrorReason::NumberOutOfRange );
						char buff[daw::digits10<under_type> + 10U]{ };
						char *ptr = buff;
						while( v >= 10 ) {
							auto const tmp = static_cast<std::size_t>( v % 100U );
							v /= 100U;
							ptr[0] = digits100[tmp][0];
							ptr[1] = digits100[tmp][1];
							ptr += 2;
						}
						if( v > 0 ) {
							*ptr++ = static_cast<char>( '0' + static_cast<char>( v ) );
						}
						reverse( buff, ptr );
						it.copy_buffer( buff, ptr );
					}
				} else {
					// Fallback to ADL
					it = utils::copy_to_iterator( it, to_string( value ) );
				}
				if constexpr( JsonMember::literal_as_string ==
				              options::LiteralAsStringOpt::Always ) {
					it.put( '"' );
				}
				return it;
			}
		} // namespace json_details

		namespace utils {
			namespace utils_details {
				template<typename Integer>
				struct number {
					using parse_to_t = Integer;
					using base_type = parse_to_t;
					static constexpr options::LiteralAsStringOpt literal_as_string =
					  options::LiteralAsStringOpt::Never;
				};
			} // namespace utils_details

			template<typename Integer, typename WriteableType>
			static constexpr WriteableType integer_to_string( WriteableType it,
			                                                  Integer const &value ) {
				static_assert( daw::is_integral_v<Integer> );

				if constexpr( daw::is_unsigned_v<Integer> ) {
					return json_details::to_json_string_unsigned<
					  utils_details::number<Integer>>( it, value );
				} else {
					return json_details::to_json_string_signed<
					  utils_details::number<Integer>>( it, value );
				}
			}
		} // namespace utils

		namespace json_details {
			DAW_JSON_MAKE_REQ_TRAIT( has_std_size_v,
			                         std::size( std::declval<T const &>( ) ) );

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_string_raw( WriteableType it, parse_to_t const &value ) {

				static_assert(
				  std::is_convertible_v<parse_to_t, json_result_t<JsonMember>>,
				  "Value must be convertible to specialized type in "
				  "json_data_contract" );

				it.reserve( std::size( value ) + 2U );
				it.put( '"' );
				if( std::size( value ) > 0U ) {
					it = utils::copy_to_iterator<false, JsonMember::eight_bit_mode>(
					  it, value );
				}
				it.put( '"' );
				return it;
			}

			template<typename JsonMember, typename = void>
			inline constexpr options::EscapeValidUTF8 escape_output_v =
			  options::EscapeValidUTF8::Validate;

			template<typename JsonMember>
			inline constexpr options::EscapeValidUTF8 escape_output_v<
			  JsonMember, std::void_t<decltype( JsonMember::escape_output )>> =
			  JsonMember::escape_output;

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_string_escaped( WriteableType it,
			                               parse_to_t const &value ) {
				if constexpr( is_char_array_v<parse_to_t> ) {
					// Exclude the trailing nul, same as json_writer's literal overloads
					return to_json_string_string_escaped<JsonMember>(
					  it, daw::string_view( value, std::extent_v<parse_to_t> - 1U ) );
				} else if constexpr( std::is_same_v<parse_to_t, char> ) {
					return to_json_string_string_escaped<JsonMember>(
					  it, daw::string_view( &value, 1U ) );
				} else {
					if constexpr( has_std_size_v<parse_to_t> ) {
						// Escapes can make it longer, then the writes regrow
						it.reserve( std::size( value ) + 2U );
					}
					it.put( '"' );
					it = utils::copy_to_iterator<escape_output_v<JsonMember> !=
					                               options::EscapeValidUTF8::AssumeValid,
					                             JsonMember::eight_bit_mode,
					                             true>( it, value );
					it.put( '"' );
					return it;
				}
			}

			template<typename T>
			[[nodiscard]] static constexpr bool is_null( std::optional<T> const &v ) {
				return not static_cast<bool>( v );
			}

			template<typename T>
			[[nodiscard]] static constexpr bool is_null( T const & ) {
				return false;
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_date( WriteableType it, parse_to_t const &value ) {

				static_assert(
				  std::is_convertible_v<parse_to_t, json_result_t<JsonMember>>,
				  "value must be convertible to specified type in class contract" );

				using json_details::is_null;
				// TODO: document customization point
				if( is_null( value ) ) {
					it.write( "null" );
					return it;
				}
				it.put( '"' );
				datetime::ymdhms civil = datetime::time_point_to_civil( value );
				it = utils::integer_to_string( it, civil.year );
				it.put( '-' );
				if( civil.month < 10 ) {
					it.put( '0' );
				}
				it = utils::integer_to_string( it, civil.month );
				it.put( '-' );
				if( civil.day < 10 ) {
					it.put( '0' );
				}
				it = utils::integer_to_string( it, civil.day );
				it.put( 'T' );
				if( civil.hour < 10 ) {
					it.put( '0' );
				}
				it = utils::integer_to_string( it, civil.hour );
				it.put( ':' );
				if( civil.minute < 10 ) {
					it.put( '0' );
				}
				it = utils::integer_to_string( it, civil.minute );
				it.put( ':' );
				if( civil.second < 10 ) {
					it.put( '0' );
				}
				it = utils::integer_to_string( it, civil.second );
				if( civil.attosecond > 0 ) {
					auto fractional_digits = std::size_t{ 18 };
					while( civil.attosecond % 10 == 0 ) {
						civil.attosecond /= 10;
						--fractional_digits;
					}
					it.put( '.' );
					auto const digit_count = static_cast<std::size_t>(
					  daw::cxmath::count_digits( civil.attosecond ) );
					while( digit_count < fractional_digits ) {
						it.put( '0' );
						--fractional_digits;
					}
					it = utils::integer_to_string( it, civil.attosecond );
				}
				it.write( "Z\"" );
				return it;
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_unknown( WriteableType it, parse_to_t const &value ) {

				return utils::copy_to_iterator<false, JsonMember::eight_bit_mode>(
				  it, value );
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_class( WriteableType it, parse_to_t const &value ) {

				static_assert(
				  std::is_convertible_v<parse_to_t, json_result_t<JsonMember>> or
				    std::is_same_v<parse_to_t,
				                   json_result_t<JsonMember>>, // This is for
				                                               // not-copy/movable
				                                               // types
				  "value must be convertible to specified type in class contract" );

				if constexpr( has_json_to_json_data_v<parse_to_t> ) {
					return json_data_contract_trait_t<typename JsonMember::wrapped_type>::
					  serialize(
					    it,
					    json_data_contract<
					      typename JsonMember::wrapped_type>::to_json_data( value ),
					    value );
				} else if constexpr( is_json_map_alias_v<parse_to_t> ) {
					return json_data_contract_trait_t<parse_to_t>::serialize(
					  it, value, value );
				} else if constexpr( std::is_empty_v<parse_to_t> and
				                     std::is_default_constructible_v<parse_to_t> and
				                     not has_json_data_contract_trait_v<parse_to_t> ) {
					it.write( "{}" );
					return it;
				} else {
					static_assert( is_submember_tagged_variant_v<parse_to_t>,
					               "Could not find appropriate mapping or to_json_data "
					               "member of json_data_contract" );
					return json_data_contract_trait_t<parse_to_t>::serialize( it, value );
				}
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_reflected_class( WriteableType it,
			                                parse_to_t const &value ) {

				return JsonMember::serialize( it, value );
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_custom( WriteableType it, parse_to_t const &value ) {

				static_assert(
				  std::is_convertible_v<parse_to_t, json_result_t<JsonMember>>,
				  "value must be convertible to specified type in class contract" );

				if constexpr( JsonMember::custom_json_type ==
				              options::JsonCustomTypes::String ) {
					it.put( '"' );
				}

				if constexpr( daw::is_callable_r_v<WriteableType,
				                                   typename JsonMember::to_converter_t,
				                                   WriteableType,
				                                   parse_to_t> ) {
					it = typename JsonMember::to_converter_t{ }( it, value );
				} else {
					it = utils::copy_to_iterator(
					  it, typename JsonMember::to_converter_t{ }( value ) );
				}

				if constexpr( JsonMember::custom_json_type ==
				              options::JsonCustomTypes::String ) {
					it.put( '"' );
				}
				return it;
			}

			template<typename JsonMember, typename WriteableType,
			         json_options_t SerializationOptions, typename parse_to_t,
			         std::size_t... Is>
			DAW_ATTRIB_INLINE constexpr serialization_policy<WriteableType,
			                                                 SerializationOptions>
			to_daw_json_string_tuple(
			  serialization_policy<WriteableType, SerializationOptions> it,
			  parse_to_t const &value, std::index_sequence<Is...> ) {

				auto const to_daw_json_string_help = [&]( auto Idx ) {
					using index = daw::remove_cvref_t<decltype( Idx )>;
					using pack_element = tuple_elements_pack<parse_to_t>;
					using T = std::tuple_element_t<index::value,
					                               typename JsonMember::sub_member_list>;

					it = to_daw_json_string<T, T::expected_type>(
					  it, pack_element::template get<index::value>( value ) );
					if constexpr( index::value + 1 < sizeof...( Is ) ) {
						it.put( ',' );
						it.next_member( );
					}
				};
				(void)to_daw_json_string_help;

				daw::empty_t const expander[]{
				  ( to_daw_json_string_help( daw::constant_v<Is> ),
				    daw::empty_t{ } )...,
				  daw::empty_t{} };
				(void)expander;

				return it;
			}

			template<typename JsonMember, typename WriteableType,
			         json_options_t SerializationOptions, typename parse_to_t>
			[[nodiscard]] static constexpr serialization_policy<WriteableType,
			                                                    SerializationOptions>
			to_json_string_tuple(
			  serialization_policy<WriteableType, SerializationOptions> it,
			  parse_to_t const &value ) {

				using tuple_t = json_result_t<JsonMember>;

				using element_pack = tuple_elements_pack<typename daw::conditional_t<
				  is_tuple_v<tuple_t>,
				  daw::traits::identity<tuple_t>,
				  json_details::identity_parts<tp_from_struct_binding_result_t,
				                               parse_to_t>>::type>;

				static_assert(
				  std::is_convertible_v<parse_to_t, tuple_t>,
				  "value must be convertible to specified type in class contract" );

				it.put( '[' );
				it.add_indent( );
				it.next_member( );
				if constexpr( is_tuple_v<tuple_t> ) {
					it = to_daw_json_string_tuple<JsonMember>(
					  it, value, std::make_index_sequence<element_pack::size>{ } );
				} else {
					auto value2 = to_tuple_impl( DAW_FWD( value ) );

					using value2_t = tp_from_struct_binding_result_t<parse_to_t>;
					it = to_daw_json_string_tuple<json_base::json_tuple<value2_t>>(
					  it, value2, std::make_index_sequence<element_pack::size>{ } );
				}
				it.del_indent( );
				if constexpr( element_pack::size > 0 ) {
					if constexpr( element_pack::size > 0 and
					              it.output_trailing_comma ==
					                options::OutputTrailingComma::Yes ) {
						it.put( ',' );
					}
					it.next_member( );
				}
				it.put( ']' );
				return it;
			}

			/// @brief Estimated serialized size of one element, without its
			/// separator, or 0 when it cannot be known up front.  Only used to
			/// hint the output how much room to reserve
			template<typename JsonElement>
			inline constexpr std::size_t estimated_json_width_v = [] {
				using value_t = json_result_t<JsonElement>;
				constexpr auto type = JsonElement::expected_type;
				(void)type;
				if constexpr( type == JsonParseTypes::Signed ) {
					// digits and the sign
					return static_cast<std::size_t>( daw::digits10<value_t> ) + 2U;
				} else if constexpr( type == JsonParseTypes::Unsigned ) {
					return static_cast<std::size_t>( daw::digits10<value_t> ) + 1U;
				} else if constexpr( type == JsonParseTypes::Real ) {
					// The longest shortest representations, e.g. -1.2345678e-38 and
					// -1.2345678901234567e-308
					if constexpr( std::is_same_v<value_t, float> ) {
						return std::size_t{ 16 };
					} else if constexpr( std::is_same_v<value_t, double> ) {
						return std::size_t{ 24 };
					} else {
						return std::size_t{ 0 };
					}
				} else if constexpr( type == JsonParseTypes::Bool ) {
					return std::size_t{ 5 };
				} else if constexpr( type == JsonParseTypes::Null ) {
					constexpr auto inner =
					  estimated_json_width_v<typename JsonElement::member_type>;
					// This is only used for array elements, and a null element is
					// always written as null whether or not it is NullVisible, which
					// only decides if a class member is left out.  So it is the
					// larger of null and the value
					if constexpr( inner != 0 ) {
						return inner > 4U ? inner : std::size_t{ 4 };
					} else {
						return inner;
					}
				} else {
					return std::size_t{ 0 };
				}
			}( );

			/// @brief Hint the output with the size of an array whose elements
			/// have a known or bounded size: numbers, bools and strings.  Writes
			/// still check their own room, so a short estimate only regrows
			template<typename JsonElement, typename Container, typename WriteableType>
			DAW_ATTRIB_INLINE constexpr void
			reserve_array_output( WriteableType &it, Container const &c ) {
				if constexpr( has_std_size_v<Container> ) {
					constexpr auto width = estimated_json_width_v<JsonElement>;
					if constexpr( width != 0 ) {
						// each element and its separator, then the brackets
						it.reserve( std::size( c ) * ( width + 1U ) + 2U );
					} else if constexpr( JsonElement::expected_type ==
					                       JsonParseTypes::StringRaw or
					                     JsonElement::expected_type ==
					                       JsonParseTypes::StringEscaped ) {
						using element_t =
						  daw::remove_cvref_t<decltype( *std::begin( c ) )>;
						if constexpr( has_std_size_v<element_t> ) {
							// the quotes and separator of each, then the brackets
							auto total = std::size_t{ 2 };
							for( auto const &e : c ) {
								total += std::size( e ) + 3U;
							}
							it.reserve( total );
						}
					}
				}
			}

			DAW_JSON_MAKE_REQ_TRAIT(
			  is_view_like_v, ( (void)( std::begin( std::declval<T &>( ) ) ),
			                    (void)( std::end( std::declval<T &>( ) ) ),
			                    (void)( std::declval<typename T::value_type>( ) ) ) );

			template<typename JsonMember, typename WriteableType,
			         json_options_t SerializationOptions, typename parse_to_t>
			[[nodiscard]] static constexpr serialization_policy<WriteableType,
			                                                    SerializationOptions>
			to_json_string_array(
			  serialization_policy<WriteableType, SerializationOptions> it,
			  parse_to_t const &value ) {

				using array_t = json_result_t<JsonMember>;
				if constexpr( is_view_like_v<array_t> ) {
					static_assert(
					  std::is_convertible_v<parse_to_t, array_t>,
					  "value must be convertible to specified type in class contract" );
				} else {
					static_assert(
					  is_pointer_like_v<array_t>,
					  "This is a special case for pointer like(T*, unique_ptr<T>, "
					  "shared_ptr<T>) arrays.  In the to_json_data it is required to "
					  "encode the size of the data with the pointer.  Will take any "
					  "Container like type, but std::span like types work too" );
					static_assert(
					  is_view_like_v<parse_to_t>,
					  "This is a special case for pointer like(T*, unique_ptr<T>, "
					  "shared_ptr<T>) arrays.  In the to_json_data it is required to "
					  "encode the size of the data with the pointer.  Will take any "
					  "Container like type, but std::span like types work too" );
				}

				reserve_array_output<typename JsonMember::json_element_t>( it, value );
				it.put( '[' );
				it.add_indent( );
				auto first = std::begin( value );
				auto last = std::end( value );
				bool const has_elements = first != last;
				while( first != last ) {
					it.next_member( );
					it = to_daw_json_string<typename JsonMember::json_element_t,
					                        JsonMember::json_element_t::expected_type>(
					  it, *first );
					++first;
					if( first != last ) {
						it.put( ',' );
					}
				}
				it.del_indent( );
				if constexpr( it.output_trailing_comma ==
				              options::OutputTrailingComma::Yes ) {
					if( has_elements ) {
						it.put( ',' );
					}
				}
				if( has_elements ) {
					it.next_member( );
				}
				it.put( ']' );
				return it;
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_sized_array( WriteableType it, parse_to_t const &value ) {
				return to_json_string_array<JsonMember>( it, value );
			}

			template<typename Key, typename Value>
			static constexpr Key const &
			json_get_key( std::pair<Key, Value> const &kv ) {
				return kv.first;
			}

			template<typename Key, typename Value>
			static constexpr Value const &
			json_get_value( std::pair<Key, Value> const &kv ) {
				return kv.second;
			}

			template<typename JsonMember, typename WriteableType,
			         json_options_t SerializeOptions, typename parse_to_t>
			[[nodiscard]] static constexpr serialization_policy<WriteableType,
			                                                    SerializeOptions>
			to_json_string_kv_array(
			  serialization_policy<WriteableType, SerializeOptions> it,
			  parse_to_t const &value ) {

				static_assert(
				  std::is_convertible_v<parse_to_t, json_result_t<JsonMember>>,
				  "value must be convertible to specified type in class contract" );
				using key_t = typename JsonMember::json_key_t;
				using value_t = typename JsonMember::json_value_t;
				it.put( '[' );
				it.add_indent( );
				auto first = std::begin( value );
				auto last = std::end( value );
				bool const has_elements = first != last;
				while( first != last ) {
					it.next_member( );
					it.put( '{' );
					it.add_indent( );
					it.next_member( );
					// Append Key Name
					it.write( '"', encode_member_name_v<key_t>, "\":", it.space );
					// Append Key Value
					it = to_daw_json_string<key_t, key_t::expected_type>(
					  it, json_get_key( *first ) );

					it.put( ',' );
					// Append Value Name
					it.next_member( );
					it.write( '"', encode_member_name_v<value_t>, "\":", it.space );
					// Append Value Value
					it = to_daw_json_string<value_t, value_t::expected_type>(
					  it, json_get_value( *first ) );

					it.del_indent( );
					if constexpr( it.output_trailing_comma ==
					              options::OutputTrailingComma::Yes ) {
						if( has_elements ) {
							it.put( ',' );
						}
					}
					it.next_member( );
					it.put( '}' );
					++first;
					if( first != last ) {
						it.put( ',' );
					}
				}
				it.del_indent( );
				if constexpr( it.output_trailing_comma ==
				              options::OutputTrailingComma::Yes ) {
					if( has_elements ) {
						it.put( ',' );
					}
				}
				if( has_elements ) {
					it.next_member( );
				}
				it.put( ']' );
				return it;
			}

			template<typename JsonMember, typename WriteableType,
			         json_options_t SerializationOptions, typename parse_to_t>
			[[nodiscard]] static constexpr serialization_policy<WriteableType,
			                                                    SerializationOptions>
			to_json_string_kv(
			  serialization_policy<WriteableType, SerializationOptions> it,
			  parse_to_t const &value ) {

				it.put( '{' );
				it.add_indent( );
				auto first = std::begin( value );
				auto last = std::end( value );
				bool const has_elements = first != last;
				while( first != last ) {
					auto const &v = *first;
					it.next_member( );
					it = to_daw_json_string<typename JsonMember::json_key_t,
					                        JsonMember::json_key_t::expected_type>(
					  it, json_get_key( v ) );
					it.write( ':', it.space );
					it = to_daw_json_string<typename JsonMember::json_element_t,
					                        JsonMember::json_element_t::expected_type>(
					  it, json_get_value( v ) );
					++first;
					if( first != last ) {
						it.put( ',' );
					}
				}
				it.del_indent( );
				if constexpr( it.output_trailing_comma ==
				              options::OutputTrailingComma::Yes ) {
					if( has_elements ) {
						it.put( ',' );
					}
				}
				if( has_elements ) {
					it.next_member( );
				}
				it.put( '}' );
				return it;
			}

			template<typename JsonMember, typename WriteableType, typename T>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_submember( WriteableType it, daw::string_view path,
			                          T const &value );

			template<typename JsonMember, typename WriteableType, typename T>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_submember_array( WriteableType it, daw::string_view path,
			                                T const &value ) {
				auto const index = pop_json_path( path );
				// Only index zero can be reconstructed without inventing preceding
				// array elements. This is a runtime output error because serialization
				// is the operation that requires this stronger path invariant.
				daw_json_ensure( index.found_char == ']' and
				                   index.current.size( ) == 1 and
				                   index.current.front( ) == '0',
				                 ErrorReason::OutputError );

				it.put( '[' );
				it.add_indent( );
				it.next_member( );
				if( path.empty( ) ) {
					using member_type = typename JsonMember::member_type;
					it = to_daw_json_string<member_type, member_type::expected_type>(
					  it, value );
				} else {
					it = to_json_string_submember<JsonMember>( it, path, value );
				}
				it.del_indent( );
				if constexpr( it.output_trailing_comma ==
				              options::OutputTrailingComma::Yes ) {
					it.put( ',' );
				}
				it.next_member( );
				it.put( ']' );
				return it;
			}

			template<typename JsonMember, typename WriteableType, typename T>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_submember( WriteableType it, daw::string_view path,
			                          T const &value ) {
				auto const path_item = pop_json_path( path );
				if( path_item.current.empty( ) ) {
					daw_json_ensure( path_item.found_char == '[',
					                 ErrorReason::OutputError );
					return to_json_string_submember_array<JsonMember>( it, path, value );
				}

				it.put( '{' );
				it.add_indent( );
				it.next_member( );
				it.put( '"' );
				auto name = path_item.current;

				while( not name.empty( ) ) {
					auto const segment = name.pop_front_until( '\\', daw::nodiscard );
					it = encode_name( it, segment );
					if( name.empty( ) ) {
						break;
					}
					name.remove_prefix( );
					daw_json_ensure( not name.empty( ), ErrorReason::OutputError );
					it = encode_name( it, name.pop_front( 1 ) );
				}
				it.write( "\":", it.space );

				if( path_item.found_char == '[' ) {
					it = to_json_string_submember_array<JsonMember>( it, path, value );
				} else if( path.empty( ) ) {
					using member_type = typename JsonMember::member_type;
					it = to_daw_json_string<member_type, member_type::expected_type>(
					  it, value );
				} else {
					it = to_json_string_submember<JsonMember>( it, path, value );
				}
				it.del_indent( );
				if constexpr( it.output_trailing_comma ==
				              options::OutputTrailingComma::Yes ) {
					it.put( ',' );
				}
				it.next_member( );
				it.put( '}' );
				return it;
			}

			template<typename JsonMember, JsonParseTypes Tag, typename WriteableType,
			         typename parse_to_t>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr WriteableType
			to_daw_json_string( WriteableType it, parse_to_t const &value ) {
				if constexpr( Tag == JsonParseTypes::Real ) {
					return to_json_string_real<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Signed ) {
					return to_json_string_signed<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Unsigned ) {
					return to_json_string_unsigned<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Null ) {
					return to_json_string_null<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Bool ) {
					return to_json_string_bool<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::StringRaw ) {
					return to_json_string_string_raw<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::StringEscaped or
				                     Tag == JsonParseTypes::StringInsitu ) {
					return to_json_string_string_escaped<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Date ) {
					return to_json_string_date<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Custom ) {
					return to_json_string_custom<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Class ) {
					return to_json_string_class<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::KeyValue ) {
					return to_json_string_kv<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::KeyValueArray ) {
					return to_json_string_kv_array<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Array ) {
					return to_json_string_array<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::SizedArray ) {
					return to_json_string_sized_array<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Variant ) {
					return to_json_string_variant<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::VariantTagged ) {
					return to_json_string_variant_tagged<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::VariantIntrusive ) {
					return to_json_string_variant_intrusive<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Tuple ) {
					return to_json_string_tuple<JsonMember>( it, value );
				} else if constexpr( Tag == JsonParseTypes::Submember ) {
					return to_json_string_submember<JsonMember>(
					  it, JsonMember::json_path, value );
#if defined( DAW_JSON_HAS_REFLECTION )
				} else if constexpr( Tag == JsonParseTypes::ReflectedClass ) {
					return to_json_string_reflected_class<JsonMember>( it, value );
#endif
				} else /*if constexpr( Tag == JsonParseTypes::Unknown )*/ {
					static_assert( Tag == JsonParseTypes::Unknown,
					               "Unexpected JsonParseType" );
					return to_json_string_unknown<JsonMember>( it, value );
				}
			}

			template<typename JsonMember, typename WriteableType, typename T>
			[[nodiscard]] static constexpr WriteableType
			member_to_string( WriteableType it, T const &value ) {
				return to_daw_json_string<JsonMember, JsonMember::expected_type>(
				  std::move( it ), value );
			}

			template<typename>
			struct missing_required_mapping_for {};

			// This is only ever called in a constant expression. But will not
			// compile if exceptions are disabled and it tries to throw
			template<typename Name>
			[[noreturn]] DAW_ATTRIB_NOINLINE void missing_required_mapping_error( ) {
#if defined( DAW_USE_EXCEPTIONS )
				throw missing_required_mapping_for<Name>{ };
#else
				std::terminate( );
#endif
			}

			template<typename, typename...>
			struct find_names_in_pack;

			template<typename Needle, typename... Haystack>
			struct find_names_in_pack<Needle, daw::fwd_pack<Haystack...>> {
			private:
				static constexpr daw::simple_array<daw::string_view,
				                                   sizeof...( Haystack )>
				  names = { Haystack::name... };
				static_assert( ( ( Haystack::name == Needle::name ) or ... ),
				               "Name must exist" );

			public:
				static DAW_CONSTEVAL std::size_t find_position( ) {
					std::size_t n = 0;
					for( ; n < sizeof...( Haystack ); ++n ) {
						if( Needle::name == names[n] ) {
							return n;
						}
					}
					if( n >= sizeof...( Haystack ) ) {
						missing_required_mapping_error<Needle>( );
					}
					DAW_UNREACHABLE( );
				}

				static constexpr std::size_t value = find_position( );
			};

			template<typename Needle, typename... Haystack>
			inline static constexpr std::size_t find_names_in_pack_v =
			  find_names_in_pack<Needle, Haystack...>::value;

			template<std::size_t pos, typename JsonMember, typename NamePack,
			         typename WriteableType, json_options_t SerializationOptions,
			         typename TpArgs, typename Value, typename VisitedMembers>
			static constexpr void dependent_member_to_json_str(
			  bool &is_first,
			  serialization_policy<WriteableType, SerializationOptions> it,
			  TpArgs const &args, Value const &v, VisitedMembers &visited_members ) {
				if constexpr( not has_dependent_member_v<JsonMember> ) {
					(void)is_first;
					(void)it;
					(void)args;
					(void)v;
					(void)visited_members;
					return;
				} else {
					using base_member_t = typename daw::conditional_t<
					  is_json_nullable_v<JsonMember>,
					  ident_trait<json_nullable_member_type_t, JsonMember>,
					  daw::traits::identity<JsonMember>>::type;

					using dependent_member = dependent_member_t<base_member_t>;

					using daw::get;
					using std::get;
					static_assert( is_a_json_type_v<JsonMember>,
					               "Unsupported data type" );
					if constexpr( is_json_nullable_v<JsonMember> ) {
						if constexpr( JsonMember::nullable == JsonNullable::Nullable ) {
							// We have no requirement to output this member when it's null
							if( not get<pos>( args ) ) {
								return;
							}
						}
					}
					if( daw::algorithm::contains( std::data( visited_members ),
					                              daw::data_end( visited_members ),
					                              dependent_member::name ) ) {
						// Already outputted this member
						return;
					}
					visited_members.push_back( dependent_member::name );
					if( not is_first ) {
						it.put( ',' );
					}
					it.next_member( );
					is_first = false;
					it.write(
					  '"', encode_member_name_v<dependent_member>, "\":", it.space );

					if constexpr( has_switcher_v<base_member_t> ) {
						it = member_to_string<dependent_member>(
						  it, typename base_member_t::switcher{ }( v ) );
					} else {
						using idx =
						  daw::constant<find_names_in_pack_v<dependent_member, NamePack>>;
						it =
						  member_to_string<dependent_member>( it, get<idx::value>( args ) );
					}
					(void)it;
				}
			}

			/// Passed in place of the visited member names when no name can be
			/// written twice: the class has no dependent members and no two
			/// members share a name
			struct no_visited_members_t {};

			/// True when two of the members have the same name. Decided at compile
			/// time, so a class without them does not track the names it has
			/// written
			template<typename... JsonMembers>
			constexpr bool has_repeated_member_names( ) {
				if constexpr( sizeof...( JsonMembers ) < 2 ) {
					return false;
				} else {
					daw::string_view const names[] = { daw::string_view(
					  std::data( JsonMembers::name ),
					  std::size( JsonMembers::name ) )... };
					for( std::size_t n = 0; n < sizeof...( JsonMembers ); ++n ) {
						for( std::size_t m = n + 1; m < sizeof...( JsonMembers ); ++m ) {
							if( names[n] == names[m] ) {
								return true;
							}
						}
					}
					return false;
				}
			}

			template<std::size_t pos, typename JsonMember, typename WriteableType,
			         json_options_t SerializationOptions, typename Tuple,
			         typename Value, typename Visited>
			static constexpr void to_json_str(
			  bool &is_first,
			  serialization_policy<WriteableType, SerializationOptions> &it,
			  Tuple const &tp, Value const &, Visited &visited_members ) {
				if constexpr( std::is_same_v<Visited, no_visited_members_t> ) {
					(void)visited_members;
				} else {
					DAW_CPP23_STATIC_LOCAL constexpr auto json_member_name =
					  daw::string_view( std::data( JsonMember::name ),
					                    std::size( JsonMember::name ) );
					if( daw::algorithm::contains( std::data( visited_members ),
					                              daw::data_end( visited_members ),
					                              json_member_name ) ) {
						return;
					}
					visited_members.push_back( json_member_name );
				}
				static_assert( is_a_json_type_v<JsonMember>, "Unsupported data type" );
				if constexpr( is_json_nullable_v<JsonMember> ) {
					if constexpr( JsonMember::nullable == JsonNullable::Nullable ) {
						if( not concepts::nullable_value_has_value( get<pos>( tp ) ) ) {
							return;
						}
						if constexpr( has_null_checker_v<JsonMember> ) {
							if( typename JsonMember::is_null_checker{ }( get<pos>( tp ) ) ) {
								return;
							}
						}
					}
				}
				if( not is_first ) {
					it.put( ',' );
				}
				it.next_member( );
				is_first = false;
				it.write( '"', encode_member_name_v<JsonMember>, "\":", it.space );

				it = member_to_string<JsonMember>( std::move( it ), get<pos>( tp ) );
			}

			template<std::size_t TupleIdx, typename JsonMember,
			         typename WriteableType, json_options_t SerializerOptions,
			         template<class...> class Tuple, typename... Args>
			static constexpr void to_json_ordered_str(
			  std::size_t &array_idx, std::size_t array_size,
			  serialization_policy<WriteableType, SerializerOptions> &it,
			  Tuple<Args...> const &tp ) {

				using json_member_type = ordered_member_subtype_t<JsonMember>;
				static_assert( is_a_json_type_v<json_member_type>,
				               "Unsupported data type" );
				// json_tagged_variant like members cannot work as we have no member
				// names to work with
				static_assert(
				  not is_a_json_tagged_variant_v<json_member_type>,
				  "JSON tagged variant types are not supported when inside an array "
				  "as an ordered structure" );

				if constexpr( is_an_ordered_member_v<JsonMember> ) {
					for( ; array_idx < JsonMember::member_index; ++array_idx ) {
						it.next_member( );
						it.write( "null," );
						it.next_member( );
					}
				}
				it = member_to_string<json_member_type>( it, get<TupleIdx>( tp ) );
				++array_idx;
				if( array_idx < array_size ) {
					it.put( ',' );
					it.next_member( );
				}
			}

			/// Write `significand * 10^exponent` in fixed notation.  The
			/// significand's digits are converted once, filling backwards from
			/// its known length, then copied out around the decimal point.  This
			/// needs no division by a runtime power of ten and keeps the leading
			/// zeroes of the fraction, so they need not be counted.
			///
			///   whole_dig > 0   ddd.ddd      digits split at whole_dig
			///   whole_dig <= 0  0.000ddd     -whole_dig zeroes after the point
			///   exponent >= 0   ddd000       exponent zeroes, ".0" in Decimal mode
			///
			/// `decimal_places` pads the fraction with zeroes when Precision is set
			/// in Decimal mode.
			template<options::FPOutputFormat fp_output_format, unsigned Precision,
			         typename UInt, typename WriteableType>
			constexpr WriteableType
			write_fixed_notation( WriteableType out_it, UInt significand,
			                      std::int32_t exponent, unsigned digit_values,
			                      unsigned decimal_places ) {
				static_assert( daw::is_unsigned_v<UInt> );
				// Large enough for the digits of any unsigned 64bit significand
				char digits[24]{ };
				char *const digits_last = digits + digit_values;
				{
					char *ptr = digits_last;
					while( significand >= 100U ) {
						auto const tmp = static_cast<std::size_t>( significand % 100U );
						significand /= 100U;
						ptr -= 2;
						// digits100 holds each pair low digit first
						ptr[0] = digits100[tmp][1];
						ptr[1] = digits100[tmp][0];
					}
					if( significand >= 10U ) {
						ptr -= 2;
						ptr[0] = digits100[static_cast<std::size_t>( significand )][1];
						ptr[1] = digits100[static_cast<std::size_t>( significand )][0];
					} else {
						*--ptr = static_cast<char>( '0' + static_cast<char>( significand ) );
					}
				}
				auto const put_zeros = [&]( std::size_t count ) {
					constexpr char zeros[] = "00000000000000000000000000000000";
					constexpr std::size_t zeros_size = sizeof( zeros ) - 1U;
					while( count > zeros_size ) {
						out_it.copy_buffer( zeros, zeros + zeros_size );
						count -= zeros_size;
					}
					out_it.copy_buffer( zeros, zeros + count );
				};
				auto const pad_fraction = [&] {
					if constexpr( Precision != daw::max_value<unsigned> ) {
						auto const fraction_digits = static_cast<unsigned>( -exponent );
						if( fraction_digits < decimal_places ) {
							put_zeros( decimal_places - fraction_digits );
						}
					}
				};

				if( exponent >= 0 ) {
					out_it.copy_buffer( digits, digits_last );
					put_zeros( static_cast<std::size_t>( exponent ) );
					if constexpr( fp_output_format == options::FPOutputFormat::Decimal ) {
						if constexpr( Precision == daw::max_value<unsigned> ) {
							out_it.write( ".0" );
						} else {
							if( decimal_places != 0 ) {
								out_it.put( '.' );
								put_zeros( decimal_places );
							}
						}
					}
					return out_it;
				}
				auto const whole_dig = static_cast<std::int32_t>( digit_values ) + exponent;
				if( whole_dig <= 0 ) {
					out_it.write( "0." );
					put_zeros( static_cast<std::size_t>( -whole_dig ) );
					out_it.copy_buffer( digits, digits_last );
					pad_fraction( );
					return out_it;
				}
				char const *const point = digits + whole_dig;
				out_it.copy_buffer( digits, point );
				out_it.put( '.' );
				out_it.copy_buffer( point, digits_last );
				pad_fraction( );
				return out_it;
			}

			/// Auto is the default and mostly takes the scientific path for
			/// arbitrary values.  Inlining the fixed path there made gcc optimize
			/// the rest of to_chars less well, so keep it out of line
			template<options::FPOutputFormat fp_output_format, unsigned Precision,
			         typename UInt, typename WriteableType>
			DAW_ATTRIB_NOINLINE constexpr WriteableType
			write_fixed_notation_noinline( WriteableType out_it, UInt significand,
			                               std::int32_t exponent,
			                               unsigned digit_values,
			                               unsigned decimal_places ) {
				return write_fixed_notation<fp_output_format, Precision>(
				  out_it, significand, exponent, digit_values, decimal_places );
			}

			/// Convert a finite floating-point value to JSON number text.
			///
			/// Dragonbox first produces an unsigned decimal representation where
			///
			///   value = significand * 10^exponent
			///
			/// and `digit_values` is the number of digits in the significand.
			/// Consequently, `whole_dig = digit_values + exponent` describes the
			/// decimal-point position.  For example:
			///
			///   123.45  -> significand=12345, exponent=-2, whole_dig=3
			///   0.00123 -> significand=123,   exponent=-5, whole_dig=-2
			///   12000   -> significand=12,    exponent=3
			///
			/// The sign is ignored by `to_decimal` and emitted separately from the
			/// original IEEE-754 bits.  Zero is handled first, so negative zero is
			/// serialized without a minus sign ("0.0" in Decimal mode and "0" in
			/// the other modes).
			///
			/// Scientific mode delegates the digits and exponent formatting to
			/// Dragonbox.  Auto mode does the same when the decimal-point position
			/// is below -4 or above 6.  Otherwise fixed notation is assembled by:
			///
			///  * prefixing "0." and any required zeroes when |value| < 1;
			///  * splitting the significand into whole and fractional portions
			///    when the exponent is negative, preserving leading fractional
			///    zeroes; or
			///  * appending zeroes when the exponent is nonnegative, followed by
			///    ".0" in Decimal mode.
			///
			/// NaN and infinity are rejected or serialized by the caller before
			/// this function is invoked.

			template<options::FPOutputFormat fp_output_format, unsigned Precision,
			         typename Real, typename WriteableType>
			constexpr WriteableType to_chars( Real const &value,
			                                  WriteableType out_it ) {
				daw::jkj::dragonbox::unsigned_fp_t<Real> dec =
				  daw::jkj::dragonbox::to_decimal(
				    value, daw::jkj::dragonbox::policy::sign::ignore );
				auto const original_digits =
				  daw::jkj::dragonbox::to_chars_detail::decimal_length(
				    dec.significand );
				static_assert(
				  daw::max_digits10<Real> < daw::digits10<std::uintmax_t>,
				  "The integer pow10 table must cover every Dragonbox significand "
				  "digit" );
				unsigned decimal_places = 0;
				unsigned scientific_places = 0;
				// Round a decimal significand to a requested number of significant
				// digits.  Dragonbox gives us the exact shortest decimal, so doing
				// this here avoids a second (and potentially lossy) conversion.
				auto round_significand = [&]( unsigned digits ) constexpr {
					if( digits == 0 ) {
						digits = 1;
					}
					if( original_digits <= digits ) {
						return;
					}
					auto const remove = original_digits - digits;
					using carrier_t = decltype( dec.significand );
					auto const divisor =
					  static_cast<carrier_t>( daw::cxmath::pow10( remove ) );
					auto quotient = dec.significand / divisor;
					auto const remainder = dec.significand % divisor;
					auto const halfway = divisor / 2;
					if( remainder > halfway or
					    ( remainder == halfway and ( quotient & 1U ) != 0U ) ) {
						++quotient;
					}
					dec.significand = quotient;
					dec.exponent += static_cast<int>( remove );
					if( daw::jkj::dragonbox::to_chars_detail::decimal_length(
					      dec.significand ) > digits ) {
						// Rounding 9.99 to two digits, for example, produces 10.
						dec.significand /= 10;
						++dec.exponent;
					}
				};
				if constexpr( Precision != daw::max_value<unsigned> ) {
					if constexpr( fp_output_format == options::FPOutputFormat::Auto ) {
						// trim sig digits to at most precision and adjust exponent as
						// needed auto chosen decimal/scientific
						round_significand( Precision );
					} else if constexpr( fp_output_format ==
					                     options::FPOutputFormat::Decimal ) {
						// fixed width/padded to Precisioin in Decimal notation
						decimal_places = Precision;
						if( dec.exponent < -static_cast<int>( Precision ) ) {
							using carrier_t = decltype( dec.significand );
							auto const remove = static_cast<unsigned>(
							  -static_cast<long long>( dec.exponent ) - Precision );
							if( remove > original_digits ) {
								// The discarded power of ten is larger than the entire
								// significand, so the value is strictly below half of the
								// least retained decimal place.  It rounds to zero without
								// constructing a power of ten that cannot fit in carrier_t.
								dec.significand = 0;
							} else {
								auto const divisor =
								  static_cast<carrier_t>( daw::cxmath::pow10( remove ) );
								auto quotient = dec.significand / divisor;
								auto const remainder = dec.significand % divisor;
								auto const halfway = divisor / 2;
								if( remainder > halfway or
								    ( remainder == halfway and ( quotient & 1U ) != 0U ) ) {
									++quotient;
								}
								dec.significand = quotient;
							}
							dec.exponent = -static_cast<int>( Precision );
						}
					} else if constexpr( fp_output_format ==
					                     options::FPOutputFormat::Scientific ) {
						// fixed width/padded to Precisioin in Scientific
						scientific_places = Precision;
						round_significand( Precision + 1 );
						// Scientific output requires exactly Precision digits after
						// the point.  Add insignificant zeroes to the significand.
						unsigned const wanted = Precision + 1;
						unsigned current =
						  daw::jkj::dragonbox::to_chars_detail::decimal_length(
						    dec.significand );
						while( current < wanted and current < 19 ) {
							dec.significand *= 10;
							--dec.exponent;
							++current;
						}
					} else if constexpr( fp_output_format ==
					                     options::FPOutputFormat::Minimum ) {
						// trim to at most Precision significant digits.  Use smallest rep
						round_significand( Precision );
					}
				}
				auto const digit_values =
				  daw::jkj::dragonbox::to_chars_detail::decimal_length(
				    dec.significand );

				auto const br = [&] {
					if constexpr( std::is_same_v<Real, float> ) {
						return daw::jkj::dragonbox::ieee754_bits( value );
					} else {
						return daw::jkj::dragonbox::ieee754_bits(
						  static_cast<double>( value ) );
					}
				}( );
				if( dec.significand == 0 ) {
					if( fp_output_format == options::FPOutputFormat::Decimal ) {
						out_it.put( '0' );
						if constexpr( Precision != daw::max_value<unsigned> ) {
							if( decimal_places != 0 ) {
								out_it.put( '.' );
								for( unsigned n = 0; n < decimal_places; ++n ) {
									out_it.put( '0' );
								}
							}
						} else {
							out_it.write( ".0" );
						}
					} else {
						out_it.put( '0' );
					}
					return out_it;
				}
				if( br.is_negative( ) ) {
					out_it.put( '-' );
				}
				if constexpr( fp_output_format ==
				              options::FPOutputFormat::Scientific ) {
					char buff[50]{ };
					char *ptr = buff;
					ptr = daw::jkj::dragonbox::to_chars_detail::to_chars(
					  dec, ptr, digit_values );
					if( scientific_places == 0 ) {
						out_it.copy_buffer( buff, ptr );
					} else {
						char const *epos = buff;
						while( epos != ptr and *epos != 'e' ) {
							++epos;
						}
						char const *dot = buff;
						while( dot != epos and *dot != '.' ) {
							++dot;
						}
						if( dot == epos ) {
							out_it.copy_buffer( buff, epos );
							out_it.put( '.' );
						} else {
							out_it.copy_buffer( buff, dot + 1 );
							out_it.copy_buffer( dot + 1, epos );
						}
						unsigned count =
						  dot == epos ? 0U : static_cast<unsigned>( epos - dot - 1 );
						while( count < scientific_places ) {
							out_it.put( '0' );
							++count;
						}
						out_it.copy_buffer( epos, ptr );
					}
					return out_it;
				} else if constexpr( fp_output_format ==
				                     options::FPOutputFormat::Auto ) {
					auto const whole_dig =
					  static_cast<std::int32_t>( digit_values ) + dec.exponent;
					if( ( whole_dig < -4 ) | ( whole_dig > 6 ) ) {
						char buff[50]{ };
						char *ptr = buff;
						ptr = daw::jkj::dragonbox::to_chars_detail::to_chars(
						  dec, ptr, digit_values );
						out_it.copy_buffer( buff, ptr );
						return out_it;
					}
				}
				if constexpr( fp_output_format == options::FPOutputFormat::Auto ) {
					return write_fixed_notation_noinline<fp_output_format, Precision>(
					  out_it, dec.significand, dec.exponent, digit_values,
					  decimal_places );
				} else {
					return write_fixed_notation<fp_output_format, Precision>(
					  out_it, dec.significand, dec.exponent, digit_values,
					  decimal_places );
				}
			}
		} // namespace json_details
	} // namespace DAW_JSON_VER
} // namespace daw::json

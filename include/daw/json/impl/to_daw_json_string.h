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
#include "daw/json/impl/daw_json_no_overread.h"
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
#include <daw/third_party/ryu/ryu_generic_128.h>
#include <daw/traits/daw_traits_is_explicitly_convertible.h>

#include <array>
#if defined( DAW_HAS_CPP20_CONCEPTS )
#include <concepts>
#endif
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <daw/stdinc/move_fwd_exch.h>
#include <daw/stdinc/tuple_traits.h>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

#if not defined( DAW_JSON_FIXED_IFMA )
#if defined( __AVX512IFMA__ ) and defined( __AVX512VBMI__ ) and \
  defined( __AVX512VL__ ) and defined( __AVX512BW__ )
#define DAW_JSON_FIXED_IFMA 1
#else
#define DAW_JSON_FIXED_IFMA 0
#endif
#endif
#if DAW_JSON_FIXED_IFMA
#include <immintrin.h>
#endif

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details {
			template<options::FPOutputFormat fp_output_format,
			         unsigned Precision = daw::max_value<unsigned>,
			         options::NegativeZeroOutput negative_zero =
			           options::NegativeZeroOutput::MinusZeroPointZero,
			         typename Real, typename WriteableType>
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
			  std::is_convertible_v<
			    decltype( std::data( std::declval<T const &>( ) ) ), char const *>;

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
					if( DAW_UNLIKELY( ( c1 | c2 ) > 0x3FU or cp < 0x800U or
					                  ( cp >> 11U ) == 0x1BU ) ) {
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
				if( DAW_UNLIKELY( ( c1 | c2 | c3 ) > 0x3FU or
				                  cp - 0x1'0000U > 0xF'FFFFU ) ) {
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
			[[nodiscard]] static constexpr WritableType escape_codepoint_to_iterator(
			  WritableType it, json_details::utf8_codepoint &cp, char first_byte ) {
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

			/// Escape [first, last) for output that allows 8-bit strings in one
			/// pass.  fused_scan checks the UTF-8 and finds the escapes in the
			/// same loads, nothing it uses is live across a write.  Runs are only
			/// written at an escape or at the end.  When the UTF-8 is invalid, the
			/// codepoint path takes over from the last escape, so the output is the
			/// same as the codepoint path's.  first must be less than last
			template<typename WritableType>
			[[nodiscard]] DAW_ATTRIB_NOINLINE static WritableType
			copy_escaped_string_fused_simd( WritableType it, char const *first,
			                                char const *const last ) {
				namespace sss = json_details::serialize_string_simd;
				while( true ) {
					auto const r = sss::fused_scan( first, last );
					if( r.kind == sss::fused_scan_result::escapes ) {
						auto mask = r.mask;
						do {
							auto const *const hit = r.block + sss::lowest_set_bit( mask );
							if( hit != first ) {
								it.write( daw::string_view(
								  first, static_cast<std::size_t>( hit - first ) ) );
							}
							it = escape_codepoint_to_iterator<false>(
							  it, static_cast<unsigned char>( *hit ) );
							first = hit + 1;
							mask &= mask - 1U;
						} while( mask != 0 );
						if( first == last ) {
							return it;
						}
						continue;
					}
					if( r.kind == sss::fused_scan_result::end ) {
						it.write( daw::string_view(
						  first, static_cast<std::size_t>( last - first ) ) );
						return it;
					}
					// first is at a codepoint boundary, the codepoint path redoes the
					// rest
					return copy_escaped_string_simd( it, first, last );
				}
			}

			/// True when the output hands out room with reserve( n ) -> char * and
			/// takes it back with commit( n ).  Bytes past what is committed may be
			/// written, so whole blocks can be stored
			template<typename WritableType, typename = void>
			inline constexpr bool is_block_store_output_v = false;

			template<typename WritableType>
			inline constexpr bool is_block_store_output_v<
			  WritableType,
			  std::enable_if_t<
			    std::is_same_v<
			      decltype( std::declval<WritableType &>( ).get( ).reserve(
			        std::size_t{ } ) ),
			      char *> and
			    std::is_void_v<
			      decltype( std::declval<WritableType &>( ).get( ).commit(
			        std::size_t{ } ) )>>> = true;

			namespace direct_escape {
				/// The escaped text of each byte below 0x20, '"' and '\\'.  Bytes 0-5
				/// hold the text, byte 7 its length
				struct entry {
					char text[8];
				};

				inline constexpr auto table = [] {
					auto result = std::array<entry, 256>{ };
					constexpr char hex[] = "0123456789ABCDEF";
					for( std::size_t c = 0; c < 0x20U; ++c ) {
						result[c] = entry{
						  { '\\', 'u', '0', '0', hex[c >> 4U], hex[c & 0xFU], 0, 6 } };
					}
					result['\b'] = entry{ { '\\', 'b', 0, 0, 0, 0, 0, 2 } };
					result['\f'] = entry{ { '\\', 'f', 0, 0, 0, 0, 0, 2 } };
					result['\n'] = entry{ { '\\', 'n', 0, 0, 0, 0, 0, 2 } };
					result['\r'] = entry{ { '\\', 'r', 0, 0, 0, 0, 0, 2 } };
					result['\t'] = entry{ { '\\', 't', 0, 0, 0, 0, 0, 2 } };
					result['"'] = entry{ { '\\', '"', 0, 0, 0, 0, 0, 2 } };
					result['\\'] = entry{ { '\\', '\\', 0, 0, 0, 0, 0, 2 } };
					return result;
				}( );

				/// Write the escape of c, one of the bytes in the table, at out.
				/// Six bytes are always stored
				DAW_ATTRIB_INLINE char *write( char *out, unsigned char c ) {
					auto const &e = table[c];
					std::copy_n( e.text, 6, out );
					return out + static_cast<unsigned char>( e.text[7] );
				}

				/// The bytes [p, p + n), n < block_size, with the lanes from n on
				/// cleared.  It reads the whole block at p when that stays in the
				/// page, a load that cannot fault
				template<typename Simd>
				DAW_ATTRIB_INLINE Simd load_tail( char const *p, std::size_t n ) {
					constexpr std::size_t block_size = Simd::size( );
					auto const result = [&] {
#if not defined( DAW_JSON_NO_OVERREAD )
						constexpr std::uintptr_t page_size = 4096U;
						if( DAW_LIKELY( ( reinterpret_cast<std::uintptr_t>( p ) &
						                  ( page_size - 1U ) ) <=
						                page_size - block_size ) ) {
							return daw::simd::unchecked_load<Simd>( daw::span(
							  reinterpret_cast<unsigned char const *>( p ), block_size ) );
						}
#endif
						unsigned char buff[block_size]{ };
						std::memcpy( buff, p, n );
						return daw::simd::unchecked_load<Simd>(
						  daw::span( buff, block_size ) );
					}( );
					return result & ( json_details::serialize_string_simd::utf8_validate::
					                    lanes_from( n ) ^
					                  Simd( 0xFFU ) );
				}
			} // namespace direct_escape

			/// Escape [first, last) straight into the output's buffer.  Room for
			/// every byte as a \\u escape, plus a block, is reserved once.  Each
			/// block of input is loaded once, checked as UTF-8 and stored whole,
			/// then scanned for escapes.  An escape is written over the stored
			/// block and the loads start again after it.  When the UTF-8 is
			/// invalid, what was stored since the last escape is dropped and the
			/// codepoint path takes over, so the output is the same as the
			/// codepoint path's.  first must be less than last
			template<bool Quoted, typename WritableType>
			[[nodiscard]] DAW_ATTRIB_NOINLINE static WritableType
			copy_escaped_string_direct_general( WritableType it, char const *first,
			                                    char const *const last ) {
				namespace sss = json_details::serialize_string_simd;
				using byte_simd_t = sss::byte_simd_t;
				constexpr std::size_t block_size = sss::block_size;
				auto const escape_bits = []( byte_simd_t input ) {
					return ( ( input ==
					           byte_simd_t( static_cast<unsigned char>( '"' ) ) ) |
					         ( input ==
					           byte_simd_t( static_cast<unsigned char>( '\\' ) ) ) |
					         ( input <=
					           byte_simd_t( static_cast<unsigned char>( 0x1FU ) ) ) )
					  .to_ullong( );
				};

				auto &output = it.get( );
				auto const size = static_cast<std::size_t>( last - first );
				char *const out_first = output.reserve( size * 6U + block_size + 2U );
				char *out = out_first;
				if constexpr( Quoted ) {
					*out++ = '"';
				}
				// Where the bytes since the last escape started, in and out
				char const *scan_first = first;
				char *scan_out = out;
				auto v = sss::utf8_validate::validator( );
				while( true ) {
					std::uint64_t mask = 0;
					while( static_cast<std::size_t>( last - first ) >= block_size ) {
						auto const input = daw::simd::unchecked_load<byte_simd_t>(
						  daw::span( reinterpret_cast<unsigned char const *>( first ),
							           block_size ) );
						v.check( input );
						daw::simd::unchecked_store( out, input );
						mask = escape_bits( input );
						if( mask != 0 ) {
							break;
						}
						first += block_size;
						out += block_size;
					}
					if( mask == 0 ) {
						auto const rest = static_cast<std::size_t>( last - first );
						if( rest != 0 ) {
							auto const input =
							  direct_escape::load_tail<byte_simd_t>( first, rest );
							v.check( input );
							daw::simd::unchecked_store( out, input );
							mask = escape_bits( input ) & sss::low_bits( rest );
						}
						if( mask == 0 ) {
							if( not v.is_valid( ) )
								DAW_UNLIKELY_BRANCH {
									break;
								}
							out += rest;
							if constexpr( Quoted ) {
								*out++ = '"';
							}
							output.commit( static_cast<std::size_t>( out - out_first ) );
							return it;
						}
					}
					// The bytes before the escape are only known to be valid when the
					// whole block is
					if( v.has_error( ) )
						DAW_UNLIKELY_BRANCH {
							break;
						}
					auto const pos = sss::lowest_set_bit( mask );
					first += pos;
					out = direct_escape::write( out + pos,
					                            static_cast<unsigned char>( *first ) );
					++first;
					if( first == last ) {
						if constexpr( Quoted ) {
							*out++ = '"';
						}
						output.commit( static_cast<std::size_t>( out - out_first ) );
						return it;
					}
					// An escape is ASCII, the next byte starts a codepoint
					v = sss::utf8_validate::validator( );
					scan_first = first;
					scan_out = out;
				}
				output.commit( static_cast<std::size_t>( scan_out - out_first ) );
				it = copy_escaped_string_simd( it, scan_first, last );
				if constexpr( Quoted ) {
					it.put( '"' );
				}
				return it;
			}

			/// Escape [first, last) straight into the output's buffer, with the
			/// quotes around it when Quoted.  A string shorter than a block that
			/// is ASCII and needs no escapes, the common case, is one load and one
			/// store; nothing for longer strings is set up for it.  The rest go to
			/// copy_escaped_string_direct_general.  first may equal last only when
			/// Quoted
			template<bool Quoted, typename WritableType>
			[[nodiscard]] DAW_ATTRIB_NOINLINE static WritableType
			copy_escaped_string_direct_simd( WritableType it, char const *first,
			                                 char const *const last ) {
				namespace sss = json_details::serialize_string_simd;
				using byte_simd_t [[maybe_unused]] = sss::byte_simd_t;
				constexpr std::size_t block_size = sss::block_size;
				auto const size = static_cast<std::size_t>( last - first );
				if( size < block_size ) {
					auto &output = it.get( );
					char *const out_first = output.reserve( block_size + 2U );
					char *out = out_first;
					if constexpr( Quoted ) {
						*out++ = '"';
						if( size == 0 ) {
							*out++ = '"';
							output.commit( 2 );
							return it;
						}
					}
					constexpr std::uintptr_t page_size = 4096U;
#if not defined( DAW_JSON_NO_OVERREAD )
					if( DAW_LIKELY( ( reinterpret_cast<std::uintptr_t>( first ) &
					                  ( page_size - 1U ) ) <= page_size - block_size ) ) {
						auto const input = daw::simd::unchecked_load<byte_simd_t>(
						  daw::span( reinterpret_cast<unsigned char const *>( first ),
							           block_size ) );
						auto const stop =
						  ( ( input == byte_simd_t( static_cast<unsigned char>( '"' ) ) ) |
							  ( input == byte_simd_t( static_cast<unsigned char>( '\\' ) ) ) |
							  ( input <=
							    byte_simd_t( static_cast<unsigned char>( 0x1FU ) ) ) |
							  ( input >=
							    byte_simd_t( static_cast<unsigned char>( 0x80U ) ) ) )
						    .to_ullong( ) &
						  sss::low_bits( size );
						if( DAW_LIKELY( stop == 0 ) ) {
							// The lanes past size land in the reserved room
							daw::simd::unchecked_store( out, input );
							out += size;
							if constexpr( Quoted ) {
								*out++ = '"';
							}
							output.commit( static_cast<std::size_t>( out - out_first ) );
							return it;
						}
					}
#endif
					(void)page_size;
				}
				return copy_escaped_string_direct_general<Quoted>( it, first, last );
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
							if( not DAW_IS_CONSTANT_EVALUATED_COMPAT( ) and size > 0 ) {
								// Outputs with spare room take whole block stores, others
								// get each run written
								if constexpr( is_block_store_output_v<WritableType> ) {
									return copy_escaped_string_direct_simd<false>(
									  it, data, data + size );
								} else {
									return copy_escaped_string_fused_simd(
									  it, data, data + size );
								}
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
						return copy_escaped_utf8<restrict_high::value>(
						  it, first, last, last );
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
			/// @brief Write a member name that is only known at runtime, escaped so
			/// the output is valid JSON whatever the name holds
			template<typename Writer, typename Name>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr Writer
			encode_name( Writer it, Name &&name ) {
				return utils::copy_to_iterator<true>( it, DAW_FWD( name ) );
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

			/// The separator and name of a member in minified output, ,"name":
			/// Starting one byte in gives "name": for the first member
			template<typename JsonMember>
			[[nodiscard]] constexpr auto encode_member_prefix( ) {
				constexpr auto const &enc = encode_member_name_v<JsonMember>;
				constexpr std::size_t len = enc.size( ) + 4U;
				struct result_t {
					char buff[len + 1];

					[[nodiscard]] constexpr static std::size_t size( ) {
						return len;
					}
					/// "name": without the comma
					[[nodiscard]] constexpr daw::string_view quoted( ) const {
						return daw::string_view( buff + 1, len - 1 );
					}
				};
				result_t r{ };
				r.buff[0] = ',';
				r.buff[1] = '"';
				for( std::size_t n = 0; n < enc.size( ); ++n ) {
					r.buff[n + 2] = enc.buff[n];
				}
				r.buff[len - 2] = '"';
				r.buff[len - 1] = ':';
				return r;
			}

			template<typename JsonMember>
			inline constexpr auto encode_member_prefix_v =
			  encode_member_prefix<JsonMember>( );

			/// Write the separator and name of a member
			template<typename JsonMember, typename Policy>
			DAW_ATTRIB_INLINE constexpr void write_member_prefix( bool &is_first,
			                                                      Policy &it ) {
				constexpr auto const &pre = encode_member_prefix_v<JsonMember>;
				if constexpr( Policy::serialization_format !=
				              options::SerializationFormat::Minified ) {
					// A newline and indent go between the comma and the name
					if( not is_first ) {
						it.put( ',' );
					}
					it.next_member( );
					it.write( pre.quoted( ), it.space );
				} else {
					// Skip the comma on the first member: one write either way
					auto const off = static_cast<std::size_t>( is_first );
					it.write( daw::string_view( pre.buff + off, pre.size( ) - off ) );
				}
				is_first = false;
			}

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

			/// The member's NegativeZeroOutput, or the default for mappings that do
			/// not have one
			template<typename JsonMember, typename = void>
			inline constexpr options::NegativeZeroOutput negative_zero_output_v =
			  options::NegativeZeroOutput::MinusZeroPointZero;

			template<typename JsonMember>
			inline constexpr options::NegativeZeroOutput negative_zero_output_v<
			  JsonMember, std::void_t<decltype( JsonMember::negative_zero_output )>> =
			  JsonMember::negative_zero_output;

			/// std::float16_t and std::bfloat16_t, which Dragonbox converts.  They
			/// do not need daw::uint128_t
			template<typename Real>
			inline constexpr bool is_16bit_fp_v =
#if defined( __STDCPP_FLOAT16_T__ )
			  std::is_same_v<Real, std::float16_t> or
#endif
#if defined( __STDCPP_BFLOAT16_T__ )
			  std::is_same_v<Real, std::bfloat16_t> or
#endif
			  false;

			/// A floating point type other than the standard ones that to_chars
			/// converts: the 16 bit types, and the wide ones Ryu generic 128
			/// converts where daw::uint128_t exists
			template<typename Real>
			inline constexpr bool is_extended_fp_v =
			  is_16bit_fp_v<Real> or daw::ryu_generic_128::is_supported_v<Real>;

			/// NaN and infinity tests.  The 16 bit types test their bits: without
			/// hardware support their comparisons are library calls
			template<typename Real>
			DAW_ATTRIB_INLINE constexpr bool fp_is_nan( Real const &value ) {
				if constexpr( is_16bit_fp_v<Real> ) {
					return daw::jkj::dragonbox::ieee754_bits( value ).is_nan( );
				} else {
					return daw::cxmath::is_nan( value );
				}
			}

			template<typename Real>
			DAW_ATTRIB_INLINE constexpr bool fp_is_inf( Real const &value ) {
				if constexpr( is_16bit_fp_v<Real> ) {
					return daw::jkj::dragonbox::ieee754_bits( value ).is_infinity( );
				} else {
					return daw::cxmath::is_inf( value );
				}
			}

			template<typename JsonMember, typename WriteableType, typename parse_to_t>
			[[nodiscard]] static constexpr WriteableType
			to_json_string_real( WriteableType it, parse_to_t const &value ) {

				static_assert(
				  std::is_convertible_v<parse_to_t, json_result_t<JsonMember>>,
				  "value must be convertible to specified type in class contract" );

				if constexpr( std::is_floating_point_v<json_result_t<JsonMember>> or
				              is_extended_fp_v<json_result_t<JsonMember>> ) {
					if( fp_is_nan( value ) ) {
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
					} else if( fp_is_inf( value ) ) {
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
				if constexpr( daw::is_floating_point_v<parse_to_t> or
				              is_extended_fp_v<parse_to_t> ) {
					constexpr auto negative_zero = negative_zero_output_v<JsonMember>;
					if constexpr( has_fp_precision_v<JsonMember> ) {
						it = to_chars<JsonMember::fp_output_format,
						              JsonMember::precision,
						              negative_zero>( value, it );
					} else {
						it = to_chars<JsonMember::fp_output_format,
						              daw::max_value<unsigned>,
						              negative_zero>( value, it );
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

			/// True when the output is a char * the number can be written to
			/// directly
			template<typename WriteableType, typename = void>
			inline constexpr bool is_char_ptr_output_v = false;

			template<typename WriteableType>
			inline constexpr bool is_char_ptr_output_v<
			  WriteableType, std::enable_if_t<std::is_same_v<
			                   daw::remove_cvref_t<
			                     decltype( std::declval<WriteableType &>( ).get( ) )>,
			                   char *>>> = true;

			/// True when the output hands out room with reserve( n ) -> char * and
			/// takes it back with commit( n ), like string_writer
			template<typename WriteableType, typename = void>
			inline constexpr bool is_reserve_commit_output_v = false;

			template<typename WriteableType>
			inline constexpr bool is_reserve_commit_output_v<
			  WriteableType,
			  std::enable_if_t<
			    std::is_same_v<
			      decltype( std::declval<WriteableType &>( ).get( ).reserve(
			        std::size_t{ } ) ),
			      char *> and
			    std::is_void_v<
			      decltype( std::declval<WriteableType &>( ).get( ).commit(
			        std::size_t{ } ) )>>> = true;

			/// Write a short number's text with `writer( char * ) -> char *end`,
			/// at most 48 bytes.  A char * output, or one with reserve/commit, gets
			/// it in place; anything else gets it from a local buffer in one write
			template<typename WriteableType, typename Writer>
			DAW_ATTRIB_INLINE constexpr void
			write_number_text( WriteableType &it, Writer const &writer ) {
				if constexpr( is_char_ptr_output_v<WriteableType> ) {
					char *&dst = it.get( );
					dst = writer( dst );
				} else if constexpr( is_reserve_commit_output_v<WriteableType> ) {
					auto &out = it.get( );
					char *const first = out.reserve( 48 );
					out.commit( static_cast<std::size_t>( writer( first ) - first ) );
				} else {
					char buff[48]{ };
					it.copy_buffer( buff, writer( buff ) );
				}
			}

			/// Write the 8 digits of `value`, leading zeroes included, to
			/// p[0, 8).  `value` must be below 10^8.  This is jeaiii's method
			/// (James Edward Anhalt III): one multiply turns `value` into a 32.32
			/// fixed point number whose integer part is the first digit pair, then
			/// each multiply of the fraction by 100 brings the next pair into the
			/// integer part.  The constant was checked against every value below
			/// 10^8
			DAW_ATTRIB_INLINE constexpr void write_8_digits( char *p,
			                                                 std::uint32_t value ) {
				constexpr std::uint64_t magic =
				  ( std::uint64_t{ 1 } << 51U ) / 1'000'000U + 2U;
				std::uint64_t t = ( ( magic * value ) >> 19U ) + 4U;
				auto const put_pair = [&]( std::size_t pos ) {
					auto const pair = static_cast<std::size_t>( t >> 32U );
					// digits100 holds each pair low digit first
					p[pos] = digits100[pair][1];
					p[pos + 1] = digits100[pair][0];
				};
				put_pair( 0 );
				t = std::uint64_t{ 100 } * static_cast<std::uint32_t>( t );
				put_pair( 2 );
				t = std::uint64_t{ 100 } * static_cast<std::uint32_t>( t );
				put_pair( 4 );
				t = std::uint64_t{ 100 } * static_cast<std::uint32_t>( t );
				put_pair( 6 );
			}

			/// Write the leading digit pair of a jeaiii conversion, 1 digit when
			/// it is below 10
			DAW_ATTRIB_INLINE constexpr char *
			write_lead_digits( char *p, std::uint32_t lead ) {
				if( lead < 10U ) {
					*p = static_cast<char>( '0' + static_cast<char>( lead ) );
					return p + 1;
				}
				p[0] = digits100[lead][1];
				p[1] = digits100[lead][0];
				return p + 2;
			}

			/// Bring the next digit pair of a jeaiii conversion out of the
			/// fraction and write it
			DAW_ATTRIB_INLINE constexpr char *write_next_pair( char *p,
			                                                   std::uint64_t &t ) {
				t = std::uint64_t{ 100 } * static_cast<std::uint32_t>( t );
				auto const pair = static_cast<std::size_t>( t >> 32U );
				p[0] = digits100[pair][1];
				p[1] = digits100[pair][0];
				return p + 2;
			}

			/// Write `value`, below 10^8, without leading zeroes.  jeaiii's
			/// method, picking the scale by magnitude.  Each constant was checked
			/// against every value in its range
			DAW_ATTRIB_INLINE constexpr char *
			write_short_unsigned( char *p, std::uint32_t value ) {
				if( value < 100U ) {
					return write_lead_digits( p, value );
				}
				if( value < 10'000U ) {
					constexpr std::uint64_t magic =
					  ( std::uint64_t{ 1 } << 32U ) / 100U + 1U;
					std::uint64_t t = magic * value;
					p = write_lead_digits( p, static_cast<std::uint32_t>( t >> 32U ) );
					return write_next_pair( p, t );
				}
				if( value < 1'000'000U ) {
					constexpr std::uint64_t magic =
					  ( std::uint64_t{ 1 } << 32U ) / 10'000U + 1U;
					std::uint64_t t = magic * value;
					p = write_lead_digits( p, static_cast<std::uint32_t>( t >> 32U ) );
					p = write_next_pair( p, t );
					return write_next_pair( p, t );
				}
				constexpr std::uint64_t magic =
				  ( std::uint64_t{ 1 } << 51U ) / 1'000'000U + 2U;
				std::uint64_t t = ( ( magic * value ) >> 19U ) + 4U;
				p = write_lead_digits( p, static_cast<std::uint32_t>( t >> 32U ) );
				p = write_next_pair( p, t );
				p = write_next_pair( p, t );
				return write_next_pair( p, t );
			}

			/// Write an unsigned integer of at most 64 bits without leading
			/// zeroes, left to right, and return the end
			template<typename UInt>
			DAW_ATTRIB_INLINE constexpr char *write_unsigned_text( char *p,
			                                                       UInt value ) {
				static_assert( std::is_unsigned_v<UInt> and
				               sizeof( UInt ) <= sizeof( std::uint64_t ) );
				if( value < 100'000'000U ) {
					return write_short_unsigned( p, static_cast<std::uint32_t>( value ) );
				}
				if constexpr( sizeof( UInt ) > sizeof( std::uint32_t ) ) {
					if( value >= 10'000'000'000'000'000ULL ) {
						auto const top = value / 10'000'000'000'000'000ULL;
						auto const low16 = value - top * 10'000'000'000'000'000ULL;
						auto const hi8 = low16 / 100'000'000U;
						p = write_short_unsigned( p, static_cast<std::uint32_t>( top ) );
						write_8_digits( p, static_cast<std::uint32_t>( hi8 ) );
						write_8_digits(
						  p + 8, static_cast<std::uint32_t>( low16 - hi8 * 100'000'000U ) );
						return p + 16;
					}
				}
				auto const hi = value / 100'000'000U;
				p = write_short_unsigned( p, static_cast<std::uint32_t>( hi ) );
				write_8_digits(
				  p, static_cast<std::uint32_t>( value - hi * 100'000'000U ) );
				return p + 8;
			}

			/// Write the exponent of scientific notation, 'e', a '-' when negative
			/// and the digits without leading zeroes, as dragonbox does.
			/// FourDigits is for x87 and binary128, whose exponents reach 4966
			template<bool FourDigits = false>
			DAW_ATTRIB_INLINE constexpr char *write_exponent_text( char *p,
			                                                       std::int32_t e ) {
				*p++ = 'e';
				if( e < 0 ) {
					*p++ = '-';
					e = -e;
				}
				auto const ue = static_cast<std::uint32_t>( e );
				if constexpr( FourDigits ) {
					if( ue >= 1000U ) {
						auto const hi = ue / 100U;
						auto const lo = ue % 100U;
						p[0] = digits100[hi][1];
						p[1] = digits100[hi][0];
						p[2] = digits100[lo][1];
						p[3] = digits100[lo][0];
						return p + 4;
					}
				}
				if( ue >= 100U ) {
					*p++ = static_cast<char>( '0' + static_cast<char>( ue / 100U ) );
					auto const pair = ue % 100U;
					p[0] = digits100[pair][1];
					p[1] = digits100[pair][0];
					return p + 2;
				}
				return write_lead_digits( p, ue );
			}

			/// The text of write_exponent_text in the low bytes of an integer, so
			/// it can go into a vector without a trip through memory
			DAW_ATTRIB_INLINE constexpr std::uint64_t
			exponent_text_bits( std::int32_t e, unsigned &len ) {
				auto const byte = []( char c ) {
					return static_cast<std::uint64_t>( static_cast<unsigned char>( c ) );
				};
				std::uint64_t bits = byte( 'e' );
				unsigned n = 1;
				if( e < 0 ) {
					bits |= byte( '-' ) << 8U;
					n = 2;
					e = -e;
				}
				auto const ue = static_cast<std::uint32_t>( e );
				if( ue >= 100U ) {
					auto const pair = ue % 100U;
					bits |=
					  byte( static_cast<char>( '0' + static_cast<char>( ue / 100U ) ) )
					  << ( 8U * n );
					bits |= byte( digits100[pair][1] ) << ( 8U * ( n + 1U ) );
					bits |= byte( digits100[pair][0] ) << ( 8U * ( n + 2U ) );
					n += 3;
				} else if( ue >= 10U ) {
					bits |= byte( digits100[ue][1] ) << ( 8U * n );
					bits |= byte( digits100[ue][0] ) << ( 8U * ( n + 1U ) );
					n += 2;
				} else {
					bits |= byte( static_cast<char>( '0' + static_cast<char>( ue ) ) )
					        << ( 8U * n );
					n += 1;
				}
				len = n;
				return bits;
			}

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

				if constexpr( ( std::is_enum_v<parse_to_t> or
				                daw::is_integral_v<parse_to_t> ) and
				              sizeof( under_type ) <= sizeof( std::uint64_t ) ) {
					auto const v = static_cast<under_type>( value );
					using unsigned_t = std::make_unsigned_t<under_type>;
					write_number_text( it, [&]( char *p ) {
						if constexpr( JsonMember::literal_as_string ==
						              options::LiteralAsStringOpt::Always ) {
							*p++ = '"';
						}
						auto magnitude = static_cast<unsigned_t>( v );
						if( v < 0 ) {
							*p++ = '-';
							// Wraps to the magnitude, also for the minimum value
							magnitude =
							  static_cast<unsigned_t>( unsigned_t{ 0 } - magnitude );
						}
						p = write_unsigned_text( p, magnitude );
						if constexpr( JsonMember::literal_as_string ==
						              options::LiteralAsStringOpt::Always ) {
							*p++ = '"';
						}
						return p;
					} );
					return it;
				} else if constexpr( std::is_enum_v<parse_to_t> or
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
				if constexpr( ( std::is_enum_v<parse_to_t> or
				                daw::is_integral_v<parse_to_t> ) and
				              not std::is_same_v<under_type, bool> and
				              sizeof( under_type ) <= sizeof( std::uint64_t ) ) {
					auto const v = static_cast<under_type>( value );
					if constexpr( std::is_signed_v<under_type> ) {
						daw_json_ensure( v >= 0, ErrorReason::NumberOutOfRange );
					}
					write_number_text( it, [&]( char *p ) {
						if constexpr( JsonMember::literal_as_string ==
						              options::LiteralAsStringOpt::Always ) {
							*p++ = '"';
						}
						p = write_unsigned_text(
						  p, static_cast<std::make_unsigned_t<under_type>>( v ) );
						if constexpr( JsonMember::literal_as_string ==
						              options::LiteralAsStringOpt::Always ) {
							*p++ = '"';
						}
						return p;
					} );
					return it;
				} else {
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
#if defined( DAW_JSON_HAS_SERIALIZE_STRING_SIMD )
					// The quotes and the text in one reservation, when the output
					// takes block stores and the text gets the default escaping
					if constexpr( utils::is_block_store_output_v<WriteableType> and
					              escape_output_v<JsonMember> !=
					                options::EscapeValidUTF8::AssumeValid and
					              JsonMember::eight_bit_mode ==
					                options::EightBitModes::AllowFull and
					              WriteableType::restricted_string_output !=
					                options::RestrictedStringOutput::
					                  OnlyAllow7bitStrings and
					              is_string_view_like_v<parse_to_t> ) {
						if constexpr( std::is_same_v<daw::remove_cvref_t<
						                               decltype( *std::data( value ) )>,
						                             char> ) {
							if( not DAW_IS_CONSTANT_EVALUATED_COMPAT( ) ) {
								auto const size = std::size( value );
								if( size == 0 ) {
									it.write( "\"\"" );
									return it;
								}
								auto const *const data = std::data( value );
								return utils::copy_escaped_string_direct_simd<true>(
								  it, data, data + size );
							}
						}
					}
#endif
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
				// ISO 8601 years have 4 digits, 0099 not 99.  Others use the
				// expanded form, a sign and the digits: -0001, +12023
				auto year = civil.year;
				if( year < 0 ) {
					it.put( '-' );
					year = -year;
				} else if( year > 9999 ) {
					it.put( '+' );
				}
				for( decltype( year ) place = 1000; place > 1 and year < place;
				     place /= 10 ) {
					it.put( '0' );
				}
				it = utils::integer_to_string( it, year );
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
				  daw::empty_t{ } };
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
				// An empty tuple is [] in pretty output too, as an empty array is
				if constexpr( element_pack::size > 0 ) {
					it.next_member( );
				}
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
				using element_value_t = json_result_t<JsonElement>;
				constexpr auto type = JsonElement::expected_type;
				(void)type;
				if constexpr( type == JsonParseTypes::Signed ) {
					// digits and the sign
					return static_cast<std::size_t>( daw::digits10<element_value_t> ) + 2U;
				} else if constexpr( type == JsonParseTypes::Unsigned ) {
					return static_cast<std::size_t>( daw::digits10<element_value_t> ) + 1U;
				} else if constexpr( type == JsonParseTypes::Real ) {
					// The longest shortest representations, e.g. -1.2345678e-38 and
					// -1.2345678901234567e-308
					if constexpr( std::is_same_v<element_value_t, float> ) {
						return std::size_t{ 16 };
					} else if constexpr( std::is_same_v<element_value_t, double> ) {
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
						using element_t = daw::remove_cvref_t<decltype( *std::begin( c ) )>;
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
				using kv_value_t = typename JsonMember::json_value_t;
				it.put( '[' );
				it.add_indent( );
				auto first = std::begin( value );
				auto last = std::end( value );
				bool const has_elements = first != last;
				while( first != last ) {
					it.next_member( );
					it.put( '{' );
					it.add_indent( );
					// The key is the first member, the value follows it
					bool is_first = true;
					// Append Key Name
					write_member_prefix<key_t>( is_first, it );
					// Append Key Value
					it = to_daw_json_string<key_t, key_t::expected_type>(
					  it, json_get_key( *first ) );

					// Append Value Name
					write_member_prefix<kv_value_t>( is_first, it );
					// Append Value Value
					it = to_daw_json_string<kv_value_t, kv_value_t::expected_type>(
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
					write_member_prefix<dependent_member>( is_first, it );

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
					daw::string_view const names[] = {
					  daw::string_view( std::data( JsonMembers::name ),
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
				write_member_prefix<JsonMember>( is_first, it );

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

			/// Copy a fixed number of bytes.  The fixed size lets the copy compile
			/// to a few vector moves instead of a call
			template<std::size_t N>
			DAW_ATTRIB_INLINE constexpr void copy_fixed( char *dst,
			                                             char const *src ) {
				for( std::size_t n = 0; n < N; ++n ) {
					dst[n] = src[n];
				}
			}

			/// Write the digits of `value` ending at `last` in blocks of 8, so up
			/// to 7 leading zeroes land before the first digit.  The caller needs
			/// that room before the digits
			template<typename UInt>
			DAW_ATTRIB_INLINE constexpr void write_significand_digits( char *last,
			                                                           UInt value ) {
				if constexpr( sizeof( UInt ) > sizeof( std::uint64_t ) ) {
					// Up to 36 digits for binary128.  Take 16 digits at a time with
					// one 128 bit division, then finish in 64 bits
					auto const ten16 = static_cast<UInt>( 10'000'000'000'000'000ULL );
					auto const max64 =
					  static_cast<UInt>( daw::numeric_limits<std::uint64_t>::max( ) );
					while( value > max64 ) {
						auto const q = value / ten16;
						auto const low16 = static_cast<std::uint64_t>( value - q * ten16 );
						auto const hi8 = low16 / 100'000'000U;
						last -= 16;
						write_8_digits( last, static_cast<std::uint32_t>( hi8 ) );
						write_8_digits(
						  last + 8,
						  static_cast<std::uint32_t>( low16 - hi8 * 100'000'000U ) );
						value = q;
					}
					write_significand_digits( last, static_cast<std::uint64_t>( value ) );
					return;
				}
				// A float significand can have 9 digits, so 32 bit values can
				// need a second block too
				while( value >= 100'000'000U ) {
					{
						auto const q = value / 100'000'000U;
						last -= 8;
						write_8_digits(
						  last, static_cast<std::uint32_t>( value - q * 100'000'000U ) );
						value = q;
					}
				}
				write_8_digits( last - 8, static_cast<std::uint32_t>( value ) );
			}

#if DAW_JSON_FIXED_IFMA
			/// Fixed notation for `significand * 10^exponent` when the point falls
			/// inside the digits, 1 <= whole_dig < digit_values <= 17, with
			/// AVX-512 IFMA.  Each 8 digit half of the low 16 digits is broadcast
			/// to the 8 lanes of a register; lane k keeps the low 52 bits of
			/// value * ceil(2^52 / 10^(8-k)), which is the fraction
			/// value / 10^(8-k) mod 1, and a high multiply by 10 brings its first
			/// digit out.  This is Gaëlle Champagne Gareau and Daniel Lemire's
			/// method; lane 0 uses their floor constant and offset.  A byte
			/// permute then gathers the digits around the point, with the sign and
			/// the 17th digit
			///
			/// With exponent_len != 0 the exponent text follows, for scientific
			/// notation with whole == 1.  Returns the text in the low len bytes
			template<bool HasExponent>
			DAW_ATTRIB_INLINE __m256i ifma_number_text( std::uint64_t significand,
			                                            unsigned digit_values,
			                                            unsigned whole, bool negative,
			                                            std::uint64_t exponent_bits,
			                                            unsigned exponent_len,
			                                            unsigned &len ) {
				auto const top = significand / 10'000'000'000'000'000ULL;
				auto const low16 = significand - top * 10'000'000'000'000'000ULL;
				auto const hi8 = low16 / 100'000'000U;
				auto const lo8 = low16 - hi8 * 100'000'000U;

				__m512i const ifma_const = _mm512_setr_epi64( 0x2af31dc,
				                                              0x1ad7f29b,
				                                              0x10c6f7a0c,
				                                              0xa7c5ac472,
				                                              0x68db8bac72,
				                                              0x4189374bc6b,
				                                              0x28f5c28f5c29,
				                                              0x199999999999a );
				__m512i const lane0_offset =
				  _mm512_setr_epi64( 0x1A1A400, 0, 0, 0, 0, 0, 0, 0 );
				__m512i const ten = _mm512_set1_epi64( 10 );
				// '0' for every digit.  Lane 0 of the high half also carries the
				// sign, point and 17th digit in bytes 1, 2 and 3 for the permute,
				// lane 1 the exponent text in bytes 1 to 5
				__m512i const ascii_zero = _mm512_set1_epi64( '0' );
				auto const lane0 = static_cast<long long>(
				  std::uint64_t{ '0' } | ( std::uint64_t{ '-' } << 8U ) |
				  ( std::uint64_t{ '.' } << 16U ) |
				  ( ( std::uint64_t{ '0' } + top ) << 24U ) );
				__m512i const ascii_h = [&] {
					if constexpr( HasExponent ) {
						return _mm512_setr_epi64(
						  lane0,
						  static_cast<long long>( std::uint64_t{ '0' } |
							                        ( exponent_bits << 8U ) ),
						  '0',
						  '0',
						  '0',
						  '0',
						  '0',
						  '0' );
					} else {
						(void)exponent_bits;
						return _mm512_mask_mov_epi64(
						  ascii_zero, 1, _mm512_set1_epi64( lane0 ) );
					}
				}( );

				auto const frac_h = _mm512_madd52lo_epu64(
				  lane0_offset,
				  _mm512_set1_epi64( static_cast<long long>( hi8 ) ),
				  ifma_const );
				auto const frac_l = _mm512_madd52lo_epu64(
				  lane0_offset,
				  _mm512_set1_epi64( static_cast<long long>( lo8 ) ),
				  ifma_const );
				auto const digits_h = _mm512_madd52hi_epu64( ascii_h, ten, frac_h );
				auto const digits_l = _mm512_madd52hi_epu64( ascii_zero, ten, frac_l );

				// Byte 8 * d of digits_h:digits_l is digit d of the 16, byte 1 the
				// sign, 2 the point and 3 the 17th digit.  Output byte j is digit
				// j - sign - (17 - digit_values), one less past the point
				auto const neg = static_cast<unsigned>( negative );
				auto const point = whole + neg;
				auto const start = 17U - digit_values;
				alignas( 64 ) static constexpr std::uint8_t times8[64] = {
				  0,   8,   16,  24,  32,  40,  48,  56,  64,  72,  80,
				  88,  96,  104, 112, 120, 128, 136, 144, 152, 160, 168,
				  176, 184, 192, 200, 208, 216, 224, 232, 240, 248 };
				auto idx = _mm512_add_epi8(
				  _mm512_load_si512( times8 ),
				  _mm512_set1_epi8( static_cast<char>( 8U * ( start - 1U - neg ) ) ) );
				idx = _mm512_mask_sub_epi8( idx,
				                            ~( ( std::uint64_t{ 2 } << point ) - 1U ),
				                            idx,
				                            _mm512_set1_epi8( 8 ) );
				idx = _mm512_mask_mov_epi8(
				  idx, std::uint64_t{ 1 } << point, _mm512_set1_epi8( 2 ) );
				idx = _mm512_mask_mov_epi8( idx, neg, _mm512_set1_epi8( 1 ) );
				idx =
				  _mm512_mask_mov_epi8( idx,
					                      static_cast<std::uint64_t>( start == 0 ) << neg,
					                      _mm512_set1_epi8( 3 ) );
				// The exponent text follows the mantissa, which has no point when it
				// is a single digit
				auto const mantissa_len =
				  neg + digit_values + static_cast<unsigned>( whole < digit_values );
				if constexpr( HasExponent ) {
					alignas( 64 ) static constexpr std::uint8_t iota[64] = {
					  0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15,
					  16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31 };
					idx = _mm512_mask_add_epi8(
					  idx,
					  ( ( std::uint64_t{ 1 } << exponent_len ) - 1U ) << mantissa_len,
					  _mm512_load_si512( iota ),
					  _mm512_set1_epi8( static_cast<char>( 9U - mantissa_len ) ) );
					len = mantissa_len + exponent_len;
				} else {
					(void)exponent_len;
					len = mantissa_len;
				}
				return _mm512_castsi512_si256(
				  _mm512_permutex2var_epi8( digits_h, idx, digits_l ) );
			}

			/// Write the low `len` bytes of `text`.  A char * output gets a masked
			/// store; copying from a local buffer instead reads the vector store
			/// back at an offset, which stalls store forwarding
			template<typename WriteableType>
			DAW_ATTRIB_INLINE void put_vector_text( WriteableType &out_it,
			                                        __m256i text, unsigned len ) {
				if constexpr( is_char_ptr_output_v<WriteableType> ) {
					char *&ptr = out_it.get( );
					_mm256_mask_storeu_epi8(
					  ptr, ( std::uint32_t{ 1 } << len ) - 1U, text );
					ptr += len;
				} else if constexpr( is_reserve_commit_output_v<WriteableType> ) {
					// The room is reserved, so the whole vector can be stored
					auto &out = out_it.get( );
					_mm256_storeu_si256( reinterpret_cast<__m256i *>( out.reserve( 32 ) ),
					                     text );
					out.commit( len );
				} else {
					alignas( 32 ) char buff[32];
					_mm256_store_si256( reinterpret_cast<__m256i *>( buff ), text );
					out_it.copy_buffer( buff, buff + len );
				}
			}
#endif

			/// Build the text of `significand * 10^sci_exponent` in scientific
			/// notation, as dragonbox does: d[.ddd]e[-]x, for to_chars_ryu's
			/// requested precision path.  It starts at first and
			/// the end is returned.  The digits are written ending at
			/// first + 1 + digit_values, then the first one moves left of the
			/// point.  The blocks of 8 put up to 7 leading zeroes before them, so
			/// first needs 8 bytes of room before it, and 9 to put a '-' at
			/// first[-1]; first + digit_values + 8 bytes after it holds the rest
			template<typename UInt>
			DAW_ATTRIB_INLINE constexpr char *
			write_scientific_text( char *first, UInt significand,
			                       std::int32_t sci_exponent,
			                       unsigned digit_values ) {
				write_significand_digits( first + 1 + digit_values, significand );
				first[0] = first[1];
				char *last = first + 1;
				if( digit_values > 1U ) {
					first[1] = '.';
					last = first + 1 + digit_values;
				}
				return write_exponent_text<(
				  sizeof( UInt ) > sizeof( std::uint64_t ) )>( last, sci_exponent );
			}

			/// Write `significand * 10^exponent` in scientific notation without a
			/// requested precision, as dragonbox does: d[.ddd]e[-]x, with a
			/// leading '-' when negative is true
			template<typename UInt, typename WriteableType>
			constexpr WriteableType
			write_scientific( WriteableType out_it, UInt significand,
			                  std::int32_t exponent, unsigned digit_values,
			                  bool negative ) {
				auto const sci_exponent =
				  exponent + static_cast<std::int32_t>( digit_values ) - 1;
#if DAW_JSON_FIXED_IFMA
				if constexpr( sizeof( UInt ) == sizeof( std::uint64_t ) ) {
					if( not DAW_IS_CONSTANT_EVALUATED_COMPAT( ) ) {
						if( digit_values <= 17U ) {
							unsigned exponent_len = 0;
							auto const exponent_bits =
							  exponent_text_bits( sci_exponent, exponent_len );
							unsigned len = 0;
							auto const text = ifma_number_text<true>(
							  static_cast<std::uint64_t>( significand ),
							  digit_values,
							  1,
							  negative,
							  exponent_bits,
							  exponent_len,
							  len );
							put_vector_text( out_it, text, len );
							return out_it;
						}
					}
				}
#endif
				// first[-1] holds the '-'.  The digits are written ending at
				// first + 1 + digit_values, then the first one moves left of the
				// point.  The blocks of 8 put leading zeroes before them, which
				// the room before first takes
				char buff[64]{ };
				char *const first = buff + 9;
				write_significand_digits( first + 1 + digit_values, significand );
				first[0] = first[1];
				char *last = first + 1;
				if( digit_values > 1U ) {
					first[1] = '.';
					last = first + 1 + digit_values;
				}
				last =
				  write_exponent_text<( sizeof( UInt ) > sizeof( std::uint64_t ) )>(
				    last, sci_exponent );
				first[-1] = '-';
				out_it.copy_buffer( negative ? first - 1 : first, last );
				return out_it;
			}

			/// Auto takes the scientific path only for very large or small
			/// values, so keep it out of line there
			template<typename UInt, typename WriteableType>
			DAW_ATTRIB_NOINLINE constexpr WriteableType
			write_scientific_noinline( WriteableType out_it, UInt significand,
			                           std::int32_t exponent, unsigned digit_values,
			                           bool negative ) {
				return write_scientific(
				  out_it, significand, exponent, digit_values, negative );
			}

			/// Write `significand * 10^exponent` in fixed notation, with a leading
			/// '-' when negative is true.  The number is assembled in a local
			/// buffer and written with one copy.
			///
			///   whole_dig > 0   ddd.ddd      digits split at whole_dig
			///   whole_dig <= 0  0.000ddd     -whole_dig zeroes after the point
			///   exponent >= 0   ddd000       exponent zeroes, ".0" in Decimal mode
			///
			/// Zero runs longer than the local buffer allows, which only Decimal
			/// mode can produce, are written separately.  `decimal_places` pads the
			/// fraction with zeroes when Precision is set in Decimal mode.
			template<options::FPOutputFormat fp_output_format, unsigned Precision,
			         typename UInt, typename WriteableType>
			constexpr WriteableType
			write_fixed_notation( WriteableType out_it, UInt significand,
			                      std::int32_t exponent, unsigned digit_values,
			                      unsigned decimal_places, bool negative ) {
				static_assert( daw::is_unsigned_v<UInt> );
#if DAW_JSON_FIXED_IFMA
				if constexpr( sizeof( UInt ) == sizeof( std::uint64_t ) ) {
					if( not DAW_IS_CONSTANT_EVALUATED_COMPAT( ) ) {
						auto const wd =
						  static_cast<std::int32_t>( digit_values ) + exponent;
						if( exponent < 0 and wd > 0 and digit_values <= 17U ) {
							unsigned len = 0;
							auto const text = ifma_number_text<false>(
							  static_cast<std::uint64_t>( significand ),
							  digit_values,
							  static_cast<unsigned>( wd ),
							  negative,
							  0,
							  0,
							  len );
							put_vector_text( out_it, text, len );
							if constexpr( Precision != daw::max_value<unsigned> ) {
								auto const fraction_digits = static_cast<unsigned>( -exponent );
								if( fraction_digits < decimal_places ) {
									constexpr char zeros[] = "00000000000000000000000000000000";
									auto count = decimal_places - fraction_digits;
									while( count > 32U ) {
										out_it.copy_buffer( zeros, zeros + 32 );
										count -= 32U;
									}
									out_it.copy_buffer( zeros, zeros + count );
								}
							}
							return out_it;
						}
					}
				}
#endif
				// The digits end at digits_last, with room for leading zeroes
				// before them and for the fixed size copies after
				// A binary128 significand has up to 36 digits
				constexpr bool wide = sizeof( UInt ) > sizeof( std::uint64_t );
				constexpr std::size_t digit_copy = wide ? 40 : 24;
				constexpr std::size_t zero_copy = 8;
				constexpr std::size_t digits_room = wide ? 48 : 32;
				char digits[digits_room + digit_copy + 8]{ };
				char *const digits_last = digits + digits_room;
				write_significand_digits( digits_last, significand );
				char const *const digits_first = digits_last - digit_values;

				constexpr std::size_t buff_size = 1 + 2 + zero_copy + digit_copy * 2;
				auto const fill_zeros = [&]( char *p ) {
					for( std::size_t n = 0; n < zero_copy; ++n ) {
						p[n] = '0';
					}
				};
				// An output with reserve/commit gets the common forms in place.
				// The fixed size copies write past the end, into reserved room
				if constexpr( Precision == daw::max_value<unsigned> and
				              is_reserve_commit_output_v<WriteableType> ) {
					if( not DAW_IS_CONSTANT_EVALUATED_COMPAT( ) ) {
						auto &out = out_it.get( );
						char *const base = out.reserve( buff_size );
						*base = '-';
						char *const num = base + ( negative ? 1 : 0 );
						char *end = nullptr;
						if( exponent >= 0 ) {
							auto const zero_count = static_cast<std::size_t>( exponent );
							if( zero_count <= zero_copy ) {
								copy_fixed<digit_copy>( num, digits_first );
								end = num + digit_values;
								fill_zeros( end );
								end += zero_count;
								if constexpr( fp_output_format ==
								              options::FPOutputFormat::Decimal ) {
									end[0] = '.';
									end[1] = '0';
									end += 2;
								}
							}
						} else {
							auto const whole_dig =
							  static_cast<std::int32_t>( digit_values ) + exponent;
							if( whole_dig > 0 ) {
								auto const whole = static_cast<std::size_t>( whole_dig );
								copy_fixed<digit_copy>( num, digits_first );
								num[whole] = '.';
								copy_fixed<digit_copy>( num + whole + 1, digits_first + whole );
								end = num + digit_values + 1;
							} else if( auto const zero_count =
							             static_cast<std::size_t>( -whole_dig );
							           zero_count <= zero_copy ) {
								num[0] = '0';
								num[1] = '.';
								fill_zeros( num + 2 );
								copy_fixed<digit_copy>( num + 2 + zero_count, digits_first );
								end = num + 2 + zero_count + digit_values;
							}
						}
						if( end != nullptr ) {
							out.commit( static_cast<std::size_t>( end - base ) );
							return out_it;
						}
					}
				}

				// buff[0] holds the '-', the number starts at buff + 1
				char buff[buff_size]{ };
				buff[0] = '-';
				char *const first = buff + 1;
				char const *const out_first = negative ? buff : first;

				auto const put_zeros = [&]( std::size_t count ) {
					constexpr char zeros[] = "00000000000000000000000000000000";
					constexpr std::size_t zeros_size = sizeof( zeros ) - 1U;
					while( count > zeros_size ) {
						out_it.copy_buffer( zeros, zeros + zeros_size );
						count -= zeros_size;
					}
					if( count != 0 ) {
						out_it.copy_buffer( zeros, zeros + count );
					}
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
					copy_fixed<digit_copy>( first, digits_first );
					// Bytes from pending to last are not written yet
					char const *pending = out_first;
					char *last = first + digit_values;
					auto const zero_count = static_cast<std::size_t>( exponent );
					if( zero_count <= zero_copy ) {
						fill_zeros( last );
						last += zero_count;
					} else {
						out_it.copy_buffer( pending, last );
						put_zeros( zero_count );
						pending = first;
						last = first;
					}
					if constexpr( fp_output_format == options::FPOutputFormat::Decimal ) {
						if constexpr( Precision == daw::max_value<unsigned> ) {
							last[0] = '.';
							last[1] = '0';
							last += 2;
						} else {
							if( decimal_places != 0 ) {
								*last++ = '.';
								out_it.copy_buffer( pending, last );
								put_zeros( decimal_places );
								return out_it;
							}
						}
					}
					if( pending != last ) {
						out_it.copy_buffer( pending, last );
					}
					return out_it;
				}
				auto const whole_dig =
				  static_cast<std::int32_t>( digit_values ) + exponent;
				if( whole_dig <= 0 ) {
					first[0] = '0';
					first[1] = '.';
					auto const zero_count = static_cast<std::size_t>( -whole_dig );
					if( zero_count <= zero_copy ) {
						fill_zeros( first + 2 );
						copy_fixed<digit_copy>( first + 2 + zero_count, digits_first );
						out_it.copy_buffer( out_first,
						                    first + 2 + zero_count + digit_values );
					} else {
						out_it.copy_buffer( out_first, first + 2 );
						put_zeros( zero_count );
						out_it.copy_buffer( digits_first, digits_last );
					}
					pad_fraction( );
					return out_it;
				}
				auto const whole = static_cast<std::size_t>( whole_dig );
				copy_fixed<digit_copy>( first, digits_first );
				first[whole] = '.';
				copy_fixed<digit_copy>( first + whole + 1, digits_first + whole );
				out_it.copy_buffer( out_first, first + digit_values + 1 );
				pad_fraction( );
				return out_it;
			}

			/// Auto is the default and mostly takes the scientific path for
			/// arbitrary values.  Inlining the fixed path there made gcc optimize
			/// the rest of to_chars less well, so keep it out of line
			template<options::FPOutputFormat fp_output_format, unsigned Precision,
			         typename UInt, typename WriteableType>
			DAW_ATTRIB_NOINLINE constexpr WriteableType write_fixed_notation_noinline(
			  WriteableType out_it, UInt significand, std::int32_t exponent,
			  unsigned digit_values, unsigned decimal_places, bool negative ) {
				return write_fixed_notation<fp_output_format, Precision>(
				  out_it,
				  significand,
				  exponent,
				  digit_values,
				  decimal_places,
				  negative );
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

			/// Number of decimal digits in a significand, 1 for 0
			template<typename UInt>
			DAW_ATTRIB_INLINE constexpr unsigned significand_length( UInt v ) {
#if defined( DAW_HAS_INT128 )
				if constexpr( sizeof( UInt ) > sizeof( std::uint64_t ) ) {
					return daw::ryu_generic_128::decimal_length( v );
				} else
#endif
				{
					return daw::jkj::dragonbox::to_chars_detail::decimal_length( v );
				}
			}

			/// 10^n as UInt; n must fit
			template<typename UInt>
			constexpr UInt pow10_as( unsigned n ) {
				if constexpr( sizeof( UInt ) > sizeof( std::uint64_t ) ) {
					auto result = static_cast<UInt>( 1U );
					auto const ten = static_cast<UInt>( 10U );
					for( ; n > 0; --n ) {
						result *= ten;
					}
					return result;
				} else {
					return static_cast<UInt>( daw::cxmath::pow10( n ) );
				}
			}

			/// Real is a binary32 or binary64 type other than float and double,
			/// e.g. std::float32_t, or long double where it is double.  to_chars
			/// converts these as float or double
			template<typename Real>
			inline constexpr bool is_dragonbox_alias_v =
			  not std::is_same_v<Real, float> and not std::is_same_v<Real, double> and
			  ( daw::ryu_generic_128::format_v<Real> ==
				    daw::ryu_generic_128::real_format::binary32 or
				  daw::ryu_generic_128::format_v<Real> ==
				    daw::ryu_generic_128::real_format::binary64 );

			/// Real is binary16, bfloat16, x87 extended or binary128, which
			/// to_chars converts with Ryu generic 128
			template<typename Real>
			inline constexpr bool is_ryu_format_v =
			  daw::ryu_generic_128::format_v<Real> !=
			    daw::ryu_generic_128::real_format::unsupported and
			  not std::is_same_v<Real, float> and not std::is_same_v<Real, double> and
			  not is_dragonbox_alias_v<Real>;

			/// The float or double that to_chars converts Real as
			template<typename Real>
			using dragonbox_alias_t =
			  daw::conditional_t<daw::ryu_generic_128::format_v<Real> ==
				                     daw::ryu_generic_128::real_format::binary32,
				                   float, double>;

			/// The unsigned integer holding a significand of a 16 bit or Ryu
			/// converted Real's shortest decimal
			template<typename Real>
			struct fp_carrier {
				static constexpr unsigned max_digits =
				  daw::ryu_generic_128::max_digits10_v<Real>;
#if defined( DAW_HAS_INT128 )
				using wide_type = daw::uint128_t;
#else
				using wide_type = void;
#endif
				using type = daw::conditional_t<
				  ( max_digits <= 9U ), std::uint32_t,
				  daw::conditional_t<( max_digits <= 19U ), std::uint64_t, wide_type>>;
			};

			/// Write a zero decimal value.  Positive zero is 0, or in Decimal format
			/// 0.0 or 0 with decimal_places zeroes.  A negative one is written as
			/// negative_zero says.  negative comes from the bits, so it is also set
			/// for negative values that rounded to zero at a precision
			template<options::FPOutputFormat fp_output_format, unsigned Precision,
			         options::NegativeZeroOutput negative_zero,
			         typename WriteableType>
			constexpr WriteableType write_zero( WriteableType out_it,
			                                    unsigned decimal_places,
			                                    bool negative ) {
				if constexpr( negative_zero == options::NegativeZeroOutput::Zero ) {
					negative = false;
				}
				if( negative ) {
					out_it.put( '-' );
				}
				out_it.put( '0' );
				if constexpr( fp_output_format == options::FPOutputFormat::Decimal ) {
					if constexpr( Precision != daw::max_value<unsigned> ) {
						// The precision decides the fraction, for either sign
						if( decimal_places != 0 ) {
							out_it.put( '.' );
							for( unsigned n = 0; n < decimal_places; ++n ) {
								out_it.put( '0' );
							}
						}
					} else {
						out_it.write( ".0" );
					}
				} else if constexpr( negative_zero ==
				                     options::NegativeZeroOutput::MinusZeroPointZero ) {
					if( negative ) {
						out_it.write( ".0" );
					}
				}
				return out_it;
			}

			/// Convert a finite std::float16_t, std::bfloat16_t, x87 long double or
			/// binary128 value: the 16 bit types with Dragonbox, the others with
			/// Ryu generic 128.  The same steps as to_chars for float and double,
			/// with a significand of up to 36 digits
			template<options::FPOutputFormat fp_output_format, unsigned Precision,
			         options::NegativeZeroOutput negative_zero, typename Real,
			         typename WriteableType>
			constexpr WriteableType to_chars_ryu( Real const &value,
			                                      WriteableType out_it ) {
				using carrier_t = typename fp_carrier<Real>::type;
				constexpr unsigned max_digits = fp_carrier<Real>::max_digits;
				static_assert( max_digits <
				                 ( sizeof( carrier_t ) > sizeof( std::uint64_t )
				                     ? 38U
														 : unsigned{ daw::digits10<std::uintmax_t> } ),
				               "The significand carrier must hold every significand "
				               "digit" );
				struct decimal_t {
					carrier_t significand;
					std::int32_t exponent;
				};
				// The sign comes from the bits, so negative zero is seen as
				// negative
				bool negative = false;
				decimal_t dec = [&] {
					if constexpr( is_16bit_fp_v<Real> ) {
						// float16_t and bfloat16_t: Dragonbox runs them through
						// binary32's arithmetic, about 6 times faster than Ryu.  The
						// sign comes from the bits, as for float
						auto const fd = daw::jkj::dragonbox::to_decimal( value );
						negative =
						  daw::jkj::dragonbox::ieee754_bits( value ).is_negative( );
						return decimal_t{ static_cast<carrier_t>( fd.significand ),
						                  fd.exponent };
					} else {
#if defined( DAW_HAS_INT128 )
						auto const fd = daw::ryu_generic_128::to_decimal( value );
						negative = fd.negative;
						return decimal_t{ static_cast<carrier_t>( fd.significand ),
						                  fd.exponent };
#else
						// to_chars only calls this for the 16 bit types here
						return decimal_t{ };
#endif
					}
				}( );
				auto const original_digits = significand_length( dec.significand );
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
					auto const divisor = pow10_as<carrier_t>( remove );
					auto quotient = dec.significand / divisor;
					auto const remainder = dec.significand % divisor;
					auto const halfway = divisor / 2;
					if( remainder > halfway or
					    ( remainder == halfway and ( quotient & 1U ) != 0U ) ) {
						++quotient;
					}
					dec.significand = quotient;
					dec.exponent += static_cast<int>( remove );
					if( significand_length( dec.significand ) > digits ) {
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
							auto const remove = static_cast<unsigned>(
							  -static_cast<long long>( dec.exponent ) - Precision );
							if( remove > original_digits ) {
								// The discarded power of ten is larger than the entire
								// significand, so the value is strictly below half of the
								// least retained decimal place.  It rounds to zero without
								// constructing a power of ten that cannot fit in carrier_t.
								dec.significand = 0;
							} else {
								auto const divisor = pow10_as<carrier_t>( remove );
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
						// the point.  Add insignificant zeroes to the significand, up to
						// the digits decimal_length accepts, max_digits10.  The output
						// pads the rest with zeroes
						unsigned const wanted = Precision + 1;
						unsigned current = significand_length( dec.significand );
						while( current < wanted and current < max_digits ) {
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
				auto const digit_values = significand_length( dec.significand );
				if( dec.significand == 0 ) {
					return write_zero<fp_output_format, Precision, negative_zero>(
					  out_it, decimal_places, negative );
				}
				if constexpr( fp_output_format ==
				              options::FPOutputFormat::Scientific ) {
					if constexpr( Precision == daw::max_value<unsigned> ) {
						return write_scientific(
						  out_it, dec.significand, dec.exponent, digit_values, negative );
					} else {
						if( negative ) {
							out_it.put( '-' );
						}
						char text[64]{ };
						char *const buff = text + 9;
						char *const ptr = write_scientific_text(
						  buff,
						  dec.significand,
						  dec.exponent + static_cast<std::int32_t>( digit_values ) - 1,
						  digit_values );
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
					}
				} else if constexpr( fp_output_format ==
				                     options::FPOutputFormat::Auto ) {
					auto const whole_dig =
					  static_cast<std::int32_t>( digit_values ) + dec.exponent;
					if( ( whole_dig < -4 ) | ( whole_dig > 6 ) ) {
						return write_scientific_noinline(
						  out_it, dec.significand, dec.exponent, digit_values, negative );
					}
					return write_fixed_notation_noinline<fp_output_format, Precision>(
					  out_it,
					  dec.significand,
					  dec.exponent,
					  digit_values,
					  decimal_places,
					  negative );
				} else {
					return write_fixed_notation<fp_output_format, Precision>(
					  out_it,
					  dec.significand,
					  dec.exponent,
					  digit_values,
					  decimal_places,
					  negative );
				}
			}

			template<options::FPOutputFormat fp_output_format, unsigned Precision,
			         options::NegativeZeroOutput negative_zero, typename Real,
			         typename WriteableType>
			constexpr WriteableType to_chars( Real const &value,
			                                  WriteableType out_it ) {
				if constexpr( is_dragonbox_alias_v<Real> ) {
					return to_chars<fp_output_format, Precision, negative_zero>(
					  static_cast<dragonbox_alias_t<Real>>( value ), out_it );
				} else if constexpr( is_ryu_format_v<Real> ) {
#if not defined( DAW_HAS_INT128 )
					if constexpr( not is_16bit_fp_v<Real> ) {
						static_assert( daw::deduced_false_v<Real>,
						               "Serializing this floating point type needs "
						               "daw::uint128_t" );
						return out_it;
					} else
#endif
					{
						return to_chars_ryu<fp_output_format, Precision, negative_zero>(
						  value, out_it );
					}
				} else {
					daw::jkj::dragonbox::unsigned_fp_t<Real> dec =
					  daw::jkj::dragonbox::to_decimal( value );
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
							// the point.  Add insignificant zeroes to the significand, up to
							// the digits decimal_length accepts, max_digits10.  The output
							// pads the rest with zeroes
							unsigned const wanted = Precision + 1;
							unsigned current =
							  daw::jkj::dragonbox::to_chars_detail::decimal_length(
							    dec.significand );
							while( current < wanted and current < daw::max_digits10<Real> ) {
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
						return write_zero<fp_output_format, Precision, negative_zero>(
						  out_it, decimal_places, br.is_negative( ) );
					}
					bool const negative = br.is_negative( );
					if constexpr( fp_output_format ==
					              options::FPOutputFormat::Scientific ) {
						if constexpr( Precision == daw::max_value<unsigned> ) {
							return write_scientific(
							  out_it, dec.significand, dec.exponent, digit_values, negative );
						} else {
							if( negative ) {
								out_it.put( '-' );
							}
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
						}
					} else if constexpr( fp_output_format ==
					                     options::FPOutputFormat::Auto ) {
						auto const whole_dig =
						  static_cast<std::int32_t>( digit_values ) + dec.exponent;
						if( ( whole_dig < -4 ) | ( whole_dig > 6 ) ) {
							return write_scientific_noinline(
							  out_it, dec.significand, dec.exponent, digit_values, negative );
						}
						return write_fixed_notation_noinline<fp_output_format, Precision>(
						  out_it,
						  dec.significand,
						  dec.exponent,
						  digit_values,
						  decimal_places,
						  negative );
					} else {
						return write_fixed_notation<fp_output_format, Precision>(
						  out_it,
						  dec.significand,
						  dec.exponent,
						  digit_values,
						  decimal_places,
						  negative );
					}
				}
			}
		} // namespace json_details
	} // namespace DAW_JSON_VER
} // namespace daw::json

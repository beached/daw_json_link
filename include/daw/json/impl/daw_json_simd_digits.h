// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include "daw/json/impl/daw_json_no_overread.h"

#include "daw/simd/daw_simd.h"

#include <daw/daw_attributes.h>
#include <daw/daw_cxmath.h>

#include <cstdint>
#include <cstring>

#if defined( DAW_HAS_SIMD )
namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details {
			namespace simd_digits_details {
				/// The value of 8 digits, 0 to 9, in the low lanes of digits, most
				/// significant first
				[[nodiscard]] DAW_ATTRIB_INLINE std::uint32_t
				combine_8_digits( daw::simd::vec128<std::uint8_t> digits ) noexcept {
					using v8 = daw::simd::vec128<std::uint8_t>;
					using v16 = daw::simd::vec128<std::uint16_t>;
					// 10 * first + second for each pair of digits, then 100 * first +
					// second for each pair of those, then 10000 * first + second
					auto const pairs = mul_add_pairs( digits, v8::pattern( 10, 1 ) );
					auto const quads = mul_add_pairs( pairs, v16::pattern( 100, 1 ) );
					auto const eight =
					  mul_add_pairs( pack( quads ), v16::pattern( 10000, 1 ) );
					return eight.get<0>( );
				}

				/// The value of 16 digits, 0 to 9, most significant in lane 0
				[[nodiscard]] DAW_ATTRIB_INLINE std::uint64_t
				combine_16_digits( daw::simd::vec128<std::uint8_t> digits ) noexcept {
					using v8 = daw::simd::vec128<std::uint8_t>;
					using v16 = daw::simd::vec128<std::uint16_t>;
					auto const pairs = mul_add_pairs( digits, v8::pattern( 10, 1 ) );
					auto const quads = mul_add_pairs( pairs, v16::pattern( 100, 1 ) );
					// Lane 0 is the first 8 digits, lane 1 the last 8
					auto const eights =
					  mul_add_pairs( pack( quads ), v16::pattern( 10000, 1 ) ).low64( );
					return ( eights & 0xFFFF'FFFFULL ) * 100'000'000ULL +
					       ( eights >> 32U );
				}

				/// The value of the last 4 lanes of digits, 0 to 9, most
				/// significant first.  The other lanes are ignored
				[[nodiscard]] DAW_ATTRIB_INLINE std::uint32_t
				combine_last_4_digits( daw::simd::vec128<std::uint8_t> digits ) noexcept {
					using v8 = daw::simd::vec128<std::uint8_t>;
					using v16 = daw::simd::vec128<std::uint16_t>;
					auto const pairs = mul_add_pairs( digits, v8::pattern( 10, 1 ) );
					auto const quads = mul_add_pairs( pairs, v16::pattern( 100, 1 ) );
					return quads.get<3>( );
				}

				/// Loaded at offset n, lanes 0 to 15 - n are 255 and the rest 0.
				/// Subtracting it with saturation clears the lanes before the last n
				alignas( 32 ) inline constexpr std::uint8_t leading_lanes_mask[32] = {
				  255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
				  255, 255, 255, 255, 255, 0,   0,   0,   0,   0,   0,
				  0,   0,   0,   0,   0,   0,   0,   0,   0,   0 };

				/// The digit values of the n <= 16 bytes ending at last, right
				/// aligned, the lanes before them 0.  The 16 bytes before last must be
				/// readable
				[[nodiscard]] DAW_ATTRIB_INLINE daw::simd::vec128<std::uint8_t>
				last_digits_window( char const *last, std::size_t const n ) noexcept {
					using v8 = daw::simd::vec128<std::uint8_t>;
					return sub_sat( v8::load( last - 16 ) - v8( '0' ),
					                v8::load( leading_lanes_mask + n ) );
				}
			} // namespace simd_digits_details

			/// When the n, 1 <= n <= 16, bytes ending at last are all ASCII
			/// decimal digits, set value to their value and return true.  The 16
			/// bytes before last must be readable, e.g. not at the start of a
			/// page unless the previous one is mapped.  The check and the
			/// conversion share one load and cost the same for every n
			[[nodiscard]] DAW_ATTRIB_INLINE bool
			simd_try_parse_last_digits( char const *last, std::size_t const n,
			                            std::uint64_t &value ) noexcept {
				using v8 = daw::simd::vec128<std::uint8_t>;
				auto const digits = simd_digits_details::last_digits_window( last, n );
				// A byte below '0' wraps to a large value, so lanes above 9 are the
				// non digits.  The cleared lanes are 0
				if( not sub_sat( digits, v8( 9 ) ).is_zero( ) ) {
					return false;
				}
				value = simd_digits_details::combine_16_digits( digits );
				return true;
			}

			/// As simd_try_parse_last_digits for 1 <= n <= 20 digits.  The 32 bytes
			/// before last must be readable.  20 digits can pass the max uint64,
			/// the value then wraps and the caller must range check
			[[nodiscard]] DAW_ATTRIB_INLINE bool
			simd_try_parse_last_digits_20( char const *last, std::size_t const n,
			                               std::uint64_t &value ) noexcept {
				if( n <= 16 ) {
					return simd_try_parse_last_digits( last, n, value );
				}
				using v8 = daw::simd::vec128<std::uint8_t>;
				auto const low = simd_digits_details::last_digits_window( last, 16 );
				auto const high =
				  simd_digits_details::last_digits_window( last - 16, n - 16 );
				// Or, not +: a lane of 246 and one of 10 would wrap to 0
				if( not( sub_sat( low, v8( 9 ) ) | sub_sat( high, v8( 9 ) ) )
				          .is_zero( ) ) {
					return false;
				}
				// At most 4 digits, in the last lanes of high
				value = static_cast<std::uint64_t>(
				          simd_digits_details::combine_last_4_digits( high ) ) *
				          10'000'000'000'000'000ULL +
				        simd_digits_details::combine_16_digits( low );
				return true;
			}

			/// The value of the 8 ASCII decimal digits at ptr, most significant
			/// first.  ptr must point to 8 readable digits
			[[nodiscard]] DAW_ATTRIB_INLINE std::uint32_t
			simd_parse_8_digits( char const *ptr ) noexcept {
				using v8 = daw::simd::vec128<std::uint8_t>;
				return simd_digits_details::combine_8_digits( v8::load_low( ptr ) -
				                                              v8( '0' ) );
			}

			/// When the 8 bytes at ptr are all ASCII decimal digits, set value to
			/// their value, most significant first, and return true.  ptr must
			/// point to 8 readable bytes.  The check and the conversion share one
			/// load and stay in vector registers
			[[nodiscard]] DAW_ATTRIB_INLINE bool
			simd_try_parse_8_digits( char const *ptr, std::uint32_t &value ) noexcept {
				using v8 = daw::simd::vec128<std::uint8_t>;
				auto const digits = v8::load_low( ptr ) - v8( '0' );
				// Lanes above 9 stay non-zero.  Only the low 8 lanes are checked, the
				// high half is 0 - '0'
				if( sub_sat( digits, v8( 9 ) ).low64( ) != 0 ) {
					return false;
				}
				value = simd_digits_details::combine_8_digits( digits );
				return true;
			}

			/// Convert the leading digits of the 8 bytes at ptr.  Returns 8 when
			/// all 8 are digits.  Returns n, 2 <= n < 8, when the first n are
			/// digits and the next byte is not; value is then the n digit value.
			/// Returns 0 when fewer than 2 lead, value is unchanged.  ptr must
			/// point to 8 readable bytes.  The non digit mask of a failed block
			/// gives the run length, so the tail costs one more conversion and no
			/// extra load.  A single digit is cheaper in the caller's digit loop
			[[nodiscard]] DAW_ATTRIB_INLINE unsigned
			simd_parse_8_digits_or_tail( char const *ptr,
			                             std::uint32_t &value ) noexcept {
				using v8 = daw::simd::vec128<std::uint8_t>;
				auto const digits = v8::load_low( ptr ) - v8( '0' );
				auto const bad = sub_sat( digits, v8( 9 ) ).low64( );
				if( bad == 0 ) {
					value = simd_digits_details::combine_8_digits( digits );
					return 8U;
				}
				// Lane 0 is the low byte, the first non digit is the lowest non zero
				// lane
				auto const n = daw::cxmath::count_trailing_zeros( bad ) / 8U;
				if( n < 2U ) {
					return 0U;
				}
				// Move the n digits to the high lanes; the low lanes become leading
				// zeros
				std::uint64_t const word = digits.low64( ) << ( 64U - 8U * n );
				value = simd_digits_details::combine_8_digits( v8::load_low( &word ) );
				return n;
			}

#if defined( __aarch64__ )
			/// The value of the 8 digits in word, the bytes minus '0' with the first
			/// digit in the low byte
			[[nodiscard]] DAW_ATTRIB_INLINE std::uint32_t
			swar_combine_8_digits( std::uint64_t word ) noexcept {
				word = word * 10U + ( word >> 8U );
				return static_cast<std::uint32_t>(
				  ( ( word & 0x0000'00FF'0000'00FFULL ) *
				      ( 100U + ( 1'000'000ULL << 32U ) ) +
				    ( ( word >> 16U ) & 0x0000'00FF'0000'00FFULL ) *
				      ( 1U + ( 10'000ULL << 32U ) ) ) >>
				  32U );
			}

			/// simd_parse_8_digits_or_tail in a general register.  On Apple silicon
			/// the vector form moves its masks and a tail's digits between register
			/// files
			[[nodiscard]] DAW_ATTRIB_INLINE unsigned
			swar_parse_8_digits_or_tail( char const *ptr,
			                             std::uint32_t &value ) noexcept {
				std::uint64_t bytes;
				std::memcpy( &bytes, ptr, sizeof( bytes ) );
				// A byte is a digit when its high nibble is 3 and adding 6 keeps it
				// so.  Carries and borrows only move from a non digit to the bytes
				// after it, so the bytes before the first non digit are exact
				constexpr std::uint64_t high = 0xF0F0'F0F0'F0F0'F0F0ULL;
				constexpr std::uint64_t threes = 0x3030'3030'3030'3030ULL;
				auto const bad = ( ( bytes & high ) ^ threes ) |
				                 ( ( ( bytes + 0x0606'0606'0606'0606ULL ) & high ) ^ threes );
				auto const digits = bytes - threes;
				if( bad == 0 ) {
					value = swar_combine_8_digits( digits );
					return 8U;
				}
				auto const n = daw::cxmath::count_trailing_zeros( bad ) / 8U;
				if( n < 2U ) {
					return 0U;
				}
				// The n digits move to the high bytes, the low ones become leading
				// zeros
				value = swar_combine_8_digits( digits << ( 64U - 8U * n ) );
				return n;
			}
#endif
		} // namespace json_details
	} // namespace DAW_JSON_VER
} // namespace daw::json
#endif

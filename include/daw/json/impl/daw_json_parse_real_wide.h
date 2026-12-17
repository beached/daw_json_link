// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include "daw/json/impl/daw_json_builtin_float.h"
#include "daw/json/impl/daw_json_exec_modes.h"

#include <daw/daw_attributes.h>
#include <daw/daw_bit_cast.h>
#include <daw/daw_cxmath.h>
#include <daw/daw_likely.h>
#include <daw/third_party/ryu/ryu_generic_128.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details {
			/// @brief Builtin types wider than double that decimal_to_wide_real can
			/// round: std::float128_t, __float128, and long double where it is
			/// binary128 or x87 80 bit extended.  It needs a 128 bit integer, and a
			/// double-double long double is not one of them
			template<typename Real, bool = is_builtin_float_v<Real>>
			inline constexpr bool is_wide_real_v = false;

#if defined( DAW_HAS_INT128 )
			template<typename Real>
			inline constexpr bool is_wide_real_v<Real, true> =
			  daw::ryu_generic_128::format_v<Real> ==
			    daw::ryu_generic_128::real_format::binary128 or
			  daw::ryu_generic_128::format_v<Real> ==
			    daw::ryu_generic_128::real_format::x87;

			namespace wide_real_details {
				namespace ryu = daw::ryu_generic_128::ryu_details;
				using uint128_t = daw::ryu_generic_128::uint128_t;

				/// Both formats have a 15 bit exponent.  Their bits here are the biased
				/// exponent followed by FractionBits, 112 for binary128 and 63 for x87,
				/// without the leading bit that x87 stores
				inline constexpr int exponent_bias = 16383;
				inline constexpr int infinite_power = 0x7FFF;

				template<typename Real>
				inline constexpr int fraction_bits_v =
				  daw::ryu_generic_128::format_v<Real> ==
				      daw::ryu_generic_128::real_format::x87
				    ? 63
				    : 112;

				/// Significant decimal digits that always fit the significand, and
				/// 10^38 < 2^127
				inline constexpr std::ptrdiff_t max_significand_digits = 38;

				/// 5^-4984 and 5^-5040, continuing ryu's pow5_inv_split which ends at
				/// 5^-4928.  38 digit subnormals need 5^-5004
				inline constexpr std::uint64_t pow5_inv_split_extra[2][4] = {
				  { 11627596930065028749U, 12678231676030021774U,
				    12994762426130629002U, 102640312521793111U },
				  { 7882203946066196111U, 13590096302270408824U,
				    12789667241721241601U, 100669325601746687U } };
				inline constexpr std::uint32_t max_ryu_inv_pow5 = 4928;
				inline constexpr std::int64_t max_inv_pow5 = 5040;
				/// 10^4932 is the largest power below the maximum of both formats
				inline constexpr std::int64_t max_pow10 = 4932;

				// Avoid reconstructing the inverse from Ryu's split table for
				// common fractional inputs.
				inline constexpr auto small_inverse_powers = [] {
					std::array<ryu::uint256, max_significand_digits + 1> powers{ };
					for( std::uint32_t i = 0; i < powers.size( ); ++i ) {
						powers[i] = ryu::compute_inv_pow5( i );
					}
					return powers;
				}( );

				/// 5^-i as ryu::compute_inv_pow5, for i <= max_inv_pow5
				[[nodiscard]] constexpr ryu::uint256
				compute_inv_pow5( std::uint32_t i ) noexcept {
					if( i < small_inverse_powers.size( ) ) {
						return small_inverse_powers[i];
					}
					if( DAW_LIKELY( i <= max_ryu_inv_pow5 ) ) {
						return ryu::compute_inv_pow5( i );
					}
					std::uint32_t const base =
					  ( i + ryu::pow5_table_size - 1U ) / ryu::pow5_table_size;
					std::uint32_t const base2 = base * ryu::pow5_table_size;
					auto const &mul =
					  pow5_inv_split_extra[base - max_ryu_inv_pow5 / ryu::pow5_table_size -
					                       1U];
					if( i == base2 ) {
						return ryu::uint256{ { mul[0], mul[1], mul[2], mul[3] } };
					}
					// Off by at most one without ryu's correction, which is inside
					// the error decimal_to_wide_real allows
					return ryu::mul_128_256_shift(
					  ryu::pow5_table[base2 - i],
					  mul,
					  ryu::pow5bits( static_cast<std::int32_t>( base2 ) ) -
					    ryu::pow5bits( static_cast<std::int32_t>( i ) ),
					  0U );
				}

				/// The power of two that a product with 5^exponent from ryu's tables is
				/// scaled by to be a product with 10^exponent
				[[nodiscard]] constexpr int pow5_scale( bool is_inverse,
				                                        std::uint32_t i ) noexcept {
					auto const bits = static_cast<int>(
					  ryu::pow5bits( static_cast<std::int32_t>( i ) ) );
					return is_inverse
					         ? -static_cast<int>( i ) -
					             ( bits - 1 + ryu::pow5_inv_bitcount )
					         : static_cast<int>( i ) + bits - ryu::pow5_bitcount;
				}

				/// Index of the highest set bit; v must not be 0
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr int
				highest_bit( uint128_t v ) noexcept {
					auto const hi = ryu::hi64( v );
					return hi != 0
					         ? 127 - static_cast<int>(
					                   daw::cxmath::count_leading_zeroes( hi ) )
					         : 63 - static_cast<int>( daw::cxmath::count_leading_zeroes(
					                  ryu::lo64( v ) ) );
				}

				/// An unsigned integer of up to Capacity 64 bit limbs, with only what
				/// comparing a decimal number to a tie needs.  There is no check for
				/// overflow, the uses bound the size
				template<std::size_t Capacity>
				struct big_uint {
					std::uint64_t limbs[Capacity]{ };
					/// The highest limb is never 0
					std::size_t size = 0;

					constexpr void push_back( std::uint64_t limb ) noexcept {
						if( limb != 0 ) {
							limbs[size++] = limb;
						}
					}

					constexpr void assign( uint128_t v ) noexcept {
						size = 0;
						limbs[0] = ryu::lo64( v );
						limbs[1] = ryu::hi64( v );
						size = limbs[1] != 0 ? 2U : ( limbs[0] != 0 ? 1U : 0U );
					}

					/// *this = *this * factor + addend; factor must not be 0
					constexpr void multiply_add( std::uint64_t factor,
					                             std::uint64_t addend ) noexcept {
						std::uint64_t carry = addend;
						for( std::size_t n = 0; n < size; ++n ) {
							uint128_t const v =
							  ryu::u128( limbs[n] ) * ryu::u128( factor ) + ryu::u128( carry );
							limbs[n] = ryu::lo64( v );
							carry = ryu::hi64( v );
						}
						push_back( carry );
					}

					constexpr void multiply_pow5( std::uint32_t exponent ) noexcept {
						constexpr std::uint32_t step = 27;
						constexpr std::uint64_t pow5_step = 7450580596923828125U;
						for( ; exponent >= step; exponent -= step ) {
							multiply_add( pow5_step, 0U );
						}
						// The low limb of ryu's small powers, 5^27 is the largest in one
						multiply_add( ryu::pow5_table[exponent][0], 0U );
					}

					constexpr void shift_left( std::uint32_t shift ) noexcept {
						if( size == 0 ) {
							return;
						}
						std::size_t const limb_shift = shift / 64U;
						std::uint32_t const bit_shift = shift % 64U;
						if( bit_shift != 0 ) {
							multiply_add( std::uint64_t{ 1 } << bit_shift, 0U );
						}
						if( limb_shift != 0 ) {
							for( std::size_t n = size; n > 0; --n ) {
								limbs[n - 1U + limb_shift] = limbs[n - 1U];
							}
							for( std::size_t n = 0; n < limb_shift; ++n ) {
								limbs[n] = 0;
							}
							size += limb_shift;
						}
					}

					/// Add value * 2^( 64 * limb ), for limb < size
					constexpr void add_at( std::size_t limb,
					                       std::uint64_t value ) noexcept {
						for( ; value != 0 and limb < size; ++limb ) {
							limbs[limb] += value;
							value = limbs[limb] < value ? 1U : 0U;
						}
						push_back( value );
					}

					/// Negative, 0, or positive, as *this is less, equal or greater
					[[nodiscard]] constexpr int
					compare( big_uint const &rhs ) const noexcept {
						if( size != rhs.size ) {
							return size < rhs.size ? -1 : 1;
						}
						for( std::size_t n = size; n > 0; --n ) {
							if( limbs[n - 1U] != rhs.limbs[n - 1U] ) {
								return limbs[n - 1U] < rhs.limbs[n - 1U] ? -1 : 1;
							}
						}
						return 0;
					}
				};

				/// odd * 2^power2, the tie between two neighbouring values
				struct tie_t {
					uint128_t odd;
					int power2;
				};

				/// The tie between the non-negative finite value with these bits and
				/// the next one
				template<int FractionBits>
				[[nodiscard]] constexpr tie_t tie_above( uint128_t bits ) noexcept {
					uint128_t const implicit_bit = ryu::u128( 1U )
					                               << static_cast<unsigned>( FractionBits );
					auto const biased_exponent = static_cast<int>(
					  ryu::lo64( bits >> static_cast<unsigned>( FractionBits ) ) );
					uint128_t mantissa = bits & ( implicit_bit - ryu::u128( 1U ) );
					if( biased_exponent != 0 ) {
						mantissa |= implicit_bit;
					}
					return { ( mantissa << 1U ) | ryu::u128( 1U ),
					         ( biased_exponent != 0 ? biased_exponent : 1 ) -
					           exponent_bias - ( FractionBits + 1 ) };
				}

				/// Compare a value to a tie using all 249 bits of the power of five.
				/// The value starts with significand * 10^exponent, and next_digits
				/// are the 19 digits that follow.  Returns 0 when that is not enough.
				[[nodiscard]] constexpr int
				compare_to_tie_approx( uint128_t significand,
				                       std::uint64_t next_digits,
				                       std::int64_t exponent, tie_t tie ) noexcept {
					bool const is_inverse = exponent < 0;
					auto const i =
					  static_cast<std::uint32_t>( is_inverse ? -exponent : exponent );
					auto const pow5 =
					  is_inverse ? compute_inv_pow5( i ) : ryu::compute_pow5( i );
					// The next digits as a 64 bit binary fraction of the last digit of
					// significand
					auto const fraction = ryu::lo64(
					  ( ryu::u128( next_digits ) << 64U ) /
					  ryu::u128( std::uint64_t{ 10'000'000'000'000'000'000U } ) );

					// value is ( significand:fraction ) * pow5 * 2^power2.  The product
					// has at most 440 bits
					using uint512 = big_uint<8>;
					std::uint64_t const factor[3] = {
					  fraction, ryu::lo64( significand ), ryu::hi64( significand ) };
					uint512 value{ };
					for( std::size_t n = 4U; n > 0; --n ) {
						// value = value * 2^64 + factor * pow5.w[n - 1]
						uint512 sum{ };
						std::uint64_t carry = 0;
						for( std::size_t k = 0; k < 7U; ++k ) {
							uint128_t v = ryu::u128( k > 0 ? value.limbs[k - 1U] : 0U ) +
							              ryu::u128( carry );
							if( k < 3U ) {
								v += ryu::u128( factor[k] ) * ryu::u128( pow5.w[n - 1U] );
							}
							sum.limbs[k] = ryu::lo64( v );
							carry = ryu::hi64( v );
						}
						value = sum;
					}
					value.size = 7U;
					while( value.size > 0 and value.limbs[value.size - 1U] == 0 ) {
						--value.size;
					}
					int const power2 = pow5_scale( is_inverse, i ) - 64;

					// The tie is next to the value, so it has about as many bits as the
					// product and the shift is positive
					uint512 tie_value{ };
					tie_value.assign( tie.odd );
					tie_value.shift_left(
					  static_cast<std::uint32_t>( tie.power2 - power2 ) );

					// The power is off by less than 4 and the fraction by less than 3,
					// and the factors are less than 2^191 and 2^249.  So the product is
					// off by less than 2^252
					constexpr std::size_t error_limb = 3U;
					constexpr std::uint64_t error = std::uint64_t{ 1 } << 60U;
					auto tie_upper = tie_value;
					tie_upper.add_at( error_limb, error );
					if( value.compare( tie_upper ) > 0 ) {
						return 1;
					}
					value.add_at( error_limb, error );
					return value.compare( tie_value ) < 0 ? -1 : 0;
				}

				/// A tie has at most 11'564 significant decimal digits: for binary128
				/// 113 bits times 5^16495, and x87 ties are shorter.  This many are compared, as a multiple of 19, and any
				/// nonzero digit past them only means that the value is larger
				inline constexpr std::ptrdiff_t max_tie_digits = 19 * 609;

				/// Holds max_tie_digits digits, and 114 bits * 5^16537, the smallest
				/// power of ten of their last digit
				using tie_uint = big_uint<610>;

				/// Compare digits * 10^exponent to a tie exactly
				[[nodiscard]] constexpr int
				compare_to_tie_exact( tie_uint &digits, std::int64_t exponent,
				                      tie_t tie ) noexcept {
					tie_uint tie_value{ };
					tie_value.assign( tie.odd );
					// Keep both sides integers, then remove the common power of two.
					// They are next to each other, so after the shift they have about
					// the same number of bits
					if( exponent >= 0 ) {
						digits.multiply_pow5( static_cast<std::uint32_t>( exponent ) );
					} else {
						tie_value.multiply_pow5( static_cast<std::uint32_t>( -exponent ) );
					}
					auto const shift = static_cast<int>( exponent ) - tie.power2;
					if( shift >= 0 ) {
						digits.shift_left( static_cast<std::uint32_t>( shift ) );
					} else {
						tie_value.shift_left( static_cast<std::uint32_t>( -shift ) );
					}
					return digits.compare( tie_value );
				}

				/// The Real with these bits, and its sign
				template<typename Real, typename ExecTag>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr Real
				from_bits( bool negative, uint128_t bits ) noexcept {
					if constexpr( daw::ryu_generic_128::format_v<Real> ==
					              daw::ryu_generic_128::real_format::x87 ) {
						constexpr std::uint64_t leading_bit = std::uint64_t{ 1 } << 63U;
						auto const biased_exponent =
						  static_cast<std::uint32_t>( ryu::lo64( bits >> 63U ) );
						auto const mantissa =
						  ( ryu::lo64( bits ) & ( leading_bit - 1U ) ) |
						  ( biased_exponent != 0 ? leading_bit : 0U );
						if( use_constexpr_exec_mode<ExecTag>( ) ) {
							// Clang cannot bit_cast to an x87 long double in a constant
							// expression.  Every step here is exact
							auto value = static_cast<Real>( mantissa );
							if( biased_exponent == infinite_power ) {
								value = std::numeric_limits<Real>::infinity( );
							} else if( mantissa != 0 ) {
								int power2 = static_cast<int>(
								               biased_exponent != 0 ? biased_exponent : 1U ) -
								             exponent_bias - 63;
								for( ; power2 >= 32; power2 -= 32 ) {
									value *= static_cast<Real>( std::uint64_t{ 1 } << 32U );
								}
								for( ; power2 <= -32; power2 += 32 ) {
									value /= static_cast<Real>( std::uint64_t{ 1 } << 32U );
								}
								if( power2 >= 0 ) {
									value *= static_cast<Real>( std::uint64_t{ 1 }
									                            << static_cast<unsigned>( power2 ) );
								} else {
									value /= static_cast<Real>(
									  std::uint64_t{ 1 } << static_cast<unsigned>( -power2 ) );
								}
							}
							return negative ? -value : value;
						}
						auto const parts = ryu::x87_bits{
						  mantissa,
						  static_cast<std::uint16_t>( biased_exponent |
						                              ( negative ? 0x8000U : 0U ) ) };
						Real result{ };
						std::memcpy( &result, &parts, sizeof( Real ) );
						return result;
					} else {
						static_assert( sizeof( Real ) == sizeof( uint128_t ) );
						bits |= ryu::u128( negative ? 1U : 0U ) << 127U;
						return DAW_BIT_CAST( Real, bits );
					}
				}
			} // namespace wide_real_details

			/// @brief Round significand * 10^exponent to the nearest value with
			/// FractionBits, ties to even.  significand must be less than 10^38.  When truncated, the
			/// value is instead somewhere in
			/// ( significand, significand + 1 ) * 10^exponent; that range must be
			/// for at least 38 significant digits.
			///
			/// One multiply by a 249 bit power of five gives bounds on the value.
			/// Returns false when a tie is between them and only the digits that
			/// were dropped can decide it.  bits is then the value below the tie.
			///
			/// Out of line so the 128x256 bit multiply is not repeated in each
			/// number parser
			/// bits does not have the sign.  A template so that it, and the tables,
			/// are only emitted when used
			template<int FractionBits, typename UInt128>
			[[nodiscard]] DAW_ATTRIB_NOINLINE constexpr bool
			decimal_to_wide_real( UInt128 significand, std::int64_t exponent,
			                      bool truncated, UInt128 &bits ) noexcept {
				namespace wd = wide_real_details;
				namespace ryu = wd::ryu;
				using uint128_t = wd::uint128_t;
				constexpr int exponent_bias = wd::exponent_bias;
				constexpr int infinite_power = wd::infinite_power;
				uint128_t const zero = ryu::u128( 0U );
				uint128_t const one = ryu::u128( 1U );

				if( significand == zero or exponent < -wd::max_inv_pow5 ) {
					bits = zero;
					return true;
				}
				uint128_t const infinity =
				  ryu::u128( static_cast<std::uint64_t>( infinite_power ) )
				  << static_cast<unsigned>( FractionBits );
				if( exponent > wd::max_pow10 ) {
					bits = infinity;
					return true;
				}

				auto const leading_zeroes =
				  static_cast<unsigned>( 127 - wd::highest_bit( significand ) );
				significand <<= leading_zeroes;
				bool const is_inverse = exponent < 0;
				auto const i =
				  static_cast<std::uint32_t>( is_inverse ? -exponent : exponent );
				auto const pow5 =
				  is_inverse ? wd::compute_inv_pow5( i ) : ryu::compute_pow5( i );
				// The value is product * 2^power2
				int const power2 = wd::pow5_scale( is_inverse, i ) -
				                   static_cast<int>( leading_zeroes );

				std::uint64_t const factor[2] = { ryu::lo64( significand ),
				                                  ryu::hi64( significand ) };
				auto const product = ryu::mul_128_256( factor, pow5.w );

				// 5^107 < 2^249, so the power and the product are exact.  Otherwise
				// the power is off by at most one, and the value is between lower and
				// upper.  Only bits 256 and up of the bounds are needed
				bool const is_exact =
				  not is_inverse and i <= 107U and not truncated;
				uint128_t lower = product.high;
				uint128_t upper = product.high;
				if( not is_exact ) {
					uint128_t const max_error = ryu::u128( 4U );
					lower -= ryu::u128( product.middle < max_error ? 1U : 0U );
					uint128_t const middle = product.middle + max_error;
					upper += ryu::u128( middle < max_error ? 1U : 0U );
					if( truncated ) {
						// One more in the last digit adds pow5 << leading_zeroes.  There
						// is always a leading zero as significand < 2^127
						uint128_t const pow5_low = ryu::make_u128( pow5.w[1], pow5.w[0] );
						uint128_t const pow5_high = ryu::make_u128( pow5.w[3], pow5.w[2] );
						uint128_t const sum = middle +
						                      ( ( pow5_high << leading_zeroes ) |
						                        ( pow5_low >> ( 128U - leading_zeroes ) ) );
						upper += ( pow5_high >> ( 128U - leading_zeroes ) ) +
						         ryu::u128( sum < middle ? 1U : 0U );
						// The low 128 bits carry at most one
						upper += ryu::u128( sum + one < sum ? 1U : 0U );
					}
				}

				int const top_bit = 256 + wd::highest_bit( upper );
				int biased_exponent = top_bit + power2 + exponent_bias;
				if( biased_exponent >= infinite_power ) {
					// The bounds are far closer together than the half ulp from 2^16384
					// down to the largest value that does not round to infinity
					bits = infinity;
					return true;
				}
				// Keep the bits of the result and a rounding bit, or fewer when
				// the result is subnormal
				int dropped_bits = top_bit - ( FractionBits + 1 );
				if( biased_exponent <= 0 ) {
					biased_exponent = 0;
					// The rounding bit of a subnormal, 2^-16495 for binary128
					dropped_bits = -( exponent_bias - 1 + FractionBits + 1 ) - power2;
				}
				if( dropped_bits >= 384 ) {
					bits = zero;
					return true;
				}
				auto const shift = static_cast<unsigned>( dropped_bits - 256 );
				uint128_t const kept = upper >> shift;
				bool const is_odd = ( kept & ryu::u128( 2U ) ) != zero;
				bool round_up = ( kept & one ) != zero;
				bits = kept >> 1U;
				if( biased_exponent > 0 ) {
					// Adding keeps the implicit bit, and a carry from rounding, in the
					// exponent
					bits += ryu::u128( static_cast<std::uint64_t>( biased_exponent - 1 ) )
					        << static_cast<unsigned>( FractionBits );
				}
				if( is_exact ) {
					bool const has_remainder =
					  ( upper & ( ( one << shift ) - one ) ) != zero or
					  product.middle != zero or product.low != zero;
					round_up = round_up and ( has_remainder or is_odd );
				} else if( DAW_UNLIKELY( ( lower >> shift ) != kept ) and round_up ) {
					// kept has the rounding bit set and is between the bounds, so the
					// value is next to a tie.  When the rounding bit is clear, kept is
					// a value that both sides round to.
					//
					// significand * 5^-i with i <= 55 is either that tie or at least
					// 2^-242 away from it, relatively.  The bounds are within 2^-245,
					// so it is the tie.  The other powers cannot be exactly a tie.
					if( truncated or not is_inverse or i > 55U ) {
						return false;
					}
					round_up = is_odd;
				}
				bits += ryu::u128( round_up ? 1U : 0U );
				return true;
			}
#endif
		} // namespace json_details
	} // namespace DAW_JSON_VER
} // namespace daw::json

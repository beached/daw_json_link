// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include "daw/json/impl/daw_json_assert.h"
#include "daw/json/impl/daw_json_builtin_float.h"
#include "daw/json/impl/daw_json_parse_policy_policy_details.h"
#include "daw/json/impl/daw_json_parse_real_decimal.h"
#include "daw/json/impl/daw_json_parse_real_eisellemire.h"
#include "daw/json/impl/daw_json_parse_real_power10.h"
#include "daw/json/impl/daw_json_parse_real_wide.h"
#include "daw/json/impl/daw_json_parse_unsigned_int.h"
#include "daw/json/impl/daw_json_simd_digits.h"
#include "daw/json/impl/daw_json_skip.h"
#include "daw/json/impl/daw_json_type_options.h"

#include <daw/daw_arith_traits.h>
#include <daw/daw_bit_cast.h>
#include <daw/daw_cxmath.h>
#include <daw/daw_ensure.h>
#include <daw/daw_likely.h>
#include <daw/daw_restrict.h>
#include <daw/daw_utility.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details {
			/// @brief std floating point types narrower than float, e.g.
			/// std::float16_t and std::bfloat16_t.  These are parsed as float and
			/// then narrowed.
			template<typename Real, bool = std::is_floating_point_v<Real>>
			inline constexpr bool is_narrow_real_v = false;

			template<typename Real>
			inline constexpr bool is_narrow_real_v<Real, true> =
			  std::numeric_limits<Real>::is_iec559 and
			  std::numeric_limits<Real>::radix == 2 and
			  std::numeric_limits<Real>::digits <
			    std::numeric_limits<float>::digits and
			  std::numeric_limits<Real>::max_exponent <=
			    std::numeric_limits<float>::max_exponent and
			  std::numeric_limits<Real>::min_exponent >=
			    std::numeric_limits<float>::min_exponent;

			/// @brief Types that IEEE754Precise::yes can correctly round.  Others
			/// use the general path: user defined types, a double-double long
			/// double, and types wider than double without a 128 bit integer
			template<typename Real>
			inline constexpr bool is_precise_real_v =
			  is_builtin_float_v<Real> and not is_narrow_real_v<Real> and
			  ( is_lemire_capable_v<Real> or is_wide_real_v<Real> );

			template<typename Result, typename Signed>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr Result
			parse_truncated_lemire( bool negative, Signed exponent,
			                        std::uint64_t significant_digits,
			                        bool discarded_nonzero, char const *number_first,
			                        char const *number_last ) {
				daw_dbg_ensure( number_first != nullptr and number_last != nullptr );
				auto const lower = json_details::parse_real_eisellemire<Result>(
				  negative, exponent, significant_digits );
				if( not discarded_nonzero ) {
					return lower;
				}

				// significant_digits contains at most 19 decimal digits, so adding
				// one cannot overflow a uint64_t.
				auto const upper = json_details::parse_real_eisellemire<Result>(
				  negative, exponent, significant_digits + std::uint64_t{ 1 } );
				if( lower == upper ) {
					return lower;
				}

				return json_details::parse_json_real_exact<Result>(
				  negative, number_first, number_last );
			}

			namespace single_pass_details {
				/// Significant decimal digits that always fit in a std::uint64_t
				inline constexpr std::ptrdiff_t max_u64_digits = 19;

				/// The type that digits are accumulated in.  Types with more precision
				/// than 19 digits accumulate in Result so that user types like
				/// multiprecision decimals keep every digit, except for the builtin
				/// wide types where 38 digits in a 128 bit integer are enough
				template<typename Result, bool = is_wide_real_v<Result>>
				struct accumulator {
					using type =
					  std::conditional_t<( max_u64_digits >=
					                       daw::max_digits10<Result> + 1 ),
					                     std::uint64_t, Result>;
				};

				template<typename Accumulator>
				inline constexpr bool is_integer_accumulator_v =
				  std::is_same_v<Accumulator, std::uint64_t>;

				/// Digit counts up to this are exact in an integer Accumulator
				template<typename Accumulator>
				inline constexpr std::ptrdiff_t max_accumulator_digits =
				  max_u64_digits;

#if defined( DAW_HAS_INT128 )
				template<typename Result>
				struct accumulator<Result, true> {
					using type = daw::uint128_t;
				};

				template<>
				inline constexpr bool is_integer_accumulator_v<daw::uint128_t> = true;

				template<>
				inline constexpr std::ptrdiff_t max_accumulator_digits<daw::uint128_t> =
				  wide_real_details::max_significand_digits;
#endif

				template<typename Result>
				using accumulator_for_t = typename accumulator<Result>::type;

				/// The digits are accumulated in a std::uint64_t while they fit, and
				/// then copied to the 128 bit Accumulator for the rest
				template<typename Accumulator>
				inline constexpr bool is_widening_accumulator_v =
				  max_accumulator_digits<Accumulator> > max_u64_digits;

				template<typename Accumulator>
				using narrow_accumulator_t =
				  std::conditional_t<is_widening_accumulator_v<Accumulator>,
				                     std::uint64_t, Accumulator>;

				/// The wider copy of narrow, or narrow itself when there is none
				template<typename Accumulator, typename Narrow>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr decltype( auto )
				widen_accumulator( Narrow &narrow ) {
					if constexpr( std::is_same_v<Accumulator, Narrow> ) {
						return ( narrow );
					} else {
						return static_cast<Accumulator>( narrow );
					}
				}

				/// A long run of digits can cancel a large explicit exponent.
				/// Wide conversion uses int64_t throughout. Leave room for one
				/// more decimal digit and the adjustment for the decimal point.
				template<typename Result>
				constexpr void append_exponent_digit( std::int64_t &exponent,
				                                      unsigned digit ) {
					constexpr auto limit =
					  is_wide_real_v<Result> ? ( std::int64_t{ 1 } << 59 ) : 0x1000'0000;
					if( exponent < limit ) {
						exponent = exponent * 10 + digit;
					}
				}

				/// Largest |exponent| where 10^exponent is exact in Result, so that
				/// mantissa * 10^exponent is a single correctly rounded operation
				template<typename Result>
				inline constexpr std::int64_t max_exact_power10 =
				  std::is_same_v<lemire_compute_t<Result>, float> ? 10 : 22;

				/// Accumulate a run of digits into value, 8 at a time when possible
				template<bool SkipEndCheck, typename ExecTag, typename Accumulator,
				         typename Iterator>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr Iterator
				parse_digit_run( Iterator first, Iterator const last,
				                 Accumulator &value ) {
					std::uint32_t eight = 0;
					auto num_runs = static_cast<std::size_t>( last - first ) / 8U;
#if defined( DAW_HAS_SIMD )
					// The block that fails also converts a tail of 2 to 7 digits from
					// its non digit mask, instead of the digit loop
					if constexpr( is_integer_accumulator_v<Accumulator> ) {
						if( not use_constexpr_exec_mode<ExecTag>( ) ) {
							while( num_runs-- > 0 ) {
#if defined( __aarch64__ )
								// 8% faster on canada and 2% on kostya with Apple silicon, not
								// measured elsewhere
								auto const n = swar_parse_8_digits_or_tail( &*first, eight );
#else
								auto const n = simd_parse_8_digits_or_tail( &*first, eight );
#endif
								if( n == 8U ) {
									value = value * 100'000'000U + eight;
									first += 8;
									continue;
								}
								if( n != 0U ) {
									// The byte after the n digits is not a digit
									value = value * daw::cxmath::pow10( n ) + eight;
									return first + n;
								}
								break;
							}
							num_runs = 0;
						}
					}
#endif
					while( num_runs-- > 0 and try_parse_8_digits<ExecTag>( first, eight ) ) {
						value = value * static_cast<Accumulator>( 100'000'000U ) +
						        static_cast<Accumulator>( eight );
						first += 8;
					}
					while( SkipEndCheck or first < last ) {
						auto const digit = parse_digit( *first );
						if( digit >= 10U ) {
							break;
						}
						value = value * static_cast<Accumulator>( 10U ) +
						        static_cast<Accumulator>( digit );
						++first;
					}
					return first;
				}

				template<typename Integer>
				struct significand_t {
					Integer mantissa = 0;
					/// value is mantissa * 10^exponent, before the explicit exponent
					std::int64_t exponent = 0;
					std::ptrdiff_t significant_digits = 0;
					bool discarded_nonzero = false;
				};

				/// Rescan a number with more digits than Integer can hold, 19 or 38.
				/// Leading zeros do not count, and only the first 19 or 38 significant
				/// digits are kept.
				template<typename ExecTag, typename Integer, typename Iterator>
				[[nodiscard]] constexpr significand_t<Integer>
				parse_long_significand( Iterator whole_first, Iterator const whole_last,
				                        Iterator fract_first,
				                        Iterator const fract_last ) {
					constexpr std::ptrdiff_t max_digits = max_accumulator_digits<Integer>;
					significand_t<Integer> result{ };
					// Leading zeros are not significant.  A JSON whole part is either
					// a lone 0 or starts with a nonzero digit
					while( whole_first < whole_last and parse_digit( *whole_first ) == 0 ) {
						++whole_first;
					}
					if( whole_first == whole_last ) {
						while( fract_first < fract_last and
						       parse_digit( *fract_first ) == 0 ) {
							--result.exponent;
							++fract_first;
						}
					}
					// The first max_digits digits are kept, the rest only scale the
					// value or mark that a nonzero digit was dropped
					auto const whole_count = whole_last - whole_first;
					auto const fract_count = fract_last - fract_first;
					result.significant_digits = whole_count + fract_count;
					auto const whole_kept =
					  whole_count < max_digits ? whole_count : max_digits;
					auto const fract_kept = fract_count < max_digits - whole_kept
					                          ? fract_count
					                          : max_digits - whole_kept;
					auto const whole_kept_last = whole_first + whole_kept;
					whole_first =
					  parse_digit_run<false, ExecTag>( whole_first, whole_kept_last, result.mantissa );
					result.exponent += whole_count - whole_kept;
					auto const fract_kept_last = fract_first + fract_kept;
					fract_first =
					  parse_digit_run<false, ExecTag>( fract_first, fract_kept_last, result.mantissa );
					result.exponent -= fract_kept;

					// The rounding check only needs to know whether any discarded
					// digit is nonzero.
					for( ; whole_first < whole_last; ++whole_first ) {
						if( *whole_first != '0' ) {
							result.discarded_nonzero = true;
							return result;
						}
					}
					for( ; fract_first < fract_last; ++fract_first ) {
						if( *fract_first != '0' ) {
							result.discarded_nonzero = true;
							break;
						}
					}
					return result;
				}

				/// value with the sign applied
				template<typename Result>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr Result
				apply_sign( int sign, Result value ) {
					return static_cast<Result>( sign ) * value;
				}

				/// sign * mantissa * 10^exponent when correct rounding is not
				/// required
				template<typename Result, typename ParseState, typename Accumulator>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr Result
				scale_real( int sign, Accumulator mantissa, std::int64_t exponent ) {
					if constexpr( std::numeric_limits<Result>::radix != 2 or
					              daw::digits<Result> > daw::digits<double> ) {
						// The double table is only accurate to double's precision.
						// digits counts in the type's radix, so decimal types, e.g. one
						// with 34 decimal digits, take this path too; their powers of ten
						// are exact
						return apply_sign(
						  sign, power10_wide( static_cast<Result>( mantissa ), exponent ) );
					} else {
						return apply_sign( sign,
						                   power10<Result>( ParseState::exec_tag,
						                                    static_cast<Result>( mantissa ),
						                                    exponent ) );
					}
				}
			} // namespace single_pass_details

#if defined( DAW_HAS_INT128 )
			namespace single_pass_details {
				/// The significant digits of a number, without the decimal point
				template<typename ExecTag, typename Iterator>
				struct digit_reader {
					Iterator whole_first;
					Iterator whole_last;
					Iterator fract_first;
					Iterator fract_last;
					/// Digits read from the fraction, including leading zeros
					std::int64_t fract_read = 0;

					constexpr void skip_leading_zeros( ) {
						while( whole_first < whole_last and *whole_first == '0' ) {
							++whole_first;
						}
						if( whole_first == whole_last ) {
							while( fract_first < fract_last and *fract_first == '0' ) {
								++fract_first;
								++fract_read;
							}
						}
					}

					/// Read up to 19 digits into value and return how many there were
					[[nodiscard]] constexpr std::ptrdiff_t read( std::uint64_t &value ) {
						value = 0;
						auto const whole_count =
						  ( std::min )( whole_last - whole_first, max_u64_digits );
						auto const fract_count = ( std::min )(
						  fract_last - fract_first, max_u64_digits - whole_count );
						whole_first = parse_digit_run<false, ExecTag>(
						  whole_first, whole_first + whole_count, value );
						fract_first = parse_digit_run<false, ExecTag>(
						  fract_first, fract_first + fract_count, value );
						fract_read += fract_count;
						return whole_count + fract_count;
					}

					/// The power of ten of the last digit read
					[[nodiscard]] constexpr std::int64_t exponent( ) const {
						return static_cast<std::int64_t>( whole_last - whole_first ) -
						       fract_read;
					}

					[[nodiscard]] constexpr bool has_nonzero( ) const {
						for( auto it = whole_first; it < whole_last; ++it ) {
							if( *it != '0' ) {
								return true;
							}
						}
						for( auto it = fract_first; it < fract_last; ++it ) {
							if( *it != '0' ) {
								return true;
							}
						}
						return false;
					}
				};
			} // namespace single_pass_details

			/// @brief Round a number that is too close to the tie above lower_bits
			/// for decimal_to_wide_real.  19 more digits decide nearly all of them.
			/// What is left is a tie, or agrees with one for over 50 digits, and
			/// all of the digits are compared to it.
			template<int FractionBits, typename ExecTag, typename Iterator>
			[[nodiscard]] DAW_ATTRIB_NOINLINE constexpr daw::uint128_t
			resolve_wide_real_tie( daw::uint128_t lower_bits,
			                       std::int64_t explicit_exponent,
			                       Iterator whole_first, Iterator whole_last,
			                       Iterator fract_first, Iterator fract_last ) {
				namespace sp = single_pass_details;
				namespace wd = wide_real_details;
				using uint128_t = daw::uint128_t;
				auto const tie = wd::tie_above<FractionBits>( lower_bits );
				auto const pow10 = []( std::ptrdiff_t n ) {
					return static_cast<std::uint64_t>(
					  wd::ryu::powers_of_ten[static_cast<std::size_t>( n )] );
				};

				auto reader = sp::digit_reader<ExecTag, Iterator>{
				  whole_first, whole_last, fract_first, fract_last };
				reader.skip_leading_zeros( );
				// The same first 38 digits that decimal_to_wide_real had
				std::uint64_t chunk = 0;
				auto count = reader.read( chunk );
				auto significand = static_cast<uint128_t>( chunk );
				count = reader.read( chunk );
				significand = significand * static_cast<uint128_t>( pow10( count ) ) +
				              static_cast<uint128_t>( chunk );
				auto exponent = explicit_exponent + reader.exponent( );
				count = reader.read( chunk );

				int order = wd::compare_to_tie_approx(
				  significand,
				  chunk * pow10( sp::max_u64_digits - count ),
				  exponent,
				  tie );
				if( order == 0 ) {
					wd::tie_uint digits{ };
					digits.assign( significand );
					auto total_digits = wd::max_significand_digits;
					while( count > 0 ) {
						digits.multiply_add( pow10( count ), chunk );
						exponent = explicit_exponent + reader.exponent( );
						total_digits += count;
						if( total_digits >= wd::max_tie_digits ) {
							break;
						}
						count = reader.read( chunk );
					}
					order = wd::compare_to_tie_exact( digits, exponent, tie );
					if( order == 0 and reader.has_nonzero( ) ) {
						order = 1;
					}
				}
				if( order == 0 ) {
					// Ties to even
					return lower_bits + ( lower_bits & static_cast<uint128_t>( 1 ) );
				}
				return lower_bits + static_cast<uint128_t>( order > 0 ? 1 : 0 );
			}

			/// @brief Finish a number of a wide type.  mantissa has every digit, or the
			/// first 38 when discarded_nonzero.
			template<typename Result, typename ExecTag, typename Iterator>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr Result finish_wide_real(
			  int sign, daw::uint128_t mantissa, std::int64_t exponent,
			  bool discarded_nonzero, std::int64_t explicit_exponent,
			  Iterator whole_first, Iterator whole_last, Iterator fract_first,
			  Iterator fract_last ) {
				namespace wd = wide_real_details;
				constexpr int fraction_bits = wd::fraction_bits_v<Result>;
				if constexpr( fraction_bits == 63 ) {
					// x87 has these types in hardware.  5^27 < 2^64, so the significand
					// and the power of ten are exact and there is one rounding
					constexpr std::int64_t max_exact = 27;
					if( DAW_LIKELY( not discarded_nonzero and
					                wd::ryu::hi64( mantissa ) == 0 and
					                exponent <= max_exact and exponent >= -max_exact ) ) {
						return single_pass_details::apply_sign(
						  sign,
						  power10<Result>(
						    ExecTag{ },
						    static_cast<Result>( wd::ryu::lo64( mantissa ) ),
						    exponent ) );
					}
				}
				daw::uint128_t bits = 0;
				if( DAW_UNLIKELY( not decimal_to_wide_real<fraction_bits>(
				      mantissa, exponent, discarded_nonzero, bits ) ) ) {
					bits =
					  resolve_wide_real_tie<fraction_bits, ExecTag>( bits,
					                                                 explicit_exponent,
					                                                 whole_first,
					                                                 whole_last,
					                                                 fract_first,
					                                                 fract_last );
				}
				return wd::from_bits<Result, ExecTag>( sign < 0, bits );
			}
#else
			/// Not called, there are no wide types.  C++17 needs the name to parse
			/// the discarded branches that use it
			template<typename Result, typename ExecTag, typename... Args>
			constexpr Result finish_wide_real( Args... ) = delete;
#endif

			/// @brief finish_real for more than 19 digits, or 38 for wide types.  The
			/// first 19 or 38 significant digits are rescanned, and when digits were
			/// dropped the value is bracketed or the exact fallback decides.  Out
			/// of line so the common short numbers do not carry this state.
			template<typename Result, typename ParseState, typename Accumulator,
			         typename Iterator>
			[[nodiscard]] DAW_ATTRIB_NOINLINE constexpr Result finish_long_real(
			  int sign, Accumulator mantissa, std::int64_t explicit_exponent,
			  Iterator whole_first, Iterator whole_last, Iterator fract_first,
			  Iterator fract_last, Iterator number_first, Iterator number_last ) {
				namespace sp = single_pass_details;
				constexpr bool integer_accumulator =
				  sp::is_integer_accumulator_v<Accumulator>;
				using integer_t =
				  std::conditional_t<integer_accumulator, Accumulator, std::uint64_t>;
				auto const sig = sp::parse_long_significand<typename ParseState::exec_tag_t,
				                                            integer_t>(
				  whole_first, whole_last, fract_first, fract_last );
				std::int64_t exponent =
				  explicit_exponent -
				  static_cast<std::int64_t>( fract_last - fract_first );
				if constexpr( integer_accumulator ) {
					// The accumulator wrapped, use the first 19 or 38 significant digits
					mantissa = sig.mantissa;
					exponent = explicit_exponent + sig.exponent;
				}

				if constexpr( is_wide_real_v<Result> and
				              ParseState::precise_ieee754 ) {
					return finish_wide_real<Result, typename ParseState::exec_tag_t>(
					  sign,
					  mantissa,
					  exponent,
					  sig.discarded_nonzero,
					  explicit_exponent,
					  whole_first,
					  whole_last,
					  fract_first,
					  fract_last );
				} else if constexpr( is_precise_real_v<Result> and
				                     ParseState::precise_ieee754 ) {
					static_assert( integer_accumulator );
					using compute_t = lemire_compute_t<Result>;
					if( sig.significant_digits <= sp::max_u64_digits and
					    mantissa <= ( std::uint64_t{ 1 } << daw::digits<compute_t> ) and
					    exponent <= sp::max_exact_power10<Result> and
					    exponent >= -sp::max_exact_power10<Result> ) {
						return sp::apply_sign(
						  sign,
						  power10<Result>( ParseState::exec_tag,
						                   static_cast<Result>( mantissa ),
						                   exponent ) );
					}
					return static_cast<Result>(
					  parse_truncated_lemire<compute_t>( sign < 0,
					                                     exponent,
					                                     mantissa,
					                                     sig.discarded_nonzero,
					                                     number_first,
					                                     number_last ) );
				} else {
					return sp::scale_real<Result, ParseState>( sign, mantissa, exponent );
				}
			}

			/// @brief Finish a parsed number: the power10 fast path, Eisel-Lemire,
			/// or the exact fallback.  Numbers with more than 19 digits, or 38 for
			/// wide types, go to finish_long_real.  The digit ranges exclude the
			/// sign, decimal point and exponent.
			template<typename Result, typename ParseState, typename Accumulator,
			         typename Iterator>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr Result finish_real(
			  int sign, Accumulator mantissa, std::int64_t explicit_exponent,
			  Iterator whole_first, Iterator whole_last, Iterator fract_first,
			  Iterator fract_last, Iterator number_first, Iterator number_last ) {
				namespace sp = single_pass_details;
				auto const fract_digits = fract_last - fract_first;
				if( DAW_UNLIKELY( ( whole_last - whole_first ) + fract_digits >
				                  sp::max_accumulator_digits<Accumulator> ) ) {
					return finish_long_real<Result, ParseState>( sign,
					                                             mantissa,
					                                             explicit_exponent,
					                                             whole_first,
					                                             whole_last,
					                                             fract_first,
					                                             fract_last,
					                                             number_first,
					                                             number_last );
				}
				// mantissa holds all of the digits exactly
				auto const exponent =
				  explicit_exponent - static_cast<std::int64_t>( fract_digits );

				if constexpr( is_wide_real_v<Result> and
				              ParseState::precise_ieee754 ) {
					return finish_wide_real<Result, typename ParseState::exec_tag_t>(
					  sign,
					  mantissa,
					  exponent,
					  false,
					  explicit_exponent,
					  whole_first,
					  whole_last,
					  fract_first,
					  fract_last );
				} else if constexpr( is_precise_real_v<Result> and
				                     ParseState::precise_ieee754 ) {
					static_assert( std::is_same_v<Accumulator, std::uint64_t> );
					using compute_t = lemire_compute_t<Result>;
					if( DAW_LIKELY( mantissa <= ( std::uint64_t{ 1 }
					                              << daw::digits<compute_t> ) and
					                exponent <= sp::max_exact_power10<Result> and
					                exponent >= -sp::max_exact_power10<Result> ) ) {
						return sp::apply_sign(
						  sign,
						  power10<Result>( ParseState::exec_tag,
						                   static_cast<Result>( mantissa ),
						                   exponent ) );
					}
					return static_cast<Result>( parse_real_eisellemire<compute_t>(
					  sign < 0, exponent, mantissa ) );
				} else {
					return sp::scale_real<Result, ParseState>( sign, mantissa, exponent );
				}
			}

			/// @brief Parse a JSON number in one pass over the characters.  The
			/// digits, decimal point and exponent are each scanned once, then the
			/// value is finished by the fast power10 path, Eisel-Lemire, or the
			/// exact fallback.  parse_state.first is left at the end of the number.
			/// Out of line, inlined into from_json_simd's value loop it is slower
			template<typename Result, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_NOINLINE constexpr Result
			parse_real_single_pass( ParseState &parse_state ) {
				namespace sp = single_pass_details;
				// [-]WHOLE[.FRACTION][(e|E)[+|-]EXPONENT]
				using iterator_t = typename ParseState::iterator;
				constexpr bool skip_end_check = ParseState::is_zero_terminated_string or
				                                ParseState::is_unchecked_input;
				using accumulator_t = sp::accumulator_for_t<Result>;

				iterator_t const number_first = parse_state.first;
				iterator_t first = parse_state.first;
				iterator_t const last = parse_state.last;
				// The number start, at least one whole digit and no leading zeros,
				// e.g. "-", "-.1" and "01" are invalid.  Checked here instead of by
				// validate_signed_first so that the first digit is read once
				daw_json_assert_weak( skip_end_check or first < last,
				                      ErrorReason::UnexpectedEndOfData,
				                      parse_state );
				int sign = 1;
				if( *first == '-' ) {
					++first;
					sign = -1;
					daw_json_assert_weak( ( skip_end_check or first < last ) and
					                        parse_digit( *first ) < 10U,
					                      ErrorReason::InvalidNumber,
					                      parse_state.copy( first ) );
				}
				using narrow_t = sp::narrow_accumulator_t<accumulator_t>;
				narrow_t narrow_mantissa = narrow_t( );
				iterator_t const whole_first = first;
				// Whole parts are usually short, often a single 0, so the eight digit
				// blocks are only used for the fraction.  A 0 is the whole part
				auto const lead = parse_digit( *first );
				if( lead == 0U ) {
					++first;
					daw_json_assert_weak( not( ( skip_end_check or first < last ) and
					                           parse_digit( *first ) < 10U ),
					                      ErrorReason::InvalidNumberStart,
					                      parse_state.copy( first ) );
				} else {
					if( DAW_UNLIKELY( lead >= 10U ) ) {
						DAW_UNLIKELY_BRANCH
						daw_json_error( true,
						                ErrorReason::InvalidNumberStart,
						                parse_state.copy( first ) );
					}
					narrow_mantissa = static_cast<narrow_t>( lead );
					++first;
					while( skip_end_check or first < last ) {
						auto const digit = parse_digit( *first );
						if( digit >= 10U ) {
							break;
						}
						narrow_mantissa =
						  narrow_mantissa * static_cast<narrow_t>( 10U ) +
						  static_cast<narrow_t>( digit );
						++first;
					}
				}
				iterator_t const whole_last = first;
				auto &&mantissa = sp::widen_accumulator<accumulator_t>( narrow_mantissa );
				if constexpr( sp::is_widening_accumulator_v<accumulator_t> ) {
					if( DAW_UNLIKELY( whole_last - whole_first > sp::max_u64_digits ) ) {
						mantissa = accumulator_t( );
						(void)sp::parse_digit_run<false, typename ParseState::exec_tag_t>(
						  whole_first, whole_last, mantissa );
					}
				}
				iterator_t fract_first = first;
				if( ( skip_end_check or first < last ) and *first == '.' ) {
					++first;
					fract_first = first;
					using exec_t = typename ParseState::exec_tag_t;
					if constexpr( sp::is_widening_accumulator_v<accumulator_t> ) {
						// The blocks of 8 digits that fit after the whole part
						auto const whole_count = whole_last - whole_first;
						std::ptrdiff_t const narrow_count =
						  whole_count <= 3 ? 16 : ( whole_count <= 11 ? 8 : 0 );
						bool const maybe_wide = last - first > narrow_count;
						iterator_t const narrow_last =
						  maybe_wide ? first + narrow_count : last;
						if( narrow_count != 0 ) {
							first = sp::parse_digit_run<false, exec_t>(
							  first, narrow_last, narrow_mantissa );
							mantissa = static_cast<accumulator_t>( narrow_mantissa );
						}
						if( maybe_wide and first == narrow_last ) {
							first = sp::parse_digit_run<skip_end_check, exec_t>(
							  first, last, mantissa );
						}
					} else {
						first = sp::parse_digit_run<skip_end_check, exec_t>( first, last,
						                                                     mantissa );
					}
					// and at least one digit after the decimal point, e.g. "1." is
					// invalid
					daw_json_assert_weak( fract_first < first,
					                      ErrorReason::InvalidNumber,
					                      parse_state.copy( first ) );
				}
				iterator_t const fract_last = first;

				std::int64_t explicit_exponent = 0;
				if( ( skip_end_check or first < last ) and
				    ( ( *first | 0x20 ) == 'e' ) ) {
					++first;
					daw_json_assert_weak( skip_end_check or first < last,
					                      ErrorReason::UnexpectedEndOfData,
					                      parse_state.copy( first ) );
					bool const negative_exponent = *first == '-';
					first += static_cast<int>( negative_exponent or *first == '+' );
					daw_json_assert_weak( ( skip_end_check or first < last ) and
					                        parse_digit( *first ) < 10U,
					                      ErrorReason::InvalidNumber );
					while( skip_end_check or first < last ) {
						auto const digit = parse_digit( *first );
						if( digit >= 10U ) {
							break;
						}
						sp::append_exponent_digit<Result>( explicit_exponent, digit );
						++first;
					}
					if( negative_exponent ) {
						explicit_exponent = -explicit_exponent;
					}
				}
				parse_state.first = first;

				return finish_real<Result, ParseState>( sign,
				                                        mantissa,
				                                        explicit_exponent,
				                                        whole_first,
				                                        whole_last,
				                                        fract_first,
				                                        fract_last,
				                                        number_first,
				                                        first );
			}

			namespace single_pass_details {
#if defined( DAW_HAS_SIMD )
				/// Accumulate the n < 8 digits at first when it can be done with one
				/// 8 byte conversion.  Returns false when the caller must use the
				/// digit loop
				template<typename Accumulator>
				[[nodiscard]] DAW_ATTRIB_INLINE bool
				try_parse_digit_tail( char const *first, std::size_t const n,
				                      Accumulator &value ) {
					// Up to three digits are cheaper in the loop
					if( n < 4 ) {
						return false;
					}
					// The n digits are the low bytes of word.  The bytes past them are
					// don't care, they are shifted out below
					std::uint64_t word = 0;
#if defined( DAW_JSON_NO_OVERREAD )
					// Sanitizers report the bytes past the digits, copy only the digits
					std::memcpy( &word, first, n );
#else
					// An 8 byte load that stays within the page cannot fault
					if( DAW_UNLIKELY(
					      ( reinterpret_cast<std::uintptr_t>( first ) & 4095U ) >
					      4096U - 8U ) ) {
						return false;
					}
					std::memcpy( &word, first, 8 );
#endif
					// Subtract first; borrows only reach the bytes shifted out.  The
					// shift moves the digits to the high lanes, the low lanes are
					// leading zeros
					word -= 0x3030'3030'3030'3030ULL;
					word <<= 64U - 8U * n;
					using v8 = daw::simd::vec128<std::uint8_t>;
					value = value * daw::cxmath::pow10( n ) +
					        simd_digits_details::combine_8_digits( v8::load_low( &word ) );
					return true;
				}
#endif

#if defined( DAW_HAS_SIMD )
				/// As try_parse_digit_tail, and also check that the n bytes are
				/// digits.  Returns 0 when the caller must use the digit loop, 1 when
				/// accumulated, and 2 when a byte is not a digit
				template<typename Accumulator>
				[[nodiscard]] DAW_ATTRIB_INLINE int
				try_parse_digit_tail_checked( char const *first, std::size_t const n,
				                              Accumulator &value ) {
					if( n < 4 ) {
						return 0;
					}
					std::uint64_t word = 0;
#if defined( DAW_JSON_NO_OVERREAD )
					std::memcpy( &word, first, n );
#else
					if( DAW_UNLIKELY(
					      ( reinterpret_cast<std::uintptr_t>( first ) & 4095U ) >
					      4096U - 8U ) ) {
						return 0;
					}
					std::memcpy( &word, first, 8 );
#endif
					// A borrow only reaches the byte above a byte below '0', which is
					// itself rejected.  The shifted in low lanes are 0
					word -= 0x3030'3030'3030'3030ULL;
					word <<= 64U - 8U * n;
					using v8 = daw::simd::vec128<std::uint8_t>;
					auto const digits = v8::load_low( &word );
					if( sub_sat( digits, v8( 9 ) ).low64( ) != 0 ) {
						return 2;
					}
					value = value * daw::cxmath::pow10( n ) +
					        simd_digits_details::combine_8_digits( digits );
					return 1;
				}
#endif

				/// Accumulate exactly [first, last), returning false when a byte is
				/// not a digit.  For bounds that were not found by skipping a number,
				/// e.g. the SIMD number iterator's
				template<typename ExecTag, typename Accumulator, typename Iterator>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr bool
				parse_known_digits_checked( Iterator first, Iterator const last,
				                            Accumulator &value ) {
					while( last - first >= 8 ) {
						std::uint32_t eight = 0;
						if( not try_parse_8_digits<ExecTag>( first, eight ) ) {
							return false;
						}
						value = value * static_cast<Accumulator>( 100'000'000U ) +
						        static_cast<Accumulator>( eight );
						first += 8;
					}
#if defined( DAW_HAS_SIMD )
					if constexpr( is_integer_accumulator_v<Accumulator> ) {
						if( not use_constexpr_exec_mode<ExecTag>( ) ) {
							auto const r = try_parse_digit_tail_checked(
							  &*first, static_cast<std::size_t>( last - first ), value );
							if( r != 0 ) {
								return r == 1;
							}
						}
					}
#endif
					unsigned bad = 0;
					for( ; first < last; ++first ) {
						auto const digit = parse_digit( *first );
						bad |= static_cast<unsigned>( digit >= 10U );
						value = value * static_cast<Accumulator>( 10U ) +
						        static_cast<Accumulator>( digit );
					}
					return bad == 0;
				}

				/// Whether [first, last) is all digits
				template<typename Iterator>
				[[nodiscard]] constexpr bool all_digits( Iterator first,
				                                         Iterator const last ) {
					unsigned bad = 0;
					for( ; first < last; ++first ) {
						bad |= static_cast<unsigned>( parse_digit( *first ) >= 10U );
					}
					return bad == 0;
				}

				/// Accumulate exactly [first, last), which is known to be digits
				template<typename ExecTag, typename Accumulator, typename Iterator>
				DAW_ATTRIB_INLINE constexpr void
				parse_known_digits( Iterator first, Iterator const last,
				                    Accumulator &value ) {
					while( last - first >= 8 ) {
						value = value * static_cast<Accumulator>( 100'000'000U ) +
						        static_cast<Accumulator>(
						          static_cast<std::uint64_t>( parse_8_digits<ExecTag>( first ) ) );
						first += 8;
					}
#if defined( DAW_HAS_SIMD )
					if constexpr( is_integer_accumulator_v<Accumulator> ) {
						if( not use_constexpr_exec_mode<ExecTag>( ) and
						    try_parse_digit_tail( &*first,
						                          static_cast<std::size_t>( last - first ),
						                          value ) ) {
							return;
						}
					}
#endif
					for( ; first < last; ++first ) {
						value = value * static_cast<Accumulator>( 10U ) +
						        static_cast<Accumulator>( parse_digit( *first ) );
					}
				}
			} // namespace single_pass_details

			/// @brief Parse a number whose bounds are already known.  [number_first,
			/// last) is exactly the number, decimal_point and exponent_marker are
			/// their positions, or null when absent.  With the digit counts known up
			/// front, the digit runs are parsed without checking each character or
			/// searching for the decimal point and exponent.  The positions are
			/// taken by value so they arrive in registers instead of being reloaded
			/// from a state the caller just wrote.
			/// CheckDigits checks that the whole, fraction and exponent digits are
			/// digits, for bounds that were not found by skip_number.  The decimal
			/// point and exponent marker are the first ones, so a second one, a
			/// misplaced sign or any other byte is in one of those runs
			template<typename Result, typename ParseState, bool CheckDigits = false>
			[[nodiscard]] constexpr Result parse_real_known_bounds_values(
			  typename ParseState::iterator const number_first,
			  typename ParseState::iterator const last,
			  typename ParseState::iterator const decimal_point,
			  typename ParseState::iterator const exponent_marker ) {
				// Only for validate_signed_first and error reporting
				auto parse_state = ParseState( number_first, last );

				using iterator_t = typename ParseState::iterator;
				namespace sp = single_pass_details;
				using accumulator_t = sp::accumulator_for_t<Result>;
				constexpr bool integer_accumulator =
				  sp::is_integer_accumulator_v<accumulator_t>;

				auto const sign =
				  parse_policy_details::validate_signed_first( parse_state );

				iterator_t const whole_first = parse_state.first;
				iterator_t const whole_last =
				  decimal_point ? decimal_point
				                : ( exponent_marker ? exponent_marker : last );
				iterator_t const fract_first =
				  decimal_point ? decimal_point + 1 : whole_last;
				iterator_t const fract_last =
				  decimal_point ? ( exponent_marker ? exponent_marker : last )
				                : whole_last;
				// Same rules as parse_real_single_pass: at least one whole digit and
				// at least one digit after the decimal point.  validate_signed_first
				// rejected a non number start and leading zeros
				daw_json_assert_weak( whole_first < whole_last,
				                      ErrorReason::InvalidNumber,
				                      parse_state.copy( whole_first ) );
				daw_json_assert_weak( decimal_point == nullptr or
				                        fract_first < fract_last,
				                      ErrorReason::InvalidNumber,
				                      parse_state.copy( fract_first ) );

				std::int64_t explicit_exponent = 0;
				if( exponent_marker != nullptr ) {
					iterator_t first = exponent_marker + 1;
					daw_json_assert_weak( first < last,
					                      ErrorReason::InvalidNumber,
					                      parse_state.copy( first ) );
					bool const negative_exponent = *first == '-';
					if( negative_exponent or *first == '+' ) {
						++first;
					}
					daw_json_assert_weak( first < last and parse_digit( *first ) < 10U,
					                      ErrorReason::InvalidNumber,
					                      parse_state.copy( first ) );
					[[maybe_unused]] unsigned bad = 0;
					for( ; first < last; ++first ) {
						auto const digit = parse_digit( *first );
						if constexpr( CheckDigits ) {
							bad |= static_cast<unsigned>( digit >= 10U );
						}
						sp::append_exponent_digit<Result>( explicit_exponent, digit );
					}
					if constexpr( CheckDigits ) {
						daw_json_ensure( bad == 0,
						                 ErrorReason::InvalidNumber,
						                 parse_state.copy( exponent_marker ) );
					}
					if( negative_exponent ) {
						explicit_exponent = -explicit_exponent;
					}
				}
				accumulator_t mantissa = accumulator_t( );
				// More digits than this overflow the integer accumulator, and
				// finish_real rescans those
				if( not integer_accumulator or
				    DAW_LIKELY( ( whole_last - whole_first ) +
				                  ( fract_last - fract_first ) <=
				                sp::max_accumulator_digits<accumulator_t> ) ) {
					if constexpr( CheckDigits ) {
						using exec_t = typename ParseState::exec_tag_t;
						bool const whole_ok = sp::parse_known_digits_checked<exec_t>(
						  whole_first, whole_last, mantissa );
						bool const fract_ok = sp::parse_known_digits_checked<exec_t>(
						  fract_first, fract_last, mantissa );
						daw_json_ensure( whole_ok and fract_ok,
						                 ErrorReason::InvalidNumber,
						                 parse_state.copy( whole_first ) );
					} else {
						sp::parse_known_digits<typename ParseState::exec_tag_t>(
						  whole_first, whole_last, mantissa );
						sp::parse_known_digits<typename ParseState::exec_tag_t>(
						  fract_first, fract_last, mantissa );
					}
				} else if constexpr( CheckDigits ) {
					// The long number rescan does not check its digits
					daw_json_ensure( sp::all_digits( whole_first, whole_last ) and
					                   sp::all_digits( fract_first, fract_last ),
					                 ErrorReason::InvalidNumber,
					                 parse_state.copy( whole_first ) );
				}
				return finish_real<Result, ParseState>( sign,
				                                        mantissa,
				                                        explicit_exponent,
				                                        whole_first,
				                                        whole_last,
				                                        fract_first,
				                                        fract_last,
				                                        number_first,
				                                        last );
			}

			/// @brief Parse a number whose bounds are already known, e.g. from
			/// skip_number or the SIMD number iterator.  [first, last) is exactly
			/// the number, class_first is the decimal point and class_last the
			/// exponent marker, or null when absent
			/// CheckDigits is as in parse_real_known_bounds_values
			template<typename Result, bool CheckDigits = false, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr Result
			parse_real_known_bounds( ParseState &parse_state ) {
				auto const first = parse_state.first;
				auto const last = parse_state.last;
				auto const decimal_point = parse_state.class_first;
				auto const exponent_marker = parse_state.class_last;
				parse_state.first = last;
				return parse_real_known_bounds_values<Result, ParseState, CheckDigits>(
				  first, last, decimal_point, exponent_marker );
			}

			/// @tparam CheckDigits With KnownRange, check that the digits are digits
			template<typename Result, bool KnownRange, bool CheckDigits = false,
			         typename ParseState>
			[[nodiscard]] constexpr Result parse_real( ParseState &parse_state );

			/// @brief True when f is exactly halfway between two values of the
			/// narrower Result.  f is already rounded, so the exact value may have
			/// been on either side and narrowing f could double round.
			template<typename Result>
			[[nodiscard]] constexpr bool is_halfway_for_narrowing( float f ) {
				auto const bits = DAW_BIT_CAST( std::uint32_t, f );
				auto const biased_exponent =
				  static_cast<std::int32_t>( ( bits >> 23U ) & 0xFFU );
				if( biased_exponent == 0xFF ) {
					return false;
				}
				std::uint32_t mantissa = bits & 0x7F'FFFFU;
				std::int32_t exponent = -126;
				if( biased_exponent != 0 ) {
					mantissa |= 0x80'0000U;
					exponent = biased_exponent - 127;
				}
				// Bits of f below the precision of Result, more when the value is in
				// the subnormal range of Result
				DAW_CPP23_STATIC_LOCAL constexpr std::int32_t result_min_exponent =
				  std::numeric_limits<Result>::min_exponent - 1;
				std::int32_t dropped_bits = std::numeric_limits<float>::digits -
				                            std::numeric_limits<Result>::digits;
				if( exponent < result_min_exponent ) {
					dropped_bits += result_min_exponent - exponent;
				}
				if( dropped_bits > std::numeric_limits<float>::digits ) {
					return false;
				}
				auto const half = std::uint32_t{ 1 }
				                  << static_cast<std::uint32_t>( dropped_bits - 1 );
				return ( mantissa & ( ( half << 1U ) - 1U ) ) == half;
			}

			template<typename Result, bool KnownRange, bool CheckDigits,
			         typename ParseState>
			[[nodiscard]] constexpr Result
			parse_narrow_real( ParseState &parse_state ) {
				char const *const number_first = parse_state.first;
				daw_dbg_ensure( number_first != nullptr );
				float const f =
				  parse_real<float, KnownRange, CheckDigits>( parse_state );
				if constexpr( ParseState::precise_ieee754 ) {
					if( DAW_UNLIKELY( is_halfway_for_narrowing<Result>( f ) ) ) {
						auto const number_last =
						  KnownRange ? parse_state.last : parse_state.first;
						daw_dbg_ensure( number_last != nullptr );
						return json_details::parse_json_real_exact<Result>(
						  f < 0.0f, number_first, number_last );
					}
				}
				return static_cast<Result>( f );
			}

			template<typename Result, bool KnownRange, bool CheckDigits,
			         typename ParseState>
			[[nodiscard]] constexpr Result parse_real( ParseState &parse_state ) {
				if constexpr( is_narrow_real_v<Result> ) {
					return parse_narrow_real<Result, KnownRange, CheckDigits>(
					  parse_state );
				} else if constexpr( KnownRange ) {
					// The skipper already found the end, decimal point and exponent
					return parse_real_known_bounds<Result, CheckDigits>( parse_state );
				} else {
					return parse_real_single_pass<Result>( parse_state );
				}
			}
		} // namespace json_details
	} // namespace DAW_JSON_VER
} // namespace daw::json

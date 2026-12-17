// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Parsing of types wider than double: std::float128_t, __float128, and long
// double where it is binary128 or x87 80 bit extended.  The expected bits of the ties, and the values next to
// them, come from how the text is built and not from another parser

#include "defines.h"

#include <daw/daw_bit_cast.h>
#include <daw/json/daw_from_json_simd.h>
#include <daw/json/daw_json_link.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#if __has_include( <stdfloat>)
#include <stdfloat>
#endif

#if defined( DAW_HAS_INT128 )
namespace dj = daw::json::json_details;
using daw::uint128_t;

template<typename T>
struct Two {
	T a;
	T b;
};

namespace daw::json {
	template<typename T>
	struct json_data_contract<Two<T>> {
		static constexpr char const a[] = "a";
		static constexpr char const b[] = "b";
		using type = json_member_list<json_number<a, T>, json_number<b, T>>;
	};
} // namespace daw::json

static constexpr uint128_t u128( std::uint64_t v ) {
	return static_cast<uint128_t>( v );
}
template<typename T>
inline constexpr bool is_x87_v = daw::ryu_generic_128::format_v<T> ==
                                 daw::ryu_generic_128::real_format::x87;

/// Bits are the biased exponent followed by the fraction, without the leading
/// bit that x87 stores.  The sign is always the highest of the 128 bits
template<typename T>
inline constexpr int fraction_bits = is_x87_v<T> ? 63 : 112;
template<typename T>
inline constexpr uint128_t implicit_bit = u128( 1 ) << fraction_bits<T>;
template<typename T>
inline constexpr uint128_t mantissa_mask = implicit_bit<T> - u128( 1 );
template<typename T>
inline constexpr uint128_t infinity_bits = u128( 0x7FFF ) << fraction_bits<T>;
static constexpr uint128_t sign_bit = u128( 1 ) << 127U;

using x87_bits = daw::ryu_generic_128::ryu_details::x87_bits;

template<typename T>
static uint128_t to_bits( T const &value ) {
	if constexpr( is_x87_v<T> ) {
		auto parts = x87_bits{ };
		std::memcpy( &parts, &value, 10 );
		auto const exponent = parts.sign_exponent & 0x7FFFU;
		// The leading bit is set for everything but subnormals and zero
		daw_ensure( ( parts.mantissa >> 63U ) == ( exponent != 0 ? 1U : 0U ) );
		return ( ( parts.sign_exponent & 0x8000U ) != 0 ? sign_bit : u128( 0 ) ) |
		       ( u128( exponent ) << 63U ) |
		       ( u128( parts.mantissa ) & mantissa_mask<T> );
	} else {
		return DAW_BIT_CAST( uint128_t, value );
	}
}

/// The non-negative value with these bits
template<typename T>
static T from_bits( uint128_t bits ) {
	if constexpr( is_x87_v<T> ) {
		auto const exponent = static_cast<std::uint16_t>( bits >> 63U );
		auto parts = x87_bits{ static_cast<std::uint64_t>( bits & mantissa_mask<T> ),
		                       exponent };
		if( exponent != 0 ) {
			parts.mantissa |= std::uint64_t{ 1 } << 63U;
		}
		T result{ };
		std::memcpy( &result, &parts, 10 );
		return result;
	} else {
		return DAW_BIT_CAST( T, bits );
	}
}

template<typename T>
static void check_one( std::string const &number, uint128_t expected ) {
	namespace opts = daw::json::options;
	auto const ensure = [&]( T const &value, char const *what ) {
		if( to_bits( value ) != expected ) {
			daw_ensure_error( true,
			                  "Unexpected result, " + std::string( what ) +
			                    ", parsing " + number );
		}
	};
	ensure( daw::json::from_json<T>( number ), "value" );
	ensure( daw::json::from_json<T>(
	          number, opts::parse_flags<opts::CheckedParseMode::no> ),
	        "unchecked" );
	auto const in_order = R"({"a":)" + number + R"(,"b":)" + number + "}";
	// b is skipped first, and then parsed from its known bounds
	auto const out_of_order = R"({"b":)" + number + R"(,"a":)" + number + "}";
	for( auto const &text : { in_order, out_of_order } ) {
		auto const two = daw::json::from_json<Two<T>>( text );
		ensure( two.a, "a" );
		ensure( two.b, "b" );
	}
#if defined( DAW_HAS_SIMD )
	auto const ary = daw::json::experimental::from_json_simd<std::vector<T>>(
	  "[" + number + "," + number + "]" );
	daw_ensure( ary.size( ) == 2 );
	ensure( ary[0], "simd element" );
	ensure( ary[1], "simd element" );
#endif
}

template<typename T>
static void check( std::string const &number, uint128_t expected ) {
	check_one<T>( number, expected );
	check_one<T>( "-" + number, expected | sign_bit );
}

[[maybe_unused]] static std::string to_digits( uint128_t v ) {
	std::string result{ };
	do {
		result.insert( result.begin( ),
		               static_cast<char>( '0' + static_cast<int>( v % u128( 10 ) ) ) );
		v /= u128( 10 );
	} while( v != u128( 0 ) );
	return result;
}

/// digits * factor^count, for a factor less than 10
[[maybe_unused]] static std::string multiply( std::string digits, int factor,
                                             int count ) {
	for( ; count > 0; --count ) {
		int carry = 0;
		for( auto pos = digits.size( ); pos > 0; --pos ) {
			int const value = ( digits[pos - 1] - '0' ) * factor + carry;
			digits[pos - 1] = static_cast<char>( '0' + value % 10 );
			carry = value / 10;
		}
		if( carry != 0 ) {
			digits.insert( digits.begin( ), static_cast<char>( '0' + carry ) );
		}
	}
	return digits;
}

/// digits * 10^-scale is exactly halfway between the values with bits and
/// bits + 1.  Check it, and the values just above and below.  far_digit also
/// checks a nonzero digit that is past the end of the longest tie
template<typename T>
static void check_tie( uint128_t bits, std::string digits, int scale,
                       bool far_digit = true ) {
	uint128_t const even = bits + ( bits & u128( 1 ) );
	check<T>( digits + "e-" + std::to_string( scale ), even );
	auto const exponent = "e-" + std::to_string( scale + 4 );
	check<T>( digits + "0001" + exponent, bits + u128( 1 ) );
	if( far_digit ) {
		check<T>( digits + "." + std::string( 12'000, '0' ) + "1e-" +
		            std::to_string( scale ),
		          bits + u128( 1 ) );
	}
	digits += "0000";
	auto pos = digits.size( ) - 1U;
	for( ; digits[pos] == '0'; --pos ) {
		digits[pos] = '9';
	}
	--digits[pos];
	check<T>( digits + exponent, bits );
}

template<typename T>
static void test_known_binary128_values( ) {
	constexpr auto bits = []( std::uint64_t hi, std::uint64_t lo ) {
		return ( u128( hi ) << 64U ) | u128( lo );
	};
	check<T>( "0", u128( 0 ) );
	check<T>( "0.000", u128( 0 ) );
	check<T>( "0e99999", u128( 0 ) );
	check<T>( "1", bits( 0x3FFF000000000000U, 0U ) );
	check<T>( "1.5", bits( 0x3FFF800000000000U, 0U ) );
	check<T>( "0.1", bits( 0x3FFB999999999999U, 0x999999999999999AU ) );
	check<T>( "3.14159265358979323846264338327950288",
	          bits( 0x4000921FB54442D1U, 0x8469898CC51701B8U ) );
	// 38 digits or less of the largest value, and the tie with infinity is
	// between the second and third
	check<T>( "1.18973149535723176508575932662800702e4932",
	          infinity_bits<T> - u128( 1 ) );
	check<T>( "1.1897314953572317650857593266280070e4932",
	          infinity_bits<T> - u128( 1 ) );
	check<T>( "1.18973149535723176508575932662800713e4932",
	          infinity_bits<T> );
	check<T>( "1e4933", infinity_bits<T> );
	check<T>( "1e999999999999", infinity_bits<T> );
	// The smallest normal and subnormal values, and around half of the latter
	check<T>( "3.36210314311209350626267781732175260e-4932", implicit_bit<T> );
	check<T>( "6.47517511943802511092443895822764655e-4966", u128( 1 ) );
	check<T>( "3.2375875597190125554622194791138233e-4966", u128( 1 ) );
	check<T>( "3.2375875597190125554622194791138232e-4966", u128( 0 ) );
	check<T>( "99999999999999999999999999999999999999e-5040", u128( 0 ) );
	check<T>( "1e-999999999999", u128( 0 ) );
	// Leading zeros are not significant digits
	check<T>( "0." + std::string( 60, '0' ) + "1e61",
	          bits( 0x3FFF000000000000U, 0U ) );
	check<T>( "1" + std::string( 60, '0' ) + "e-60",
	          bits( 0x3FFF000000000000U, 0U ) );
}

template<typename T>
static void test_known_x87_values( ) {
	constexpr auto bits = []( std::uint64_t exponent, std::uint64_t mantissa ) {
		return ( u128( exponent ) << 63U ) | ( u128( mantissa ) & mantissa_mask<T> );
	};
	check<T>( "0", u128( 0 ) );
	check<T>( "0e99999", u128( 0 ) );
	check<T>( "1", bits( 0x3FFFU, 0U ) );
	check<T>( "0.1", bits( 0x3FFBU, 0xCCCCCCCCCCCCCCCDU ) );
	check<T>( "3.14159265358979323846264338327950288",
	          bits( 0x4000U, 0xC90FDAA22168C235U ) );
	// The largest 64 bit integers, and one more digit
	check<T>( "18446744073709551615", bits( 0x403EU, 0xFFFFFFFFFFFFFFFFU ) );
	check<T>( "18446744073709551616", bits( 0x403FU, 0U ) );
	// 10^27 is the last exact power of ten
	check<T>( "1e27", bits( 0x4058U, 0xCECB8F27F4200F3AU ) );
	check<T>( "1e28", bits( 0x405CU, 0x813F3978F8940984U ) );
	// The largest value, and around the tie with infinity
	check<T>( "1.18973149535723176502e4932", infinity_bits<T> - u128( 1 ) );
	check<T>( "1.18973149535723176505e4932", infinity_bits<T> - u128( 1 ) );
	check<T>( "1.18973149535723176506e4932", infinity_bits<T> );
	check<T>( "1.18973149535723176509e4932", infinity_bits<T> );
	check<T>( "1e4933", infinity_bits<T> );
	check<T>( "1e999999999999", infinity_bits<T> );
	// The smallest normal and subnormal values, and around half of the latter
	check<T>( "3.36210314311209350626e-4932", implicit_bit<T> );
	check<T>( "3.64519953188247460253e-4951", u128( 1 ) );
	check<T>( "1.8225997659412373013e-4951", u128( 1 ) );
	check<T>( "1.8225997659412373012e-4951", u128( 0 ) );
	check<T>( "1e-999999999999", u128( 0 ) );
	check<T>( "0." + std::string( 60, '0' ) + "1e61", bits( 0x3FFFU, 0U ) );
	check<T>( "1" + std::string( 60, '0' ) + "e-60", bits( 0x3FFFU, 0U ) );
}

template<typename T>
static void test_ties( ) {
	// Significant bits, and the scale of half of the smallest subnormal
	constexpr int digits = fraction_bits<T> + 1;
	constexpr int subnormal_scale = 16382 + digits;
	auto rnd = std::mt19937_64( 42U );
	auto const random_mantissa = [&] {
		return ( ( u128( rnd( ) ) << 64U ) | u128( rnd( ) ) ) & mantissa_mask<T>;
	};
	auto const value_bits = []( int exponent, uint128_t mantissa ) {
		return ( u128( static_cast<std::uint64_t>( exponent + 16383 ) ) << fraction_bits<T> ) |
		       mantissa;
	};
	for( int n = 0; n < 500; ++n ) {
		auto const mantissa = random_mantissa( );
		// digits + 1 significant bits, halfway between two mantissas
		auto const halfway =
		  ( ( mantissa | implicit_bit<T> ) << 1U ) + u128( 1 );
		// halfway / 2^scale == halfway * 5^scale / 10^scale
		for( int scale : { 0, 1, 5, 12, 13, 54, 55, 56, 113, 300 } ) {
			check_tie<T>( value_bits( digits - scale, mantissa ),
			              multiply( to_digits( halfway ), 5, scale ),
			              scale,
			              n < 2 );
		}
		// halfway * 2^n as an integer
		check_tie<T>( value_bits( digits + 14, mantissa ),
		              multiply( to_digits( halfway ), 2, 14 ),
		              0,
		              n < 2 );
	}
	// Subnormal
	for( int shift : { 0, 1, 50, fraction_bits<T> - 1 } ) {
		auto const mantissa = random_mantissa( ) >> shift;
		check_tie<T>(
		  mantissa,
		  multiply( to_digits( ( mantissa << 1U ) + u128( 1 ) ), 5, subnormal_scale ),
		  subnormal_scale );
	}
	// The smallest normal value and the largest subnormal one
	check_tie<T>( mantissa_mask<T>,
	              multiply( to_digits( ( mantissa_mask<T> << 1U ) + u128( 1 ) ),
	                        5,
	                        subnormal_scale ),
	              subnormal_scale );
	// The largest value and infinity
	check_tie<T>(
	  infinity_bits<T> - u128( 1 ),
	  multiply( to_digits( ( u128( 1 ) << ( digits + 1 ) ) - u128( 1 ) ), 2, 16383 - digits ),
	  0 );
}

/// Every value has a 21 (x87) or 36 digit decimal that rounds to it.  This also
/// reaches the whole exponent range of the power of five tables
template<typename T>
static void test_round_trip( ) {
	auto rnd = std::mt19937_64( 7U );
	for( std::uint64_t exponent = 0; exponent < 0x7FFFU; ++exponent ) {
		auto const bits =
		  ( u128( exponent ) << fraction_bits<T> ) |
		  ( ( ( u128( rnd( ) ) << 64U ) | u128( rnd( ) ) ) & mantissa_mask<T> );
		auto const text = daw::json::to_json( from_bits<T>( bits ) );
		auto const result = daw::json::from_json<T>( text );
		if( to_bits( result ) != bits ) {
			daw_ensure_error( true, "Did not round trip " + text );
		}
	}
}

// glibc's strtold and strtof128 are exact
#if defined( __GLIBC__ )
template<typename T>
static T reference_parse( std::string const &number ) {
	if constexpr( std::is_same_v<T, long double> ) {
		return std::strtold( number.c_str( ), nullptr );
	} else {
#if defined( __HAVE_FLOAT128 ) and __HAVE_FLOAT128
		return static_cast<T>( strtof128( number.c_str( ), nullptr ) );
#else
		return daw::json::from_json<T>( number );
#endif
	}
}

/// Random digits, 1 to 80 of them, and exponents against glibc
template<typename T>
static void test_against_glibc( ) {
	auto rnd = std::mt19937_64( 11U );
	auto const below = [&]( unsigned n ) {
		return static_cast<int>( rnd( ) % n );
	};
	for( int n = 0; n < 20'000; ++n ) {
		auto number = std::string( 1, static_cast<char>( '1' + below( 9 ) ) );
		for( int digits = below( 40 ); digits > 0; --digits ) {
			number += static_cast<char>( '0' + below( 10 ) );
		}
		if( below( 4 ) == 0 ) {
			number = "0";
		}
		if( int digits = below( 40 ); digits > 0 ) {
			number += '.';
			for( ; digits > 0; --digits ) {
				number += static_cast<char>( '0' + below( 10 ) );
			}
		}
		if( below( 4 ) != 0 ) {
			number += "e" + std::to_string( below( 10'100 ) - 5'050 );
		}
		check_one<T>( number, to_bits( reference_parse<T>( number ) ) );
	}
}
#endif

/// Without IEEE754Precise the result is significand * 10^exponent, and may be
/// off in the last bits
template<typename T>
static void test_not_precise( ) {
	namespace opts = daw::json::options;
	constexpr auto flags = opts::parse_flags<opts::IEEE754Precise::no>;
	auto const parse_bits = [&]( std::string const &number ) {
		return to_bits( daw::json::from_json<T>( number, flags ) );
	};
	// The significand and the power of ten are exact, with one rounding at most
	for( std::string const number :
	     { "0", "-0.0", "1", "-2.5", "0.1", "123456789.125", "1e30", "1e-30",
	       "1e5000", "-1e5000", "1e-5100" } ) {
		daw_ensure( parse_bits( number ) ==
		            to_bits( daw::json::from_json<T>( number ) ) );
	}
	auto const ensure_near = [&]( std::string const &number,
	                              uint128_t expected ) {
		auto const result = parse_bits( number );
		auto const difference =
		  result < expected ? expected - result : result - expected;
		if( difference > u128( 2 ) ) {
			daw_ensure_error( true, "Not within 2 ulp " + number );
		}
	};
	auto rnd = std::mt19937_64( 13U );
	for( std::uint64_t exponent = 0; exponent < 0x7FFFU; exponent += 7U ) {
		auto const bits =
		  ( u128( exponent ) << fraction_bits<T> ) |
		  ( ( ( u128( rnd( ) ) << 64U ) | u128( rnd( ) ) ) & mantissa_mask<T> );
		ensure_near( daw::json::to_json( from_bits<T>( bits ) ), bits );
	}
	// More than 38 digits, the rest are dropped
	for( std::string const number :
	     { "3.14159265358979323846264338327950288419716939937510",
	       "314159265358979323846264338327950288419716939937510e-40",
	       "0.00000000000000000000000000000000000000000000314159265358979323846264"
	       "338327950288419716939937510",
	       "1.000000000000000000000000000000000096296497219361792652798897" } ) {
		ensure_near( number,
		             to_bits( daw::json::from_json<T>( number ) ) );
	}
}

template<typename T>
static constexpr bool parses_to( std::string_view number, std::uint64_t hi,
                                 std::uint64_t lo ) {
	auto const value = daw::json::from_json<T>( number );
	return DAW_BIT_CAST( uint128_t, value ) ==
	       ( ( u128( hi ) << 64U ) | u128( lo ) );
}

/// Parsing in constant expressions, where bit_cast cannot read an x87 value
template<typename T>
static void test_constexpr( ) {
	if constexpr( is_x87_v<T> ) {
		constexpr auto parse = []( std::string_view number ) {
			return daw::json::from_json<T>( number );
		};
		using limits = std::numeric_limits<T>;
		constexpr T one = static_cast<T>( 1 );
		static_assert( parse( "0.1" ) == 0.1L );
		static_assert(
		  parse( "-3.14159265358979323846264338327950288419716939937510" ) ==
		  -3.14159265358979323846264338327950288419716939937510L );
		static_assert( parse( "1.18973149535723176502126385303097021e4932" ) ==
		               limits::max( ) );
		static_assert( parse( "1e5000" ) == limits::infinity( ) );
		static_assert( parse( "3.36210314311209350626267781732175260e-4932" ) ==
		               limits::min( ) );
		static_assert( parse( "-3.64519953188247460252840593361941982e-4951" ) ==
		               -limits::denorm_min( ) );
		// 1 + 2^-64 is a tie.  Itself, above it, and the tie above 1 + 2^-63
		static_assert( parse( "1.0000000000000000000542101086242752217003726400434"
		                      "970855712890625" ) == one );
		static_assert( parse( "1.0000000000000000000542101086242752217003726400434"
		                      "9708557128906250001" ) == one + limits::epsilon( ) );
		static_assert( parse( "1.0000000000000000001626303258728256651011179201304"
		                      "912567138671875" ) ==
		               one + limits::epsilon( ) + limits::epsilon( ) );
	} else {
		static_assert( parses_to<T>( "0.1",
		                             0x3FFB999999999999U,
		                             0x999999999999999AU ) );
		static_assert(
		  parses_to<T>( "-3.14159265358979323846264338327950288419716939937510",
		                0xC000921FB54442D1U,
		                0x8469898CC51701B8U ) );
		// 1 + 2^-113 is a tie.  Below it, above it, and itself
		static_assert( parses_to<T>( "1.00000000000000000000000000000000009627",
		                             0x3FFF000000000000U,
		                             0U ) );
		static_assert( parses_to<T>( "1.000000000000000000000000000000000096297",
		                             0x3FFF000000000000U,
		                             1U ) );
		static_assert( parses_to<T>(
		  "1.00000000000000000000000000000000009629649721936179265279889712924636"
		  "592690508241076940976199693977832794189453125",
		  0x3FFF000000000000U,
		  0U ) );
		static_assert( parses_to<T>(
		  "1.00000000000000000000000000000000009629649721936179265279889712924636"
		  "5926905082410769409761996939778327941894531250000001",
		  0x3FFF000000000000U,
		  1U ) );
	}
}

template<typename T>
static void test_type( ) {
	if constexpr( dj::is_wide_real_v<T> ) {
		// Model 0.<268435455 zeros>1e2684354560 without a 256 MiB input.
		// Stopping one digit early cancels the entire fractional exponent.
		static_assert( [] {
			std::int64_t exponent = 268435456;
			dj::single_pass_details::append_exponent_digit<T>( exponent, 0U );
			return exponent == 2684354560LL;
		}( ) );
		test_constexpr<T>( );
		if constexpr( is_x87_v<T> ) {
			test_known_x87_values<T>( );
		} else {
			test_known_binary128_values<T>( );
		}
		test_ties<T>( );
		test_round_trip<T>( );
		test_not_precise<T>( );
#if defined( __GLIBC__ )
		test_against_glibc<T>( );
#endif
	}
}

int main( ) {
	test_type<long double>( );
#if defined( __STDCPP_FLOAT128_T__ )
	test_type<std::float128_t>( );
#endif
#if defined( __SIZEOF_FLOAT128__ ) and not defined( _MSC_VER )
	test_type<__float128>( );
#endif
}
#else
int main( ) {}
#endif

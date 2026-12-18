// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// The exact decimal fallback, parse_json_real_exact, that IEEE754Precise::yes
// uses when a number has more digits than Eisel-Lemire can decide.  The
// inputs are exact halfway points between neighbouring values, numbers just
// either side of them, more digits than the fallback keeps, and exponents at
// and past every limit
//

#include "defines.h"

#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#if __has_include( <charconv>)
#include <charconv>
#endif

namespace {
	using namespace daw::json;

	template<typename Real>
	using bits_t =
	  std::conditional_t<sizeof( Real ) == 4, std::uint32_t, std::uint64_t>;

	template<typename Real>
	bits_t<Real> to_bits( Real value ) {
		bits_t<Real> result;
		std::memcpy( &result, &value, sizeof( Real ) );
		return result;
	}

	template<typename Real>
	Real from_bits( bits_t<Real> bits ) {
		Real result;
		std::memcpy( &result, &bits, sizeof( Real ) );
		return result;
	}

	/// Parse text through each way the fallback is reached and check every one
	/// gives the expected bits
	template<typename Real, bool KnownBounds>
	Real parse_precise( std::string_view text ) {
		auto state = BasicParsePolicy<parse_options( options::IEEE754Precise::yes )>(
		  std::data( text ), daw::data_end( text ) );
		if constexpr( KnownBounds ) {
			state = json_details::skip_number( state );
		}
		using json_member = json_details::json_deduced_type<Real>;
		return json_details::parse_value_real<json_member, KnownBounds>( state );
	}

	void expect( bool ok, char const *what, std::string_view text ) {
		if( not ok ) {
			std::cerr << what << ": " << text << '\n';
		}
		daw_ensure( ok );
	}

	template<typename Real>
	void check( std::string_view text, Real expected ) {
		bool const negative = not text.empty( ) and text.front( ) == '-';
		auto const exact = json_details::parse_json_real_exact<Real>(
		  negative, std::data( text ), daw::data_end( text ) );
		expect( to_bits( exact ) == to_bits( expected ),
		        "exact fallback gave the wrong value", text );
#if defined( DAW_USE_EXCEPTIONS )
		try {
			(void)parse_precise<Real, false>( text );
			(void)parse_precise<Real, true>( text );
		} catch( ... ) {
			std::cerr << "parse threw: " << text.substr( 0, 80 ) << '\n';
			throw;
		}
#endif
		expect( to_bits( parse_precise<Real, false>( text ) ) ==
		          to_bits( expected ),
		        "precise parse gave the wrong value", text );
		expect( to_bits( parse_precise<Real, true>( text ) ) ==
		          to_bits( expected ),
		        "precise known bounds parse gave the wrong value", text );
	}

	/// The C library's correctly rounded value of text
	template<typename Real>
	Real c_parse( std::string const &text ) {
		if constexpr( std::is_same_v<Real, float> ) {
			return std::strtof( text.c_str( ), nullptr );
		} else {
			return std::strtod( text.c_str( ), nullptr );
		}
	}

	/// Unsigned decimal digits, most significant first, for exact arithmetic
	struct big_decimal {
		std::vector<std::uint8_t> digits{ 0 };

		void multiply( std::uint32_t factor ) {
			std::uint64_t carry = 0;
			for( auto it = digits.rbegin( ); it != digits.rend( ); ++it ) {
				auto const value = std::uint64_t{ *it } * factor + carry;
				*it = static_cast<std::uint8_t>( value % 10U );
				carry = value / 10U;
			}
			while( carry != 0 ) {
				digits.insert( digits.begin( ),
				               static_cast<std::uint8_t>( carry % 10U ) );
				carry /= 10U;
			}
		}

		static big_decimal from( std::uint64_t value ) {
			auto result = big_decimal{ };
			result.digits.clear( );
			do {
				result.digits.insert( result.digits.begin( ),
				                      static_cast<std::uint8_t>( value % 10U ) );
				value /= 10U;
			} while( value != 0 );
			return result;
		}

		/// Subtract one; the value is not zero
		void decrement( ) {
			// Indexed so that no write can leave the vector; with an iterator
			// gcc 14 warns that --*it can write before the first digit
			for( auto n = digits.size( ); n-- > 0; ) {
				if( digits[n] != 0 ) {
					--digits[n];
					break;
				}
				digits[n] = 9;
			}
			if( digits.size( ) > 1 and digits.front( ) == 0 ) {
				digits.erase( digits.begin( ) );
			}
		}
	};

	/// The text of significand * 2^power2 exactly, in plain decimal
	std::string exact_text( std::uint64_t significand, int power2 ) {
		auto value = big_decimal::from( significand );
		if( power2 >= 0 ) {
			for( int n = 0; n < power2; ++n ) {
				value.multiply( 2 );
			}
			std::string result;
			for( auto d : value.digits ) {
				result += static_cast<char>( '0' + d );
			}
			return result;
		}
		// significand / 2^n == significand * 5^n / 10^n
		for( int n = 0; n < -power2; ++n ) {
			value.multiply( 5 );
		}
		std::string digits;
		for( auto d : value.digits ) {
			digits += static_cast<char>( '0' + d );
		}
		auto const places = static_cast<std::size_t>( -power2 );
		if( digits.size( ) <= places ) {
			digits.insert( 0, places - digits.size( ) + 1, '0' );
		}
		digits.insert( digits.size( ) - places, 1, '.' );
		return digits;
	}

	/// Halfway between value and the next larger value, and text just above and
	/// just below it, checked against the value each must round to
	template<typename Real>
	void check_halfway( Real value ) {
		constexpr int mantissa_bits = std::numeric_limits<Real>::digits - 1;
		constexpr int bias = std::numeric_limits<Real>::max_exponent - 1;
		auto const bits = to_bits( value );
		auto const exponent_field =
		  static_cast<int>( bits >> mantissa_bits ) & ( 2 * bias + 1 );
		auto const mantissa =
		  bits & ( ( bits_t<Real>{ 1 } << mantissa_bits ) - 1U );
		auto const significand =
		  exponent_field == 0
		    ? std::uint64_t{ mantissa }
		    : std::uint64_t{ mantissa } | ( std::uint64_t{ 1 } << mantissa_bits );
		auto const power2 =
		  ( exponent_field == 0 ? 1 : exponent_field ) - bias - mantissa_bits;

		auto const next = from_bits<Real>( bits + 1U );
		auto const even = ( bits & 1U ) == 0 ? value : next;
		// 2 * significand + 1 over 2^1 is the halfway point
		auto const halfway = exact_text( 2U * significand + 1U, power2 - 1 );
		check( halfway, even );
		check( "-" + halfway, -even );

		// Above: one more digit past the end.  Halfway points below 1 end in a 5
		// so below is the same digits ending in 4999...
		auto const has_point = halfway.find( '.' ) != std::string::npos;
		check( halfway + ( has_point ? "0000000001" : ".0000000001" ), next );
		if( has_point ) {
			auto below = halfway;
			below.back( ) = '4';
			check( below + "9999999999", value );
		} else {
			auto big = big_decimal{ };
			big.digits.clear( );
			for( char c : halfway ) {
				big.digits.push_back( static_cast<std::uint8_t>( c - '0' ) );
			}
			big.decrement( );
			std::string below;
			for( auto d : big.digits ) {
				below += static_cast<char>( '0' + d );
			}
			check( below + ".9999999999", value );
		}
		// The halfway point with more significant digits than the fallback keeps,
		// all zero, is still a tie.  With a nonzero digit past them it is above
		auto const padded = halfway + ( has_point ? "" : "." ) + std::string( 900, '0' );
		check( padded, even );
		check( padded + "1", next );
		check( padded + "1e0", next );
	}

	template<typename Real>
	void halfway_points( ) {
		using limits = std::numeric_limits<Real>;
		constexpr auto one = bits_t<Real>{ 1 };
		// The smallest subnormals, the largest subnormal, the smallest normal,
		// around 1, integers past 2^digits, and the largest finite value
		for( auto value :
		     { from_bits<Real>( 1 ), from_bits<Real>( 2 ), from_bits<Real>( 3 ),
		       from_bits<Real>( ( one << ( limits::digits - 1 ) ) - 1U ),
		       limits::min( ), Real( 1 ), Real( 0.1 ), Real( 1.5 ),
		       Real( 1 ) / Real( 3 ),
		       static_cast<Real>( std::uint64_t{ 1 } << limits::digits ),
		       static_cast<Real>( std::uint64_t{ 1 } << limits::digits ) + Real( 2 ),
		       Real( 1e20 ), Real( 1e-20 ),
		       from_bits<Real>( to_bits( limits::max( ) ) - 1U ),
		       // Rounding up carries into the next power of two, and past the
		       // largest finite value into infinity
		       from_bits<Real>( to_bits( Real( 1 ) ) - 1U ), limits::max( ) } ) {
			check_halfway( value );
		}
		auto engine = std::mt19937_64( 42 );
		auto const finite_bits = to_bits( limits::max( ) );
		for( int n = 0; n < 300; ++n ) {
			auto const bits =
			  static_cast<bits_t<Real>>( engine( ) % finite_bits );
			check_halfway( from_bits<Real>( bits ) );
		}
	}

	template<typename Real>
	void limits_and_zeros( ) {
		using limits = std::numeric_limits<Real>;
		constexpr Real inf = limits::infinity( );
		auto const zero = Real( 0 );

		// No nonzero digit at all, with and without a point or exponent
		for( auto text : { "0", "0.0", "0.000000", "0e5", "0e-99999999999999999999",
		                   "0.0e99999999999999999999" } ) {
			check<Real>( text, zero );
		}
		check<Real>( "-0.0", -zero );

		// Leading zeros after the point before the first significant digit
		for( std::string text :
		     { "0.000000000000000000000000000000000000001",
		       "0.0000000000000000000000000000000000000012500000000000000000000001",
		       "0.00000000000000000000000000000000000000000000000000000000000000000"
		       "000000000000000001234567890123456789012345678901234567890" } ) {
			check<Real>( text, c_parse<Real>( text ) );
		}

		// Exponents past every limit, including ones that overflow 64 bits
		check<Real>( "1e99999999999999999999", inf );
		check<Real>( "-1e99999999999999999999", -inf );
		check<Real>( "1e-99999999999999999999", zero );
		check<Real>( "1e-9223372036854775808", zero );
		check<Real>( "0.0001e-9223372036854775808", zero );
		check<Real>( "-0.0001e-9223372036854775809", -zero );
		check<Real>( "1e9223372036854775807", inf );
		check<Real>( "1e+3000", inf );
		check<Real>( "1E-3000", zero );
		check<Real>( "0.0000000000000000000001e-2040", zero );
		check<Real>( "100000000000000000000000e2030", inf );
		check<Real>( "1e" + std::to_string( limits::max_exponent10 + 1 ), inf );
		check<Real>( "1e" + std::to_string( limits::min_exponent10 -
		                                    limits::digits10 - 5 ),
		             zero );

		// Just inside the smallest decimal point the fallback works on, far
		// below the smallest subnormal
		for( auto exponent10 :
		     { limits::min_exponent10 - limits::digits10 - 2,
		       limits::min_exponent10 - limits::digits10 - 1 } ) {
			auto const text = "1e" + std::to_string( exponent10 );
			check<Real>( text, c_parse<Real>( text ) );
		}

		// The decimal point a long way from the digits on both sides
		check<Real>( "1" + std::string( 2100, '0' ) + "e-2100", Real( 1 ) );
		check<Real>( "0." + std::string( 2100, '0' ) + "1e2101", Real( 1 ) );

		// Rounding up past the largest finite value
		auto const max_text = exact_text(
		  static_cast<std::uint64_t>( limits::max( ) /
		                              std::ldexp( Real( 1 ), limits::max_exponent -
		                                                       limits::digits ) ),
		  limits::max_exponent - limits::digits );
		check<Real>( max_text, limits::max( ) );
		check<Real>( max_text + ".1", limits::max( ) );
	}

#if defined( __cpp_lib_to_chars ) and __cpp_lib_to_chars >= 201611L
	/// Random long digit strings, compared with std::from_chars, which is also
	/// correctly rounded
	template<typename Real>
	void random_long_digits( ) {
		auto engine = std::mt19937_64( 7 );
		auto digit = [&] { return static_cast<char>( '0' + engine( ) % 10U ); };
		for( int n = 0; n < 3000; ++n ) {
			auto const length = 20 + static_cast<int>( engine( ) % 900U );
			std::string text( 1, static_cast<char>( '1' + engine( ) % 9U ) );
			auto const point =
			  static_cast<int>( engine( ) % static_cast<unsigned>( length ) );
			for( int d = 1; d < length; ++d ) {
				if( d == point ) {
					text += '.';
				}
				text += digit( );
			}
			auto const range = 2 * std::numeric_limits<Real>::max_exponent10 + 60;
			auto const exponent =
			  static_cast<int>( engine( ) % static_cast<unsigned>( range ) ) -
			  range / 2 - point;
			text += 'e' + std::to_string( exponent );
			Real expected{ };
			auto const r =
			  std::from_chars( text.data( ), text.data( ) + text.size( ), expected );
			if( r.ec != std::errc{ } ) {
				// Out of range: from_chars leaves expected untouched
				continue;
			}
			check<Real>( text, expected );
		}
	}
#endif
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	halfway_points<double>( );
	halfway_points<float>( );
	limits_and_zeros<double>( );
	limits_and_zeros<float>( );
#if defined( __cpp_lib_to_chars ) and __cpp_lib_to_chars >= 201611L
	random_long_digits<double>( );
	random_long_digits<float>( );
#endif
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

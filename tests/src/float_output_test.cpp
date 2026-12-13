// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Floating point output in every format.  CMake builds this twice, with and
// without the AVX-512 IFMA number text (DAW_JSON_FIXED_IFMA=0), and both have
// to give the same text
//

#include "defines.h"

#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <charconv>
#include <cstdint>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <string_view>
#include <system_error>

namespace {
	namespace options = daw::json::options;
	using options::FPOutputFormat;
	constexpr unsigned no_precision = daw::max_value<unsigned>;

	template<FPOutputFormat Format, unsigned Precision = no_precision,
	         typename T>
	std::string out( T value ) {
		return daw::json::to_json<
		  daw::json::json_fp_no_name<T, Format, Precision>>( value );
	}

	template<typename T>
	bool same_bits( T a, T b ) {
		return std::memcmp( &a, &b, sizeof( T ) ) == 0;
	}

	/// The shortest scientific digits from std::to_chars, written the way
	/// this library does: no '+' and no leading zeroes in the exponent
	template<typename T>
	std::string std_scientific( T value ) {
		char buff[64];
		auto const r =
		  std::to_chars( buff, buff + sizeof( buff ), value,
		                 std::chars_format::scientific );
		daw_ensure( r.ec == std::errc{ } );
		auto text = std::string( buff, r.ptr );
		auto const e = text.find( 'e' );
		auto mantissa = text.substr( 0, e );
		auto exponent = text.substr( e + 1 );
		bool const negative = exponent[0] == '-';
		exponent.erase( 0, 1 );
		exponent.erase( 0, std::min( exponent.find_first_not_of( '0' ),
		                             exponent.size( ) - 1 ) );
		return mantissa + 'e' + ( negative ? "-" : "" ) + exponent;
	}

	/// Each format gives text that parses back to the same value, and
	/// Scientific gives the shortest digits
	template<typename T>
	void check_value( T value ) {
		auto const sci = out<FPOutputFormat::Scientific>( value );
		daw_ensure( sci == std_scientific( value ) );
		for( auto const &text : { out<FPOutputFormat::Auto>( value ), sci,
		                          out<FPOutputFormat::Decimal>( value ),
		                          out<FPOutputFormat::Minimum>( value ) } ) {
			auto const parsed = daw::json::from_json<T>( text );
			// Negative zero keeps its sign by default
			daw_ensure( same_bits( parsed, value ) );
		}
	}

	/// Every power of two, normal and subnormal, which is where dragonbox
	/// takes its shorter interval paths
	template<typename T, typename Bits>
	void powers_of_two( ) {
		constexpr int mantissa_bits = std::numeric_limits<T>::digits - 1;
		constexpr Bits max_exponent_field =
		  ( Bits{ 1 } << ( sizeof( T ) * 8 - 1 - mantissa_bits ) ) - 2;
		for( Bits e = 1; e <= max_exponent_field; ++e ) {
			auto const bits = e << mantissa_bits;
			T value;
			std::memcpy( &value, &bits, sizeof( T ) );
			check_value( value );
			check_value( -value );
		}
		for( int n = 0; n < mantissa_bits; ++n ) {
			auto const bits = Bits{ 1 } << n;
			T value;
			std::memcpy( &value, &bits, sizeof( T ) );
			check_value( value );
		}
	}

	/// Values with every count of significant digits, and random bit patterns
	template<typename T, typename Bits>
	void digit_counts_and_random( ) {
		constexpr std::string_view digits = "12345678901234567";
		for( std::size_t n = 1; n <= std::numeric_limits<T>::max_digits10; ++n ) {
			for( auto const exponent : { "", "e-5", "e-30", "e5", "e30" } ) {
				auto const fraction = std::string( digits.substr( 1, n - 1 ) );
				auto const text = ( fraction.empty( ) ? "1" : "1." + fraction ) +
				                  std::string( exponent );
				check_value( daw::json::from_json<T>( text ) );
			}
		}
		auto engine = std::mt19937_64( 1234 );
		for( int n = 0; n < 100000; ++n ) {
			auto const bits = static_cast<Bits>( engine( ) );
			T value;
			std::memcpy( &value, &bits, sizeof( T ) );
			if( value != value or value - value != T{ 0 } ) {
				continue; // NaN or infinity
			}
			check_value( value );
		}
	}

	/// The text of each format, for exponents of each size and sign and for
	/// zero runs longer than the local buffers
	void exact_text( ) {
		using F = FPOutputFormat;
		// Scientific exponents of one, two and three digits, both signs
		daw_ensure( out<F::Scientific>( 3.0 ) == "3e0" );
		daw_ensure( out<F::Scientific>( 1.5 ) == "1.5e0" );
		daw_ensure( out<F::Scientific>( 1e20 ) == "1e20" );
		daw_ensure( out<F::Scientific>( 1.5e-7 ) == "1.5e-7" );
		daw_ensure( out<F::Scientific>( 1e300 ) == "1e300" );
		daw_ensure( out<F::Scientific>( -2.5e-300 ) == "-2.5e-300" );
		daw_ensure( out<F::Scientific>( 5e-324 ) == "5e-324" );
		daw_ensure( out<F::Scientific>( 1.7976931348623157e308 ) ==
		            "1.7976931348623157e308" );
		daw_ensure( out<F::Scientific>( 3.4028235e38f ) == "3.4028235e38" );
		daw_ensure( out<F::Scientific>( 1e-45f ) == "1e-45" );

		// Auto is fixed from 1e-4 up to 7 whole digits
		daw_ensure( out<F::Auto>( 0.0001 ) == "0.0001" );
		daw_ensure( out<F::Auto>( 1e-5 ) == "0.00001" );
		daw_ensure( out<F::Auto>( 1.5e-7 ) == "1.5e-7" );
		daw_ensure( out<F::Auto>( 123456.0 ) == "123456" );
		daw_ensure( out<F::Auto>( 1234567.0 ) == "1.234567e6" );
		daw_ensure( out<F::Auto>( 1e20 ) == "1e20" );

		// Zero runs of more than 8 and more than 32
		daw_ensure( out<F::Decimal>( 1e20 ) == "100000000000000000000.0" );
		daw_ensure( out<F::Decimal>( 1e40 ) ==
		            "1" + std::string( 40, '0' ) + ".0" );
		daw_ensure( out<F::Minimum>( 1e40 ) == "1" + std::string( 40, '0' ) );
		daw_ensure( out<F::Decimal>( 1.5e-7 ) == "0.00000015" );
		daw_ensure( out<F::Decimal>( 1e-40 ) == "0." + std::string( 39, '0' ) + "1" );
		daw_ensure( out<F::Decimal>( -2.5e-300 ) ==
		            "-0." + std::string( 299, '0' ) + "25" );
		daw_ensure( out<F::Decimal>( 1.7976931348623157e308 ) ==
		            "17976931348623157" + std::string( 292, '0' ) + ".0" );

		// Precision pads Decimal's fraction, and rounds what is below it
		daw_ensure( out<F::Decimal, 5>( 1.5 ) == "1.50000" );
		daw_ensure( out<F::Decimal, 5>( 0.0001 ) == "0.00010" );
		daw_ensure( out<F::Decimal, 5>( 1e40 ) ==
		            "1" + std::string( 40, '0' ) + ".00000" );
		daw_ensure( out<F::Decimal, 5>( 1.5e-7 ) == "0.00000" );
		daw_ensure( out<F::Decimal, 40>( 0.5 ) == "0.5" + std::string( 39, '0' ) );
		daw_ensure( out<F::Scientific, 2>( 1.5 ) == "1.50e0" );
		daw_ensure( out<F::Scientific, 2>( 1.7976931348623157e308 ) ==
		            "1.80e308" );
		daw_ensure( out<F::Scientific, 2>( 5e-324 ) == "5.00e-324" );
		daw_ensure( out<F::Scientific, 2>( -1.5 ) == "-1.50e0" );
		daw_ensure( out<F::Decimal, 2>( 1.25 ) == "1.25" );
		daw_ensure( out<F::Decimal, 40>( 1.5 ) == "1.5" + std::string( 39, '0' ) );
		daw_ensure( out<F::Decimal, 2>( 1e-10 ) == "0.00" );
		daw_ensure( out<F::Decimal, 0>( 1e20 ) == "100000000000000000000" );
		daw_ensure( out<F::Decimal, 0>( 0.0 ) == "0" );
		daw_ensure( out<F::Decimal, 3>( 0.0 ) == "0.000" );

		// Rounding to a precision: ties go to even, and carries add a digit
		daw_ensure( out<F::Auto, 3>( 1.125 ) == "1.12" );
		daw_ensure( out<F::Auto, 3>( 1.375 ) == "1.38" );
		daw_ensure( out<F::Auto, 2>( 9.99 ) == "10" );
		daw_ensure( out<F::Auto, 0>( 1.5 ) == "2" );
		daw_ensure( out<F::Decimal, 2>( 0.125 ) == "0.12" );
		daw_ensure( out<F::Decimal, 2>( 0.375 ) == "0.38" );
		daw_ensure( out<F::Decimal, 2>( 0.126 ) == "0.13" );
		daw_ensure( out<F::Decimal, 2>( 0.124 ) == "0.12" );
		daw_ensure( out<F::Scientific, 0>( 3.0 ) == "3e0" );
		daw_ensure( out<F::Scientific, 0>( -2.5 ) == "-2e0" );
		daw_ensure( out<F::Scientific, 3>( 9.9996 ) == "1.000e1" );

		// Scientific precision past the digits a significand holds,
		// max_digits10, is padded with zeroes
		daw_ensure( out<F::Scientific, 16>( 1.5 ) == "1.5000000000000000e0" );
		daw_ensure( out<F::Scientific, 18>( 1.5 ) == "1.500000000000000000e0" );
		daw_ensure( out<F::Scientific, 25>( 1.5 ) ==
		            "1.5000000000000000000000000e0" );
		daw_ensure( out<F::Scientific, 25>( -1.7976931348623157e308 ) ==
		            "-1.7976931348623157000000000e308" );
		daw_ensure( out<F::Scientific, 9>( 1.5f ) == "1.500000000e0" );
		daw_ensure( out<F::Scientific, 12>( 3.4028235e38f ) ==
		            "3.402823500000e38" );
	}

	/// NaN and infinity are errors unless the mapping allows them as strings
	void nan_and_infinity( ) {
		constexpr double nan = std::numeric_limits<double>::quiet_NaN( );
		constexpr double inf = std::numeric_limits<double>::infinity( );
		using allow_both = daw::json::json_number_no_name<
		  double, options::number_opt( options::LiteralAsStringOpt::Maybe,
		                               options::JsonNumberErrors::AllowNanInf )>;
		daw_ensure( daw::json::to_json<allow_both>( nan ) == R"("NaN")" );
		daw_ensure( daw::json::to_json<allow_both>( inf ) == R"("Infinity")" );
		daw_ensure( daw::json::to_json<allow_both>( -inf ) == R"("-Infinity")" );
		daw_ensure( daw::json::to_json<allow_both>( 1.5 ) == "1.5" );

#if defined( DAW_USE_EXCEPTIONS )
		using allow_nan = daw::json::json_number_no_name<
		  double, options::number_opt( options::LiteralAsStringOpt::Maybe,
		                               options::JsonNumberErrors::AllowNaN )>;
		using allow_inf = daw::json::json_number_no_name<
		  double, options::number_opt( options::LiteralAsStringOpt::Maybe,
		                               options::JsonNumberErrors::AllowInf )>;
		auto const error = [&]( auto mapping, double value ) {
			try {
				(void)daw::json::to_json<decltype( mapping )>( value );
			} catch( daw::json::json_exception const &jex ) {
				return jex.reason_type( );
			}
			return daw::json::ErrorReason::Unknown;
		};
		using daw::json::ErrorReason;
		daw_ensure( daw::json::to_json<allow_nan>( nan ) == R"("NaN")" );
		daw_ensure( daw::json::to_json<allow_inf>( -inf ) == R"("-Infinity")" );
		daw_ensure( error( allow_nan{ }, inf ) == ErrorReason::NumberIsInf );
		daw_ensure( error( allow_inf{ }, nan ) == ErrorReason::NumberIsNaN );
		using default_number = daw::json::json_number_no_name<double>;
		daw_ensure( error( default_number{ }, nan ) == ErrorReason::NumberIsNaN );
		daw_ensure( error( default_number{ }, -inf ) == ErrorReason::NumberIsInf );
#endif
	}

	template<options::NegativeZeroOutput Zero, FPOutputFormat Format,
	         unsigned Precision = no_precision, typename T>
	std::string out_zero( T value ) {
		return daw::json::to_json<daw::json::json_fp_no_name<
		  T, Format, Precision, options::fp_opt( Zero )>>( value );
	}

	/// Negative zero is -0.0 by default, with options for 0 and -0.  The sign
	/// is that of the value, so negative values rounded to zero at a precision
	/// are written the same way.  Positive zero is unchanged by the option
	template<typename T>
	void negative_zero( ) {
		using Z = options::NegativeZeroOutput;
		using F = FPOutputFormat;
		T const nz = -T( 0 );
		T const pz = T( 0 );
		// Default
		daw_ensure( out<F::Auto>( nz ) == "-0.0" );
		daw_ensure( out<F::Scientific>( nz ) == "-0.0" );
		daw_ensure( out<F::Decimal>( nz ) == "-0.0" );
		daw_ensure( out<F::Minimum>( nz ) == "-0.0" );
		daw_ensure( out<F::Auto, 3>( nz ) == "-0.0" );
		daw_ensure( out<F::Scientific, 2>( nz ) == "-0.0" );
		daw_ensure( out<F::Decimal, 3>( nz ) == "-0.000" );
		daw_ensure( out<F::Decimal, 0>( nz ) == "-0" );
		daw_ensure( out<F::Decimal, 2>( T( -0.0001 ) ) == "-0.00" );
		daw_ensure( daw::json::to_json( nz ) == "-0.0" );
		daw_ensure( daw::json::to_json<daw::json::json_number_no_name<T>>( nz ) ==
		            "-0.0" );
		// Zero
		daw_ensure( out_zero<Z::Zero, F::Auto>( nz ) == "0" );
		daw_ensure( out_zero<Z::Zero, F::Scientific>( nz ) == "0" );
		daw_ensure( out_zero<Z::Zero, F::Decimal>( nz ) == "0.0" );
		daw_ensure( out_zero<Z::Zero, F::Minimum>( nz ) == "0" );
		daw_ensure( out_zero<Z::Zero, F::Decimal, 3>( nz ) == "0.000" );
		daw_ensure( out_zero<Z::Zero, F::Decimal, 2>( T( -0.0001 ) ) == "0.00" );
		// MinusZero
		daw_ensure( out_zero<Z::MinusZero, F::Auto>( nz ) == "-0" );
		daw_ensure( out_zero<Z::MinusZero, F::Scientific>( nz ) == "-0" );
		daw_ensure( out_zero<Z::MinusZero, F::Decimal>( nz ) == "-0.0" );
		daw_ensure( out_zero<Z::MinusZero, F::Minimum>( nz ) == "-0" );
		daw_ensure( out_zero<Z::MinusZero, F::Decimal, 3>( nz ) == "-0.000" );
		// json_number takes it through number_opt
		daw_ensure(
		  daw::json::to_json<daw::json::json_number_no_name<
		    T, options::number_opt( Z::MinusZero )>>( nz ) == "-0" );
		daw_ensure( daw::json::to_json<daw::json::json_number_no_name<
		              T, options::number_opt( Z::Zero )>>( nz ) == "0" );
		// Positive zero and other values are unaffected
		for( auto const &text :
		     { out_zero<Z::MinusZeroPointZero, F::Auto>( pz ),
		       out_zero<Z::Zero, F::Auto>( pz ),
		       out_zero<Z::MinusZero, F::Auto>( pz ) } ) {
			daw_ensure( text == "0" );
		}
		daw_ensure( out_zero<Z::Zero, F::Auto>( T( -1.5 ) ) == "-1.5" );
		// Every spelling parses back to negative zero, except 0
		for( auto const &text : { out<F::Auto>( nz ),
		                          out_zero<Z::MinusZero, F::Auto>( nz ),
		                          out<F::Decimal, 3>( nz ) } ) {
			daw_ensure( same_bits( daw::json::from_json<T>( text ), nz ) );
		}
		static_assert( [] {
			char buff[16]{ };
			char const *const last =
			  daw::json::to_json( -T( 0 ), static_cast<char *>( buff ) );
			return std::string_view(
			         buff, static_cast<std::size_t>( last - buff ) ) == "-0.0";
		}( ) );
	}
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	exact_text( );
	nan_and_infinity( );
	negative_zero<double>( );
	negative_zero<float>( );
	powers_of_two<double, std::uint64_t>( );
	powers_of_two<float, std::uint32_t>( );
	digit_counts_and_random<double, std::uint64_t>( );
	digit_counts_and_random<float, std::uint32_t>( );
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

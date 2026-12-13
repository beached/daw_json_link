// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Output of the floating point types other than float and double:
// std::float16_t and std::bfloat16_t, std::float32_t and std::float64_t, x87
// long double, std::float128_t and __float128: their text in each format,
// and round trips alone, in arrays and in classes, with from_json and
// from_json_simd.  The 16 bit, long double and
// binary128 types go through Ryu generic 128.  libstdc++'s to_chars for some
// of these gives wrong last digits, from the same upstream Ryu code, so the
// expected text below was checked against glibc's exactly rounded printf
//

#include "defines.h"

#include <daw/json/daw_from_json_simd.h>
#include <daw/json/daw_json_link.h>
#include <daw/third_party/ryu/ryu_generic_128.h>

#include <daw/daw_ensure.h>

#include <cstdint>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <vector>

#if __has_include( <stdfloat>)
#include <stdfloat>
#endif

// __float128 with the numeric_limits these tests use
#if defined( __SIZEOF_FLOAT128__ ) and not defined( _MSC_VER ) and \
  defined( __GLIBCXX__ )
#define DAW_TEST_GNU_FLOAT128
#endif

/// A value as a member, next to an array of values
template<typename T>
struct Doc {
	T value;
	std::vector<T> values;
};

namespace daw::json {
	template<typename T>
	struct json_data_contract<Doc<T>> {
		static constexpr char const value[] = "value";
		static constexpr char const values[] = "values";
		using type =
		  json_member_list<json_number<value, T>, json_array<values, T>>;

		static constexpr auto to_json_data( Doc<T> const &d ) {
			return std::forward_as_tuple( d.value, d.values );
		}
	};
} // namespace daw::json

namespace {
	namespace options = daw::json::options;
	using options::FPOutputFormat;
	using F = FPOutputFormat;
	constexpr unsigned no_precision = daw::max_value<unsigned>;

	template<FPOutputFormat Format, unsigned Precision = no_precision,
	         typename T>
	std::string out( T value ) {
		return daw::json::to_json<
		  daw::json::json_fp_no_name<T, Format, Precision>>( value );
	}

#if defined( DAW_HAS_INT128 )
	/// The bytes holding the value; x87 long double has 6 padding bytes
	template<typename T>
	constexpr std::size_t value_bytes =
	  daw::ryu_generic_128::format_v<T> == daw::ryu_generic_128::real_format::x87
	    ? 10
	    : sizeof( T );

	template<typename T>
	bool same_bits( T a, T b ) {
		return std::memcmp( &a, &b, value_bytes<T> ) == 0;
	}

	template<typename T>
	bool is_finite( T v ) {
		return v == v and not( v == std::numeric_limits<T>::infinity( ) ) and
		       not( v == -std::numeric_limits<T>::infinity( ) );
	}

	/// Negative zero keeps its sign by default, so the bits must match
	template<typename T>
	bool same_value( T a, T b ) {
		return same_bits( a, b );
	}

	/// Each format gives text that parses back to the same value
	template<typename T>
	void check_round_trip( T value ) {
		for( auto const &text :
		     { out<F::Auto>( value ), out<F::Scientific>( value ),
		       out<F::Decimal>( value ), out<F::Minimum>( value ) } ) {
			auto const parsed = daw::json::from_json<T>( text );
			if( not same_value( parsed, value ) ) {
				daw_ensure_error( true, "Round trip failed for " + text );
			}
		}
	}

	template<typename T>
	void ensure_same( std::vector<T> const &parsed,
	                  std::vector<T> const &expected, char const *what ) {
		daw_ensure( parsed.size( ) == expected.size( ) );
		for( std::size_t n = 0; n < expected.size( ); ++n ) {
			if( not same_value( parsed[n], expected[n] ) ) {
				daw_ensure_error( true, std::string( what ) + ": value " +
				                          std::to_string( n ) + " differs" );
			}
		}
	}

	template<typename T>
	void ensure_same( std::vector<Doc<T>> const &parsed,
	                  std::vector<Doc<T>> const &expected, char const *what ) {
		daw_ensure( parsed.size( ) == expected.size( ) );
		for( std::size_t n = 0; n < expected.size( ); ++n ) {
			if( not same_value( parsed[n].value, expected[n].value ) ) {
				daw_ensure_error( true, std::string( what ) + ": member " +
				                          std::to_string( n ) + " differs" );
			}
			ensure_same( parsed[n].values, expected[n].values, what );
		}
	}

	/// The values in a JSON array, and as members and array elements of
	/// classes, parse back with from_json and from_json_simd
	template<typename T>
	void document_round_trip( std::vector<T> const &values ) {
		auto const text = daw::json::to_json_array( values );
		ensure_same( daw::json::from_json_array<T>( text ), values,
		             "from_json_array" );

		auto docs = std::vector<Doc<T>>( );
		for( std::size_t n = 0; n < values.size( ); n += 4 ) {
			auto const first = values.begin( ) + static_cast<std::ptrdiff_t>( n );
			auto const last =
			  values.begin( ) +
			  static_cast<std::ptrdiff_t>( std::min( n + 4, values.size( ) ) );
			docs.push_back( Doc<T>{ *first, std::vector<T>( first + 1, last ) } );
		}
		auto const doc_text = daw::json::to_json_array( docs );
		ensure_same( daw::json::from_json_array<Doc<T>>( doc_text ), docs,
		             "from_json_array of classes" );
#if defined( DAW_HAS_SIMD )
		ensure_same(
		  daw::json::experimental::from_json_simd<std::vector<T>>( text ), values,
		  "from_json_simd" );
		ensure_same( daw::json::experimental::from_json_simd<std::vector<Doc<T>>>(
		               doc_text ),
		             docs, "from_json_simd of classes" );
#endif
	}

	/// Each value alone in every format, and all of them in documents
	template<typename T>
	void round_trips( std::vector<T> const &values ) {
		for( auto const &value : values ) {
			check_round_trip( value );
		}
		document_round_trip( values );
	}

	/// Every finite value of a 16 bit type
	template<typename T>
	std::vector<T> all_16_bit_values( ) {
		auto result = std::vector<T>( );
		for( std::uint32_t b = 0; b < 0x1'0000U; ++b ) {
			auto const bits = static_cast<std::uint16_t>( b );
			T value;
			std::memcpy( &value, &bits, sizeof( T ) );
			if( is_finite( value ) ) {
				result.push_back( value );
			}
		}
		return result;
	}

	/// Powers of two, normal and subnormal, which take the shorter interval
	/// paths, the largest value, and random bit patterns, with x87's integer
	/// bit set to match the exponent
	template<typename T>
	std::vector<T> wide_values( int random_count ) {
		auto result = std::vector<T>( );
		auto value = std::numeric_limits<T>::denorm_min( );
		auto const max = std::numeric_limits<T>::max( );
		while( true ) {
			result.push_back( value );
			result.push_back( T( -value ) );
			if( value > max / T( 2 ) ) {
				break;
			}
			value = value * T( 2 );
		}
		result.push_back( max );

		auto engine = std::mt19937_64( 1234 );
		for( int n = 0; n < random_count; ++n ) {
			unsigned char bytes[sizeof( T )]{ };
			for( std::size_t i = 0; i < value_bytes<T>; i += 8 ) {
				auto const r = engine( );
				std::memcpy( bytes + i, &r,
				             std::min<std::size_t>( 8, value_bytes<T> - i ) );
			}
			if constexpr( value_bytes<T> == 10 ) {
				bool const exponent_zero = bytes[8] == 0 and ( bytes[9] & 0x7FU ) == 0;
				bytes[7] = static_cast<unsigned char>(
				  exponent_zero ? bytes[7] & 0x7FU : bytes[7] | 0x80U );
			}
			T v;
			std::memcpy( &v, bytes, sizeof( T ) );
			if( is_finite( v ) ) {
				result.push_back( v );
			}
		}
		return result;
	}

#if defined( __STDCPP_FLOAT16_T__ )
	void float16_text( ) {
		using T = std::float16_t;
		daw_ensure( out<F::Scientific>( T( 0.1f ) ) == "1e-1" );
		daw_ensure( out<F::Auto>( T( 0.1f ) ) == "0.1" );
		daw_ensure( out<F::Scientific>( T( 65504.0f ) ) == "6.55e4" );
		daw_ensure( out<F::Auto>( T( 65504.0f ) ) == "65500" );
		daw_ensure( out<F::Decimal>( T( 65504.0f ) ) == "65500.0" );
		daw_ensure( out<F::Scientific>( std::numeric_limits<T>::denorm_min( ) ) ==
		            "6e-8" );
		daw_ensure( out<F::Decimal>( std::numeric_limits<T>::denorm_min( ) ) ==
		            "0.00000006" );
		// 2^-6: the nearest 4 digits, 0.01562, is below the narrower lower
		// half of the interval at a binade boundary
		daw_ensure( out<F::Scientific>( T( 0.015625f ) ) == "1.563e-2" );
		daw_ensure( out<F::Scientific>( T( -1.5f ) ) == "-1.5e0" );
		daw_ensure( out<F::Decimal, 2>( T( 0.125f ) ) == "0.12" );
		daw_ensure( out<F::Scientific, 6>( T( 1.5f ) ) == "1.500000e0" );
		daw_ensure( out<F::Decimal>( T( 0.0f ) ) == "0.0" );
		daw_ensure( out<F::Auto>( T( -0.0f ) ) == "-0.0" );
		daw_ensure( out<F::Decimal, 3>( T( -0.0f ) ) == "-0.000" );
	}
#endif

#if defined( __STDCPP_BFLOAT16_T__ )
	void bfloat16_text( ) {
		using T = std::bfloat16_t;
		daw_ensure( out<F::Scientific>( T( 0.1f ) ) == "1e-1" );
		daw_ensure( out<F::Scientific>( std::numeric_limits<T>::max( ) ) ==
		            "3.39e38" );
		// Upstream Ryu rounds 0 up to 1e-40 here
		daw_ensure( out<F::Scientific>( std::numeric_limits<T>::denorm_min( ) ) ==
		            "9e-41" );
		// 962560: upstream Ryu treats the dropped 560 as a tie and gives 9.62e5
		daw_ensure( out<F::Scientific>( T( 962560.0f ) ) == "9.63e5" );
		daw_ensure( out<F::Auto>( T( 962560.0f ) ) == "963000" );
	}
#endif

#endif

	/// std::float32_t and std::float64_t write as float and double, without
	/// needing daw::uint128_t
	void float32_64_text( ) {
#if defined( __STDCPP_FLOAT32_T__ )
		daw_ensure( out<F::Scientific>( std::float32_t( 0.1f ) ) == "1e-1" );
		daw_ensure( out<F::Scientific>( std::numeric_limits<std::float32_t>::max( ) ) ==
		            "3.4028235e38" );
		daw_ensure( out<F::Auto, 3>( std::float32_t( 1.125f ) ) == "1.12" );
#endif
#if defined( __STDCPP_FLOAT64_T__ )
		daw_ensure( out<F::Scientific>( std::float64_t( 0.1 ) ) == "1e-1" );
		daw_ensure( out<F::Scientific>( std::float64_t( 5e-324 ) ) == "5e-324" );
#endif
	}

#if defined( DAW_HAS_INT128 )
	void long_double_text( ) {
		using T = long double;
		daw_ensure( out<F::Scientific>( 0.1L ) == "1e-1" );
		daw_ensure( out<F::Auto>( 0.1L ) == "0.1" );
		if constexpr( daw::ryu_generic_128::format_v<T> ==
		              daw::ryu_generic_128::real_format::x87 ) {
			daw_ensure( out<F::Scientific>( 1.0L / 3 ) ==
			            "3.3333333333333333334e-1" );
			daw_ensure( out<F::Auto>( 1.0L / 3 ) == "0.33333333333333333334" );
			daw_ensure( out<F::Scientific>( std::numeric_limits<T>::max( ) ) ==
			            "1.189731495357231765e4932" );
			daw_ensure( out<F::Minimum>( std::numeric_limits<T>::max( ) ) ==
			            "1189731495357231765" + std::string( 4914, '0' ) );
			daw_ensure( out<F::Scientific>( std::numeric_limits<T>::denorm_min( ) ) ==
			            "4e-4951" );
			daw_ensure( out<F::Decimal>( std::numeric_limits<T>::denorm_min( ) ) ==
			            "0." + std::string( 4950, '0' ) + "4" );
			// 76167633843387101634560: upstream Ryu gives ...634e3
			daw_ensure( out<F::Scientific>( 7.6167633843387101635e22L ) ==
			            "7.6167633843387101635e22" );
			daw_ensure( out<F::Minimum>( 7.6167633843387101635e22L ) ==
			            "76167633843387101635000" );
			// Four digit exponents
			daw_ensure( out<F::Scientific>( -1e-4000L ) == "-1e-4000" );
			daw_ensure( out<F::Auto>( 1e4000L ) == "1e4000" );
			daw_ensure( out<F::Decimal>( 1e40L ) == "1" + std::string( 40, '0' ) + ".0" );
			// Precision
			daw_ensure( out<F::Scientific, 2>( 1.0L / 3 ) == "3.33e-1" );
			daw_ensure( out<F::Scientific, 40>( 1.5L ) ==
			            "1.5" + std::string( 39, '0' ) + "e0" );
			daw_ensure( out<F::Scientific, 3>( std::numeric_limits<T>::max( ) ) ==
			            "1.190e4932" );
			daw_ensure( out<F::Auto, 3>( 1.125L ) == "1.12" );
			daw_ensure( out<F::Decimal, 5>( 1.0L / 3 ) == "0.33333" );
			daw_ensure( out<F::Decimal, 25>( 1.0L / 3 ) ==
			            "0.33333333333333333334" + std::string( 5, '0' ) );
		}
	}

#if defined( __STDCPP_FLOAT128_T__ )
	void float128_text( ) {
		using T = std::float128_t;
		daw_ensure( out<F::Scientific>( T( 1 ) / 10 ) == "1e-1" );
		daw_ensure( out<F::Scientific>( T( 1 ) / 3 ) ==
		            "3.333333333333333333333333333333333e-1" );
		daw_ensure( out<F::Scientific>( std::numeric_limits<T>::max( ) ) ==
		            "1.189731495357231765085759326628007e4932" );
		daw_ensure( out<F::Scientific>( std::numeric_limits<T>::denorm_min( ) ) ==
		            "6e-4966" );
		// upstream Ryu gives ...266e37
		auto const tie_like =
		  daw::json::from_json<T>( "-3.3408965120253934536586158948131267e37" );
		daw_ensure( out<F::Scientific>( tie_like ) ==
		            "-3.3408965120253934536586158948131267e37" );
		// 35 digits around the point use the wide fixed notation buffers
		auto const third = T( 10'000'000'000LL ) / 3;
		daw_ensure( out<F::Scientific>( third ) ==
		            "3.3333333333333333333333333333333335e9" );
		daw_ensure( out<F::Decimal>( third ) ==
		            "3333333333.3333333333333333333333335" );
		daw_ensure( out<F::Decimal, 30>( third ) ==
		            "3333333333.3333333333333333333333335" + std::string( 5, '0' ) );
		daw_ensure( out<F::Decimal, 40>( T( 1 ) / 3 ) ==
		            "0.3333333333333333333333333333333333000000" );
		daw_ensure( out<F::Scientific, 3>( std::numeric_limits<T>::max( ) ) ==
		            "1.190e4932" );
	}
#endif

#if defined( DAW_TEST_GNU_FLOAT128 )
	/// __float128 is binary128 like std::float128_t, a distinct type that is
	/// not std::is_floating_point_v in strict modes
	void gnu_float128_text( ) {
		using T = __float128;
		daw_ensure( out<F::Scientific>( T( 1 ) / 10 ) == "1e-1" );
		daw_ensure( out<F::Auto>( T( 1 ) / 10 ) == "0.1" );
		daw_ensure( out<F::Scientific>( T( 1 ) / 3 ) ==
		            "3.333333333333333333333333333333333e-1" );
		daw_ensure( out<F::Scientific>( std::numeric_limits<T>::max( ) ) ==
		            "1.189731495357231765085759326628007e4932" );
		daw_ensure( out<F::Scientific>( std::numeric_limits<T>::denorm_min( ) ) ==
		            "6e-4966" );
		daw_ensure( out<F::Scientific, 3>( T( 1 ) / 3 ) == "3.333e-1" );
		daw_ensure( out<F::Decimal, 2>( T( 1 ) / 8 ) == "0.12" );
	}
#endif

	/// NaN and infinity are errors unless the mapping allows them as strings
	template<typename T>
	void nan_and_infinity( ) {
		constexpr T nan = std::numeric_limits<T>::quiet_NaN( );
		constexpr T inf = std::numeric_limits<T>::infinity( );
		using allow_both = daw::json::json_number_no_name<
		  T, options::number_opt( options::LiteralAsStringOpt::Maybe,
		                          options::JsonNumberErrors::AllowNanInf )>;
		daw_ensure( daw::json::to_json<allow_both>( nan ) == R"("NaN")" );
		daw_ensure( daw::json::to_json<allow_both>( inf ) == R"("Infinity")" );
		daw_ensure( daw::json::to_json<allow_both>( T( -inf ) ) == R"("-Infinity")" );
		daw_ensure( daw::json::to_json<allow_both>( T( 1.5f ) ) == "1.5" );
#if defined( DAW_USE_EXCEPTIONS )
		auto const error = []( T value ) {
			try {
				(void)daw::json::to_json<daw::json::json_number_no_name<T>>( value );
			} catch( daw::json::json_exception const &jex ) {
				return jex.reason_type( );
			}
			return daw::json::ErrorReason::Unknown;
		};
		daw_ensure( error( nan ) == daw::json::ErrorReason::NumberIsNaN );
		daw_ensure( error( T( -inf ) ) == daw::json::ErrorReason::NumberIsInf );
#endif
	}

	// to_decimal is a constant expression
	constexpr bool decimal_is( daw::ryu_generic_128::floating_decimal_128 fd,
	                           std::uint64_t significand, std::int32_t exponent ) {
		return fd.significand == significand and fd.exponent == exponent;
	}
	static_assert( decimal_is( daw::ryu_generic_128::to_decimal( 0.1L ), 1, -1 ) );
	static_assert( decimal_is( daw::ryu_generic_128::to_decimal( 5e-324 ), 5, -324 ) );
#if defined( __STDCPP_FLOAT16_T__ )
	static_assert( decimal_is(
	  daw::ryu_generic_128::to_decimal( std::float16_t( 65504.0f ) ), 655, 2 ) );
#endif
#if defined( __STDCPP_BFLOAT16_T__ )
	static_assert( decimal_is( daw::ryu_generic_128::to_decimal(
	                             std::numeric_limits<std::bfloat16_t>::denorm_min( ) ),
	                           9, -41 ) );
#endif
#if defined( __STDCPP_FLOAT128_T__ )
	static_assert( decimal_is(
	  daw::ryu_generic_128::to_decimal( std::float128_t( 1 ) / 10 ), 1, -1 ) );
#endif
#endif // DAW_HAS_INT128
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	float32_64_text( );
#if defined( DAW_HAS_INT128 )
	long_double_text( );
	nan_and_infinity<long double>( );
	round_trips( wide_values<long double>( 20000 ) );
#if defined( __STDCPP_FLOAT16_T__ )
	float16_text( );
	nan_and_infinity<std::float16_t>( );
	round_trips( all_16_bit_values<std::float16_t>( ) );
#endif
#if defined( __STDCPP_BFLOAT16_T__ )
	bfloat16_text( );
	nan_and_infinity<std::bfloat16_t>( );
	round_trips( all_16_bit_values<std::bfloat16_t>( ) );
#endif
#if defined( __STDCPP_FLOAT128_T__ )
	float128_text( );
	nan_and_infinity<std::float128_t>( );
	round_trips( wide_values<std::float128_t>( 20000 ) );
#endif
#if defined( DAW_TEST_GNU_FLOAT128 )
	gnu_float128_text( );
	nan_and_infinity<__float128>( );
	round_trips( wide_values<__float128>( 20000 ) );
#endif
#endif // DAW_HAS_INT128
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

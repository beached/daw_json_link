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
// from_json_simd.  The 16 bit types go through Dragonbox, the long double
// and binary128 types through Ryu generic 128.  libstdc++'s to_chars for some
// of these gives wrong last digits, from the same upstream Ryu code, so the
// expected text below was checked against glibc's exactly rounded printf
//

#include "defines.h"

#include <daw/json/daw_from_json_simd.h>
#include <daw/json/daw_json_link.h>
#include <daw/third_party/dragonbox/dragonbox_to_decimal.h>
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
		return v == v and not( v == daw::numeric_limits<T>::infinity( ) ) and
		       not( v == -daw::numeric_limits<T>::infinity( ) );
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
		auto value = daw::numeric_limits<T>::denorm_min( );
		auto const max = daw::numeric_limits<T>::max( );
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
		daw_ensure( out<F::Scientific>( daw::numeric_limits<T>::denorm_min( ) ) ==
		            "6e-8" );
		daw_ensure( out<F::Decimal>( daw::numeric_limits<T>::denorm_min( ) ) ==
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
		daw_ensure( out<F::Scientific>( daw::numeric_limits<T>::max( ) ) ==
		            "3.39e38" );
		// Upstream Ryu rounds 0 up to 1e-40 here
		daw_ensure( out<F::Scientific>( daw::numeric_limits<T>::denorm_min( ) ) ==
		            "9e-41" );
		// 962560: upstream Ryu treats the dropped 560 as a tie and gives 9.62e5
		daw_ensure( out<F::Scientific>( T( 962560.0f ) ) == "9.63e5" );
		daw_ensure( out<F::Auto>( T( 962560.0f ) ) == "963000" );
	}
#endif

	/// std::float32_t and std::float64_t write as float and double, without
	/// needing daw::uint128_t
	void float32_64_text( ) {
#if defined( __STDCPP_FLOAT32_T__ )
		daw_ensure( out<F::Scientific>( std::float32_t( 0.1f ) ) == "1e-1" );
		daw_ensure( out<F::Scientific>( daw::numeric_limits<std::float32_t>::max( ) ) ==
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
			daw_ensure( out<F::Scientific>( daw::numeric_limits<T>::max( ) ) ==
			            "1.189731495357231765e4932" );
			daw_ensure( out<F::Minimum>( daw::numeric_limits<T>::max( ) ) ==
			            "1189731495357231765" + std::string( 4914, '0' ) );
			daw_ensure( out<F::Scientific>( daw::numeric_limits<T>::denorm_min( ) ) ==
			            "4e-4951" );
			daw_ensure( out<F::Decimal>( daw::numeric_limits<T>::denorm_min( ) ) ==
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
			daw_ensure( out<F::Scientific, 3>( daw::numeric_limits<T>::max( ) ) ==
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
		daw_ensure( out<F::Scientific>( daw::numeric_limits<T>::max( ) ) ==
		            "1.189731495357231765085759326628007e4932" );
		daw_ensure( out<F::Scientific>( daw::numeric_limits<T>::denorm_min( ) ) ==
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
		daw_ensure( out<F::Scientific, 3>( daw::numeric_limits<T>::max( ) ) ==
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
		daw_ensure( out<F::Scientific>( daw::numeric_limits<T>::max( ) ) ==
		            "1.189731495357231765085759326628007e4932" );
		daw_ensure( out<F::Scientific>( daw::numeric_limits<T>::denorm_min( ) ) ==
		            "6e-4966" );
		daw_ensure( out<F::Scientific, 3>( T( 1 ) / 3 ) == "3.333e-1" );
		daw_ensure( out<F::Decimal, 2>( T( 1 ) / 8 ) == "0.12" );
	}
#endif
#endif // DAW_HAS_INT128

	/// Exact comparison of a * 2^a2 * 5^a5 with b * 2^b2 * 5^b5, in little
	/// endian 32 bit limbs: an oracle for the shortest digits that needs no
	/// parser and no printf
	class exact_compare {
		using limbs = std::vector<std::uint32_t>;

		static limbs make( std::uint64_t v, int pow2, int pow5 ) {
			auto r = limbs{ static_cast<std::uint32_t>( v ),
			                static_cast<std::uint32_t>( v >> 32U ) };
			for( int n = 0; n < pow5; ++n ) {
				std::uint64_t carry = 0;
				for( auto &l : r ) {
					auto const p = std::uint64_t{ l } * 5U + carry;
					l = static_cast<std::uint32_t>( p );
					carry = p >> 32U;
				}
				if( carry != 0 ) {
					r.push_back( static_cast<std::uint32_t>( carry ) );
				}
			}
			r.insert( r.begin( ), static_cast<std::size_t>( pow2 / 32 ), 0U );
			auto const bits = static_cast<unsigned>( pow2 % 32 );
			if( bits != 0 ) {
				std::uint32_t carry = 0;
				for( auto &l : r ) {
					auto const next = l >> ( 32U - bits );
					l = ( l << bits ) | carry;
					carry = next;
				}
				if( carry != 0 ) {
					r.push_back( carry );
				}
			}
			while( not r.empty( ) and r.back( ) == 0 ) {
				r.pop_back( );
			}
			return r;
		}

	public:
		/// The sign of the difference
		static int compare( std::uint64_t a, int a2, int a5, std::uint64_t b,
		                    int b2, int b5 ) {
			auto const m2 = std::min( a2, b2 );
			auto const m5 = std::min( a5, b5 );
			auto const x = make( a, a2 - m2, a5 - m5 );
			auto const y = make( b, b2 - m2, b5 - m5 );
			if( x.size( ) != y.size( ) ) {
				return x.size( ) < y.size( ) ? -1 : 1;
			}
			for( auto n = x.size( ); n-- > 0; ) {
				if( x[n] != y[n] ) {
					return x[n] < y[n] ? -1 : 1;
				}
			}
			return 0;
		}
	};

	/// A positive finite binary value m * 2^q, and the interval of reals
	/// that round to it: the midpoints to its neighbours, which also round
	/// to it when m is even
	struct binary_value {
		std::uint64_t m;
		int q;
		bool narrow_below; // at a binade boundary the lower neighbour is closer

		/// The sign of c * 10^e - m * 2^q
		int compare_decimal( std::uint64_t c, int e ) const {
			// c * 2^e * 5^e against m * 2^q; negative e moves to the other side
			return e >= 0 ? exact_compare::compare( c, e, e, m, q, 0 )
			              : exact_compare::compare( c, 0, 0, m, q - e, -e );
		}

		/// The sign of c * 10^e - midpoint, as c * 10^(e+2) * 4 against
		/// mid * 2^(q-2), which keeps every exponent integral
		int compare_to_mid( std::uint64_t c, int e, std::uint64_t mid4 ) const {
			// c * 10^e * 4 vs mid4 * 2^q, with mid4 the midpoint in units of 2^(q-2)
			return e >= 0 ? exact_compare::compare( c, e + 2, e, mid4, q, 0 )
			              : exact_compare::compare( c, 2, 0, mid4, q - e, -e );
		}

		bool rounds_here( std::uint64_t c, int e ) const {
			auto const lower = narrow_below ? 4 * m - 1 : 4 * m - 2;
			auto const upper = 4 * m + 2;
			auto const lo = compare_to_mid( c, e, lower );
			auto const hi = compare_to_mid( c, e, upper );
			bool const even = m % 2 == 0;
			return ( lo > 0 or ( even and lo == 0 ) ) and
			       ( hi < 0 or ( even and hi == 0 ) );
		}

		/// The sign of |a * 10^e - v| - |b * 10^e - v| for neighbours b = a + 1:
		/// a is closer below the midpoint (2a + 1) * 10^e / 2
		int compare_neighbours( std::uint64_t a, int e ) const {
			// v against (2a+1) * 10^e / 2: (2a+1) * 2^(e-1) * 5^e vs m * 2^q
			auto const mid_vs_v =
			  e >= 1 ? exact_compare::compare( 2 * a + 1, e - 1, e, m, q, 0 )
			         : exact_compare::compare( 2 * a + 1, 0, e >= 0 ? e : 0, m,
			                                   q - e + 1, e >= 0 ? 0 : -e );
			return -mid_vs_v;
		}
	};

	template<typename T, int ExponentBits, int FractionBits>
	binary_value decode16( std::uint16_t bits ) {
		constexpr int bias = ( 1 << ( ExponentBits - 1 ) ) - 1;
		auto const fraction = bits & ( ( 1U << FractionBits ) - 1U );
		auto const biased =
		  static_cast<int>( ( bits >> FractionBits ) & ( ( 1U << ExponentBits ) - 1U ) );
		if( biased == 0 ) {
			return { fraction, 1 - bias - FractionBits, false };
		}
		return { fraction | ( 1U << FractionBits ), biased - bias - FractionBits,
		         fraction == 0 and biased > 1 };
	}

	int digit_count( std::uint64_t v ) {
		int n = 1;
		while( v >= 10 ) {
			v /= 10;
			++n;
		}
		return n;
	}

	std::uint64_t pow10( int n ) {
		std::uint64_t r = 1;
		while( n-- > 0 ) {
			r *= 10;
		}
		return r;
	}

	/// digits * 10^e must round to v, no decimal with fewer digits may, and
	/// none with as many may be closer; a tie goes to the even digits
	std::string shortest_closest_error( binary_value const &v,
	                                    std::uint64_t digits, int e ) {
		if( digits == 0 or digits % 10 == 0 ) {
			return "significand not normalized";
		}
		if( not v.rounds_here( digits, e ) ) {
			return "does not round trip";
		}
		auto const k = digit_count( digits );
		if( k > 1 ) {
			// The coarser grid points on either side of the result bracket v, or
			// lie between v and the result, inside the interval
			auto const shorter = digits / 10;
			for( auto c : { shorter, shorter + 1 } ) {
				if( c != 0 and v.rounds_here( c, e + 1 ) ) {
					return "not shortest";
				}
			}
		}
		auto const check_closer = [&]( std::uint64_t below, int exp,
		                               std::uint64_t ours_below_is ) {
			// below and below + 1 at exp; ours is one of them
			if( not v.rounds_here( below, exp ) or
			    not v.rounds_here( below + 1, exp ) ) {
				return std::string( );
			}
			auto const c = v.compare_neighbours( below, exp );
			bool const ours_is_below = ours_below_is == 1;
			if( c == 0 ) {
				auto const ours = ours_is_below ? below : below + 1;
				return ours % 2 == 0 ? std::string( ) : std::string( "tie not even" );
			}
			return ( c < 0 ) == ours_is_below ? std::string( )
			                                  : std::string( "not closest" );
		};
		if( auto err = check_closer( digits, e, 1 ); not err.empty( ) ) {
			return err;
		}
		if( digits == pow10( k - 1 ) ) {
			// 10^(k-1) has as many digits as 10^k - 1 one place lower
			auto const below = pow10( k ) - 1;
			if( v.rounds_here( below, e - 1 ) and
			    v.compare_decimal( below, e - 1 ) < 0 ) {
				// below * 10^(e-1) < v: compare distances with ours, 10 * digits
				auto const c = v.compare_neighbours( below, e - 1 );
				if( c < 0 ) {
					return "not closest (one place lower)";
				}
			}
		} else if( auto err = check_closer( digits - 1, e, 0 ); not err.empty( ) ) {
			return err;
		}
		return { };
	}

	/// Every finite non zero value of a 16 bit type has the shortest closest
	/// digits from Dragonbox, which to_json uses, and from Ryu, checked
	/// exactly
	struct decimal16 {
		std::uint64_t significand;
		int exponent;
		bool negative;
	};

	template<typename T, int ExponentBits, int FractionBits>
	void shortest_closest_all( char const *name ) {
		shortest_closest_all<T, ExponentBits, FractionBits>( name, []( T v ) {
			auto const fd = daw::jkj::dragonbox::to_decimal( v );
			return decimal16{ fd.significand, fd.exponent,
			                  daw::jkj::dragonbox::ieee754_bits( v ).is_negative( ) };
		} );
#if defined( DAW_HAS_INT128 )
		shortest_closest_all<T, ExponentBits, FractionBits>( name, []( T v ) {
			auto const fd = daw::ryu_generic_128::to_decimal( v );
			return decimal16{ static_cast<std::uint64_t>( fd.significand ),
			                  fd.exponent, fd.negative };
		} );
#endif
	}

	template<typename T, int ExponentBits, int FractionBits, typename ToDecimal>
	void shortest_closest_all( char const *name, ToDecimal to_decimal ) {
		std::size_t checked = 0;
		for( std::uint32_t b = 0; b < 0x1'0000U; ++b ) {
			auto const bits = static_cast<std::uint16_t>( b );
			auto const magnitude =
			  static_cast<std::uint16_t>( bits & 0x7FFFU );
			if( magnitude == 0 or ( magnitude >> FractionBits ) ==
			                        ( ( 1U << ExponentBits ) - 1U ) ) {
				continue;
			}
			T value;
			std::memcpy( &value, &bits, sizeof( T ) );
			auto const fd = to_decimal( value );
			auto const v = decode16<T, ExponentBits, FractionBits>( magnitude );
			auto err =
			  fd.negative != ( ( bits & 0x8000U ) != 0 )
			    ? std::string( "wrong sign" )
			    : shortest_closest_error( v, static_cast<std::uint64_t>( fd.significand ),
			                              fd.exponent );
			if( not err.empty( ) ) {
				daw_ensure_error( true, std::string( name ) + " bits " +
				                          std::to_string( b ) + ": " + err );
			}
			++checked;
		}
		daw_ensure( checked > 60000 );
	}

	/// The oracle catches wrong digits
	void shortest_closest_oracle( ) {
		// 1.5 = 3 * 2^-1
		auto const one_and_half = binary_value{ 3, -1, false };
		daw_ensure( shortest_closest_error( one_and_half, 15, -1 ).empty( ) );
		daw_ensure( not shortest_closest_error( one_and_half, 151, -2 ).empty( ) );
		daw_ensure( not shortest_closest_error( one_and_half, 16, -1 ).empty( ) );
		// float16 0.1 is 1638 * 2^-14 = 0.0999755859375
		auto const tenth = binary_value{ 1638, -14, false };
		daw_ensure( shortest_closest_error( tenth, 1, -1 ).empty( ) );
		daw_ensure( not shortest_closest_error( tenth, 9998, -5 ).empty( ) );
		// 65504 = 2047 * 2^5: 655e2 rounds here, 6.6e4 and 6.5e4 do not
		auto const max16 = binary_value{ 2047, 5, false };
		daw_ensure( shortest_closest_error( max16, 655, 2 ).empty( ) );
		daw_ensure( not shortest_closest_error( max16, 656, 2 ).empty( ) );
		daw_ensure( not shortest_closest_error( max16, 66, 3 ).empty( ) );
	}

	/// NaN and infinity are errors unless the mapping allows them as strings
	template<typename T>
	void nan_and_infinity( ) {
		constexpr T nan = daw::numeric_limits<T>::quiet_NaN( );
		constexpr T inf = daw::numeric_limits<T>::infinity( );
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

#if defined( DAW_HAS_INT128 )
	constexpr bool check_decimal_length( ) {
		using namespace daw::ryu_generic_128;
		uint128_t power = 1;
		for( unsigned digits = 1; digits <= 38; ++digits ) {
			power *= 10;
			if( decimal_length( power - 1 ) != digits or
			    decimal_length( power ) != digits + 1 or
			    decimal_length( power + 1 ) != digits + 1 ) {
				return false;
			}
		}
		return decimal_length( 0 ) == 1 and decimal_length( 1 ) == 1 and
		       decimal_length( ~uint128_t{ 0 } ) == 39;
	}
	static_assert( check_decimal_length( ) );

	// to_decimal is a constant expression
	constexpr bool decimal_is( daw::ryu_generic_128::floating_decimal_128 fd,
	                           std::uint64_t significand, std::int32_t exponent ) {
		return fd.significand == significand and fd.exponent == exponent;
	}
	// Exact and inexact short decimals, including a carry to a power of ten.
	static_assert( decimal_is( daw::ryu_generic_128::to_decimal( 123.25 ), 12325, -2 ) );
	static_assert( decimal_is( daw::ryu_generic_128::to_decimal( 0.3 ), 3, -1 ) );
	static_assert( decimal_is( daw::ryu_generic_128::to_decimal( 1e-6 ), 1, -6 ) );
	static_assert( decimal_is( daw::ryu_generic_128::to_decimal( 0.1L ), 1, -1 ) );
	static_assert( decimal_is( daw::ryu_generic_128::to_decimal( 5e-324 ), 5, -324 ) );
#if defined( __STDCPP_FLOAT16_T__ )
	static_assert( decimal_is(
	  daw::ryu_generic_128::to_decimal( std::float16_t( 65504.0f ) ), 655, 2 ) );
#endif
#if defined( __STDCPP_BFLOAT16_T__ )
	static_assert( decimal_is( daw::ryu_generic_128::to_decimal(
	                             daw::numeric_limits<std::bfloat16_t>::denorm_min( ) ),
	                           9, -41 ) );
#endif
#if defined( __STDCPP_FLOAT128_T__ )
	static_assert( decimal_is(
	  daw::ryu_generic_128::to_decimal( std::float128_t( 1 ) / 10 ), 1, -1 ) );
#endif
#endif // DAW_HAS_INT128

	// Dragonbox's 16 bit formats too, with bfloat16's smallest subnormal,
	// which its coarser grid would give as 1e-40
	template<typename Fp>
	constexpr bool dragonbox_is( Fp fd, std::uint32_t significand,
	                             int exponent ) {
		return fd.significand == significand and fd.exponent == exponent;
	}
#if defined( __STDCPP_FLOAT16_T__ )
	static_assert( dragonbox_is(
	  daw::jkj::dragonbox::to_decimal( std::float16_t( 65504.0f ) ), 655, 2 ) );
	static_assert( dragonbox_is(
	  daw::jkj::dragonbox::to_decimal( daw::numeric_limits<std::float16_t>::denorm_min( ) ),
	  6, -8 ) );
#endif
#if defined( __STDCPP_BFLOAT16_T__ )
	static_assert( dragonbox_is( daw::jkj::dragonbox::to_decimal(
	                               daw::numeric_limits<std::bfloat16_t>::denorm_min( ) ),
	                             9, -41 ) );
	static_assert( dragonbox_is( daw::jkj::dragonbox::to_decimal(
	                               -daw::numeric_limits<std::bfloat16_t>::denorm_min( ) ),
	                             9, -41 ) );
#endif
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	float32_64_text( );
	shortest_closest_oracle( );
	// The 16 bit types go through Dragonbox, without daw::uint128_t
#if defined( __STDCPP_FLOAT16_T__ )
	float16_text( );
	shortest_closest_all<std::float16_t, 5, 10>( "float16" );
	nan_and_infinity<std::float16_t>( );
	round_trips( all_16_bit_values<std::float16_t>( ) );
#endif
#if defined( __STDCPP_BFLOAT16_T__ )
	bfloat16_text( );
	shortest_closest_all<std::bfloat16_t, 8, 7>( "bfloat16" );
	nan_and_infinity<std::bfloat16_t>( );
	round_trips( all_16_bit_values<std::bfloat16_t>( ) );
#endif
#if defined( DAW_HAS_INT128 )
	long_double_text( );
	nan_and_infinity<long double>( );
	round_trips( wide_values<long double>( 20000 ) );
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

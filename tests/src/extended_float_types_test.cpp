// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Parsing of the std floating point types other than float/double/long double
// (std::float16_t, std::bfloat16_t, std::float32_t, std::float64_t and
// std::float128_t), and float values that are not exact in the power10 path.
// Also classes mixing floating point types, mapped explicitly and by deduction

#include "defines.h"

#include <daw/daw_bit_cast.h>
#include <daw/json/daw_from_json_simd.h>
#include <daw/json/daw_json_link.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <stdlib.h>
#include <limits>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#if __has_include( <stdfloat>)
#include <stdfloat>
#endif

// glibc's strtof128 reads __float128 exactly.  Parsing is only exact with a 128
// bit integer
#if defined( __SIZEOF_FLOAT128__ ) and defined( __GLIBC__ ) and \
  defined( __HAVE_FLOAT128 ) and defined( DAW_HAS_INT128 )
#if __HAVE_FLOAT128
#define DAW_TEST_HAS_STRTOF128
#endif
#endif

template<typename T>
struct Holder {
	T v;
};

namespace daw::json {
	template<typename T>
	struct json_data_contract<Holder<T>> {
		static constexpr char const v[] = "v";
		using type = json_member_list<json_number<v, T>>;
	};
} // namespace daw::json

/// Several floating point types as members of one class, mapped with
/// json_number
template<typename A, typename B, typename C>
struct Mixed {
	A a;
	B b;
	C c;
};

/// The same members, with the mappings deduced from the member types
template<typename A, typename B, typename C>
struct MixedDeduced {
	A a;
	B b;
	C c;
};

namespace daw::json {
	template<typename A, typename B, typename C>
	struct json_data_contract<Mixed<A, B, C>> {
		static constexpr char const a[] = "a";
		static constexpr char const b[] = "b";
		static constexpr char const c[] = "c";
		using type = json_member_list<json_number<a, A>, json_number<b, B>,
		                              json_number<c, C>>;

		static constexpr auto to_json_data( Mixed<A, B, C> const &v ) {
			return std::forward_as_tuple( v.a, v.b, v.c );
		}
	};

	template<typename A, typename B, typename C>
	struct json_data_contract<MixedDeduced<A, B, C>> {
		static constexpr char const a[] = "a";
		static constexpr char const b[] = "b";
		static constexpr char const c[] = "c";
		using type =
		  json_member_list<json_link<a, A>, json_link<b, B>, json_link<c, C>>;

		static constexpr auto to_json_data( MixedDeduced<A, B, C> const &v ) {
			return std::forward_as_tuple( v.a, v.b, v.c );
		}
	};
} // namespace daw::json

/// The bytes holding the value; x87 long double has 6 padding bytes
template<typename T>
inline constexpr std::size_t value_bytes =
  std::is_same_v<T, long double> and
      std::numeric_limits<long double>::digits == 64
    ? 10
    : sizeof( T );

template<typename T>
static bool same_bits( T lhs, T rhs ) {
	return std::memcmp( &lhs, &rhs, value_bytes<T> ) == 0;
}

template<typename T>
static void check_one( std::string const &number, T expected ) {
	auto const as_value = daw::json::from_json<T>( number );
	auto const as_element =
	  daw::json::from_json_array<T>( "[" + number + "]" ).front( );
	auto const as_member =
	  daw::json::from_json<Holder<T>>( R"({"v":)" + number + "}" ).v;
	auto const unchecked = daw::json::from_json<T>(
	  number,
	  daw::json::options::parse_flags<daw::json::options::CheckedParseMode::no> );
	for( T result : { as_value, as_element, as_member, unchecked } ) {
		if( not same_bits( result, expected ) ) {
			daw_ensure_error( true, "Unexpected result parsing " + number );
		}
	}
}

/// Checks number and -number against the correctly rounded value
template<typename T>
static void check( std::string_view number, T expected ) {
	check_one<T>( std::string( number ), expected );
	check_one<T>( "-" + std::string( number ), static_cast<T>( -expected ) );
}

template<typename T>
static void check_bits( std::string_view number, std::uint16_t bits ) {
	check<T>( number, DAW_BIT_CAST( T, bits ) );
}

#define DAW_CHECK( Type, Literal, Suffix ) \
	check<Type>( #Literal, Literal##Suffix )

namespace dj = daw::json::json_details;

/// to_json needs daw::uint128_t for the types Ryu serializes, other than the
/// 16 bit ones
template<typename T>
inline constexpr bool can_serialize_v =
#if defined( DAW_HAS_INT128 )
  true;
#else
  not dj::is_ryu_format_v<T> or dj::is_16bit_fp_v<T>;
#endif

/// A member's JSON text and the correctly rounded value it parses to
template<typename T>
struct Member {
	std::string text;
	T value;
};

/// The members parse in and out of order, checked and unchecked, in arrays,
/// with from_json_simd, and round trip through to_json
template<template<typename...> class Class, typename A, typename B,
         typename C>
static void check_class_with( Member<A> const &a, Member<B> const &b,
                              Member<C> const &c ) {
	using class_t = Class<A, B, C>;
	auto const ensure_members = [&]( class_t const &v, std::string what ) {
		if( not( same_bits( v.a, a.value ) and same_bits( v.b, b.value ) and
		         same_bits( v.c, c.value ) ) ) {
			daw_ensure_error( true, "Unexpected members, " + what + ", parsing " +
			                          a.text + ", " + b.text + ", " + c.text );
		}
	};
	auto const in_order = R"({"a":)" + a.text + R"(,"b":)" + b.text +
	                      R"(,"c":)" + c.text + "}";
	auto const out_of_order = R"({ "c" : )" + c.text + R"( , "a" : )" +
	                          a.text + R"( , "b" : )" + b.text + " }";

	ensure_members( daw::json::from_json<class_t>( in_order ), "in order" );
	ensure_members( daw::json::from_json<class_t>( out_of_order ),
	                "out of order" );
	ensure_members(
	  daw::json::from_json<class_t>(
	    in_order, daw::json::options::parse_flags<
	                daw::json::options::CheckedParseMode::no> ),
	  "unchecked" );

	auto const array_text = "[" + in_order + "," + out_of_order + "]";
	auto const array = daw::json::from_json_array<class_t>( array_text );
	daw_ensure( array.size( ) == 2 );
	ensure_members( array[0], "array element in order" );
	ensure_members( array[1], "array element out of order" );

#if defined( DAW_HAS_SIMD )
	using daw::json::experimental::from_json_simd;
	ensure_members( from_json_simd<class_t>( in_order ), "simd in order" );
	ensure_members( from_json_simd<class_t>( out_of_order ),
	                "simd out of order" );
	auto const simd_array = from_json_simd<std::vector<class_t>>( array_text );
	daw_ensure( simd_array.size( ) == 2 );
	ensure_members( simd_array[0], "simd array element in order" );
	ensure_members( simd_array[1], "simd array element out of order" );
#endif

	if constexpr( can_serialize_v<A> and can_serialize_v<B> and
	              can_serialize_v<C> ) {
		auto const out =
		  daw::json::to_json( class_t{ a.value, b.value, c.value } );
		ensure_members( daw::json::from_json<class_t>( out ),
		                "round trip of " + out );
	}
}

template<typename A, typename B, typename C>
static void check_class( Member<A> const &a, Member<B> const &b,
                         Member<C> const &c ) {
	check_class_with<Mixed>( a, b, c );
	check_class_with<MixedDeduced>( a, b, c );
}

template<typename T>
static Member<T> member_bits( std::string text, std::uint16_t bits ) {
	return Member<T>{ std::move( text ), DAW_BIT_CAST( T, bits ) };
}

int main( ) {
	// Exponent outside of the range float can represent 10^p exactly
	DAW_CHECK( float, 975.382e-18, f );
	DAW_CHECK( float, 84.46022e17, f );
	DAW_CHECK( float, 1.17549435e-38, f );
	DAW_CHECK( float, 3.40282347e+38, f );

	// Expected bits for the 16 bit types are from exact rational arithmetic.
	// Literals are not used as compilers can double round them through float.
#if defined( __STDCPP_FLOAT16_T__ )
	check_bits<std::float16_t>( "1.5", 0x3E00U );
	check_bits<std::float16_t>( "1.23456", 0x3CF0U );
	check_bits<std::float16_t>( "65504", 0x7BFFU );
	check_bits<std::float16_t>( "65519.99999", 0x7BFFU );
	// Halfway above the max rounds to infinity
	check_bits<std::float16_t>( "65520", 0x7C00U );
	// Exact halfway points round to even
	check_bits<std::float16_t>( "1.00048828125", 0x3C00U );
	check_bits<std::float16_t>( "1.00146484375", 0x3C02U );
	check_bits<std::float16_t>( "2049", 0x6800U );
	check_bits<std::float16_t>( "2051", 0x6802U );
	// Just off a halfway point, where the float result is the halfway point
	check_bits<std::float16_t>( "1.000488281250000000001", 0x3C01U );
	check_bits<std::float16_t>( "1.000488281249999999999", 0x3C00U );
	check_bits<std::float16_t>( "2049.0000000001", 0x6801U );
	// Subnormals
	check_bits<std::float16_t>( "0.00001", 0x00A8U );
	check_bits<std::float16_t>( "6.103515625e-5", 0x0400U );
	check_bits<std::float16_t>( "5.9604644775390625e-8", 0x0001U );
	// Subnormal ties round to even, and just above the smallest one rounds up
	check_bits<std::float16_t>( "2.98023223876953125e-8", 0x0000U );
	check_bits<std::float16_t>( "2.98023223876953126e-8", 0x0001U );
	check_bits<std::float16_t>( "8.94069671630859375e-8", 0x0002U );
	check_bits<std::float16_t>( "1.490116119384765625e-7", 0x0002U );
	check_bits<std::float16_t>( "2.682209014892578125e-7", 0x0004U );
	check_bits<std::float16_t>( "3.874301910400390625e-7", 0x0006U );
#endif

#if defined( __STDCPP_BFLOAT16_T__ )
	check_bits<std::bfloat16_t>( "1.5", 0x3FC0U );
	check_bits<std::bfloat16_t>( "0.00001", 0x3728U );
	check_bits<std::bfloat16_t>( "100000", 0x47C3U );
	check_bits<std::bfloat16_t>( "1.00390625", 0x3F80U );
	check_bits<std::bfloat16_t>( "257", 0x4380U );
	check_bits<std::bfloat16_t>( "259", 0x4382U );
	check_bits<std::bfloat16_t>( "1.00390625000000001", 0x3F81U );
	check_bits<std::bfloat16_t>( "1.00390624999999999", 0x3F80U );
#endif

#if defined( __STDCPP_FLOAT32_T__ )
	DAW_CHECK( std::float32_t, 1.5, f32 );
	DAW_CHECK( std::float32_t, 975.382e-18, f32 );
	DAW_CHECK( std::float32_t, 84.46022e17, f32 );
	DAW_CHECK( std::float32_t, 1.00000005960464477539062500001, f32 );
#endif

#if defined( __STDCPP_FLOAT64_T__ )
	DAW_CHECK( std::float64_t, 1.5, f64 );
	DAW_CHECK( std::float64_t, 65.613616999999977, f64 );
	DAW_CHECK( std::float64_t, 2.2250738585072014e-308, f64 );
	DAW_CHECK( std::float64_t,
	           1.00000000000000011102230246251565404236316680908203125,
	           f64 );
#endif

#if defined( __STDCPP_FLOAT128_T__ )
	if constexpr( dj::is_precise_real_v<std::float128_t> ) {
		DAW_CHECK( std::float128_t, 1.5, f128 );
		DAW_CHECK( std::float128_t, 0.1, f128 );
		DAW_CHECK( std::float128_t, 1e30, f128 );
		DAW_CHECK( std::float128_t, 1e-30, f128 );
		DAW_CHECK( std::float128_t, 3.14159265358979323846264338327950288, f128 );
	}
#endif

#if defined( DAW_TEST_HAS_STRTOF128 )
	// __float128 is binary128 like std::float128_t but a distinct type, and in
	// strict modes not std::is_floating_point_v.  glibc's strtof128 gives the
	// correctly rounded values
	for( char const *number :
	     { "1.5", "0.1", "1e30", "1e-30", "3.14159265358979323846264338327950288",
	       "1.7213968092733918752064910424687373e-4929",
	       "2.101314464445058441414173635826095e-4933",
	       "6.475175119438025110924438958227646552e-4966",
	       "1.189731495357231765085759326628007016e4932",
	       "1.000000000000000000000000000000000096296497219361792652798897",
	       "123456789012345678901234567890123456789012345678901234567890" } ) {
		check<__float128>( number, strtof128( number, nullptr ) );
	}
#endif

	// Classes mixing the floating point types
	check_class( Member<float>{ "975.382e-18", 975.382e-18f },
	             Member<double>{ "65.613616999999977", 65.613616999999977 },
	             Member<long double>{ "-0.1", -0.1L } );

#if defined( __STDCPP_FLOAT16_T__ )
	check_class( member_bits<std::float16_t>( "1.5", 0x3E00U ),
	             Member<double>{ "2.2250738585072014e-308",
	                             2.2250738585072014e-308 },
	             Member<float>{ "84.46022e17", 84.46022e17f } );
	check_class( member_bits<std::float16_t>( "0.00001", 0x00A8U ),
	             member_bits<std::float16_t>( "-65504", 0xFBFFU ),
	             Member<long double>{ "1e300", 1e300L } );
#endif

#if defined( __STDCPP_FLOAT16_T__ ) and defined( __STDCPP_BFLOAT16_T__ )
	check_class( member_bits<std::bfloat16_t>( "-1.00390625", 0xBF80U ),
	             member_bits<std::float16_t>( "2051", 0x6802U ),
	             member_bits<std::bfloat16_t>( "100000", 0x47C3U ) );
#endif

#if defined( __STDCPP_BFLOAT16_T__ )
	check_class( Member<double>{ "1.5", 1.5 },
	             member_bits<std::bfloat16_t>( "0.00001", 0x3728U ),
	             Member<float>{ "1.17549435e-38", 1.17549435e-38f } );
#endif

#if defined( __STDCPP_FLOAT32_T__ ) and defined( __STDCPP_FLOAT64_T__ )
	check_class( Member<std::float32_t>{ "84.46022e17", 84.46022e17f32 },
	             Member<std::float64_t>{ "65.613616999999977",
	                                     65.613616999999977f64 },
	             Member<float>{ "1.5", 1.5f } );
#endif

#if defined( __STDCPP_FLOAT128_T__ ) and defined( __STDCPP_FLOAT16_T__ )
	if constexpr( dj::is_precise_real_v<std::float128_t> ) {
		check_class(
		  Member<std::float128_t>{ "3.14159265358979323846264338327950288",
		                           3.14159265358979323846264338327950288f128 },
		  member_bits<std::float16_t>( "6.103515625e-5", 0x0400U ),
		  Member<double>{ "0.1", 0.1 } );
	}
#endif

#if defined( DAW_TEST_HAS_STRTOF128 )
	check_class( Member<__float128>{ "0.1", strtof128( "0.1", nullptr ) },
	             Member<long double>{ "1e-30", 1e-30L },
	             Member<__float128>{
	               "1.189731495357231765085759326628007016e4932",
	               strtof128( "1.189731495357231765085759326628007016e4932",
	                          nullptr ) } );
#endif
}

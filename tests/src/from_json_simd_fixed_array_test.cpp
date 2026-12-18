// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// from_json_simd reads std::array members, and std::vectors of std::arrays of
// reals, without the generic iterator.  These check that every input gives
// the same result as from_json, or an error when it does: short arrays are
// value initialized, longer ones are errors and trailing commas are allowed.
// Each case is also placed after enough elements that the in-window loops
// read it rather than the end of document fallback.

#include <daw/daw_ensure.h>
#include <daw/json/daw_from_json_simd.h>
#include <daw/json/daw_json_link.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#if defined( DAW_HAS_SIMD )
namespace {
	struct points_t {
		std::vector<std::array<double, 2>> c;
		int z;

		friend bool operator==( points_t const & l, points_t const & r ) {
			return l.c == r.c and l.z == r.z;
		}
	};

	struct float_points_t {
		std::vector<std::array<float, 3>> c;
		int z;

		friend bool operator==( float_points_t const & l, float_points_t const & r ) {
			return l.c == r.c and l.z == r.z;
		}
	};

	// Not reals: consume_fixed_array without the window loops
	struct int_points_t {
		std::vector<std::array<int, 2>> c;
		int z;

		friend bool operator==( int_points_t const & l, int_points_t const & r ) {
			return l.c == r.c and l.z == r.z;
		}
	};

	struct string_pair_t {
		std::array<std::string, 2> c;
		int z;

		friend bool operator==( string_pair_t const & l, string_pair_t const & r ) {
			return l.c == r.c and l.z == r.z;
		}
	};

	// A lone std::array of reals: consume_fixed_array with the window loop
	struct triple_t {
		std::array<double, 3> c;
		int z;

		friend bool operator==( triple_t const & l, triple_t const & r ) {
			return l.c == r.c and l.z == r.z;
		}
	};
} // namespace

namespace daw::json {
	template<>
	struct json_data_contract<points_t> {
		static constexpr char c[] = "c", z[] = "z";
		using type =
		  json_member_list<json_link<c, std::vector<std::array<double, 2>>>,
		                   json_link<z, int>>;
	};
	template<>
	struct json_data_contract<float_points_t> {
		static constexpr char c[] = "c", z[] = "z";
		using type =
		  json_member_list<json_link<c, std::vector<std::array<float, 3>>>,
		                   json_link<z, int>>;
	};
	template<>
	struct json_data_contract<int_points_t> {
		static constexpr char c[] = "c", z[] = "z";
		using type =
		  json_member_list<json_link<c, std::vector<std::array<int, 2>>>,
		                   json_link<z, int>>;
	};
	template<>
	struct json_data_contract<string_pair_t> {
		static constexpr char c[] = "c", z[] = "z";
		using type = json_member_list<json_link<c, std::array<std::string, 2>>,
		                              json_link<z, int>>;
	};
	template<>
	struct json_data_contract<triple_t> {
		static constexpr char c[] = "c", z[] = "z";
		using type = json_member_list<json_link<c, std::array<double, 3>>,
		                              json_link<z, int>>;
	};
} // namespace daw::json

namespace {
	std::size_t cases = 0;

	/// Both parsers give the same value, or both fail
	template<typename T>
	void same( std::string_view doc ) {
		++cases;
#if defined( DAW_USE_EXCEPTIONS )
		bool scalar_ok = true;
		bool simd_ok = true;
		T scalar{ };
		T simd{ };
		try {
			scalar = daw::json::from_json<T>( doc );
		} catch( daw::json::json_exception const & ) { scalar_ok = false; }
		try {
			simd = daw::json::experimental::from_json_simd<T>( doc );
		} catch( daw::json::json_exception const & ) { simd_ok = false; }
		if( scalar_ok != simd_ok or ( scalar_ok and not( scalar == simd ) ) ) {
			std::fprintf( stderr, "mismatch: scalar %s, simd %s\n%.*s\n",
			             scalar_ok ? "ok" : "error", simd_ok ? "ok" : "error",
			             static_cast<int>( doc.size( ) ), doc.data( ) );
		}
		daw_ensure( scalar_ok == simd_ok );
		daw_ensure( not scalar_ok or scalar == simd );
#else
		// Errors terminate without exceptions, so only valid documents
		auto const scalar = daw::json::from_json<T>( doc );
		auto const simd = daw::json::experimental::from_json_simd<T>( doc );
		daw_ensure( scalar == simd );
#endif
	}

	/// The element alone, after enough elements that the window loops read
	/// it, and in the middle of a long array
	template<typename T>
	void same_placed( std::string_view element, std::string_view filler ) {
		std::string pre;
		for( int n = 0; n < 40; ++n ) {
			pre += filler;
			pre += ',';
		}
		// Unknown members are skipped; this keeps entries after the array
		std::string pad = ",\"pad\":[";
		for( int n = 0; n < 400; ++n ) {
			pad += "1,";
		}
		pad += "1]";
		auto const e = std::string( element );
		same<T>( "{\"c\":[" + e + "],\"z\":1}" );
		same<T>( "{\"c\":[" + pre + e + "],\"z\":1" + pad + "}" );
#if not defined( DAW_USE_EXCEPTIONS )
		// A trailing comma element followed by another is ",,", an error,
		// which terminates without exceptions
		if( e.back( ) == ',' ) {
			return;
		}
#endif
		same<T>( "{\"c\":[" + pre + e + "," + pre + std::string( filler ) +
		         "],\"z\":1" + pad + "}" );
	}

	// Valid with any element type
	constexpr std::string_view valid_reals[] = {
	  "[1,2]",         "[1]",          "[]",         "[1,2,]",
	  "[ 1 , 2 ] ",    "[-0.0,1e308]", "[1e400,2]",  "[0.1,-2.5e-3]",
	  "[1,2],",        "[123456789012345678,2]",
	};
	// Errors in every parser
	constexpr std::string_view invalid_reals[] = {
	  "[1,2,3]", "[1,\"x\"]", "[1 2]",   "[1,2,[5]]", "[,]",    "5",
	  "[1,2] [3,4]", "[1,2],,", "[01,2]", "[1.,2]",   "{}",     "[1,2]]",
	  "[1,2,3,4]", "[null,2]", "[1,2",
	};

	void vector_of_real_arrays( ) {
		for( auto e : valid_reals ) {
			same_placed<points_t>( e, "[0.5,1.5]" );
		}
#if defined( DAW_USE_EXCEPTIONS )
		for( auto e : invalid_reals ) {
			same_placed<points_t>( e, "[0.5,1.5]" );
		}
#endif
		// Three wide, float elements
		constexpr std::string_view floats[] = { "[1,2,3]", "[1,2]", "[]",
		                                        "[1.5,2.5,3.5,]", "[1,2,3],",
		                                        "[3.4e38,-1e-45,0]" };
		for( auto e : floats ) {
			same_placed<float_points_t>( e, "[0.5,1.5,2.5]" );
		}
#if defined( DAW_USE_EXCEPTIONS )
		same_placed<float_points_t>( "[1,2,3,4]", "[0.5,1.5,2.5]" );
		same_placed<float_points_t>( "[1,2 3]", "[0.5,1.5,2.5]" );
#endif
	}

	void vector_of_int_arrays( ) {
		constexpr std::string_view ints[] = { "[1,2]", "[1]", "[]", "[1,2,]",
		                                      "[-7,2147483647]" };
		for( auto e : ints ) {
			same_placed<int_points_t>( e, "[5,6]" );
		}
#if defined( DAW_USE_EXCEPTIONS )
		constexpr std::string_view bad[] = { "[1,2,3]", "[1.5,2]", "[1 2]",
		                                     "[,]", "5", "[1,2]]" };
		for( auto e : bad ) {
			same_placed<int_points_t>( e, "[5,6]" );
		}
#endif
	}

	void lone_arrays( ) {
		constexpr std::string_view strings[] = {
		  R"(["a","b"])", R"(["a"])", R"([])", R"(["a","b",])",
		  R"(["\u00e9\n","x"])" };
		for( auto e : strings ) {
			same<string_pair_t>( "{\"c\":" + std::string( e ) + ",\"z\":1}" );
		}
		constexpr std::string_view triples[] = { "[1,2,3]", "[1,2]", "[]",
		                                         "[1,2,3,]", "[ 1 ,2, 3 ]" };
		for( auto e : triples ) {
			same<triple_t>( "{\"c\":" + std::string( e ) + ",\"z\":1}" );
			// The array last, so the window ends near it
			same<triple_t>( "{\"z\":1,\"c\":" + std::string( e ) + "}" );
		}
#if defined( DAW_USE_EXCEPTIONS )
		constexpr std::string_view bad_triples[] = { "[1,2,3,4]", "[1 2 3]",
		                                             "[1,2,\"3\"]", "5",
		                                             "[1,2,3" };
		for( auto e : bad_triples ) {
			same<triple_t>( "{\"c\":" + std::string( e ) + ",\"z\":1}" );
			same<triple_t>( "{\"z\":1,\"c\":" + std::string( e ) + "}" );
		}
		same<string_pair_t>( R"({"c":["a","b","c"],"z":1})" );
		same<string_pair_t>( R"({"c":["a",1],"z":1})" );
#endif
	}

	/// Many points, so the vector loop refills the window several times
	void long_vector( ) {
		std::string doc = "{\"c\":[";
		for( int n = 0; n < 20000; ++n ) {
			if( n != 0 ) {
				doc += ',';
			}
			doc += '[';
			doc += std::to_string( n ) + "." + std::to_string( n % 97 );
			if( n % 5 != 0 ) {
				doc += ",-" + std::to_string( n * 3 ) + "e-2";
			}
			doc += ']';
		}
		doc += "],\"z\":7}";
		same<points_t>( doc );
	}
} // namespace

int main( ) {
	vector_of_real_arrays( );
	vector_of_int_arrays( );
	lone_arrays( );
	long_vector( );
	std::printf( "from_json_simd_fixed_array_test passed %zu cases\n", cases );
}
#else
int main( ) {}
#endif

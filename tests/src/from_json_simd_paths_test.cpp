// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// from_json_simd paths that depend on the document: variant values starting
// with each character, whitespace and look-alike names around the expected
// member name, unmapped members holding nested and empty containers, and
// documents that are malformed or cut short.  Each document is also parsed by
// from_json, and both must give the same result or the same error
//

#include "defines.h"

#include <daw/json/daw_from_json_simd.h>
#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <cstdio>
#include <iostream>
#include <map>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

#if defined( DAW_HAS_SIMD ) and defined( DAW_USE_EXCEPTIONS )
namespace {
	using value_t = std::variant<bool, std::string, double, std::vector<int>>;

	struct Doc {
		int ab;
		value_t v;
		std::vector<int> list;
	};

	struct Containers {
		std::map<std::string, int> m;
		std::tuple<int, bool, std::string> t;
		std::vector<std::tuple<int, int>> pairs;
	};
} // namespace

namespace daw::json {
	template<>
	struct json_data_contract<Doc> {
		static constexpr char ab[] = "ab";
		static constexpr char v[] = "v";
		static constexpr char list[] = "list";
		using type = json_member_list<json_number<ab, int>, json_variant<v, value_t>,
		                              json_array<list, int>>;
	};

	template<>
	struct json_data_contract<::Containers> {
		static constexpr char m[] = "m";
		static constexpr char t[] = "t";
		static constexpr char pairs[] = "pairs";
		using type = json_member_list<
		  json_key_value<m, std::map<std::string, int>, int>,
		  json_tuple<t, std::tuple<int, bool, std::string>>,
		  json_array<pairs, std::tuple<int, int>>>;
	};
} // namespace daw::json

namespace {
	using namespace daw::json;

	/// value with 6 decimals.  std::to_string( double ) is not used, it gives
	/// the shortest form from C++26 on
	std::string fixed6( double value ) {
		char buff[64];
		auto const len = std::snprintf( buff, sizeof( buff ), "%f", value );
		return std::string( buff, static_cast<std::size_t>( len ) );
	}

	/// The parsed values as text, or the error
	template<typename Parse>
	std::string outcome( Parse parse, std::string const &doc ) {
		try {
			auto const d = parse( doc );
			std::string result = std::to_string( d.ab ) + " v" +
			                     std::to_string( d.v.index( ) ) + " [";
			for( auto i : d.list ) {
				result += std::to_string( i ) + ',';
			}
			if( auto const *num = std::get_if<double>( &d.v ) ) {
				result += "] " + fixed6( *num );
			} else if( auto const *str = std::get_if<std::string>( &d.v ) ) {
				result += "] " + *str;
			} else {
				result += "]";
			}
			return result;
		} catch( json_exception const &jex ) {
			return std::string( "error " ) + jex.reason( );
		}
	}

	bool is_error( std::string const &result ) {
		return result.rfind( "error ", 0 ) == 0;
	}

	/// from_json_simd and from_json give the same values, or both an error,
	/// not always for the same reason.  Returns the outcome
	std::string same( std::string const &doc ) {
		auto const scalar = outcome(
		  []( std::string const &d ) { return from_json<Doc>( d ); }, doc );
		auto const simd = outcome(
		  []( std::string const &d ) {
			  return experimental::from_json_simd<Doc>( d );
		  },
		  doc );
		bool const agree =
		  scalar == simd or ( is_error( scalar ) and is_error( simd ) );
		if( not agree ) {
			std::cerr << "from_json and from_json_simd differ for " << doc
			          << "\n  from_json:      " << scalar
			          << "\n  from_json_simd: " << simd << '\n';
		}
		daw_ensure( agree );
		return scalar;
	}

	void variant_values( ) {
		// Numbers starting with each digit and '-'
		for( int n = 0; n <= 9; ++n ) {
			auto const r = same( R"({"ab":1,"v":)" + std::to_string( n ) +
			                     R"(,"list":[1]})" );
			daw_ensure( r == "1 v2 [1,] " + fixed6( n ) );
		}
		daw_ensure( same( R"({"ab":1,"v":-1.5,"list":[]})" ) ==
		            "1 v2 [] -1.500000" );
		daw_ensure( same( R"({"ab":1,"v":true,"list":[]})" ) == "1 v0 []" );
		daw_ensure( same( R"({"ab":1,"v":"s","list":[]})" ) == "1 v1 [] s" );
		daw_ensure( same( R"({"ab":1,"v":[1,2],"list":[]})" ) == "1 v3 []" );
		daw_ensure( same( R"({"ab":1,"v":[],"list":[]})" ) == "1 v3 []" );
		daw_ensure( is_error( same( R"({"ab":1,"v":+1,"list":[]})" ) ) );
		daw_ensure( is_error( same( R"({"ab":1,"v":x,"list":[]})" ) ) );
	}

	void names( ) {
		// Whitespace between a name and its colon, and around values
		daw_ensure( same( R"({"ab" :1,"v":1,"list":[]})" ) == "1 v2 [] 1.000000" );
		daw_ensure( same( "{\"ab\" \t\n :1, \"v\" :true ,\"list\" : [ ] }" ) ==
		            "1 v0 []" );
		// Names that start like the expected name, or are shorter
		daw_ensure( same( R"({"abc":2,"ab":1,"v":1,"list":[]})" ) ==
		            "1 v2 [] 1.000000" );
		daw_ensure( same( R"({"a":2,"ab":1,"v":1,"list":[]})" ) ==
		            "1 v2 [] 1.000000" );
		// Members out of order
		daw_ensure( same( R"({"list":[3],"v":false,"ab":4})" ) == "4 v0 [3,]" );
	}

	void unmapped_and_empty( ) {
		daw_ensure(
		  same( R"({"ab":1,"v":1,"list":[1,2],"x":{"y":[1,{"z":[]},[[]]],"w":{}}})" ) ==
		  "1 v2 [1,2,] 1.000000" );
		daw_ensure( same( R"({"x":{"y":[1,{"z":[]},[[]]]},"ab":1,"v":1,"list":[]})" ) ==
		            "1 v2 [] 1.000000" );
		daw_ensure( same( R"({"x":[{},[],{"a":[{}]}],"ab":1,"v":1,"list":[]})" ) ==
		            "1 v2 [] 1.000000" );
		daw_ensure( same( R"({"x":[],"y":{},"ab":1,"v":[],"list":[]})" ) ==
		            "1 v3 []" );
	}

	void malformed( ) {
		daw_ensure( is_error( same( R"({"ab":1 "v":1,"list":[]})" ) ) );
		daw_ensure( is_error( same( R"({"ab":1,"v":1,"list":[)" ) ) );
		daw_ensure( is_error( same( R"({"ab":1,"v":1,"list":[1,]x})" ) ) );
		daw_ensure( is_error( same( R"({"ab")" ) ) );
		// Malformed unmapped members before the mapped ones
		daw_ensure( is_error( same( R"({"x":{"y":]},"ab":1,"v":1,"list":[]})" ) ) );
		daw_ensure( is_error( same( R"({"ab":1,"x":[1}],"v":1,"list":[]})" ) ) );
	}

	template<typename Flags>
	std::string simd_outcome( std::string const &doc, Flags flags ) {
		return outcome(
		  [&]( std::string const &d ) {
			  return experimental::from_json_simd<Doc>( d, flags );
		  },
		  doc );
	}

	/// Only whitespace and a colon can be between a mapped member's name and its
	/// value, whichever token is there instead
	void name_without_colon( ) {
		constexpr auto strict = options::parse_flags<options::StrictSkipChecks::yes>;
		for( std::string const doc :
		     { R"({"ab",1,"v":1,"list":[]})", R"({"ab"x1,"v":1,"list":[]})",
		       R"({"ab" 1,"v":1,"list":[]})", R"({"ab":1,"v","s","list":[]})",
		       R"({"ab":1,"v"x"s","list":[]})", R"({"ab":1,"v""s","list":[]})",
		       R"({"ab":1,"v":1,"list",[1]})", R"({"ab":1,"v":1,"list"x[1]})",
		       R"({"ab":1,"v":1,"list"1[1]})", R"({"ab":1,"v":1,"list" x [1]})",
		       R"({"ab":1,"v":1,"list"[1]})", R"({"ab":1,"v":1,"list"x:[1]})" } ) {
			daw_ensure( is_error( same( doc ) ) );
			daw_ensure( is_error( simd_outcome( doc, strict ) ) );
		}
	}

	/// As simdjson's On-Demand does, a skipped class or array only has its
	/// depth counted by default: bracket kinds, commas and colons inside it are
	/// not checked, nor is the spelling of skipped literals.
	/// StrictSkipChecks::yes checks them.  from_json always does
	void skipped_structure( ) {
		constexpr auto strict = options::parse_flags<options::StrictSkipChecks::yes>;
		auto const parsed = std::string( "1 v2 [] 1.000000" );
		for( std::string const doc :
		     { R"({"ab":1,"v":1,"list":[],"x":{"y":]})",
		       R"({"ab":1,"v":1,"list":[],"x":[1 2]})",
		       R"({"ab":1,"v":1,"list":[],"x":{"y" 1}})",
		       R"({"ab":1,"v":1,"list":[],"x":tru})",
		       R"({"ab":1,"x":{"y":[1 2]},"v":1,"list":[]})" } ) {
			daw_ensure( simd_outcome( doc, options::parse_flags<> ) == parsed );
			daw_ensure( is_error( simd_outcome( doc, strict ) ) );
			daw_ensure( is_error( outcome(
			  []( std::string const &d ) { return from_json<Doc>( d ); }, doc ) ) );
		}
		// Well formed nesting passes either way
		auto const nested =
		  std::string( R"({"ab":1,"v":1,"list":[],"x":[[1],{"b":[]},"]"]})" );
		daw_ensure( simd_outcome( nested, options::parse_flags<> ) == parsed );
		daw_ensure( simd_outcome( nested, strict ) == parsed );
	}

	/// Data after the root value is ignored unless
	/// MustVerifyEndOfDataIsValid::yes, in both parsers.  Whitespace is allowed
	void end_of_data( ) {
		constexpr auto check_end =
		  options::parse_flags<options::MustVerifyEndOfDataIsValid::yes>;
		auto const parsed = std::string( "1 v0 []" );
		for( std::string const doc :
		     { R"({"ab":1,"v":true,"list":[]}x)",
		       R"({"ab":1,"v":true,"list":[]}])",
		       R"({"ab":1,"v":true,"list":[]} {})" } ) {
			daw_ensure( same( doc ) == parsed );
			daw_ensure( is_error( simd_outcome( doc, check_end ) ) );
			daw_ensure( is_error( outcome(
			  [&]( std::string const &d ) { return from_json<Doc>( d, check_end ); },
			  doc ) ) );
		}
		auto const spaces = std::string( "{\"ab\":1,\"v\":true,\"list\":[]} \n\t " );
		daw_ensure( simd_outcome( spaces, check_end ) == parsed );
		daw_ensure(
		  experimental::from_json_simd<std::vector<int>>( std::string( "[1,2] " ),
		                                                  check_end )
		    .size( ) == 2 );
		bool threw = false;
		try {
			(void)experimental::from_json_simd<int>( std::string( "12 x" ),
			                                         check_end );
		} catch( json_exception const & ) { threw = true; }
		daw_ensure( threw );
	}

	std::string containers_text( Containers const &c ) {
		std::string result = "{";
		for( auto const &[k, v] : c.m ) {
			result += k + ':' + std::to_string( v ) + ',';
		}
		result += "} [" + std::to_string( std::get<0>( c.t ) ) + ',' +
		          ( std::get<1>( c.t ) ? "true" : "false" ) + ',' +
		          std::get<2>( c.t ) + "] [";
		for( auto const &p : c.pairs ) {
			result += std::to_string( std::get<0>( p ) ) + '/' +
			          std::to_string( std::get<1>( p ) ) + ',';
		}
		return result + ']';
	}

	/// Maps and tuples with several entries, empty, and with trailing commas,
	/// as from_json gives
	void maps_and_tuples( ) {
		for( std::string const doc :
		     { R"({"m":{"x":1,"y":2,"z":3},"t":[4,true,"s"],"pairs":[[1,2],[3,4]]})",
		       R"({"m":{"x":1,"y":2,},"t":[4,false,"s",],"pairs":[[1,2,],]})",
		       R"({"m":{},"t":[4,true,""],"pairs":[]})",
		       R"({"pairs":[[5,6]],"t":[ 4 , true , "s" ],"m":{ "x" : 1 }})",
		       // Extra tuple elements are ignored, as unmapped members are
		       R"({"m":{},"t":[4,true,"s",[1,{}]],"pairs":[[1,2,[3]],[5,6]]})" } ) {
			auto const expected = containers_text( from_json<Containers>( doc ) );
			auto const simd =
			  containers_text( experimental::from_json_simd<Containers>( doc ) );
			if( simd != expected ) {
				std::cerr << "from_json_simd differs for " << doc
				          << "\n  from_json:      " << expected
				          << "\n  from_json_simd: " << simd << '\n';
			}
			daw_ensure( simd == expected );
		}
		daw_ensure(
		  containers_text( experimental::from_json_simd<Containers>(
		    std::string( R"({"m":{"x":1,"y":2},"t":[4,true,"s"],"pairs":[[1,2]]})" ) ) ) ==
		  "{x:1,y:2,} [4,true,s] [1/2,]" );
		for( std::string const doc :
		     { R"({"m":{"x":1 "y":2},"t":[4,true,"s"],"pairs":[]})",
		       R"({"m":{},"t":[4,true],"pairs":[]})",
		       R"({"m":{},"t":[4 true,"s"],"pairs":[]})",
		       // Documents that end inside a map or tuple
		       R"({"m":{)",
		       R"({"m":{"x":1)",
		       R"({"m":{"x":1,)",
		       R"({"m":{},"t":[)",
		       R"({"m":{},"t":[4)",
		       R"({"m":{},"t":[4,true,"s")",
		       R"({"m":{},"t":[4,true,"s",)",
		       R"({"m":{},"t":[4,true,"s"],"pairs":[[1)",
		       R"({"m":{},"t":[4,true,"s"],"pairs":[[1,2],)" } ) {
			bool threw = false;
			try {
				(void)experimental::from_json_simd<Containers>( doc );
			} catch( json_exception const & ) { threw = true; }
			if( not threw ) {
				std::cerr << "from_json_simd accepted " << doc << '\n';
			}
			daw_ensure( threw );
			threw = false;
			try {
				(void)from_json<Containers>( doc );
			} catch( json_exception const & ) { threw = true; }
			daw_ensure( threw );
		}
	}
} // namespace

int main( ) try {
	variant_values( );
	names( );
	unmapped_and_empty( );
	malformed( );
	name_without_colon( );
	skipped_structure( );
	maps_and_tuples( );
	end_of_data( );
} catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#else
int main( ) {}
#endif

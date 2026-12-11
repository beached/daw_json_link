// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// json_value and json_value_state over a document with every kind of value:
// the type of each, iterating each, member lookups with escaped names and
// paths through classes and arrays, and json_value_state's index and name
// lookups in any order
//

#include "defines.h"

#include <daw/json/daw_json_iterator.h>
#include <daw/json/daw_json_link.h>
#include <daw/json/daw_json_value_state.h>

#include <daw/daw_ensure.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
	using namespace daw::json;
	using base_t = JsonBaseParseTypes;

	// Numbers start with each digit and '-', so each is a separate case
	constexpr std::string_view array_doc =
	  R"([-1,0,1,2,3,4,5,6,7,8,9,true,false,null,"s",[],{}])";
	constexpr base_t array_types[] = {
	  base_t::Number, base_t::Number, base_t::Number, base_t::Number, base_t::Number, base_t::Number,
	  base_t::Number, base_t::Number, base_t::Number, base_t::Number, base_t::Number, base_t::Bool,
	  base_t::Bool,   base_t::Null,   base_t::String, base_t::Array,  base_t::Class };

	constexpr std::string_view class_doc =
	  R"({"n":-1,"z":0,"seven":7,"eight":8,"nine":9,"t":true,"f":false,)"
	  R"("nl":null,"s":"x","a":[1,{"b":2}],"o":{},"a.b":{"c[d":1,)"
	  R"("x":[10,20,{"y":3}]},"plain":{"q":4}})";

	void types_and_iteration( ) {
		auto const arr = json_value( array_doc );
		daw_ensure( arr.type( ) == base_t::Array );
		std::size_t n = 0;
		for( auto it = arr.begin( ); it != arr.end( ); ++it, ++n ) {
			daw_ensure( n < std::size( array_types ) );
			daw_ensure( ( *it ).value.type( ) == array_types[n] );
			// Elements of an array have no name
			daw_ensure( not it.name( ) );
			daw_ensure( it.good( ) and static_cast<bool>( it ) );
			// An iterator equals a copy of itself, not the end or the next
			auto const copy = it;
			daw_ensure( copy == it );
			daw_ensure( not( it == arr.end( ) ) and not( arr.end( ) == it ) );
			auto next = it;
			++next;
			daw_ensure( not( next == it ) );
		}
		daw_ensure( n == std::size( array_types ) );
		daw_ensure( arr.end( ) == arr.end( ) );

		auto const cls = json_value( class_doc );
		daw_ensure( cls.type( ) == base_t::Class );
		std::vector<std::string> names;
		for( auto const member : cls ) {
			daw_ensure( member.name );
			names.emplace_back( *member.name );
		}
		daw_ensure( names.size( ) == 13 and names.front( ) == "n" and
		            names.back( ) == "plain" );
		auto const expect_type = [&]( std::string_view name, base_t type ) {
			daw_ensure( cls.find_class_member( name ).type( ) == type );
		};
		expect_type( "n", base_t::Number );
		expect_type( "seven", base_t::Number );
		expect_type( "eight", base_t::Number );
		expect_type( "nine", base_t::Number );
		expect_type( "f", base_t::Bool );
		expect_type( "nl", base_t::Null );
		expect_type( "o", base_t::Class );
		// Not found, and not a class to look in
		daw_ensure( cls.find_class_member( "missing" ).type( ) == base_t::None );
		daw_ensure( arr.find_class_member( "n" ).type( ) == base_t::None );
		daw_ensure( cls.find_class_member( "s" ).find_class_member( "x" ).type( ) ==
		            base_t::None );
	}

	void member_paths( ) {
		auto const cls = json_value( class_doc );
		auto const int_at = [&]( std::string_view path ) -> std::optional<int> {
			auto const v = cls.find_member( path );
			if( not v ) {
				return std::nullopt;
			}
			return from_json<int>( v );
		};
		// '.' and '[' in names are escaped in a path
		daw_ensure( int_at( R"(a\.b.c\[d)" ) == 1 );
		daw_ensure( int_at( R"(a\.b.x[2].y)" ) == 3 );
		daw_ensure( int_at( R"(a\.b.x[1])" ) == 20 );
		daw_ensure( int_at( "plain.q" ) == 4 );
		daw_ensure( int_at( "a[1].b" ) == 2 );
		// Escaped names that differ, are longer, or are shorter
		daw_ensure( not int_at( R"(a\.c)" ) );
		daw_ensure( not int_at( R"(a\.bb)" ) );
		daw_ensure( not int_at( R"(a\.)" ) );
		daw_ensure( not int_at( "plain.zz" ) );
		daw_ensure( from_json<int>( json_value( "[7,8]" ).find_member( "[1]" ) ) ==
		            8 );

		// The same paths given to from_json
		daw_ensure( from_json<int>( class_doc, R"(a\.b.c\[d)" ) == 1 );
		daw_ensure( from_json<int>( class_doc, R"(a\.b.x[2].y)" ) == 3 );
		daw_ensure( from_json<int>( class_doc, "plain.q" ) == 4 );
#if defined( DAW_USE_EXCEPTIONS )
		auto const not_found = []( std::string_view path ) {
			try {
				(void)from_json<int>( class_doc, path );
			} catch( json_exception const &jex ) {
				return jex.reason_type( ) == ErrorReason::JSONPathNotFound;
			}
			return false;
		};
		daw_ensure( not_found( R"(a\.b.x[5])" ) );
		daw_ensure( not_found( "plain.zz" ) );
		daw_ensure( not_found( R"(a\.c)" ) );
#endif
	}

	/// Paths whose first component is escaped or empty, names ending in an
	/// escaped backslash, and indexes past the end
	void path_edge_cases( ) {
		static constexpr std::string_view doc =
		  R"({"y\\":2,".x":1,"[z":3,"arr":[10,20,30],"e":[],"":{"x":4,"":5}})";
		daw_ensure( from_json<int>( doc, R"(\.x)" ) == 1 );
		daw_ensure( from_json<int>( doc, R"(\[z)" ) == 3 );
		daw_ensure( from_json<int>( doc, "arr[0]" ) == 10 );
		daw_ensure( from_json<int>( doc, "arr[2]" ) == 30 );
		// An empty component is the member named ""
		daw_ensure( from_json<int>( doc, ".x" ) == 4 );
		daw_ensure( from_json<int>( doc, ".." ) == 5 );
		// A name ending in an escaped backslash ends at the next quote, so the
		// members after it are still found
		daw_ensure( from_json<int>( R"({"y\\":2,"z":3})", "z" ) == 3 );
		daw_ensure( from_json<int>( R"({"y\\\\":2,"z":3})", "z" ) == 3 );
		daw_ensure( from_json<int>( json_value( doc ).find_class_member( "arr" )
		                              .find_member( "[1]" ) ) == 20 );
#if defined( DAW_USE_EXCEPTIONS )
		auto const reason = []( std::string_view json, std::string_view path ) {
			try {
				(void)from_json<int>( json, path );
			} catch( json_exception const &jex ) {
				return jex.reason_type( );
			}
			return ErrorReason::Unknown;
		};
		daw_ensure( reason( doc, "arr[3]" ) == ErrorReason::JSONPathNotFound );

		// json_array_range finds its array with its own path walk
		auto const range_sum = []( std::string_view json, std::string_view path ) {
			int sum = 0;
			for( int v : json_array_range<int>( json, path ) ) {
				sum += v;
			}
			return sum;
		};
		auto const range_reason = []( std::string_view json,
		                              std::string_view path ) {
			try {
				for( int v : json_array_range<int>( json, path ) ) {
					(void)v;
				}
			} catch( json_exception const &jex ) {
				return jex.reason_type( );
			}
			return ErrorReason::Unknown;
		};
		daw_ensure( range_sum( R"({".x":[1,2]})", R"(\.x)" ) == 3 );
		daw_ensure( range_sum( R"({"a.b":[2],"ab":[3]})", R"(a\.b)" ) == 2 );
		daw_ensure( range_sum( R"({"a.b":[2],"ab":[3]})", "ab" ) == 3 );
		daw_ensure( range_sum( R"({"a[b":[4]})", R"(a\[b)" ) == 4 );
		daw_ensure( range_sum( R"({"abc":[9],"ab":[5]})", "ab" ) == 5 );
		daw_ensure( range_sum( R"({"a":[[1],[2,3]]})", "a[1]" ) == 5 );
		daw_ensure( range_sum( "[7,8]", "" ) == 15 );
		// An index at or past the end of the array is not found
		for( auto const &[json, path] :
		     { std::pair<std::string_view, std::string_view>{ R"({"a":[[1],[2]]})",
		                                                      "a[2]" },
		       { R"({"a":[[1],[2]]})", "a[5]" },
		       { R"({"a":[[1],[2],]})", "a[2]" },
		       { R"({"a":[]})", "a[0]" },
		       { R"({"a":[[1]]})", "a[99999999999999999999999]" },
		       { R"({"a":{}})", "a.b" },
		       { R"({"a":{"c":[1]}})", "a.b" } } ) {
			daw_ensure( range_reason( json, path ) ==
			            ErrorReason::JSONPathNotFound );
		}
		daw_ensure( reason( doc, "arr[9]" ) == ErrorReason::JSONPathNotFound );
		daw_ensure( reason( doc, "e[0]" ) == ErrorReason::JSONPathNotFound );
		daw_ensure( reason( doc, "arr.x" ) == ErrorReason::JSONPathNotFound );
		daw_ensure( reason( "[1,2,{\"a\":5}]", "[3]" ) ==
		            ErrorReason::JSONPathNotFound );
		daw_ensure( reason( "[1,2,{\"a\":5}]", "[1].a" ) ==
		            ErrorReason::JSONPathNotFound );
		// A name with an escaped quote needs AllowEscapedNames
		daw_ensure( reason( R"({"y\"":2,"z":3})", "z" ) ==
		            ErrorReason::InvalidString );
		daw_ensure( from_json<int>( std::string_view( R"({"y\"":2,"z":3})" ), "z",
		                            options::parse_flags<
		                              options::AllowEscapedNames::yes> ) == 3 );
#endif
		daw_ensure( from_json<int>( "[1,2,{\"a\":5}]", "[2].a" ) == 5 );
	}

	void value_state( ) {
		auto state = json_value_state( class_doc );
		daw_ensure( state.size( ) == 13 );
		// Index lookups that are already known, then names
		daw_ensure( from_json<int>( state[2] ) == 7 );
		daw_ensure( from_json<int>( state[std::size_t{ 0 }] ) == -1 );
		daw_ensure( from_json<int>( state[-13] ) == -1 );
		daw_ensure( state.name_of( 1 ) == std::optional<std::string_view>( "z" ) );
		daw_ensure( state.name_of( -1 ) ==
		            std::optional<std::string_view>( "plain" ) );
		daw_ensure( not state.name_of( 99 ) );
		daw_ensure( not state.name_of( -99 ) );
		daw_ensure( state.name_of( -13 ) == std::optional<std::string_view>( "n" ) );
		daw_ensure( not state.name_of( -14 ) );
		daw_ensure( from_json<int>( *state.at( -13 ) ) == -1 );
		daw_ensure( from_json<int>( *state.at( 4 ) ) == 9 );
		daw_ensure( not state.at( -14 ) and not state.at( 13 ) );
		daw_ensure( from_json<int>( state["eight"] ) == 8 );
		daw_ensure( state.index_of( "t" ) == 5 );
		daw_ensure( state.index_of( "missing" ) == 13 );
		daw_ensure( state.contains( "o" ) and not state.contains( "missing" ) );
		daw_ensure( state.contains( std::size_t{ 12 } ) and
		            not state.contains( std::size_t{ 13 } ) );
		daw_ensure( not state.at( "missing" ) );

		// Lookups on a fresh state start from the first member
		auto fresh = json_value_state( class_doc );
		daw_ensure( from_json<int>( fresh[3] ) == 8 );
		auto by_name = json_value_state( class_doc );
		daw_ensure( from_json<int>( by_name["nine"] ) == 9 );
		daw_ensure( from_json<int>( by_name[std::size_t{ 1 }] ) == 0 );

		// An array's elements have no name
		auto arr = json_value_state( array_doc );
		daw_ensure( arr.size( ) == std::size( array_types ) );
		daw_ensure( arr.name_of( 0 ) == std::optional<std::string_view>( "" ) );
		daw_ensure( arr[14].type( ) == base_t::String );

		// After reset to a value that is neither, there is nothing to count
		for( auto doc : { "1", "true", "\"s\"", "null" } ) {
			arr.reset( json_value( doc ) );
			daw_ensure( arr.size( ) == 0 );
		}
		arr.reset( json_value( "[1,2]" ) );
		daw_ensure( arr.size( ) == 2 );
	}
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	types_and_iteration( );
	member_paths( );
	path_edge_cases( );
	value_state( );
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

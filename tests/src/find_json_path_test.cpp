// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include "defines.h"

#include <daw/json/daw_json_find_path.h>
#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <string>
#include <string_view>
#include <vector>

namespace {
	using namespace std::string_view_literals;

	/// The JSON Path to the value starting at the first occurrence of needle in
	/// doc
	std::string path_to( std::string_view doc, std::string_view needle ) {
		auto const pos = doc.find( needle );
		daw_ensure( pos != std::string_view::npos );
		return daw::json::find_json_path_to( std::data( doc ) + pos,
		                                     std::data( doc ) );
	}

	constexpr std::string_view doc =
	  R"({"a":1,"b":[10,true,"str",null,{"c":[1,2,{"d":false}]}],"e":{"f":"g"}})"sv;

	void paths_to_each_kind_of_value( ) {
		// Numbers, bools, strings and nulls, as class members and array elements
		daw_ensure( path_to( doc, "1," ) == ".a" );
		daw_ensure( path_to( doc, "10" ) == ".b[0]" );
		daw_ensure( path_to( doc, "true" ) == ".b[1]" );
		daw_ensure( path_to( doc, R"("str")" ) == ".b[2]" );
		daw_ensure( path_to( doc, "null" ) == ".b[3]" );
		daw_ensure( path_to( doc, "false" ) == ".b[4].c[2].d" );
		daw_ensure( path_to( doc, R"("g")" ) == ".e.f" );
		// A position inside a value's text still names that value
		daw_ensure( path_to( doc, "rue" ) == ".b[1]" );
	}

	void path_stack_nodes( ) {
		auto const pos = doc.find( "false" );
		auto const stack = daw::json::find_json_path_stack_to(
		  std::data( doc ) + pos, std::data( doc ) );
		daw_ensure( daw::json::to_json_path_string( stack ) == ".b[4].c[2].d" );
		daw_ensure( not stack.empty( ) );
		auto const &leaf = stack.back( );
		daw_ensure( leaf.name( ) == "d" );
		daw_ensure( leaf.index( ) == -1 );
		daw_ensure( leaf.type( ) == daw::json::JsonBaseParseTypes::Bool );
		daw_ensure( leaf.value_start( ) == std::data( doc ) + pos );
	}

	void no_path( ) {
		// Null pointers and a location before the document have no path
		daw_ensure( daw::json::find_json_path_stack_to( nullptr, std::data( doc ) )
		              .empty( ) );
		daw_ensure( daw::json::find_json_path_stack_to( std::data( doc ), nullptr )
		              .empty( ) );
		daw_ensure( daw::json::find_json_path_stack_to( std::data( doc ),
		                                                std::data( doc ) + 1 )
		              .empty( ) );
		// The root itself has no name or index
		daw_ensure( daw::json::find_json_path_to( "42", "42" ) == "" );
	}

	void line_and_column( ) {
		constexpr std::string_view multi_line = "{\n  \"a\": [\n    1,\n    x\n  ]\n}";
		auto const pos = multi_line.find( 'x' );
		auto const loc = std::data( multi_line ) + pos;
		daw_ensure( daw::json::find_line_number_of( loc, std::data( multi_line ) ) ==
		            3 );
		daw_ensure( daw::json::find_column_number_of(
		              loc, std::data( multi_line ) ) == 4 );
	}

#if defined( DAW_USE_EXCEPTIONS )
	/// The path to where a parse error was found, a value of the wrong type in
	/// an otherwise valid document
	void path_to_parse_error( ) {
		constexpr std::string_view bad = R"({"a":{"b":[1,2,"s"]}})"sv;
		auto found = false;
		try {
			(void)daw::json::from_json<std::vector<int>>( bad, "a.b" );
		} catch( daw::json::json_exception const &jex ) {
			found = true;
			daw_ensure( jex.parse_location( ) != nullptr );
			daw_ensure( daw::json::find_json_path_to( jex, std::data( bad ) ) ==
			            ".a.b[2]" );
			daw_ensure(
			  daw::json::to_json_path_string(
			    daw::json::find_json_path_stack_to( jex, std::data( bad ) ) ) ==
			  ".a.b[2]" );
		}
		daw_ensure( found );
	}

	/// In a malformed document the path still leads to the error: the walk
	/// reaches it in document order instead of stopping at the first class or
	/// array that holds it
	void path_in_malformed_document( ) {
		auto const at = []( std::string_view d, std::string_view needle ) {
			return path_to( d, needle );
		};
		// The error is in the text of a value
		daw_ensure( at( R"({"a":{"b":[1,2,3x]}})", "x" ) == ".a.b[2]" );
		daw_ensure( at( R"({"a":{"b":[1,2,tru]}})", "tru" ) == ".a.b[2]" );
		daw_ensure( at( R"({"a":{"b":[1,2,3],"c":nul}})", "nul" ) == ".a.c" );
		daw_ensure( at( R"({"a":[{"b":1},{"c":2x}]})", "x" ) == ".a[1].c" );
		daw_ensure( at( R"({"a":{"b":[1,2,3],"c":[4,5}})", "}}" ) == ".a.c[1]" );
		// Nothing there is a value, so the path is to what holds it
		daw_ensure( at( R"({"a":{"b":[1,2,x]}})", "x" ) == ".a.b" );
		daw_ensure( at( R"({"a":{"b":[1,2,3]x}})", "x" ) == ".a.b" );

		// From the exception, whose location is the bad character
		constexpr std::string_view bad = R"({"a":{"b":[1,2,3x]}})"sv;
		auto found = false;
		try {
			(void)daw::json::from_json<std::vector<int>>( bad, "a.b" );
		} catch( daw::json::json_exception const &jex ) {
			found = true;
			daw_ensure( jex.parse_location( ) == std::data( bad ) + bad.find( 'x' ) );
			daw_ensure( daw::json::find_json_path_to( jex, std::data( bad ) ) ==
			            ".a.b[2]" );
		}
		daw_ensure( found );
	}
#endif
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	paths_to_each_kind_of_value( );
	path_stack_nodes( );
	no_path( );
	line_and_column( );
#if defined( DAW_USE_EXCEPTIONS )
	path_to_parse_error( );
	path_in_malformed_document( );
#endif
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

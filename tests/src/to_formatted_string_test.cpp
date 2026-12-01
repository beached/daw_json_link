// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// to_formatted_string shows the line, column and the text before the error,
// without reading outside of the document
// https://github.com/beached/daw_json_link/issues/507

#define DAW_JSON_NO_COLOUR

#include <daw/json/daw_json_link.h>

#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

bool contains( std::string const &str, std::string_view part ) {
	return str.find( part ) != std::string::npos;
}

bool has_location( std::string const &str ) {
	return contains( str, "location:" );
}

template<typename T = int>
std::optional<daw::json::json_exception>
parse_error( std::string_view json_doc ) {
	try {
		(void)daw::json::from_json_array<T>( json_doc );
	} catch( daw::json::json_exception const &je ) { return je; }
	return std::nullopt;
}

// Parse from an exact size heap buffer, so a sanitizer sees any read outside of
// the document, and format the error with the std::string_view overload
template<typename T = int>
std::string format_error( std::string_view json_doc ) {
	auto buff = std::make_unique<char[]>( json_doc.size( ) );
	std::memcpy( buff.get( ), json_doc.data( ), json_doc.size( ) );
	auto const doc = std::string_view( buff.get( ), json_doc.size( ) );
	auto const je = parse_error<T>( doc );
	daw_ensure( je.has_value( ) );
	return daw::json::to_formatted_string( *je, doc );
}

// Same with a zero terminated document and the char const * overload
std::string format_error_zstring( std::string const &json_doc ) {
	auto const je = parse_error( json_doc );
	daw_ensure( je.has_value( ) );
	return daw::json::to_formatted_string( *je, json_doc.c_str( ) );
}

int main( ) {
#if defined( DAW_USE_EXCEPTIONS )
	// Error near the start of the document
	auto result = format_error( "[1,x]" );
	daw_ensure( contains( result, "line: 1 col: 4" ) );
	daw_ensure( contains( result, "\"[1,x\"" ) );

	result = format_error_zstring( "[1,x]" );
	daw_ensure( contains( result, "line: 1 col: 4" ) );
	daw_ensure( contains( result, "\"[1,x\"" ) );

	// Error at the first character
	result = format_error( "x" );
	daw_ensure( contains( result, "line: 1 col: 1" ) );
	daw_ensure( contains( result, "\"x\"" ) );

	// Column is counted from the last newline
	result = format_error( "[1,2,\n3,x]" );
	daw_ensure( contains( result, "line: 2 col: 3" ) );

	result = format_error( "\nx" );
	daw_ensure( contains( result, "line: 2 col: 1" ) );
	daw_ensure( contains( result, "\"x\"" ) );

	result = format_error( "[1,\n2,\n\n x]" );
	daw_ensure( contains( result, "line: 4 col: 2" ) );

	// CR LF line endings, the line break is not shown
	result = format_error( "[1,\r\nx]" );
	daw_ensure( contains( result, "line: 2 col: 1" ) );
	daw_ensure( contains( result, "\"[1,x\"" ) );

	// Error at the end of a document that is not zero terminated
	result = format_error( "[1,2" );
	daw_ensure( contains( result, "line: 1 col: 5" ) );
	daw_ensure( contains( result, "\"[1,2\"" ) );

	// Only up to 50 characters before the error are shown. With 49 before it,
	// all of them are
	result = format_error( "[" + std::string( 47, '1' ) + ",x]" );
	daw_ensure( contains( result, "line: 1 col: 50" ) );
	daw_ensure( contains( result, "\"[" + std::string( 47, '1' ) + ",x\"" ) );

	// With 51 before it, the first is dropped
	result = format_error( "[" + std::string( 49, '1' ) + ",x]" );
	daw_ensure( contains( result, "line: 1 col: 52" ) );
	daw_ensure( contains( result, "\"" + std::string( 49, '1' ) + ",x\"" ) );

	// Quotes in the shown text are escaped when DAW_JSON_NO_COLOUR is defined
	result = format_error<std::string>( R"(["a",x])" );
	daw_ensure( contains( result, R"("[\"a\",x")" ) );

	// Only the reason when there is no document, or the error is not in it
	auto const je = parse_error( "[1,x]" );
	daw_ensure( je.has_value( ) );
	result = daw::json::to_formatted_string( *je );
	daw_ensure( contains( result, "reason: " ) and not has_location( result ) );
	result = daw::json::to_formatted_string( *je, nullptr );
	daw_ensure( contains( result, "reason: " ) and not has_location( result ) );
	result = daw::json::to_formatted_string( *je, std::string_view( ) );
	daw_ensure( contains( result, "reason: " ) and not has_location( result ) );
	auto const other_doc = std::string( "[1,x]" );
	result = daw::json::to_formatted_string( *je, other_doc );
	daw_ensure( contains( result, "reason: " ) and not has_location( result ) );
#endif
}

// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include <daw/json/daw_json_link.h>

#include <cstring>
#include <memory>
#include <string_view>
#include <vector>

// Parse from an exact size heap buffer that is not zero terminated, so a
// sanitizer sees any read past the end of the document
std::vector<int> parse( std::string_view json_doc ) {
	auto buff = std::make_unique<char[]>( json_doc.size( ) );
	std::memcpy( buff.get( ), json_doc.data( ), json_doc.size( ) );
	return daw::json::from_json_array<int>(
	  std::string_view( buff.get( ), json_doc.size( ) ) );
}

void expect_error( std::string_view json_doc,
                   daw::json::ErrorReason expected_reason ) {
	bool has_error = false;
	try {
		(void)parse( json_doc );
	} catch( daw::json::json_exception const &e ) {
		has_error = e.reason_type( ) == expected_reason;
	}
	daw_ensure( has_error );
}

int main( ) {
	daw_ensure( parse( "[1,2]" ) == std::vector<int>{ 1, 2 } );
	daw_ensure( parse( "  [1,2]  " ) == std::vector<int>{ 1, 2 } );
	daw_ensure( parse( "\n\t[1]\r\n" ) == std::vector<int>{ 1 } );

#if defined( DAW_USE_EXCEPTIONS )
	// A document that is only whitespace has no array and must not be read past
	// its end
	expect_error( " ", daw::json::ErrorReason::InvalidArrayStart );
	expect_error( "   ", daw::json::ErrorReason::InvalidArrayStart );
	expect_error( "\n\t\r ", daw::json::ErrorReason::InvalidArrayStart );
	expect_error( "  x", daw::json::ErrorReason::InvalidArrayStart );
	expect_error( "", daw::json::ErrorReason::EmptyJSONDocument );
#endif
}

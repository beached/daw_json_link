// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// String output escapes: each named escape, control characters, and code
// points of every UTF-8 length, written as they are or escaped with
// EightBitModes::DisallowHigh.  Each goes through a contiguous string short
// and long enough for the SIMD writer, and a container that is not
// contiguous, which escapes one code point at a time
//

#include "defines.h"

#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <deque>
#include <iostream>
#include <string>
#include <string_view>

namespace {
	using namespace daw::json;

	using escape_high = json_string_no_name<
	  std::string, options::string_opt( options::EightBitModes::DisallowHigh )>;
	using chars = std::deque<char>;
	using chars_json = json_string_no_name<chars>;
	using chars_escape_high = json_string_no_name<
	  chars, options::string_opt( options::EightBitModes::DisallowHigh )>;

	// U+00E9, U+20AC and U+1F600: two, three and four bytes of UTF-8
	constexpr std::string_view text = "a\b\f\x01\x1f\"\\/\n\r\t \xC3\xA9\xE2\x82\xAC"
	                                  "\xF0\x9F\x98\x80";
	constexpr std::string_view escaped_ascii =
	  "a\\b\\f\\u0001\\u001F\\\"\\\\/\\n\\r\\t ";
	constexpr std::string_view as_utf8 = "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80";
	constexpr std::string_view as_escapes = "\\u00E9\\u20AC\\uD83D\\uDE00";

	std::string in_quotes( std::string_view s ) {
		return '"' + std::string( s ) + '"';
	}

	void expect( std::string const &actual, std::string const &expected,
	             char const *what ) {
		if( actual != expected ) {
			std::cerr << what << "\n  got:      " << actual
			          << "\n  expected: " << expected << '\n';
		}
		daw_ensure( actual == expected );
	}

	void escapes( ) {
		auto const s = std::string( text );
		auto const utf8 = in_quotes( std::string( escaped_ascii ) +
		                          std::string( as_utf8 ) );
		auto const high = in_quotes( std::string( escaped_ascii ) +
		                          std::string( as_escapes ) );
		expect( to_json( s ), utf8, "std::string" );
		expect( to_json<escape_high>( s ), high, "std::string, DisallowHigh" );
		auto const d = chars( s.begin( ), s.end( ) );
		expect( to_json<chars_json>( d ), utf8, "deque" );
		expect( to_json<chars_escape_high>( d ), high, "deque, DisallowHigh" );

		// Long enough for the SIMD writer, with escapes at both ends
		auto const padding = std::string( 100, 'x' );
		auto const long_s = s + padding + s;
		auto const long_utf8 = in_quotes( std::string( escaped_ascii ) +
		                               std::string( as_utf8 ) + padding +
		                               std::string( escaped_ascii ) +
		                               std::string( as_utf8 ) );
		expect( to_json( long_s ), long_utf8, "long std::string" );

		// Each code point alone, so each is first and last in its string
		expect( to_json( std::string( "\b" ) ), "\"\\b\"", "\\b alone" );
		expect( to_json( std::string( "\f" ) ), "\"\\f\"", "\\f alone" );
		expect( to_json<chars_escape_high>( chars{ '\xF0', '\x9F', '\x98', '\x80' } ),
		        "\"\\uD83D\\uDE00\"", "U+1F600 alone in deque" );
		// The largest code point
		expect( to_json<escape_high>( std::string( "\xF4\x8F\xBF\xBF" ) ),
		        "\"\\uDBFF\\uDFFF\"", "U+10FFFF, DisallowHigh" );
		expect( to_json<chars_json>( chars{ '\xF4', '\x8F', '\xBF', '\xBF' } ),
		        "\"\xF4\x8F\xBF\xBF\"", "U+10FFFF in deque" );
	}

	/// Invalid UTF-8 is an error by default.  RestrictedStringOutput::None
	/// writes its first byte as the code point instead
	void invalid_utf8( ) {
		auto const bad = std::string( "x\xFFy" );
		constexpr auto no_restriction =
		  options::output_flags<options::RestrictedStringOutput::None>;
		expect( to_json<escape_high>( bad, no_restriction ), "\"x\\u00FFy\"",
		        "invalid byte, DisallowHigh" );
		expect( to_json( bad, no_restriction ), "\"x\xC3\xBFy\"",
		        "invalid byte as U+00FF" );
		expect( to_json<chars_escape_high>( chars( bad.begin( ), bad.end( ) ),
		                                    no_restriction ),
		        "\"x\\u00FFy\"", "invalid byte in deque, DisallowHigh" );
#if defined( DAW_USE_EXCEPTIONS )
		auto const error = [&]( auto f ) {
			try {
				(void)f( );
			} catch( json_exception const &jex ) { return jex.reason_type( ); }
			return ErrorReason::Unknown;
		};
		daw_ensure( error( [&] { return to_json<escape_high>( bad ); } ) ==
		            ErrorReason::InvalidUTFCodepoint );
		daw_ensure( error( [&] {
			            return to_json<chars_escape_high>(
			              chars( bad.begin( ), bad.end( ) ) );
		            } ) == ErrorReason::InvalidUTFCodepoint );
		daw_ensure(
		  error( [&] {
			  return to_json(
			    std::string( "\xC3\xA9" ),
			    options::output_flags<
			      options::RestrictedStringOutput::OnlyAllow7bitStrings> );
		  } ) == ErrorReason::InvalidStringHighASCII );
#endif
	}
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	escapes( );
	invalid_utf8( );
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

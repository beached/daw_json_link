// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include <daw/json/daw_json_link.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

/***
 * This example shows how to parse a utf8 JSON string with the result being a
 * std::u16string. This applies equally to std::wstring on windows, I believe.
 */

struct ToConverter {
	std::u16string operator( )( ) const {
		return { };
	}

	std::u16string operator( )( std::string_view sv ) const {
		auto result = std::u16string( );
		result.reserve( sv.size( ) );
		while( not sv.empty( ) ) {
			auto const [cp, size] = daw::json::json_details::parse_utf8_codepoint(
			  std::data( sv ), std::size( sv ) );
			// size is 0 when it is not valid UTF-8
			daw_ensure( size != 0 );
			if( cp < 0x10000U ) {
				result += static_cast<char16_t>( cp );
			} else {
				// Surrogate pair
				result += static_cast<char16_t>( 0xD7C0U + ( cp >> 10U ) );
				result += static_cast<char16_t>( 0xDC00U + ( cp & 0x3FFU ) );
			}
			sv.remove_prefix( size );
		}
		return result;
	}
};

struct FromConverter {
	std::string operator( )( std::u16string const &str ) const {
		auto result = std::string( );
		result.reserve( str.size( ) * 3 );
		auto out = daw::json::serialization_policy<std::string>( result );
		for( std::size_t n = 0; n < str.size( ); ++n ) {
			std::uint32_t cp = str[n];
			if( cp >= 0xD800U and cp <= 0xDFFFU ) {
				// A high surrogate must be followed by a low surrogate
				daw_ensure( cp <= 0xDBFFU and n + 1 < str.size( ) );
				++n;
				std::uint32_t const low = str[n];
				daw_ensure( low >= 0xDC00U and low <= 0xDFFFU );
				cp = 0x10000U + ( ( cp - 0xD800U ) << 10U ) + ( low - 0xDC00U );
			}
			daw::json::json_details::utf32_to_utf8( cp, out );
		}
		return result;
	}
};

using json_u16string =
  daw::json::json_custom_no_name<std::u16string, ToConverter, FromConverter>;

int main( ) {
	std::string in_str = R"json(["testing🎉", "🙈monkey"])json";

	puts( "Before" );
	puts( in_str.c_str( ) );

	std::vector<std::u16string> ary =
	  daw::json::from_json_array<json_u16string>( in_str );

	daw_ensure( ary.size( ) == 2 );
	daw_ensure( ary[0] == u"testing\U0001F389" );
	daw_ensure( ary[1] == u"\U0001F648monkey" );

	auto out_str = daw::json::to_json_array<json_u16string>( ary );

	puts( "After" );
	puts( out_str.c_str( ) );
	daw_ensure( daw::json::from_json_array<json_u16string>( out_str ) == ary );
}

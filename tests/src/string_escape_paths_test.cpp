// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Strings with escapes through every string scanning path: checked and
// unchecked input, zero terminated or not, strict escapes or not, and the
// compile time execution mode run at runtime.  The lengths cover the 8 and 4
// byte scanning steps and their tails.
//

#include "defines.h"

#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
	namespace options = daw::json::options;

	struct case_t {
		std::string json_body; // between the quotes
		std::string decoded;
	};

	/// Plain text of size n, then an escape, then more text, at every size
	/// from 0 to 20, so escapes and quotes land on each byte of a scanning
	/// step
	std::vector<case_t> make_cases( ) {
		auto result = std::vector<case_t>{ };
		static constexpr std::pair<std::string_view, std::string_view> escapes[] = {
		  { R"(\")", "\"" },
		  { R"(\\)", "\\" },
		  { R"(\/)", "/" },
		  { R"(\b)", "\b" },
		  { R"(\f)", "\f" },
		  { R"(\n)", "\n" },
		  { R"(\r)", "\r" },
		  { R"(\t)", "\t" },
		  { R"(\u00e9)", "\xc3\xa9" },
		  { R"(\u20ac)", "\xe2\x82\xac" },
		  { R"(\ud83d\ude00)", "\xf0\x9f\x98\x80" },
		  // A run of escaped backslashes before the closing quote
		  { R"(\\\\\\)", R"(\\\)" },
		};
		for( std::size_t n = 0; n <= 20; ++n ) {
			auto const prefix = std::string( n, 'a' );
			result.push_back( { prefix, prefix } );
			for( auto const &[esc, dec] : escapes ) {
				result.push_back( { prefix + std::string( esc ) + "z",
				                    prefix + std::string( dec ) + "z" } );
				result.push_back(
				  { prefix + std::string( esc ), prefix + std::string( dec ) } );
			}
		}
		return result;
	}

	// The flags are a function argument, not a template argument, as class
	// types are template arguments only from C++20
	template<bool ZeroTerminated, typename Flags>
	void decodes_all( std::vector<case_t> const &cases, Flags flags ) {
		for( auto const &c : cases ) {
			// std::string's buffer is zero terminated, as ZeroTerminatedString
			// requires.  The unterminated view below is only parsed when that is
			// not assumed
			auto const json = '"' + c.json_body + '"';
			auto const as_string = daw::json::from_json<std::string>( json, flags );
			daw_ensure( as_string == c.decoded );
			// A view that is not followed by a zero, unlike std::string's buffer
			auto const padded = json + 'X';
			auto const unterminated = std::string_view( padded ).substr(
			  0, std::size( json ) );
			if constexpr( not ZeroTerminated ) {
				daw_ensure( daw::json::from_json<std::string>( unterminated, flags ) ==
				            c.decoded );
			}

			// As an array element, so the string is followed by more document
			auto const elements =
			  daw::json::from_json_array<std::string, std::vector<std::string>>(
			    "[\"" + c.json_body + "\",\"x\"]", flags );
			daw_ensure( elements.size( ) == 2 );
			daw_ensure( elements[0] == c.decoded );
			daw_ensure( elements[1] == "x" );
		}
	}

#if defined( DAW_USE_EXCEPTIONS )
	template<typename Flags>
	bool rejects( std::string const &json, Flags flags ) {
		try {
			(void)daw::json::from_json<std::string>( json, flags );
		} catch( daw::json::json_exception const & ) { return true; }
		return false;
	}

	/// Strict escapes reject control characters and escapes JSON does not have,
	/// in each scanning path
	template<typename Flags>
	void strict_rejects( Flags flags ) {
		for( std::size_t n = 0; n <= 20; ++n ) {
			auto const prefix = std::string( n, 'a' );
			daw_ensure( rejects( '"' + prefix + "\x01z\"", flags ) );
			daw_ensure( rejects( '"' + prefix + "\\qz\"", flags ) );
			daw_ensure( rejects( '"' + prefix + "\\x41\"", flags ) );
		}
	}

	/// A string that ends before its closing quote is an error, with the end
	/// on each byte of a scanning step, after plain text, after an escaped
	/// quote, and after a lone backslash
	template<typename Flags>
	void unterminated_rejects( Flags flags ) {
		for( std::size_t n = 0; n <= 20; ++n ) {
			auto const prefix = std::string( n, 'a' );
			daw_ensure( rejects( '"' + prefix, flags ) );
			daw_ensure( rejects( '"' + prefix + "\\\"", flags ) );
			daw_ensure( rejects( '"' + prefix + "\\", flags ) );
			daw_ensure( rejects( '"' + prefix + "\\\\", flags ) );
		}
	}
#endif

	template<options::ExecModeTypes Mode, options::ZeroTerminatedString Zero>
	void each_policy( std::vector<case_t> const &cases ) {
		constexpr bool zero = Zero == options::ZeroTerminatedString::yes;
		decodes_all<zero>( cases, options::parse_flags<Mode, Zero> );
		decodes_all<zero>(
		  cases, options::parse_flags<Mode, Zero, options::CheckedParseMode::no> );
		decodes_all<zero>(
		  cases,
		  options::parse_flags<Mode, Zero, options::ExcludeSpecialEscapes::yes> );
#if defined( DAW_USE_EXCEPTIONS )
		strict_rejects(
		  options::parse_flags<Mode, Zero, options::ExcludeSpecialEscapes::yes> );
		unterminated_rejects( options::parse_flags<Mode, Zero> );
		unterminated_rejects(
		  options::parse_flags<Mode, Zero, options::ExcludeSpecialEscapes::yes> );
#endif
	}
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	auto const cases = make_cases( );
	each_policy<options::ExecModeTypes::compile_time,
	            options::ZeroTerminatedString::no>( cases );
	each_policy<options::ExecModeTypes::compile_time,
	            options::ZeroTerminatedString::yes>( cases );
	each_policy<options::ExecModeTypes::default_mode,
	            options::ZeroTerminatedString::no>( cases );
	each_policy<options::ExecModeTypes::default_mode,
	            options::ZeroTerminatedString::yes>( cases );
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

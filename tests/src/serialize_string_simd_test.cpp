// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Checks the SIMD escape scan used when serializing strings against a scalar
// reference for every start alignment and with escapes and non-ASCII
// sequences placed around block boundaries and at the end of the string.
// The SIMD UTF-8 validation is checked against a strict scalar validator,
// and invalid UTF-8 must still be reported when serializing.

#include "daw/json/daw_json_link.h"

#include <daw/daw_ensure.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace {
	using namespace daw::json;

	constexpr std::size_t max_block_size = 64;

	char hex_digit( unsigned v ) {
		return static_cast<char>( v < 10 ? '0' + v : 'A' + ( v - 10 ) );
	}

	void append_u16( std::string &out, std::uint32_t v ) {
		out += "\\u";
		out += hex_digit( ( v >> 12U ) & 0xFU );
		out += hex_digit( ( v >> 8U ) & 0xFU );
		out += hex_digit( ( v >> 4U ) & 0xFU );
		out += hex_digit( v & 0xFU );
	}

	std::uint32_t decode_utf8( std::string_view s, std::size_t &pos ) {
		auto const c = static_cast<unsigned char>( s[pos] );
		auto const cont = [&]( std::size_t n ) {
			return static_cast<std::uint32_t>(
			  static_cast<unsigned char>( s[pos + n] ) & 0x3FU );
		};
		std::uint32_t cp;
		if( c < 0xE0U ) {
			cp = ( ( c & 0x1FU ) << 6U ) | cont( 1 );
			pos += 2;
		} else if( c < 0xF0U ) {
			cp = ( ( c & 0x0FU ) << 12U ) | ( cont( 1 ) << 6U ) | cont( 2 );
			pos += 3;
		} else {
			cp = ( ( c & 0x07U ) << 18U ) | ( cont( 1 ) << 12U ) |
			     ( cont( 2 ) << 6U ) | cont( 3 );
			pos += 4;
		}
		return cp;
	}

	// Scalar reference of the escaped string output for valid UTF-8 input
	std::string reference_escape( std::string_view s, bool only_7bit ) {
		std::string out = "\"";
		std::size_t pos = 0;
		while( pos < s.size( ) ) {
			auto const c = static_cast<unsigned char>( s[pos] );
			if( c >= 0x80U ) {
				auto const start = pos;
				auto const cp = decode_utf8( s, pos );
				if( not only_7bit ) {
					out.append( s.substr( start, pos - start ) );
				} else if( cp <= 0xFFFFU ) {
					append_u16( out, cp );
				} else {
					append_u16( out, 0xD7C0U + ( cp >> 10U ) );
					append_u16( out, 0xDC00U + ( cp & 0x3FFU ) );
				}
				continue;
			}
			++pos;
			switch( c ) {
			case '"':
				out += "\\\"";
				break;
			case '\\':
				out += "\\\\";
				break;
			case '\b':
				out += "\\b";
				break;
			case '\f':
				out += "\\f";
				break;
			case '\n':
				out += "\\n";
				break;
			case '\r':
				out += "\\r";
				break;
			case '\t':
				out += "\\t";
				break;
			default:
				if( c < 0x20U ) {
					append_u16( out, c );
				} else {
					out += static_cast<char>( c );
				}
			}
		}
		out += '"';
		return out;
	}

	std::size_t failures = 0;

	void check( std::string_view value, std::string_view what ) {
		auto const expected = reference_escape( value, false );
		auto const actual = to_json( std::string( value ) );
		if( actual != expected ) {
			++failures;
			std::printf( "FAIL %.*s\n  expected: %s\n  actual:   %s\n",
			             static_cast<int>( what.size( ) ), what.data( ),
			             expected.c_str( ), actual.c_str( ) );
		}
		auto const expected7 = reference_escape( value, true );
		using string_7bit_t = json_string_no_name<
		  std::string,
		  options::string_opt( options::EightBitModes::DisallowHigh )>;
		auto const actual7 = to_json<string_7bit_t>( std::string( value ) );
		if( actual7 != expected7 ) {
			++failures;
			std::printf( "FAIL 7bit %.*s\n  expected: %s\n  actual:   %s\n",
			             static_cast<int>( what.size( ) ), what.data( ),
			             expected7.c_str( ), actual7.c_str( ) );
		}
	}

#if defined( DAW_JSON_HAS_SERIALIZE_STRING_SIMD )
	// The scan itself, compared to a byte loop.  Runs on unpadded heap
	// buffers of the exact size so reads outside the string would show up as
	// wrong results if the masking were off.
	void check_find_next_escape( std::string_view value ) {
		auto const buff = std::vector<char>( value.begin( ), value.end( ) );
		char const *const first = buff.data( );
		char const *const last = first + buff.size( );
		for( char const *p = first; p < last; ++p ) {
			char const *expected = p;
			while( expected < last ) {
				auto const c = static_cast<unsigned char>( *expected );
				if( c == '"' or c == '\\' or c < 0x20U or c >= 0x80U ) {
					break;
				}
				++expected;
			}
			auto const actual =
			  json_details::serialize_string_simd::find_next_escape( p, last );
			if( actual != expected ) {
				++failures;
				std::printf( "FAIL find_next_escape size=%zu start=%td expected=%td "
				             "actual=%td\n",
				             value.size( ), p - first, expected - first,
				             actual - first );
				return;
			}
		}
	}
#endif

	/// Strict UTF-8 (RFC 3629): no overlong forms, no surrogates, nothing
	/// past U+10FFFF, no sequence cut short
	bool reference_is_valid_utf8( std::string_view value ) {
		auto const *s = reinterpret_cast<unsigned char const *>( value.data( ) );
		auto const n = value.size( );
		std::size_t i = 0;
		while( i < n ) {
			auto const c = static_cast<unsigned>( s[i] );
			if( c < 0x80U ) {
				++i;
				continue;
			}
			std::size_t len;
			std::uint32_t cp;
			if( ( c & 0xE0U ) == 0xC0U ) {
				len = 2;
				cp = c & 0x1FU;
			} else if( ( c & 0xF0U ) == 0xE0U ) {
				len = 3;
				cp = c & 0x0FU;
			} else if( ( c & 0xF8U ) == 0xF0U ) {
				len = 4;
				cp = c & 0x07U;
			} else {
				return false;
			}
			if( i + len > n ) {
				return false;
			}
			for( std::size_t k = 1; k < len; ++k ) {
				if( ( s[i + k] & 0xC0U ) != 0x80U ) {
					return false;
				}
				cp = ( cp << 6U ) | ( s[i + k] & 0x3FU );
			}
			if( ( len == 2 and cp < 0x80U ) or ( len == 3 and cp < 0x800U ) or
			    ( len == 4 and cp < 0x10000U ) or cp > 0x10FFFFU or
			    ( cp >= 0xD800U and cp <= 0xDFFFU ) ) {
				return false;
			}
			i += len;
		}
		return true;
	}

#if defined( DAW_JSON_HAS_SERIALIZE_STRING_SIMD )
	/// The SIMD validation of value, from an unpadded heap buffer of its exact
	/// size, matches the scalar reference
	void check_is_valid_utf8( std::string_view value ) {
		if( value.empty( ) ) {
			return;
		}
		auto const buff = std::vector<char>( value.begin( ), value.end( ) );
		auto const expected = reference_is_valid_utf8( value );
		auto const actual = json_details::serialize_string_simd::is_valid_utf8(
		  buff.data( ), buff.data( ) + buff.size( ) );
		daw_ensure( actual == expected );
	}

	/// Every 1 and 2 byte sequence, 3 and 4 byte sequences with the bytes
	/// around each boundary, placed so they straddle block boundaries
	void check_utf8_sequences( ) {
		auto const pads = { std::size_t{ 0 }, std::size_t{ 1 },
		                    max_block_size - 3U, max_block_size - 2U,
		                    max_block_size - 1U, max_block_size };
		auto const edges = { 0x00U, 0x7FU, 0x80U, 0x8FU, 0x90U, 0x9FU,
		                     0xA0U, 0xBFU, 0xC0U, 0xFFU };
		for( unsigned a = 0; a < 256U; ++a ) {
			for( auto pad : pads ) {
				auto s = std::string( pad, 'a' ) + static_cast<char>( a );
				check_is_valid_utf8( s );
				check_is_valid_utf8( s + "bb" );
				for( unsigned b = 0; b < 256U; ++b ) {
					auto s2 = s + static_cast<char>( b );
					check_is_valid_utf8( s2 );
					check_is_valid_utf8( s2 + 'z' );
					if( a < 0xE0U ) {
						continue;
					}
					for( auto c : edges ) {
						auto s3 = s2 + static_cast<char>( c );
						check_is_valid_utf8( s3 );
						check_is_valid_utf8( s3 + 'z' );
						if( a < 0xF0U ) {
							continue;
						}
						for( auto d : edges ) {
							check_is_valid_utf8( s3 + static_cast<char>( d ) );
						}
					}
				}
			}
		}
	}

	void append_utf8( std::string &out, std::uint32_t cp ) {
		if( cp < 0x80U ) {
			out += static_cast<char>( cp );
		} else if( cp < 0x800U ) {
			out += static_cast<char>( 0xC0U | ( cp >> 6U ) );
			out += static_cast<char>( 0x80U | ( cp & 0x3FU ) );
		} else if( cp < 0x10000U ) {
			out += static_cast<char>( 0xE0U | ( cp >> 12U ) );
			out += static_cast<char>( 0x80U | ( ( cp >> 6U ) & 0x3FU ) );
			out += static_cast<char>( 0x80U | ( cp & 0x3FU ) );
		} else {
			out += static_cast<char>( 0xF0U | ( cp >> 18U ) );
			out += static_cast<char>( 0x80U | ( ( cp >> 12U ) & 0x3FU ) );
			out += static_cast<char>( 0x80U | ( ( cp >> 6U ) & 0x3FU ) );
			out += static_cast<char>( 0x80U | ( cp & 0x3FU ) );
		}
	}

	/// Random valid text of every length to 300, then with a byte changed,
	/// removed or cut from the end.  The valid strings are also serialized
	/// and compared with the reference
	void check_utf8_random( ) {
		auto rng = std::mt19937_64( 0x7e57 );
		for( int iter = 0; iter < 50'000; ++iter ) {
			std::string s;
			auto const len = static_cast<std::size_t>( rng( ) % 300U );
			while( s.size( ) < len ) {
				std::uint32_t cp;
				switch( rng( ) % 5U ) {
				case 0:
					cp = static_cast<std::uint32_t>( rng( ) % 0x80U );
					break;
				case 1:
					cp = static_cast<std::uint32_t>( 0x80U + rng( ) % 0x780U );
					break;
				case 2:
					do {
						cp = static_cast<std::uint32_t>( 0x800U + rng( ) % 0xF800U );
					} while( cp >= 0xD800U and cp <= 0xDFFFU );
					break;
				case 3:
					cp = static_cast<std::uint32_t>( 0x10000U + rng( ) % 0x100000U );
					break;
				default:
					cp = static_cast<std::uint32_t>( 'a' + rng( ) % 26U );
					break;
				}
				append_utf8( s, cp );
			}
			check_is_valid_utf8( s );
			if( iter % 16 == 0 ) {
				check( s, "random utf8" );
			}
			if( s.empty( ) ) {
				continue;
			}
			auto const pos = static_cast<std::size_t>( rng( ) % s.size( ) );
			switch( rng( ) % 3U ) {
			case 0:
				s[pos] = static_cast<char>( rng( ) );
				break;
			case 1:
				s.erase( pos, 1 );
				break;
			default:
				s.pop_back( );
				break;
			}
			check_is_valid_utf8( s );
		}
	}
#endif

#if defined( DAW_USE_EXCEPTIONS )
	/// Invalid UTF-8 is reported whether the string is shorter than a block
	/// or not, and wherever the bad bytes are.  Needs exceptions: without them
	/// the error handler terminates
	void check_invalid_utf8_errors( ) {
		std::string_view const bad[] = {
		  "\x80",             // lone continuation
		  "\xC3",             // cut short
		  "\xE2\x82",         // cut short
		  "\xF0\x9F\x98",     // cut short
		  "\xFF",             // never valid
		  "\xF4\x90\x80\x80", // past U+10FFFF
		};
		for( auto b : bad ) {
			for( std::size_t len : { std::size_t{ 1 }, std::size_t{ 16 },
			                         std::size_t{ 63 }, std::size_t{ 64 },
			                         std::size_t{ 100 } } ) {
				for( std::size_t pos : { std::size_t{ 0 }, len / 2U, len } ) {
					std::string s( len, 'a' );
					s.insert( pos, b );
					bool threw = false;
					try {
						(void)to_json( s );
					} catch( json_exception const & ) { threw = true; }
					daw_ensure( threw );
				}
			}
		}
	}
#endif

	std::string_view const specials[] = {
	  "\"", "\\", "\n", "\x01", "\x1F", "\t", "/", "\x7F",
	  "\xC3\xA9",         // U+00E9, 2 bytes
	  "\xE2\x82\xAC",     // U+20AC, 3 bytes
	  "\xF0\x9F\x98\x80", // U+1F600, 4 bytes
	};
} // namespace

int main( ) {
	// A buffer with room to place the string at every alignment
	std::string backing( 4 * max_block_size + 2 * max_block_size, 'x' );
	for( std::size_t offset = 0; offset < max_block_size; ++offset ) {
		for( std::size_t len : { std::size_t{ 0 }, std::size_t{ 1 },
		                         std::size_t{ 15 }, std::size_t{ 16 },
		                         std::size_t{ 17 }, std::size_t{ 31 },
		                         std::size_t{ 32 }, std::size_t{ 33 },
		                         std::size_t{ 63 }, std::size_t{ 64 },
		                         std::size_t{ 65 }, std::size_t{ 130 } } ) {
			auto const plain = std::string_view( backing ).substr( offset, len );
			check( plain, "plain" );
		}
	}

	// One special at each position of a string, for string lengths around
	// block sizes, and the same strings at each start alignment
	for( auto special : specials ) {
		for( std::size_t len : { std::size_t{ 16 }, std::size_t{ 32 },
		                         std::size_t{ 64 }, std::size_t{ 100 } } ) {
			for( std::size_t pos = 0; pos + special.size( ) <= len; ++pos ) {
				std::string s( len, 'a' );
				s.replace( pos, special.size( ), special );
				check( s, s );
#if defined( DAW_JSON_HAS_SERIALIZE_STRING_SIMD )
				check_find_next_escape( s );
#endif
			}
		}
	}

	// Dense escapes and mixed content
	{
		std::string s;
		for( int n = 0; n < 200; ++n ) {
			s += specials[static_cast<std::size_t>( n ) % std::size( specials )];
			s.append( static_cast<std::size_t>( n % 7 ), 'b' );
		}
		for( std::size_t offset = 0; offset < max_block_size; ++offset ) {
			std::string padded( offset, 'p' );
			padded += s;
			check( std::string_view( padded ).substr( offset ), "dense" );
		}
#if defined( DAW_JSON_HAS_SERIALIZE_STRING_SIMD )
		check_find_next_escape( s );
#endif
	}

#if defined( DAW_JSON_HAS_SERIALIZE_STRING_SIMD )
	check_utf8_sequences( );
	check_utf8_random( );
#endif
#if defined( DAW_USE_EXCEPTIONS )
	check_invalid_utf8_errors( );
#endif

	if( failures != 0 ) {
		std::printf( "%zu failures\n", failures );
		return 1;
	}
	std::puts( "serialize_string_simd_test passed" );
	return 0;
}

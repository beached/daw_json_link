// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// json_lines_blocks: every line lands in exactly one block, in document order,
// for many documents and block sizes, and parsing the blocks on several threads
// gives the same result as one json_lines_range

#include "defines.h"

#include <daw/json/daw_json_lines_iterator.h>
#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <atomic>
#include <iostream>
#include <cstddef>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

struct line_t {
	int a;
};

namespace daw::json {
	template<>
	struct json_data_contract<line_t> {
		static constexpr char const a[] = "a";
		using type = json_member_list<json_link<a, int>>;
	};
} // namespace daw::json

using blocks_t = daw::json::json_lines_blocks<line_t>;

// Bytes and line feeds in all the blocks; json_lines_iterator::operator* is not
// usable in constant expressions, so this checks the block text only
constexpr std::size_t block_bytes( std::string_view doc, std::size_t bs ) {
	auto const b = blocks_t( doc, bs );
	std::size_t total = 0;
	for( std::size_t i = 0; i < b.size( ); ++i ) {
		total += b.block_document( i ).size( );
	}
	return total;
}
static_assert( block_bytes( "{\"a\":1}\n{\"a\":2}\n{\"a\":3}\n", 5 ) == 24 );
static_assert( block_bytes( "{\"a\":1}\n{\"a\":2}\n{\"a\":3}", 1 ) == 23 );
static_assert( block_bytes( "", 4 ) == 0 );
static_assert( blocks_t( "abcdefghij", 3 ).size( ) == 4 );
static_assert( blocks_t( "abcdefghij", 10 ).size( ) == 1 );
static_assert( blocks_t( "abcdefghij", 0 ).size( ) == 10 );
static_assert( blocks_t( "abcdefghij", static_cast<std::size_t>( -1 ) ).size( ) ==
               1 );
// The second line starts at 8, so block 0 of 5 bytes ends after the first line
// and block 1 (bytes 5 to 9) holds the second
static_assert( blocks_t( "{\"a\":1}\n{\"a\":2}\n", 5 ).block_document( 0 ) ==
               "{\"a\":1}\n" );
static_assert( blocks_t( "{\"a\":1}\n{\"a\":2}\n", 5 ).block_document( 1 ) ==
               "{\"a\":2}\n" );
static_assert( blocks_t( "{\"a\":1}\n{\"a\":2}\n", 5 ).block_document( 2 ).empty( ) );

// n lines {"a":1} .. {"a":n} with padding of varying length, optionally ending
// in a line feed, with CRLF line ends and a blank line
std::string make_doc( int n, bool lf_end, bool crlf, int pad ) {
	auto d = std::string( );
	for( int i = 0; i < n; ++i ) {
		d += "{\"a\":" + std::to_string( i + 1 ) +
		     std::string( static_cast<std::size_t>( ( i * 7 ) % ( pad + 1 ) ), ' ' ) +
		     "}";
		if( i + 1 < n or lf_end ) {
			d += crlf ? "\r\n" : "\n";
		}
		if( i == 2 and n > 3 ) {
			d += "\n";
		}
	}
	return d;
}

void check_blocks( std::string const &doc, std::size_t bs ) {
	int expected_sum = 0;
	int expected_lines = 0;
	for( line_t l : daw::json::json_lines_range<line_t>( doc ) ) {
		expected_sum += l.a;
		++expected_lines;
	}
	auto const blocks = blocks_t( doc, bs );
	test_assert( blocks.size( ) == ( doc.size( ) + bs - 1 ) / bs,
	             "Unexpected block count" );
	// Blocks are contiguous: each non-empty block starts where the last ended
	std::size_t pos = 0;
	int sum = 0;
	int lines = 0;
	int last = 0;
	for( std::size_t i = 0; i < blocks.size( ); ++i ) {
		auto const text = blocks.block_document( i );
		if( not text.empty( ) ) {
			test_assert(
			  static_cast<std::size_t>( text.data( ) - doc.data( ) ) == pos,
			  "Blocks have a gap or overlap" );
			pos += text.size( );
		}
		for( line_t l : blocks[i] ) {
			test_assert( l.a > last, "Lines out of order" );
			last = l.a;
			sum += l.a;
			++lines;
		}
	}
	test_assert( lines == 0 or pos == doc.size( ),
	             "Blocks do not cover the document" );
	test_assert( lines == expected_lines and sum == expected_sum,
	             "Blocks hold different lines than json_lines_range" );
}

// Parse the blocks on several threads, claiming them from a shared counter
int threaded_sum( std::string const &doc, std::size_t bs, unsigned num_threads ) {
	auto const blocks = blocks_t( doc, bs );
	auto next = std::atomic<std::size_t>{ 0 };
	auto sums = std::vector<int>( num_threads );
	auto threads = std::vector<std::thread>( );
	for( unsigned t = 0; t < num_threads; ++t ) {
		threads.emplace_back( [&, t] {
			for( std::size_t i;
			     ( i = next.fetch_add( 1, std::memory_order_relaxed ) ) <
			     blocks.size( ); ) {
				for( line_t l : blocks[i] ) {
					sums[t] += l.a;
				}
			}
		} );
	}
	for( auto &th : threads ) {
		th.join( );
	}
	int sum = 0;
	for( int s : sums ) {
		sum += s;
	}
	return sum;
}

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	for( int n : { 0, 1, 2, 5, 50 } ) {
		for( bool lf_end : { false, true } ) {
			for( bool crlf : { false, true } ) {
				for( int pad : { 0, 40 } ) {
					auto const doc = make_doc( n, lf_end, crlf, pad );
					for( std::size_t bs :
					     { 1U, 2U, 3U, 7U, 8U, 13U, 64U, 100U, 1000U, 1U << 20U } ) {
						check_blocks( doc, bs );
					}
				}
			}
		}
	}

	// A line longer than the block size leaves the blocks it covers empty
	{
		auto const doc =
		  "{\"a\":1" + std::string( 100, ' ' ) + "}\n{\"a\":2}\n";
		auto const blocks = blocks_t( doc, 16 );
		std::size_t empty = 0;
		for( std::size_t i = 0; i < blocks.size( ); ++i ) {
			empty += blocks[i].empty( ) ? 1U : 0U;
		}
		test_assert( blocks.size( ) == 8 and empty == 6,
		             "Expected 6 of 8 blocks to be empty" );
		check_blocks( doc, 16 );
	}

	// Several threads give the same result as one range
	{
		auto const doc = make_doc( 5000, true, false, 40 );
		int expected = 0;
		for( line_t l : daw::json::json_lines_range<line_t>( doc ) ) {
			expected += l.a;
		}
		for( unsigned num_threads : { 1U, 2U, 4U } ) {
			for( std::size_t bs : { 64U, 4096U, 1U << 20U } ) {
				test_assert( threaded_sum( doc, bs, num_threads ) == expected,
				             "Threaded sum differs" );
			}
		}
	}
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

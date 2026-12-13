// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Integers whose bounds are known before they are parsed: the SIMD number
// iterator's spans, class members found out of order, and json_value path
// indices.  These take the
// inline fast path in unsigned_parser, one window ending at the last digit,
// and fall back to unsigned_parser_known for everything else.  Checks every
// length from 1 to 20 digits, the spans the fast path must leave to the
// fallback (leading zeros, non digits in either window, range checked
// max_digits), and numbers ending just after a page boundary, where the
// window cannot be loaded

#include "defines.h"

#include <daw/json/daw_json_link.h>
#include <daw/json/daw_json_simd_iterator.h>

#include <daw/daw_ensure.h>

#if defined( DAW_HAS_SIMD )

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <string_view>
#include <vector>

struct known_bounds_reversed {
	std::uint64_t a;
	std::int64_t b;
};

namespace daw::json {
	template<>
	struct json_data_contract<known_bounds_reversed> {
		static constexpr char const a[] = "a";
		static constexpr char const b[] = "b";
		using type = json_member_list<json_number<a, std::uint64_t>,
		                              json_number<b, std::int64_t>>;
	};
} // namespace daw::json

namespace {
	using unsigned_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_number_no_name<std::uint64_t>>;
	using signed_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_number_no_name<std::int64_t>>;
	using checked_u32_iterator =
	  daw::json::experimental::json_simd_block_iterator<
	    daw::json::json_number_no_name<
	      std::uint32_t, daw::json::options::number_opt(
	                       daw::json::options::JsonRangeCheck::CheckForNarrowing )>>;

	/// The value of a run of digits.  Only called with values that fit
	[[nodiscard]] std::uint64_t digits_value( std::string_view digits ) {
		auto result = std::uint64_t{ 0 };
		for( char const c : digits ) {
			result = result * 10U + static_cast<std::uint64_t>( c - '0' );
		}
		return result;
	}

	/// n random digits without a leading zero.  20 digit values start with 17
	/// so that they fit in a uint64
	[[nodiscard]] std::string random_digits( std::mt19937_64 &rng,
	                                         std::size_t n ) {
		auto result = std::string( );
		result += static_cast<char>( '1' + rng( ) % 9U );
		if( n == 20 ) {
			result[0] = '1';
			result += '7';
		}
		while( result.size( ) < n ) {
			result += static_cast<char>( '0' + rng( ) % 10U );
		}
		return result;
	}

	template<typename Iterator>
	[[nodiscard]] std::vector<typename Iterator::value_type>
	parse_all( std::string_view document ) {
		auto result = std::vector<typename Iterator::value_type>( );
		for( auto it = Iterator( document ); it != it.end( ); ++it ) {
			result.push_back( *it );
		}
		return result;
	}

	/// Every length from 1 to 20 digits, many values of each so that they land
	/// at different offsets within the SIMD blocks
	void test_unsigned_every_length( ) {
		auto rng = std::mt19937_64( 1 );
		auto document = std::string( "[" );
		auto expected = std::vector<std::uint64_t>( );
		auto add = [&]( std::string const &digits ) {
			if( expected.size( ) != 0 ) {
				document += ',';
			}
			document += digits;
			expected.push_back( digits_value( digits ) );
		};
		for( std::size_t n = 1; n <= 20; ++n ) {
			for( int k = 0; k < 40; ++k ) {
				add( random_digits( rng, n ) );
			}
		}
		add( "0" );
		add( "9" );
		add( "10000000000000000000" );
		add( std::to_string( std::numeric_limits<std::uint64_t>::max( ) ) );
		add( "9999999999999999" );
		add( "10000000000000000" );
		document += ']';
		test_assert( parse_all<unsigned_iterator>( document ) == expected,
		             "Unexpected unsigned value" );
	}

	void test_signed_every_length( ) {
		auto rng = std::mt19937_64( 2 );
		auto document = std::string( "[" );
		auto expected = std::vector<std::int64_t>( );
		auto add = [&]( std::string const &text, std::int64_t value ) {
			if( expected.size( ) != 0 ) {
				document += ',';
			}
			document += text;
			expected.push_back( value );
		};
		for( std::size_t n = 1; n <= 19; ++n ) {
			for( int k = 0; k < 40; ++k ) {
				auto digits = random_digits( rng, n );
				if( n == 19 and digits[0] == '9' ) {
					digits[0] = '8';
				}
				auto const magnitude =
				  static_cast<std::int64_t>( digits_value( digits ) );
				add( digits, magnitude );
				add( "-" + digits, -magnitude );
			}
		}
		add( std::to_string( std::numeric_limits<std::int64_t>::max( ) ),
		     std::numeric_limits<std::int64_t>::max( ) );
		add( std::to_string( std::numeric_limits<std::int64_t>::min( ) ),
		     std::numeric_limits<std::int64_t>::min( ) );
		add( "-0", 0 );
		document += ']';
		test_assert( parse_all<signed_iterator>( document ) == expected,
		             "Unexpected signed value" );
	}

	/// The range checked max_digits case is left to the fallback, a shorter
	/// number always fits
	void test_range_checked( ) {
		auto const values = parse_all<checked_u32_iterator>(
		  "[0,999999999,1000000000,4294967295,123]" );
		test_assert( ( values == std::vector<std::uint32_t>{ 0U, 999'999'999U,
		                                                     1'000'000'000U,
		                                                     4'294'967'295U, 123U } ),
		             "Unexpected range checked value" );
	}

	/// Numbers before and after a page boundary.  The window ends at the last
	/// digit and covers the 32 bytes before it, so a number ending in the first
	/// 32 bytes of a page is left to the fallback.  Moving the document across
	/// the boundary one byte at a time puts the end of each number at every
	/// offset near it
	void test_page_boundary( ) {
		constexpr std::size_t page = 4096;
		auto const document = std::string_view(
		  "[1,12345678,1234567890123456789,9223372036854775807,7,"
		  "-9223372036854775808,42]" );
		auto storage = std::vector<char>( 3 * page );
		auto const offset_to_page =
		  ( page - reinterpret_cast<std::uintptr_t>( storage.data( ) ) % page ) %
		  page;
		char *const boundary = storage.data( ) + offset_to_page + page;
		for( std::size_t before = 0; before <= document.size( ); ++before ) {
			char *const first = boundary - before;
			std::memcpy( first, document.data( ), document.size( ) );
			auto const placed = std::string_view( first, document.size( ) );
			auto const values = parse_all<signed_iterator>( placed );
			auto const expected = std::vector<std::int64_t>{
			  1,
			  12345678,
			  1234567890123456789,
			  std::numeric_limits<std::int64_t>::max( ),
			  7,
			  std::numeric_limits<std::int64_t>::min( ),
			  42 };
			test_assert( values == expected,
			             "Unexpected value near a page boundary" );
		}
	}

	/// Out of order members are found by location, and parsed with known
	/// bounds
	void test_out_of_order_members( ) {
		auto const v = daw::json::from_json<known_bounds_reversed>(
		  R"({"b":-9223372036854775808,"a":18446744073709551615})" );
		test_assert( v.a == std::numeric_limits<std::uint64_t>::max( ),
		             "Unexpected out of order unsigned member" );
		test_assert( v.b == std::numeric_limits<std::int64_t>::min( ),
		             "Unexpected out of order signed member" );
		auto const w = daw::json::from_json<known_bounds_reversed>(
		  R"({"b":5,"a":12345678901234567})" );
		test_assert( w.a == 12345678901234567ULL and w.b == 5,
		             "Unexpected out of order member" );
	}

	/// A json_value path index is parsed with known bounds, the digits between
	/// the brackets
	void test_json_value_path_index( ) {
		auto const doc = daw::json::json_value(
		  std::string_view( "[10,11,12,13,14,15,16,17,18,19,20,21,22]" ) );
		test_assert( daw::json::from_json<int>( doc.find_member( "[0]" ) ) == 10,
		             "Unexpected element for [0]" );
		test_assert( daw::json::from_json<int>( doc.find_member( "[12]" ) ) == 22,
		             "Unexpected element for [12]" );
		// More digits than the fast path takes, left to the fallback
		test_assert( not doc.find_member( "[99999999999999999999999]" ),
		             "Found an element for an index past the end" );
	}

#if defined( DAW_USE_EXCEPTIONS )
	template<typename Iterator>
	[[nodiscard]] bool rejects( std::string_view document ) {
		try {
			for( auto it = Iterator( document ); it != it.end( ); ++it ) {
				(void)*it;
			}
		} catch( daw::json::json_exception const & ) { return true; }
		return false;
	}

	template<typename T>
	[[nodiscard]] bool rejects_class( std::string_view document ) {
		try {
			(void)daw::json::from_json<T>( document );
		} catch( daw::json::json_exception const & ) { return true; }
		return false;
	}

	/// Spans the fast path must not accept.  In the iterators and class members
	/// they are rejected before the integer parser, by the classifier, the
	/// first character checks and the skip
	void test_rejected( ) {
		// Leading zeros
		daw_ensure( rejects<unsigned_iterator>( "[01]" ) );
		daw_ensure( rejects<unsigned_iterator>( "[00]" ) );
		daw_ensure( rejects<unsigned_iterator>( "[0123456789012345678]" ) );
		daw_ensure( rejects<signed_iterator>( "[-01]" ) );
		// Number characters that are not digits, in the low window
		daw_ensure( rejects<unsigned_iterator>( "[1.5]" ) );
		daw_ensure( rejects<unsigned_iterator>( "[1e5]" ) );
		daw_ensure( rejects<unsigned_iterator>( "[12-3]" ) );
		daw_ensure( rejects<unsigned_iterator>( "[12345678901234567-89]" ) );
		// and in the high window of a 17 to 20 digit span
		daw_ensure( rejects<unsigned_iterator>( "[1234-5678901234567890]" ) );
		daw_ensure( rejects<unsigned_iterator>( "[1.345678901234567890]" ) );
		// A sign and no digits
		daw_ensure( rejects<signed_iterator>( "[-]" ) );
		daw_ensure( rejects<signed_iterator>( "[--1]" ) );
		daw_ensure( rejects<signed_iterator>( "[-1-]" ) );
		// Range checked: max_digits is checked against the max value
		daw_ensure( rejects<checked_u32_iterator>( "[4294967296]" ) );
		daw_ensure( rejects<checked_u32_iterator>( "[9999999999]" ) );
		daw_ensure( rejects<checked_u32_iterator>( "[99999999999]" ) );
		// json_value path indices are not checked before they are parsed, so
		// these reach the fast path and are rejected by the fallback
		auto const doc =
		  daw::json::json_value( std::string_view( "[10,11,12,13,14,15]" ) );
		for( auto const path :
		     { "[01]", "[1a]", "[a1]", "[1.0]", "[-1]", "[00000000000000000012]" } ) {
			auto rejected = false;
			try {
				(void)doc.find_member( path );
			} catch( daw::json::json_exception const & ) { rejected = true; }
			test_assert( rejected, "Invalid json_value path index accepted" );
		}
		// Out of order members
		daw_ensure(
		  rejects_class<known_bounds_reversed>( R"({"b":1,"a":01})" ) );
		daw_ensure(
		  rejects_class<known_bounds_reversed>( R"({"b":1,"a":1.5})" ) );
	}
#endif
} // namespace

int main( ) {
	test_unsigned_every_length( );
	test_signed_every_length( );
	test_range_checked( );
	test_page_boundary( );
	test_out_of_order_members( );
	test_json_value_path_index( );
#if defined( DAW_USE_EXCEPTIONS )
	test_rejected( );
#endif
}

#else

int main( ) {}

#endif

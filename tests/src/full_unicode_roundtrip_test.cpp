// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include "defines.h"

#include "daw/json/daw_json_iterator.h"
#include "daw/json/daw_json_link.h"

#include <daw/daw_benchmark.h>
#include <daw/daw_read_file.h>

#include <iostream>

#if not defined( DAW_NUM_RUNS )
#if not defined( DEBUG ) or defined( NDEBUG )
static inline constexpr std::size_t DAW_NUM_RUNS = 200;
#else
static inline constexpr std::size_t DAW_NUM_RUNS = 2;
#endif
#endif
static_assert( DAW_NUM_RUNS > 0 );

struct unicode_data {
	std::string escaped;
	std::string unicode;
};
bool operator==( unicode_data const &lhs, unicode_data const &rhs ) {
	return std::tie( lhs.escaped, lhs.unicode ) ==
	       std::tie( rhs.escaped, rhs.unicode );
}

namespace daw::json {
	template<>
	struct json_data_contract<unicode_data> {
#if defined( DAW_JSON_CNTTP_JSON_NAME )
		using type =
		  json_member_list<json_string<"escaped">, json_string<"unicode">>;
#else
		constexpr inline static char const escaped[] = "escaped";
		constexpr inline static char const unicode[] = "unicode";
		using type = json_member_list<json_string<escaped>, json_string<unicode>>;
#endif
		static auto to_json_data( unicode_data const &value ) {
			return std::forward_as_tuple( value.escaped, value.unicode );
		}
	};
} // namespace daw::json

template<daw::json::options::ExecModeTypes ExecMode, typename MMF>
void test( MMF const &json_str, MMF const &json_str_escaped ) {
	std::cout << "Using " << to_string( ExecMode )
	          << " exec model\n*********************************************\n";
	std::vector<unicode_data> const unicode_test =
	  daw::json::from_json_array<unicode_data, std::vector<unicode_data>>(
	    json_str, daw::json::options::parse_flags<ExecMode> );

	std::vector<unicode_data> const unicode_test_from_escaped =
	  daw::json::from_json_array<unicode_data, std::vector<unicode_data>>(
	    json_str_escaped,
	    daw::json::options::parse_flags<
	      daw::json::has_simd_exec_mode
	        ? daw::json::options::ExecModeTypes::simd
	        : daw::json::options::ExecModeTypes::runtime> );

	test_assert( unicode_test.size( ) == unicode_test_from_escaped.size( ),
	             "Expected same size" );
	auto mismatch_pos = std::mismatch( unicode_test.begin( ),
	                                   unicode_test.end( ),
	                                   unicode_test_from_escaped.begin( ) );
	test_assert( mismatch_pos.first == unicode_test.end( ),
	             "Should be the same after parsing" );

	std::string const json_str2 = daw::json::to_json_array( unicode_test );
	std::vector<unicode_data> unicode_test2 =
	  daw::json::from_json_array<unicode_data>( json_str2 );

	auto mismatch_pos2 = std::mismatch(
	  unicode_test.begin( ), unicode_test.end( ), unicode_test2.begin( ) );
	test_assert( mismatch_pos2.first == unicode_test.end( ),
	             "Should be the same after parsing" );
	{
		using range_t = daw::json::json_array_range<unicode_data, ExecMode>;

		(void)daw::bench_n_test_mbs<DAW_NUM_RUNS>(
		  "full unicode bench(checked)",
		  json_str.size( ),
		  []( auto rng ) {
			  auto first = rng.begin( );
			  auto const last = rng.end( );
			  auto result = std::distance( first, last );
			  daw::do_not_optimize( result );
		  },
		  range_t( std::string_view( json_str ) ) )
		  .get( );
		(void)daw::bench_n_test_mbs<DAW_NUM_RUNS>(
		  "full unicode all escaped bench(checked)",
		  json_str.size( ),
		  []( auto rng ) {
			  auto first = rng.begin( );
			  auto const last = rng.end( );
			  auto result = std::distance( first, last );
			  daw::do_not_optimize( result );
		  },
		  range_t( std::string_view( json_str_escaped ) ) )
		  .get( );
	}
	{
		using range_t =
		  daw::json::json_array_range<unicode_data,
		                              daw::json::options::CheckedParseMode::no,
		                              ExecMode>;
		(void)daw::bench_n_test_mbs<DAW_NUM_RUNS>(
		  "full unicode bench(unchecked)",
		  json_str.size( ),
		  []( auto rng ) {
			  auto first = rng.begin( );
			  auto const last = rng.end( );
			  auto result = std::distance( first, last );
			  daw::do_not_optimize( result );
		  },
		  range_t( std::string_view( json_str ) ) )
		  .get( );
		(void)daw::bench_n_test_mbs<DAW_NUM_RUNS>(
		  "full unicode all escaped bench(unchecked)",
		  json_str.size( ),
		  []( auto rng ) {
			  auto first = rng.begin( );
			  auto const last = rng.end( );
			  auto result = std::distance( first, last );
			  daw::do_not_optimize( result );
		  },
		  range_t( std::string_view( json_str_escaped ) ) )
		  .get( );
	}
}

int main( int argc, char **argv )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	using namespace daw::json;
#if defined( NDEBUG ) and not defined( DEBUG )
	std::cout << "release run\n";
#else
	std::cout << "debug run\n";
#endif
	if( argc < 3 ) {
		std::cerr << "Must supply filenames to open\n";
		std::cerr << "full_unicode.json full_unicode_escaped.json\n";
		exit( 1 );
	}

	auto const json_str = daw::json_test::read_test_file( argv[1] );
	auto const json_str_escaped = daw::json_test::read_test_file( argv[2] );

	test<options::ExecModeTypes::compile_time>( json_str, json_str_escaped );
	test<options::ExecModeTypes::runtime>( json_str, json_str_escaped );
	if constexpr( daw::json::has_simd_exec_mode ) {
		test<options::ExecModeTypes::simd>( json_str, json_str_escaped );
	}
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
} catch( std::exception const &ex ) {
	std::cerr << "Unknown exception thrown during testing: " << ex.what( )
	          << '\n';
	exit( 1 );
} catch( ... ) {
	std::cerr << "Unknown exception thrown during testing\n";
	throw;
}
#endif

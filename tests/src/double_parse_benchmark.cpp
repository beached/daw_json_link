// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Time the double parsers on arrays of numbers, one array per parser path,
// e.g. short fractions, Eisel-Lemire mantissas, long significands and the
// exact fallback, plus a "mixed" array holding all of them shuffled.  The
// input is test_data/double_bench.json.  Each array is parsed
// with from_json, from_json_simd, json_array_iterator and the SIMD block
// iterator.  Every parser's values are first checked against std::from_chars.
// Times are given as ns per number and as MB/s.
//
// Each category's time is reported separately: with equal counts the slow
// paths dominate the mixed array's time.  The per category arrays are
// predictable for the branch predictor, the mixed array is not
//

#include <daw/json/daw_from_json_simd.h>
#include <daw/json/daw_json_iterator.h>
#include <daw/json/daw_json_link.h>
#include <daw/json/daw_json_simd_iterator.h>

#include <daw/daw_do_not_optimize.h>
#include <daw/daw_parse_args.h>
#include <daw/daw_read_file.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#if defined( DAW_HAS_SIMD )
namespace {
	using namespace daw::json;

	struct category_t {
		std::string name;
		std::string_view array;
		std::vector<double> expected;
	};

	[[nodiscard]] bool same_bits( std::vector<double> const &lhs,
	                              std::vector<double> const &rhs ) {
		return lhs.size( ) == rhs.size( ) and
		       std::memcmp( lhs.data( ), rhs.data( ),
		                    lhs.size( ) * sizeof( double ) ) == 0;
	}

	/// The values of a JSON array of numbers by std::from_chars
	[[nodiscard]] std::vector<double> reference_values( std::string_view array ) {
		auto result = std::vector<double>( );
		auto first = array.data( ) + 1;
		auto const last = array.data( ) + array.size( ) - 1;
		while( first < last ) {
			double d = 0.0;
			auto const r = std::from_chars( first, last, d );
			if( r.ec != std::errc( ) ) {
				std::cerr << "from_chars failed at "
				          << std::string_view( first, std::min<std::size_t>(
				                                        40U, static_cast<std::size_t>(
				                                               last - first ) ) )
				          << '\n';
				std::exit( 1 );
			}
			result.push_back( d );
			first = r.ptr;
			if( first < last and *first == ',' ) {
				++first;
			}
		}
		return result;
	}

	[[nodiscard]] std::vector<double> collect_from_json( std::string_view array ) {
		return from_json<std::vector<double>>( array );
	}

	[[nodiscard]] std::vector<double>
	collect_from_json_simd( std::string_view array ) {
		return experimental::from_json_simd<std::vector<double>>( array );
	}

	[[nodiscard]] std::vector<double> collect_iterator( std::string_view array ) {
		auto result = std::vector<double>( );
		for( auto value : json_array_iterator<double>( array ) ) {
			result.push_back( value );
		}
		return result;
	}

	[[nodiscard]] std::vector<double>
	collect_simd_iterator( std::string_view array ) {
		auto result = std::vector<double>( );
		for( auto value : experimental::json_simd_block_iterator<double>( array ) ) {
			result.push_back( value );
		}
		return result;
	}

	// The timed functions.  The iterators sum instead of collecting, so that
	// they do not pay for a vector the from_json parsers have to build
	void time_from_json( std::string_view array ) {
		auto v = from_json<std::vector<double>>( array );
		daw::do_not_optimize( v );
	}

	void time_from_json_simd( std::string_view array ) {
		auto v = experimental::from_json_simd<std::vector<double>>( array );
		daw::do_not_optimize( v );
	}

	void time_iterator( std::string_view array ) {
		double sum = 0.0;
		for( auto value : json_array_iterator<double>( array ) ) {
			sum += value;
		}
		daw::do_not_optimize( sum );
	}

	void time_simd_iterator( std::string_view array ) {
		double sum = 0.0;
		for( auto value : experimental::json_simd_block_iterator<double>( array ) ) {
			sum += value;
		}
		daw::do_not_optimize( sum );
	}

	struct parser_t {
		char const *name;
		std::vector<double> ( *collect )( std::string_view );
		void ( *time )( std::string_view );
	};

	constexpr parser_t parsers[] = {
	  { "from_json", collect_from_json, time_from_json },
	  { "from_json_simd", collect_from_json_simd, time_from_json_simd },
	  { "iterator", collect_iterator, time_iterator },
	  { "simd_iterator", collect_simd_iterator, time_simd_iterator },
	};
	constexpr std::size_t parser_count = std::size( parsers );
} // namespace

int main( int argc, char **argv ) {
	auto args = daw::Arguments( argc, argv );
	auto const usage = [&] {
		std::cerr << "Usage: " << args.program_name( )
		          << " double_bench.json [--runs=20] [--category=name]\n";
		return 1;
	};
	if( args.empty( ) or not args[0].name.empty( ) ) {
		return usage( );
	}
	auto const path = std::string( args[0].value.data( ), args[0].value.size( ) );
	auto const runs = args.get_argument( "runs" ).as_int( ).value_or( 20 );
	auto const only = args["category"];
	if( runs < 1 ) {
		return usage( );
	}
	auto const file_data = daw::read_file( path );
	if( not file_data ) {
		std::cerr << "Could not read " << path << '\n';
		return 1;
	}
	auto const &document = *file_data;

	auto categories = std::vector<category_t>( );
	for( auto const member : json_value( document ) ) {
		if( not member.name ) {
			continue;
		}
		if( only and *only != daw::string_view( *member.name ) ) {
			continue;
		}
		auto const array = member.value.get_string_view( );
		categories.push_back(
		  { std::string( *member.name ), array, reference_values( array ) } );
	}
	if( categories.empty( ) ) {
		std::cerr << "No categories found\n";
		return 1;
	}

	// Every parser must give the same values as std::from_chars
	for( auto const &category : categories ) {
		for( auto const &parser : parsers ) {
			if( not same_bits( parser.collect( category.array ),
			                   category.expected ) ) {
				std::cerr << parser.name << " differs from std::from_chars on "
				          << category.name << '\n';
				return 1;
			}
		}
	}

	std::cout << __VERSION__ << " backend=";
#if defined( DAW_HAS_AVX512_SIMD )
	std::cout << "AVX-512";
#elif defined( DAW_HAS_AVX2_SIMD )
	std::cout << "AVX2";
#elif defined( DAW_HAS_NEON_SIMD )
	std::cout << "NEON";
#elif defined( DAW_HAS_SSE42_SIMD )
	std::cout << "SSE4.2";
#endif
	std::cout << " runs=" << runs << '\n';

	// The best time in seconds of each category and parser.  Rounds interleave
	// them all, so a change in clock speed affects them alike
	auto best = std::vector<double>( categories.size( ) * parser_count, 1e300 );
	for( int run = 0; run < runs; ++run ) {
		for( std::size_t c = 0; c < categories.size( ); ++c ) {
			for( std::size_t p = 0; p < parser_count; ++p ) {
				auto const t0 = std::chrono::steady_clock::now( );
				parsers[p].time( categories[c].array );
				auto const t1 = std::chrono::steady_clock::now( );
				auto &b = best[c * parser_count + p];
				b = std::min( b, std::chrono::duration<double>( t1 - t0 ).count( ) );
			}
		}
	}

	auto const print_table = [&]( char const *title, auto const &cell ) {
		std::printf( "\n%s\n%-14s %8s", title, "category", "count" );
		for( auto const &parser : parsers ) {
			std::printf( " %14s", parser.name );
		}
		std::printf( "\n" );
		for( std::size_t c = 0; c < categories.size( ); ++c ) {
			std::printf( "%-14s %8zu", categories[c].name.c_str( ),
			             categories[c].expected.size( ) );
			for( std::size_t p = 0; p < parser_count; ++p ) {
				cell( c, best[c * parser_count + p] );
			}
			std::printf( "\n" );
		}
	};
	print_table( "best ns per number", [&]( std::size_t c, double seconds ) {
		std::printf( " %14.2f",
		             seconds * 1e9 /
		               static_cast<double>( categories[c].expected.size( ) ) );
	} );
	print_table( "best MB/s", [&]( std::size_t c, double seconds ) {
		std::printf( " %14.1f",
		             static_cast<double>( categories[c].array.size( ) ) / seconds /
		               1e6 );
	} );
}
#else
int main( ) {
	std::cerr << "This benchmark requires a supported daw::simd backend.\n";
	return EXIT_FAILURE;
}
#endif

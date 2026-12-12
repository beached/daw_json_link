// Copyright (c) Darrell Wright
// Distributed under the Boost Software License, Version 1.0.

// Compare the existing parser and explicit SIMD parser using the shared
// harness.
#include "apache_builds_json.h"
#include "citm_test_json.h"
#include "daw_json_benchmark.h"
#include "geojson_json.h"
#include "gsoc.h"
#include "twitter_test_json.h"

#include "daw/json/daw_from_json_simd.h"
#include "daw/json/daw_json_link.h"

#include <daw/daw_parse_args.h>
#include <daw/daw_read_file.h>

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

template<class T>
void bench( char const *name, std::filesystem::path const &path, int batches,
            int runs ) {
	auto const file = path.string( );
	auto file_data = daw::read_file( file );
	if( not file_data ) {
		std::cerr << "Could not read " << file << '\n';
		std::exit( 1 );
	}
	auto data = std::move( *file_data );
	auto scalar = [&] {
		auto v = daw::json::from_json<T>( data );
		daw::do_not_optimize( v );
	};
	auto scan = [&] {
		auto v = daw::json::experimental::from_json_simd<T>( data );
		daw::do_not_optimize( v );
	};
	auto a = daw::json::from_json<T>( data );
	if( daw::json::to_json( a ) !=
	    daw::json::to_json( daw::json::experimental::from_json_simd<T>( data ) ) )
		std::abort( );
	for( int n = 0; n < batches; ++n ) {
		std::cout << name << " batch " << n + 1 << '/' << batches << '\n';
		auto measure = [&]( char const *parser, auto const &parse ) {
			auto title = std::string( name ) + " " + parser + " (checked)";
			auto result = daw::json::benchmark::benchmark(
			  static_cast<std::size_t>( runs ), data.size( ), title, parse );
			if( not result.has_value( ) )
				std::abort( );
		};
		for( int j = 0; j < 2; ++j ) {
			switch( ( n + j ) % 2 ) {
			case 0:
				measure( "from_json", scalar );
				break;
			case 1:
				measure( "from_json_simd", scan );
				break;
			}
		}
	}
}

int main( int argc, char **argv ) {
	auto args = daw::Arguments( argc, argv );
	if( args.empty( ) or not args[0].name.empty( ) ) {
		std::cerr << "Usage: " << args.program_name( )
		          << " json_folder [--batches=2] [--runs=2]\n"
		             "json_folder holds twitter.json, citm_catalog.json, "
		             "gsoc-2018.json, canada.json and apache_builds.json\n";
		return 1;
	}
	auto const folder = std::filesystem::path(
	  std::string( args[0].value.data( ), args[0].value.size( ) ) );
	auto batches = args.get_argument( "batches" ).as_int( ).value_or( 2 );
	auto runs = args.get_argument( "runs" ).as_int( ).value_or( 2 );
	if( batches < 1 || runs < 1 ) {
		return 1;
	}
	std::cout << __VERSION__ << " backend=";
#if defined( DAW_HAS_AVX512_SIMD )
	std::cout << "AVX-512 shim";
#elif defined( DAW_HAS_AVX2_SIMD )
	std::cout << "AVX2 shim";
#elif defined( DAW_HAS_NEON_SIMD )
	std::cout << "NEON";
#elif defined( DAW_HAS_SSE42_SIMD )
	std::cout << "SSE4.2 shim";
#else
	std::cout << "scalar";
#endif
	std::cout << " batches=" << batches << " requested runs=" << runs << '\n';
	bench<daw::twitter::twitter_object_t>( "twitter", folder / "twitter.json",
	                                       batches, runs );
	bench<daw::citm::citm_object_t>( "citm", folder / "citm_catalog.json",
	                                 batches, runs );
	bench<daw::gsoc::gsoc_object_t>( "gsoc", folder / "gsoc-2018.json", batches,
	                                 runs );
	bench<daw::geojson::FeatureCollection>( "canada", folder / "canada.json",
	                                        batches, runs );
	bench<apache_builds::apache_builds>(
	  "apache_builds", folder / "apache_builds.json", batches, runs );
}

// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include "daw_json_test_file.h"
#include "apache_builds_json.h"
#include "bench_result.h"
#include "citm_test_json.h"
#include "geojson_json.h"
#include "twitter_test_json.h"

#include <daw/daw_benchmark.h>
#include <daw/daw_read_file.h>
#include <daw/daw_utility.h>
#include <daw/json/daw_from_json.h>
#include <daw/json/daw_to_json.h>

#include <cassert>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>

// These come from build system and must be defined
#if not defined( SOURCE_CONTROL_REVISION )
#warning "SOURCE_CONTROL_REVSION must be defined"
#define SOURCE_CONTROL_REVISION "unknown"
#endif
#if not defined( PROCESSOR_DESCRIPTION )
#warning "PROCESSOR_DESCRIPTION must be defined"
#define PROCESSOR_DESCRIPTION "unknown"
#endif
#if not defined( OS_NAME )
#warning "OS_NAME must be defined"
#define OS_NAME "unknown"
#endif
#if not defined( OS_RELEASE )
#warning "OS_RELEASE must be defined"
#define OS_RELEASE "unknown"
#endif
#if not defined( OS_VERSION )
#warning "OS_VERSION must be defined"
#define OS_VERSION "unknown"
#endif
#if not defined( OS_PLATFORM )
#warning "OS_PLATFORM must be defined"
#define OS_PLATFORM "unknown"
#endif
#if not defined( BUILD_TYPE )
#warning "BUILD_TYPE must be defined"
#define BUILD_TYPE "unknown"
#endif

inline constexpr auto CheckedPolicy = daw::json::options::parse_flags<>;

inline constexpr auto UncheckedPolicy =
  daw::json::options::parse_flags<daw::json::options::CheckedParseMode::no>;

#if not defined( DAW_NUM_RUNS )
#if not defined( DEBUG ) or defined( NDEBUG )
static inline constexpr std::size_t DAW_NUM_RUNS = 2000;
#else
static inline constexpr std::size_t DAW_NUM_RUNS = 2;
#endif
#endif
static_assert( DAW_NUM_RUNS > 0 );

inline namespace {
	daw::bench::bench_result
	make_bench_result( std::string const &name, std::size_t data_size,
	                   std::vector<std::chrono::nanoseconds> run_times ) {
		return { name,
		         std::chrono::time_point_cast<std::chrono::milliseconds>(
		           std::chrono::system_clock::now( ) ),
		         data_size,
		         std::move( run_times ),
		         { },
		         { },
		         { },
		         { },
		         { },
		         SOURCE_CONTROL_REVISION,
		         PROCESSOR_DESCRIPTION,
		         OS_NAME,
		         OS_RELEASE,
		         OS_VERSION,
		         OS_PLATFORM,
		         BUILD_TYPE,
		         "daw_json_link",
		         "json_benchmark" };
	}

	std::ostream &operator<<( std::ostream &os, std::chrono::nanoseconds t ) {
		auto const ae = daw::on_scope_exit(
		  [&os, old_flags = std::ios_base::fmtflags{ os.flags( ) }] {
			  os.flags( old_flags );
		  } );

		os << std::setprecision( static_cast<int>( 2 ) ) << std::fixed;
		auto val = static_cast<double>( t.count( ) );
		if( val < 1000 ) {
			os << val << "ns";
			return os;
		}
		val /= 1000.0;
		if( val < 1000 ) {
			os << val << "us";
			return os;
		}
		val /= 1000.0;
		if( val < 1000 ) {
			os << val << "ms";
			return os;
		}
		val /= 1000.0;
		os << val << "s";
		return os;
	}

	constexpr double to_fract( std::chrono::nanoseconds ns ) {
		using dest_t = std::chrono::duration<double>;
		return std::chrono::duration_cast<dest_t>( ns ).count( );
	}

	void show_result( daw::bench::bench_result const &result ) {
		auto const min_ts =
		  static_cast<double>(
		    std::min_element( result.run_times.begin( ), result.run_times.end( ) )
		      ->count( ) ) /
		  1'000'000'000.0;
		std::cout << "test name:                " << result.name << '\n';
		std::cout << "data size:                "
		          << daw::utility::to_bytes_per_second( result.data_size, 1.0, 2 )
		          << '\n';
		std::cout << "speed:                    "
		          << daw::utility::to_bytes_per_second(
		               static_cast<double>( result.data_size ) / min_ts, 1.0, 2 )
		          << "/s\n";
		std::cout << "runs/second:              " << std::fixed
		          << ( 1.0 / to_fract( result.duration_min ) ) << '\n';
		std::cout << "min duration:             " << result.duration_min << '\n';
		std::cout << "25th percentile duration: " << result.duration_25th_percentile
		          << '\n';
		std::cout << "50th percentile duration: " << result.duration_50th_percentile
		          << '\n';
		std::cout << "75th percentile duration: " << result.duration_75th_percentile
		          << '\n';
		std::cout << "max duration:             " << result.duration_max << '\n';
		std::cout << "build type:               " << result.build_type << '\n';
	}

	void process_results( daw::bench::bench_result &jr ) {

		auto runs = jr.run_times;
		std::sort( runs.begin( ), runs.end( ) );
		std::size_t const bin_25 = runs.size( ) / 4U;
		std::size_t const bin_50 = 2 * ( runs.size( ) / 4U );
		std::size_t const bin_75 = ( runs.size( ) - 1U ) - bin_50;
		jr.duration_min = runs.front( );
		jr.duration_max = runs.back( );
		jr.duration_25th_percentile = runs[bin_25];
		jr.duration_50th_percentile = runs[bin_50];
		jr.duration_75th_percentile = runs[bin_75];
	}

	daw::bench::bench_result
	do_apache_builds_from_json_test( std::string const &json_data ) {
		auto result = make_bench_result(
		  "apache builds from_json(checked)",
		  json_data.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &jd ) {
			    return daw::json::from_json<apache_builds::apache_builds>(
			      jd, CheckedPolicy );
		    },
		    json_data ) );
		process_results( result );
		return result;
	}

	daw::bench::bench_result
	do_apache_builds_from_json_test_unchecked( std::string const &json_data ) {
		auto result = make_bench_result(
		  "apache builds from_json(unchecked)",
		  json_data.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &jd ) {
			    return daw::json::from_json<apache_builds::apache_builds>(
			      jd, UncheckedPolicy );
		    },
		    json_data ) );
		process_results( result );
		return result;
	}

	daw::bench::bench_result
	do_twitter_from_json_test( std::string const &json_data ) {
		auto result = make_bench_result(
		  "twitter from_json(checked)",
		  json_data.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &jd ) {
			    return daw::json::from_json<daw::twitter::twitter_object_t>(
			      jd, CheckedPolicy );
		    },
		    json_data ) );
		process_results( result );
		return result;
	}

	daw::bench::bench_result
	do_twitter_from_json_test_unchecked( std::string const &json_data ) {
		auto result = make_bench_result(
		  "twitter from_json(unchecked)",
		  json_data.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &jd ) {
			    return daw::json::from_json<daw::twitter::twitter_object_t>(
			      jd, UncheckedPolicy );
		    },
		    json_data ) );
		process_results( result );
		return result;
	}

	daw::bench::bench_result
	do_citm_from_json_test( std::string const &json_data ) {
		auto result = make_bench_result(
		  "citm catalog from_json(checked)",
		  json_data.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &jd ) {
			    return daw::json::from_json<daw::citm::citm_object_t>(
			      jd, CheckedPolicy );
		    },
		    json_data ) );
		process_results( result );
		return result;
	}

	daw::bench::bench_result
	do_citm_from_json_test_unchecked( std::string const &json_data ) {
		auto result = make_bench_result(
		  "citm catalog from_json(unchecked)",
		  json_data.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &jd ) {
			    return daw::json::from_json<daw::citm::citm_object_t>(
			      jd, UncheckedPolicy );
		    },
		    json_data ) );
		process_results( result );
		return result;
	}

	daw::bench::bench_result
	do_canada_from_json_test( std::string const &json_data ) {
		auto result = make_bench_result(
		  "canada from_json(checked)",
		  json_data.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &jd ) {
			    return daw::json::from_json<daw::geojson::Polygon>(
			      jd, "features[0].geometry", CheckedPolicy );
		    },
		    json_data ) );
		process_results( result );
		return result;
	}

	daw::bench::bench_result
	do_canada_from_json_test_unchecked( std::string const &json_data ) {
		auto result = make_bench_result(
		  "canada from_json(unchecked)",
		  json_data.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &jd ) {
			    return daw::json::from_json<daw::geojson::Polygon>(
			      jd, "features[0].geometry", UncheckedPolicy );
		    },
		    json_data ) );
		process_results( result );
		return result;
	}

	daw::bench::bench_result
	do_nativejson_from_json_test( std::string const &json_data_twitter,
	                              std::string const &json_data_citm,
	                              std::string const &json_data_canada ) {
		auto result = make_bench_result(
		  "nativejson benchmark from_json(checked)",
		  json_data_twitter.size( ) + json_data_citm.size( ) +
		    json_data_canada.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &tw,
		         std::string const &ci,
		         std::string const &ca ) {
			    auto const j1 =
			      daw::json::from_json<daw::twitter::twitter_object_t>(
			        tw, CheckedPolicy );
			    auto const j2 = daw::json::from_json<daw::citm::citm_object_t>(
			      ci, CheckedPolicy );
			    auto const j3 = daw::json::from_json<daw::geojson::Polygon>(
			      ca, "features[0].geometry", CheckedPolicy );
			    daw::do_not_optimize( j1 );
			    daw::do_not_optimize( j2 );
			    daw::do_not_optimize( j3 );
		    },
		    json_data_twitter,
		    json_data_citm,
		    json_data_canada ) );
		process_results( result );
		return result;
	}

	daw::bench::bench_result do_nativejson_from_json_test_unchecked(
	  std::string const &json_data_twitter, std::string const &json_data_citm,
	  std::string const &json_data_canada ) {
		auto result = make_bench_result(
		  "nativejson benchmark from_json(unchecked)",
		  json_data_twitter.size( ) + json_data_citm.size( ) +
		    json_data_canada.size( ),
		  daw::bench_n_test_json<DAW_NUM_RUNS>(
		    []( std::string const &tw,
		         std::string const &ci,
		         std::string const &ca ) {
			    auto const j1 =
			      daw::json::from_json<daw::twitter::twitter_object_t>(
			        tw, UncheckedPolicy );
			    auto const j2 = daw::json::from_json<daw::citm::citm_object_t>(
			      ci, UncheckedPolicy );
			    auto const j3 = daw::json::from_json<daw::geojson::Polygon>(
			      ca, "features[0].geometry", UncheckedPolicy );
			    daw::do_not_optimize( j1 );
			    daw::do_not_optimize( j2 );
			    daw::do_not_optimize( j3 );
		    },
		    json_data_twitter,
		    json_data_citm,
		    json_data_canada ) );
		process_results( result );
		return result;
	}

	std::string read_test_data( std::string const &test_data_path,
	                            std::string const &file_name ) {
		auto const file_path = test_data_path + '/' + file_name;
		auto json_data = daw::json_test::read_test_file( file_path );
		// Minimum json data size is 2 '{}'
		if( json_data.size( ) <= 2 ) {
			std::cerr << "Could not read test data file: " << file_path << '\n';
			exit( 1 );
		}
		return json_data;
	}
} // namespace

int main( int argc, char **argv )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
#if defined( NDEBUG ) or not defined( DEBUG )
	std::cout << "Release build\n";
#else
	std::cout << "Debug build\n";
#endif
	if( argc < 2 ) {
		std::cerr << "Usage: " << argv[0]
		          << " <path to test_data> [results file]\n"
		             "The test_data path must contain apache_builds.json, "
		             "twitter.json, citm_catalog.json, and canada.json\n";
		exit( 1 );
	}
	auto const test_data_path = std::string( argv[1] );
	auto const json_data_apache =
	  read_test_data( test_data_path, "apache_builds.json" );
	auto const json_data_twitter =
	  read_test_data( test_data_path, "twitter.json" );
	auto const json_data_citm =
	  read_test_data( test_data_path, "citm_catalog.json" );
	auto const json_data_canada = read_test_data( test_data_path, "canada.json" );

	auto const results = std::vector<daw::bench::bench_result>{
	  do_apache_builds_from_json_test( json_data_apache ),
	  do_apache_builds_from_json_test_unchecked( json_data_apache ),
	  do_twitter_from_json_test( json_data_twitter ),
	  do_twitter_from_json_test_unchecked( json_data_twitter ),
	  do_citm_from_json_test( json_data_citm ),
	  do_citm_from_json_test_unchecked( json_data_citm ),
	  do_canada_from_json_test( json_data_canada ),
	  do_canada_from_json_test_unchecked( json_data_canada ),
	  do_nativejson_from_json_test(
	    json_data_twitter, json_data_citm, json_data_canada ),
	  do_nativejson_from_json_test_unchecked(
	    json_data_twitter, json_data_citm, json_data_canada ) };

	for( auto const &r : results ) {
		show_result( r );
		std::cout << '\n';
		std::cout << '\n';
	}
	// std::cout << daw::json::to_json_array( results ) << '\n';
	if( argc < 3 ) {
		return EXIT_SUCCESS;
	}
	std::string out_data{ };
	{

		auto const json_data_results_file = daw::json_test::read_test_file( argv[2] );
		auto old_results = [&]( ) -> std::vector<daw::bench::bench_result> {
			if( json_data_results_file.size( ) < 2U ) {
				return { };
			}
			return daw::json::from_json_array<daw::bench::bench_result>(
			  json_data_results_file );
		}( );
		old_results.insert( old_results.end( ), results.begin( ), results.end( ) );
		out_data = daw::json::to_json_array( old_results );
	}

	auto out_file = std::ofstream( argv[2], std::ios::out | std::ios::trunc );
	assert( out_file );
	out_file.write( out_data.data( ),
	                static_cast<std::streamsize>( out_data.size( ) ) );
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

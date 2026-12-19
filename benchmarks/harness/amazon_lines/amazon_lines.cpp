// amazon_lines: where the time goes when an ndjson document is parsed one line at a time, on one
// thread. The document is simdjson's large_amazon_cellphones (amazon_cellphones.ndjson, then its
// lines without the header repeated to >= 10 MiB); each line yields brand (1), rating (5) and
// reviews (7), summed per brand.
//
//   split      find the line ends only, as the per-line rows do (std::string_view::find)
//   daws       daw from_json_simd on each line, finding the line ends itself (the amazon row)
//   daws_pre   the same with the line views found before timing
//   daw_pre    daw from_json on each line, line views found before timing
//   daw_lines  daw json_lines_range over the document
//   sj         simdjson iterate_many over the document (its amazon_cellphones loop)
//   sj_pre     simdjson iterate( ) on each line, line views found before timing
//
// amazon_lines [mode|all] [iters]: prints ns/line, the modes interleaved over 5 rounds (see main);
// with iters, only runs that many times (for perf). Run from a directory holding amazon_cellphones.ndjson
#include "simdjson.h"

#include <daw/json/daw_from_json_simd.h>
#include <daw/json/daw_json_lines_iterator.h>
#include <daw/json/daw_json_link.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using line_t = daw::json::json_tuple_no_name<
  std::tuple<std::string_view, double, std::uint64_t>,
  daw::json::json_tuple_member_list<daw::json::json_tuple_member<1, std::string_view>,
                                    daw::json::json_tuple_member<5, double>,
                                    daw::json::json_tuple_member<7, std::uint64_t>>>;

// Per-brand sums. There are 10 brands, so a flat vector keeps the aggregation cost small and the
// same for every mode
struct agg_t {
	struct sum_t {
		double rating = 0;
		std::uint64_t reviews = 0;
	};
	std::vector<std::pair<std::string, sum_t>> brands;
	void add( std::string_view brand, double rating, std::uint64_t reviews ) {
		for( auto &[k, s] : brands ) {
			if( k == brand ) {
				s.rating += rating * static_cast<double>( reviews );
				s.reviews += reviews;
				return;
			}
		}
		brands.push_back( { std::string( brand ), { rating * static_cast<double>( reviews ), reviews } } );
	}
	std::uint64_t reviews( ) const {
		std::uint64_t n = 0;
		for( auto const &b : brands ) { n += b.second.reviews; }
		return n;
	}
};

template<typename F>
static void each_line( std::string_view s, F &&f ) {
	while( not s.empty( ) ) {
		auto const pos = s.find( '\n' );
		auto const line = s.substr( 0, pos );
		if( not line.empty( ) ) { f( line ); }
		if( pos == std::string_view::npos ) { break; }
		s.remove_prefix( pos + 1 );
	}
}

static std::vector<std::string_view> g_lines;
static simdjson::ondemand::parser g_parser;

// simdjson: positions 1, 5 and 7 of one line's array
template<typename Doc>
static bool sj_line( Doc &&doc, agg_t &a ) {
	using namespace simdjson;
	ondemand::array arr;
	if( doc.get_array( ).get( arr ) ) { return false; }
	std::size_t index = 0;
	std::string_view brand;
	double rating = 0;
	std::uint64_t reviews = 0;
	for( auto value : arr ) {
		error_code e = SUCCESS;
		switch( index ) {
		case 1: e = value.get_string( ).get( brand ); break;
		case 5: e = value.get_double( ).get( rating ); break;
		case 7: e = value.get_uint64( ).get( reviews ); break;
		default: break;
		}
		if( e ) { return false; }
		++index;
	}
	a.add( brand, rating, reviews );
	return true;
}

static bool run( std::string_view mode, std::string_view body, agg_t &a ) {
	using namespace simdjson;
	if( mode == "split" ) {
		std::uint64_t bytes = 0;
		each_line( body, [&]( std::string_view line ) { bytes += line.size( ); } );
		a.add( "bytes", 0, bytes );
	} else if( mode == "daws" ) {
		each_line( body, [&]( std::string_view line ) {
			auto [b, r, v] = daw::json::experimental::from_json_simd<line_t>( line );
			a.add( b, r, v );
		} );
	} else if( mode == "daws_pre" ) {
		for( auto line : g_lines ) {
			auto [b, r, v] = daw::json::experimental::from_json_simd<line_t>( line );
			a.add( b, r, v );
		}
	} else if( mode == "daw_pre" ) {
		for( auto line : g_lines ) {
			auto [b, r, v] = daw::json::from_json<line_t>( line );
			a.add( b, r, v );
		}
	} else if( mode == "daw_lines" ) {
		for( auto [b, r, v] : daw::json::json_lines_range<line_t>( body ) ) { a.add( b, r, v ); }
	} else if( mode == "sj" ) {
		ondemand::document_stream stream;
		if( g_parser.iterate_many( padded_string_view( body.data( ), body.size( ), body.size( ) + SIMDJSON_PADDING ) ).get( stream ) ) {
			return false;
		}
		for( auto doc : stream ) {
			if( not sj_line( doc, a ) ) { return false; }
		}
	} else if( mode == "sj_pre" ) {
		for( auto line : g_lines ) {
			// every line is followed by more of the document, which serves as the padding
			ondemand::document doc;
			if( g_parser.iterate( padded_string_view( line.data( ), line.size( ), line.size( ) + SIMDJSON_PADDING ) ).get( doc ) ) {
				return false;
			}
			if( not sj_line( doc, a ) ) { return false; }
		}
	} else {
		return false;
	}
	return true;
}

int main( int argc, char **argv ) {
	std::ifstream in( "amazon_cellphones.ndjson", std::ios::binary );
	std::stringstream ss;
	ss << in.rdbuf( );
	std::string json = ss.str( );
	if( json.empty( ) ) {
		std::printf( "amazon_cellphones.ndjson not found\n" );
		return 1;
	}
	auto const lines = json.substr( json.find( '\n' ) + 1 );
	while( json.size( ) < 10 * 1024 * 1024 ) { json += lines; }
	json.reserve( json.size( ) + simdjson::SIMDJSON_PADDING ); // the last line's padding
	auto const body = std::string_view( json ).substr( json.find( '\n' ) + 1 );
	each_line( body, [&]( std::string_view line ) { g_lines.push_back( line ); } );

	std::string_view const which = argc > 1 ? argv[1] : "all";
	if( argc > 2 ) {
		for( long i = std::atol( argv[2] ); i > 0; --i ) {
			agg_t a;
			(void)run( which, body, a );
			asm volatile( "" ::"r"( &a ) : "memory" );
		}
		return 0;
	}
	std::uint64_t expected_reviews = 0;
	{
		agg_t a;
		(void)run( "daw_lines", body, a );
		expected_reviews = a.reviews( );
	}
	std::printf( "# %zu B, %zu lines, %llu reviews\n", json.size( ), g_lines.size( ),
	             static_cast<unsigned long long>( expected_reviews ) );
	// The modes run in turn for 5 rounds of 30 timed runs (after 5 warmup runs); each mode reports
	// the minimum and the middle round's median, so a slow or fast moment of the machine does not
	// fall on one mode only
	std::vector<std::string_view> modes;
	for( std::string_view mode : { "split", "daws", "daws_pre", "daw_pre", "daw_lines", "sj", "sj_pre" } ) {
		if( which == "all" or which == mode ) { modes.push_back( mode ); }
	}
	std::vector<bool> ok( modes.size( ) );
	for( std::size_t m = 0; m < modes.size( ); ++m ) {
		agg_t check;
		ok[m] = run( modes[m], body, check ) and ( modes[m] == "split" or check.reviews( ) == expected_reviews );
	}
	std::vector<std::vector<double>> medians( modes.size( ) );
	std::vector<double> mins( modes.size( ), 1e300 );
	for( int round = 0; round < 5; ++round ) {
		for( std::size_t m = 0; m < modes.size( ); ++m ) {
			std::vector<double> t;
			for( int i = 0; i < 35; ++i ) {
				auto const s = std::chrono::steady_clock::now( );
				agg_t a;
				(void)run( modes[m], body, a );
				auto const e = std::chrono::steady_clock::now( );
				asm volatile( "" ::"r"( &a ) : "memory" );
				if( i >= 5 ) { t.push_back( std::chrono::duration<double, std::nano>( e - s ).count( ) ); }
			}
			std::sort( t.begin( ), t.end( ) );
			medians[m].push_back( t[t.size( ) / 2] );
			mins[m] = std::min( mins[m], t.front( ) );
		}
	}
	for( std::size_t m = 0; m < modes.size( ); ++m ) {
		std::sort( medians[m].begin( ), medians[m].end( ) );
		auto const n = static_cast<double>( g_lines.size( ) );
		std::printf( "amazon_lines %-9s %7.1f ns/line min %7.1f ns/line med %s\n", std::string( modes[m] ).c_str( ),
		             mins[m] / n, medians[m][medians[m].size( ) / 2] / n, ok[m] ? "ok" : "MISMATCH" );
	}
}

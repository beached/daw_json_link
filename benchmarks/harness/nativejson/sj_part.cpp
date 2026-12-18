#define SIMDJSON_STATIC_REFLECTION 1
#include "simdjson.h"
#include <atomic>
#include <thread>
#include <vector>
#define NJ_RENAME( n ) [[= simdjson::rename<n>]]
#include "types.h"

namespace simdjson {
	// Reflection does not read std::array: a point is [x, y]
	template<typename simdjson_value>
	auto tag_invoke( deserialize_tag, simdjson_value &val, nj::point_t &p ) {
		ondemand::array arr;
		auto error = val.get_array( ).get( arr );
		if( error ) { return error; }
		std::size_t n = 0;
		for( auto v : arr ) {
			if( n == 2 ) { return INCORRECT_TYPE; }
			if( ( error = v.get_double( ).get( p[n] ) ) ) { return error; }
			++n;
		}
		return n == 2 ? SUCCESS : INCORRECT_TYPE;
	}
} // namespace simdjson

static thread_local simdjson::ondemand::parser g_parser;

template<typename T>
static bool parse_impl( std::string_view s, T &out ) {
	// simdjson needs SIMDJSON_PADDING readable bytes past the end; main pads the buffers
	simdjson::ondemand::document doc;
	if( g_parser.iterate( simdjson::padded_string_view( s.data( ), s.size( ), s.size( ) + simdjson::SIMDJSON_PADDING ) ).get( doc ) ) {
		return false;
	}
	auto err = doc.get<T>( ).get( out );
	if( err ) {
		std::fprintf( stderr, "simdjson: %s\n", simdjson::error_message( err ) );
		return false;
	}
	return true;
}
template<typename T>
static bool write_impl( T const &v, std::string &out ) {
	out.clear( );
	return not simdjson::builder::to_json( v, out );
}
bool sj_parse( std::string_view s, nj::twitter_t &o ) { return parse_impl( s, o ); }
bool sj_parse( std::string_view s, nj::citm_t &o ) { return parse_impl( s, o ); }
bool sj_parse( std::string_view s, nj::canada_t &o ) { return parse_impl( s, o ); }
bool sj_parse( std::string_view s, nj::cities_t &o ) { return parse_impl( s, o ); }
bool sj_parse( std::string_view s, nj::apache_t &o ) { return parse_impl( s, o ); }
// find_tweet: simdjson's own loop (benchmark/find_tweet/simdjson_ondemand.h), with error codes
bool sj_find( std::string_view s, std::uint64_t id, std::string &out ) {
	using namespace simdjson;
	ondemand::document doc;
	if( g_parser.iterate( padded_string_view( s.data( ), s.size( ), s.size( ) + SIMDJSON_PADDING ) ).get( doc ) ) { return false; }
	ondemand::array arr;
	if( doc.find_field( "statuses" ).get_array( ).get( arr ) ) { return false; }
	for( auto t : arr ) {
		ondemand::object o;
		std::uint64_t v;
		if( t.get_object( ).get( o ) or o.find_field( "id" ).get_uint64( ).get( v ) ) { return false; }
		if( v == id ) {
			std::string_view text;
			if( o.find_field( "text" ).get_string( ).get( text ) ) { return false; }
			out.assign( text );
			return true;
		}
	}
	return false;
}
// amazon_cellphones: simdjson's loop (benchmark/amazon_cellphones/simdjson_ondemand.h) with error
// codes; it is given the lines after the header, so its "skip first line" step is gone.
// threaded = true parses the next batch's index on a second thread while this one is walked
static bool sj_amazon_impl( std::string_view s, nj::amazon_t &out, bool threaded ) {
	using namespace simdjson;
	g_parser.threaded = threaded;
	ondemand::document_stream stream;
	if( g_parser.iterate_many( padded_string_view( s.data( ), s.size( ), s.size( ) + SIMDJSON_PADDING ) ).get( stream ) ) {
		return false;
	}
	for( auto doc : stream ) {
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
		nj::amazon_add( out, brand, rating, reviews );
	}
	return true;
}
bool sj_amazon( std::string_view s, nj::amazon_t &out ) { return sj_amazon_impl( s, out, false ); }
bool sjt_amazon( std::string_view s, nj::amazon_t &out ) { return sj_amazon_impl( s, out, true ); }

// Multithreaded, as doc/iterate_many.md "Parsing on many threads" shows: slice_at cuts the input
// at line ends into blocks, threads claim blocks from a shared counter, each thread has its own
// parser with threaded = false and its own map; the maps are merged after the join.
// 64 KiB blocks, the size the doc suggests for small records (these lines are ~350 B)
bool sjmt_amazon( std::string_view s, nj::amazon_t &out ) {
	using namespace simdjson;
	constexpr std::size_t block_size = 64 * 1024;
	auto const view = padded_string_view( s.data( ), s.size( ), s.size( ) + SIMDJSON_PADDING );
	auto const n = nj::thread_count( );
	std::atomic<std::size_t> next{ 0 };
	std::atomic<bool> ok{ true };
	std::vector<nj::amazon_t> parts( n );
	std::vector<std::thread> pool;
	pool.reserve( n );
	for( unsigned t = 0; t < n; ++t ) {
		pool.emplace_back( [&, t] {
			ondemand::parser parser;
			parser.threaded = false;
			for( ;; ) {
				std::size_t const i = next.fetch_add( 1, std::memory_order_relaxed );
				if( i * block_size >= view.size( ) ) { break; }
				auto piece = slice_at( view, '\n', block_size, i );
				if( piece.empty( ) ) { continue; }
				ondemand::document_stream docs;
				if( parser.iterate_many( piece, piece.size( ), stream_format::newline_delimited ).get( docs ) ) {
					ok = false;
					return;
				}
				for( auto doc : docs ) {
					ondemand::array arr;
					if( doc.get_array( ).get( arr ) ) { ok = false; return; }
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
						if( e ) { ok = false; return; }
						++index;
					}
					nj::amazon_add( parts[t], brand, rating, reviews );
				}
			}
		} );
	}
	for( auto &th : pool ) { th.join( ); }
	for( auto const &p : parts ) { nj::amazon_merge( out, p ); }
	return ok;
}
bool sj_write( nj::twitter_t const &v, std::string &o ) { return write_impl( v, o ); }
bool sj_write( nj::citm_t const &v, std::string &o ) { return write_impl( v, o ); }
bool sj_write( nj::canada_t const &v, std::string &o ) { return write_impl( v, o ); }
bool sj_write( nj::cities_t const &v, std::string &o ) { return write_impl( v, o ); }
bool sj_write( nj::apache_t const &v, std::string &o ) { return write_impl( v, o ); }

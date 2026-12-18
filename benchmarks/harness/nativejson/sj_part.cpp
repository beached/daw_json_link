#define SIMDJSON_STATIC_REFLECTION 1
#include "simdjson.h"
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
bool sj_write( nj::twitter_t const &v, std::string &o ) { return write_impl( v, o ); }
bool sj_write( nj::citm_t const &v, std::string &o ) { return write_impl( v, o ); }
bool sj_write( nj::canada_t const &v, std::string &o ) { return write_impl( v, o ); }

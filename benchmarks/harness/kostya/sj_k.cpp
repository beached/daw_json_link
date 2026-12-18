#include "k.h"
#include "simdjson.h"
static thread_local simdjson::ondemand::parser g_parser;
kj::result_t sj_run( std::string_view s ) {
	// kostya's simdjson on-demand loop; main pads the buffer
	auto doc = g_parser.iterate( simdjson::padded_string_view( s.data( ), s.size( ), s.size( ) + simdjson::SIMDJSON_PADDING ) );
	kj::result_t r{ };
	std::size_t n = 0;
	for( simdjson::ondemand::object c : doc.find_field( "coordinates" ) ) {
		r.x += double( c.find_field( "x" ) ); r.y += double( c.find_field( "y" ) ); r.z += double( c.find_field( "z" ) );
		++n;
	}
	return { r.x / n, r.y / n, r.z / n };
}

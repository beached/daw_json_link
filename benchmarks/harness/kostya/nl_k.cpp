#include "k.h"
#include <nlohmann/json.hpp>
kj::result_t nl_run( std::string_view s ) {
	auto const j = nlohmann::json::parse( s );
	kj::result_t r{ };
	auto const &a = j.at( "coordinates" );
	for( auto const &c : a ) {
		r.x += c.at( "x" ).get<double>( ); r.y += c.at( "y" ).get<double>( ); r.z += c.at( "z" ).get<double>( );
	}
	double const n = static_cast<double>( a.size( ) );
	return { r.x / n, r.y / n, r.z / n };
}

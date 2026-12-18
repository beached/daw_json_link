#pragma once
#include <string_view>
#include <vector>
namespace kj {
	struct coord_t { double x, y, z; };
	struct doc_t { std::vector<coord_t> coordinates; };
	struct result_t { double x, y, z; };
	inline result_t average( std::vector<coord_t> const &v ) {
		result_t r{ };
		for( auto const &c : v ) { r.x += c.x; r.y += c.y; r.z += c.z; }
		double const n = static_cast<double>( v.size( ) );
		return { r.x / n, r.y / n, r.z / n };
	}
} // namespace kj
#define KJ_DECL( lib ) kj::result_t lib##_run( std::string_view );

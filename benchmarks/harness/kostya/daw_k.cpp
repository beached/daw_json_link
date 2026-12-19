#include "k.h"
#include <daw/json/daw_json_link.h>
#include <daw/json/daw_json_iterator.h>
namespace daw::json {
	template<> struct json_data_contract<kj::coord_t> {
		using type = json_member_list<json_link<"x", double>, json_link<"y", double>, json_link<"z", double>>;
	};
	template<> struct json_data_contract<kj::doc_t> {
		using type = json_member_list<json_link<"coordinates", std::vector<kj::coord_t>>>;
	};
} // namespace daw::json
kj::result_t daw_run( std::string_view s ) { return kj::average( daw::json::from_json<kj::doc_t>( s ).coordinates ); }
kj::result_t dawi_run( std::string_view s ) {
	kj::result_t r{ };
	std::size_t n = 0;
	for( kj::coord_t c : daw::json::json_array_range<kj::coord_t>( s, "coordinates" ) ) { r.x += c.x; r.y += c.y; r.z += c.z; ++n; }
	return { r.x / n, r.y / n, r.z / n };
}

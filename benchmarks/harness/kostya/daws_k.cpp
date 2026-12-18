#include "k.h"
#include <daw/json/daw_json_link.h>
#include <daw/json/daw_from_json_simd.h>
namespace daw::json {
	template<> struct json_data_contract<kj::coord_t> {
		using type = json_member_list<json_link<"x", double>, json_link<"y", double>, json_link<"z", double>>;
	};
	template<> struct json_data_contract<kj::doc_t> {
		using type = json_member_list<json_link<"coordinates", std::vector<kj::coord_t>>>;
	};
} // namespace daw::json
kj::result_t daws_run( std::string_view s ) { return kj::average( daw::json::experimental::from_json_simd<kj::doc_t>( s ).coordinates ); }

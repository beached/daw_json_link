#include "k.h"
#include <glaze/glaze.hpp>
static constexpr glz::opts ropts{ .error_on_unknown_keys = false };
kj::result_t glz_run( std::string_view s ) {
	kj::doc_t d{ };
	if( glz::read<ropts>( d, s ) ) return { -1, -1, -1 };
	return kj::average( d.coordinates );
}

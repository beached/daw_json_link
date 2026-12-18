#include "types.h"
#include <glaze/glaze.hpp>
#include <algorithm>

template<> struct glz::meta<nj::user_t> {
	using T = nj::user_t;
	static constexpr auto value = glz::object(
	  "id", &T::id,
	  "id_str", &T::id_str,
	  "name", &T::name,
	  "screen_name", &T::screen_name,
	  "location", &T::location,
	  "description", &T::description,
	  "url", &T::url,
	  "entities", &T::entities,
	  "protected", &T::protected_,
	  "followers_count", &T::followers_count,
	  "friends_count", &T::friends_count,
	  "listed_count", &T::listed_count,
	  "created_at", &T::created_at,
	  "favourites_count", &T::favourites_count,
	  "utc_offset", &T::utc_offset,
	  "time_zone", &T::time_zone,
	  "geo_enabled", &T::geo_enabled,
	  "verified", &T::verified,
	  "statuses_count", &T::statuses_count,
	  "lang", &T::lang,
	  "contributors_enabled", &T::contributors_enabled,
	  "is_translator", &T::is_translator,
	  "is_translation_enabled", &T::is_translation_enabled,
	  "profile_background_color", &T::profile_background_color,
	  "profile_background_image_url", &T::profile_background_image_url,
	  "profile_background_image_url_https", &T::profile_background_image_url_https,
	  "profile_background_tile", &T::profile_background_tile,
	  "profile_image_url", &T::profile_image_url,
	  "profile_image_url_https", &T::profile_image_url_https,
	  "profile_banner_url", &T::profile_banner_url,
	  "profile_link_color", &T::profile_link_color,
	  "profile_sidebar_border_color", &T::profile_sidebar_border_color,
	  "profile_sidebar_fill_color", &T::profile_sidebar_fill_color,
	  "profile_text_color", &T::profile_text_color,
	  "profile_use_background_image", &T::profile_use_background_image,
	  "default_profile", &T::default_profile,
	  "default_profile_image", &T::default_profile_image,
	  "following", &T::following,
	  "follow_request_sent", &T::follow_request_sent,
	  "notifications", &T::notifications );
};

static constexpr glz::opts ropts{ .error_on_unknown_keys = false };
template<typename T>
static bool parse_impl( std::string_view s, T &out ) {
	return not glz::read<ropts>( out, s );
}
template<typename T>
static bool write_impl( T const &v, std::string &out ) {
	return not glz::write_json( v, out );
}
bool glz_parse( std::string_view s, nj::twitter_t &o ) { return parse_impl( s, o ); }
bool glz_parse( std::string_view s, nj::citm_t &o ) { return parse_impl( s, o ); }
bool glz_parse( std::string_view s, nj::canada_t &o ) { return parse_impl( s, o ); }
bool glz_parse( std::string_view s, nj::cities_t &o ) { return parse_impl( s, o ); }
bool glz_parse( std::string_view s, nj::apache_t &o ) { return parse_impl( s, o ); }
bool glz_find( std::string_view s, std::uint64_t id, std::string &out ) {
	nj::find_doc_t d;
	if( not parse_impl( s, d ) ) { return false; }
	auto it = std::find_if( d.statuses.begin( ), d.statuses.end( ), [&]( auto const &t ) { return t.id == id; } );
	if( it == d.statuses.end( ) ) { return false; }
	out = std::move( it->text );
	return true;
}
// amazon_cellphones: each line read into a tuple; glz::skip skips the unused elements
bool glz_amazon( std::string_view s, nj::amazon_t &out ) {
	using line_t = std::tuple<glz::skip, std::string_view, glz::skip, glz::skip, glz::skip, double, glz::skip,
	                          std::uint64_t, glz::skip>;
	bool ok = true;
	nj::for_each_line( s, [&]( std::string_view line ) {
		line_t t{ };
		if( glz::read<ropts>( t, line ) ) { ok = false; return; }
		nj::amazon_add( out, std::get<1>( t ), std::get<5>( t ), std::get<7>( t ) );
	} );
	return ok;
}
bool glz_write( nj::twitter_t const &v, std::string &o ) { return write_impl( v, o ); }
bool glz_write( nj::citm_t const &v, std::string &o ) { return write_impl( v, o ); }
bool glz_write( nj::canada_t const &v, std::string &o ) { return write_impl( v, o ); }
bool glz_write( nj::cities_t const &v, std::string &o ) { return write_impl( v, o ); }
bool glz_write( nj::apache_t const &v, std::string &o ) { return write_impl( v, o ); }

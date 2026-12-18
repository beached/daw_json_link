#include <string_view>
#include "types.h"
#include <nlohmann/json.hpp>
using nlohmann::json;
template<class T> static void nj_get( json const &j, char const *k, T &o ) { j.at( k ).get_to( o ); }
template<class T> static void nj_get( json const &j, char const *k, std::optional<T> &o ) {
	auto it = j.find( k ); if( it == j.end( ) or it->is_null( ) ) o.reset( ); else o = it->template get<T>( ); }
namespace nj {
void from_json( json const &j, metadata_t &v ) {
	nj_get( j, "result_type", v.result_type );
	nj_get( j, "iso_language_code", v.iso_language_code );
}
void to_json( json &j, metadata_t const &v ) {
	j = json{ { "result_type", v.result_type }, { "iso_language_code", v.iso_language_code } };
}
void from_json( json const &j, url_item_t &v ) {
	nj_get( j, "url", v.url );
	nj_get( j, "expanded_url", v.expanded_url );
	nj_get( j, "display_url", v.display_url );
	nj_get( j, "indices", v.indices );
}
void to_json( json &j, url_item_t const &v ) {
	j = json{ { "url", v.url }, { "expanded_url", v.expanded_url }, { "display_url", v.display_url }, { "indices", v.indices } };
}
void from_json( json const &j, urls_t &v ) {
	nj_get( j, "urls", v.urls );
}
void to_json( json &j, urls_t const &v ) {
	j = json{ { "urls", v.urls } };
}
void from_json( json const &j, user_entities_t &v ) {
	nj_get( j, "url", v.url );
	nj_get( j, "description", v.description );
}
void to_json( json &j, user_entities_t const &v ) {
	j = json{ { "url", v.url }, { "description", v.description } };
}
void from_json( json const &j, user_t &v ) {
	nj_get( j, "id", v.id );
	nj_get( j, "id_str", v.id_str );
	nj_get( j, "name", v.name );
	nj_get( j, "screen_name", v.screen_name );
	nj_get( j, "location", v.location );
	nj_get( j, "description", v.description );
	nj_get( j, "url", v.url );
	nj_get( j, "entities", v.entities );
	nj_get( j, "protected", v.protected_ );
	nj_get( j, "followers_count", v.followers_count );
	nj_get( j, "friends_count", v.friends_count );
	nj_get( j, "listed_count", v.listed_count );
	nj_get( j, "created_at", v.created_at );
	nj_get( j, "favourites_count", v.favourites_count );
	nj_get( j, "utc_offset", v.utc_offset );
	nj_get( j, "time_zone", v.time_zone );
	nj_get( j, "geo_enabled", v.geo_enabled );
	nj_get( j, "verified", v.verified );
	nj_get( j, "statuses_count", v.statuses_count );
	nj_get( j, "lang", v.lang );
	nj_get( j, "contributors_enabled", v.contributors_enabled );
	nj_get( j, "is_translator", v.is_translator );
	nj_get( j, "is_translation_enabled", v.is_translation_enabled );
	nj_get( j, "profile_background_color", v.profile_background_color );
	nj_get( j, "profile_background_image_url", v.profile_background_image_url );
	nj_get( j, "profile_background_image_url_https", v.profile_background_image_url_https );
	nj_get( j, "profile_background_tile", v.profile_background_tile );
	nj_get( j, "profile_image_url", v.profile_image_url );
	nj_get( j, "profile_image_url_https", v.profile_image_url_https );
	nj_get( j, "profile_banner_url", v.profile_banner_url );
	nj_get( j, "profile_link_color", v.profile_link_color );
	nj_get( j, "profile_sidebar_border_color", v.profile_sidebar_border_color );
	nj_get( j, "profile_sidebar_fill_color", v.profile_sidebar_fill_color );
	nj_get( j, "profile_text_color", v.profile_text_color );
	nj_get( j, "profile_use_background_image", v.profile_use_background_image );
	nj_get( j, "default_profile", v.default_profile );
	nj_get( j, "default_profile_image", v.default_profile_image );
	nj_get( j, "following", v.following );
	nj_get( j, "follow_request_sent", v.follow_request_sent );
	nj_get( j, "notifications", v.notifications );
}
void to_json( json &j, user_t const &v ) {
	j = json{ { "id", v.id }, { "id_str", v.id_str }, { "name", v.name }, { "screen_name", v.screen_name }, { "location", v.location }, { "description", v.description }, { "url", v.url }, { "entities", v.entities }, { "protected", v.protected_ }, { "followers_count", v.followers_count }, { "friends_count", v.friends_count }, { "listed_count", v.listed_count }, { "created_at", v.created_at }, { "favourites_count", v.favourites_count }, { "utc_offset", v.utc_offset }, { "time_zone", v.time_zone }, { "geo_enabled", v.geo_enabled }, { "verified", v.verified }, { "statuses_count", v.statuses_count }, { "lang", v.lang }, { "contributors_enabled", v.contributors_enabled }, { "is_translator", v.is_translator }, { "is_translation_enabled", v.is_translation_enabled }, { "profile_background_color", v.profile_background_color }, { "profile_background_image_url", v.profile_background_image_url }, { "profile_background_image_url_https", v.profile_background_image_url_https }, { "profile_background_tile", v.profile_background_tile }, { "profile_image_url", v.profile_image_url }, { "profile_image_url_https", v.profile_image_url_https }, { "profile_banner_url", v.profile_banner_url }, { "profile_link_color", v.profile_link_color }, { "profile_sidebar_border_color", v.profile_sidebar_border_color }, { "profile_sidebar_fill_color", v.profile_sidebar_fill_color }, { "profile_text_color", v.profile_text_color }, { "profile_use_background_image", v.profile_use_background_image }, { "default_profile", v.default_profile }, { "default_profile_image", v.default_profile_image }, { "following", v.following }, { "follow_request_sent", v.follow_request_sent }, { "notifications", v.notifications } };
}
void from_json( json const &j, hashtag_t &v ) {
	nj_get( j, "text", v.text );
	nj_get( j, "indices", v.indices );
}
void to_json( json &j, hashtag_t const &v ) {
	j = json{ { "text", v.text }, { "indices", v.indices } };
}
void from_json( json const &j, user_mention_t &v ) {
	nj_get( j, "screen_name", v.screen_name );
	nj_get( j, "name", v.name );
	nj_get( j, "id", v.id );
	nj_get( j, "id_str", v.id_str );
	nj_get( j, "indices", v.indices );
}
void to_json( json &j, user_mention_t const &v ) {
	j = json{ { "screen_name", v.screen_name }, { "name", v.name }, { "id", v.id }, { "id_str", v.id_str }, { "indices", v.indices } };
}
void from_json( json const &j, size_t_ &v ) {
	nj_get( j, "w", v.w );
	nj_get( j, "h", v.h );
	nj_get( j, "resize", v.resize );
}
void to_json( json &j, size_t_ const &v ) {
	j = json{ { "w", v.w }, { "h", v.h }, { "resize", v.resize } };
}
void from_json( json const &j, sizes_t &v ) {
	nj_get( j, "medium", v.medium );
	nj_get( j, "small", v.small );
	nj_get( j, "thumb", v.thumb );
	nj_get( j, "large", v.large );
}
void to_json( json &j, sizes_t const &v ) {
	j = json{ { "medium", v.medium }, { "small", v.small }, { "thumb", v.thumb }, { "large", v.large } };
}
void from_json( json const &j, media_t &v ) {
	nj_get( j, "id", v.id );
	nj_get( j, "id_str", v.id_str );
	nj_get( j, "indices", v.indices );
	nj_get( j, "media_url", v.media_url );
	nj_get( j, "media_url_https", v.media_url_https );
	nj_get( j, "url", v.url );
	nj_get( j, "display_url", v.display_url );
	nj_get( j, "expanded_url", v.expanded_url );
	nj_get( j, "type", v.type );
	nj_get( j, "sizes", v.sizes );
	nj_get( j, "source_status_id", v.source_status_id );
	nj_get( j, "source_status_id_str", v.source_status_id_str );
}
void to_json( json &j, media_t const &v ) {
	j = json{ { "id", v.id }, { "id_str", v.id_str }, { "indices", v.indices }, { "media_url", v.media_url }, { "media_url_https", v.media_url_https }, { "url", v.url }, { "display_url", v.display_url }, { "expanded_url", v.expanded_url }, { "type", v.type }, { "sizes", v.sizes }, { "source_status_id", v.source_status_id }, { "source_status_id_str", v.source_status_id_str } };
}
void from_json( json const &j, entities_t &v ) {
	nj_get( j, "hashtags", v.hashtags );
	nj_get( j, "urls", v.urls );
	nj_get( j, "user_mentions", v.user_mentions );
	nj_get( j, "media", v.media );
}
void to_json( json &j, entities_t const &v ) {
	j = json{ { "hashtags", v.hashtags }, { "urls", v.urls }, { "user_mentions", v.user_mentions }, { "media", v.media } };
}
void from_json( json const &j, status_base_t &v ) {
	nj_get( j, "metadata", v.metadata );
	nj_get( j, "created_at", v.created_at );
	nj_get( j, "id", v.id );
	nj_get( j, "id_str", v.id_str );
	nj_get( j, "text", v.text );
	nj_get( j, "source", v.source );
	nj_get( j, "truncated", v.truncated );
	nj_get( j, "in_reply_to_status_id", v.in_reply_to_status_id );
	nj_get( j, "in_reply_to_status_id_str", v.in_reply_to_status_id_str );
	nj_get( j, "in_reply_to_user_id", v.in_reply_to_user_id );
	nj_get( j, "in_reply_to_user_id_str", v.in_reply_to_user_id_str );
	nj_get( j, "in_reply_to_screen_name", v.in_reply_to_screen_name );
	nj_get( j, "user", v.user );
	nj_get( j, "retweet_count", v.retweet_count );
	nj_get( j, "favorite_count", v.favorite_count );
	nj_get( j, "entities", v.entities );
	nj_get( j, "favorited", v.favorited );
	nj_get( j, "retweeted", v.retweeted );
	nj_get( j, "possibly_sensitive", v.possibly_sensitive );
	nj_get( j, "lang", v.lang );
}
void to_json( json &j, status_base_t const &v ) {
	j = json{ { "metadata", v.metadata }, { "created_at", v.created_at }, { "id", v.id }, { "id_str", v.id_str }, { "text", v.text }, { "source", v.source }, { "truncated", v.truncated }, { "in_reply_to_status_id", v.in_reply_to_status_id }, { "in_reply_to_status_id_str", v.in_reply_to_status_id_str }, { "in_reply_to_user_id", v.in_reply_to_user_id }, { "in_reply_to_user_id_str", v.in_reply_to_user_id_str }, { "in_reply_to_screen_name", v.in_reply_to_screen_name }, { "user", v.user }, { "retweet_count", v.retweet_count }, { "favorite_count", v.favorite_count }, { "entities", v.entities }, { "favorited", v.favorited }, { "retweeted", v.retweeted }, { "possibly_sensitive", v.possibly_sensitive }, { "lang", v.lang } };
}
void from_json( json const &j, status_t &v ) {
	nj_get( j, "metadata", v.metadata );
	nj_get( j, "created_at", v.created_at );
	nj_get( j, "id", v.id );
	nj_get( j, "id_str", v.id_str );
	nj_get( j, "text", v.text );
	nj_get( j, "source", v.source );
	nj_get( j, "truncated", v.truncated );
	nj_get( j, "in_reply_to_status_id", v.in_reply_to_status_id );
	nj_get( j, "in_reply_to_status_id_str", v.in_reply_to_status_id_str );
	nj_get( j, "in_reply_to_user_id", v.in_reply_to_user_id );
	nj_get( j, "in_reply_to_user_id_str", v.in_reply_to_user_id_str );
	nj_get( j, "in_reply_to_screen_name", v.in_reply_to_screen_name );
	nj_get( j, "user", v.user );
	nj_get( j, "retweet_count", v.retweet_count );
	nj_get( j, "favorite_count", v.favorite_count );
	nj_get( j, "entities", v.entities );
	nj_get( j, "favorited", v.favorited );
	nj_get( j, "retweeted", v.retweeted );
	nj_get( j, "possibly_sensitive", v.possibly_sensitive );
	nj_get( j, "lang", v.lang );
	nj_get( j, "retweeted_status", v.retweeted_status );
}
void to_json( json &j, status_t const &v ) {
	j = json{ { "metadata", v.metadata }, { "created_at", v.created_at }, { "id", v.id }, { "id_str", v.id_str }, { "text", v.text }, { "source", v.source }, { "truncated", v.truncated }, { "in_reply_to_status_id", v.in_reply_to_status_id }, { "in_reply_to_status_id_str", v.in_reply_to_status_id_str }, { "in_reply_to_user_id", v.in_reply_to_user_id }, { "in_reply_to_user_id_str", v.in_reply_to_user_id_str }, { "in_reply_to_screen_name", v.in_reply_to_screen_name }, { "user", v.user }, { "retweet_count", v.retweet_count }, { "favorite_count", v.favorite_count }, { "entities", v.entities }, { "favorited", v.favorited }, { "retweeted", v.retweeted }, { "possibly_sensitive", v.possibly_sensitive }, { "lang", v.lang }, { "retweeted_status", v.retweeted_status } };
}
void from_json( json const &j, search_metadata_t &v ) {
	nj_get( j, "completed_in", v.completed_in );
	nj_get( j, "max_id", v.max_id );
	nj_get( j, "max_id_str", v.max_id_str );
	nj_get( j, "next_results", v.next_results );
	nj_get( j, "query", v.query );
	nj_get( j, "refresh_url", v.refresh_url );
	nj_get( j, "count", v.count );
	nj_get( j, "since_id", v.since_id );
	nj_get( j, "since_id_str", v.since_id_str );
}
void to_json( json &j, search_metadata_t const &v ) {
	j = json{ { "completed_in", v.completed_in }, { "max_id", v.max_id }, { "max_id_str", v.max_id_str }, { "next_results", v.next_results }, { "query", v.query }, { "refresh_url", v.refresh_url }, { "count", v.count }, { "since_id", v.since_id }, { "since_id_str", v.since_id_str } };
}
void from_json( json const &j, twitter_t &v ) {
	nj_get( j, "statuses", v.statuses );
	nj_get( j, "search_metadata", v.search_metadata );
}
void to_json( json &j, twitter_t const &v ) {
	j = json{ { "statuses", v.statuses }, { "search_metadata", v.search_metadata } };
}
void from_json( json const &j, event_t &v ) {
	nj_get( j, "description", v.description );
	nj_get( j, "id", v.id );
	nj_get( j, "logo", v.logo );
	nj_get( j, "name", v.name );
	nj_get( j, "subTopicIds", v.subTopicIds );
	nj_get( j, "subjectCode", v.subjectCode );
	nj_get( j, "subtitle", v.subtitle );
	nj_get( j, "topicIds", v.topicIds );
}
void to_json( json &j, event_t const &v ) {
	j = json{ { "description", v.description }, { "id", v.id }, { "logo", v.logo }, { "name", v.name }, { "subTopicIds", v.subTopicIds }, { "subjectCode", v.subjectCode }, { "subtitle", v.subtitle }, { "topicIds", v.topicIds } };
}
void from_json( json const &j, price_t &v ) {
	nj_get( j, "amount", v.amount );
	nj_get( j, "audienceSubCategoryId", v.audienceSubCategoryId );
	nj_get( j, "seatCategoryId", v.seatCategoryId );
}
void to_json( json &j, price_t const &v ) {
	j = json{ { "amount", v.amount }, { "audienceSubCategoryId", v.audienceSubCategoryId }, { "seatCategoryId", v.seatCategoryId } };
}
void from_json( json const &j, area_t &v ) {
	nj_get( j, "areaId", v.areaId );
	nj_get( j, "blockIds", v.blockIds );
}
void to_json( json &j, area_t const &v ) {
	j = json{ { "areaId", v.areaId }, { "blockIds", v.blockIds } };
}
void from_json( json const &j, seat_category_t &v ) {
	nj_get( j, "areas", v.areas );
	nj_get( j, "seatCategoryId", v.seatCategoryId );
}
void to_json( json &j, seat_category_t const &v ) {
	j = json{ { "areas", v.areas }, { "seatCategoryId", v.seatCategoryId } };
}
void from_json( json const &j, performance_t &v ) {
	nj_get( j, "eventId", v.eventId );
	nj_get( j, "id", v.id );
	nj_get( j, "logo", v.logo );
	nj_get( j, "name", v.name );
	nj_get( j, "prices", v.prices );
	nj_get( j, "seatCategories", v.seatCategories );
	nj_get( j, "seatMapImage", v.seatMapImage );
	nj_get( j, "start", v.start );
	nj_get( j, "venueCode", v.venueCode );
}
void to_json( json &j, performance_t const &v ) {
	j = json{ { "eventId", v.eventId }, { "id", v.id }, { "logo", v.logo }, { "name", v.name }, { "prices", v.prices }, { "seatCategories", v.seatCategories }, { "seatMapImage", v.seatMapImage }, { "start", v.start }, { "venueCode", v.venueCode } };
}
void from_json( json const &j, citm_t &v ) {
	nj_get( j, "areaNames", v.areaNames );
	nj_get( j, "audienceSubCategoryNames", v.audienceSubCategoryNames );
	nj_get( j, "blockNames", v.blockNames );
	nj_get( j, "events", v.events );
	nj_get( j, "performances", v.performances );
	nj_get( j, "seatCategoryNames", v.seatCategoryNames );
	nj_get( j, "subTopicNames", v.subTopicNames );
	nj_get( j, "subjectNames", v.subjectNames );
	nj_get( j, "topicNames", v.topicNames );
	nj_get( j, "topicSubTopics", v.topicSubTopics );
	nj_get( j, "venueNames", v.venueNames );
}
void to_json( json &j, citm_t const &v ) {
	j = json{ { "areaNames", v.areaNames }, { "audienceSubCategoryNames", v.audienceSubCategoryNames }, { "blockNames", v.blockNames }, { "events", v.events }, { "performances", v.performances }, { "seatCategoryNames", v.seatCategoryNames }, { "subTopicNames", v.subTopicNames }, { "subjectNames", v.subjectNames }, { "topicNames", v.topicNames }, { "topicSubTopics", v.topicSubTopics }, { "venueNames", v.venueNames } };
}
void from_json( json const &j, properties_t &v ) {
	nj_get( j, "name", v.name );
}
void to_json( json &j, properties_t const &v ) {
	j = json{ { "name", v.name } };
}
void from_json( json const &j, geometry_t &v ) {
	nj_get( j, "type", v.type );
	nj_get( j, "coordinates", v.coordinates );
}
void to_json( json &j, geometry_t const &v ) {
	j = json{ { "type", v.type }, { "coordinates", v.coordinates } };
}
void from_json( json const &j, feature_t &v ) {
	nj_get( j, "type", v.type );
	nj_get( j, "properties", v.properties );
	nj_get( j, "geometry", v.geometry );
}
void to_json( json &j, feature_t const &v ) {
	j = json{ { "type", v.type }, { "properties", v.properties }, { "geometry", v.geometry } };
}
void from_json( json const &j, canada_t &v ) {
	nj_get( j, "type", v.type );
	nj_get( j, "features", v.features );
}
void to_json( json &j, canada_t const &v ) {
	j = json{ { "type", v.type }, { "features", v.features } };
}
void from_json( json const &j, city_t &v ) {
	nj_get( j, "country", v.country );
	nj_get( j, "name", v.name );
	nj_get( j, "lat", v.lat );
	nj_get( j, "lng", v.lng );
}
void to_json( json &j, city_t const &v ) {
	j = json{ { "country", v.country }, { "name", v.name }, { "lat", v.lat }, { "lng", v.lng } };
}
void from_json( json const &j, job_t &v ) {
	nj_get( j, "name", v.name );
	nj_get( j, "url", v.url );
	nj_get( j, "color", v.color );
}
void to_json( json &j, job_t const &v ) {
	j = json{ { "name", v.name }, { "url", v.url }, { "color", v.color } };
}
void from_json( json const &j, view_t &v ) {
	nj_get( j, "name", v.name );
	nj_get( j, "url", v.url );
}
void to_json( json &j, view_t const &v ) {
	j = json{ { "name", v.name }, { "url", v.url } };
}
void from_json( json const &j, apache_t &v ) {
	nj_get( j, "mode", v.mode );
	nj_get( j, "nodeDescription", v.nodeDescription );
	nj_get( j, "nodeName", v.nodeName );
	nj_get( j, "numExecutors", v.numExecutors );
	nj_get( j, "description", v.description );
	nj_get( j, "jobs", v.jobs );
	nj_get( j, "primaryView", v.primaryView );
	nj_get( j, "quietingDown", v.quietingDown );
	nj_get( j, "slaveAgentPort", v.slaveAgentPort );
	nj_get( j, "useCrumbs", v.useCrumbs );
	nj_get( j, "useSecurity", v.useSecurity );
	nj_get( j, "views", v.views );
}
void to_json( json &j, apache_t const &v ) {
	j = json{ { "mode", v.mode }, { "nodeDescription", v.nodeDescription }, { "nodeName", v.nodeName }, { "numExecutors", v.numExecutors }, { "description", v.description }, { "jobs", v.jobs }, { "primaryView", v.primaryView }, { "quietingDown", v.quietingDown }, { "slaveAgentPort", v.slaveAgentPort }, { "useCrumbs", v.useCrumbs }, { "useSecurity", v.useSecurity }, { "views", v.views } };
}
void from_json( json const &j, tweet_min_t &v ) {
	nj_get( j, "id", v.id );
	nj_get( j, "text", v.text );
}
void to_json( json &j, tweet_min_t const &v ) {
	j = json{ { "id", v.id }, { "text", v.text } };
}
void from_json( json const &j, find_doc_t &v ) {
	nj_get( j, "statuses", v.statuses );
}
void to_json( json &j, find_doc_t const &v ) {
	j = json{ { "statuses", v.statuses } };
}
} // namespace nj
template<typename T>
static bool parse_impl( std::string_view s, T &out ) {
	json::parse( s ).get_to( out );
	return true;
}
template<typename T>
static bool write_impl( T const &v, std::string &out ) {
	out = json( v ).dump( );
	return true;
}
bool nl_find( std::string_view s, std::uint64_t id, std::string &out ) {
	auto const j = json::parse( s );
	for( auto const &t : j.at( "statuses" ) ) {
		if( t.at( "id" ).get<std::uint64_t>( ) == id ) {
			out = t.at( "text" ).get<std::string>( );
			return true;
		}
	}
	return false;
}
// amazon_cellphones: a DOM per line
bool nl_amazon( std::string_view s, nj::amazon_t &out ) {
	nj::for_each_line( s, [&]( std::string_view line ) {
		auto const j = json::parse( line );
		nj::amazon_add( out, j[1].get_ref<std::string const &>( ), j[5].get<double>( ), j[7].get<std::uint64_t>( ) );
	} );
	return true;
}
bool nl_parse( std::string_view s, nj::twitter_t &o ) { return parse_impl( s, o ); }
bool nl_write( nj::twitter_t const &v, std::string &o ) { return write_impl( v, o ); }
bool nl_parse( std::string_view s, nj::citm_t &o ) { return parse_impl( s, o ); }
bool nl_write( nj::citm_t const &v, std::string &o ) { return write_impl( v, o ); }
bool nl_parse( std::string_view s, nj::canada_t &o ) { return parse_impl( s, o ); }
bool nl_write( nj::canada_t const &v, std::string &o ) { return write_impl( v, o ); }
bool nl_parse( std::string_view s, nj::cities_t &o ) { return parse_impl( s, o ); }
bool nl_write( nj::cities_t const &v, std::string &o ) { return write_impl( v, o ); }
bool nl_parse( std::string_view s, nj::apache_t &o ) { return parse_impl( s, o ); }
bool nl_write( nj::apache_t const &v, std::string &o ) { return write_impl( v, o ); }

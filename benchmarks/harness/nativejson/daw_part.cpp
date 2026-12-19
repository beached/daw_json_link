#include "types.h"
#include <daw/json/daw_json_link.h>
#include <daw/json/daw_from_json_simd.h>
#include <daw/json/daw_json_iterator.h>
#include <daw/json/daw_json_simd_iterator.h>
#include <daw/json/daw_json_lines_iterator.h>
#include <algorithm>
#include <atomic>
#include <thread>

namespace daw::json {
	template<> struct json_data_contract<nj::metadata_t> {
		using type = json_member_list<
		  json_link<"result_type", std::string>,
		  json_link<"iso_language_code", std::string>>;
		static constexpr auto to_json_data( nj::metadata_t const &v ) {
			return std::forward_as_tuple( v.result_type, v.iso_language_code );
		}
	};
	template<> struct json_data_contract<nj::url_item_t> {
		using type = json_member_list<
		  json_link<"url", std::string>,
		  json_link<"expanded_url", std::string>,
		  json_link<"display_url", std::string>,
		  json_link<"indices", std::vector<std::int32_t>>>;
		static constexpr auto to_json_data( nj::url_item_t const &v ) {
			return std::forward_as_tuple( v.url, v.expanded_url, v.display_url, v.indices );
		}
	};
	template<> struct json_data_contract<nj::urls_t> {
		using type = json_member_list<
		  json_link<"urls", std::vector<nj::url_item_t>>>;
		static constexpr auto to_json_data( nj::urls_t const &v ) {
			return std::forward_as_tuple( v.urls );
		}
	};
	template<> struct json_data_contract<nj::user_entities_t> {
		using type = json_member_list<
		  json_link<"url", std::optional<nj::urls_t>>,
		  json_link<"description", nj::urls_t>>;
		static constexpr auto to_json_data( nj::user_entities_t const &v ) {
			return std::forward_as_tuple( v.url, v.description );
		}
	};
	template<> struct json_data_contract<nj::user_t> {
		using type = json_member_list<
		  json_link<"id", std::int64_t>,
		  json_link<"id_str", std::string>,
		  json_link<"name", std::string>,
		  json_link<"screen_name", std::string>,
		  json_link<"location", std::string>,
		  json_link<"description", std::string>,
		  json_link<"url", std::optional<std::string>>,
		  json_link<"entities", nj::user_entities_t>,
		  json_link<"protected", bool>,
		  json_link<"followers_count", std::int32_t>,
		  json_link<"friends_count", std::int32_t>,
		  json_link<"listed_count", std::int32_t>,
		  json_link<"created_at", std::string>,
		  json_link<"favourites_count", std::int32_t>,
		  json_link<"utc_offset", std::optional<std::int32_t>>,
		  json_link<"time_zone", std::optional<std::string>>,
		  json_link<"geo_enabled", bool>,
		  json_link<"verified", bool>,
		  json_link<"statuses_count", std::int32_t>,
		  json_link<"lang", std::string>,
		  json_link<"contributors_enabled", bool>,
		  json_link<"is_translator", bool>,
		  json_link<"is_translation_enabled", bool>,
		  json_link<"profile_background_color", std::string>,
		  json_link<"profile_background_image_url", std::string>,
		  json_link<"profile_background_image_url_https", std::string>,
		  json_link<"profile_background_tile", bool>,
		  json_link<"profile_image_url", std::string>,
		  json_link<"profile_image_url_https", std::string>,
		  json_link<"profile_banner_url", std::optional<std::string>>,
		  json_link<"profile_link_color", std::string>,
		  json_link<"profile_sidebar_border_color", std::string>,
		  json_link<"profile_sidebar_fill_color", std::string>,
		  json_link<"profile_text_color", std::string>,
		  json_link<"profile_use_background_image", bool>,
		  json_link<"default_profile", bool>,
		  json_link<"default_profile_image", bool>,
		  json_link<"following", bool>,
		  json_link<"follow_request_sent", bool>,
		  json_link<"notifications", bool>>;
		static constexpr auto to_json_data( nj::user_t const &v ) {
			return std::forward_as_tuple( v.id, v.id_str, v.name, v.screen_name, v.location, v.description, v.url, v.entities, v.protected_, v.followers_count, v.friends_count, v.listed_count, v.created_at, v.favourites_count, v.utc_offset, v.time_zone, v.geo_enabled, v.verified, v.statuses_count, v.lang, v.contributors_enabled, v.is_translator, v.is_translation_enabled, v.profile_background_color, v.profile_background_image_url, v.profile_background_image_url_https, v.profile_background_tile, v.profile_image_url, v.profile_image_url_https, v.profile_banner_url, v.profile_link_color, v.profile_sidebar_border_color, v.profile_sidebar_fill_color, v.profile_text_color, v.profile_use_background_image, v.default_profile, v.default_profile_image, v.following, v.follow_request_sent, v.notifications );
		}
	};
	template<> struct json_data_contract<nj::hashtag_t> {
		using type = json_member_list<
		  json_link<"text", std::string>,
		  json_link<"indices", std::vector<std::int32_t>>>;
		static constexpr auto to_json_data( nj::hashtag_t const &v ) {
			return std::forward_as_tuple( v.text, v.indices );
		}
	};
	template<> struct json_data_contract<nj::user_mention_t> {
		using type = json_member_list<
		  json_link<"screen_name", std::string>,
		  json_link<"name", std::string>,
		  json_link<"id", std::int64_t>,
		  json_link<"id_str", std::string>,
		  json_link<"indices", std::vector<std::int32_t>>>;
		static constexpr auto to_json_data( nj::user_mention_t const &v ) {
			return std::forward_as_tuple( v.screen_name, v.name, v.id, v.id_str, v.indices );
		}
	};
	template<> struct json_data_contract<nj::size_t_> {
		using type = json_member_list<
		  json_link<"w", std::int32_t>,
		  json_link<"h", std::int32_t>,
		  json_link<"resize", std::string>>;
		static constexpr auto to_json_data( nj::size_t_ const &v ) {
			return std::forward_as_tuple( v.w, v.h, v.resize );
		}
	};
	template<> struct json_data_contract<nj::sizes_t> {
		using type = json_member_list<
		  json_link<"medium", nj::size_t_>,
		  json_link<"small", nj::size_t_>,
		  json_link<"thumb", nj::size_t_>,
		  json_link<"large", nj::size_t_>>;
		static constexpr auto to_json_data( nj::sizes_t const &v ) {
			return std::forward_as_tuple( v.medium, v.small, v.thumb, v.large );
		}
	};
	template<> struct json_data_contract<nj::media_t> {
		using type = json_member_list<
		  json_link<"id", std::int64_t>,
		  json_link<"id_str", std::string>,
		  json_link<"indices", std::vector<std::int32_t>>,
		  json_link<"media_url", std::string>,
		  json_link<"media_url_https", std::string>,
		  json_link<"url", std::string>,
		  json_link<"display_url", std::string>,
		  json_link<"expanded_url", std::string>,
		  json_link<"type", std::string>,
		  json_link<"sizes", nj::sizes_t>,
		  json_link<"source_status_id", std::optional<std::int64_t>>,
		  json_link<"source_status_id_str", std::optional<std::string>>>;
		static constexpr auto to_json_data( nj::media_t const &v ) {
			return std::forward_as_tuple( v.id, v.id_str, v.indices, v.media_url, v.media_url_https, v.url, v.display_url, v.expanded_url, v.type, v.sizes, v.source_status_id, v.source_status_id_str );
		}
	};
	template<> struct json_data_contract<nj::entities_t> {
		using type = json_member_list<
		  json_link<"hashtags", std::vector<nj::hashtag_t>>,
		  json_link<"urls", std::vector<nj::url_item_t>>,
		  json_link<"user_mentions", std::vector<nj::user_mention_t>>,
		  json_link<"media", std::optional<std::vector<nj::media_t>>>>;
		static constexpr auto to_json_data( nj::entities_t const &v ) {
			return std::forward_as_tuple( v.hashtags, v.urls, v.user_mentions, v.media );
		}
	};
	template<> struct json_data_contract<nj::status_base_t> {
		using type = json_member_list<
		  json_link<"metadata", nj::metadata_t>,
		  json_link<"created_at", std::string>,
		  json_link<"id", std::int64_t>,
		  json_link<"id_str", std::string>,
		  json_link<"text", std::string>,
		  json_link<"source", std::string>,
		  json_link<"truncated", bool>,
		  json_link<"in_reply_to_status_id", std::optional<std::int64_t>>,
		  json_link<"in_reply_to_status_id_str", std::optional<std::string>>,
		  json_link<"in_reply_to_user_id", std::optional<std::int64_t>>,
		  json_link<"in_reply_to_user_id_str", std::optional<std::string>>,
		  json_link<"in_reply_to_screen_name", std::optional<std::string>>,
		  json_link<"user", nj::user_t>,
		  json_link<"retweet_count", std::int32_t>,
		  json_link<"favorite_count", std::int32_t>,
		  json_link<"entities", nj::entities_t>,
		  json_link<"favorited", bool>,
		  json_link<"retweeted", bool>,
		  json_link<"possibly_sensitive", std::optional<bool>>,
		  json_link<"lang", std::string>>;
		static constexpr auto to_json_data( nj::status_base_t const &v ) {
			return std::forward_as_tuple( v.metadata, v.created_at, v.id, v.id_str, v.text, v.source, v.truncated, v.in_reply_to_status_id, v.in_reply_to_status_id_str, v.in_reply_to_user_id, v.in_reply_to_user_id_str, v.in_reply_to_screen_name, v.user, v.retweet_count, v.favorite_count, v.entities, v.favorited, v.retweeted, v.possibly_sensitive, v.lang );
		}
	};
	template<> struct json_data_contract<nj::status_t> {
		using type = json_member_list<
		  json_link<"metadata", nj::metadata_t>,
		  json_link<"created_at", std::string>,
		  json_link<"id", std::int64_t>,
		  json_link<"id_str", std::string>,
		  json_link<"text", std::string>,
		  json_link<"source", std::string>,
		  json_link<"truncated", bool>,
		  json_link<"in_reply_to_status_id", std::optional<std::int64_t>>,
		  json_link<"in_reply_to_status_id_str", std::optional<std::string>>,
		  json_link<"in_reply_to_user_id", std::optional<std::int64_t>>,
		  json_link<"in_reply_to_user_id_str", std::optional<std::string>>,
		  json_link<"in_reply_to_screen_name", std::optional<std::string>>,
		  json_link<"user", nj::user_t>,
		  json_link<"retweet_count", std::int32_t>,
		  json_link<"favorite_count", std::int32_t>,
		  json_link<"entities", nj::entities_t>,
		  json_link<"favorited", bool>,
		  json_link<"retweeted", bool>,
		  json_link<"possibly_sensitive", std::optional<bool>>,
		  json_link<"lang", std::string>,
		  json_link<"retweeted_status", std::optional<nj::status_base_t>>>;
		static constexpr auto to_json_data( nj::status_t const &v ) {
			return std::forward_as_tuple( v.metadata, v.created_at, v.id, v.id_str, v.text, v.source, v.truncated, v.in_reply_to_status_id, v.in_reply_to_status_id_str, v.in_reply_to_user_id, v.in_reply_to_user_id_str, v.in_reply_to_screen_name, v.user, v.retweet_count, v.favorite_count, v.entities, v.favorited, v.retweeted, v.possibly_sensitive, v.lang, v.retweeted_status );
		}
	};
	template<> struct json_data_contract<nj::search_metadata_t> {
		using type = json_member_list<
		  json_link<"completed_in", double>,
		  json_link<"max_id", std::int64_t>,
		  json_link<"max_id_str", std::string>,
		  json_link<"next_results", std::string>,
		  json_link<"query", std::string>,
		  json_link<"refresh_url", std::string>,
		  json_link<"count", std::int64_t>,
		  json_link<"since_id", std::int64_t>,
		  json_link<"since_id_str", std::string>>;
		static constexpr auto to_json_data( nj::search_metadata_t const &v ) {
			return std::forward_as_tuple( v.completed_in, v.max_id, v.max_id_str, v.next_results, v.query, v.refresh_url, v.count, v.since_id, v.since_id_str );
		}
	};
	template<> struct json_data_contract<nj::twitter_t> {
		using type = json_member_list<
		  json_link<"statuses", std::vector<nj::status_t>>,
		  json_link<"search_metadata", nj::search_metadata_t>>;
		static constexpr auto to_json_data( nj::twitter_t const &v ) {
			return std::forward_as_tuple( v.statuses, v.search_metadata );
		}
	};
	template<> struct json_data_contract<nj::event_t> {
		using type = json_member_list<
		  json_link<"description", std::optional<std::string>>,
		  json_link<"id", std::int64_t>,
		  json_link<"logo", std::optional<std::string>>,
		  json_link<"name", std::string>,
		  json_link<"subTopicIds", std::vector<std::int64_t>>,
		  json_link<"subjectCode", std::optional<std::string>>,
		  json_link<"subtitle", std::optional<std::string>>,
		  json_link<"topicIds", std::vector<std::int64_t>>>;
		static constexpr auto to_json_data( nj::event_t const &v ) {
			return std::forward_as_tuple( v.description, v.id, v.logo, v.name, v.subTopicIds, v.subjectCode, v.subtitle, v.topicIds );
		}
	};
	template<> struct json_data_contract<nj::price_t> {
		using type = json_member_list<
		  json_link<"amount", std::int64_t>,
		  json_link<"audienceSubCategoryId", std::int64_t>,
		  json_link<"seatCategoryId", std::int64_t>>;
		static constexpr auto to_json_data( nj::price_t const &v ) {
			return std::forward_as_tuple( v.amount, v.audienceSubCategoryId, v.seatCategoryId );
		}
	};
	template<> struct json_data_contract<nj::area_t> {
		using type = json_member_list<
		  json_link<"areaId", std::int64_t>,
		  json_link<"blockIds", std::vector<std::int64_t>>>;
		static constexpr auto to_json_data( nj::area_t const &v ) {
			return std::forward_as_tuple( v.areaId, v.blockIds );
		}
	};
	template<> struct json_data_contract<nj::seat_category_t> {
		using type = json_member_list<
		  json_link<"areas", std::vector<nj::area_t>>,
		  json_link<"seatCategoryId", std::int64_t>>;
		static constexpr auto to_json_data( nj::seat_category_t const &v ) {
			return std::forward_as_tuple( v.areas, v.seatCategoryId );
		}
	};
	template<> struct json_data_contract<nj::performance_t> {
		using type = json_member_list<
		  json_link<"eventId", std::int64_t>,
		  json_link<"id", std::int64_t>,
		  json_link<"logo", std::optional<std::string>>,
		  json_link<"name", std::optional<std::string>>,
		  json_link<"prices", std::vector<nj::price_t>>,
		  json_link<"seatCategories", std::vector<nj::seat_category_t>>,
		  json_link<"seatMapImage", std::optional<std::string>>,
		  json_link<"start", std::int64_t>,
		  json_link<"venueCode", std::string>>;
		static constexpr auto to_json_data( nj::performance_t const &v ) {
			return std::forward_as_tuple( v.eventId, v.id, v.logo, v.name, v.prices, v.seatCategories, v.seatMapImage, v.start, v.venueCode );
		}
	};
	template<> struct json_data_contract<nj::citm_t> {
		using type = json_member_list<
		  json_link<"areaNames", nj::str_map>,
		  json_link<"audienceSubCategoryNames", nj::str_map>,
		  json_link<"blockNames", nj::str_map>,
		  json_link<"events", std::map<std::string, nj::event_t>>,
		  json_link<"performances", std::vector<nj::performance_t>>,
		  json_link<"seatCategoryNames", nj::str_map>,
		  json_link<"subTopicNames", nj::str_map>,
		  json_link<"subjectNames", nj::str_map>,
		  json_link<"topicNames", nj::str_map>,
		  json_link<"topicSubTopics", std::map<std::string, std::vector<std::int64_t>>>,
		  json_link<"venueNames", nj::str_map>>;
		static constexpr auto to_json_data( nj::citm_t const &v ) {
			return std::forward_as_tuple( v.areaNames, v.audienceSubCategoryNames, v.blockNames, v.events, v.performances, v.seatCategoryNames, v.subTopicNames, v.subjectNames, v.topicNames, v.topicSubTopics, v.venueNames );
		}
	};
	template<> struct json_data_contract<nj::properties_t> {
		using type = json_member_list<
		  json_link<"name", std::string>>;
		static constexpr auto to_json_data( nj::properties_t const &v ) {
			return std::forward_as_tuple( v.name );
		}
	};
	template<> struct json_data_contract<nj::geometry_t> {
		using type = json_member_list<
		  json_link<"type", std::string>,
		  json_link<"coordinates", std::vector<std::vector<nj::point_t>>>>;
		static constexpr auto to_json_data( nj::geometry_t const &v ) {
			return std::forward_as_tuple( v.type, v.coordinates );
		}
	};
	template<> struct json_data_contract<nj::feature_t> {
		using type = json_member_list<
		  json_link<"type", std::string>,
		  json_link<"properties", nj::properties_t>,
		  json_link<"geometry", nj::geometry_t>>;
		static constexpr auto to_json_data( nj::feature_t const &v ) {
			return std::forward_as_tuple( v.type, v.properties, v.geometry );
		}
	};
	template<> struct json_data_contract<nj::canada_t> {
		using type = json_member_list<
		  json_link<"type", std::string>,
		  json_link<"features", std::vector<nj::feature_t>>>;
		static constexpr auto to_json_data( nj::canada_t const &v ) {
			return std::forward_as_tuple( v.type, v.features );
		}
	};
	template<> struct json_data_contract<nj::city_t> {
		using type = json_member_list<
		  json_link<"country", std::string>,
		  json_link<"name", std::string>,
		  json_link<"lat", std::string>,
		  json_link<"lng", std::string>>;
		static constexpr auto to_json_data( nj::city_t const &v ) {
			return std::forward_as_tuple( v.country, v.name, v.lat, v.lng );
		}
	};
	template<> struct json_data_contract<nj::job_t> {
		using type = json_member_list<
		  json_link<"name", std::string>,
		  json_link<"url", std::string>,
		  json_link<"color", std::string>>;
		static constexpr auto to_json_data( nj::job_t const &v ) {
			return std::forward_as_tuple( v.name, v.url, v.color );
		}
	};
	template<> struct json_data_contract<nj::view_t> {
		using type = json_member_list<
		  json_link<"name", std::string>,
		  json_link<"url", std::string>>;
		static constexpr auto to_json_data( nj::view_t const &v ) {
			return std::forward_as_tuple( v.name, v.url );
		}
	};
	template<> struct json_data_contract<nj::apache_t> {
		using type = json_member_list<
		  json_link<"mode", std::string>,
		  json_link<"nodeDescription", std::string>,
		  json_link<"nodeName", std::string>,
		  json_link<"numExecutors", std::int64_t>,
		  json_link<"description", std::string>,
		  json_link<"jobs", std::vector<nj::job_t>>,
		  json_link<"primaryView", nj::view_t>,
		  json_link<"quietingDown", bool>,
		  json_link<"slaveAgentPort", std::int64_t>,
		  json_link<"useCrumbs", bool>,
		  json_link<"useSecurity", bool>,
		  json_link<"views", std::vector<nj::view_t>>>;
		static constexpr auto to_json_data( nj::apache_t const &v ) {
			return std::forward_as_tuple( v.mode, v.nodeDescription, v.nodeName, v.numExecutors, v.description, v.jobs, v.primaryView, v.quietingDown, v.slaveAgentPort, v.useCrumbs, v.useSecurity, v.views );
		}
	};
	template<> struct json_data_contract<nj::tweet_min_t> {
		using type = json_member_list<
		  json_link<"id", std::uint64_t>,
		  json_link<"text", std::string>>;
		static constexpr auto to_json_data( nj::tweet_min_t const &v ) {
			return std::forward_as_tuple( v.id, v.text );
		}
	};
	template<> struct json_data_contract<nj::find_doc_t> {
		using type = json_member_list<
		  json_link<"statuses", std::vector<nj::tweet_min_t>>>;
		static constexpr auto to_json_data( nj::find_doc_t const &v ) {
			return std::forward_as_tuple( v.statuses );
		}
	};
} // namespace daw::json

// The lazy find keeps text as a view into the document, as tests/src/find_tweet_test.cpp does
struct tweet_view_t { std::uint64_t id; std::string_view text; };
template<> struct daw::json::json_data_contract<tweet_view_t> {
	using type = json_member_list<json_link<"id", std::uint64_t>, json_link<"text", std::string_view>>;
};

template<typename T>
static bool parse_impl( std::string_view s, T &out ) {
#if defined( NJ_DAW_SIMD )
	out = daw::json::experimental::from_json_simd<T>( s );
#else
	out = daw::json::from_json<T>( s );
#endif
	return true;
}
template<typename T>
static bool write_impl( T const &v, std::string &out ) {
	out.clear( );
	daw::json::to_json( v, out );
	return true;
}
#if defined( NJ_DAW_SIMD )
#define LIB daws
#else
#define LIB daw
#endif
#define CAT2( a, b ) a##b
#define CAT( a, b ) CAT2( a, b )
bool CAT( LIB, _parse )( std::string_view s, nj::twitter_t &o ) { return parse_impl( s, o ); }
bool CAT( LIB, _parse )( std::string_view s, nj::citm_t &o ) { return parse_impl( s, o ); }
bool CAT( LIB, _parse )( std::string_view s, nj::canada_t &o ) { return parse_impl( s, o ); }
bool CAT( LIB, _parse )( std::string_view s, nj::cities_t &o ) { return parse_impl( s, o ); }
bool CAT( LIB, _parse )( std::string_view s, nj::apache_t &o ) { return parse_impl( s, o ); }
bool CAT( LIB, _write )( nj::twitter_t const &v, std::string &o ) { return write_impl( v, o ); }
bool CAT( LIB, _write )( nj::citm_t const &v, std::string &o ) { return write_impl( v, o ); }
bool CAT( LIB, _write )( nj::canada_t const &v, std::string &o ) { return write_impl( v, o ); }
bool CAT( LIB, _write )( nj::cities_t const &v, std::string &o ) { return write_impl( v, o ); }
bool CAT( LIB, _write )( nj::apache_t const &v, std::string &o ) { return write_impl( v, o ); }

// find_tweet, two ways: parse every status into a vector then search it (as glaze and serde do),
// or walk "statuses" lazily and stop at the match (dawi/dawsi, like simdjson on-demand)
bool CAT( LIB, _find )( std::string_view s, std::uint64_t id, std::string &out ) {
	nj::find_doc_t d;
	if( not parse_impl( s, d ) ) { return false; }
	auto it = std::find_if( d.statuses.begin( ), d.statuses.end( ), [&]( auto const &t ) { return t.id == id; } );
	if( it == d.statuses.end( ) ) { return false; }
	out = std::move( it->text );
	return true;
}
#if defined( NJ_DAW_SIMD )
bool dawsi_find( std::string_view s, std::uint64_t id, std::string &out ) {
	for( tweet_view_t t : daw::json::experimental::json_simd_array_range<tweet_view_t>( s, "statuses" ) ) {
#else
bool dawi_find( std::string_view s, std::uint64_t id, std::string &out ) {
	for( tweet_view_t t : daw::json::json_array_range<tweet_view_t>( s, "statuses" ) ) {
#endif
		if( t.id == id ) {
			out.assign( t.text );
			return true;
		}
	}
	return false;
}

// amazon_cellphones: a line is an array; only positions 1, 5 and 7 are mapped, as in
// tests/src/amazon_cellphones_test.cpp
using amazon_line_t = daw::json::json_tuple_no_name<
  std::tuple<std::string_view, double, std::uint64_t>,
  daw::json::json_tuple_member_list<daw::json::json_tuple_member<1, std::string_view>,
                                    daw::json::json_tuple_member<5, double>,
                                    daw::json::json_tuple_member<7, std::uint64_t>>>;

// Multithreaded: json_lines_blocks cuts the document into 64 KiB blocks at line ends; threads
// claim blocks from a shared counter, each sums into its own map, and the maps are merged after
// the join. The same scheme as simdjson's slice_at row
template<typename Block>
static void amazon_threaded( std::string_view s, nj::amazon_t &out, Block &&block ) {
	auto const blocks = daw::json::json_lines_blocks<amazon_line_t>( s, 64 * 1024 );
	auto const n = nj::thread_count( );
	std::atomic<std::size_t> next{ 0 };
	std::vector<nj::amazon_t> parts( n );
	std::vector<std::thread> pool;
	pool.reserve( n );
	for( unsigned t = 0; t < n; ++t ) {
		pool.emplace_back( [&, t] {
			for( std::size_t i; ( i = next.fetch_add( 1, std::memory_order_relaxed ) ) < blocks.size( ); ) {
				block( blocks, i, parts[t] );
			}
		} );
	}
	for( auto &th : pool ) { th.join( ); }
	for( auto const &p : parts ) { nj::amazon_merge( out, p ); }
}

#if not defined( NJ_DAW_SIMD )
bool daw_amazon( std::string_view s, nj::amazon_t &out ) {
	for( auto [brand, rating, reviews] : daw::json::json_lines_range<amazon_line_t>( s ) ) {
		nj::amazon_add( out, brand, rating, reviews );
	}
	return true;
}

bool dawt_amazon( std::string_view s, nj::amazon_t &out ) {
	amazon_threaded( s, out, []( auto const &blocks, std::size_t i, nj::amazon_t &r ) {
		for( auto [brand, rating, reviews] : blocks[i] ) { nj::amazon_add( r, brand, rating, reviews ); }
	} );
	return true;
}
#else
// from_json_simd on each line
static void amazon_lines( std::string_view s, nj::amazon_t &out ) {
	nj::for_each_line( s, [&]( std::string_view line ) {
		auto [brand, rating, reviews] = daw::json::experimental::from_json_simd<amazon_line_t>( line );
		nj::amazon_add( out, brand, rating, reviews );
	} );
}

bool daws_amazon( std::string_view s, nj::amazon_t &out ) {
	amazon_lines( s, out );
	return true;
}

bool dawst_amazon( std::string_view s, nj::amazon_t &out ) {
	amazon_threaded( s, out, []( auto const &blocks, std::size_t i, nj::amazon_t &r ) {
		amazon_lines( blocks.block_document( i ), r );
	} );
	return true;
}
#endif

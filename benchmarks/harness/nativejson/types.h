// Plain aggregates shared by daw, glaze and simdjson
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifndef NJ_RENAME
#define NJ_RENAME( n )
#endif

namespace nj {
	// twitter
	struct metadata_t { std::string result_type; std::string iso_language_code; };
	struct url_item_t { std::string url; std::string expanded_url; std::string display_url; std::vector<std::int32_t> indices; };
	struct urls_t { std::vector<url_item_t> urls; };
	struct user_entities_t { std::optional<urls_t> url; urls_t description; };
	struct user_t {
		std::int64_t id; std::string id_str; std::string name; std::string screen_name; std::string location;
		std::string description; std::optional<std::string> url; user_entities_t entities;
		NJ_RENAME( "protected" ) bool protected_;
		std::int32_t followers_count; std::int32_t friends_count; std::int32_t listed_count; std::string created_at;
		std::int32_t favourites_count; std::optional<std::int32_t> utc_offset; std::optional<std::string> time_zone;
		bool geo_enabled; bool verified; std::int32_t statuses_count; std::string lang; bool contributors_enabled;
		bool is_translator; bool is_translation_enabled; std::string profile_background_color;
		std::string profile_background_image_url; std::string profile_background_image_url_https;
		bool profile_background_tile; std::string profile_image_url; std::string profile_image_url_https;
		std::optional<std::string> profile_banner_url; std::string profile_link_color;
		std::string profile_sidebar_border_color; std::string profile_sidebar_fill_color; std::string profile_text_color;
		bool profile_use_background_image; bool default_profile; bool default_profile_image; bool following;
		bool follow_request_sent; bool notifications;
	};
	struct hashtag_t { std::string text; std::vector<std::int32_t> indices; };
	struct user_mention_t { std::string screen_name; std::string name; std::int64_t id; std::string id_str; std::vector<std::int32_t> indices; };
	struct size_t_ { std::int32_t w; std::int32_t h; std::string resize; };
	struct sizes_t { size_t_ medium; size_t_ small; size_t_ thumb; size_t_ large; };
	struct media_t {
		std::int64_t id; std::string id_str; std::vector<std::int32_t> indices; std::string media_url;
		std::string media_url_https; std::string url; std::string display_url; std::string expanded_url;
		std::string type; sizes_t sizes; std::optional<std::int64_t> source_status_id;
		std::optional<std::string> source_status_id_str;
	};
	struct entities_t {
		std::vector<hashtag_t> hashtags; std::vector<url_item_t> urls; std::vector<user_mention_t> user_mentions;
		std::optional<std::vector<media_t>> media;
	};
	struct status_base_t {
		metadata_t metadata; std::string created_at; std::int64_t id; std::string id_str; std::string text;
		std::string source; bool truncated; std::optional<std::int64_t> in_reply_to_status_id;
		std::optional<std::string> in_reply_to_status_id_str; std::optional<std::int64_t> in_reply_to_user_id;
		std::optional<std::string> in_reply_to_user_id_str; std::optional<std::string> in_reply_to_screen_name;
		user_t user; std::int32_t retweet_count; std::int32_t favorite_count; entities_t entities; bool favorited;
		bool retweeted; std::optional<bool> possibly_sensitive; std::string lang;
	};
	struct status_t {
		metadata_t metadata; std::string created_at; std::int64_t id; std::string id_str; std::string text;
		std::string source; bool truncated; std::optional<std::int64_t> in_reply_to_status_id;
		std::optional<std::string> in_reply_to_status_id_str; std::optional<std::int64_t> in_reply_to_user_id;
		std::optional<std::string> in_reply_to_user_id_str; std::optional<std::string> in_reply_to_screen_name;
		user_t user; std::int32_t retweet_count; std::int32_t favorite_count; entities_t entities; bool favorited;
		bool retweeted; std::optional<bool> possibly_sensitive; std::string lang;
		std::optional<status_base_t> retweeted_status;
	};
	struct search_metadata_t {
		double completed_in; std::int64_t max_id; std::string max_id_str; std::string next_results; std::string query;
		std::string refresh_url; std::int64_t count; std::int64_t since_id; std::string since_id_str;
	};
	struct twitter_t { std::vector<status_t> statuses; search_metadata_t search_metadata; };

	// citm
	struct event_t {
		std::optional<std::string> description; std::int64_t id; std::optional<std::string> logo; std::string name;
		std::vector<std::int64_t> subTopicIds; std::optional<std::string> subjectCode;
		std::optional<std::string> subtitle; std::vector<std::int64_t> topicIds;
	};
	struct price_t { std::int64_t amount; std::int64_t audienceSubCategoryId; std::int64_t seatCategoryId; };
	struct area_t { std::int64_t areaId; std::vector<std::int64_t> blockIds; };
	struct seat_category_t { std::vector<area_t> areas; std::int64_t seatCategoryId; };
	struct performance_t {
		std::int64_t eventId; std::int64_t id; std::optional<std::string> logo; std::optional<std::string> name;
		std::vector<price_t> prices; std::vector<seat_category_t> seatCategories;
		std::optional<std::string> seatMapImage; std::int64_t start; std::string venueCode;
	};
	using str_map = std::map<std::string, std::string>;
	struct citm_t {
		str_map areaNames; str_map audienceSubCategoryNames; str_map blockNames;
		std::map<std::string, event_t> events; std::vector<performance_t> performances; str_map seatCategoryNames;
		str_map subTopicNames; str_map subjectNames; str_map topicNames;
		std::map<std::string, std::vector<std::int64_t>> topicSubTopics; str_map venueNames;
	};

	// canada
	using point_t = std::array<double, 2>;
	struct properties_t { std::string name; };
	struct geometry_t { std::string type; std::vector<std::vector<point_t>> coordinates; };
	struct feature_t { std::string type; properties_t properties; geometry_t geometry; };
	struct canada_t { std::string type; std::vector<feature_t> features; };

	// cities: a top-level array; lat and lng are numbers in strings, kept as text
	struct city_t { std::string country; std::string name; std::string lat; std::string lng; };
	using cities_t = std::vector<city_t>;

	// apache_builds: the empty assignedLabels/overallLoad/unlabeledLoad objects are skipped
	struct job_t { std::string name; std::string url; std::string color; };
	struct view_t { std::string name; std::string url; };
	struct apache_t {
		std::string mode; std::string nodeDescription; std::string nodeName; std::int64_t numExecutors;
		std::string description; std::vector<job_t> jobs; view_t primaryView; bool quietingDown;
		std::int64_t slaveAgentPort; bool useCrumbs; bool useSecurity; std::vector<view_t> views;
	};

	// find_tweet: simdjson's find_tweet. find_tweet.json is twitter.json with exact integer ids; the text of
	// "statuses" entry 505874901689851904 (14th of 100) is looked up
	struct tweet_min_t { std::uint64_t id; std::string text; };
	struct find_doc_t { std::vector<tweet_min_t> statuses; };
	inline constexpr std::uint64_t find_tweet_id = 505874901689851904ULL;

	// amazon_cellphones: simdjson's benchmark. Each ndjson line is an array; per brand (index 1), sum
	// rating (5) * reviews (7) and reviews. The libraries are given the lines after the header line
	struct brand_t { double cumulative_rating; std::uint64_t reviews_count; };
	using amazon_t = std::map<std::string, brand_t, std::less<>>;
	inline void amazon_add( amazon_t &r, std::string_view brand, double rating, std::uint64_t reviews ) {
		auto const v = rating * static_cast<double>( reviews );
		if( auto it = r.find( brand ); it != r.end( ) ) {
			it->second.cumulative_rating += v;
			it->second.reviews_count += reviews;
		} else {
			r.emplace( std::string( brand ), brand_t{ v, reviews } );
		}
	}
	// Threaded versions sum per part and merge the parts in document order
	inline void amazon_merge( amazon_t &into, amazon_t const &part ) {
		for( auto const &[k, b] : part ) {
			if( auto it = into.find( k ); it != into.end( ) ) {
				it->second.cumulative_rating += b.cumulative_rating;
				it->second.reviews_count += b.reviews_count;
			} else {
				into.emplace( k, b );
			}
		}
	}
	// Calls f( line ) for each non-empty line
	template<typename F>
	void for_each_line( std::string_view s, F &&f ) {
		while( not s.empty( ) ) {
			auto const pos = s.find( '\n' );
			auto const line = s.substr( 0, pos );
			if( not line.empty( ) ) { f( line ); }
			if( pos == std::string_view::npos ) { break; }
			s.remove_prefix( pos + 1 );
		}
	}
	// Threads for the threaded versions: the CPUs this process may run on (main.cpp)
	unsigned thread_count( );
} // namespace nj

// Each library's part
#define NJ_DECL( lib )                                                         \
	bool lib##_parse( std::string_view, nj::twitter_t & );                      \
	bool lib##_parse( std::string_view, nj::citm_t & );                         \
	bool lib##_parse( std::string_view, nj::canada_t & );                       \
	bool lib##_parse( std::string_view, nj::cities_t & );                       \
	bool lib##_parse( std::string_view, nj::apache_t & );                       \
	bool lib##_write( nj::twitter_t const &, std::string & );                   \
	bool lib##_write( nj::citm_t const &, std::string & );                      \
	bool lib##_write( nj::canada_t const &, std::string & );                   \
	bool lib##_write( nj::cities_t const &, std::string & );                   \
	bool lib##_write( nj::apache_t const &, std::string & );
// find_tweet: true and the text in out when the id is found
#define NJ_FIND_DECL( lib ) bool lib##_find( std::string_view, std::uint64_t, std::string & );
// amazon_cellphones: lines after the header -> per-brand sums
#define NJ_AMAZON_DECL( lib ) bool lib##_amazon( std::string_view, nj::amazon_t & );
#include <string_view>

#![allow(non_snake_case)]
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;

#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct MetadataT {
    pub result_type: String,
    pub iso_language_code: String,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct UrlItemT {
    pub url: String,
    pub expanded_url: String,
    pub display_url: String,
    pub indices: Vec<i32>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct UrlsT {
    pub urls: Vec<UrlItemT>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct UserEntitiesT {
    pub url: Option<UrlsT>,
    pub description: UrlsT,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct UserT {
    pub id: i64,
    pub id_str: String,
    pub name: String,
    pub screen_name: String,
    pub location: String,
    pub description: String,
    pub url: Option<String>,
    pub entities: UserEntitiesT,
    #[serde(rename = "protected")]
    pub protected_: bool,
    pub followers_count: i32,
    pub friends_count: i32,
    pub listed_count: i32,
    pub created_at: String,
    pub favourites_count: i32,
    pub utc_offset: Option<i32>,
    pub time_zone: Option<String>,
    pub geo_enabled: bool,
    pub verified: bool,
    pub statuses_count: i32,
    pub lang: String,
    pub contributors_enabled: bool,
    pub is_translator: bool,
    pub is_translation_enabled: bool,
    pub profile_background_color: String,
    pub profile_background_image_url: String,
    pub profile_background_image_url_https: String,
    pub profile_background_tile: bool,
    pub profile_image_url: String,
    pub profile_image_url_https: String,
    pub profile_banner_url: Option<String>,
    pub profile_link_color: String,
    pub profile_sidebar_border_color: String,
    pub profile_sidebar_fill_color: String,
    pub profile_text_color: String,
    pub profile_use_background_image: bool,
    pub default_profile: bool,
    pub default_profile_image: bool,
    pub following: bool,
    pub follow_request_sent: bool,
    pub notifications: bool,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct HashtagT {
    pub text: String,
    pub indices: Vec<i32>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct UserMentionT {
    pub screen_name: String,
    pub name: String,
    pub id: i64,
    pub id_str: String,
    pub indices: Vec<i32>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct SizeT {
    pub w: i32,
    pub h: i32,
    pub resize: String,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct SizesT {
    pub medium: SizeT,
    pub small: SizeT,
    pub thumb: SizeT,
    pub large: SizeT,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct MediaT {
    pub id: i64,
    pub id_str: String,
    pub indices: Vec<i32>,
    pub media_url: String,
    pub media_url_https: String,
    pub url: String,
    pub display_url: String,
    pub expanded_url: String,
    pub r#type: String,
    pub sizes: SizesT,
    pub source_status_id: Option<i64>,
    pub source_status_id_str: Option<String>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct EntitiesT {
    pub hashtags: Vec<HashtagT>,
    pub urls: Vec<UrlItemT>,
    pub user_mentions: Vec<UserMentionT>,
    pub media: Option<Vec<MediaT>>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct StatusBaseT {
    pub metadata: MetadataT,
    pub created_at: String,
    pub id: i64,
    pub id_str: String,
    pub text: String,
    pub source: String,
    pub truncated: bool,
    pub in_reply_to_status_id: Option<i64>,
    pub in_reply_to_status_id_str: Option<String>,
    pub in_reply_to_user_id: Option<i64>,
    pub in_reply_to_user_id_str: Option<String>,
    pub in_reply_to_screen_name: Option<String>,
    pub user: UserT,
    pub retweet_count: i32,
    pub favorite_count: i32,
    pub entities: EntitiesT,
    pub favorited: bool,
    pub retweeted: bool,
    pub possibly_sensitive: Option<bool>,
    pub lang: String,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct StatusT {
    pub metadata: MetadataT,
    pub created_at: String,
    pub id: i64,
    pub id_str: String,
    pub text: String,
    pub source: String,
    pub truncated: bool,
    pub in_reply_to_status_id: Option<i64>,
    pub in_reply_to_status_id_str: Option<String>,
    pub in_reply_to_user_id: Option<i64>,
    pub in_reply_to_user_id_str: Option<String>,
    pub in_reply_to_screen_name: Option<String>,
    pub user: UserT,
    pub retweet_count: i32,
    pub favorite_count: i32,
    pub entities: EntitiesT,
    pub favorited: bool,
    pub retweeted: bool,
    pub possibly_sensitive: Option<bool>,
    pub lang: String,
    pub retweeted_status: Option<StatusBaseT>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct SearchMetadataT {
    pub completed_in: f64,
    pub max_id: i64,
    pub max_id_str: String,
    pub next_results: String,
    pub query: String,
    pub refresh_url: String,
    pub count: i64,
    pub since_id: i64,
    pub since_id_str: String,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct TwitterT {
    pub statuses: Vec<StatusT>,
    pub search_metadata: SearchMetadataT,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct EventT {
    pub description: Option<String>,
    pub id: i64,
    pub logo: Option<String>,
    pub name: String,
    pub subTopicIds: Vec<i64>,
    pub subjectCode: Option<String>,
    pub subtitle: Option<String>,
    pub topicIds: Vec<i64>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct PriceT {
    pub amount: i64,
    pub audienceSubCategoryId: i64,
    pub seatCategoryId: i64,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct AreaT {
    pub areaId: i64,
    pub blockIds: Vec<i64>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct SeatCategoryT {
    pub areas: Vec<AreaT>,
    pub seatCategoryId: i64,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct PerformanceT {
    pub eventId: i64,
    pub id: i64,
    pub logo: Option<String>,
    pub name: Option<String>,
    pub prices: Vec<PriceT>,
    pub seatCategories: Vec<SeatCategoryT>,
    pub seatMapImage: Option<String>,
    pub start: i64,
    pub venueCode: String,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct CitmT {
    pub areaNames: BTreeMap<String, String>,
    pub audienceSubCategoryNames: BTreeMap<String, String>,
    pub blockNames: BTreeMap<String, String>,
    pub events: BTreeMap<String, EventT>,
    pub performances: Vec<PerformanceT>,
    pub seatCategoryNames: BTreeMap<String, String>,
    pub subTopicNames: BTreeMap<String, String>,
    pub subjectNames: BTreeMap<String, String>,
    pub topicNames: BTreeMap<String, String>,
    pub topicSubTopics: BTreeMap<String, Vec<i64>>,
    pub venueNames: BTreeMap<String, String>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct PropertiesT {
    pub name: String,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct GeometryT {
    pub r#type: String,
    pub coordinates: Vec<Vec<[f64; 2]>>,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct FeatureT {
    pub r#type: String,
    pub properties: PropertiesT,
    pub geometry: GeometryT,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct CanadaT {
    pub r#type: String,
    pub features: Vec<FeatureT>,
}
// cities: a top-level array; lat and lng are numbers in strings, kept as text
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct CityT {
    pub country: String,
    pub name: String,
    pub lat: String,
    pub lng: String,
}
pub type CitiesT = Vec<CityT>;
// apache_builds: the empty assignedLabels/overallLoad/unlabeledLoad objects are skipped
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct JobT {
    pub name: String,
    pub url: String,
    pub color: String,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct ViewT {
    pub name: String,
    pub url: String,
}
#[derive(Serialize, Deserialize, Default, Debug, PartialEq)]
pub struct ApacheT {
    pub mode: String,
    pub nodeDescription: String,
    pub nodeName: String,
    pub numExecutors: i64,
    pub description: String,
    pub jobs: Vec<JobT>,
    pub primaryView: ViewT,
    pub quietingDown: bool,
    pub slaveAgentPort: i64,
    pub useCrumbs: bool,
    pub useSecurity: bool,
    pub views: Vec<ViewT>,
}
// find_tweet: find_tweet.json (twitter.json with exact integer ids), unknown members skipped
#[derive(Deserialize)]
pub struct TweetMinT {
    pub id: u64,
    pub text: String,
}
#[derive(Deserialize)]
pub struct FindDocT {
    pub statuses: Vec<TweetMinT>,
}
pub const FIND_TWEET_ID: u64 = 505874901689851904;

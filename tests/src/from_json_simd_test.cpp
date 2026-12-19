// Copyright (c) Darrell Wright
// Distributed under the Boost Software License, Version 1.0.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <daw/daw_ensure.h>
#include <daw/json/daw_from_json_simd.h>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>
#if defined( DAW_HAS_SIMD ) and defined( DAW_USE_EXCEPTIONS )
void check_impl( bool v, char const *expr, int line ) {
	if( !v ) {
		std::fprintf( stderr, "from_json_simd_test:%d: check failed: %s\n", line,
		              expr );
		std::fflush( stderr );
		std::abort( );
	}
}
#define check( ... ) \
	check_impl( static_cast<bool>( __VA_ARGS__ ), #__VA_ARGS__, __LINE__ )
struct scan_fb_point {
	int x;
	int y;
};
using scan_fb_variant_t = std::variant<int, std::string, scan_fb_point>;
struct scan_fb_switcher {
	constexpr std::size_t operator( )( int type ) const {
		return static_cast<std::size_t>( type );
	}
};
struct scan_fb_sized_vector {
	std::vector<int> operator( )( ) const {
		return { };
	}
	template<typename Iterator>
	std::vector<int> operator( )( Iterator first, Iterator last,
	                              std::size_t size ) const {
		auto result = std::vector<int>( first, last );
		check( result.size( ) == size );
		return result;
	}
};
// The tag is read from another member, so the class goes to the scalar parser
struct scan_fb_tagged {
	scan_fb_variant_t value;
	std::vector<int> values;
};
struct scan_fb_v1 {
	std::string file;
};
struct scan_fb_v2 {
	int n;
};
using scan_fb_config = std::variant<scan_fb_v1, scan_fb_v2>;
struct scan_fb_version_switcher {
	constexpr std::size_t operator( )( unsigned n ) const {
		return static_cast<std::size_t>( n - 1U );
	}
};
struct scan_fb_empty {};
struct scan_fb_any_string {
	std::string operator( )( std::string_view v ) const {
		return std::string( v );
	}
	std::string operator( )( ) const {
		return { };
	}
};
// Walked from the index, with the members above parsed by the scalar parser
struct scan_fb_holder {
	int id;
	scan_fb_tagged tagged;
	std::vector<scan_fb_config> configs;
	std::vector<scan_fb_empty> empty;
	std::string any;
};
struct scan_string_length {
	std::size_t operator( )( std::string_view v ) const {
		return v.size( );
	}
};
struct scan_nullable_point {
	int x;
	std::optional<int> y;
};
struct scan_ordered_point {
	int y;
};
struct scan_gapped_point {
	int a;
	int b;
	std::optional<int> c;
};
struct scan_exact_point {
	double x;
	double y;
};
struct scan_record {
	int id;
	std::optional<double> value;
	std::vector<std::tuple<double, double>> points;
};
using scan_variant_t = std::variant<int, std::string, bool, std::vector<int>>;
struct scan_variant_holder {
	scan_variant_t value;
	std::vector<scan_variant_t> values;
};
struct scan_kv_array {
	std::map<std::string, int> pairs;
};
struct scan_raw_holder {
	daw::json::json_value raw;
	int n;
};
struct scan_insitu_holder {
	std::string_view name;
	std::vector<std::string_view> tags;
};
#if defined( DAW_JSON_HAS_REFLECTION )
// No annotations, so these deduce to json_reflected_class as from_json does
struct scan_reflected_inner {
	int a;
	std::string b;
};
struct scan_reflected {
	int id;
	std::vector<scan_reflected_inner> items;
	std::optional<double> value;
};
#endif
inline std::vector<int> scan_construction_log;
template<int Tag>
struct scan_tracked_number {
	int operator( )( int value ) const {
		scan_construction_log.push_back( Tag );
		return value;
	}
};
class scan_constructed {
	int sum_;

public:
	scan_constructed( int first, int second )
	  : sum_( first * 10 + second ) {}
	int sum( ) const {
		return sum_;
	}
};
struct scan_builder {
	scan_constructed operator( )( int first, int second ) const {
		scan_construction_log.push_back( 3 );
		return scan_constructed( first, second );
	}
};
struct scan_pinned {
	int value;
	explicit scan_pinned( int v )
	  : value( v ) {}
	scan_pinned( scan_pinned const & ) = delete;
	scan_pinned( scan_pinned && ) = delete;
};
struct scan_pinned_outer {
	scan_pinned child;
	int tail;
};
struct scan_lifetime {
	inline static int live = 0;
	int value;
	explicit scan_lifetime( int v )
	  : value( v ) {
		++live;
	}
	scan_lifetime( scan_lifetime &&other ) noexcept
	  : value( other.value ) {
		++live;
	}
	scan_lifetime( scan_lifetime const & ) = delete;
	~scan_lifetime( ) {
		--live;
	}
};
struct scan_lifetime_converter {
	scan_lifetime operator( )( std::string_view value ) const {
		return scan_lifetime( value.empty( ) ? 0 : value.front( ) - '0' );
	}
};
struct scan_throwing_record {
	scan_lifetime first;
	scan_lifetime second;
};
struct scan_throwing_builder {
	scan_throwing_record operator( )( scan_lifetime first,
	                                  scan_lifetime second ) const {
		(void)first;
		(void)second;
		throw 42;
	}
};
struct scan_maps {
	std::map<std::string, int> by_name;
	std::map<std::int64_t, std::string> by_id;
};
struct scan_meters {
	int value;
};
struct scan_samples {
	std::vector<int> values;
};
struct scan_ids {
	std::map<std::uint64_t, int> ids;
};
struct scan_aliases {
	scan_meters meters;
	scan_samples samples;
	scan_ids ids;
};
static_assert( not std::is_aggregate_v<scan_constructed> );
static_assert( daw::json::is_pinned_type_v<scan_pinned_outer> );

namespace daw::json {
	template<>
	struct json_data_contract<scan_maps> {
		static constexpr char by_name[] = "by_name", by_id[] = "by_id";
		using type = json_member_list<
		  json_key_value<by_name, std::map<std::string, int>, int>,
		  json_key_value<by_id, std::map<std::int64_t, std::string>, std::string,
			               json_number_no_name<
		                   std::int64_t, options::number_opt(
		                                   options::LiteralAsStringOpt::Always )>>>;
	};
	template<>
	struct json_data_contract<scan_meters> {
		using type = json_type_alias<json_number_no_name<int>>;
	};
	template<>
	struct json_data_contract<scan_samples> {
		using type = json_type_alias<json_array_no_name<int>>;
	};
	template<>
	struct json_data_contract<scan_ids> {
		using type = json_type_alias<json_key_value_no_name<
		  std::map<std::uint64_t, int>, int,
		  json_number_no_name<std::uint64_t,
			                    options::number_opt(
		                        options::LiteralAsStringOpt::Always )>>>;
	};
	template<>
	struct json_data_contract<scan_aliases> {
		static constexpr char meters[] = "meters", samples[] = "samples",
		                      ids[] = "ids";
		using type = json_member_list<json_class<meters, scan_meters>,
		                              json_class<samples, scan_samples>,
		                              json_class<ids, scan_ids>>;
	};
	template<>
	struct json_data_contract<scan_ordered_point> {
		using type = json_tuple_member_list<json_tuple_member<1, int>>;
	};
	template<>
	struct json_data_contract<scan_constructed> {
		using constructor_t = scan_builder;
		static constexpr char first[] = "first", second[] = "second";
		using type = json_member_list<
		  json_number<first, int, number_opts_def, scan_tracked_number<1>>,
		  json_number<second, int, number_opts_def, scan_tracked_number<2>>>;
	};
	template<>
	struct json_data_contract<scan_pinned> {
		using force_aggregate_construction = void;
		static constexpr char value[] = "value";
		using type = json_member_list<json_number<value, int>>;
	};
	template<>
	struct json_data_contract<scan_pinned_outer> {
		using force_aggregate_construction = void;
		static constexpr char child[] = "child", tail[] = "tail";
		using type =
		  json_member_list<json_class<child, scan_pinned>, json_number<tail, int>>;
	};
	template<>
	struct json_data_contract<scan_throwing_record> {
		using constructor_t = scan_throwing_builder;
		static constexpr char first[] = "first", second[] = "second";
		using type = json_member_list<
		  json_custom<first, scan_lifetime, scan_lifetime_converter, use_default,
			            options::json_custom_opt(
		                options::JsonCustomTypes::Literal )>,
		  json_custom<second, scan_lifetime, scan_lifetime_converter, use_default,
			            options::json_custom_opt(
		                options::JsonCustomTypes::Literal )>>;
	};

	template<>
	struct json_data_contract<scan_nullable_point> {
		using type =
		  json_tuple_member_list<int, json_number_null_no_name<std::optional<int>>>;
		static auto to_json_data( scan_nullable_point const &v ) {
			return std::tie( v.x, v.y );
		}
	};
	template<>
	struct json_data_contract<scan_gapped_point> {
		// Positions 0, 3 and 5, with elements to skip between them
		using type = json_tuple_member_list<
		  int, json_tuple_member<3, int>,
		  json_tuple_member<5, json_number_null_no_name<std::optional<int>>>>;
	};
	template<>
	struct json_data_contract<scan_exact_point> {
		using exact_class_mapping = void;
		using type = json_tuple_member_list<double, double>;
		static auto to_json_data( scan_exact_point const &v ) {
			return std::tie( v.x, v.y );
		}
	};
	template<>
	struct json_data_contract<scan_record> {
		static constexpr char id[] = "id", value[] = "value", points[] = "points";
		using type =
		  json_member_list<json_number<id, int>,
			                 json_number_null<value, std::optional<double>>,
			                 json_array<points, std::tuple<double, double>>>;
		static auto to_json_data( scan_record const &v ) {
			return std::tie( v.id, v.value, v.points );
		}
	};
	template<>
	struct json_data_contract<scan_variant_holder> {
		static constexpr char value[] = "value", values[] = "values";
		using type = json_member_list<
		  json_variant<value, scan_variant_t>,
		  json_array<values, json_variant_no_name<scan_variant_t>>>;
	};
	template<>
	struct json_data_contract<scan_kv_array> {
		static constexpr char pairs[] = "pairs";
		using type =
		  json_member_list<json_key_value_array<pairs, std::map<std::string, int>>>;
	};
	template<>
	struct json_data_contract<scan_raw_holder> {
		static constexpr char raw[] = "raw", n[] = "n";
		using type = json_member_list<json_raw<raw>, json_number<n, int>>;
	};
	template<>
	struct json_data_contract<scan_insitu_holder> {
		static constexpr char name[] = "name", tags[] = "tags";
		using type =
		  json_member_list<json_string_insitu<name>,
			                 json_array<tags, json_string_insitu_no_name<>>>;
	};
	template<>
	struct json_data_contract<scan_fb_point> {
		static constexpr char x[] = "x", y[] = "y";
		using type = json_member_list<json_number<x, int>, json_number<y, int>>;
	};
	template<>
	struct json_data_contract<scan_fb_tagged> {
		static constexpr char value[] = "value", type_mem[] = "type",
		                      values[] = "values", size[] = "size";
		using type = json_member_list<
		  json_tagged_variant<value, scan_fb_variant_t, json_number<type_mem, int>,
			                    scan_fb_switcher>,
		  json_sized_array<values, int, json_number<size, std::size_t>,
			                 std::vector<int>, scan_fb_sized_vector>>;
	};
	template<>
	struct json_data_contract<scan_fb_v1> {
		static constexpr char file[] = "file";
		using type = json_member_list<json_string<file>>;
	};
	template<>
	struct json_data_contract<scan_fb_v2> {
		static constexpr char n[] = "n";
		using type = json_member_list<json_number<n, int>>;
	};
	template<>
	struct json_data_contract<scan_fb_config> {
		static constexpr char version[] = "version";
		using type = json_type_alias<json_intrusive_variant_no_name<
		  scan_fb_config, json_number<version, unsigned>,
		  scan_fb_version_switcher>>;
	};
	template<>
	struct json_data_contract<scan_fb_holder> {
		static constexpr char id[] = "id", tagged[] = "tagged",
		                      configs[] = "configs", empty[] = "empty",
		                      any[] = "any";
		using type = json_member_list<
		  json_number<id, int>, json_class<tagged, scan_fb_tagged>,
		  json_array<configs, scan_fb_config>, json_array<empty, scan_fb_empty>,
		  json_custom<any, std::string, scan_fb_any_string, scan_fb_any_string,
			            options::json_custom_opt( options::JsonCustomTypes::Any )>>;
	};
} // namespace daw::json
template<class T>
void reject( std::string const &text ) {
	bool caught = false;
	try {
		(void)daw::json::experimental::from_json_simd<T>( text );
	} catch( daw::json::json_exception const & ) { caught = true; }
	check( caught );
}
template<class T>
void reject_at( std::string const &text, std::size_t offset ) {
	bool caught = false;
	try {
		(void)daw::json::experimental::from_json_simd<T>( text );
	} catch( daw::json::json_exception const &je ) {
		caught = je.parse_location( ) == text.data( ) + offset;
	}
	check( caught );
}

/// With ExcludeSpecialEscapes::yes, raw strings reject control characters and
/// the escapes JSON does not have, as from_json does
void test_raw_string_escapes( ) {
	using raw_t = daw::json::json_string_raw_no_name<std::string>;
	using array_t = daw::json::json_array_no_name<raw_t>;
	namespace options = daw::json::options;
	auto const strict =
	  options::parse_flags<options::ExcludeSpecialEscapes::yes>;
	// The offset of the error when rejected, or -1
	auto const simd_error = [&]( std::string const &doc ) -> std::ptrdiff_t {
		try {
			(void)daw::json::experimental::from_json_simd<array_t>( doc, strict );
		} catch( daw::json::json_exception const &je ) {
			return je.parse_location( ) - doc.data( );
		}
		return -1;
	};
	auto const scalar_rejects = [&]( std::string const &doc ) {
		try {
			(void)daw::json::from_json<array_t>( doc, strict );
		} catch( daw::json::json_exception const & ) { return true; }
		return false;
	};
	for( auto const size : { 0U, 1U, 7U, 8U, 31U, 32U, 63U, 64U, 65U, 200U } ) {
		for( auto const &prefix :
		     { std::string( size, 'a' ),
		       std::string( size, 'a' ) + R"(\\)",
		       std::string( size, 'a' ) + R"(\n\"\u00e9)" } ) {
			// Every byte after a backslash
			for( int c = 0; c < 256; ++c ) {
				auto const valid =
				  c != 0 and
				  std::string_view( "\"\\/bfnrtu" ).find( static_cast<char>( c ) ) !=
				    std::string_view::npos;
				auto const contents = prefix + '\\' + static_cast<char>( c );
				for( std::string const suffix : { "", "z" } ) {
					auto const doc =
					  R"(["x",")" + contents + suffix + R"(" , "y"])";
					daw_ensure( scalar_rejects( doc ) == not valid );
					if( valid ) {
						auto const values =
						  daw::json::experimental::from_json_simd<array_t>( doc, strict );
						daw_ensure( values.size( ) == 3 );
						daw_ensure( values[1] == contents + suffix );
					} else {
						// At the backslash, or the control character after it
						auto const slash =
						  static_cast<std::ptrdiff_t>( 6 + prefix.size( ) );
						daw_ensure( simd_error( doc ) == ( c < 0x20 ? slash + 1 : slash ) );
					}
					// Without the option anything may be escaped
					daw_ensure(
					  daw::json::experimental::from_json_simd<array_t>( doc ).size( ) ==
					  3 );
					daw_ensure( daw::json::experimental::from_json_simd<array_t>(
					              doc,
					              options::parse_flags<options::CheckedParseMode::no> )
					              .size( ) == 3 );
				}
			}
		}
	}
	// A whole document, with nothing after the string
	daw_ensure( daw::json::experimental::from_json_simd<raw_t>(
	              R"("a\\q")", strict ) == R"(a\\q)" );
	bool rejected = false;
	try {
		(void)daw::json::experimental::from_json_simd<raw_t>( R"("a\q")", strict );
	} catch( daw::json::json_exception const & ) { rejected = true; }
	daw_ensure( rejected );
}

/// Integers parse as they do with from_json, whatever their size, type,
/// spelling, position in the document, and the whitespace after them
template<typename T>
void test_integers( ) {
	auto const same_as_scalar = []( std::string const &doc, bool valid ) {
		auto simd = std::vector<T>{ };
		auto scalar = std::vector<T>{ };
		bool simd_rejects = false;
		bool scalar_rejects = false;
		try {
			simd = daw::json::experimental::from_json_simd<std::vector<T>>( doc );
		} catch( daw::json::json_exception const & ) { simd_rejects = true; }
		try {
			scalar = daw::json::from_json<std::vector<T>>( doc );
		} catch( daw::json::json_exception const & ) { scalar_rejects = true; }
		daw_ensure( scalar_rejects == not valid );
		daw_ensure( simd_rejects == scalar_rejects );
		daw_ensure( simd == scalar );
	};
	auto const check_all = [&]( std::string const &number, bool valid ) {
		for( std::string const after : { "", " ", "\n\t ", "                    " } ) {
			// At the start of the document, fewer than 16 bytes come before its end
			same_as_scalar( "[" + number + after + "]", valid );
			same_as_scalar( "[" + number + after + ",7]", valid );
			same_as_scalar( "[1234567890123456,1," + number + after + "]", valid );
			same_as_scalar( "[1234567890123456,1," + number + after + ",7]", valid );
		}
	};
	std::string const digits = "98765432101234567890";
	for( std::size_t size = 1; size <= digits.size( ); ++size ) {
		auto const number = digits.substr( 0, size );
		auto const nines = std::string( size, '9' );
		auto const power = "1" + std::string( size - 1, '0' );
		for( auto const &value : { number, nines, power } ) {
			check_all( value, true );
			check_all( "-" + value, std::is_signed_v<T> );
			check_all( "--" + value, false );
			check_all( "+" + value, false );
			check_all( "0" + value, false );
			check_all( "-0" + value, false );
			check_all( value + "-", false );
			// The bytes next to the digits in ASCII, and others, in every place
			for( std::size_t n = 0; n < size; ++n ) {
				for( char const c : { '/', ';', '.', 'e', 'a', '\x7F', '\xB0' } ) {
					auto bad = value;
					bad[n] = c;
					check_all( bad, false );
				}
			}
		}
	}
	check_all( "0", true );
	check_all( "-0", std::is_signed_v<T> );
	check_all( "-", false );
}

/// A byte of a non-ASCII char is not whitespace, so it cannot end a value.
/// Neither can a 0x00 that is not at the end of the document
template<typename JsonMember>
void test_invalid_byte_after( std::string const &value ) {
	using array_t = daw::json::json_array_no_name<JsonMember>;
	auto const rejects = []( auto parse ) {
		try {
			parse( );
		} catch( daw::json::json_exception const & ) { return true; }
		return false;
	};
	for( int c = 0; c <= 0xFF; c = c == 0 ? 0x80 : c + 1 ) {
		auto const bad = value + static_cast<char>( c );
		for( std::string const &doc : { "[" + bad + "]",
		                                "[" + bad + " ]",
		                                "[" + bad + "," + value + "]",
		                                "[" + value + "," + bad + "]" } ) {
			daw_ensure( rejects( [&] {
				(void)daw::json::experimental::from_json_simd<array_t>( doc );
			} ) );
			daw_ensure(
			  rejects( [&] { (void)daw::json::from_json<array_t>( doc ); } ) );
		}
		if( c == 0 ) {
			// After the whole document it ends a zero terminated string
			continue;
		}
		daw_ensure( rejects( [&] {
			(void)daw::json::experimental::from_json_simd<JsonMember>( bad );
		} ) );
		daw_ensure(
		  rejects( [&] { (void)daw::json::from_json<JsonMember>( bad ); } ) );
	}
	daw_ensure( daw::json::experimental::from_json_simd<array_t>( "[" + value +
	                                                              " ]" )
	              .size( ) == 1 );
}

/// The contents of these are given away unparsed, but nothing may be attached
/// to the end of a number or literal, as with from_json
template<typename JsonMember>
void test_unparsed_end( ) {
	using array_t = daw::json::json_array_no_name<JsonMember>;
	auto const accepts = []( std::string const &doc ) {
		try {
			(void)daw::json::experimental::from_json_simd<array_t>( doc );
		} catch( daw::json::json_exception const & ) { return false; }
		return true;
	};
	auto const scalar_accepts = []( std::string const &doc ) {
		try {
			(void)daw::json::from_json<array_t>( doc );
		} catch( daw::json::json_exception const & ) { return false; }
		return true;
	};
	for( std::string const value :
	     { "0", "12", "-12", "1.5", "1.5e10", "1E-5", "true", "false", "null",
	       "\"a\"", "[1]", "{}" } ) {
		for( std::string const space : { "", " ", "\n\t" } ) {
			// JsonCustomTypes::Literal only takes numbers and literals
			bool const is_literal =
			  value[0] != '[' and value[0] != '{' and value[0] != '"';
			for( std::string const &doc :
			     { "[" + value + space + "]",
			       "[" + value + space + "," + value + "]" } ) {
				daw_ensure( accepts( doc ) == scalar_accepts( doc ) );
				daw_ensure( not is_literal or accepts( doc ) );
			}
			for( int c = 0; c <= 0xFF; ++c ) {
				auto const bad = value + space + static_cast<char>( c );
				for( std::string const &doc : { "[" + bad + "]",
				                                "[" + bad + " ]",
				                                "[" + bad + "7]",
				                                "[" + bad + "," + value + "]" } ) {
					daw_ensure( accepts( doc ) == scalar_accepts( doc ) );
				}
			}
		}
	}
	daw_ensure( not accepts( "[12x]" ) );
	daw_ensure( not accepts( "[12-3]" ) );
	daw_ensure( not accepts( "[12\xB0]" ) );
	daw_ensure( not accepts( std::string( "[12\0]", 5 ) ) );
}

template<daw::json::options::JsonCustomTypes CustomType>
using json_custom_text =
  daw::json::json_custom_no_name<std::string, scan_fb_any_string,
                                 scan_fb_any_string,
                                 daw::json::options::json_custom_opt( CustomType )>;

int main( ) {
	test_raw_string_escapes( );
	test_invalid_byte_after<daw::json::json_number_no_name<std::int64_t>>( "12" );
	test_invalid_byte_after<daw::json::json_number_no_name<unsigned>>( "12" );
	test_invalid_byte_after<daw::json::json_number_no_name<double>>( "1.5" );
	test_invalid_byte_after<daw::json::json_bool_no_name<>>( "true" );
	test_invalid_byte_after<
	  daw::json::json_number_null_no_name<std::optional<int>>>( "null" );
	test_invalid_byte_after<daw::json::json_checked_number_no_name<int>>( "12" );
	test_invalid_byte_after<
	  daw::json::json_variant_no_name<std::variant<int, std::string>>>( "12" );
	test_unparsed_end<daw::json::json_raw_no_name<>>( );
	test_unparsed_end<
	  json_custom_text<daw::json::options::JsonCustomTypes::Any>>( );
	test_unparsed_end<
	  json_custom_text<daw::json::options::JsonCustomTypes::Literal>>( );
	test_integers<std::int64_t>( );
	test_integers<std::uint64_t>( );
	test_integers<std::int32_t>( );
	test_integers<std::uint16_t>( );
	test_integers<std::int8_t>( );
	using daw::json::experimental::from_json_simd;
	check( from_json_simd<scan_ordered_point>( "[9,7]" ).y == 7 );
	// Members are parsed in mapping order, as scalar does; one found before
	// its turn is skipped and read when its turn comes.
	constexpr char constructed_doc[] =
	  R"({"second":2,"unknown":{"a":[1,2]},"first":1})";
	scan_construction_log.clear( );
	auto const constructed_scalar =
	  daw::json::from_json<scan_constructed>( constructed_doc );
	check( ( scan_construction_log == std::vector<int>{ 1, 2, 3 } ) );
	scan_construction_log.clear( );
	auto const constructed = from_json_simd<scan_constructed>( constructed_doc );
	check( constructed.sum( ) == constructed_scalar.sum( ) );
	check( ( scan_construction_log == std::vector<int>{ 1, 2, 3 } ) );
	auto const pinned =
	  from_json_simd<scan_pinned_outer>( R"({"tail":9,"child":{"value":7}})" );
	check( pinned.child.value == 7 and pinned.tail == 9 );
	auto const scalar_pinned = daw::json::from_json<scan_pinned_outer>(
	  R"({"tail":9,"child":{"value":7}})" );
	check( scalar_pinned.child.value == pinned.child.value );

	// Every constructed slot is destroyed when later grammar or result
	// construction throws.
	scan_lifetime::live = 0;
	reject<scan_throwing_record>( R"({"first":1 "second":2})" );
	check( scan_lifetime::live == 0 );
	bool constructor_threw = false;
	try {
		(void)from_json_simd<scan_throwing_record>( R"({"second":2,"first":1})" );
	} catch( int value ) { constructor_threw = value == 42; }
	check( constructor_threw and scan_lifetime::live == 0 );

	// A missing member or tuple element is reported at the opening of the
	// value it belongs to
	reject_at<std::vector<scan_record>>(
	  R"([{"id":1,"points":[]}, {"points":[]}])", 23 );
	reject_at<scan_record>( R"({"id":1,"points":[[1,2],[3]]})", 24 );

	// Index growth must not invalidate token ranges retained for parent scopes.
	std::string many = "[";
	for( int n = 0; n < 512; ++n ) {
		if( n != 0 ) {
			many += ',';
		}
		many += R"({"points":[[1,2],[3,4]],"id":)" + std::to_string( n ) + "}";
	}
	many += ']';
	auto const records = from_json_simd<std::vector<scan_record>>( many );
	check( records.size( ) == 512 );
	for( std::size_t n = 0; n < records.size( ); ++n ) {
		check( records[n].id == static_cast<int>( n ) and
		       std::get<1>( records[n].points[1] ) == 4 );
	}
	for( auto const length : { 0, 63, 64, 255, 256, 1023 } ) {
		auto const text = std::string( static_cast<std::size_t>( length ), 'a' );
		auto const document = std::string( "[\"" ) + text + "\\n\",\"\"]";
		auto const strings = from_json_simd<std::vector<std::string>>( document );
		check( strings.size( ) == 2 and strings[0] == text + "\n" and
		       strings[1].empty( ) );
	}
	auto const deep = std::string( R"({"id":3,"points":[],"unknown":)" ) +
	                  std::string( 512, '[' ) + "invalid" +
	                  std::string( 512, ']' ) + "}";
	check( from_json_simd<scan_record>( deep ).id == 3 );
	for( auto const &bad :
	     { R"({"id":1,"points":[],"unknown":[{]})",
	       R"({"id":1 "points":[]})",
	       R"({"id":1,"points":[[1,2] [3,4]]})",
	       R"({"id":1,"points":[],"unknown":"unterminated})" } ) {
		reject<scan_record>( bad );
	}
	// Skipped values only have their depth counted by default, the structure is
	// checked with options::StrictSkipChecks::yes
	for( auto const &bad : { R"({"unknown":{"a" 1},"id":2,"points":[]})",
	                         R"({"unknown":[1 2],"id":2,"points":[]})",
	                         R"({"unknown":[,1],"id":2,"points":[]})",
	                         R"({"unknown":{1:2},"id":2,"points":[]})" } ) {
		check( from_json_simd<scan_record>( bad ).id == 2 );
		bool strict_rejected = false;
		try {
			(void)from_json_simd<scan_record>(
			  bad,
			  daw::json::options::parse_flags<
			    daw::json::options::StrictSkipChecks::yes> );
		} catch( daw::json::json_exception const & ) { strict_rejected = true; }
		check( strict_rejected );
	}
	reject<scan_record>( R"({"unknown":[1,],"id":2 "points":[]})" );
	bool end_rejected = false;
	try {
		(void)from_json_simd<int>(
		  "1 2",
		  daw::json::options::parse_flags<
		    daw::json::options::MustVerifyEndOfDataIsValid::yes> );
	} catch( daw::json::json_exception const & ) { end_rejected = true; }
	check( end_rejected );
	check( from_json_simd<int>(
	         "1 2",
	         daw::json::options::parse_flags<
	           daw::json::options::MustVerifyEndOfDataIsValid::no> ) == 1 );
	check(
	  from_json_simd<scan_record>( R"({"points":[],"id":4})",
		                             daw::json::options::parse_flags<
	                                 daw::json::options::CheckedParseMode::no> )
	    .id == 4 );

	using custom =
	  daw::json::json_custom_no_name<std::size_t, scan_string_length>;
	check( from_json_simd<custom>( R"("timestamp")" ) == 9 );
	auto v = from_json_simd<scan_record>( R"({"points":[[1,2],[3,4]],"id":7})" );
	check( v.id == 7 && !v.value && v.points.size( ) == 2 &&
	       std::get<1>( v.points[1] ) == 4 );
	check( from_json_simd<scan_record>( R"({"id":1,"value":null,"points":[]})" )
	         .value == std::nullopt );
	reject<scan_record>( R"({"points":[]})" );
	reject<int>( "1.25" );
	reject<int>( "1e2" );
	reject<int>( "01" );
	reject<unsigned>( "01" );
	reject<int>( "-" );
	reject<unsigned>( "-1" );
	reject<bool>( "truex" );
	reject<double>( "1e" );
	reject<std::string>( "1" );
	reject<std::tuple<int, int>>( "[1]" );
	reject<scan_exact_point>( "[1,2,3]" );
	reject<scan_exact_point>( "[1]" );
	bool exact_rejected = false;
	try {
		(void)from_json_simd<scan_record>(
		  R"({"id":1,"points":[],"extra":0})",
		  daw::json::options::parse_flags<
		    daw::json::options::UseExactMappingsByDefault::yes> );
	} catch( daw::json::json_exception const & ) { exact_rejected = true; }
	check( exact_rejected );
	check( from_json_simd<scan_exact_point>( "[1,2]" ).y == 2 );
	check( from_json_simd<std::string>( R"("a\nb")" ) == "a\nb" );
	check( from_json_simd<std::vector<std::vector<int>>>(
	         "[[1,2],[],[3]]" )[2][0] == 3 );
	reject<std::vector<int>>( "[1 2]" );
	// By default, like simdjson's On-Demand, a skipped class or array only has
	// its depth counted.  options::StrictSkipChecks::yes checks its structure
	// too, nesting at most DAW_JSON_STRICT_SKIP_MAX_DEPTH deep.  Neither
	// recurses, so deep input cannot overflow the stack
	auto const strict =
	  daw::json::options::parse_flags<daw::json::options::StrictSkipChecks::yes>;
	auto const strict_rejects = [&]( std::string const &text ) {
		try {
			(void)from_json_simd<scan_record>( text, strict );
		} catch( daw::json::json_exception const & ) { return true; }
		return false;
	};
	auto const nested_skip = []( std::size_t depth, char const *inner ) {
		return R"({"id":4,"points":[],"o":)" + std::string( depth, '[' ) + inner +
		       std::string( depth, ']' ) + "}";
	};
	check( from_json_simd<scan_record>( nested_skip( 1'000'000, "" ) ).id == 4 );
	reject<scan_record>( R"({"id":4,"points":[],"o":)" +
	                     std::string( 1'000'000, '[' ) + "}" );
	check( from_json_simd<scan_record>(
	         nested_skip( DAW_JSON_STRICT_SKIP_MAX_DEPTH, "" ), strict )
	         .id == 4 );
	check(
	  strict_rejects( nested_skip( DAW_JSON_STRICT_SKIP_MAX_DEPTH + 1, "" ) ) );
	for( auto const &balanced :
	     { nested_skip( 3, "1 2" ),
	       std::string( R"({"id":4,"points":[],"o":[[[}]]})" ),
	       std::string( R"({"id":4,"points":[],"o":{"a":[1}}})" ),
	       std::string( R"({"id":4,"points":[],"o":{"a" 1}})" ) } ) {
		check( from_json_simd<scan_record>( balanced ).id == 4 );
		check( strict_rejects( balanced ) );
	}
	// Strict skips check the spelling of skipped numbers and literals too, as
	// the scalar checked skips do
	for( auto const &unspelled :
	     { R"({"id":4,"o":{"a":[tru,-,{"b":nul},],},"points":[]})",
	       R"({"id":4,"o":x,"points":[]})",
	       R"({"id":4,"o":tru,"points":[]})",
	       R"({"id":4,"points":[],"o":nul})",
	       R"({"id":4,"o":[falsey],"points":[]})",
	       R"({"id":4,"o":[truex],"points":[]})",
	       R"({"id":4,"o":[1.],"points":[]})",
	       R"({"id":4,"o":[.5],"points":[]})",
	       R"({"id":4,"o":[-],"points":[]})",
	       R"({"id":4,"o":[+],"points":[]})",
	       R"({"id":4,"o":[1e],"points":[]})",
	       R"({"id":4,"o":1e+,"points":[]})",
	       R"({"id":4,"o":1e-x,"points":[]})",
	       R"({"id":4,"o":[1x],"points":[]})",
	       R"({"id":4,"o":[0x1],"points":[]})",
	       R"({"id":4,"o":{"c":1.5.5},"points":[]})" } ) {
		check( from_json_simd<scan_record>( unspelled ).id == 4 );
		check( strict_rejects( unspelled ) );
	}
	// Like the scalar skips, a leading + and leading zeros are allowed in
	// skipped numbers, the number parsers check them
	for( auto const &spelled :
	     { R"({"id":4,"o":[1e+5,-0.5E-3,0,-0,true,false,null,"x"],"points":[]})",
	       R"({"id":4,"o":+1,"points":[]})",
	       R"({"id":4,"o":[01,-00.5e+1],"points":[]})",
	       R"({"id":4,"points":[],"o":007})",
	       R"({"id":4,"points":[],"o":true})" } ) {
		check( from_json_simd<scan_record>( spelled, strict ).id == 4 );
	}
	reject<std::vector<int>>( "[1,2" );
	for( auto padding : { 0, 55, 63, 64, 250, 255, 256, 511 } ) {
		std::string pad( static_cast<std::size_t>( padding ), 'x' );
		auto text =
		  std::string( R"({"unknown":{"s":")" ) + pad +
		  R"(\"[]","nested":[{},[]]},"points":[[1.5,2.5,],[3,4]],"value":2e2,"id":9,})";
		auto r = from_json_simd<scan_record>( text );
		check( r.id == 9 && r.value == 200 && r.points.size( ) == 2 );
	}
	// The explicit experiment gives skipped literals structural validation only.
	check( from_json_simd<scan_record>(
	         R"({"unknown":[invalid,1e],"id":2,"points":[]})" )
	         .id == 2 );
	auto t = from_json_simd<scan_nullable_point>( "[1]" );
	check( !t.y );
	check( std::get<0>( from_json_simd<std::tuple<int, int>>( "[1,2,3]" ) ) ==
	       1 );

	// Tuple members with positions are read in order, skipping the elements
	// between them, the same as the scalar parser
#if not defined( DAW_JSON_BUGFIX_MSVC_EVAL_ORDER_002 )
	static_assert(
	  daw::json::json_details::simd_parse::forward_supported<
	    daw::json::json_details::json_deduced_type<scan_gapped_point>>( ) );
	static_assert(
	  daw::json::json_details::simd_parse::forward_supported<
	    daw::json::json_details::json_deduced_type<scan_ordered_point>>( ) );
#endif
	for( std::string_view const doc : { R"([1,[2,[]],{"x":3},4])",
	                                    "[1,2,3,4,5,6]",
	                                    "[1,2,3,4,5,6,7,[8]]",
	                                    "[1,2,3,4,]",
	                                    "[1,2,3,4,5,null]" } ) {
		auto const simd = from_json_simd<scan_gapped_point>( doc );
		auto const scalar = daw::json::from_json<scan_gapped_point>( doc );
		check( simd.a == scalar.a and simd.b == scalar.b and simd.c == scalar.c );
	}
	check( from_json_simd<scan_gapped_point>( "[1,2,3,4]" ).b == 4 );
	check( not from_json_simd<scan_gapped_point>( "[1,2,3,4]" ).c );
	check( from_json_simd<scan_gapped_point>( "[1,2,3,4,5,6]" ).c == 6 );
#if not defined( DAW_JSON_BUGFIX_MSVC_EVAL_ORDER_002 )
	reject_at<scan_gapped_point>( "[1,2]", 0 );
	reject_at<std::vector<scan_gapped_point>>( "[[1,2,3,4],[1,2,3]]", 11 );
#endif
	reject<scan_gapped_point>( "[1,2,3 4]" );
	reject<scan_ordered_point>( "[9]" );
	reject<scan_ordered_point>( "[]" );

	// json_key_value members are read from the index rather than falling back
	static_assert( daw::json::json_details::simd_parse::forward_supported<
	               daw::json::json_details::json_deduced_type<scan_maps>>( ) );
	for( std::string const maps_doc :
	     { R"({"by_name":{"a":1,"b\"c":2,"a":3},"by_id":{"7":"x","-3":"y\n"}})",
	       R"({"by_name":{},"by_id":{}})",
	       R"({"by_id":{"1":"z",},"by_name":{"q":4}})" } ) {
		auto const maps = from_json_simd<scan_maps>( maps_doc );
		auto const scalar_maps = daw::json::from_json<scan_maps>( maps_doc );
		check( maps.by_name == scalar_maps.by_name );
		check( maps.by_id == scalar_maps.by_id );
	}
	check(
	  from_json_simd<scan_maps>( R"({"by_name":{"b\"c":2},"by_id":{"-3":"y"}})" )
	    .by_name.at( "b\"c" ) == 2 );
	check( from_json_simd<scan_maps>( R"({"by_name":{},"by_id":{"-3":"y"}})" )
	         .by_id.at( -3 ) == "y" );
	reject<scan_maps>( R"({"by_name":{"a" 1},"by_id":{}})" );
	reject<scan_maps>( R"({"by_name":{"a":1 "b":2},"by_id":{}})" );
	reject<scan_maps>( R"({"by_name":{1:1},"by_id":{}})" );
	reject<scan_maps>( R"({"by_name":{},"by_id":{"x":"y"}})" );
	reject<scan_maps>( R"({"by_name":[],"by_id":{}})" );

	// A json_type_alias goes forward when the member it aliases does
	{
		namespace sp = daw::json::json_details::simd_parse;
		using daw::json::json_details::json_deduced_type;
		static_assert( sp::forward_supported<json_deduced_type<scan_meters>>( ) );
		static_assert( sp::forward_supported<json_deduced_type<scan_samples>>( ) );
		static_assert( sp::forward_supported<json_deduced_type<scan_ids>>( ) );
		static_assert( sp::forward_supported<json_deduced_type<scan_aliases>>( ) );
	}
	check( from_json_simd<scan_meters>( "42" ).value == 42 );
	check( ( from_json_simd<scan_samples>( "[3,1,2]" ).values ==
	         std::vector<int>{ 3, 1, 2 } ) );
	check( from_json_simd<scan_ids>( R"({"18446744073709551615":1,"0":2})" )
	         .ids.at( 18446744073709551615ULL ) == 1 );
	for( std::string const aliases_doc :
	     { R"({"meters":5,"samples":[1,2],"ids":{"9":3,"4":5}})",
	       R"({"ids":{},"samples":[],"meters":-1})" } ) {
		auto const aliases = from_json_simd<scan_aliases>( aliases_doc );
		auto const scalar_aliases =
		  daw::json::from_json<scan_aliases>( aliases_doc );
		check( aliases.meters.value == scalar_aliases.meters.value );
		check( aliases.samples.values == scalar_aliases.samples.values );
		check( aliases.ids.ids == scalar_aliases.ids.ids );
	}
	reject<scan_meters>( R"("42")" );
	reject<scan_samples>( R"({"values":[1]})" );
	reject<scan_ids>( R"({"x":1})" );

	// Preserve daw::string_view's runtime zero-termination information when
	// selecting the SIMD parse policy.
	std::string const zero_terminated_numbers = "[10,20,30]";
	auto const zero_terminated_view = daw::string_view( zero_terminated_numbers );
	check( zero_terminated_view.is_zero_terminated( ) ==
	       daw::ZeroTerminated::Yes );
	check( from_json_simd<std::vector<int>>( zero_terminated_view )[2] == 30 );

	// A root number can end exactly at a non-terminated view's bound and must
	// continue to use the bounded number parser.
	char const bounded_number[] = { '4', '2' };
	check( from_json_simd<int>( daw::string_view( bounded_number, 2 ) ) == 42 );

	namespace sp = daw::json::json_details::simd_parse;
	using daw::json::json_details::json_deduced_type;

	// A json_variant picks its alternative from the first byte of the value
	static_assert(
	  sp::forward_supported<json_deduced_type<scan_variant_holder>>( ) );
	for( std::string const variant_doc :
	     { R"({"value":5,"values":["a\"b",true,[1,2],-3,[]]})",
	       R"({"values":[],"value":"x"})",
	       R"({"value":[7,],"values":[false,]})" } ) {
		auto const simd = from_json_simd<scan_variant_holder>( variant_doc );
		auto const scalar =
		  daw::json::from_json<scan_variant_holder>( variant_doc );
		check( simd.value == scalar.value );
		check( simd.values == scalar.values );
	}
	check( std::get<std::string>( from_json_simd<scan_variant_holder>(
	                                R"({"value":"a\nb","values":[]})" )
	                                .value ) == "a\nb" );
	reject<scan_variant_holder>( R"({"value":{},"values":[]})" );
	reject<scan_variant_holder>( R"({"value":null,"values":[]})" );
	reject<scan_variant_holder>( R"({"value":1,"values":[1 2]})" );

	// The elements of a json_key_value_array are key and value classes
	static_assert( sp::forward_supported<json_deduced_type<scan_kv_array>>( ) );
	for( std::string const kv_doc :
	     { R"({"pairs":[{"key":"a","value":1},{"value":2,"key":"b\"c"}]})",
	       R"({"pairs":[]})",
	       R"({"pairs":[{"key":"a","extra":[1],"value":1,},]})" } ) {
		check( from_json_simd<scan_kv_array>( kv_doc ).pairs ==
		       daw::json::from_json<scan_kv_array>( kv_doc ).pairs );
	}
	check(
	  from_json_simd<scan_kv_array>( R"({"pairs":[{"value":2,"key":"b\"c"}]})" )
	    .pairs.at( "b\"c" ) == 2 );
	reject<scan_kv_array>( R"({"pairs":[{"key":"a"}]})" );
	reject<scan_kv_array>( R"({"pairs":[{"key":"a","value":1} {}]})" );
	reject<scan_kv_array>( R"({"pairs":{"key":"a","value":1}})" );

	// A json_raw member is parsed, so it is given and checked as from_json
	// does
	static_assert( sp::forward_supported<json_deduced_type<scan_raw_holder>>( ) );
	for( auto const &[raw_doc, raw_text] :
	     { std::pair<std::string, std::string_view>{
	         R"({"raw": {"a":[1,{}]} , "n":1})", R"({"a":[1,{}]})" },
	       { R"({"n":2,"raw":12 })", "12" },
	       { R"({"raw":"x\"y"	,"n":3})", R"("x\"y")" },
	       { R"({"n":4,"raw":[true, null]})", "[true, null]" } } ) {
		auto const simd = from_json_simd<scan_raw_holder>( raw_doc );
		auto const scalar = daw::json::from_json<scan_raw_holder>( raw_doc );
		check( simd.raw.get_raw_json_document( ) == raw_text );
		check( simd.raw.get_raw_json_document( ) ==
		       scalar.raw.get_raw_json_document( ) );
		check( simd.raw.get_string_view( ) == scalar.raw.get_string_view( ) );
		check( simd.n == scalar.n );
	}
	// Unlike a skipped member, the value is checked without StrictSkipChecks
	reject<scan_raw_holder>( R"({"raw":[1,{]},"n":1})" );
	reject<scan_raw_holder>( R"({"raw":[tru],"n":1})" );
	reject<scan_raw_holder>( R"({"raw":{"a" 1},"n":1})" );

	// In-situ strings are decoded into the writable document
	using daw::json::experimental::from_json_simd_insitu;
	static_assert(
	  sp::forward_supported<json_deduced_type<scan_insitu_holder>>( ) );
	{
		std::string insitu_doc =
		  R"({"tags":["plain","a\tb","\u00e9\"",""],"name":"x\\y\n"})";
		std::string scalar_doc = insitu_doc;
		auto const simd = from_json_simd_insitu<scan_insitu_holder>( insitu_doc );
		auto const scalar =
		  daw::json::from_json_insitu<scan_insitu_holder>( scalar_doc );
		check( simd.name == "x\\y\n" and simd.name == scalar.name );
		check( simd.tags == scalar.tags );
		// \u00e9 decodes to UTF-8; spell the bytes out, as MSVC encodes a "\u00e9"
		// literal in the execution charset unless /utf-8 is given
		check( ( simd.tags == std::vector<std::string_view>{
		                        "plain", "a\tb", "\xC3\xA9\"", "" } ) );
		// The results borrow from the document
		check( simd.name.data( ) >= insitu_doc.data( ) and
		       simd.name.data( ) < insitu_doc.data( ) + insitu_doc.size( ) );
		std::string unterminated = R"({"name":"q","tags":["r"]})";
		auto view = daw::span<char>( unterminated.data( ), unterminated.size( ) );
		auto const from_span = from_json_simd_insitu<scan_insitu_holder>( view );
		check( from_span.name == "q" and from_span.tags.at( 0 ) == "r" );
		bool caught = false;
		try {
			std::string bad = R"({"name":"q","tags":["r" "s"]})";
			(void)from_json_simd_insitu<scan_insitu_holder>( bad );
		} catch( daw::json::json_exception const & ) { caught = true; }
		check( caught );
	}

	// Values that are not walked from the index are given to the scalar parser
	// within their bounds, while the values around them are walked
	static_assert( sp::forward_supported<json_deduced_type<scan_fb_holder>>( ) );
	static_assert(
	  not sp::forward_supported<json_deduced_type<scan_fb_tagged>>( ) );
	static_assert( not sp::forward_supported<
	               sp::aliased_member_t<json_deduced_type<scan_fb_config>>>( ) );
	static_assert(
	  not sp::forward_supported<json_deduced_type<scan_fb_empty>>( ) );
	for(
	  std::string const fb_doc :
	  { R"({"id":1,"tagged":{"type":2,"value":{"x":3,"y":4},"size":2,"values":[5,6]},)"
		  R"("configs":[{"version":1,"file":"a"},{"n":7,"version":2}],)"
		  R"("empty":[{},{ }],"any":{"a":[1,{"b":2}]}})",
		  R"({"any" : [1, "]"] ,"empty":[],"configs":[],"id":2,)"
		  R"("tagged":{"value":"s","values":[],"size":0,"type":1}})",
		  R"({"id":3,"tagged":{"values":[8],"value":9,"type":0,"size":1},)"
		  R"("configs":[{"file":"b\"c","version":1}],"empty":[{}],"any":"q"})" } ) {
		auto const simd = from_json_simd<scan_fb_holder>( fb_doc );
		auto const scalar = daw::json::from_json<scan_fb_holder>( fb_doc );
		check( simd.id == scalar.id and simd.any == scalar.any );
		check( simd.empty.size( ) == scalar.empty.size( ) );
		check( simd.tagged.values == scalar.tagged.values );
		check( simd.tagged.value.index( ) == scalar.tagged.value.index( ) );
		if( auto const *p = std::get_if<scan_fb_point>( &simd.tagged.value ) ) {
			auto const &q = std::get<scan_fb_point>( scalar.tagged.value );
			check( p->x == q.x and p->y == q.y );
		} else if( auto const *str =
		             std::get_if<std::string>( &simd.tagged.value ) ) {
			check( *str == std::get<std::string>( scalar.tagged.value ) );
		} else {
			check( std::get<int>( simd.tagged.value ) ==
			       std::get<int>( scalar.tagged.value ) );
		}
		check( simd.configs.size( ) == scalar.configs.size( ) );
		for( std::size_t n = 0; n < simd.configs.size( ); ++n ) {
			check( simd.configs[n].index( ) == scalar.configs[n].index( ) );
			if( simd.configs[n].index( ) == 0 ) {
				check( std::get<0>( simd.configs[n] ).file ==
				       std::get<0>( scalar.configs[n] ).file );
			} else {
				check( std::get<1>( simd.configs[n] ).n ==
				       std::get<1>( scalar.configs[n] ).n );
			}
		}
	}
	check( from_json_simd<scan_fb_holder>(
	         R"({"id":1,"tagged":{"type":0,"value":1,"size":0,"values":[]},)"
	         R"("configs":[],"empty":[],"any":{"a":[1,2]}})" )
	         .any == R"({"a":[1,2]})" );
	// The scalar parser reports errors inside its bounds
	reject<scan_fb_holder>(
	  R"({"id":1,"tagged":{"type":0,"value":"x","size":0,"values":[]},)"
	  R"("configs":[],"empty":[],"any":1})" );
	reject<scan_fb_holder>(
	  R"({"id":1,"tagged":{"type":0,"value":1,"size":0,"values":[]},)"
	  R"("configs":[{"version":1,"file":2}],"empty":[],"any":1})" );
	reject<scan_fb_holder>(
	  R"({"id":1,"tagged":{"type":0,"value":1,"size":0,"values":[]},)"
	  R"("configs":[],"empty":[],"any":[1,})" );

#if defined( DAW_JSON_HAS_REFLECTION )
	// Reflected classes go forward with the member links from_json uses
	static_assert( json_deduced_type<scan_reflected>::expected_type ==
	               daw::json::JsonParseTypes::ReflectedClass );
	static_assert( sp::forward_supported<json_deduced_type<scan_reflected>>( ) );
	for( std::string const reflected_doc :
	     { R"({"items":[{"b":"q","a":1},{"a":2,"b":"r\"s"}],"id":9,"value":1.5})",
	       R"({"id":1,"items":[]})" } ) {
		auto const simd = from_json_simd<scan_reflected>( reflected_doc );
		auto const scalar = daw::json::from_json<scan_reflected>( reflected_doc );
		check( simd.id == scalar.id and simd.value == scalar.value );
		check( simd.items.size( ) == scalar.items.size( ) );
		for( std::size_t n = 0; n < simd.items.size( ); ++n ) {
			check( simd.items[n].a == scalar.items[n].a and
			       simd.items[n].b == scalar.items[n].b );
		}
	}
	reject<scan_reflected>( R"({"items":[{"b":"q"}],"id":9})" );
	reject<scan_reflected>( R"({"items":[],"id":"9"})" );
#endif
}

#else
int main( ) {}
#endif

// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include "defines.h"

#include <daw/json/daw_json_iterator.h>
#include <daw/json/daw_json_link.h>
#include <daw/json/daw_json_simd_iterator.h>

#include <daw/daw_ensure.h>

#if defined( DAW_HAS_SIMD )

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#if __has_include( <stdfloat>)
#include <stdfloat>
#endif

struct simd_iterator_child {
	int value;
};

struct simd_iterator_class_value {
	int id;
	std::string text;
	bool enabled;
	simd_iterator_child child;
};

struct simd_iterator_empty_class {};

struct simd_iterator_container_value {
	std::vector<int> values;
	std::optional<std::string> note;
};

struct simd_iterator_nested_value {
	std::vector<std::vector<int>> grid;
	int after;
};

struct simd_iterator_real_value {
	double value;
};

struct simd_iterator_leading_numbers {
	int id;
	unsigned count;
	double ratio;
	std::string_view name;
	int after;
};

struct simd_iterator_point {
	double x;
	double y;
	double z;
};

struct simd_iterator_raw_value {
	daw::json::json_value value;
	int after;
};

namespace daw::json {
	template<>
	struct json_data_contract<simd_iterator_raw_value> {
		static constexpr char const value[] = "value";
		static constexpr char const after[] = "after";
		using type = json_member_list<json_raw<value>, json_number<after, int>>;
	};

	template<>
	struct json_data_contract<simd_iterator_child> {
		static constexpr char const value[] = "value";
		using type = json_member_list<json_number<value, int>>;
	};

	template<>
	struct json_data_contract<simd_iterator_class_value> {
		static constexpr char const id[] = "id";
		static constexpr char const text[] = "text";
		static constexpr char const enabled[] = "enabled";
		static constexpr char const child[] = "child";
		using type =
		  json_member_list<json_number<id, int>, json_string<text, std::string>,
			                 json_bool<enabled, bool>,
			                 json_class<child, simd_iterator_child>>;
	};

	template<>
	struct json_data_contract<simd_iterator_empty_class> {
		using type = json_member_list<>;
	};

	template<>
	struct json_data_contract<simd_iterator_container_value> {
		static constexpr char const values[] = "values";
		static constexpr char const note[] = "note";
		using type =
		  json_member_list<json_array<values, int, std::vector<int>>,
			                 json_string_null<note, std::optional<std::string>>>;
	};

	template<>
	struct json_data_contract<simd_iterator_nested_value> {
		static constexpr char const grid[] = "grid";
		static constexpr char const after[] = "after";
		using type = json_member_list<
		  json_array<grid, std::vector<int>, std::vector<std::vector<int>>>,
		  json_number<after, int>>;
	};

	template<>
	struct json_data_contract<simd_iterator_real_value> {
		static constexpr char const value[] = "value";
		using type = json_member_list<json_number<value, double>>;
	};

	template<>
	struct json_data_contract<simd_iterator_leading_numbers> {
		static constexpr char const id[] = "id";
		static constexpr char const count[] = "count";
		static constexpr char const ratio[] = "ratio";
		static constexpr char const name[] = "name";
		static constexpr char const after[] = "after";
		using type = json_member_list<
		  json_number<id, int>, json_number<count, unsigned>,
		  json_number<ratio, double>, json_string_raw<name, std::string_view>,
		  json_number<after, int>>;
	};

	template<>
	struct json_data_contract<simd_iterator_point> {
		static constexpr char const x[] = "x";
		static constexpr char const y[] = "y";
		static constexpr char const z[] = "z";
		using type =
		  json_member_list<json_number<x, double>, json_number<y, double>,
			                 json_number<z, double>>;
	};
} // namespace daw::json

namespace {
	using block = daw::json::json_details::simd_details::simd_json_block<
	  daw::json::JsonBaseParseTypes::Number, char>;
	using bool_block = daw::json::json_details::simd_details::simd_json_block<
	  daw::json::JsonBaseParseTypes::Bool, char>;
	using string_block = daw::json::json_details::simd_details::simd_json_block<
	  daw::json::JsonBaseParseTypes::String, char>;

	DAW_MAKE_REQ_TRAIT( has_number_start, std::declval<T>( ).number_start );
	DAW_MAKE_REQ_TRAIT( has_boolean_start, std::declval<T>( ).boolean_start );
	DAW_MAKE_REQ_TRAIT( has_string_start, std::declval<T>( ).string_start );
	DAW_MAKE_REQ_TRAIT( has_string_end, std::declval<T>( ).string_end );
	DAW_MAKE_REQ_TRAIT( has_escape_characters,
	                    std::declval<T>( ).escape_characters );
	DAW_MAKE_REQ_TRAIT( has_boolean_values, std::declval<T>( ).boolean_values );

	using iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_number_no_name<double>>;
	using signed_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_number_no_name<std::int64_t>>;
	using unsigned_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_number_no_name<std::uint64_t>>;
	using unchecked_signed_iterator =
	  daw::json::experimental::json_simd_block_iterator<
	    daw::json::json_number_no_name<std::int64_t>, char,
	    daw::json::options::CheckedParseMode::no,
	    daw::json::options::ExecModeTypes::compile_time>;
	using bool_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_bool_no_name<bool>>;
	using string_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_string_no_name<std::string>>;
	using unchecked_string_iterator =
	  daw::json::experimental::json_simd_block_iterator<
	    daw::json::json_string_no_name<std::string>, char,
	    daw::json::options::CheckedParseMode::no,
	    daw::json::options::ExecModeTypes::compile_time>;
	using raw_string_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_string_raw_no_name<std::string_view>>;
	using class_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_class_no_name<simd_iterator_class_value>>;
	using unchecked_class_iterator =
	  daw::json::experimental::json_simd_block_iterator<
	    daw::json::json_class_no_name<simd_iterator_class_value>, char,
	    daw::json::options::CheckedParseMode::no,
	    daw::json::options::ExecModeTypes::compile_time>;
	using empty_class_iterator =
	  daw::json::experimental::json_simd_block_iterator<
	    daw::json::json_class_no_name<simd_iterator_empty_class>>;
	using container_class_iterator =
	  daw::json::experimental::json_simd_block_iterator<
	    daw::json::json_class_no_name<simd_iterator_container_value>>;
	using nested_class_iterator =
	  daw::json::experimental::json_simd_block_iterator<
	    daw::json::json_class_no_name<simd_iterator_nested_value>>;
	using unchecked_nested_class_iterator =
	  daw::json::experimental::json_simd_block_iterator<
	    daw::json::json_class_no_name<simd_iterator_nested_value>, char,
	    daw::json::options::CheckedParseMode::no,
	    daw::json::options::ExecModeTypes::compile_time>;
	using real_class_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_class_no_name<simd_iterator_real_value>>;
	using point_iterator = daw::json::experimental::json_simd_block_iterator<
	  daw::json::json_class_no_name<simd_iterator_point>>;
	using strict_point_iterator =
	  daw::json::experimental::json_simd_block_iterator<
	    daw::json::json_class_no_name<simd_iterator_point>, char,
	    daw::json::options::StrictSkipChecks::yes>;
	using scalar_point_iterator = daw::json::json_array_iterator<
	  daw::json::json_class_no_name<simd_iterator_point>>;

	struct parsed_number {
		double value;
	};

	struct parsed_number_constructor {
		[[nodiscard]] constexpr parsed_number operator( )( double value ) const {
			return { value };
		}
	};

	using constructed_number =
	  daw::json::json_number_no_name<double, daw::json::number_opts_def,
		                               parsed_number_constructor>;
	using constructed_iterator =
	  daw::json::experimental::json_simd_block_iterator<constructed_number>;

	struct parsed_bool {
		bool value;
	};

	struct parsed_bool_constructor {
		[[nodiscard]] constexpr parsed_bool operator( )( bool value ) const {
			return { value };
		}
	};

	using constructed_bool =
	  daw::json::json_bool_no_name<bool, daw::json::bool_opts_def,
		                             parsed_bool_constructor>;
	using constructed_bool_iterator =
	  daw::json::experimental::json_simd_block_iterator<constructed_bool>;

	[[nodiscard]] constexpr std::size_t
	padding_to_last_lane( std::size_t prefix_size,
	                      std::size_t block_size ) noexcept {
		return ( block_size - 1U - prefix_size % block_size + block_size ) %
		       block_size;
	}

	[[nodiscard]] DAW_SIMD_CONSTEXPR bool test_constexpr_number_iterator( ) {
		auto empty = iterator{ };
		if( empty or empty.begin( ) != empty.end( ) ) {
			return false;
		}

		auto values = iterator( "[1.25, -2.5e1, 3]" );
		auto first = values.begin( );
		auto copy = first;
		if( not first or first != copy or *first != 1.25 ) {
			return false;
		}
		first++;
		if( *first != -25.0 ) {
			return false;
		}
		++first;
		if( *first != 3.0 ) {
			return false;
		}
		++first;
		return first == values.end( );
	}

	[[nodiscard]] DAW_SIMD_CONSTEXPR bool test_constexpr_integer_iterators( ) {
		auto signed_values = signed_iterator( "[-42, 0, 123456]" );
		if( *signed_values != -42 ) {
			return false;
		}
		++signed_values;
		if( *signed_values != 0 ) {
			return false;
		}
		++signed_values;
		if( *signed_values != 123456 ) {
			return false;
		}
		++signed_values;
		if( signed_values != signed_values.end( ) ) {
			return false;
		}

		auto unsigned_values = unsigned_iterator( "[0, 42, 123456]" );
		if( *unsigned_values != 0 ) {
			return false;
		}
		++unsigned_values;
		if( *unsigned_values != 42 ) {
			return false;
		}
		++unsigned_values;
		if( *unsigned_values != 123456 ) {
			return false;
		}
		++unsigned_values;
		return unsigned_values == unsigned_values.end( );
	}

	[[nodiscard]] DAW_SIMD_CONSTEXPR bool test_constexpr_bool_iterator( ) {
		auto values = bool_iterator( "[true, false, true, false]" );
		if( not *values ) {
			return false;
		}
		values++;
		if( *values ) {
			return false;
		}
		++values;
		if( not *values ) {
			return false;
		}
		++values;
		if( *values ) {
			return false;
		}
		++values;
		return values == values.end( );
	}

	[[nodiscard]] DAW_CPP20_CX_ALLOC bool test_constexpr_string_iterator( ) {
		auto values = string_iterator( R"json(["alpha", "beta"])json" );
		if( *values != "alpha" ) {
			return false;
		}
		values++;
		if( *values != "beta" ) {
			return false;
		}
		++values;
		if( values != values.end( ) ) {
			return false;
		}

		auto unchecked_values =
		  unchecked_string_iterator( R"json(["alpha", "beta"])json" );
		if( *unchecked_values != "alpha" ) {
			return false;
		}
		++unchecked_values;
		if( *unchecked_values != "beta" ) {
			return false;
		}
		++unchecked_values;
		return unchecked_values == unchecked_values.end( );
	}

	[[nodiscard]] DAW_SIMD_CONSTEXPR bool test_constexpr_raw_string_iterator( ) {
		auto values =
		  raw_string_iterator( R"json(["plain", "escaped \" quote"])json" );
		if( *values != "plain" ) {
			return false;
		}
		++values;
		if( *values != R"json(escaped \" quote)json" ) {
			return false;
		}
		++values;
		if( values != values.end( ) ) {
			return false;
		}

		auto nested = raw_string_iterator(
		  R"json({"payload":{"values":["alpha","beta"]}})json", "payload.values" );
		if( *nested != "alpha" ) {
			return false;
		}
		++nested;
		if( *nested != "beta" ) {
			return false;
		}
		++nested;
		return nested == nested.end( );
	}

	[[nodiscard]] DAW_SIMD_CONSTEXPR bool test_constexpr_custom_constructors( ) {
		auto numbers = constructed_iterator( "[4.5]" );
		auto booleans = constructed_bool_iterator( "[true]" );
		return ( *numbers ).value == 4.5 and ( *booleans ).value;
	}

	void test_start_path( ) {
		auto numbers = signed_iterator(
		  R"json({"payload":{"values":[-42,17]}})json", "payload.values" );
		daw_ensure( *numbers == -42 );
		++numbers;
		daw_ensure( *numbers == 17 );
		++numbers;
		daw_ensure( numbers == numbers.end( ) );

		auto booleans = bool_iterator(
		  R"json({"payload":{"values":[true,false]}})json", "payload.values" );
		daw_ensure( *booleans );
		++booleans;
		daw_ensure( not *booleans );
		++booleans;
		daw_ensure( booleans == booleans.end( ) );

		auto strings = string_iterator(
		  R"json({"payload":{"values":["alpha","beta"]}})json", "payload.values" );
		daw_ensure( *strings == "alpha" );
		++strings;
		daw_ensure( *strings == "beta" );
		++strings;
		daw_ensure( strings == strings.end( ) );

		auto classes = class_iterator(
		  R"json({"payload":{"values":[{"id":7,"text":"path","enabled":true,"child":{"value":9}}]}})json",
		  "payload.values" );
		auto const value = *classes;
		daw_ensure( value.id == 7 );
		daw_ensure( value.text == "path" );
		daw_ensure( value.enabled );
		daw_ensure( value.child.value == 9 );
		++classes;
		daw_ensure( classes == classes.end( ) );

#if defined( DAW_USE_EXCEPTIONS )
		auto rejected_missing_path = false;
		try {
			(void)signed_iterator( R"json({"values":[1]})json", "missing" );
		} catch( daw::json::json_exception const & ) {
			rejected_missing_path = true;
		}
		daw_ensure( rejected_missing_path );
#endif
	}

	template<typename JsonElement, auto... PolicyFlags>
	using simd_range =
	  daw::json::experimental::json_simd_array_range<JsonElement, PolicyFlags...>;

	[[nodiscard]] DAW_SIMD_CONSTEXPR bool test_constexpr_array_range( ) {
		auto const values = simd_range<bool>( "[true, false, true]" );
		auto count = 0;
		for( bool b : values ) {
			count += b ? 1 : 0;
		}
		return count == 2 and not values.empty( ) and
		       simd_range<bool>( "[]" ).empty( );
	}

	void test_array_range( ) {
		using point = daw::json::json_class_no_name<simd_iterator_point>;
		using range_t = simd_range<point>;
		using unchecked_range_t =
		  simd_range<point, daw::json::options::CheckedParseMode::no>;
		using scalar_range_t = daw::json::json_array_range<point>;
		static_assert( std::is_same_v<
		               typename range_t::iterator,
		               daw::json::experimental::json_simd_block_iterator<point>> );
		static_assert( std::is_same_v<typename range_t::ParsePolicy,
		                              typename scalar_range_t::ParsePolicy> );
		static_assert( std::is_same_v<
		               typename unchecked_range_t::ParsePolicy,
		               typename daw::json::json_array_range<
		                 point,
		                 daw::json::options::CheckedParseMode::no>::ParsePolicy> );

		auto const document = std::string(
		  R"json({"payload":{"points":[{"x":1,"y":2,"z":3},{"z":6,"name":"n","x":4,"y":5}]},"numbers":[1.5,-2.5],"flags":[true,false,true],"names":["alpha","beta"],"none":[ ]})json" );

		auto simd_points = std::vector<simd_iterator_point>{ };
		for( auto &&p : range_t( document, "payload.points" ) ) {
			simd_points.push_back( std::move( p ) );
		}
		auto scalar_points = std::vector<simd_iterator_point>{ };
		for( auto &&p : scalar_range_t( document, "payload.points" ) ) {
			scalar_points.push_back( std::move( p ) );
		}
		daw_ensure( simd_points.size( ) == 2U );
		daw_ensure( simd_points.size( ) == scalar_points.size( ) );
		for( std::size_t n = 0; n < simd_points.size( ); ++n ) {
			daw_ensure( simd_points[n].x == scalar_points[n].x );
			daw_ensure( simd_points[n].y == scalar_points[n].y );
			daw_ensure( simd_points[n].z == scalar_points[n].z );
		}
		daw_ensure( simd_points[1].x == 4.0 and simd_points[1].z == 6.0 );

		// Move each part of the ordered prefix across a chunk boundary.
		using buffer = daw::json::json_details::simd_details::simd_class_event_buffer;
		for( std::size_t n = 0; n < 80; ++n ) {
			auto const data = "[" + std::string( buffer::chunk_size - n, ' ' ) +
			  R"({"x": -1.25e-30, "y": 2.5E+30, "z": 0.125, "x": 9, "opts": {"1":[1,true]}}])";
			auto it = point_iterator( data );
			auto const p = *it;
			daw_ensure( p.x == -1.25e-30 and p.y == 2.5e+30 and p.z == 0.125 );
			++it;
			daw_ensure( it == point_iterator::end( ) );
		}

		// Offsets left from an earlier chunk must not be read as members.  The
		// skipped values vary in size so that the records of two chunks differ
		for( std::size_t n = 0; n < buffer::chunk_size; ++n ) {
			auto data = "[" + std::string( n, ' ' );
			for( std::size_t i = 0; i < 200U; ++i ) {
				data += i == 0U ? "" : ",";
				data += R"({"x":)" + std::to_string( i ) +
				        R"(,"y":2.5,"z":0.125,"opts":[)" +
				        std::string( i % 7U * 2U, ' ' ) + "1,2]}";
			}
			data += ']';
			std::size_t count = 0;
			for( auto it = point_iterator( data ); it != point_iterator::end( );
			     ++it ) {
				auto const p = *it;
				daw_ensure( p.x == static_cast<double>( count ) and p.y == 2.5 and
				            p.z == 0.125 );
				++count;
			}
			daw_ensure( count == 200U );
		}

		// Numbers of each kind before a string, in and out of mapped order
		using mixed_iterator = daw::json::experimental::json_simd_block_iterator<
		  simd_iterator_leading_numbers>;
		for( std::string_view const record :
		     { R"({"id":-7,"count":8,"ratio":0.5,"name":"a,b","after":9})",
		       R"({"id" : -7, "count": 8, "ratio": 0.5, "name": "a,b", "after": 9,})",
		       R"({"id":-7,"ratio":0.5,"count":8,"name":"a,b","after":9})",
		       R"({"after":9,"name":"a,b","ratio":0.5,"count":8,"id":-7})",
		       R"({"id":-7,"id":1,"count":8,"ratio":0.5,"name":"a,b","after":9})" } ) {
			for( std::size_t n = 0; n < 80U; ++n ) {
				auto const data = "[" + std::string( buffer::chunk_size - n, ' ' ) +
				                  std::string( record ) + "]";
				auto it = mixed_iterator( data );
				auto const v = *it;
				daw_ensure( v.id == -7 and v.count == 8U and v.ratio == 0.5 and
				            v.name == "a,b" and v.after == 9 );
				++it;
				daw_ensure( it == mixed_iterator::end( ) );
			}
		}

		auto sum = 0.0;
		for( double d : simd_range<double>( document, "numbers" ) ) {
			sum += d;
		}
		daw_ensure( sum == -1.0 );

		auto flags = simd_range<bool>( document, "flags" );
		daw_ensure( std::count( flags.begin( ), flags.end( ), true ) == 2 );

		auto names = std::string{ };
		for( auto const &s : simd_range<std::string>( document, "names" ) ) {
			names += s;
		}
		daw_ensure( names == "alphabeta" );

		daw_ensure( range_t( document, "none" ).empty( ) );
		daw_ensure( not range_t( document, "payload.points" ).empty( ) );
		daw_ensure( range_t( ).empty( ) );
		daw_ensure( range_t( ).begin( ) == range_t( ).end( ) );

		auto const root = unchecked_range_t( R"json([{"x":7,"y":8,"z":9}])json" );
		auto first = root.begin( );
		daw_ensure( first != root.end( ) );
		daw_ensure( ( *first ).y == 8.0 );
		++first;
		daw_ensure( first == root.end( ) );

#if defined( DAW_USE_EXCEPTIONS )
		auto rejected_missing_path = false;
		try {
			(void)range_t( document, "missing" );
		} catch( daw::json::json_exception const & ) {
			rejected_missing_path = true;
		}
		daw_ensure( rejected_missing_path );
#endif
	}

	[[nodiscard]] DAW_SIMD_CONSTEXPR bool test_constexpr_classifiers( ) {
		using number_classifier = daw::json::json_details::simd_details::
		  simd_json_classifier<daw::json::JsonBaseParseTypes::Number, char>;
		using bool_classifier = daw::json::json_details::simd_details::
		  simd_json_classifier<daw::json::JsonBaseParseTypes::Bool, char>;
		using string_classifier = daw::json::json_details::simd_details::
		  simd_json_classifier<daw::json::JsonBaseParseTypes::String, char>;

		constexpr auto document =
		  std::string_view{ R"json([1.5e2, true, "x"])json" };
		auto const array_contents = document.substr( 1 );
		auto number_state = number_classifier::state_type{ };
		auto bool_state = bool_classifier::state_type{ };
		auto string_state = string_classifier::state_type{ };
		auto number_spans = std::array<daw::json::json_details::number_span,
		                               block::number_span_capacity>{ };
		auto pending_number = daw::json::json_details::pending_number_span{ };
		auto const number_block =
		  number_classifier::classify_number<daw::json::JsonParseTypes::Real>(
		    array_contents.data( ),
		    array_contents.size( ),
		    number_state,
		    number_spans,
		    pending_number );
		auto const boolean_block = bool_classifier::classify_bool(
		  array_contents.data( ), array_contents.size( ), bool_state );
		auto const text_block = string_classifier::classify_string(
		  array_contents.data( ), array_contents.size( ), string_state );

		auto const &number = number_spans[0];
		return number_block.number_start != 0 and
		       number_block.decimal_points != 0 and
		       number_block.exponent_markers != 0 and
		       number_block.number_span_count == 1 and
		       number.first == array_contents.data( ) and
		       number.last == array_contents.data( ) + 5 and
		       number.decimal_point == array_contents.data( ) + 1 and
		       number.exponent_marker == array_contents.data( ) + 3 and
		       boolean_block.boolean_values != 0 and
		       text_block.string_start != 0 and text_block.string_end != 0 and
		       text_block.escape_characters == 0;
	}

	void test_iterator_semantics( ) {
		// A default constructed iterator is the end, an empty document is
		// rejected, see test_invalid_array_grammar
		auto empty = iterator{ };
		daw_ensure( not empty );
		daw_ensure( empty.begin( ) == empty.end( ) );

		auto const document = std::string{ "[1.25, -2.5, 3.75]" };
		auto range = iterator( document );
		auto first = range.begin( );
		auto copy = first;
		daw_ensure( first );
		daw_ensure( first == copy );
		daw_ensure( first != range.end( ) );

		auto const first_read = *first;
		auto const second_read = *first;
		daw_ensure( first_read == 1.25 );
		daw_ensure( second_read == first_read );
		daw_ensure( first == copy );

		first++;
		daw_ensure( first != copy );
		daw_ensure( *first == -2.5 );
		++first;
		daw_ensure( *first == 3.75 );
		++first;
		daw_ensure( not first );
		daw_ensure( first == range.end( ) );
	}

	void test_classified_number_parts_across_blocks( ) {
		auto document = std::string{ "[" };
		document.append(
		  padding_to_last_lane( document.size( ), block::block_size ), ' ' );
		document += "-1.25e+3, 6.02e2]";

		auto values = iterator( document );
		auto first = values.begin( );
		daw_ensure( *first == -1250.0 );
		++first;
		daw_ensure( *first == 602.0 );
		++first;
		daw_ensure( first == values.end( ) );
	}

	void test_values_across_native_blocks( ) {
		auto bool_document = std::string{ "[" };
		bool_document.append(
		  padding_to_last_lane( bool_document.size( ), bool_block::block_size ),
		  ' ' );
		bool_document += "true, false]";
		auto bool_values = bool_iterator( bool_document );
		daw_ensure( *bool_values );
		++bool_values;
		daw_ensure( not *bool_values );
		++bool_values;
		daw_ensure( bool_values == bool_values.end( ) );

		auto string_document = std::string{ "[" };
		// Place the escape character in the final lane of a block.
		constexpr std::size_t prefix_through_string_text = 10U;
		string_document.append( padding_to_last_lane( prefix_through_string_text,
		                                              string_block::block_size ),
		                        ' ' );
		string_document += R"json("escaped \" quote", "tail"])json";
		auto string_values = string_iterator( string_document );
		daw_ensure( *string_values == R"json(escaped " quote)json" );
		++string_values;
		daw_ensure( *string_values == "tail" );
		++string_values;
		daw_ensure( string_values == string_values.end( ) );
	}

	void test_bool_buffer_refill( ) {
		auto document = std::string{ "[" };
		constexpr auto value_count = std::size_t{ 530U };
		for( std::size_t n = 0; n < value_count; ++n ) {
			if( n != 0 ) {
				document += ',';
			}
			document += n % 3U == 0 ? "true" : "false";
		}
		document += ']';

		auto values = bool_iterator( document );
		for( std::size_t n = 0; n < value_count; ++n ) {
			auto const expected = n % 3U == 0;
			daw_ensure( static_cast<bool>( values ) );
			daw_ensure( *values == expected );
			daw_ensure( *values == expected );
			auto const copy = values;
			daw_ensure( copy == values );
			++values;
			daw_ensure( copy != values );
		}
		daw_ensure( values == values.end( ) );
	}

	void test_many_string_values( ) {
		auto document = std::string{ "[" };
		for( std::size_t n = 0; n < 130U; ++n ) {
			if( n != 0 ) {
				document += ',';
			}
			switch( n % 3U ) {
			case 0:
				document += R"json("x")json";
				break;
			case 1:
				document += R"json("escaped \" quote")json";
				break;
			default:
				document += '"';
				document.append( 80U, 'a' );
				document += '"';
				break;
			}
		}
		document += ']';

		auto values = string_iterator( document );
		for( std::size_t n = 0; n < 130U; ++n ) {
			daw_ensure( static_cast<bool>( values ) );
			auto const expected = [n] {
				switch( n % 3U ) {
				case 0:
					return std::string{ "x" };
				case 1:
					return std::string{ R"json(escaped " quote)json" };
				default:
					return std::string( 80U, 'a' );
				}
			}( );
			daw_ensure( *values == expected );
			daw_ensure( *values == expected );
			auto const copy = values;
			++values;
			daw_ensure( copy != values );
		}
		daw_ensure( values == values.end( ) );
	}

	void test_number_span_buffer_refill( ) {
		auto document = std::string{ "[" };
		for( std::size_t n = 0; n < 100U; ++n ) {
			if( n != 0 ) {
				document += ',';
			}
			document += std::to_string( n );
		}
		document += ']';

		auto values = iterator( document );
		for( std::size_t n = 0; n < 100U; ++n ) {
			daw_ensure( static_cast<bool>( values ) );
			daw_ensure( *values == static_cast<double>( n ) );
			daw_ensure( *values == static_cast<double>( n ) );
			++values;
		}
		daw_ensure( values == values.end( ) );
	}

	void test_integer_span_buffer_refill( ) {
		auto signed_document = std::string{ "[" };
		auto unsigned_document = std::string{ "[" };
		for( std::size_t n = 0; n < 100U; ++n ) {
			if( n != 0 ) {
				signed_document += ',';
				unsigned_document += ',';
			}
			auto const signed_value = static_cast<std::int64_t>( n ) - 50;
			signed_document += std::to_string( signed_value );
			unsigned_document += std::to_string( n );
		}
		signed_document += ']';
		unsigned_document += ']';

		auto signed_values = signed_iterator( signed_document );
		auto unchecked_signed_values = unchecked_signed_iterator( signed_document );
		auto unsigned_values = unsigned_iterator( unsigned_document );
		for( std::size_t n = 0; n < 100U; ++n ) {
			auto const signed_expected = static_cast<std::int64_t>( n ) - 50;
			daw_ensure( *signed_values == signed_expected );
			daw_ensure( *unchecked_signed_values == signed_expected );
			daw_ensure( *unsigned_values == n );
			++signed_values;
			++unchecked_signed_values;
			++unsigned_values;
		}
		daw_ensure( signed_values == signed_values.end( ) );
		daw_ensure( unchecked_signed_values == unchecked_signed_values.end( ) );
		daw_ensure( unsigned_values == unsigned_values.end( ) );
	}

	void test_integer_values_across_native_blocks( ) {
		auto signed_document = std::string{ "[" };
		signed_document.append(
		  padding_to_last_lane( signed_document.size( ), block::block_size ), ' ' );
		signed_document += "-123456789012345, 42]";
		auto signed_values = signed_iterator( signed_document );
		daw_ensure( *signed_values == -123456789012345LL );
		++signed_values;
		daw_ensure( *signed_values == 42 );
		++signed_values;
		daw_ensure( signed_values == signed_values.end( ) );

		auto unsigned_document = std::string{ "[" };
		unsigned_document.append(
		  padding_to_last_lane( unsigned_document.size( ), block::block_size ),
		  ' ' );
		unsigned_document += "123456789012345, 42]";
		auto unsigned_values = unsigned_iterator( unsigned_document );
		daw_ensure( *unsigned_values == 123456789012345ULL );
		++unsigned_values;
		daw_ensure( *unsigned_values == 42U );
		++unsigned_values;
		daw_ensure( unsigned_values == unsigned_values.end( ) );
	}

	void test_json_member_result_type( ) {
		auto values = constructed_iterator( "[4.5, -1.25]" );
		auto first = values.begin( );
		daw_ensure( ( *first ).value == 4.5 );
		++first;
		daw_ensure( ( *first ).value == -1.25 );
		++first;
		daw_ensure( first == values.end( ) );

		auto bool_values = constructed_bool_iterator( "[true, false]" );
		auto bool_first = bool_values.begin( );
		daw_ensure( ( *bool_first ).value );
		++bool_first;
		daw_ensure( not( *bool_first ).value );
	}

	template<typename Iterator>
	void ensure_empty_array( ) {
		auto values = Iterator( "[]" );
		daw_ensure( values == values.end( ) );
	}

	void test_empty_arrays_and_json_whitespace( ) {
		ensure_empty_array<iterator>( );
		ensure_empty_array<signed_iterator>( );
		ensure_empty_array<unsigned_iterator>( );
		ensure_empty_array<bool_iterator>( );
		ensure_empty_array<string_iterator>( );

		auto numbers = iterator( "[ \t1\r,\n2 ]" );
		daw_ensure( *numbers == 1.0 );
		++numbers;
		daw_ensure( *numbers == 2.0 );
		++numbers;
		daw_ensure( numbers == numbers.end( ) );

		auto booleans = bool_iterator( "[ \ttrue\r,\nfalse ]" );
		daw_ensure( *booleans );
		++booleans;
		daw_ensure( not *booleans );
		++booleans;
		daw_ensure( booleans == booleans.end( ) );

		auto strings = string_iterator( "[ \t\"a\"\r,\n\"b\" ]" );
		daw_ensure( *strings == "a" );
		++strings;
		daw_ensure( *strings == "b" );
		++strings;
		daw_ensure( strings == strings.end( ) );
	}

	/// 0x01 to 0x20 are whitespace, as in the scalar parser, wherever they are
	/// and whichever lane they are in
	template<typename JsonElement, auto... PolicyFlags>
	void ensure_whitespace( std::string const &a, std::string const &b ) {
		using simd_iterator =
		  daw::json::experimental::json_simd_block_iterator<JsonElement, char,
		                                                     PolicyFlags...>;
		using scalar_iterator =
		  daw::json::json_array_iterator<JsonElement, PolicyFlags...>;
		auto const ensure_same = []( std::string const &document ) {
			auto scalar = scalar_iterator( daw::string_view( document ) );
			auto simd = simd_iterator( std::string_view( document ) );
			for( int n = 0; n < 3; ++n ) {
				daw_ensure( scalar and simd );
				daw_ensure( *scalar == *simd );
				++scalar;
				++simd;
			}
			daw_ensure( not scalar and not simd );
		};
		for( int c = 0x01; c <= 0x20; ++c ) {
			for( std::size_t const size : { 1U, 3U, 15U, 16U, 31U, 33U, 63U, 65U } ) {
				auto const ws = std::string( size, static_cast<char>( c ) );
				ensure_same( "[" + ws + a + "," + b + "," + a + "]" );
				ensure_same( "[" + a + ws + "," + b + ws + "," + a + ws + "]" );
				ensure_same( "[" + a + "," + ws + b + "," + ws + a + "]" );
				ensure_same( "[" + ws + a + ws + "," + ws + b + ws + "," + ws + a +
				             ws + "]" );
			}
		}
	}

	void test_control_chars_are_whitespace( ) {
		constexpr auto unchecked = daw::json::options::CheckedParseMode::no;
		ensure_whitespace<double>( "1.5", "-2e3" );
		ensure_whitespace<double, unchecked>( "1.5", "-2e3" );
		ensure_whitespace<std::int64_t>( "-12", "345678901" );
		ensure_whitespace<std::int64_t, unchecked>( "-12", "345678901" );
		ensure_whitespace<std::uint64_t>( "12", "345678901" );
		ensure_whitespace<std::uint64_t, unchecked>( "12", "345678901" );
		ensure_whitespace<bool>( "true", "false" );
		ensure_whitespace<bool, unchecked>( "true", "false" );
		ensure_whitespace<std::string>( "\"a b\"", "\"\\n\"" );
		ensure_whitespace<std::string, unchecked>( "\"a b\"", "\"\\n\"" );
	}

	void test_stops_at_array_end( ) {
		auto empty = iterator( "[][]" );
		daw_ensure( empty == empty.end( ) );

		auto numbers = iterator( "[1] 2" );
		daw_ensure( *numbers == 1.0 );
		++numbers;
		daw_ensure( numbers == numbers.end( ) );

		auto booleans = bool_iterator( "[true][false]" );
		daw_ensure( *booleans );
		++booleans;
		daw_ensure( booleans == booleans.end( ) );

		auto strings = string_iterator( R"json(["a"] "b")json" );
		daw_ensure( *strings == "a" );
		++strings;
		daw_ensure( strings == strings.end( ) );
	}

#if defined( DAW_USE_EXCEPTIONS )
	template<typename Iterator>
	[[nodiscard]] bool rejects_array( std::string_view document ) {
		try {
			auto values = Iterator( document );
			while( values != values.end( ) ) {
				(void)*values;
				++values;
			}
		} catch( daw::json::json_exception const & ) { return true; }
		return false;
	}

	/// The number of values, -1 when the array is rejected
	template<typename Iterator>
	[[nodiscard]] int count_values( std::string_view document ) {
		try {
			auto count = 0;
			auto values = Iterator( document );
			while( values != values.end( ) ) {
				(void)*values;
				++values;
				++count;
			}
			return count;
		} catch( daw::json::json_exception const & ) { return -1; }
	}

	/// 0x7F and the bytes of non-ASCII chars are not whitespace
	template<typename Iterator>
	void ensure_not_whitespace( std::string const &value ) {
		for( int c = 0x7F; c <= 0xFF; ++c ) {
			auto const bad = std::string( 1, static_cast<char>( c ) );
			daw_ensure( rejects_array<Iterator>( "[" + bad + value + "]" ) );
			daw_ensure( rejects_array<Iterator>( "[" + value + bad + "]" ) );
			daw_ensure( rejects_array<Iterator>( "[" + value + " " + bad + "]" ) );
			daw_ensure(
			  rejects_array<Iterator>( "[" + value + bad + "," + value + "]" ) );
		}
	}

	void test_not_whitespace( ) {
		ensure_not_whitespace<iterator>( "1.5" );
		ensure_not_whitespace<signed_iterator>( "-12" );
		ensure_not_whitespace<unsigned_iterator>( "12" );
		ensure_not_whitespace<bool_iterator>( "true" );
		ensure_not_whitespace<string_iterator>( "\"a\"" );
	}

	/// Every byte after a value is accepted or rejected as the scalar parser does
	template<typename JsonElement>
	void ensure_same_after( std::string const &before, std::string const &after ) {
		using simd_iterator =
		  daw::json::experimental::json_simd_block_iterator<JsonElement>;
		using scalar_iterator = daw::json::json_array_iterator<JsonElement>;
		for( int c = 0x00; c <= 0xFF; ++c ) {
			auto document = before + static_cast<char>( c ) + after;
			daw_ensure( rejects_array<simd_iterator>( document ) ==
			            rejects_array<scalar_iterator>( document ) );
		}
		auto const nul = before + '\0' + after;
		daw_ensure( rejects_array<simd_iterator>( nul ) );
	}

	void test_byte_after_value( ) {
		for( std::string const after : { "]", " ]", ",true]" } ) {
			ensure_same_after<bool>( "[true", after );
			ensure_same_after<bool>( "[true,false ", after );
		}
		for( std::string const after : { "]", " ]", ",1]", "5]" } ) {
			ensure_same_after<double>( "[1.5", after );
			ensure_same_after<int>( "[12", after );
			ensure_same_after<unsigned>( "[12", after );
		}
		for( std::string const after : { "}]", " }]", "5}]" } ) {
			ensure_same_after<simd_iterator_real_value>( R"([{"value":1)", after );
			ensure_same_after<simd_iterator_child>( R"([{"value":1)", after );
		}
		for( std::string const value : { "12", "true", "null" } ) {
			for( std::string const ws : { "", " " } ) {
				ensure_same_after<simd_iterator_raw_value>(
				  R"([{"value":)" + value + ws, R"(,"after":1}])" );
				ensure_same_after<simd_iterator_raw_value>(
				  R"([{"after":1,"value":)" + value + ws, "}]" );
			}
		}
	}

	/// A trailing comma before the closing bracket is allowed, as in the scalar
	/// parser, also when it is the last lane of a block
	template<typename Iterator>
	void ensure_trailing_comma_allowed( std::size_t block_size,
	                                    std::string_view value ) {
		auto const one = "[" + std::string( value ) + ",]";
		daw_ensure( count_values<Iterator>( one ) == 1 );
		auto const two =
		  "[" + std::string( value ) + "," + std::string( value ) + " , ]";
		daw_ensure( count_values<Iterator>( two ) == 2 );
		auto at_lane = std::string{ "[" };
		at_lane += value;
		at_lane.append( padding_to_last_lane( at_lane.size( ), block_size ), ' ' );
		at_lane += ",]";
		daw_ensure( count_values<Iterator>( at_lane ) == 1 );
		auto after_lane = std::string{ "[" };
		after_lane += value;
		after_lane.append( padding_to_last_lane( after_lane.size( ), block_size ),
		                   ' ' );
		after_lane += ", ]";
		daw_ensure( count_values<Iterator>( after_lane ) == 1 );
		// Only one, and not without a value
		daw_ensure( count_values<Iterator>( "[" + std::string( value ) + ",,]" ) ==
		            -1 );
		daw_ensure( count_values<Iterator>( "[,]" ) == -1 );
	}

	template<typename Iterator>
	void
	ensure_rejected_arrays( std::initializer_list<std::string_view> documents ) {
		for( auto const document : documents ) {
			daw_ensure( rejects_array<Iterator>( document ) );
		}
	}

	template<typename Iterator>
	void ensure_boundary_rejections( std::size_t block_size,
	                                 std::string_view first_value,
	                                 std::string_view second_value ) {
		auto double_comma = std::string{ "[" };
		double_comma += first_value;
		double_comma.append(
		  padding_to_last_lane( double_comma.size( ), block_size ), ' ' );
		double_comma += ",,";
		double_comma += second_value;
		double_comma += ']';
		daw_ensure( rejects_array<Iterator>( double_comma ) );

		auto missing_comma = std::string{ "[" };
		missing_comma += first_value;
		missing_comma.append(
		  padding_to_last_lane( missing_comma.size( ), block_size ) + 1U, ' ' );
		missing_comma += second_value;
		missing_comma += ']';
		daw_ensure( rejects_array<Iterator>( missing_comma ) );
	}

	void test_invalid_array_grammar( ) {
		ensure_rejected_arrays<iterator>(
		  { "[,]", "[,,]", "[,1]", "[1,,2]", "[1 2]", "[1", "[}" } );
		ensure_rejected_arrays<bool_iterator>( { "[,]",
		                                         "[,,]",
		                                         "[,true]",
		                                         "[true,,false]",
		                                         "[true false]",
		                                         "[true",
		                                         "[truth]" } );
		ensure_rejected_arrays<string_iterator>( { "[,]",
		                                           "[,,]",
		                                           R"json([,"a"])json",
		                                           R"json(["a",,"b"])json",
		                                           R"json(["a" "b"])json",
		                                           R"json(["unterminated])json" } );

		// The brackets are required, an empty document is not an array and the
		// closing bracket is needed even with nothing after the opening one
		for( auto const document : { std::string_view{ },
		                             std::string_view( "" ),
		                             std::string_view( " \n" ),
		                             std::string_view( "[" ),
		                             std::string_view( "[ " ),
		                             std::string_view( " [\n" ) } ) {
			daw_ensure( rejects_array<iterator>( document ) );
			daw_ensure( rejects_array<bool_iterator>( document ) );
			daw_ensure( rejects_array<string_iterator>( document ) );
			daw_ensure( rejects_array<class_iterator>( document ) );
		}

		ensure_trailing_comma_allowed<iterator>( block::block_size, "1.5" );
		ensure_trailing_comma_allowed<signed_iterator>( block::block_size, "-1" );
		ensure_trailing_comma_allowed<unsigned_iterator>( block::block_size, "1" );
		ensure_trailing_comma_allowed<bool_iterator>( bool_block::block_size,
		                                              "true" );
		ensure_trailing_comma_allowed<string_iterator>( string_block::block_size,
		                                                R"json("a")json" );
		ensure_trailing_comma_allowed<point_iterator>(
		  block::block_size, R"json({"x":1,"y":2,"z":3})json" );

		ensure_boundary_rejections<iterator>( block::block_size, "1", "2" );
		ensure_boundary_rejections<bool_iterator>(
		  bool_block::block_size, "true", "false" );
		ensure_boundary_rejections<string_iterator>(
		  string_block::block_size, R"json("a")json", R"json("b")json" );
	}

	/// A bad byte anywhere in a real is rejected, for every length of the whole,
	/// fraction and exponent digits, as each length is parsed differently
	template<typename Real>
	void test_malformed_reals( ) {
		using real_iterator =
		  daw::json::experimental::json_simd_block_iterator<Real>;
		auto const rejects = []( std::string const &number ) {
			// Alone, between other values, and across a block boundary
			for( auto const &document :
			     { "[" + number + "]",
			       "[" + number + " ]",
			       "[1," + number + ",2]",
			       std::string( "[" ) + std::string( 60, ' ' ) + number + "]" } ) {
				if( not rejects_array<real_iterator>( document ) ) {
					return false;
				}
			}
			return true;
		};
		for( char const *number :
		     { "1x",      "12x", "1.5x", "1.5.5", "1-2",  "1+2",   "1e5e5", "1e5.5",
		       "1.5e5.5", "1a",  "1:2",  "1/2",   "1e1x", "1e+-5", "--1",   "1.",
		       "1e",      "1e+", "01",   "-",     "0x10", "1.-5",  "1\"2" } ) {
			test_assert( rejects( number ), number );
		}
		char const bad_bytes[] = { '/', ':', 'x', '-', '+', '!', '~', '\xff' };
		for( std::size_t length = 1; length <= 26; ++length ) {
			auto const digits = std::string( length, '1' );
			// The same digits without a bad byte are accepted
			for( auto const &valid : { digits, "0." + digits } ) {
				auto const document = "[" + valid + "]";
				auto count = std::size_t{ 0 };
				for( auto it = real_iterator( document ); it; ++it ) {
					(void)*it;
					++count;
				}
				test_assert( count == 1, valid );
			}
			for( std::size_t position = 0; position < length; ++position ) {
				for( char const bad : bad_bytes ) {
					auto digits_bad = digits;
					digits_bad[position] = bad;
					test_assert( rejects( "1" + digits_bad ), digits_bad );
					test_assert( rejects( "1." + digits_bad ), digits_bad );
					// Not just after the e, where a sign is allowed
					test_assert( rejects( "1e1" + digits_bad ), digits_bad );
				}
			}
		}
	}

	/// With ExcludeSpecialEscapes::yes a control character or an unknown escape
	/// in a string is rejected at every position in a block, read or not
	template<typename JsonMember>
	void test_exclude_special_escapes( ) {
		using strict_iterator = daw::json::experimental::json_simd_block_iterator<
		  JsonMember,
		  char,
		  daw::json::options::ExcludeSpecialEscapes::yes>;
		using default_iterator =
		  daw::json::experimental::json_simd_block_iterator<JsonMember>;
		using unchecked_iterator =
		  daw::json::experimental::json_simd_block_iterator<
		    JsonMember,
		    char,
		    daw::json::options::ExcludeSpecialEscapes::yes,
		    daw::json::options::CheckedParseMode::no>;
		auto const rejects_unread = []( std::string_view document ) {
			try {
				for( auto it = strict_iterator( document ); it; ++it ) {}
			} catch( daw::json::json_exception const & ) { return true; }
			return false;
		};
		for( std::size_t padding = 0; padding <= 2U * string_block::block_size;
		     ++padding ) {
			auto const in_string = std::string( padding, 'a' );
			for( int c = 0; c < 0x20; ++c ) {
				auto const bad = std::string( 1, static_cast<char>( c ) );
				auto const document =
				  R"json(["x",")json" + in_string + bad + R"json(","y"])json";
				daw_ensure( rejects_array<strict_iterator>( document ) );
				daw_ensure( rejects_unread( document ) );
				daw_ensure( count_values<default_iterator>( document ) == 3 );
				daw_ensure( count_values<unchecked_iterator>( document ) == 3 );
			}
			for( char const *bad :
			     { R"(\q)", R"(\x)", R"(\0)", R"(\ )", R"(\\\q)" } ) {
				auto const document =
				  R"json(["x",")json" + in_string + bad + R"json(","y"])json";
				daw_ensure( rejects_array<strict_iterator>( document ) );
				daw_ensure( rejects_unread( document ) );
			}
			// Every escape and UTF-8 is allowed, so is q after an escaped backslash,
			// and whitespace outside of strings and anything after the array
			auto const valid = "[\n\t\"x\",\r\"" + in_string +
			                   R"json(\"\\\/\b\f\n\r\t\u00e9\\q)json" +
			                   "\x7f\xc3\xa9\xf0\x9f\x98\x80\"\n] \x01\"\x02\\q\"";
			daw_ensure( count_values<strict_iterator>( valid ) == 2 );
		}
	}

	/// Every proper prefix of a class array is rejected.  Cut right after a
	/// '{', ':' or ',' outside of a string the data ends where more is
	/// expected, in mapped and skipped members alike
	void test_truncated_class_documents( ) {
		auto const document = std::string_view(
		  R"json([{"id":1,"ignored":{"nested":[1,{"x":"}"}]},"text":"t","enabled":true,"child":{"value":11}},{"id":2,"text":"u","enabled":false,"child":{"value":22}}])json" );
		auto in_string = false;
		for( std::size_t n = 1; n < document.size( ); ++n ) {
			auto const last = document[n - 1U];
			if( last == '"' ) {
				in_string = not in_string;
			}
			auto const prefix = std::string( document.substr( 0, n ) );
			auto reason = std::optional<daw::json::ErrorReason>{ };
			try {
				auto values = class_iterator( prefix );
				while( values != values.end( ) ) {
					(void)*values;
					++values;
				}
			} catch( daw::json::json_exception const &ex ) {
				reason = ex.reason_type( );
			}
			daw_ensure( reason.has_value( ) );
			if( not in_string and ( last == '{' or last == ':' or last == ',' ) ) {
				daw_ensure( *reason == daw::json::ErrorReason::UnexpectedEndOfData );
			}
		}
	}

#endif

	void test_separate_base_type_paths( ) {
		auto bool_values = bool_iterator( "[true, false]" );
		auto bool_first = bool_values.begin( );
		daw_ensure( *bool_first );
		++bool_first;
		daw_ensure( not *bool_first );
		++bool_first;
		daw_ensure( bool_first == bool_values.end( ) );

		auto string_values = string_iterator( R"json(["alpha", "beta"])json" );
		auto string_first = string_values.begin( );
		daw_ensure( *string_first == "alpha" );
		++string_first;
		daw_ensure( *string_first == "beta" );
		++string_first;
		daw_ensure( string_first == string_values.end( ) );

		auto raw_string_values =
		  raw_string_iterator( R"json(["plain", "escaped \" quote"])json" );
		auto raw_string_first = raw_string_values.begin( );
		daw_ensure( *raw_string_first == "plain" );
		++raw_string_first;
		daw_ensure( *raw_string_first == R"json(escaped \" quote)json" );
		++raw_string_first;
		daw_ensure( raw_string_first == raw_string_values.end( ) );

#if defined( DAW_USE_EXCEPTIONS )
		auto rejected_wrong_type = false;
		try {
			(void)iterator( "[1.0, true, 2.0]" );
		} catch( daw::json::json_exception const & ) { rejected_wrong_type = true; }
		daw_ensure( rejected_wrong_type );

		auto rejected_bad_literal = false;
		try {
			(void)bool_iterator( "[true, falsx]" );
		} catch( daw::json::json_exception const & ) {
			rejected_bad_literal = true;
		}
		daw_ensure( rejected_bad_literal );

		auto rejected_signed_fraction = false;
		try {
			(void)signed_iterator( "[1.5]" );
		} catch( daw::json::json_exception const & ) {
			rejected_signed_fraction = true;
		}
		daw_ensure( rejected_signed_fraction );

		auto rejected_signed_exponent = false;
		try {
			(void)signed_iterator( "[1e2]" );
		} catch( daw::json::json_exception const & ) {
			rejected_signed_exponent = true;
		}
		daw_ensure( rejected_signed_exponent );

		auto rejected_negative_unsigned = false;
		try {
			(void)unsigned_iterator( "[-1]" );
		} catch( daw::json::json_exception const & ) {
			rejected_negative_unsigned = true;
		}
		daw_ensure( rejected_negative_unsigned );
#endif
	}

	void test_class_iterator( ) {
		auto values = class_iterator(
		  R"json([{"id":1,"ignored":{"nested":[1,{"x":"}"}]},"text":"first } value","enabled":true,"child":{"value":11}},{"child":{"value":22},"enabled":false,"text":"second { value","id":2}])json" );
		auto first = values.begin( );
		auto copy = first;
		daw_ensure( first == copy );

		auto const value0 = *first;
		daw_ensure( value0.id == 1 );
		daw_ensure( value0.text == "first } value" );
		daw_ensure( value0.enabled );
		daw_ensure( value0.child.value == 11 );

		++first;
		auto const value1 = *first;
		daw_ensure( value1.id == 2 );
		daw_ensure( value1.text == "second { value" );
		daw_ensure( not value1.enabled );
		daw_ensure( value1.child.value == 22 );
		++first;
		daw_ensure( first == values.end( ) );

		// Force names, escaped strings, nested unknown values, and the transition
		// to the next class across several native SIMD blocks.
		auto const long_prefix = std::string( block::block_size * 3U + 5U, 'a' );
		auto boundary_document = std::string{ "[" };
		boundary_document.append( block::block_size - 2U, ' ' );
		boundary_document += R"json({"ignored":{"padding":")json";
		boundary_document += long_prefix;
		boundary_document += R"json(-unknown-}-]-,-:-tail"},"text":")json";
		boundary_document += long_prefix;
		boundary_document +=
		  R"json(-escaped-\"-quote-\\-slash-}-,-:-tail","child":{"value":33},"enabled":true,"id":3},{"id":4,"text":"after boundary","enabled":false,"child":{"value":44}}])json";
		auto boundary_values = class_iterator( boundary_document );
		auto const boundary0 = *boundary_values;
		daw_ensure( boundary0.id == 3 );
		daw_ensure( boundary0.text ==
		            long_prefix +
		              R"json(-escaped-"-quote-\-slash-}-,-:-tail)json" );
		daw_ensure( boundary0.enabled );
		daw_ensure( boundary0.child.value == 33 );
		++boundary_values;
		auto const boundary1 = *boundary_values;
		daw_ensure( boundary1.id == 4 );
		daw_ensure( boundary1.text == "after boundary" );
		daw_ensure( not boundary1.enabled );
		daw_ensure( boundary1.child.value == 44 );
		++boundary_values;
		daw_ensure( boundary_values == boundary_values.end( ) );

		auto unchecked = unchecked_class_iterator(
		  R"json([{"id":5,"text":"unchecked","enabled":true,"child":{"value":55}}])json" );
		auto const unchecked_value = *unchecked;
		daw_ensure( unchecked_value.id == 5 );
		daw_ensure( unchecked_value.text == "unchecked" );
		daw_ensure( unchecked_value.enabled );
		daw_ensure( unchecked_value.child.value == 55 );
		++unchecked;
		daw_ensure( unchecked == unchecked.end( ) );

		auto containers = container_class_iterator(
		  R"json([{"note":null,"values":[1,2,3]},{"values":[4,5],"note":"present"}])json" );
		auto const container0 = *containers;
		daw_ensure( container0.values == std::vector<int>( { 1, 2, 3 } ) );
		daw_ensure( not container0.note );
		++containers;
		auto const container1 = *containers;
		daw_ensure( container1.values == std::vector<int>( { 4, 5 } ) );
		daw_ensure( container1.note and *container1.note == "present" );
		++containers;
		daw_ensure( containers == containers.end( ) );

		auto real_values = real_class_iterator(
		  R"json([{"value":1.25e30},{"value":-4.5E-20},{"value":6.0}])json" );
		daw_ensure( ( *real_values ).value == 1.25e30 );
		++real_values;
		daw_ensure( ( *real_values ).value == -4.5E-20 );
		++real_values;
		daw_ensure( ( *real_values ).value == 6.0 );
		++real_values;
		daw_ensure( real_values == real_values.end( ) );

		// Mapped members holding nested containers, whose end is found by depth
		auto const nested_sum = []( auto vals ) {
			int sum = 0;
			for( auto const &v : vals ) {
				for( auto const &row : v.grid ) {
					for( int i : row ) {
						sum += i;
					}
				}
				sum += 100 * v.after;
			}
			return sum;
		};
		daw_ensure(
		  nested_sum( nested_class_iterator(
		    R"json([{"grid":[[1,2],[],[3]],"after":1},{"after":2,"grid":[[4],[5,6]]}])json" ) ) ==
		  321 );
		daw_ensure(
		  nested_sum( unchecked_nested_class_iterator(
		    R"json([{"grid":[[1,2],[],[3]],"after":1},{"after":2,"grid":[[4],[5,6]]}])json" ) ) ==
		  321 );

		auto empty = class_iterator( "[]" );
		daw_ensure( empty == empty.end( ) );

		auto empty_classes = empty_class_iterator( "[{}, {}]" );
		(void)*empty_classes;
		++empty_classes;
		(void)*empty_classes;
		++empty_classes;
		daw_ensure( empty_classes == empty_classes.end( ) );

#if defined( DAW_USE_EXCEPTIONS )
		auto rejected_non_class = false;
		try {
			(void)class_iterator( "[1]" );
		} catch( daw::json::json_exception const & ) { rejected_non_class = true; }
		daw_ensure( rejected_non_class );

		// Trailing commas are accepted, like the scalar parser does
		auto trailing = class_iterator(
		  R"json([{"id":1,"text":"value","enabled":true,"child":{"value":1},},])json" );
		daw_ensure( ( *trailing ).id == 1 );
		++trailing;
		daw_ensure( trailing == trailing.end( ) );

		auto rejected_missing_member = false;
		try {
			auto missing = class_iterator(
			  R"json([{"id":1,"text":"value","child":{"value":1}}])json" );
			(void)*missing;
		} catch( daw::json::json_exception const & ) {
			rejected_missing_member = true;
		}
		daw_ensure( rejected_missing_member );

		auto rejected_missing_colon = false;
		try {
			(void)class_iterator(
			  R"json([{"id" 1,"text":"value","enabled":true,"child":{"value":1}}])json" );
		} catch( daw::json::json_exception const & ) {
			rejected_missing_colon = true;
		}
		daw_ensure( rejected_missing_colon );

		auto rejected_unterminated_class = false;
		try {
			(void)class_iterator(
			  R"json([{"id":1,"text":"value","enabled":true,"child":{"value":1})json" );
		} catch( daw::json::json_exception const & ) {
			rejected_unterminated_class = true;
		}
		daw_ensure( rejected_unterminated_class );

		auto rejected_class_boolean = false;
		try {
			(void)class_iterator(
			  R"json([{"id":1,"text":"value","enabled":truX,"child":{"value":1}}])json" );
		} catch( daw::json::json_exception const & ) {
			rejected_class_boolean = true;
		}
		daw_ensure( rejected_class_boolean );

		auto rejected_class_null = false;
		try {
			(void)container_class_iterator(
			  R"json([{"values":[1,2],"note":nulX}])json" );
		} catch( daw::json::json_exception const & ) { rejected_class_null = true; }
		daw_ensure( rejected_class_null );
#endif
	}

	/// "A count sum" when the whole array is accepted, "R" when rejected
	template<typename Iterator>
	[[nodiscard]] std::string summarize_points( std::string_view document ) {
#if defined( DAW_USE_EXCEPTIONS )
		try {
#endif
			auto count = 0;
			auto sum = 0.0;
			for( auto const point : Iterator( document ) ) {
				sum += point.x + 3.0 * point.y + 7.0 * point.z;
				++count;
			}
			char buffer[64];
			(void)std::snprintf( buffer, sizeof( buffer ), "A %d %.17g", count, sum );
			return buffer;
#if defined( DAW_USE_EXCEPTIONS )
		} catch( daw::json::json_exception const & ) { return "R"; }
#endif
	}

	/// With options::StrictSkipChecks::yes the class iterator accepts and
	/// rejects what json_array_iterator does, except that the strings of
	/// skipped members are not checked.  By default, like simdjson's On-Demand,
	/// only the depth of a skipped class or array is counted and the spelling of
	/// skipped numbers and literals is not checked.  Members come in any order
	void test_class_iterator_matches_scalar( ) {
		constexpr std::string_view documents[] = {
		  R"json([{"x":1,"y":2,"z":3}])json",
		  R"json([{"z":0.25,"name":"a\"b}","x":1,"opts":{"1":[1,true,null,{"k":[]}]},"y":2}])json",
		  R"json([ { "y" : 4 , "x" : 5 , "z" : 6 , "o" : [ "]" , false ] } ])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[[[[{"a":[1,{"b":"}"}]}]]]]}])json",
		  R"json([{"x":1,"y":2,"z":3,},])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{"a":1,}}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[1,]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":01}])json",
		  R"json([{"x":1 "y":2,"z":3}])json",
		  R"json([{"x":1,"y":2,"z":3,"n":"a" "o":1}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{"a" 1}}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[1 2]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[,1]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{,}}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{"a":}}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{1:2}}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{"a":1]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":1 2}])json",
		  R"json([{"x":1x2,"y":2,"z":3}])json",
		  R"json([{"x":1 2,"y":2,"z":3}])json",
		  R"json([{"x":1.,"y":2,"z":3}])json",
		  R"json([{"x":"1","y":2,"z":3}])json",
		  R"json([{"x":1,"y":2}])json",
		  R"json([{"x":1,"y":2,"z":3},,{"x":1,"y":2,"z":3}])json",
		  R"json([{"x":1,"y":2,"z":3}{"x":1,"y":2,"z":3}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":"unterminated}])json",
		  // ':' and ']' where a skipped value should start
		  R"json([{"x":1,"y":2,"z":3,"o":[1,:]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[:1]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{"a":]}}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{"a"::1}}])json",
		  // A mapped member that appears twice keeps its first value
		  R"json([{"x":1,"x":5,"y":2,"z":3}])json",
		  R"json([{"x":1,"y":2,"z":3,"y":[7]}])json",
		};
		for( auto const document : documents ) {
			auto const scalar = summarize_points<scalar_point_iterator>( document );
			auto const simd = summarize_points<strict_point_iterator>( document );
			if( scalar != simd ) {
				daw_ensure_error(
				  true,
				  "SIMD class iterator differs from json_array_iterator on " +
				    std::string( document ) + " scalar: " + scalar + " simd: " + simd );
			}
		}

		// By default the spelling of a skipped number or literal is not
		// checked.  Strict skips check it, as json_array_iterator does
		constexpr std::string_view misspelled[] = {
		  R"json([{"x":1,"y":2,"z":3,"o":[nulll]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":tru}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":-}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":x}])json",
		  R"json([{"o":1.2.3,"x":1,"y":2,"z":3}])json",
		  R"json([{"o":{"a":[+1,{"b":nul}]},"x":1,"y":2,"z":3}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[1.]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[1e+]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":falsey}])json",
		};
		for( auto const document : misspelled ) {
			daw_ensure( summarize_points<point_iterator>( document ) == "A 1 28" );
			daw_ensure( summarize_points<strict_point_iterator>( document ) == "R" );
			daw_ensure( summarize_points<scalar_point_iterator>( document ) == "R" );
		}

		// The spelling of a skipped string is not checked
		constexpr std::string_view escaped_names[] = {
		  R"json([{"x\"":1,"x":1,"y":2,"z":3}])json",
		  R"json([{"x":1,"y":2,"z":3,"a\"b":{}}])json",
		};
		for( auto const document : escaped_names ) {
			daw_ensure( summarize_points<point_iterator>( document ) == "A 1 28" );
			daw_ensure( summarize_points<strict_point_iterator>( document ) ==
			            "A 1 28" );
		}

		// A leading + and leading zeros are allowed in skipped numbers, as in
		// json_array_iterator's skips
		constexpr std::string_view spelled[] = {
		  R"json([{"o":{"a":[+1,{"b":null}]},"x":1,"y":2,"z":3}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[01,-00.5e+1,true,false]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":007}])json",
		};
		for( auto const document : spelled ) {
			daw_ensure( summarize_points<point_iterator>( document ) == "A 1 28" );
			daw_ensure( summarize_points<strict_point_iterator>( document ) ==
			            "A 1 28" );
			daw_ensure( summarize_points<scalar_point_iterator>( document ) ==
			            "A 1 28" );
		}

		// By default only the depth of a skipped class or array is counted
		constexpr std::string_view balanced[] = {
		  R"json([{"x":1,"y":2,"z":3,"o":{"a" 1}}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[1 2]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[,1]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{,}}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{1:2}}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":{"a":1]}])json",
		  R"json([{"x":1,"y":2,"z":3,"o":[[[}]]}])json",
		};
		for( auto const document : balanced ) {
			daw_ensure( summarize_points<point_iterator>( document ) == "A 1 28" );
			daw_ensure( summarize_points<strict_point_iterator>( document ) == "R" );
		}
		daw_ensure( summarize_points<point_iterator>(
		              R"json([{"x":1,"y":2,"z":3,"o":[[]}])json" ) == "R" );

		// Only strict skips limit the depth, to DAW_JSON_STRICT_SKIP_MAX_DEPTH
		auto const nested = []( std::size_t depth ) {
			return R"json([{"x":1,"y":2,"z":3,"o":)json" + std::string( depth, '[' ) +
			       std::string( depth, ']' ) + "}]";
		};
		daw_ensure( summarize_points<point_iterator>( nested( 100'000 ) ) ==
		            "A 1 28" );
		daw_ensure( summarize_points<strict_point_iterator>(
		              nested( DAW_JSON_STRICT_SKIP_MAX_DEPTH ) ) == "A 1 28" );
		daw_ensure( summarize_points<strict_point_iterator>(
		              nested( DAW_JSON_STRICT_SKIP_MAX_DEPTH + 1 ) ) == "R" );

		// A kostya style document found by its path, searched with find_if
		auto document = std::string{ R"json({"info":"x","coordinates":[)json" };
		for( int n = 0; n < 200; ++n ) {
			if( n != 0 ) {
				document += ",\n";
			}
			auto const v = std::to_string( n );
			if( n % 2 == 0 ) {
				document += R"json({"z":3,"name":"n )json" + v + R"json(","x":)json" +
				            v + R"json(,"opts":{"1":[1,true]},"y":2.5})json";
			} else {
				document +=
				  R"json({ "y" : 2.5 , "x" : )json" + v + R"json( , "z" : 3 })json";
			}
		}
		document += R"json(],"after":1})json";
		using path_iterator = point_iterator;
		auto found = std::find_if( path_iterator( document, "coordinates" ),
		                           path_iterator::end( ),
		                           []( simd_iterator_point const &p ) {
			                           return p.x == 151.0;
		                           } );
		daw_ensure( found != path_iterator::end( ) );
		daw_ensure( ( *found ).y == 2.5 and ( *found ).z == 3.0 );
		++found;
		daw_ensure( ( *found ).x == 152.0 );
		daw_ensure( std::count_if( path_iterator( document, "coordinates" ),
		                           path_iterator::end( ),
		                           []( simd_iterator_point const &p ) {
			                           return p.z == 3.0;
		                           } ) == 200 );
	}
} // namespace

int main( ) {
	daw_ensure( test_constexpr_number_iterator( ) );
	daw_ensure( test_constexpr_integer_iterators( ) );
	daw_ensure( test_constexpr_bool_iterator( ) );
	daw_ensure( test_constexpr_string_iterator( ) );
	daw_ensure( test_constexpr_raw_string_iterator( ) );
	daw_ensure( test_constexpr_custom_constructors( ) );
	daw_ensure( test_constexpr_classifiers( ) );
	daw_ensure( test_constexpr_array_range( ) );

	static_assert( std::is_same_v<iterator::reference, iterator::value_type> );
	static_assert( std::is_same_v<iterator::value_type, double> );
	static_assert( std::is_same_v<signed_iterator::value_type, std::int64_t> );
	static_assert( std::is_same_v<unsigned_iterator::value_type, std::uint64_t> );
	static_assert(
	  std::is_same_v<constructed_iterator::value_type, parsed_number> );
	static_assert( sizeof( signed_iterator ) < sizeof( iterator ) );
	static_assert( sizeof( unsigned_iterator ) == sizeof( signed_iterator ) );
	static_assert( block::block_size > 0U );
	static_assert( block::block_size <= 64U );
#if defined( DAW_HAS_AVX512_SIMD )
	static_assert( block::block_size == 64U );
#elif defined( DAW_HAS_AVX2_SIMD )
	static_assert( block::block_size == 32U );
#endif
	static_assert( sizeof( daw::json::json_details::integer_span ) * 2U ==
	               sizeof( daw::json::json_details::number_span ) );
	static_assert( has_number_start<block> );
	static_assert( not has_boolean_start<block> );
	static_assert( not has_string_start<block> );
	static_assert( has_boolean_start<bool_block> );
	static_assert( has_boolean_values<bool_block> );
	static_assert( not has_number_start<bool_block> );
	static_assert( not has_string_start<bool_block> );
	static_assert( has_string_start<string_block> );
	static_assert( has_string_end<string_block> );
	static_assert( has_escape_characters<string_block> );
	static_assert( not has_boolean_values<string_block> );
	static_assert( not has_number_start<string_block> );
	static_assert( not has_boolean_start<string_block> );

#if defined( DAW_USE_EXCEPTIONS )
	test_iterator_semantics( );
	test_classified_number_parts_across_blocks( );
	test_values_across_native_blocks( );
	test_bool_buffer_refill( );
	test_many_string_values( );
	test_number_span_buffer_refill( );
	test_integer_span_buffer_refill( );
	test_integer_values_across_native_blocks( );
	test_json_member_result_type( );
	test_empty_arrays_and_json_whitespace( );
	test_control_chars_are_whitespace( );
	test_stops_at_array_end( );
	test_start_path( );
	test_invalid_array_grammar( );
	test_not_whitespace( );
	test_byte_after_value( );
	test_exclude_special_escapes<daw::json::json_string_no_name<>>( );
	test_exclude_special_escapes<daw::json::json_string_raw_no_name<>>( );
	test_malformed_reals<float>( );
	test_malformed_reals<double>( );
	test_malformed_reals<long double>( );
#if defined( __STDCPP_FLOAT16_T__ )
	test_malformed_reals<std::float16_t>( );
#endif
#if defined( __STDCPP_BFLOAT16_T__ )
	test_malformed_reals<std::bfloat16_t>( );
#endif
	test_truncated_class_documents( );
	test_separate_base_type_paths( );
	test_class_iterator( );
	test_class_iterator_matches_scalar( );
	test_array_range( );
#endif
}

#else

int main( ) {}

#endif

// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Small paths not reached elsewhere: json_writer closing what is left open,
// tag members of several tagged variants, null json_value output, dates with
// years under 1000, iterator comparisons with end, JsonBaseParseTypes names,
// scientific output with a precision, and a schema whose tag is also a member
//

#include "defines.h"

#include <daw/json/daw_json_iterator.h>
#include <daw/json/daw_json_lines_iterator.h>
#include <daw/json/daw_json_link.h>
#include <daw/json/daw_json_schema.h>
#include <daw/json/daw_json_writer.h>

#include <daw/daw_ensure.h>

#include <chrono>
#include <tuple>
#include <vector>
#include <iostream>
#include <string>
#include <string_view>
#include <variant>

namespace {
	using value_t = std::variant<int, std::string>;

	/// Two variants, each with its own tag member
	struct TwoTags {
		value_t a;
		value_t b;
	};

	/// Two variants sharing one tag member
	struct SharedTag {
		value_t a;
		value_t b;
	};

	/// The tag is a mapped member too
	struct TagIsMember {
		int type;
		value_t v;
	};

	struct TagA {
		constexpr std::size_t operator( )( int tag ) const {
			return static_cast<std::size_t>( tag );
		}
		int operator( )( TwoTags const &v ) const {
			return static_cast<int>( v.a.index( ) );
		}
	};

	struct TagB {
		constexpr std::size_t operator( )( int tag ) const {
			return static_cast<std::size_t>( tag );
		}
		int operator( )( TwoTags const &v ) const {
			return static_cast<int>( v.b.index( ) );
		}
	};

	struct SharedSwitcher {
		constexpr std::size_t operator( )( int tag ) const {
			return static_cast<std::size_t>( tag );
		}
		int operator( )( SharedTag const &v ) const {
			return static_cast<int>( v.a.index( ) );
		}
	};

	struct MemberSwitcher {
		[[maybe_unused]] constexpr std::size_t operator( )( int tag ) const {
			return static_cast<std::size_t>( tag );
		}
		[[maybe_unused]] int operator( )( TagIsMember const &v ) const {
			return static_cast<int>( v.v.index( ) );
		}
	};

	/// Mapped from the elements of a JSON array
	struct Ordered {
		int a;
		int b;
	};

	using timepoint_t = std::chrono::time_point<std::chrono::system_clock,
	                                            std::chrono::milliseconds>;
} // namespace

namespace daw::json {
	template<>
	struct json_data_contract<TwoTags> {
		static constexpr char a[] = "a";
		static constexpr char b[] = "b";
		static constexpr char ta[] = "ta";
		static constexpr char tb[] = "tb";
		using type = json_member_list<
		  json_tagged_variant<a, value_t, json_number<ta, int>, TagA>,
		  json_tagged_variant<b, value_t, json_number<tb, int>, TagB>>;

		static auto to_json_data( TwoTags const &v ) {
			return std::forward_as_tuple( v.a, v.b );
		}
	};

	template<>
	struct json_data_contract<SharedTag> {
		static constexpr char a[] = "a";
		static constexpr char b[] = "b";
		static constexpr char t[] = "t";
		using type = json_member_list<
		  json_tagged_variant<a, value_t, json_number<t, int>, SharedSwitcher>,
		  json_tagged_variant<b, value_t, json_number<t, int>, SharedSwitcher>>;

		static auto to_json_data( SharedTag const &v ) {
			return std::forward_as_tuple( v.a, v.b );
		}
	};

	template<>
	struct json_data_contract<TagIsMember> {
		static constexpr char type_name[] = "type";
		static constexpr char v[] = "v";
		using type = json_member_list<
		  json_number<type_name, int>,
		  json_tagged_variant<v, value_t, json_number<type_name, int>,
			                    MemberSwitcher>>;
	};

	template<>
	struct json_data_contract<Ordered> {
		using type = json_tuple_member_list<int, int>;
	};
} // namespace daw::json

namespace {
	using namespace daw::json;

	void expect( std::string const &actual, std::string const &expected,
	             char const *what ) {
		if( actual != expected ) {
			std::cerr << what << "\n  got:      " << actual
			          << "\n  expected: " << expected << '\n';
		}
		daw_ensure( actual == expected );
	}

	void writer( ) {
		// Whatever is left open is closed when the writer finishes, and a key
		// with no value gets null
		std::string open;
		{
			auto w = json_writer( open );
			w.open_array( );
			w.write_value( 1 );
			w.open_object( );
			w.add_key( "k" );
		}
		expect( open, R"([1,{"k":null}])", "writer closes open containers" );

		std::string key_only;
		{
			auto w = json_writer( key_only );
			w.open_object( );
			w.add_key( "k" );
			w.close_object( );
		}
		expect( key_only, R"({"k":null})", "writer key without value" );

		std::string after_reset;
		{
			auto w = json_writer( after_reset );
			w.open_object( );
			w.reset( );
			w.open_array( );
			w.close_array( );
		}
		expect( after_reset, "{}[]", "writer reset closes and starts again" );
	}

	void tag_members( ) {
		// Tags are written first, each once, separated by commas
		auto const two = TwoTags{ 1, std::string( "x" ) };
		expect( to_json( two ), R"({"ta":0,"tb":1,"a":1,"b":"x"})", "two tags" );
		auto const two_back = from_json<TwoTags>( to_json( two ) );
		daw_ensure( two_back.a == two.a and two_back.b == two.b );

		auto const shared = SharedTag{ 1, 2 };
		expect( to_json( shared ), R"({"t":0,"a":1,"b":2})", "shared tag" );
		auto const shared_back = from_json<SharedTag>( to_json( shared ) );
		daw_ensure( shared_back.a == shared.a and shared_back.b == shared.b );
	}

	void null_json_value( ) {
		expect( to_json( json_value( "null" ) ), "null", "null json_value" );
		expect( to_json( json_value( "[1,null]" ) ),
		        "[1,null]",
		        "array with null json_value" );
	}

	void short_years( ) {
		using date_t = json_date_no_name<timepoint_t>;
		// Years under 1000 are written with 4 digits and read back the same
		for( std::string const date : { "0000-01-01T00:00:00Z",
		                                "0001-02-03T04:05:06Z",
		                                "0099-06-01T00:00:00Z",
		                                "0999-12-31T23:59:59Z",
		                                "1000-01-01T00:00:00Z" } ) {
			auto const json = '"' + date + '"';
			auto const value = from_json<date_t>( json );
			expect( to_json<date_t>( value ), json, "short year" );
		}
	}

	/// ISO 8601 years are 4 digits, or a sign and at least 4 digits in the
	/// expanded form.  Years past 9999 are written with a '+'
	void year_forms( ) {
		using date_t = json_date_no_name<timepoint_t>;
		auto const written = []( std::string const &date ) {
			return to_json<date_t>( from_json<date_t>( '"' + date + '"' ) );
		};
		expect( written( "+2023-01-01T00:00:00Z" ),
		        R"("2023-01-01T00:00:00Z")",
		        "+2023" );
		expect( written( "-0001-01-01T00:00:00Z" ),
		        R"("-0001-01-01T00:00:00Z")",
		        "-0001" );
		expect( written( "+12023-01-01T00:00:00Z" ),
		        R"("+12023-01-01T00:00:00Z")",
		        "+12023" );
		expect( written( "-12023-01-01T00:00:00Z" ),
		        R"("-12023-01-01T00:00:00Z")",
		        "-12023" );
		expect( written( "+120230101T000000Z" ),
		        R"("+12023-01-01T00:00:00Z")",
		        "+12023 basic format" );
		auto const back = from_json<date_t>( written( "+12023-01-01T00:00:00Z" ) );
		daw_ensure( back == from_json<date_t>( R"("+12023-01-01T00:00:00Z")" ) );
#if defined( DAW_USE_EXCEPTIONS )
		for( std::string const date : { "-1-01-01T00:00:00Z",
		                                "12023-01-01T00:00:00Z",
		                                "99-06-01T00:00:00Z",
		                                "023-01-01T00:00:00Z",
		                                "+023-01-01T00:00:00Z",
		                                "-01-01T00:00:00Z" } ) {
			bool rejected = false;
			try {
				(void)from_json<date_t>( '"' + date + '"' );
			} catch( json_exception const &jex ) {
				rejected = jex.reason_type( ) == ErrorReason::InvalidTimestamp;
			}
			if( not rejected ) {
				std::cerr << "accepted " << date << '\n';
			}
			daw_ensure( rejected );
		}
#endif
	}

	template<typename Iterator>
	void compare_with_end( Iterator const &it ) {
		auto const end = Iterator( );
		daw_ensure( end == end and not( end != end ) );
		daw_ensure( not( it == end ) and not( end == it ) );
		daw_ensure( it != end and end != it );
		daw_ensure( it == it and not( it != it ) );
	}

	void iterator_comparisons( ) {
		compare_with_end( json_array_iterator<int>( "[1,2]" ) );
		compare_with_end( json_lines_iterator( "{}\n{}" ) );
	}

	void type_names( ) {
		expect( std::string( to_string( JsonBaseParseTypes::Number ) ),
		        "Number",
		        "Number" );
		expect(
		  std::string( to_string( JsonBaseParseTypes::Bool ) ), "Bool", "Bool" );
		expect( std::string( to_string( JsonBaseParseTypes::String ) ),
		        "String",
		        "String" );
		expect(
		  std::string( to_string( JsonBaseParseTypes::Class ) ), "Class", "Class" );
		expect(
		  std::string( to_string( JsonBaseParseTypes::Array ) ), "Array", "Array" );
		expect(
		  std::string( to_string( JsonBaseParseTypes::Null ) ), "Null", "Null" );
		expect(
		  std::string( to_string( JsonBaseParseTypes::None ) ), "None", "None" );
	}

	void scientific_precision( ) {
		using sci3 =
		  json_fp_no_name<double, options::FPOutputFormat::Scientific, 3>;
		// Shortest digits with no '.' still get the requested places
		expect( to_json<sci3>( 1e300 ), "1.000e300", "1e300" );
		expect( to_json<sci3>( -2.0 ), "-2.000e0", "-2" );
		expect( to_json<sci3>( 1.5e-7 ), "1.500e-7", "1.5e-7" );
	}

	/// Elements past the mapped ones are skipped one at a time, so one that
	/// is an array does not take the next value with it
	void extra_array_elements( ) {
		using pair_t = std::tuple<int, int>;
		for( std::string const extra :
		     { "", ",3", ",[3,{}]", R"(,{"x":[1]},[[]])", ",", ",[3]," } ) {
			auto const doc = "[[1,2" + extra + "],[7,8]]";
			auto const tuples = from_json<std::vector<pair_t>>( doc );
			daw_ensure( tuples.size( ) == 2 and std::get<1>( tuples[1] ) == 8 );
			auto const unchecked = from_json<std::vector<pair_t>>(
			  doc, options::parse_flags<options::CheckedParseMode::no> );
			daw_ensure( unchecked.size( ) == 2 and
			            std::get<1>( unchecked[1] ) == 8 );
			auto const ordered = from_json<std::vector<Ordered>>( doc );
			daw_ensure( ordered.size( ) == 2 and ordered[1].b == 8 );
		}
#if defined( DAW_USE_EXCEPTIONS )
		for( std::string const doc :
		     { "[[1,2,[3]", "[[1,2,,]]", "[[1,2,,3]]", "[[1,2 3]]" } ) {
			auto const rejects = [&]( auto parse ) {
				try {
					parse( );
				} catch( json_exception const & ) { return true; }
				return false;
			};
			daw_ensure( rejects( [&] {
				(void)from_json<std::vector<pair_t>>( doc );
			} ) );
			daw_ensure( rejects( [&] {
				(void)from_json<std::vector<Ordered>>( doc );
			} ) );
		}
#endif
	}

	void schema_tag_member( ) {
		// The tag is a member too, so it is listed once
		auto const schema = to_json_schema<TagIsMember>( "id", "t" );
		expect( schema,
		        R"({"$schema":"https://json-schema.org/draft/2020-12/schema",)"
		        R"("$id":"id","title":"t","type":"object","properties":{)"
		        R"("type":{"type":"integer"},"v":{"oneOf":[{"type":"integer"},)"
		        R"({"type":"string"}]}},"required":["type","v"],)"
		        R"("dependencies":{"v":["type"]}})",
		        "schema with tag member" );
	}
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	writer( );
	tag_members( );
	null_json_value( );
	short_years( );
	year_forms( );
	iterator_comparisons( );
	type_names( );
	scientific_precision( );
	schema_tag_member( );
	extra_array_elements( );
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

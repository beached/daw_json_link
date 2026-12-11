// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
//  Covers options::JsonCustomTypes::String (the json_custom default) and
//  ::Literal, mirroring the examples in docs/cookbook/custom_types.md.  Only
//  ::Any had a test (custom_optional_number_test.cpp) prior to this.
//

#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <iterator>

#include <string>
#include <string_view>

struct Identifier {
	int value;
};

struct IdentifierFromJson {
	Identifier operator( )( std::string_view sv ) const {
		return Identifier{ std::stoi( std::string( sv ) ) };
	}
};

struct IdentifierToJson {
	std::string operator( )( Identifier const &id ) const {
		return std::to_string( id.value );
	}
};

// The converter of a Literal sees each kind of literal as its text
struct RawLiteral {
	std::string text;
};

struct RawLiteralFromJson {
	RawLiteral operator( )( std::string_view sv ) const {
		return RawLiteral{ std::string( sv ) };
	}
};

struct RawLiteralToJson {
	std::string operator( )( RawLiteral const &r ) const {
		return r.text;
	}
};

struct TwoLiterals {
	RawLiteral a;
	RawLiteral b;
};

namespace daw::json {
	template<>
	struct json_data_contract<TwoLiterals> {
		static constexpr char a[] = "a";
		static constexpr char b[] = "b";
		using literal_opt =
		  daw::constant<options::json_custom_opt( options::JsonCustomTypes::Literal )>;
		using type = json_member_list<
		  json_custom<a, RawLiteral, RawLiteralFromJson, RawLiteralToJson,
		              literal_opt::value>,
		  json_custom<b, RawLiteral, RawLiteralFromJson, RawLiteralToJson,
		              literal_opt::value>>;
	};
} // namespace daw::json

struct TwoAny {
	RawLiteral a;
	RawLiteral b;
};

namespace daw::json {
	template<>
	struct json_data_contract<TwoAny> {
		static constexpr char a[] = "a";
		static constexpr char b[] = "b";
		using any_opt =
		  daw::constant<options::json_custom_opt( options::JsonCustomTypes::Any )>;
		using type = json_member_list<
		  json_custom<a, RawLiteral, RawLiteralFromJson, RawLiteralToJson,
		              any_opt::value>,
		  json_custom<b, RawLiteral, RawLiteralFromJson, RawLiteralToJson,
		              any_opt::value>>;
	};
} // namespace daw::json

static void literal_text( ) {
	using namespace daw::json;
	using raw_literal_json =
	  json_custom_no_name<RawLiteral, RawLiteralFromJson, RawLiteralToJson,
	                      options::json_custom_opt( options::JsonCustomTypes::Literal )>;
	constexpr std::string_view literals[] = {
	  "true", "false", "null", "-1", "0", "1", "2", "3", "4",
	  "5.5",  "6",     "7",    "8",  "9e2" };
	std::string array = "[";
	for( auto lit : literals ) {
		daw_ensure( from_json<raw_literal_json>( lit ).text == lit );
		array += std::string( lit ) + ", ";
	}
	array += "null ]";
	auto const values = from_json_array<raw_literal_json>( array );
	daw_ensure( values.size( ) == std::size( literals ) + 1 );
	for( std::size_t n = 0; n < std::size( literals ); ++n ) {
		daw_ensure( values[n].text == literals[n] );
	}
	daw_ensure( values.back( ).text == "null" );

	auto const two = from_json<TwoLiterals>( R"({"a":null,"b":true})" );
	daw_ensure( two.a.text == "null" and two.b.text == "true" );
	// "b" comes first, so it is skipped and parsed after "a"
	auto const reversed = from_json<TwoLiterals>( R"({"b":null,"a":-0})" );
	daw_ensure( reversed.a.text == "-0" and reversed.b.text == "null" );

	// Any is given an empty string for null, in order and out of order
	using raw_any_json =
	  json_custom_no_name<RawLiteral, RawLiteralFromJson, RawLiteralToJson,
	                      options::json_custom_opt( options::JsonCustomTypes::Any )>;
	auto const anys = from_json_array<raw_any_json>( R"([null,{"x":null},"s"])" );
	daw_ensure( anys.size( ) == 3 and anys[0].text.empty( ) and
	            anys[1].text == R"({"x":null})" and anys[2].text == R"("s")" );
	auto const any_reversed = from_json<TwoAny>( R"({"b":null,"a":[1]})" );
	daw_ensure( any_reversed.a.text == "[1]" and any_reversed.b.text.empty( ) );
	daw_ensure( from_json<TwoAny>( R"({"a":null,"b":2})" ).a.text.empty( ) );
#if defined( DAW_USE_EXCEPTIONS )
	auto const error = []( std::string_view json ) {
		try {
			(void)from_json_array<raw_literal_json>( json );
		} catch( json_exception const &jex ) { return jex.reason_type( ); }
		return ErrorReason::Unknown;
	};
	daw_ensure( error( "[x]" ) == ErrorReason::InvalidStartOfValue );
	daw_ensure( error( std::string_view( "[\0]", 3 ) ) ==
	            ErrorReason::InvalidStartOfValue );
	daw_ensure( error( "[tru]" ) == ErrorReason::InvalidTrue );
	daw_ensure( error( "[nul]" ) == ErrorReason::InvalidNull );
	daw_ensure( error( "[-]" ) == ErrorReason::InvalidNumber );
	// Numbers are spelled as JSON spells them
	daw_ensure( error( "[+1]" ) == ErrorReason::InvalidNumber );
	daw_ensure( error( "[01]" ) == ErrorReason::InvalidNumber );
	daw_ensure( error( "[-01]" ) == ErrorReason::InvalidNumber );
	daw_ensure( error( "[00]" ) == ErrorReason::InvalidNumber );
	daw_ensure( error( "[-+1]" ) == ErrorReason::InvalidNumber );
	// A non-nullable member that is absent is still an error, null is not
	auto const missing = [] {
		try {
			(void)from_json<TwoLiterals>( R"({"b":null})" );
		} catch( json_exception const &jex ) { return jex.reason_type( ); }
		return ErrorReason::Unknown;
	};
	daw_ensure( missing( ) == ErrorReason::MemberNotFound );
#endif
}

int main( ) {
	using namespace daw::json;

	// JsonCustomTypes::String (the default): the member is a JSON string, and
	// the converter sees/produces the contents without quotes.
	{
		using identifier_json =
		  json_custom_no_name<Identifier, IdentifierFromJson, IdentifierToJson>;
		auto const id = from_json<identifier_json>( R"("42")" );
		daw_ensure( id.value == 42 );
		daw_ensure( to_json<identifier_json>( id ) == R"("42")" );
	}
	// Same, with the option spelled out explicitly.
	{
		using identifier_json = json_custom_no_name<
		  Identifier, IdentifierFromJson, IdentifierToJson,
		  options::json_custom_opt( options::JsonCustomTypes::String )>;
		auto const id = from_json<identifier_json>( R"("42")" );
		daw_ensure( id.value == 42 );
		daw_ensure( to_json<identifier_json>( id ) == R"("42")" );
	}

	// JsonCustomTypes::Literal: the member is an unquoted JSON literal
	// (number/bool/null), and the converter sees/produces it without quotes.
	{
		using identifier_literal_json =
		  json_custom_lit_no_name<Identifier, IdentifierFromJson, IdentifierToJson>;
		auto const id = from_json<identifier_literal_json>( "42" );
		daw_ensure( id.value == 42 );
		daw_ensure( to_json<identifier_literal_json>( id ) == "42" );
	}
	// Same, with the option spelled out explicitly.
	{
		using identifier_literal_json = json_custom_no_name<
		  Identifier, IdentifierFromJson, IdentifierToJson,
		  options::json_custom_opt( options::JsonCustomTypes::Literal )>;
		auto const id = from_json<identifier_literal_json>( "42" );
		daw_ensure( id.value == 42 );
		daw_ensure( to_json<identifier_literal_json>( id ) == "42" );
	}
	literal_text( );
}

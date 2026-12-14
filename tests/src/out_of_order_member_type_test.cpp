// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// A member that is found out of order, or after a missing member, has its
// value skipped and parsed later.  That value must still be the JSON type of
// the member, and is checked as when the member is in order
// https://github.com/beached/daw_json_link/issues/508
// https://github.com/beached/daw_json_link/issues/511

#include <daw/json/daw_json_link.h>

#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

struct Strings {
	std::optional<double> n;
	std::optional<std::string> s;
};

// first is declared first and comes last in the documents, so the other
// members are parsed from their skipped values
struct Literals {
	std::string first;
	bool b;
	int i;
	double r;
};

// The literals must be quoted
struct QuotedLiterals {
	std::string first;
	bool b;
	int i;
};

struct Containers {
	std::string first;
	std::vector<int> v;
	std::map<std::string, int> m;
	std::tuple<int, int> t;
};

struct Raw {
	std::string first;
	std::string_view raw;
};

namespace daw::json {
	template<>
	struct json_data_contract<Strings> {
		static constexpr char const n[] = "n";
		static constexpr char const s[] = "s";
		using type =
		  json_member_list<json_number_null<n, std::optional<double>>,
			                 json_string_null<s, std::optional<std::string>>>;
	};

	template<>
	struct json_data_contract<Literals> {
		static constexpr char const first[] = "first";
		static constexpr char const b[] = "b";
		static constexpr char const i[] = "i";
		static constexpr char const r[] = "r";
		using type = json_member_list<json_string<first>, json_bool<b>,
		                              json_number<i, int>, json_number<r>>;
	};

	template<>
	struct json_data_contract<QuotedLiterals> {
		static constexpr char const first[] = "first";
		static constexpr char const b[] = "b";
		static constexpr char const i[] = "i";
		using type = json_member_list<
		  json_string<first>,
		  json_bool<b, bool,
			          options::bool_opt( options::LiteralAsStringOpt::Always )>,
		  json_number<i, int,
			            options::number_opt( options::LiteralAsStringOpt::Always )>>;
	};

	template<>
	struct json_data_contract<::Containers> {
		static constexpr char const first[] = "first";
		static constexpr char const v[] = "v";
		static constexpr char const m[] = "m";
		static constexpr char const t[] = "t";
		using type = json_member_list<
		  json_string<first>, json_array<v, int>,
		  json_key_value<m, std::map<std::string, int>, int>,
		  json_tuple<t, std::tuple<int, int>>>;
	};

	template<>
	struct json_data_contract<Raw> {
		static constexpr char const first[] = "first";
		static constexpr char const raw[] = "raw";
		using type = json_member_list<json_string<first>,
		                              json_raw<raw, std::string_view>>;
	};
} // namespace daw::json

// Parse from an exact size heap buffer, so a sanitizer sees any read past the
// end of the document
template<typename T>
T parse( std::string_view json_doc ) {
	auto buff = std::make_unique<char[]>( json_doc.size( ) );
	std::memcpy( buff.get( ), json_doc.data( ), json_doc.size( ) );
	return daw::json::from_json<T>(
	  std::string_view( buff.get( ), json_doc.size( ) ) );
}

template<typename T>
void expect_error( std::string_view json_doc,
                   daw::json::ErrorReason expected_reason ) {
	bool has_error = false;
	try {
		(void)parse<T>( json_doc );
	} catch( daw::json::json_exception const &e ) {
		has_error = e.reason_type( ) == expected_reason;
	}
	daw_ensure( has_error );
}

int main( ) {
	using daw::json::ErrorReason;
	// "s" is parsed after "n" is found to be missing, or after "n" when it
	// comes later, so its value is skipped first
	daw_ensure( parse<Strings>( R"({"s":"ok"})" ).s == "ok" );
	daw_ensure( parse<Strings>( R"({"s":"","n":1})" ).s == "" );
	daw_ensure( parse<Strings>( R"({"s":"a\"b","n":1})" ).s == "a\"b" );
	daw_ensure( parse<Strings>( R"({"s":"\"x","n":1})" ).s == "\"x" );
	daw_ensure( not parse<Strings>( R"({"s":null,"n":1})" ).s );

#if defined( DAW_USE_EXCEPTIONS )
	expect_error<Strings>( R"({"s":8760})", ErrorReason::InvalidString );
	expect_error<Strings>( R"({"s":8760   })", ErrorReason::InvalidString );
	expect_error<Strings>( R"({"s":8760,"n":1})", ErrorReason::InvalidString );
	expect_error<Strings>( R"({"s":true})", ErrorReason::InvalidString );
	expect_error<Strings>( R"({"s":[1,2],"n":1})", ErrorReason::InvalidString );
	expect_error<Strings>( R"({"s":{"a":"b"},"n":1})",
	                       ErrorReason::InvalidString );
#endif
	// Bool must be exactly true or false, and numbers and bools are only
	// quoted when their LiteralAsStringOpt allows it
	auto lit = parse<Literals>( R"({"b":true,"i":5,"r":1.5,"first":"x"})" );
	daw_ensure( lit.b and lit.i == 5 and lit.r == 1.5 );
	daw_ensure(
	  not parse<Literals>( R"({"b":false,"i":5,"r":1,"first":"x"})" ).b );

#if defined( DAW_USE_EXCEPTIONS )
	expect_error<Literals>( R"({"b":"tx","i":5,"r":1,"first":"x"})",
	                        ErrorReason::InvalidLiteral );
	expect_error<Literals>( R"({"b":"fx","i":5,"r":1,"first":"x"})",
	                        ErrorReason::InvalidLiteral );
	expect_error<Literals>( R"({"b":"true","i":5,"r":1,"first":"x"})",
	                        ErrorReason::InvalidLiteral );
	expect_error<Literals>( R"({"b":true,"i":"5","r":1,"first":"x"})",
	                        ErrorReason::InvalidNumberStart );
	expect_error<Literals>( R"({"b":true,"i":5,"r":"1.5","first":"x"})",
	                        ErrorReason::InvalidNumberStart );
	expect_error<Literals>( R"({"b":true,"i":1.5,"r":1,"first":"x"})",
	                        ErrorReason::InvalidNumber );
	expect_error<Literals>( R"({"b":true,"i":1e2,"r":1,"first":"x"})",
	                        ErrorReason::InvalidNumber );
	expect_error<Literals>( R"({"b":true,"i":5,"r":"0.1","first":"x"})",
	                        ErrorReason::InvalidNumberStart );
	expect_error<Literals>( R"({"b":true,"i":5,"r":"-Infinity","first":"x"})",
	                        ErrorReason::InvalidNumberStart );
#endif
	auto quoted = parse<QuotedLiterals>( R"({"b":"true","i":"5","first":"x"})" );
	daw_ensure( quoted.b and quoted.i == 5 );
#if defined( DAW_USE_EXCEPTIONS )
	// The same reason as when they are in order
	expect_error<QuotedLiterals>( R"({"b":true,"i":"5","first":"x"})",
	                              ErrorReason::InvalidNumberUnexpectedQuoting );
	expect_error<QuotedLiterals>( R"({"b":"true","i":5,"first":"x"})",
	                              ErrorReason::InvalidNumberUnexpectedQuoting );
#endif

	auto containers =
	  parse<Containers>( R"({"v":[1,2],"m":{"a":1},"t":[3,4],"first":"x"})" );
	daw_ensure( containers.v == std::vector<int>{ 1, 2 } );
	daw_ensure( containers.m.at( "a" ) == 1 );
	daw_ensure( containers.t == std::tuple<int, int>{ 3, 4 } );
#if defined( DAW_USE_EXCEPTIONS )
	// A string holding JSON text is not an array, object or tuple
	expect_error<Containers>(
	  R"({"v":"[1,2]","m":{"a":1},"t":[3,4],"first":"x"})",
	  ErrorReason::InvalidArrayStart );
	expect_error<Containers>(
	  R"({"v":[1,2],"m":"{\"a\":1}","t":[3,4],"first":"x"})",
	  ErrorReason::ExpectedKeyValueToStartWithBrace );
	expect_error<Containers>(
	  R"({"v":[1,2],"m":{"a":1},"t":"[3,4]","first":"x"})",
	  ErrorReason::InvalidArrayStart );
#endif

	// A raw member keeps the quotes of a string.  It refers to the document, so
	// that is kept for the comparison
	std::string const raw_string = R"({"raw":"abc","first":"x"})";
	daw_ensure( daw::json::from_json<Raw>( raw_string ).raw == R"("abc")" );
	std::string const raw_array = R"({"raw":[1],"first":"x"})";
	daw_ensure( daw::json::from_json<Raw>( raw_array ).raw == "[1]" );
}

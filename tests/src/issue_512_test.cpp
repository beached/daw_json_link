// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Tokens that are not valid JSON are not accepted in checked mode: a number
// that is only "-" or ends in ".", a \u escape with a non hex digit, and a
// surrogate that is not part of a pair
// https://github.com/beached/daw_json_link/issues/512

#include <daw/json/daw_json_link.h>

#include <string>
#include <string_view>

struct S {
	std::string s;
	double r;
	int i;
};

namespace daw::json {
	template<>
	struct json_data_contract<S> {
		static constexpr char const s[] = "s";
		static constexpr char const r[] = "r";
		static constexpr char const i[] = "i";
		using type =
		  json_member_list<json_string<s>, json_number<r>, json_number<i, int>>;
	};
} // namespace daw::json

#if defined( DAW_USE_EXCEPTIONS )
void expect_error( std::string_view json_doc,
                   daw::json::ErrorReason expected_reason ) {
	bool has_error = false;
	try {
		(void)daw::json::from_json<S>( json_doc );
	} catch( daw::json::json_exception const &e ) {
		has_error = e.reason_type( ) == expected_reason;
	}
	daw_ensure( has_error );
}
#endif

int main( ) {
	// Valid escapes, including a surrogate pair, still parse
	daw_ensure( daw::json::from_json<S>( R"({"s":"é","r":1,"i":1})" ).s ==
	            "\xc3\xa9" );
	daw_ensure(
	  daw::json::from_json<S>( R"({"s":"𐀀","r":1,"i":1})" ).s ==
	  "\xf0\x90\x80\x80" );

#if defined( DAW_USE_EXCEPTIONS )
	using daw::json::ErrorReason;
	expect_error( R"({"s":"a","r":-,"i":1})", ErrorReason::InvalidNumber );
	expect_error( R"({"s":"a","r":1.,"i":1})", ErrorReason::InvalidNumber );
	expect_error( R"({"s":"a","r":1,"i":-})", ErrorReason::InvalidNumber );

	// A \u escape needs four hex digits
	expect_error( R"({"s":"\u12G4","r":1,"i":1})", ErrorReason::InvalidUTFEscape );
	expect_error( R"({"s":"\uG234","r":1,"i":1})", ErrorReason::InvalidUTFEscape );
	expect_error( R"({"s":"\u123g","r":1,"i":1})", ErrorReason::InvalidUTFEscape );

	// A surrogate must be a high one followed by a low one
	expect_error( R"({"s":"\udc00","r":1,"i":1})", ErrorReason::InvalidUTFEscape );
	expect_error( R"({"s":"\udfff","r":1,"i":1})", ErrorReason::InvalidUTFEscape );
	expect_error( R"({"s":"\udc00\udc00","r":1,"i":1})",
	              ErrorReason::InvalidUTFEscape );
	expect_error( R"({"s":"\ud800x","r":1,"i":1})", ErrorReason::InvalidUTFEscape );
#endif
}

// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// A document that is not zero terminated and ends right after a number must
// not be read past its end
// https://github.com/beached/daw_json_link/issues/509

#include <daw/json/daw_json_link.h>

#include <cstring>
#include <memory>
#include <string_view>

struct Real {
	double x;
};

struct Signed {
	int x;
};

struct Unsigned {
	unsigned x;
};

namespace daw::json {
	template<>
	struct json_data_contract<Real> {
		static constexpr char const x[] = "x";
		using type = json_member_list<json_number<x, double>>;
	};

	template<>
	struct json_data_contract<Signed> {
		static constexpr char const x[] = "x";
		using type = json_member_list<json_number<x, int>>;
	};

	template<>
	struct json_data_contract<Unsigned> {
		static constexpr char const x[] = "x";
		using type = json_member_list<json_number<x, unsigned>>;
	};
} // namespace daw::json

// Parse from an exact size heap buffer that is not zero terminated, so a
// sanitizer sees any read past the end of the document
template<typename T>
T parse( std::string_view json_doc ) {
	auto buff = std::make_unique<char[]>( json_doc.size( ) );
	std::memcpy( buff.get( ), json_doc.data( ), json_doc.size( ) );
	return daw::json::from_json<T>(
	  std::string_view( buff.get( ), json_doc.size( ) ) );
}

#if defined( DAW_USE_EXCEPTIONS )
template<typename T>
void expect_error( std::string_view json_doc ) {
	bool has_error = false;
	try {
		(void)parse<T>( json_doc );
	} catch( daw::json::json_exception const &e ) {
		has_error =
		  e.reason_type( ) == daw::json::ErrorReason::UnexpectedEndOfData;
	}
	daw_ensure( has_error );
}
#endif

int main( ) {
	daw_ensure( parse<Real>( R"({"x": 5})" ).x == 5.0 );
	daw_ensure( parse<Signed>( R"({"x": -5})" ).x == -5 );
	daw_ensure( parse<Unsigned>( R"({"x": 5})" ).x == 5U );

#if defined( DAW_USE_EXCEPTIONS )
	// The document ends after the number
	expect_error<Real>( R"({"x": 5)" );
	expect_error<Real>( R"({"x": 5.25)" );
	expect_error<Real>( R"({"x": 5e3)" );
	expect_error<Signed>( R"({"x": -5)" );
	expect_error<Unsigned>( R"({"x": 5)" );
#endif
}

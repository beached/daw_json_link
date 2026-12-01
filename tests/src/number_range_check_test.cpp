// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// JsonRangeCheck::CheckForNarrowing on integers
// https://github.com/beached/daw_json_link/issues/510

#include <daw/json/daw_json_link.h>

#include <cstdint>
#include <string>
#include <string_view>

template<typename Int>
using checked = daw::json::json_number_no_name<
  Int, daw::json::options::number_opt(
         daw::json::options::JsonRangeCheck::CheckForNarrowing )>;

// "f" is declared first and comes last in the documents, so "a" is skipped
// and parsed from its known range
struct OutOfOrder {
	std::string_view f;
	int a;
};

namespace daw::json {
	template<>
	struct json_data_contract<OutOfOrder> {
		static constexpr char const f[] = "f";
		static constexpr char const a[] = "a";
		using type = json_member_list<
		  json_string_raw<f, std::string_view>,
		  json_number<a, int,
		              options::number_opt( options::JsonRangeCheck::CheckForNarrowing )>>;
	};
} // namespace daw::json

template<typename Int>
Int parse( std::string_view json_doc ) {
	return daw::json::from_json<checked<Int>>( json_doc );
}

int parse_out_of_order( std::string_view value ) {
	auto const json_doc = R"({"a":)" + std::string( value ) + R"(,"f":""})";
	return daw::json::from_json<OutOfOrder>( json_doc ).a;
}

#if defined( DAW_USE_EXCEPTIONS )
template<typename Parse>
void expect_out_of_range( Parse const &parse_value ) {
	bool is_out_of_range = false;
	try {
		(void)parse_value( );
	} catch( daw::json::json_exception const &e ) {
		is_out_of_range =
		  e.reason_type( ) == daw::json::ErrorReason::NumberOutOfRange;
	} catch( std::exception const &e ) {
		(void)e;
		is_out_of_range = false;
	}
	daw_ensure( is_out_of_range );
}

template<typename Int>
void expect_error( std::string_view json_doc ) {
	expect_out_of_range( [&] { return parse<Int>( json_doc ); } );
}

void expect_error_out_of_order( std::string_view value ) {
	expect_out_of_range( [&] { return parse_out_of_order( value ); } );
}
#endif

int main( ) {
	daw_ensure( parse<unsigned char>( "142" ) == 142 );
	daw_ensure( parse<unsigned char>( "255" ) == 255 );
	daw_ensure( parse<signed char>( "127" ) == 127 );
	daw_ensure( parse<signed char>( "-127" ) == -127 );
	daw_ensure( parse<signed char>( "-128" ) == -128 );
	daw_ensure( parse<std::int32_t>( "2147483647" ) == INT32_MAX );
	daw_ensure( parse<std::int32_t>( "-2147483647" ) == -INT32_MAX );
	daw_ensure( parse<std::int32_t>( "-2147483648" ) == INT32_MIN );

	daw_ensure( parse<std::int64_t>( "9223372036854775807" ) == INT64_MAX );
	daw_ensure( parse<std::int64_t>( "-9223372036854775808" ) == INT64_MIN );
	daw_ensure( parse<std::uint64_t>( "18446744073709551615" ) == UINT64_MAX );
	daw_ensure( parse<std::uint64_t>( "10000000000000000000" ) ==
	            10000000000000000000ULL );

	daw_ensure( parse_out_of_order( "2147483647" ) == INT32_MAX );
	daw_ensure( parse_out_of_order( "-2147483648" ) == INT32_MIN );

#if defined( DAW_USE_EXCEPTIONS )
	expect_error<unsigned char>( "256" );
	expect_error<unsigned char>( "257" );
	expect_error<signed char>( "128" );
	expect_error<signed char>( "-129" );
	expect_error<std::int32_t>( "2147483648" );
	expect_error<std::int32_t>( "-2147483649" );
	expect_error<std::int32_t>( "4294967296" );
	expect_error<std::int32_t>( "18446744073709551617" );
	expect_error<std::int64_t>( "9223372036854775808" );
	expect_error<std::int64_t>( "-9223372036854775809" );
	expect_error<std::uint64_t>( "18446744073709551616" );
	expect_error<std::uint64_t>( "30000000000000000000" );
	expect_error<std::uint64_t>( "99999999999999999999" );
	expect_error<std::uint64_t>( "100000000000000000000" );

	// The values from the issue, when the member is out of order
	expect_error_out_of_order( "2147483648" );
	expect_error_out_of_order( "-2147483649" );
	expect_error_out_of_order( "4294967296" );
	expect_error_out_of_order( "18446744073709551617" );
#endif
}

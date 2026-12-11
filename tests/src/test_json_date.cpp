// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <chrono>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <type_traits>

using timestamp_t =
  std::chrono::time_point<std::chrono::system_clock, std::chrono::milliseconds>;

struct Date {
	timestamp_t timestamp;
};

namespace daw::json {
	template<>
	struct json_data_contract<Date> {
		static constexpr char const timestamp[] = "timestamp";
		using type = json_member_list<json_date<timestamp, timestamp_t>>;

		static constexpr auto to_json_data( Date const &d ) {
			return std::forward_as_tuple( d.timestamp );
		}
	};
} // namespace daw::json
static_assert( daw::json::from_json<Date>(
                 R"json({"timestamp":"2024-09-02T01:14:54Z"})json" )
                 .timestamp ==
               daw::json::datetime::civil_to_time_point( 2024, 9, 2, 1, 14, 54,
                                                         0 ) );

struct NullableDate {
	std::optional<timestamp_t> timestamp;
};

namespace daw::json {
	template<>
	struct json_data_contract<NullableDate> {
		static constexpr char const timestamp[] = "timestamp";
		using type =
		  json_member_list<json_date_null<timestamp, std::optional<timestamp_t>>>;

		static constexpr auto to_json_data( NullableDate const &d ) {
			return std::forward_as_tuple( d.timestamp );
		}
	};
} // namespace daw::json
static_assert(
  not daw::json::from_json<NullableDate>( R"json({})json" ).timestamp );

static_assert( daw::json::from_json<NullableDate>(
                 R"json({"timestamp":"2024-09-02T01:14:54Z"})json" )
                 .timestamp ==
               daw::json::datetime::civil_to_time_point( 2024, 9, 2, 1, 14, 54,
                                                         0 ) );

#if defined( DAW_HAS_INT128 )
template<typename Rep>
void test_wide_attosecond_duration( ) {
	if constexpr( std::is_arithmetic_v<Rep> ) {
		using wide_attoseconds = std::chrono::duration<Rep, std::atto>;
		using wide_timestamp_t =
		  std::chrono::time_point<std::chrono::system_clock, wide_attoseconds>;

		auto const parsed =
		  daw::json::from_json<daw::json::json_date_no_name<wide_timestamp_t>>(
		    R"json("1970-01-01T00:00:10.1234567890123456789Z")json" );
		auto const expected =
		  std::chrono::duration_cast<wide_attoseconds>(
		    std::chrono::seconds{ 10 } ) +
		  wide_attoseconds{ static_cast<Rep>( 123456789012345678LL ) };
		daw_ensure( parsed.time_since_epoch( ) == expected );

		auto const serialized =
		  daw::json::to_json<daw::json::json_date_no_name<wide_timestamp_t>>(
		    parsed );
		daw_ensure( serialized ==
		            R"json("1970-01-01T00:00:10.123456789012345678Z")json" );
	}
}
#endif

/// Offsets, the leap year rule, and the month and weekday names
void date_branches( ) {
	using daw::json::datetime::civil_to_time_point;
	auto const parse = []( std::string_view ts ) {
		return daw::json::from_json<daw::json::json_date_no_name<timestamp_t>>(
		  ts );
	};
	auto const no_offset = civil_to_time_point( 2024, 9, 2, 1, 14, 54, 0 );
	daw_ensure( parse( R"json("2024-09-02T01:14:54+00:00")json" ) ==
	            no_offset );
	daw_ensure( parse( R"json("2024-09-02T01:14:54-00:00")json" ) == no_offset );
	daw_ensure( parse( R"json("2024-09-02T01:14:54Z")json" ) == no_offset );
	// The basic format, a comma before the fraction, no seconds, no zone, and
	// an hours only offset
	daw_ensure( parse( R"json("20240902T011454Z")json" ) == no_offset );
	daw_ensure( parse( R"json("2024-09-02T01:14:54")json" ) == no_offset );
	daw_ensure( parse( R"json("20240902T041454+03")json" ) == no_offset );
	daw_ensure( parse( R"json("2024-09-02T04:14:54+03")json" ) == no_offset );
	daw_ensure( parse( R"json("20240902T034454+0230")json" ) == no_offset );
	daw_ensure( parse( R"json("2024-09-02T01:14Z")json" ) ==
	            civil_to_time_point( 2024, 9, 2, 1, 14, 0, 0 ) );
	daw_ensure( parse( R"json("20240902T0114Z")json" ) ==
	            civil_to_time_point( 2024, 9, 2, 1, 14, 0, 0 ) );
	daw_ensure( parse( R"json("2024-09-02T01:14:54,5Z")json" ) ==
	            parse( R"json("2024-09-02T01:14:54.5Z")json" ) );
	// Leap days: every 4 years, not every 100, but every 400
	daw_ensure( parse( R"json("2000-02-29T00:00:00Z")json" ) ==
	            civil_to_time_point( 2000, 2, 29, 0, 0, 0, 0 ) );
	daw_ensure( parse( R"json("2024-06-30T00:00:00Z")json" ) ==
	            civil_to_time_point( 2024, 6, 30, 0, 0, 0, 0 ) );

	// Output pads single digit fields and not two digit ones
	auto const write = []( timestamp_t tp ) {
		return daw::json::to_json<daw::json::json_date_no_name<timestamp_t>>( tp );
	};
	auto const two_digits = civil_to_time_point( 2023, 11, 25, 13, 14, 15, 0 );
	daw_ensure( write( two_digits ) == R"json("2023-11-25T13:14:15Z")json" );
	daw_ensure( parse( write( two_digits ) ) == two_digits );
	auto const one_digit = civil_to_time_point( 2023, 1, 2, 3, 4, 5, 0 );
	daw_ensure( write( one_digit ) == R"json("2023-01-02T03:04:05Z")json" );
	daw_ensure( parse( write( one_digit ) ) == one_digit );

	for( unsigned m = 1; m <= 12; ++m ) {
		daw_ensure( daw::json::datetime::parse_short_month(
		              daw::json::datetime::month_short_name( m ) ) == m );
	}
	// 1970-01-04 was a Sunday, and so was 1969-12-28, before the epoch
	constexpr std::string_view days[] = { "Sun", "Mon", "Tue", "Wed",
	                                      "Thu", "Fri", "Sat" };
	for( std::uint32_t d = 0; d < 7; ++d ) {
		auto const after = civil_to_time_point( 1970, 1, 4U + d, 0, 0, 0, 0 );
		daw_ensure( daw::json::datetime::short_day_of_week( after ) == days[d] );
		auto const before = civil_to_time_point( 1969, 12, 28U + d, 0, 0, 0, 0 );
		daw_ensure( daw::json::datetime::short_day_of_week( before ) == days[d] );
	}

#if defined( DAW_USE_EXCEPTIONS )
	auto const rejects = [&]( std::string_view ts ) {
		try {
			(void)parse( ts );
		} catch( daw::json::json_exception const & ) { return true; }
		return false;
	};
	daw_ensure( rejects( R"json("1900-02-29T00:00:00Z")json" ) );
	daw_ensure( rejects( R"json("2024-06-31T00:00:00Z")json" ) );
	daw_ensure( rejects( R"json("2024-09-31T00:00:00Z")json" ) );
	daw_ensure( rejects( R"json("2024-11-31T00:00:00Z")json" ) );
	// Missing the T separator
	daw_ensure( rejects( R"json("2024-09-02 01:14:54Z")json" ) );
	// Offsets need a sign, two digit hours, at most 24 hours and 59 minutes
	daw_ensure( rejects( R"json("2024-09-02T01:14:54+5")json" ) );
	daw_ensure( rejects( R"json("2024-09-02T01:14:54+02:3")json" ) );
	daw_ensure( rejects( R"json("2024-09-02T01:14:54+02:60")json" ) );
	daw_ensure( rejects( R"json("2024-09-02T01:14:54+02:30:00")json" ) );
	daw_ensure( rejects( R"json("2024-09-02T01:14:54*05:00")json" ) );
	daw_ensure( rejects( R"json("2024-09-02T01:14:54+25:00")json" ) );
	daw_ensure( rejects( R"json("2024-09-02T01:14:54+0a:00")json" ) );
	// The separators are '-' in the date and ':' in the time, both or
	// neither, and nothing may follow the Z
	for( std::string_view const ts :
	     { R"json("2024x09x02T01:14:54Z")json", R"json("2024-0902T01:14:54Z")json",
	       R"json("202409-02T01:14:54Z")json", R"json("2024-09-02T011454Z")json",
	       R"json("20240902T01:14:54Z")json", R"json("2024-09-02T01-14-54Z")json",
	       R"json("2024-09-02T01:1454Z")json", R"json("2024-09-02T1:14:54Z")json",
	       R"json("2024-9-02T01:14:54Z")json", R"json("2024-09-02T01:14:54.Z")json",
	       R"json("2024-09-02T01:14:54Zjunk")json",
	       R"json("20240902T011454+02:30")json",
	       R"json("2024-09-02T01:14:54+0230")json",
	       R"json("2024-09-02T01:14:54-0000")json" } ) {
		daw_ensure( rejects( ts ) );
	}
	bool bad_month = false;
	try {
		(void)daw::json::datetime::month_short_name( 13 );
	} catch( daw::json::json_exception const & ) { bad_month = true; }
	daw_ensure( bad_month );
	bool bad_month_name = false;
	try {
		(void)daw::json::datetime::parse_short_month( "Jun" );
		(void)daw::json::datetime::parse_short_month( "Foo" );
	} catch( daw::json::json_exception const & ) { bad_month_name = true; }
	daw_ensure( bad_month_name );
#endif
}

int main( ) {
	date_branches( );
#if defined( DAW_HAS_INT128 )
	test_wide_attosecond_duration<daw::int128_t>( );
#endif
	{
		auto const parsed = daw::json::from_json<Date>(
		  R"json({"timestamp":"2024-09-02T01:14:54+02:30"})json" );
		auto const expected = daw::json::datetime::civil_to_time_point(
		  2024, 9, 1, 22, 44, 54, 0 );
		daw_ensure( parsed.timestamp == expected );
	}
	{
		auto const parsed = daw::json::from_json<Date>(
		  R"json({"timestamp":"2024-09-02T23:14:54-02:30"})json" );
		auto const expected = daw::json::datetime::civil_to_time_point(
		  2024, 9, 3, 1, 44, 54, 0 );
		daw_ensure( parsed.timestamp == expected );
	}
	{
		auto const parsed = daw::json::from_json<Date>(
		  R"json({"timestamp":"2024-09-02T01:14:54+02:30"})json" );
		auto const expected = daw::json::datetime::civil_to_time_point(
		  2024, 9, 1, 22, 44, 54, 0 );
		daw_ensure( parsed.timestamp == expected );
	}
#if defined( DAW_USE_EXCEPTIONS )
	auto const ensure_invalid_timestamp = []( std::string_view json_document ) {
		bool success = false;
		try {
			(void)daw::json::from_json<Date>( json_document );
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	};
	ensure_invalid_timestamp(
	  R"json({"timestamp":"2023-02-29T01:14:54Z"})json" );
	ensure_invalid_timestamp(
	  R"json({"timestamp":"2024-02-31T01:14:54Z"})json" );
	ensure_invalid_timestamp(
	  R"json({"timestamp":"2024-04-31T01:14:54Z"})json" );
	ensure_invalid_timestamp(
	  R"json({"timestamp":"2024-09-02T24:59:59Z"})json" );
	{
		bool success = false;
		try {
			// Invalid month
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024-15-02T01:14:54Z"})json" );
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
	{
		bool success = false;
		try {
			// Invalid month
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024--12-02T01:14:54Z"})json" );
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
	{
		bool success = false;
		try {
			// Invalid day
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024-12-42T01:14:54Z"})json" );
			success = false;
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
	{
		bool success = false;
		try {
			// Invalid day
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024-12--12T01:14:54Z"})json" );
			success = false;
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
	{
		bool success = false;
		try {
			// Invalid hour
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024-12-02T55:14:54Z"})json" );
			success = false;
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
	{
		bool success = false;
		try {
			// Invalid hour
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024-12-02Tb5:14:54Z"})json" );
			success = false;
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
	{
		bool success = false;
		try {
			// Invalid minute
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024-12-02T12:60:54Z"})json" );
			success = false;
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
	{
		bool success = false;
		try {
			// Invalid minute
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024-12-02T05:-42:54Z"})json" );
			success = false;
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
	{
		using nanosecond_timestamp_t =
		  std::chrono::time_point<std::chrono::system_clock,
		                          std::chrono::nanoseconds>;
		auto const parsed = daw::json::from_json<
		  daw::json::json_date_no_name<nanosecond_timestamp_t>>(
		  R"json("2024-12-02T05:42:04.1234567890Z")json" );
		daw_ensure(
		  parsed ==
		  daw::json::datetime::civil_to_time_point<nanosecond_timestamp_t>(
		    2024, 12, 2, 5, 42, 4, 123456789000000000ULL ) );
	}
	{
		using atto_timestamp_t =
		  std::chrono::time_point<std::chrono::system_clock,
		                          daw::json::datetime::attoseconds>;
		auto const parsed =
		  daw::json::from_json<daw::json::json_date_no_name<atto_timestamp_t>>(
		    R"json("1970-01-01T00:00:00.1234567890123456789Z")json" );
		daw_ensure( parsed.time_since_epoch( ).count( ) == 123456789012345678LL );
		auto const serialized =
		  daw::json::to_json<daw::json::json_date_no_name<atto_timestamp_t>>(
		    parsed );
		daw_ensure( serialized ==
		            R"json("1970-01-01T00:00:00.123456789012345678Z")json" );
		auto const one_millisecond =
		  atto_timestamp_t{ daw::json::datetime::attoseconds{ 1000000000000000LL } };
		auto const one_millisecond_serialized =
		  daw::json::to_json<daw::json::json_date_no_name<atto_timestamp_t>>(
		    one_millisecond );
		daw_ensure( one_millisecond_serialized ==
		            R"json("1970-01-01T00:00:00.001Z")json" );
	}
	{
		bool success = false;
		try {
			// Invalid second
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024-12-02T12:59:61Z"})json" );
			success = false;
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
	{
		bool success = false;
		try {
			// Invalid second
			(void)daw::json::from_json<Date>(
			  R"json({"timestamp":"2024-12-02T05:42:b4Z"})json" );
			success = false;
		} catch( std::exception const & ) { success = true; }
		daw_ensure( success );
	}
#endif
}

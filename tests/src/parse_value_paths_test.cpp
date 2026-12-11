// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Value parsing paths chosen by the first character or by whether the value
// was skipped first: untagged variants of each kind, bools that were skipped,
// and the spellings of infinity when numbers may be strings
//

#include "defines.h"

#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <variant>

namespace {
	struct Inner {
		int x;
	};

	using value_t = std::variant<bool, std::string, double, Inner>;

	struct WithVariant {
		int id;
		value_t v;
	};

	struct WithBool {
		int a;
		bool b;
	};
} // namespace

namespace daw::json {
	template<>
	struct json_data_contract<Inner> {
		static constexpr char x[] = "x";
		using type = json_member_list<json_number<x, int>>;
	};

	template<>
	struct json_data_contract<WithVariant> {
		static constexpr char id[] = "id";
		static constexpr char v[] = "v";
		using type =
		  json_member_list<json_number<id, int>, json_variant<v, value_t>>;
	};

	template<>
	struct json_data_contract<WithBool> {
		static constexpr char a[] = "a";
		static constexpr char b[] = "b";
		using type = json_member_list<json_number<a, int>, json_bool<b>>;
	};
} // namespace daw::json

namespace {
	using namespace daw::json;

#if defined( DAW_USE_EXCEPTIONS )
	template<typename F>
	ErrorReason error_of( F &&f ) {
		try {
			(void)f( );
		} catch( json_exception const &jex ) { return jex.reason_type( ); }
		return ErrorReason::Unknown;
	}
#endif

	/// Each kind of value in a variant, in order and skipped.  "v" first means
	/// it is skipped while looking for "id", and parsed from its range after
	void variants( ) {
		auto const in_order = []( std::string const &value ) {
			return from_json<WithVariant>( R"({"id":1,"v":)" + value + "}" ).v;
		};
		auto const skipped = []( std::string const &value ) {
			return from_json<WithVariant>( R"({"v":)" + value + R"(,"id":1})" ).v;
		};
		for( auto const &parse : { +in_order, +skipped } ) {
			// Numbers start with each digit, or '-'
			for( int n = 0; n <= 9; ++n ) {
				auto const v = parse( std::to_string( n ) );
				daw_ensure( std::holds_alternative<double>( v ) and
				            std::get<double>( v ) == n );
			}
			daw_ensure( std::get<double>( parse( "-7" ) ) == -7.0 );
			daw_ensure( std::get<double>( parse( "0.5" ) ) == 0.5 );
			daw_ensure( std::get<bool>( parse( "true" ) ) );
			daw_ensure( not std::get<bool>( parse( "false" ) ) );
			daw_ensure( std::get<std::string>( parse( R"("s")" ) ) == "s" );
			daw_ensure( std::get<std::string>( parse( R"("")" ) ).empty( ) );
			daw_ensure( std::get<Inner>( parse( R"({"x":3})" ) ).x == 3 );
#if defined( DAW_USE_EXCEPTIONS )
			daw_ensure( error_of( [&] { return parse( "+1" ); } ) ==
			            ErrorReason::InvalidNumberStart );
			daw_ensure( error_of( [&] { return parse( "x" ); } ) ==
			            ErrorReason::InvalidStartOfValue );
#endif
		}
	}

	/// A skipped bool is parsed from its range, which must be exactly true or
	/// false
	void skipped_bools( ) {
		auto const skipped = []( std::string const &value ) {
			return from_json<WithBool>( R"({"b":)" + value + R"(,"a":1})" ).b;
		};
		daw_ensure( skipped( "true" ) );
		daw_ensure( not skipped( "false" ) );
#if defined( DAW_USE_EXCEPTIONS )
		// Four and five characters, the lengths of true and false
		daw_ensure( error_of( [&] { return skipped( "1234" ); } ) ==
		            ErrorReason::InvalidLiteral );
		daw_ensure( error_of( [&] { return skipped( "12345" ); } ) ==
		            ErrorReason::InvalidLiteral );
		daw_ensure( error_of( [&] { return skipped( R"("true")" ); } ) ==
		            ErrorReason::InvalidLiteral );
#endif
		// Unchecked parsing reads only the first character
		constexpr auto unchecked =
		  options::parse_flags<options::CheckedParseMode::no>;
		daw_ensure( not from_json<bool>( "false", unchecked ) );
		daw_ensure( from_json<bool>( "true", unchecked ) );
		daw_ensure( not from_json<WithBool>( R"({"b":false,"a":1})", unchecked ).b );
	}

	/// With numbers allowed as strings, infinity is "Inf" or "Infinity", either
	/// signed
	void infinity_spellings( ) {
		using inf_t = json_number_no_name<
		  double, options::number_opt( options::LiteralAsStringOpt::Maybe,
		                               options::JsonNumberErrors::AllowNanInf )>;
		constexpr double inf = std::numeric_limits<double>::infinity( );
		daw_ensure( from_json<inf_t>( R"("Inf")" ) == inf );
		daw_ensure( from_json<inf_t>( R"("-Inf")" ) == -inf );
		daw_ensure( from_json<inf_t>( R"("Infinity")" ) == inf );
		daw_ensure( from_json<inf_t>( R"("-Infinity")" ) == -inf );
		daw_ensure( std::isnan( from_json<inf_t>( R"("NaN")" ) ) );
		// A '-' that does not start infinity is a negative number
		daw_ensure( from_json<inf_t>( "-1.5" ) == -1.5 );
		daw_ensure( from_json<inf_t>( R"("-1.5")" ) == -1.5 );
		daw_ensure( from_json<inf_t>( "2.5" ) == 2.5 );
#if defined( DAW_USE_EXCEPTIONS )
		daw_ensure( error_of( [] { return from_json<inf_t>( R"("Infx")" ); } ) ==
		            ErrorReason::InvalidString );
#endif
	}
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	variants( );
	skipped_bools( );
	infinity_spellings( );
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

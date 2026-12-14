// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Serialization of empty and full containers with trailing commas, compact
// and pretty, nullable members with a custom null checker, and a submember
// whose path is only an array index
//

#include "defines.h"

#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace {
	/// Negative values are written as null
	struct NegativeIsNull {
		constexpr bool operator( )( std::optional<int> const &v ) const {
			return not v or *v < 0;
		}
	};

	struct Checked {
		std::optional<int> omitted;
		std::optional<int> visible;
		int last;
	};

	struct Containers {
		std::vector<int> arr;
		std::map<std::string, int> kv;
		std::tuple<> none;
		std::tuple<int, bool> pair;
	};

	struct IndexOnly {
		int value;
	};
} // namespace

namespace daw::json {
	template<>
	struct json_data_contract<Checked> {
		static constexpr char omitted[] = "omitted";
		static constexpr char visible[] = "visible";
		static constexpr char last[] = "last";
		using type = json_member_list<
		  json_nullable<omitted, std::optional<int>, json_number_no_name<int>,
		                JsonNullable::Nullable, use_default, NegativeIsNull>,
		  json_nullable<visible, std::optional<int>, json_number_no_name<int>,
		                JsonNullable::NullVisible, use_default, NegativeIsNull>,
		  json_number<last, int>>;

		static auto to_json_data( Checked const &v ) {
			return std::forward_as_tuple( v.omitted, v.visible, v.last );
		}
	};

	template<>
	struct json_data_contract<::Containers> {
		static constexpr char arr[] = "arr";
		static constexpr char kv[] = "kv";
		static constexpr char none[] = "none";
		static constexpr char pair[] = "pair";
		using type = json_member_list<
		  json_array<arr, int>,
		  json_key_value<kv, std::map<std::string, int>, int>,
		  json_tuple<none, std::tuple<>>, json_tuple<pair, std::tuple<int, bool>>>;

		static auto to_json_data( ::Containers const &v ) {
			return std::forward_as_tuple( v.arr, v.kv, v.none, v.pair );
		}
	};

	template<>
	struct json_data_contract<IndexOnly> {
		static constexpr char s[] = "s";
		static constexpr char path[] = "[0]";
		using type = json_member_list<json_submember<s, path, int>>;

		static auto to_json_data( IndexOnly const &v ) {
			return std::forward_as_tuple( v.value );
		}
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

	void containers( ) {
		constexpr auto trailing =
		  options::output_flags<options::OutputTrailingComma::Yes>;
		constexpr auto pretty_trailing =
		  options::output_flags<options::SerializationFormat::Pretty,
		                        options::OutputTrailingComma::Yes>;
		auto const empty = Containers{ { }, { }, { }, { 1, true } };
		auto const full = Containers{ { 1, 2 }, { { "k", 3 } }, { }, { 1, true } };

		expect( to_json( empty ),
		        R"({"arr":[],"kv":{},"none":[],"pair":[1,true]})", "empty" );
		// Empty containers get no trailing comma, full ones do
		expect( to_json( empty, trailing ),
		        R"({"arr":[],"kv":{},"none":[],"pair":[1,true,],})",
		        "empty, trailing comma" );
		expect( to_json( full, trailing ),
		        R"({"arr":[1,2,],"kv":{"k":3,},"none":[],"pair":[1,true,],})",
		        "full, trailing comma" );
		expect( to_json( std::vector<int>{ }, trailing ), "[]",
		        "empty root array, trailing comma" );
		// Empty containers stay on one line when pretty, the tuple too
		expect( to_json( empty, pretty_trailing ),
		        "{\n  \"arr\": [],\n  \"kv\": {},\n  \"none\": [],\n  \"pair\": [\n"
		        "    1,\n    true,\n  ],\n}",
		        "empty, pretty, trailing comma" );
		auto const round_trip = from_json<Containers>( to_json( full, trailing ) );
		daw_ensure( round_trip.arr == full.arr and round_trip.kv == full.kv and
		            round_trip.pair == full.pair );
	}

	void null_checker( ) {
		// A value the checker calls null is omitted when Nullable, and written
		// as null when NullVisible.  So is an empty optional
		expect( to_json( Checked{ 1, 2, 3 } ),
		        R"({"omitted":1,"visible":2,"last":3})", "not null" );
		expect( to_json( Checked{ -1, -2, 3 } ), R"({"visible":null,"last":3})",
		        "checker says null" );
		expect( to_json( Checked{ { }, { }, 3 } ), R"({"visible":null,"last":3})",
		        "empty optionals" );
		auto const parsed =
		  from_json<Checked>( R"({"omitted":5,"visible":null,"last":1})" );
		daw_ensure( parsed.omitted == 5 and not parsed.visible and
		            parsed.last == 1 );
	}

	void index_only_submember( ) {
		expect( to_json( IndexOnly{ 4 } ), R"({"s":[4]})", "submember [0]" );
		daw_ensure( from_json<IndexOnly>( R"({"s":[7]})" ).value == 7 );
		expect( to_json( IndexOnly{ 4 },
		                 options::output_flags<options::SerializationFormat::Pretty> ),
		        "{\n  \"s\": [\n    4\n  ]\n}", "submember [0], pretty" );
	}
} // namespace

int main( )
#if defined( DAW_USE_EXCEPTIONS )
  try
#endif
{
	containers( );
	null_checker( );
	index_only_submember( );
}
#if defined( DAW_USE_EXCEPTIONS )
catch( daw::json::json_exception const &jex ) {
	std::cerr << "Exception thrown by parser: " << jex.reason( ) << '\n';
	exit( 1 );
}
#endif

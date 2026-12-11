// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include <daw/json/daw_json_event_parser.h>
#include <daw/json/daw_json_link.h>

#include <string>
#include <string_view>
#include <utility>

#include <string>
#include <string_view>
#include <vector>

namespace {
	// Returns SkipClassArray on the value `2`: events for the rest of that
	// array's elements must not fire, but the array's own end event still
	// must, and parsing must resume normally with the next sibling member.
	struct SkipArrayHandler {
		std::vector<double> seen_numbers{};
		int array_ends = 0;
		int class_ends = 0;

		daw::json::json_parse_handler_result handle_on_number( double d ) {
			seen_numbers.push_back( d );
			if( d == 2.0 ) {
				return daw::json::json_parse_handler_result::SkipClassArray;
			}
			return daw::json::json_parse_handler_result::Continue;
		}
		daw::json::json_parse_handler_result handle_on_array_end( ) {
			++array_ends;
			return daw::json::json_parse_handler_result::Continue;
		}
		daw::json::json_parse_handler_result handle_on_class_end( ) {
			++class_ends;
			return daw::json::json_parse_handler_result::Continue;
		}
	};

	// Returns SkipClassArray on the first top-level member: the rest of the
	// root object's own members must be skipped, but its class-end event
	// still must fire.
	struct SkipRootHandler {
		int numbers_seen = 0;
		int class_ends = 0;

		daw::json::json_parse_handler_result handle_on_number( double ) {
			++numbers_seen;
			return daw::json::json_parse_handler_result::SkipClassArray;
		}
		daw::json::json_parse_handler_result handle_on_class_end( ) {
			++class_ends;
			return daw::json::json_parse_handler_result::Continue;
		}
	};

	// Returns SkipClassArray for the root class: none of its members are
	// seen, its end event still fires
	struct SkipRootClassHandler {
		int class_starts = 0;
		int class_ends = 0;
		int numbers_seen = 0;

		daw::json::json_parse_handler_result
		handle_on_class_start( daw::json::json_value const & ) {
			++class_starts;
			return daw::json::json_parse_handler_result::SkipClassArray;
		}
		daw::json::json_parse_handler_result handle_on_class_end( ) {
			++class_ends;
			return daw::json::json_parse_handler_result::Continue;
		}
		daw::json::json_parse_handler_result handle_on_number( double ) {
			++numbers_seen;
			return daw::json::json_parse_handler_result::Continue;
		}
	};

	// Returns SkipClassArray for the root value, which has no class or array
	// around it: parsing stops cleanly with no error
	struct SkipRootValueHandler {
		int values_seen = 0;

		daw::json::json_parse_handler_result
		handle_on_value( daw::json::json_pair ) {
			++values_seen;
			return daw::json::json_parse_handler_result::SkipClassArray;
		}
	};

	// Records the numbers seen before an error
	struct NumbersHandler {
		std::vector<double> seen_numbers{ };

		daw::json::json_parse_handler_result handle_on_number( double d ) {
			seen_numbers.push_back( d );
			return daw::json::json_parse_handler_result::Continue;
		}
	};

	// Returns Complete at the top level: parsing stops cleanly with no error.
	struct CompleteAtRootHandler {
		bool called = false;

		daw::json::json_parse_handler_result handle_on_number( double ) {
			called = true;
			return daw::json::json_parse_handler_result::Complete;
		}
	};

	// Returns Complete from a number two levels deep, inside an open array
	// inside the root object: parsing must stop cleanly with no error, even
	// though the array and the root object are never actually closed.
	struct CompleteNestedHandler {
		std::vector<double> seen_numbers{};

		daw::json::json_parse_handler_result handle_on_number( double d ) {
			seen_numbers.push_back( d );
			if( d == 5.0 ) {
				return daw::json::json_parse_handler_result::Complete;
			}
			return daw::json::json_parse_handler_result::Continue;
		}
	};

	enum class event_kind {
		none,
		value_t, // on_value for the member named "t"
		array_start,
		array_end,
		class_start, // the second class start, the member "t"
		class_end,
		boolean,
		string,
		null,
		number
	};

	// Records each event as a char, and returns Result from the events of
	// kind Which, Continue from all others
	template<event_kind Which, daw::json::json_parse_handler_result Result>
	struct RecordingHandler {
		using result_t = daw::json::json_parse_handler_result;
		std::string log{ };
		int class_starts = 0;

		result_t on( event_kind k, char c ) {
			log += c;
			return k == Which ? Result : result_t::Continue;
		}

		result_t handle_on_value( daw::json::json_pair p ) {
			log += 'v';
			if( p.name and *p.name == "t" and Which == event_kind::value_t ) {
				return Result;
			}
			return result_t::Continue;
		}
		result_t handle_on_array_start( daw::json::json_value const & ) {
			return on( event_kind::array_start, '[' );
		}
		result_t handle_on_array_end( ) {
			return on( event_kind::array_end, ']' );
		}
		result_t handle_on_class_start( daw::json::json_value const & ) {
			log += '{';
			if( ++class_starts == 2 and Which == event_kind::class_start ) {
				return Result;
			}
			return result_t::Continue;
		}
		result_t handle_on_class_end( ) {
			return on( event_kind::class_end, '}' );
		}
		result_t handle_on_bool( daw::json::json_value ) {
			return on( event_kind::boolean, 'b' );
		}
		result_t handle_on_string( daw::json::json_value ) {
			return on( event_kind::string, 's' );
		}
		result_t handle_on_null( daw::json::json_value ) {
			return on( event_kind::null, 'n' );
		}
		result_t handle_on_number( daw::json::json_value ) {
			return on( event_kind::number, '#' );
		}
	};

	// Records the on_error event for values that are not valid JSON, and
	// returns Result from it
	template<daw::json::json_parse_handler_result Result>
	struct ErrorHandler {
		std::string log{ };
		daw::json::json_parse_handler_result
		handle_on_error( daw::json::json_value ) {
			log += 'e';
			return Result;
		}
		daw::json::json_parse_handler_result
		handle_on_number( daw::json::json_value ) {
			log += '#';
			return daw::json::json_parse_handler_result::Continue;
		}
		daw::json::json_parse_handler_result handle_on_array_end( ) {
			log += ']';
			return daw::json::json_parse_handler_result::Continue;
		}
	};

	// Returns the events logged before parsing stopped, and whether it stopped
	// with an error
	template<daw::json::json_parse_handler_result Result>
	std::pair<std::string, bool> record_error( std::string_view doc ) {
		auto h = ErrorHandler<Result>{ };
		bool errored = false;
#if defined( DAW_USE_EXCEPTIONS )
		try {
#endif
			daw::json::json_event_parser( doc, h );
#if defined( DAW_USE_EXCEPTIONS )
		} catch( daw::json::json_exception const & ) { errored = true; }
#endif
		return { h.log, errored };
	}

	constexpr std::string_view recorded_doc =
	  R"({"x":1,"t":{"y":[true,"s",null,2],"z":false},"u":[null],"w":"q"})";

	template<event_kind Which, daw::json::json_parse_handler_result Result>
	std::string record( ) {
		auto h = RecordingHandler<Which, Result>{ };
		daw::json::json_event_parser( recorded_doc, h );
		return h.log;
	}
} // namespace

int main( ) {
	{
		SkipArrayHandler h;
		daw::json::json_event_parser( R"({"a":[1,2,3],"b":[4,5,6],"c":7})", h );
		std::vector<double> const expected{ 1, 2, 4, 5, 6, 7 };
		daw_ensure( h.seen_numbers == expected );
		daw_ensure( h.array_ends == 2 );
		daw_ensure( h.class_ends == 1 );
	}

	{
		SkipRootHandler h;
		daw::json::json_event_parser( R"({"a":1,"b":2,"c":3})", h );
		daw_ensure( h.numbers_seen == 1 );
		daw_ensure( h.class_ends == 1 );
	}

#if defined( DAW_USE_EXCEPTIONS )
	{
		// Events fire in document order, up to the error, which is reported where
		// it is.  The values in a class or array are not all checked before the
		// first of their events
		constexpr std::string_view bad = R"({"a":{"b":[1,2,x]},"c":3})";
		NumbersHandler h;
		auto error_at = std::string_view::npos;
		try {
			daw::json::json_event_parser( bad, h );
		} catch( daw::json::json_exception const &jex ) {
			error_at = static_cast<std::size_t>( jex.parse_location( ) -
			                                     std::data( bad ) );
		}
		std::vector<double> const expected{ 1, 2 };
		daw_ensure( h.seen_numbers == expected );
		daw_ensure( error_at == bad.find( 'x' ) );
	}
#endif

	{
		SkipRootClassHandler h;
		daw::json::json_event_parser( R"({"a":[1,{"b":2}],"c":3})", h );
		daw_ensure( h.class_starts == 1 );
		daw_ensure( h.class_ends == 1 );
		daw_ensure( h.numbers_seen == 0 );
	}

	{
		SkipRootValueHandler h;
		daw::json::json_event_parser( R"({"a":1})", h );
		daw_ensure( h.values_seen == 1 );
		SkipRootValueHandler h2;
		daw::json::json_event_parser( "42", h2 );
		daw_ensure( h2.values_seen == 1 );
	}

	{
		CompleteAtRootHandler h;
		daw::json::json_event_parser( "42", h );
		daw_ensure( h.called );
	}

	{
		CompleteNestedHandler h;
		daw::json::json_event_parser( R"({"a":[1,2,3],"b":[4,5,6],"c":7})", h );
		std::vector<double> const expected{ 1, 2, 3, 4, 5 };
		daw_ensure( h.seen_numbers == expected );
	}

	{
		using daw::json::json_parse_handler_result;
		constexpr auto skip = json_parse_handler_result::SkipClassArray;
		constexpr auto complete = json_parse_handler_result::Complete;
		// v value, { } class, [ ] array, b bool, s string, n null, # number
		constexpr std::string_view all_events =
		  "v{v#v{v[vbvsvnv#]vb}v[vn]vs}";
		daw_ensure( record<event_kind::none, skip>( ) == all_events );

		// Skipping from a value skips the rest of the class or array holding it,
		// whose end event still fires
		daw_ensure( record<event_kind::value_t, skip>( ) == "v{v#v}" );
		daw_ensure( record<event_kind::boolean, skip>( ) ==
		            "v{v#v{v[vb]vb}v[vn]vs}" );
		daw_ensure( record<event_kind::string, skip>( ) ==
		            "v{v#v{v[vbvs]vb}v[vn]vs}" );
		daw_ensure( record<event_kind::null, skip>( ) ==
		            "v{v#v{v[vbvsvn]vb}v[vn]vs}" );
		daw_ensure( record<event_kind::number, skip>( ) == "v{v#}" );
		// Skipping from a start event skips only the class or array that just
		// opened, whose end event still fires
		daw_ensure( record<event_kind::array_start, skip>( ) ==
		            "v{v#v{v[]vb}v[]vs}" );
		daw_ensure( record<event_kind::class_start, skip>( ) ==
		            "v{v#v{}v[vn]vs}" );
		// End events have nothing left to skip
		daw_ensure( record<event_kind::array_end, skip>( ) == all_events );
		daw_ensure( record<event_kind::class_end, skip>( ) == all_events );

		// Complete stops at the event returning it
		daw_ensure( record<event_kind::value_t, complete>( ) == "v{v#v" );
		daw_ensure( record<event_kind::array_start, complete>( ) == "v{v#v{v[" );
		daw_ensure( record<event_kind::array_end, complete>( ) ==
		            "v{v#v{v[vbvsvnv#]" );
		daw_ensure( record<event_kind::class_start, complete>( ) == "v{v#v{" );
		daw_ensure( record<event_kind::class_end, complete>( ) ==
		            "v{v#v{v[vbvsvnv#]vb}" );
		daw_ensure( record<event_kind::boolean, complete>( ) == "v{v#v{v[vb" );
		daw_ensure( record<event_kind::string, complete>( ) == "v{v#v{v[vbvs" );
		daw_ensure( record<event_kind::null, complete>( ) == "v{v#v{v[vbvsvn" );
		daw_ensure( record<event_kind::number, complete>( ) == "v{v#" );
	}

#if defined( DAW_USE_EXCEPTIONS )
	{
		// A misspelt literal is not a value of any kind, so on_error fires for
		// it.  Complete stops cleanly there; Continue and SkipClassArray still
		// have to move past it, which reports the error
		using daw::json::json_parse_handler_result;
		for( std::string_view doc : { "[1,tru,2]", "[[1,fals,2],3]" } ) {
			auto const cont =
			  record_error<json_parse_handler_result::Continue>( doc );
			daw_ensure( cont.first == "#e" and cont.second );
			auto const skip =
			  record_error<json_parse_handler_result::SkipClassArray>( doc );
			daw_ensure( skip.first == "#e" and skip.second );
			auto const done =
			  record_error<json_parse_handler_result::Complete>( doc );
			daw_ensure( done.first == "#e" and not done.second );
		}
	}
#endif
}

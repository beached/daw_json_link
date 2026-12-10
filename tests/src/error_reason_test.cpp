// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include "defines.h"

#include <daw/json/daw_json_exception.h>
#include <daw/json/daw_json_link.h>

#include <daw/daw_ensure.h>

#include <set>
#include <string>
#include <string_view>

namespace {
	using daw::json::ErrorReason;

	constexpr auto first_reason = ErrorReason::Unknown;
	constexpr auto last_reason = ErrorReason::DocumentTooLarge;

	/// Every reason has its own non-empty message, at runtime, through both
	/// reason_message and json_exception
	void every_reason_has_a_message( ) {
		auto seen = std::set<std::string_view>{ };
		for( auto r = static_cast<unsigned>( first_reason );
		     r <= static_cast<unsigned>( last_reason );
		     ++r ) {
			auto const reason = static_cast<ErrorReason>( r );
			auto const msg = daw::json::reason_message( reason );
			daw_ensure( not msg.empty( ) );
			daw_ensure( seen.insert( msg ).second );

			auto const jex = daw::json::json_exception( reason );
			daw_ensure( jex.reason_type( ) == reason );
			daw_ensure( std::string_view( jex.what( ) ) == msg );
			if( reason != ErrorReason::MemberNotFound and
			    reason != ErrorReason::ExpectedTokenNotFound ) {
				daw_ensure( jex.reason( ) == msg );
			}
		}
	}

	/// The two reasons whose message is built from the exception's data
	void reasons_with_data( ) {
		using daw::json::json_details::missing_member;
		using daw::json::json_details::missing_token;
		auto const member =
		  daw::json::json_exception( missing_member( "member_x" ) );
		daw_ensure( member.reason_type( ) == ErrorReason::MemberNotFound );
		daw_ensure( member.reason( ) ==
		            "Could not find required class member 'member_x'" );

		// Generated names begin with \a and are not shown
		auto const unnamed = daw::json::json_exception( missing_member( "\agen" ) );
		daw_ensure( unnamed.reason( ) ==
		            "Could not find required class member 'no_name'" );

		auto const token = daw::json::json_exception( missing_token( ':' ) );
		daw_ensure( token.reason_type( ) == ErrorReason::ExpectedTokenNotFound );
		daw_ensure( token.reason( ) == "Could not find expected parse token ':'" );
	}

	/// The location is only shown when it is inside the document
	void formatted_location_outside_document( ) {
		constexpr std::string_view doc = R"({"a":1})";
		constexpr std::string_view other = R"({"b":2})";
		auto const reason_only =
		  "reason: " +
		  std::string( daw::json::reason_message( ErrorReason::InvalidNumber ) );

		auto const no_location =
		  daw::json::json_exception( ErrorReason::InvalidNumber );
		daw_ensure( to_formatted_string( no_location, doc ) == reason_only );

		auto const elsewhere = daw::json::json_exception(
		  ErrorReason::InvalidNumber, std::data( other ) + 1 );
		daw_ensure( to_formatted_string( elsewhere, doc ) == reason_only );

		auto const inside = daw::json::json_exception( ErrorReason::InvalidNumber,
		                                               std::data( doc ) + 5 );
		daw_ensure( to_formatted_string( inside, doc ) != reason_only );
		daw_ensure( to_formatted_string( inside, std::string_view( ) ) ==
		            reason_only );
	}
} // namespace

int main( ) {
	every_reason_has_a_message( );
	reasons_with_data( );
	formatted_location_outside_document( );
}

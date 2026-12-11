// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//
// Serializing a string that ends part way through a UTF-8 sequence must not
// read past the end of the string
// https://github.com/beached/daw_json_link/issues/515

#include <daw/json/daw_json_link.h>

#include <daw/daw_span.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace {
	using namespace daw::json;

	// Long enough to have strings on both sides of the SIMD block sizes
	inline constexpr std::size_t max_prefix_size = 130;

	// The start of 2, 3, and 4 byte sequences
	inline constexpr std::string_view truncated_sequences[] = {
	  "\xC3", "\xE2", "\xE2\x82", "\xF0", "\xF0\x9F", "\xF0\x9F\x98" };

	// A sequence that is complete must still be written as is
	void test_complete_sequences( ) {
		for( std::string_view sequence :
		     { "\xC3\xA9", "\xE2\x82\xAC", "\xF0\x9F\x98\x80" } ) {
			for( std::size_t n = 0; n <= max_prefix_size; ++n ) {
				auto value = std::string( n, 'a' );
				value += sequence;
				auto const result = to_json( value );
				daw_ensure( result == '"' + value + '"' );
			}
		}
	}

#if defined( DAW_USE_EXCEPTIONS )
	struct result_t {
		bool has_error = false;
		ErrorReason reason = ErrorReason::Unknown;
		// Everything written, including what was written prior to an error
		std::string output{ };

		bool operator==( result_t const &rhs ) const {
			return has_error == rhs.has_error and reason == rhs.reason and
			       output == rhs.output;
		}
	};

	// Call func with a fixed size output.  When the serializer does not stop at
	// the end of the string, it runs out of room to write well before it leaves
	// the buffer that the string is in
	template<typename Function>
	result_t capture( Function func ) {
		auto result = result_t{ };
		auto buffer = std::vector<char>( 1024 );
		auto out = daw::span<char>( buffer.data( ), buffer.size( ) );
		try {
			func( out );
		} catch( json_exception const &e ) {
			result.has_error = true;
			result.reason = e.reason_type( );
		}
		result.output.assign( buffer.data( ), buffer.size( ) - out.size( ) );
		return result;
	}

	// Serialize value when it is followed in memory by after
	template<auto RestrictedOutput>
	result_t serialize( std::string_view value, std::string_view after ) {
		auto buffer = std::string( value );
		buffer += after;
		auto const sv = std::string_view( buffer.data( ), value.size( ) );
		return capture( [&]( daw::span<char> &out ) {
			to_json( sv, out, options::output_flags<RestrictedOutput> );
		} );
	}

	// What is in memory after the string cannot change the result
	template<auto RestrictedOutput>
	void test_truncated_sequences( ) {
		auto const after0 = std::string( 8192, 'Q' );
		auto const after1 = std::string( 8192, 'Z' );
		for( auto sequence : truncated_sequences ) {
			for( std::size_t n = 0; n <= max_prefix_size; ++n ) {
				auto value = std::string( n, 'a' );
				value += sequence;
				auto const result = serialize<RestrictedOutput>( value, after0 );
				daw_ensure( result == serialize<RestrictedOutput>( value, after1 ) );
				daw_ensure( result.reason != ErrorReason::OutputError );
				if constexpr( RestrictedOutput ==
				              options::RestrictedStringOutput::ErrorInvalidUTF8 ) {
					daw_ensure( result.has_error );
					daw_ensure( result.reason == ErrorReason::InvalidUTFCodepoint );
					// Only what is before the bad sequence
					daw_ensure( result.output == '"' + std::string( n, 'a' ) );
				}
			}
		}
	}

	// A view into the document that was parsed, it is followed by the closing
	// quote and the rest of the document
	void test_view_into_document( ) {
		for( auto sequence : truncated_sequences ) {
			for( std::size_t n = 0; n <= max_prefix_size; ++n ) {
				auto json_doc = std::string( R"([")" );
				json_doc.append( n, 'a' );
				json_doc += sequence;
				json_doc += R"(",")";
				json_doc.append( 8192, 'Z' );
				json_doc += R"("])";
				auto const values =
				  from_json<std::vector<std::string_view>>( json_doc );
				daw_ensure( values.size( ) == 2 );
				daw_ensure( values[0].size( ) == n + sequence.size( ) );

				auto const result = capture( [&]( daw::span<char> &out ) {
					to_json( values[0], out );
				} );
				daw_ensure( result.has_error );
				daw_ensure( result.reason == ErrorReason::InvalidUTFCodepoint );
				daw_ensure( result.output == '"' + std::string( n, 'a' ) );
			}
		}
	}

	// The end of a zero terminated string is the zero
	void test_zero_terminated( ) {
		for( auto sequence : truncated_sequences ) {
			auto buffer = "abc" + std::string( sequence );
			buffer += '\0';
			buffer.append( 8192, 'Z' );
			auto const result = capture( [&]( daw::span<char> &out ) {
				auto policy = serialization_policy<daw::span<char>>( out );
				(void)utils::copy_to_iterator<true>( policy, buffer.c_str( ) );
			} );
			daw_ensure( result.has_error );
			daw_ensure( result.reason == ErrorReason::InvalidUTFCodepoint );
			daw_ensure( result.output == "abc" );
		}
	}
#endif
} // namespace

int main( ) {
	test_complete_sequences( );
#if defined( DAW_USE_EXCEPTIONS )
	test_truncated_sequences<
	  options::RestrictedStringOutput::ErrorInvalidUTF8>( );
	test_truncated_sequences<options::RestrictedStringOutput::None>( );
	test_truncated_sequences<
	  options::RestrictedStringOutput::OnlyAllow7bitStrings>( );
	test_view_into_document( );
	test_zero_terminated( );
#endif
}

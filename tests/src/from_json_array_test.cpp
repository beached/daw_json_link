// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#include <daw/json/daw_json_link.h>

#include <cstddef>
#include <cstring>
#include <memory>
#include <string_view>
#include <vector>

struct ArrayMember {
	int a;
	std::vector<int> v;
};

struct SizedArrayMember {
	std::size_t n;
	std::vector<int> v;
};

struct SizedVector {
	std::vector<int> operator( )( ) const {
		return { };
	}

	template<typename Iterator>
	std::vector<int> operator( )( Iterator first, Iterator last,
	                              std::size_t sz ) const {
		auto result = std::vector<int>( );
		result.reserve( sz );
		for( ; first != last; ++first ) {
			result.push_back( *first );
		}
		return result;
	}
};

namespace daw::json {
	template<>
	struct json_data_contract<ArrayMember> {
		static constexpr char a[] = "a";
		static constexpr char v[] = "v";
		using type = json_member_list<json_number<a, int>, json_array<v, int>>;
	};

	template<>
	struct json_data_contract<SizedArrayMember> {
		static constexpr char n[] = "n";
		static constexpr char v[] = "v";
		using type =
		  json_member_list<json_number<n, std::size_t>,
		                   json_sized_array<v, int, json_number<n, std::size_t>,
		                                    std::vector<int>, SizedVector>>;
	};
} // namespace daw::json

// Parse from an exact size heap buffer that is not zero terminated, so a
// sanitizer sees any read past the end of the document
template<typename T = std::vector<int>>
T parse( std::string_view json_doc ) {
	auto buff = std::make_unique<char[]>( json_doc.size( ) );
	std::memcpy( buff.get( ), json_doc.data( ), json_doc.size( ) );
	return daw::json::from_json<T>(
	  std::string_view( buff.get( ), json_doc.size( ) ) );
}

template<>
std::vector<int> parse<std::vector<int>>( std::string_view json_doc ) {
	auto buff = std::make_unique<char[]>( json_doc.size( ) );
	std::memcpy( buff.get( ), json_doc.data( ), json_doc.size( ) );
	return daw::json::from_json_array<int>(
	  std::string_view( buff.get( ), json_doc.size( ) ) );
}

template<typename T = std::vector<int>>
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
	daw_ensure( parse( "[1,2]" ) == std::vector<int>{ 1, 2 } );
	daw_ensure( parse( "  [1,2]  " ) == std::vector<int>{ 1, 2 } );
	daw_ensure( parse( "\n\t[1]\r\n" ) == std::vector<int>{ 1 } );
	daw_ensure( parse( "[ ]" ).empty( ) );
	daw_ensure( parse<ArrayMember>( R"({"a":1,"v":[ 2]})" ).v ==
	            std::vector<int>{ 2 } );
	daw_ensure( parse<SizedArrayMember>( R"({"n":1,"v":[ 2]})" ).v ==
	            std::vector<int>{ 2 } );

#if defined( DAW_USE_EXCEPTIONS )
	// A document that is only whitespace has no array and must not be read past
	// its end
	expect_error( " ", daw::json::ErrorReason::InvalidArrayStart );
	expect_error( "   ", daw::json::ErrorReason::InvalidArrayStart );
	expect_error( "\n\t\r ", daw::json::ErrorReason::InvalidArrayStart );
	expect_error( "  x", daw::json::ErrorReason::InvalidArrayStart );
	expect_error( "", daw::json::ErrorReason::EmptyJSONDocument );

	// A document that ends right after the opening bracket, or the whitespace
	// following it, must not be read past its end
	constexpr auto end_of_data = daw::json::ErrorReason::UnexpectedEndOfData;
	expect_error( "[", end_of_data );
	expect_error( "[ ", end_of_data );
	expect_error( "[ \n\t", end_of_data );
	expect_error<ArrayMember>( R"({"a":1,"v":[)", end_of_data );
	expect_error<ArrayMember>( R"({"a":1,"v":[ )", end_of_data );
	expect_error<SizedArrayMember>( R"({"n":0,"v":[)", end_of_data );
	expect_error<SizedArrayMember>( R"({"n":0,"v":[ )", end_of_data );

	// The bytes after the end of the view belong to something else, whitespace
	// and a closing bracket there must not be used
	bool has_error = false;
	try {
		(void)daw::json::from_json_array<int>(
		  std::string_view( "[  ]" ).substr( 0, 1 ) );
	} catch( daw::json::json_exception const &e ) {
		has_error = e.reason_type( ) == end_of_data;
	}
	daw_ensure( has_error );
#endif
}

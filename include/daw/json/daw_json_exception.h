// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include "daw/json/daw_json_switches.h"

#include <daw/algorithms/daw_algorithm_accumulate.h>
#include <daw/daw_string_view.h>
#include <daw/daw_traits.h>
#include <daw/daw_unreachable.h>

#include <cstddef>
#include <exception>
#include <functional>
#include <string>
#include <string_view>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details {
			struct missing_member {
				char const *member_name;

				explicit constexpr missing_member( daw::string_view name )
				  : member_name( std::data( name ) ) {
					if( member_name and member_name[0] == '\a' ) {
						member_name = "no_name";
					}
				}
			};

			struct missing_token {
				char token;

				explicit constexpr missing_token( char c )
				  : token( c ) {}
			};
		} // namespace json_details

		// enum class ErrorType { Unknown, MissingMember, UnexpectedCharacter };
		enum class ErrorReason {
			Unknown,
			UnexpectedEndOfData,
			InvalidNumber,
			InvalidNumberStart,
			InvalidNumberUnexpectedQuoting,
			InvalidTimestamp,
			InvalidUTFEscape,
			InvalidUTFCodepoint,
			InvalidEndOfValue,
			InvalidLiteral,
			InvalidString,
			InvalidStringHighASCII,
			ExpectedKeyValueToStartWithBrace,
			ExpectedKeyValueArrayToStartWithBracket,
			InvalidArrayStart,
			InvalidClassStart,
			InvalidStartOfValue,
			InvalidTrue,
			InvalidFalse,
			InvalidNull,
			UnexpectedNull,
			NumberIsNaN,
			NumberIsInf,
			NumberOutOfRange,
			EmptyJSONDocument,
			EmptyJSONPath,
			JSONPathNotFound,
			InvalidJSONPath,
			NullOutputIterator,
			OutputError,
			MissingMemberName,
			InvalidMemberName,
			ExpectedArrayOrClassStart,
			UnknownMember,
			InvalidBracketing,
			AttemptToAccessPastEndOfValue,
			OutOfOrderOrderedMembers,
			MissingMemberNameOrEndOfClass,
			MemberNotFound,
			TagMemberNotFound,
			ExpectedMemberNotFound,
			ExpectedTokenNotFound,
			UnexpectedJSONVariantType,
			TrailingComma,
			AttemptToCallOpStarOnConstIterator,
			MaxDepthExceeded,
			CouldNotFindEnumeratorForValue,
			DocumentTooLarge
		};

		constexpr std::string_view reason_message( ErrorReason er ) {
			using namespace std::string_view_literals;
			switch( er ) {
			case ErrorReason::Unknown:
				return "Unknown reason for error"sv;
			case ErrorReason::UnexpectedEndOfData:
				return "Unexpected end of data"sv;
			case ErrorReason::InvalidNumber:
				return "Invalid Number"sv;
			case ErrorReason::InvalidNumberStart:
				return R"(Invalid Number started, expected a "0123456789-")"sv;
			case ErrorReason::InvalidNumberUnexpectedQuoting:
				return "Unexpected double quote prior to number"sv;
			case ErrorReason::InvalidTimestamp:
				return "Invalid Timestamp"sv;
			case ErrorReason::InvalidUTFEscape:
				return "Invalid UTF Escape"sv;
			case ErrorReason::InvalidUTFCodepoint:
				return "Invalid UTF Codepoint"sv;
			case ErrorReason::InvalidEndOfValue:
				return R"(Did not find \",}]" at end of value)"sv;
			case ErrorReason::InvalidLiteral:
				return "Literal data was corrupt"sv;
			case ErrorReason::InvalidString:
				return "Invalid or corrupt string"sv;
			case ErrorReason::InvalidStringHighASCII:
				return "String support limited to 0x20 < chr <= 0x7F when "
				       "DisallowHighEightBit or InvalidStringHighASCII is true"sv;
			case ErrorReason::ExpectedKeyValueToStartWithBrace:
				return "Expected key/value's JSON type to be of class type and "
				       "beginning "
				       "with '{'"sv;
			case ErrorReason::ExpectedKeyValueArrayToStartWithBracket:
				return "Expected key/value's JSON type to be of array type and "
				       "beginning "
				       "with '['"sv;
			case ErrorReason::InvalidArrayStart:
				return "Expected array type to begin with '['"sv;
			case ErrorReason::InvalidClassStart:
				return "Expected class type to begin with '{'"sv;
			case ErrorReason::InvalidStartOfValue:
				return "Unexpected character data at start of value"sv;
			case ErrorReason::InvalidTrue:
				return "Expected true not found"sv;
			case ErrorReason::InvalidFalse:
				return "Expected false not found"sv;
			case ErrorReason::InvalidNull:
				return "Expected null not found"sv;
			case ErrorReason::UnexpectedNull:
				return "An unexpected null value was encountered while serializing"sv;
			case ErrorReason::NumberIsNaN:
				return "NaN encountered while serializing to JSON Number literal"sv;
			case ErrorReason::NumberIsInf:
				return "Infinity encountered while serializing to JSON Number literal"sv;
			case ErrorReason::NumberOutOfRange:
				return "Number is outside of the representable range"sv;
			case ErrorReason::DocumentTooLarge:
				return "JSON document is too large for the parser"sv;
			case ErrorReason::EmptyJSONDocument:
				return "Attempt to parse an empty JSON document"sv;
			case ErrorReason::EmptyJSONPath:
				return "Empty JSON Path specified"sv;
			case ErrorReason::JSONPathNotFound:
				return "JSON Path specified not found in document"sv;
			case ErrorReason::InvalidJSONPath:
				return "Invalid JSON Path specified"sv;
			case ErrorReason::NullOutputIterator:
				return "Null pointer specified for output"sv;
			case ErrorReason::OutputError:
				return "General error while performing output"sv;
			case ErrorReason::MissingMemberNameOrEndOfClass:
				return "Missing member name or end of class"sv;
			case ErrorReason::MissingMemberName:
				return "Missing member name"sv;
			case ErrorReason::InvalidMemberName:
				return "Member names must be JSON strings"sv;
			case ErrorReason::ExpectedArrayOrClassStart:
				return "Expected start of a JSON class or array"sv;
			case ErrorReason::UnknownMember:
				return "Could not find member in JSON class"sv;
			case ErrorReason::InvalidBracketing:
				return "Invalid Bracketing"sv;
			case ErrorReason::AttemptToAccessPastEndOfValue:
				return "A value of known size was accessed past the end"sv;
			case ErrorReason::OutOfOrderOrderedMembers:
				return "Order of ordered members must be ascending"sv;
			case ErrorReason::MemberNotFound:
				return "Expected member not found"sv;
			case ErrorReason::TagMemberNotFound:
				return "Expected tag member not found, they are required for tagged "
				       "Variants"sv;
			case ErrorReason::ExpectedMemberNotFound:
				return "Expected member missing"sv;
			case ErrorReason::ExpectedTokenNotFound:
				return "Expected token missing"sv;
			case ErrorReason::UnexpectedJSONVariantType:
				return "Unexpected JSON Variant Type"sv;
			case ErrorReason::TrailingComma:
				return "Trailing comma"sv;
			case ErrorReason::AttemptToCallOpStarOnConstIterator:
				return "Use of operator*( ) on const iterator";
			case ErrorReason::MaxDepthExceeded:
				return "Maximum nesting depth exceeded"sv;
			case ErrorReason::CouldNotFindEnumeratorForValue:
				return "The enum_string mapping requires that values passed map to an "
				       "enumerator in the enum definition";
			}
			DAW_UNREACHABLE( );
		}

		/***
		 * When a parser error occurs this is thrown.  It will provide the local
		 * reason for the error and some information about the location in the
		 * parser if available.  Using the bool flag to ensure that the exception
		 * type matches the compiler define and has a different name
		 */
		class json_exception final : public std::exception {
			ErrorReason m_reason = ErrorReason::Unknown;

			union data_t {
				char const *pointer;
				char token;

				explicit constexpr data_t( char const *p )
				  : pointer( p ) {}

				explicit constexpr data_t( char t )
				  : token( t ) {}
			} m_data{ nullptr };

			char const *m_parse_loc = nullptr;

		public:
			explicit json_exception( ) = default;

			explicit DAW_JSON_CPP26_CX_EXCEPT json_exception( ErrorReason reason )
			  : m_reason( reason ) {}

			explicit DAW_JSON_CPP26_CX_EXCEPT
			json_exception( json_details::missing_member mm )
			  : m_reason( ErrorReason::MemberNotFound )
			  , m_data( mm.member_name ) {}

			explicit DAW_JSON_CPP26_CX_EXCEPT
			json_exception( json_details::missing_token mt )
			  : m_reason( ErrorReason::ExpectedTokenNotFound )
			  , m_data( mt.token ) {}

			explicit DAW_JSON_CPP26_CX_EXCEPT
			json_exception( json_details::missing_member mm,
			                std::string_view location )
			  : m_reason( ErrorReason::MemberNotFound )
			  , m_data( mm.member_name )
			  , m_parse_loc( std::data( location ) ) {}

			explicit DAW_JSON_CPP26_CX_EXCEPT
			json_exception( json_details::missing_token mt, char const *location )
			  : m_reason( ErrorReason::ExpectedTokenNotFound )
			  , m_data( mt.token )
			  , m_parse_loc( location ) {}

			explicit DAW_JSON_CPP26_CX_EXCEPT json_exception( ErrorReason reason,
			                                                  char const *location )
			  : m_reason( reason )
			  , m_parse_loc( location ) {}

			[[nodiscard]] DAW_JSON_CPP26_CX_EXCEPT ErrorReason reason_type( ) const {
				return m_reason;
			}

			DAW_ATTRIB_NOINLINE [[nodiscard]] DAW_JSON_CPP26_CX_EXCEPT std::string
			reason( ) const {
#if defined( DAW_HAS_CLANG )
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wswitch-enum"
#endif
				switch( m_reason ) {
				case ErrorReason::MemberNotFound: {
					using namespace std::string_literals;
					auto result = "Could not find required class member '"s;
					result += m_data.pointer;
					result += '\'';
					return result;
				}
				case ErrorReason::ExpectedTokenNotFound: {
					using namespace std::string_literals;
					DAW_CPP23_STATIC_LOCAL constexpr std::string_view m =
					  "Could not find expected parse token '";
					auto result = std::string( );
					result.reserve( m.size( ) + 2 );
					result = m;
					result += m_data.token;
					result += '\'';
					return result;
				}
				default:
					return static_cast<std::string>( ( reason_message( m_reason ) ) );
				}
#if defined( DAW_HAS_CLANG )
#pragma clang diagnostic pop
#endif
			}

			DAW_ATTRIB_NOINLINE [[nodiscard]] constexpr char const *
			parse_location( ) const {
				return m_parse_loc;
			}

			DAW_ATTRIB_INLINE char const *what( ) const noexcept override {
				// reason_message returns a string_view to a literal
				return reason_message( m_reason ).data( );
			}

			json_exception( json_exception const & ) = default;
			json_exception( json_exception && ) noexcept = default;
			~json_exception( ) override = default;

			json_exception &operator=( json_exception const & ) = default;

			json_exception &operator=( json_exception && ) noexcept = default;
		};

		/***
		 * Helper to provide output formatted information about json_exception
		 * @param je json_exception to be formatted
		 * @param json_document the document that was parsed when je was thrown.
		 * The location is only shown when the error is inside of it.
		 * @return string representation of json_exception
		 */
		DAW_ATTRIB_NOINLINE [[nodiscard]] DAW_JSON_CPP26_CX_EXCEPT std::string
		to_formatted_string( json_exception const &je,
		                     std::string_view json_document ) {
			using namespace std::string_literals;
			std::string result = "reason: "s + je.reason( );
			char const *const first = std::data( json_document );
			char const *const last = daw::data_end( json_document );
			char const *const location = je.parse_location( );
			if( first == nullptr or location == nullptr or
			    std::less<>{ }( location, first ) or
			    std::less<>{ }( last, location ) ) {
				return result;
			}
			// The start of the line holding the error, first when there is no
			// newline before it
			char const *line_start = first;
			auto const line_no =
			  daw::algorithm::accumulate( first,
			                              location,
			                              std::size_t{ 1 },
			                              [&]( std::size_t count, char const &c ) {
				                              if( c == '\n' ) {
					                              line_start = &c + 1;
					                              ++count;
				                              }
				                              return count;
			                              } );
			auto const col_no =
			  static_cast<std::size_t>( location - line_start ) + 1U;
			// Up to 50 characters before the error, never before first, and the
			// character at the error unless it is at the end of the document
			auto const previous_char_count =
			  (std::min)( { static_cast<std::size_t>( 50 ),
			                static_cast<std::size_t>( location - first ) } );
			auto const loc_data =
			  std::string_view( location - previous_char_count,
			                    previous_char_count + ( location < last ? 1U : 0U ) );
			result += " \nlocation: near line: " + std::to_string( line_no ) +
			          " col: " + std::to_string( col_no ) + "\n\"";
#if not defined( DAW_JSON_NO_COLOUR )
			result += "\x1b[1m";
#endif
			result.reserve( result.size( ) + std::size( loc_data ) );
			result += daw::algorithm::accumulate( std::data( loc_data ),
			                                      daw::data_end( loc_data ),
			                                      std::string{ },
			                                      []( std::string s, char c )
			                                        DAW_CPP23_STATIC_CALL_OP {
				                                        switch( c ) {
				                                        case '\n':
				                                        case '\r':
					                                        break;
#if defined( DAW_JSON_NO_COLOUR )
				                                        case '"':
					                                        s += '\\';
					                                        [[fallthrough]];
#endif
				                                        default:
					                                        s += c;
					                                        break;
				                                        }
				                                        return s;
			                                        } );
#if not defined( DAW_JSON_NO_COLOUR )
			result += "\x1b[0m";
#endif
			result += "\"\n";
			return result;
		}

		/***
		 * Helper to provide output formatted information about json_exception
		 * @param je json_exception to be formatted
		 * @param json_document zero terminated document that was parsed when je
		 * was thrown. Use the std::string_view overload when the document is not
		 * zero terminated.
		 * @return string representation of json_exception
		 */
		DAW_ATTRIB_NOINLINE [[nodiscard]] DAW_JSON_CPP26_CX_EXCEPT std::string
		to_formatted_string( json_exception const &je,
		                     char const *json_document = nullptr ) {
			if( json_document == nullptr ) {
				using namespace std::string_literals;
				return "reason: "s + je.reason( );
			}
			return to_formatted_string( je, std::string_view( json_document ) );
		}
	} // namespace DAW_JSON_VER
} // namespace daw::json

// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include "daw/json/impl/daw_json_assert.h"
#include "daw/json/impl/daw_json_parse_array_iterator.h"
#include "daw/json/impl/daw_json_parse_kv_array_iterator.h"
#include "daw/json/impl/daw_json_parse_kv_class_iterator.h"
#include "daw/json/impl/daw_json_parse_name.h"
#include "daw/json/impl/daw_json_parse_real.h"
#include "daw/json/impl/daw_json_parse_std_string.h"
#include "daw/json/impl/daw_json_parse_string_need_slow.h"
#include "daw/json/impl/daw_json_parse_string_quote.h"
#include "daw/json/impl/daw_json_parse_unsigned_int.h"
#include "daw/json/impl/daw_json_parse_value_fwd.h"
#include "daw/json/impl/daw_json_traits.h"
#include "daw/json/impl/daw_json_value_fwd.h"

#include <daw/algorithms/daw_algorithm_find.h>
#include <daw/daw_arith_traits.h>
#include <daw/daw_attributes.h>
#include <daw/daw_callable.h>
#include <daw/daw_constant.h>
#include <daw/daw_cxmath.h>
#include <daw/daw_scope_guard.h>
#include <daw/traits/daw_traits_conditional.h>
#include <daw/traits/daw_traits_identity.h>

#include <cstddef>
#include <cstdint>
#include <daw/stdinc/data_access.h>
#include <daw/stdinc/tuple_traits.h>
#include <type_traits>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details {
			/***
			 * Depending on the type of literal, it may always be quoted, sometimes,
			 * or never.  This method handles the always and sometimes cases.
			 * In checked input, ensures State has more data.
			 * @tparam literal_as_string Is the literal being parsed enclosed in
			 * quotes.
			 * @tparam AtEnd Whether this call is consuming an optional closing quote
			 * after the literal has been parsed
			 * @tparam ParseState ParseState idiom
			 * @param parse_state Current parsing state
			 */
			template<options::LiteralAsStringOpt literal_as_string,
			         bool AtEnd = false, typename ParseState>
			DAW_ATTRIB_INLINE constexpr void
			skip_quote_when_literal_as_string( ParseState &parse_state ) {
				if constexpr( literal_as_string ==
				              options::LiteralAsStringOpt::Always ) {
					daw_json_assert_weak( parse_state.is_quotes_checked( ),
					                      ErrorReason::InvalidNumberUnexpectedQuoting,
					                      parse_state );
					parse_state.remove_prefix( );
				} else if constexpr( literal_as_string ==
				                     options::LiteralAsStringOpt::Maybe ) {
					if constexpr( not AtEnd ) {
						daw_json_assert_weak( parse_state.has_more( ),
						                      ErrorReason::UnexpectedEndOfData,
						                      parse_state );
					}
					if( parse_state.has_more( ) and parse_state.front( ) == '"' ) {
						parse_state.remove_prefix( );
					}
				}
			}

			/// @brief A comment can directly follow a value, skip it before
			/// checking for the end of the value.  Without comments the end check
			/// already accepts whitespace
			template<typename ParseState>
			DAW_ATTRIB_INLINE constexpr void
			skip_comments_after_value( ParseState &parse_state ) {
				if constexpr( not std::is_same_v<typename ParseState::CommentPolicy,
				                                 NoCommentSkippingPolicy> ) {
					parse_state.trim_left( );
				}
			}

			/// @brief The member a class mapping is parsed as when its
			/// json_data_contract maps it to another member, as json_type_alias and
			/// json_class_map do.  void for a class parsed from its members
			template<typename JsonMember, typename = void>
			struct class_contract_member {
				using type = void;
			};

			template<typename JsonMember>
			struct class_contract_member<
			  JsonMember,
			  std::void_t<typename json_data_contract_trait_t<
			    typename JsonMember::wrapped_type>::json_member>> {
				using type = typename json_data_contract_trait_t<
				  typename JsonMember::wrapped_type>::json_member;
			};

			/// @brief How the value of a member may appear in the JSON.  A member that
			/// was skipped is parsed from its known range, and a skipped string's
			/// range has lost its quotes.  Any other value keeps its first character,
			/// which the parsers of a known range check
			struct skipped_value_kinds {
				bool string;
				bool non_string;
			};

			template<typename JsonMember>
			[[nodiscard]] constexpr skipped_value_kinds allowed_skipped_values( ) {
				if constexpr( is_json_nullable_v<JsonMember> ) {
					// A null value is a missing member, that is handled before
					return allowed_skipped_values<typename JsonMember::member_type>( );
				} else {
					constexpr auto type = JsonMember::expected_type;
					if constexpr( type == JsonParseTypes::Real or
					              type == JsonParseTypes::Signed or
					              type == JsonParseTypes::Unsigned or
					              type == JsonParseTypes::Bool ) {
						constexpr auto quoting = JsonMember::literal_as_string;
						return { quoting != options::LiteralAsStringOpt::Never,
						         quoting != options::LiteralAsStringOpt::Always };
					} else if constexpr( type == JsonParseTypes::StringRaw or
					                     type == JsonParseTypes::StringEscaped or
					                     type == JsonParseTypes::StringInsitu or
					                     type == JsonParseTypes::Date ) {
						return { true, false };
					} else if constexpr( type == JsonParseTypes::Class ) {
						using contract_member =
						  typename class_contract_member<JsonMember>::type;
						if constexpr( std::is_void_v<contract_member> ) {
							return { false, true };
						} else {
							return allowed_skipped_values<contract_member>( );
						}
					} else if constexpr( type == JsonParseTypes::KeyValue or
					                     type == JsonParseTypes::Array or
					                     type == JsonParseTypes::SizedArray or
					                     type == JsonParseTypes::KeyValueArray or
					                     type == JsonParseTypes::Tuple ) {
						return { false, true };
					} else if constexpr( type == JsonParseTypes::Custom ) {
						if constexpr( JsonMember::custom_json_type ==
						              options::JsonCustomTypes::String ) {
							return { true, false };
						} else {
							return { true, true };
						}
					} else {
						// Variants and raw values can be any JSON type
						return { true, true };
					}
				}
			}

			/// @brief The ErrorReason when a skipped value is not as JsonMember
			/// allows.  It is the one the in order parsers give
			template<typename JsonMember>
			[[nodiscard]] constexpr ErrorReason skipped_value_error( ) {
				if constexpr( is_json_nullable_v<JsonMember> ) {
					return skipped_value_error<typename JsonMember::member_type>( );
				} else {
					constexpr auto type = JsonMember::expected_type;
					if constexpr( type == JsonParseTypes::Real or
					              type == JsonParseTypes::Signed or
					              type == JsonParseTypes::Unsigned or
					              type == JsonParseTypes::Bool ) {
						if constexpr( JsonMember::literal_as_string ==
						              options::LiteralAsStringOpt::Always ) {
							return ErrorReason::InvalidNumberUnexpectedQuoting;
						} else if constexpr( type == JsonParseTypes::Bool ) {
							return ErrorReason::InvalidLiteral;
						} else {
							return ErrorReason::InvalidNumberStart;
						}
					} else if constexpr( type == JsonParseTypes::Class ) {
						using contract_member =
						  typename class_contract_member<JsonMember>::type;
						if constexpr( std::is_void_v<contract_member> ) {
							return ErrorReason::InvalidClassStart;
						} else {
							return skipped_value_error<contract_member>( );
						}
					} else if constexpr( type == JsonParseTypes::KeyValue ) {
						return ErrorReason::ExpectedKeyValueToStartWithBrace;
					} else if constexpr( type == JsonParseTypes::KeyValueArray ) {
						return ErrorReason::ExpectedKeyValueArrayToStartWithBracket;
					} else if constexpr( type == JsonParseTypes::Array or
					                     type == JsonParseTypes::SizedArray or
					                     type == JsonParseTypes::Tuple ) {
						return ErrorReason::InvalidArrayStart;
					} else {
						return ErrorReason::InvalidString;
					}
				}
			}

			/// @brief Is JsonMember a raw value, through any nullable
			template<typename JsonMember>
			[[nodiscard]] constexpr bool is_raw_value_member( ) {
				if constexpr( is_json_nullable_v<JsonMember> ) {
					return is_raw_value_member<typename JsonMember::member_type>( );
				} else {
					return JsonMember::expected_type == JsonParseTypes::Unknown;
				}
			}

			/// @brief A member that was skipped is parsed from the range of its
			/// value.  Check the value is as JsonMember allows, and give a raw value
			/// back its quotes.  The range of a skipped string starts after its
			/// opening quote, any other value's at its first character.  A value is
			/// after the opening brace or bracket of its class, so the character
			/// before it can be read
			/// @param loc the range of the skipped value, not null
			template<typename JsonMember, typename ParseState>
			DAW_ATTRIB_INLINE constexpr void
			check_skipped_value( ParseState &loc ) {
				constexpr auto allowed = allowed_skipped_values<JsonMember>( );
				constexpr bool check_kind = not( allowed.string and allowed.non_string );
				if constexpr( check_kind or is_raw_value_member<JsonMember>( ) ) {
					[[maybe_unused]] bool const is_string =
					  loc.class_first < loc.first and *std::prev( loc.first ) == '"';
					if constexpr( check_kind ) {
						daw_json_assert_weak( is_string ? allowed.string
						                                : allowed.non_string,
						                      skipped_value_error<JsonMember>( ),
						                      loc );
					}
					if constexpr( is_raw_value_member<JsonMember>( ) ) {
						// A raw value is the JSON text, so a string keeps its quotes
						if( is_string ) {
							--loc.first;
							++loc.last;
						}
					}
				}
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] constexpr json_result_t<JsonMember>
			parse_value_real( ParseState &parse_state ) {
				using constructor_t = json_constructor_t<JsonMember>;
				using element_t = json_base_type_t<JsonMember>;

				if constexpr( JsonMember::literal_as_string !=
				              options::LiteralAsStringOpt::Never ) {
					if constexpr( not KnownBounds ) {
						skip_quote_when_literal_as_string<JsonMember::literal_as_string>(
						  parse_state );
					}
					if constexpr( JsonMember::allow_number_errors ==
					                options::JsonNumberErrors::AllowInf or
					              JsonMember::allow_number_errors ==
					                options::JsonNumberErrors::AllowNanInf ) {
						element_t sign = element_t( 1.0 );
						if( parse_state.front( ) == '-' ) {
							sign = element_t( -1.0 );
							++parse_state.first;
						}
						// Looking for Inf as that will match Infinity too.
						if( parse_state.starts_with_skip( "Inf" ) ) {
							if( not( parse_state.starts_with_skip( "\"" ) or
							         parse_state.starts_with_skip( "inity\"" ) ) ) {
								daw_json_error( true, ErrorReason::InvalidString, parse_state );
							}
							if constexpr( KnownBounds ) {
								daw_json_assert_weak( parse_state.empty( ),
								                      ErrorReason::InvalidNumber,
								                      parse_state );
							} else {
								skip_comments_after_value( parse_state );
								daw_json_assert_weak( parse_state.empty( ) or
								                        parse_policy_details::at_end_of_item(
								                          parse_state.front( ) ),
								                      ErrorReason::InvalidEndOfValue,
								                      parse_state );
							}
							return daw::cxmath::copy_sign(
							  daw::numeric_limits<element_t>::infinity( ), sign );
						} else if( sign < element_t( 0 ) ) {
							parse_state.first--;
						}
					}
					if constexpr( JsonMember::allow_number_errors ==
					                options::JsonNumberErrors::AllowNaN or
					              JsonMember::allow_number_errors ==
					                options::JsonNumberErrors::AllowNanInf ) {
						if( parse_state.starts_with( "NaN" ) ) {
							parse_state.template move_to_next_of<'"'>( );
							parse_state.remove_prefix( );
							if constexpr( KnownBounds ) {
								daw_json_assert_weak( parse_state.empty( ),
								                      ErrorReason::InvalidNumber,
								                      parse_state );
							} else {
								skip_comments_after_value( parse_state );
								daw_json_assert_weak( parse_state.empty( ) or
								                        parse_policy_details::at_end_of_item(
								                          parse_state.front( ) ),
								                      ErrorReason::InvalidEndOfValue,
								                      parse_state );
							}
							return daw::numeric_limits<element_t>::quiet_NaN( );
						}
					}
				}
				if constexpr( KnownBounds and JsonMember::literal_as_string ==
				                                options::LiteralAsStringOpt::Never ) {
					return construct_value<json_result_t<JsonMember>, constructor_t>(
					  parse_state, parse_real<element_t, true>( parse_state ) );
				} else {
					daw_json_assert_weak(
					  parse_state.has_more( ) and
					    parse_policy_details::is_number_start( parse_state.front( ) ),
					  ErrorReason::InvalidNumberStart,
					  parse_state );

					auto result =
					  construct_value<json_result_t<JsonMember>, constructor_t>(
					    parse_state, parse_real<element_t, false>( parse_state ) );

					if constexpr( KnownBounds ) {
						daw_json_assert_weak(
						  parse_state.empty( ) or
						    parse_policy_details::at_end_of_item( parse_state.front( ) ),
						  ErrorReason::InvalidEndOfValue,
						  parse_state );
					} else {
						if constexpr( JsonMember::literal_as_string !=
						              options::LiteralAsStringOpt::Never ) {
							skip_quote_when_literal_as_string<JsonMember::literal_as_string,
							                                  true>( parse_state );
						}
						skip_comments_after_value( parse_state );
						daw_json_assert_weak(
						  parse_state.empty( ) or
						    parse_policy_details::at_end_of_item( parse_state.front( ) ),
						  ErrorReason::InvalidEndOfValue,
						  parse_state );
					}
					return result;
				}
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value_signed( ParseState &parse_state ) {
				using constructor_t = json_constructor_t<JsonMember>;
				using element_t = json_base_type_t<JsonMember>;
				using int_type =
				  typename daw::conditional_t<std::is_enum_v<element_t>,
					                            std::underlying_type<element_t>,
					                            daw::traits::identity<element_t>>::type;

				static_assert( daw::is_signed_v<int_type>, "Expected signed type" );
				if constexpr( KnownBounds ) {
					daw_json_assert_weak(
					  parse_policy_details::is_number_start( parse_state.front( ) ),
					  ErrorReason::InvalidNumberStart,
					  parse_state );
				} else {
					if constexpr( JsonMember::literal_as_string !=
					              options::LiteralAsStringOpt::Never ) {
						skip_quote_when_literal_as_string<JsonMember::literal_as_string>(
						  parse_state );
					} else if constexpr( not ParseState::is_zero_terminated_string ) {
						daw_json_assert_weak( parse_state.has_more( ),
						                      ErrorReason::UnexpectedEndOfData,
						                      parse_state );
					}
				}
				auto const sign = static_cast<int_type>(
				  parse_policy_details::validate_signed_first( parse_state ) );
				using uint_type =
				  typename daw::conditional_t<daw::is_system_integral_v<int_type>,
					                            daw::make_unsigned<int_type>,
					                            daw::traits::identity<int_type>>::type;
				auto parsed_val =
				  to_signed<JsonMember::range_check != options::JsonRangeCheck::Never>(
				    unsigned_parser<uint_type, JsonMember::range_check, KnownBounds>(
				      parse_state ),
				    sign );

				if constexpr( KnownBounds ) {
					return construct_value<json_result_t<JsonMember>, constructor_t>(
					  parse_state, static_cast<element_t>( parsed_val ) );
				} else {
					auto result =
					  construct_value<json_result_t<JsonMember>, constructor_t>(
					    parse_state, static_cast<element_t>( parsed_val ) );
					if constexpr( JsonMember::literal_as_string !=
					              options::LiteralAsStringOpt::Never ) {
						skip_quote_when_literal_as_string<JsonMember::literal_as_string,
						                                  true>( parse_state );
					}
					parse_state.trim_left( );
					daw_json_assert_weak(
					  not parse_state.has_more( ) or
					    parse_policy_details::at_end_of_item( parse_state.front( ) ),
					  ErrorReason::InvalidEndOfValue,
					  parse_state );
					return result;
				}
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value_unsigned( ParseState &parse_state ) {
				using constructor_t = json_constructor_t<JsonMember>;
				using element_t = json_base_type_t<JsonMember>;
				using uint_type =
				  typename daw::conditional_t<std::is_enum_v<element_t>,
					                            std::underlying_type<element_t>,
					                            daw::traits::identity<element_t>>::type;

				if constexpr( KnownBounds ) {
					parse_policy_details::validate_unsigned_first( parse_state );

					return construct_value<json_result_t<JsonMember>, constructor_t>(
					  parse_state,
					  unsigned_parser<uint_type, JsonMember::range_check, KnownBounds>(
					    parse_state ) );
				} else {
					if constexpr( JsonMember::literal_as_string !=
					              options::LiteralAsStringOpt::Never ) {
						skip_quote_when_literal_as_string<JsonMember::literal_as_string>(
						  parse_state );
						if constexpr( not ParseState::is_zero_terminated_string ) {
							daw_json_assert_weak( parse_state.has_more( ),
							                      ErrorReason::UnexpectedEndOfData,
							                      parse_state );
						}
					} else if constexpr( not ParseState::is_zero_terminated_string ) {
						daw_json_assert_weak( parse_state.has_more( ),
						                      ErrorReason::UnexpectedEndOfData,
						                      parse_state );
					}
					daw_json_assert_weak(
					  parse_policy_details::is_number( parse_state.front( ) ),
					  ErrorReason::InvalidNumber,
					  parse_state );
					auto result =
					  construct_value<json_result_t<JsonMember>, constructor_t>(
					    parse_state,
					    unsigned_parser<uint_type, JsonMember::range_check, KnownBounds>(
					      parse_state ) );
					if constexpr( JsonMember::literal_as_string !=
					              options::LiteralAsStringOpt::Never ) {
						skip_quote_when_literal_as_string<JsonMember::literal_as_string,
						                                  true>( parse_state );
					}
					skip_comments_after_value( parse_state );
					daw_json_assert_weak(
					  not parse_state.has_more( ) or
					    parse_policy_details::at_end_of_item( parse_state.front( ) ),
					  ErrorReason::InvalidEndOfValue,
					  parse_state );
					return result;
				}
			}

			/// @brief Parses a JsonMember value with parse_value
			template<typename JsonMember>
			struct value_parser {
				template<bool KnownBounds, typename ParseState>
				[[nodiscard]] DAW_ATTRIB_INLINE constexpr json_result_t<JsonMember>
				parse( ParseState &parse_state ) const {
					return parse_value<JsonMember,
					                   KnownBounds,
					                   JsonMember::expected_type>( parse_state );
				}
			};

			/// @param base_parser parses the value when it is not null
			template<
			  typename JsonMember, bool KnownBounds, typename ParseState,
			  typename BaseParser = value_parser<typename JsonMember::member_type>>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value_null( ParseState &parse_state,
			                  BaseParser const &base_parser = BaseParser{ } ) {

				using constructor_t = json_constructor_t<JsonMember>;
				auto const construct_empty = [&] {
					if constexpr( daw::is_callable_v<
					                constructor_t,
					                concepts::construct_nullable_with_empty_t> ) {
						return construct_value<typename JsonMember::wrapped_type,
						                       constructor_t>(
						  parse_state, concepts::construct_nullable_with_empty );
					} else {
						return construct_value<typename JsonMember::wrapped_type,
						                       constructor_t>( parse_state );
					}
				};

				using base_member_type = typename JsonMember::member_type;
				static_assert( not std::is_same_v<base_member_type, JsonMember> );
				if constexpr( KnownBounds ) {
					// skip_value will leave a null parse_state
					if( parse_state.is_null( ) ) {
						return construct_empty( );
					}
					return construct_value<base_member_type, constructor_t>(
					  parse_state, base_parser.template parse<true>( parse_state ) );
				} else if constexpr( ParseState::is_unchecked_input ) {
					if( not parse_state.has_more( ) or
					    parse_state.is_at_token_after_value( ) ) {
						return construct_empty( );
					}
					if( parse_state.front( ) == 'n' ) {
						parse_state.remove_prefix( 4 );
						parse_state.trim_left_unchecked( );
						return construct_empty( );
					}
					return construct_value<base_member_type, constructor_t>(
					  parse_state, base_parser.template parse<false>( parse_state ) );
				} else {
					if( parse_state.is_null( ) ) {
						return construct_empty( );
					}
					// The member is there, so it has a value.  A missing member is
					// the null state above
					daw_json_assert_weak( parse_state.has_more( ),
					                      ErrorReason::UnexpectedEndOfData,
					                      parse_state );
					daw_json_assert_weak( not parse_state.is_at_token_after_value( ),
					                      ErrorReason::InvalidStartOfValue,
					                      parse_state );
					if( parse_state.starts_with( "null" ) ) {
						parse_state.remove_prefix( 4 );
						// Trim first, a comment can directly follow the literal
						parse_state.trim_left_checked( );
						daw_json_assert_weak(
						  not parse_state.has_more( ) or
						    parse_policy_details::at_end_of_item( parse_state.front( ) ),
						  ErrorReason::InvalidLiteral,
						  parse_state );
						return construct_empty( );
					}
					using parse_to_t = json_result_t<base_member_type>;
					if constexpr( not std::is_move_constructible_v<parse_to_t> and
					              not std::is_copy_constructible_v<parse_to_t> ) {
						static_assert(
						  daw::is_callable_v<
						    concepts::nullable_value_traits<json_result_t<JsonMember>>,
						    concepts::construct_nullable_with_pointer_t,
						    parse_to_t *> );
						return construct_value<base_member_type, constructor_t>(
						  parse_state,
						  concepts::construct_nullable_with_pointer,
						  new parse_to_t{
						    base_parser.template parse<false>( parse_state ) } );
					} else {
						return construct_value<base_member_type, constructor_t>(
						  parse_state, base_parser.template parse<false>( parse_state ) );
					}
				}
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value_bool( ParseState &parse_state ) {
				using constructor_t = json_constructor_t<JsonMember>;

				if constexpr( KnownBounds ) {
					if constexpr( ParseState::is_unchecked_input ) {
						return static_cast<bool>( parse_state.counter );
					} else {
						// The range may be the contents of a quoted bool, so it must be
						// exactly true or false
						if( std::size( parse_state ) == 4 and
						    parse_state.starts_with( "true" ) ) {
							return construct_value<json_result_t<JsonMember>, constructor_t>(
							  parse_state, true );
						}
						if( std::size( parse_state ) == 5 and
						    parse_state.starts_with( "false" ) ) {
							return construct_value<json_result_t<JsonMember>, constructor_t>(
							  parse_state, false );
						}
						daw_json_error( true, ErrorReason::InvalidLiteral, parse_state );
					}
				} else {
					// Beginning quotes
					if constexpr( JsonMember::literal_as_string !=
					              options::LiteralAsStringOpt::Never ) {
						skip_quote_when_literal_as_string<JsonMember::literal_as_string>(
						  parse_state );
					}
					bool result = false;
					if constexpr( ParseState::is_unchecked_input ) {
						if( parse_state.front( ) == 't' ) /* true */ {
							result = true;
							parse_state.remove_prefix( 4 );
						} else /* false */ {
							parse_state.remove_prefix( 5 );
						}
					} else {
						if( parse_state.starts_with( "true" ) ) {
							parse_state.remove_prefix( 4 );
							result = true;
						} else if( parse_state.starts_with( "false" ) ) {
							parse_state.remove_prefix( 5 );
						} else {
							daw_json_error( true, ErrorReason::InvalidLiteral, parse_state );
						}
					}
					// Trailing quotes
					if constexpr( JsonMember::literal_as_string !=
					              options::LiteralAsStringOpt::Never ) {
						skip_quote_when_literal_as_string<JsonMember::literal_as_string,
						                                  true>( parse_state );
					}
					parse_state.trim_left( );
					daw_json_assert_weak(
					  not parse_state.has_more( ) or
					    parse_policy_details::at_end_of_item( parse_state.front( ) ),
					  ErrorReason::InvalidEndOfValue,
					  parse_state );
					return construct_value<json_result_t<JsonMember>, constructor_t>(
					  parse_state, result );
				}
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value_string_raw( ParseState &parse_state ) {

				using constructor_t = json_constructor_t<JsonMember>;
				if constexpr( KnownBounds ) {
					return construct_value<json_result_t<JsonMember>, constructor_t>(
					  parse_state, std::data( parse_state ), std::size( parse_state ) );
				} else {
					if constexpr( JsonMember::allow_escape_character ==
					              options::AllowEscapeCharacter::Allow ) {
						auto const str = skip_string( parse_state );
						return construct_value<json_result_t<JsonMember>, constructor_t>(
						  parse_state, std::data( str ), std::size( str ) );
					} else {
						parse_state.remove_prefix( );

						char const *const first = parse_state.first;
						parse_state.template move_to_next_of<'"'>( );
						char const *const last = parse_state.first;
						parse_state.remove_prefix( );
						return construct_value<json_result_t<JsonMember>, constructor_t>(
						  parse_state, first, static_cast<std::size_t>( last - first ) );
					}
				}
			}

			/***
			 * We know that we are constructing a std::string or
			 * std::optional<std::string> We can take advantage of this and reduce
			 * the allocator time by presizing the string up front and then using a
			 * pointer to the data( ).
			 */
			template<typename JsonMember>
			DAW_CPP20_CONCEPT can_parse_to_stdstring_fast_v =
			  can_single_allocation_string_v<json_result_t<JsonMember>> or
			  can_single_allocation_string_v<json_base_type_t<JsonMember>>;

			DAW_JSON_MAKE_REQ_TYPE_ALIAS_TRAIT_NT( has_json_member_constructor_v,
			                                       json_constructor_t<T> );

			DAW_JSON_MAKE_REQ_TYPE_ALIAS_TRAIT_NT( has_json_member_parse_to_v,
			                                       json_result_t<T> );

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr json_result_t<JsonMember>
			parse_value_string_escaped( ParseState &parse_state ) {
				static_assert( has_json_member_constructor_v<JsonMember> );
				static_assert( has_json_member_parse_to_v<JsonMember> );
				if constexpr( not KnownBounds ) {
					daw_json_ensure( not parse_state.empty( ),
					                 ErrorReason::UnexpectedNull );
				}
				using constructor_t = json_constructor_t<JsonMember>;
				if constexpr( can_parse_to_stdstring_fast_v<JsonMember> ) {
					using AllowHighEightbits =
					  std::bool_constant<JsonMember::eight_bit_mode !=
						                   options::EightBitModes::DisallowHigh>;
					auto parse_state2 =
					  KnownBounds ? parse_state : skip_string( parse_state );
					if( not AllowHighEightbits::value or
					    needs_slow_path( parse_state2 ) ) {
						// There are escapes in the string
						return parse_string_known_stdstring<AllowHighEightbits::value,
						                                    JsonMember,
						                                    true>( parse_state2 );
					}
					// There are no escapes in the string, we can just use the ptr/size
					// ctor
					return construct_value<json_result_t<JsonMember>, constructor_t>(
					  parse_state,
					  std::data( parse_state2 ),
					  daw::data_end( parse_state2 ) );
				} else {
					auto parse_state2 =
					  KnownBounds ? parse_state : skip_string( parse_state );
					using AllowHighEightbits =
					  std::bool_constant<JsonMember::eight_bit_mode !=
						                   options::EightBitModes::DisallowHigh>;
					if( not AllowHighEightbits::value or
					    needs_slow_path( parse_state2 ) ) {
						// There are escapes in the string
						return parse_string_known_stdstring<AllowHighEightbits::value,
						                                    JsonMember,
						                                    true>( parse_state2 );
					}
					// There are no escapes in the string, we can just use the ptr/size
					// ctor
					return construct_value<json_result_t<JsonMember>, constructor_t>(
					  parse_state, std::data( parse_state2 ), std::size( parse_state2 ) );
				}
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value_date( ParseState &parse_state ) {

				daw_json_assert_weak( parse_state.has_more( ),
				                      ErrorReason::UnexpectedEndOfData,
				                      parse_state );
				auto str = KnownBounds ? parse_state : skip_string( parse_state );
				using constructor_t = json_constructor_t<JsonMember>;
				return construct_value<json_result_t<JsonMember>, constructor_t>(
				  parse_state, std::data( str ), std::size( str ) );
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] static constexpr json_result_t<JsonMember>
			parse_value_custom( ParseState &parse_state ) {

				auto const str = [&] {
					if constexpr( JsonMember::custom_json_type ==
					              options::JsonCustomTypes::String ) {
						if constexpr( KnownBounds ) {
							return parse_state;
						} else {
							return skip_string( parse_state );
						}
					} else if constexpr( JsonMember::custom_json_type ==
					                     options::JsonCustomTypes::Literal ) {
						return KnownBounds ? parse_state : skip_literal( parse_state );
					} else {
						static_assert( JsonMember::custom_json_type ==
						               options::JsonCustomTypes::Any );
						// If we are a root object, parse_state will have the quotes and
						// KnownBounds cannot be true This tells us that there is an array
						// start '[' or a member name previous to current position
						if constexpr( KnownBounds ) {
							auto result = parse_state;
							if( *( result.first - 1 ) == '"' ) {
								result.first--;
								result.last++;
							}
							return result;
						} else {
							if( parse_state.front( ) == '"' ) {
								return skip_string<true>( parse_state );
							}
							return skip_value( parse_state );
						}
					}
				}( );
				if constexpr( JsonMember::custom_json_type !=
				              options::JsonCustomTypes::Any ) {
					daw_json_assert_weak( str.has_more( ) and not( str.front( ) == '[' or
					                                               str.front( ) == '{' ),
					                      ErrorReason::InvalidStartOfValue,
					                      str );
				}
				using constructor_t = typename JsonMember::from_converter_t;
				return construct_value<json_result_t<JsonMember>, constructor_t>(
				  parse_state, std::string_view( std::data( str ), std::size( str ) ) );
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value_class( ParseState &parse_state ) {

				using element_t = typename JsonMember::wrapped_type;
				daw_json_assert_weak( parse_state.has_more( ),
				                      ErrorReason::UnexpectedEndOfData,
				                      parse_state );

				if constexpr( is_deduced_empty_class_v<JsonMember> ) {
					if constexpr( not KnownBounds ) {
						auto const old_class_pos = parse_state.get_class_position( );
						parse_state.set_class_position( );
						parse_state.remove_prefix( );
						parse_state.trim_left( );
						parse_state.trim_left_checked( );
						parse_state.move_next_member_or_end( );
						parse_state.move_to_next_class_member( );
						(void)parse_state.skip_class( );
						parse_state.trim_left_checked( );
						parse_state.set_class_position( old_class_pos );
					}
					return json_result_t<JsonMember>{ };
				} else if constexpr( KnownBounds ) {
					return json_data_contract_trait_t<element_t>::
					  template parse_to_class<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( is_pinned_type_v<element_t> ) {
					auto const run_after_parse = daw::on_exit_success( [&] {
						parse_state.trim_left_checked( );
					} );
					(void)run_after_parse;
					return json_data_contract_trait_t<element_t>::
					  template parse_to_class<JsonMember, KnownBounds>( parse_state );
				} else {
					auto result = json_data_contract_trait_t<element_t>::
					  template parse_to_class<JsonMember, KnownBounds>( parse_state );
					parse_state.trim_left_checked( );
					return result;
				}
			}

#if defined( DAW_JSON_HAS_REFLECTION )
			template<typename JsonMember, bool /*KnownBounds*/, typename ParseState>
			constexpr json_result_t<JsonMember>
			parse_value_reflected_class( ParseState &parse_state ) {
				daw_json_assert_weak( parse_state.has_more( ),
				                      ErrorReason::UnexpectedEndOfData,
				                      parse_state );

				return JsonMember::parse_to_class( parse_state );
			}
#endif

			/**
			 * Parse a key_value pair encoded as a json object where the keys are
			 * the member names
			 * @tparam JsonMember json_key_value type
			 * @tparam ParseState Input range type
			 * @param parse_state ParseState of input to parse
			 * @return Constructed key_value container
			 */
			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] static constexpr json_result_t<JsonMember>
			parse_value_keyvalue( ParseState &parse_state ) {

				static_assert( JsonMember::expected_type == JsonParseTypes::KeyValue,
				               "Expected a json_key_value" );
				daw_json_assert_weak( parse_state.is_opening_brace_checked( ),
				                      ErrorReason::ExpectedKeyValueToStartWithBrace,
				                      parse_state );

				parse_state.remove_prefix( );
				parse_state.trim_left( );

				using iter_t =
				  json_parse_kv_class_iterator<JsonMember,
					                             ParseState,
					                             can_be_random_iterator_v<KnownBounds>>;

				using constructor_t = json_constructor_t<JsonMember>;
				return construct_value<json_result_t<JsonMember>, constructor_t>(
				  parse_state, iter_t( parse_state ), iter_t( ) );
			}

			/**
			 * Parse a key_value pair encoded as a json object where the keys are
			 * the member names
			 * @tparam JsonMember json_key_value type
			 * @tparam ParseState Input ParseState type
			 * @param parse_state ParseState of input to parse
			 * @return Constructed key_value container
			 */
			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] static constexpr json_result_t<JsonMember>
			parse_value_keyvalue_array( ParseState &parse_state ) {

				static_assert( JsonMember::expected_type ==
				                 JsonParseTypes::KeyValueArray,
				               "Expected a json_key_value" );
				daw_json_assert_weak(
				  parse_state.is_opening_bracket_checked( ),
				  ErrorReason::ExpectedKeyValueArrayToStartWithBracket,
				  parse_state );

				parse_state.remove_prefix( );

				using iter_t =
				  json_parse_kv_array_iterator<JsonMember,
					                             ParseState,
					                             can_be_random_iterator_v<KnownBounds>>;
				using constructor_t = json_constructor_t<JsonMember>;
				return construct_value<json_result_t<JsonMember>, constructor_t>(
				  parse_state, iter_t( parse_state ), iter_t( ) );
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] static constexpr json_result_t<JsonMember>
			parse_value_array( ParseState &parse_state ) {
				parse_state.trim_left( );
				daw_json_assert_weak( parse_state.is_opening_bracket_checked( ),
				                      ErrorReason::InvalidArrayStart,
				                      parse_state );
				parse_state.remove_prefix( );
				parse_state.trim_left( );
				// TODO: add parse option to disable random access iterators. This is
				// coding to the implementations

				using iterator_t =
				  json_parse_array_iterator<JsonMember,
					                          ParseState,
					                          can_be_random_iterator_v<KnownBounds>>;
				using constructor_t = json_constructor_t<JsonMember>;
#if defined( DAW_JSON_HAS_CPP23_RANGE_CTOR )
				if constexpr( KnownBounds and
				              is_vector_default_constructor_v<constructor_t> ) {
					// A counter above 0 only comes from skipping this array, so it is
					// the exact top level comma count.  Known bounds without a skip,
					// e.g. from_json<T, true>, leave it at 0
					if( parse_state.counter > 0 ) {
						using counted_iterator_t =
						  json_parse_array_counted_iterator<iterator_t>;
						static_assert(
						  std::ranges::sized_range<
						    iter_range_t<counted_iterator_t, json_parse_array_sized_end>> );
						return construct_value<json_result_t<JsonMember>, constructor_t>(
						  parse_state,
						  counted_iterator_t(
						    iterator_t( parse_state ),
						    static_cast<std::ptrdiff_t>( parse_state.counter + 1U ) ),
						  json_parse_array_sized_end{ } );
					}
				}
#endif
				auto size_hint = std::size_t{ 0 };
				if constexpr( KnownBounds ) {
					// When the array was skipped earlier, counter holds its top level
					// comma count.  It is only a hint, as a caller can pass known bounds
					// without having skipped it.  Each element needs at least one
					// character and a separator, so the bytes left bound it
					if( parse_state.has_more( ) and parse_state.front( ) != ']' ) {
						auto const max_elements =
						  static_cast<std::size_t>( parse_state.last - parse_state.first ) /
						  2U;
						size_hint = parse_state.counter < max_elements
						              ? parse_state.counter + 1U
						              : max_elements;
					}
				}
				return construct_value<json_result_t<JsonMember>, constructor_t>(
				  parse_state, iterator_t( parse_state, size_hint ), iterator_t( ) );
			}

			/// @brief Parse a sized array whose size sz was already found
			template<typename JsonMember, bool KnownBounds, typename ParseState,
			         typename Size>
			[[nodiscard]] static constexpr json_result_t<JsonMember>
			parse_value_sz_array_sized( ParseState &parse_state, Size const sz ) {

				if constexpr( KnownBounds and ParseState::is_unchecked_input ) {
					// We have the requested size and the actual size.  Let's see if they
					// match
					auto cnt = static_cast<std::ptrdiff_t>( parse_state.counter );
					daw_json_ensure( sz >= 0 and ( cnt < 0 or parse_state.counter == sz ),
					                 ErrorReason::NumberOutOfRange,
					                 parse_state );
				}
				parse_state.trim_left( );
				daw_json_assert_weak( parse_state.is_opening_bracket_checked( ),
				                      ErrorReason::InvalidArrayStart,
				                      parse_state );
				parse_state.remove_prefix( );
				parse_state.trim_left( );
				// TODO: add parse option to disable random access iterators. This is
				// coding to the implementations
				using iterator_t =
				  json_parse_array_iterator<JsonMember, ParseState, false>;
				using constructor_t = json_constructor_t<JsonMember>;
				return construct_value<json_result_t<JsonMember>, constructor_t>(
				  parse_state,
				  iterator_t( parse_state ),
				  iterator_t( ),
				  static_cast<std::size_t>( sz ) );
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] static constexpr json_result_t<JsonMember>
			parse_value_sz_array( ParseState &parse_state ) {
				// Class mappings give a sized array its size through
				// sized_array_parser.  This is only reached when one is parsed on
				// its own, e.g. from_json<json_sized_array_no_name<...>>, json_value
				// as, or as an array/tuple element.  There is no class to find the
				// size member in then, so it could never succeed
				static_assert( daw::deduced_false_v<JsonMember>,
				               "A sized array must be a member of a class mapping, its "
				               "size member is looked up in that class" );

				using size_member = dependent_member_t<JsonMember>;

				// The class is read again to find the size, nothing is decoded in
				// place
				using size_state_t = typename ParseState::without_string_mutation_type;
				auto [parse_state2, is_found] = find_range<size_state_t>(
				  size_state_t( parse_state.class_first, parse_state.last ),
				  size_member::name );

				daw_json_ensure(
				  is_found,
				  missing_member( std::string_view( std::data( size_member::name ),
					                                  std::size( size_member::name ) ) ),
				  parse_state );
				return parse_value_sz_array_sized<JsonMember, KnownBounds>(
				  parse_state,
				  parse_value<size_member, false, size_member::expected_type>(
				    parse_state2 ) );
			}

			/// @brief Parses a sized array, also when nullable.  get_size gives the
			/// size and is only called when there is a value to parse
			template<typename JsonMember, typename GetSize>
			struct sized_array_parser {
				GetSize get_size;

				template<bool KnownBounds, typename ParseState>
				[[nodiscard]] constexpr json_result_t<JsonMember>
				parse( ParseState &parse_state ) const {
					if constexpr( daw::is_detected_v<json_nullable_member_type_t,
					                                 JsonMember> ) {
						return parse_value_null<JsonMember, KnownBounds>(
						  parse_state,
						  sized_array_parser<json_nullable_member_type_t<JsonMember>,
							                   GetSize>{ get_size } );
					} else {
						return parse_value_sz_array_sized<JsonMember, KnownBounds>(
						  parse_state, get_size( ) );
					}
				}
			};

			template<JsonBaseParseTypes BPT, typename JsonMembers, bool KnownBounds,
			         typename ParseState>
			[[nodiscard]] constexpr json_result_t<JsonMembers>
			parse_variant_value( ParseState &parse_state ) {
				using element_t = typename JsonMembers::json_elements;
				using idx = daw::constant<( JsonMembers::base_map::base_map
				                              [static_cast<std::int_fast8_t>( BPT )] )>;

				if constexpr( idx::value <
				              pack_size_v<typename element_t::element_map_t> ) {
					using JsonMember =
					  pack_element_t<idx::value, typename element_t::element_map_t>;
					return parse_value<JsonMember,
					                   KnownBounds,
					                   JsonMember::expected_type>( parse_state );
				} else {
					daw_json_error( true, ErrorReason::UnexpectedJSONVariantType );
				}
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] static constexpr json_result_t<JsonMember>
			parse_value_variant( ParseState &parse_state ) {
				if constexpr( KnownBounds ) {
					// We are only in this branch when a member has been skipped.  This
					// means we can look backwards
					if( *( parse_state.first - 1 ) == '"' ) {
						// We are a string, the skipper trims them
						return parse_variant_value<JsonBaseParseTypes::String,
						                           JsonMember,
						                           KnownBounds>( parse_state );
					}
				}
				switch( parse_state.front( ) ) {
				case '{':
					return parse_variant_value<JsonBaseParseTypes::Class,
					                           JsonMember,
					                           KnownBounds>( parse_state );
				case '[':
					return parse_variant_value<JsonBaseParseTypes::Array,
					                           JsonMember,
					                           KnownBounds>( parse_state );
				case 't':
				case 'f':
					return parse_variant_value<JsonBaseParseTypes::Bool,
					                           JsonMember,
					                           KnownBounds>( parse_state );
				case '"':
					return parse_variant_value<JsonBaseParseTypes::String,
					                           JsonMember,
					                           KnownBounds>( parse_state );
				case '0':
				case '1':
				case '2':
				case '3':
				case '4':
				case '5':
				case '6':
				case '7':
				case '8':
				case '9':
				case '+':
				case '-':
					return parse_variant_value<JsonBaseParseTypes::Number,
					                           JsonMember,
					                           KnownBounds>( parse_state );
				}
				if constexpr( ParseState::is_unchecked_input ) {
					DAW_UNREACHABLE( );
				} else {
					daw_json_error( true, ErrorReason::InvalidStartOfValue, parse_state );
				}
			}

			template<typename Result, typename TypeList, std::size_t pos = 0,
			         bool KnownBounds = false, typename ParseState>
			DAW_ATTRIB_INLINE constexpr Result
			parse_visit( std::size_t idx, ParseState &parse_state ) {
				if( idx == pos ) {
					using JsonMember = pack_element_t<pos, TypeList>;
					if constexpr( std::is_same_v<json_result_t<JsonMember>, Result> ) {
						return parse_value<JsonMember,
						                   KnownBounds,
						                   JsonMember::expected_type>( parse_state );
					} else {
						return Result{
						  parse_value<JsonMember, KnownBounds, JsonMember::expected_type>(
						    parse_state ) };
					}
				}
				if constexpr( pos + 1 < pack_size_v<TypeList> ) {
					return parse_visit<Result, TypeList, pos + 1, KnownBounds>(
					  idx, parse_state );
				} else {
					if constexpr( ParseState::is_unchecked_input ) {
						DAW_UNREACHABLE( );
					} else {
						daw_json_error(
						  true, ErrorReason::MissingMemberNameOrEndOfClass, parse_state );
					}
				}
			}

			template<typename JsonMember, typename ParseState>
			[[nodiscard]] constexpr auto find_index( ParseState const &parse_state ) {
				using tag_member = typename JsonMember::tag_member;
				using class_wrapper_t = typename JsonMember::tag_member_class_wrapper;

				using switcher_t = typename JsonMember::switcher;
				// The class is read again to find the tag, nothing is decoded in place
				auto parse_state2 = typename ParseState::without_string_mutation_type(
				  parse_state.class_first,
				  parse_state.class_last,
				  parse_state.class_first,
				  parse_state.class_last );
				if constexpr( is_an_ordered_member_v<tag_member> ) {
					// This is an ordered class, class must start with '['
					daw_json_assert_weak( parse_state2.is_opening_bracket_checked( ),
					                      ErrorReason::InvalidArrayStart,
					                      parse_state );
					return switcher_t{ }( std::get<0>(
					  parse_value<class_wrapper_t, false, class_wrapper_t::expected_type>(
					    parse_state2 ) ) );
				} else {
					// This is a regular class, class must start with '{'
					daw_json_assert_weak( parse_state2.is_opening_brace_checked( ),
					                      ErrorReason::InvalidClassStart,
					                      parse_state );
					return switcher_t{ }( std::get<0>(
					  parse_value<class_wrapper_t, false, class_wrapper_t::expected_type>(
					    parse_state2 )
					    .members ) );
				}
			}

			template<typename JsonMember, typename ParseState>
			[[nodiscard]] constexpr json_result_t<JsonMember>
			parse_value_variant_tagged( ParseState &parse_state ) {
				auto const index = find_index<JsonMember>( parse_state );
				return parse_visit<json_result_t<JsonMember>,
				                   typename JsonMember::json_elements::element_map_t>(
				  index, parse_state );
			}

			/// @brief Parses a tagged variant, also when nullable.  get_index gives
			/// the alternative and is only called when there is a value to parse
			template<typename JsonMember, typename GetIndex>
			struct tagged_variant_parser {
				GetIndex get_index;

				template<bool KnownBounds, typename ParseState>
				[[nodiscard]] constexpr json_result_t<JsonMember>
				parse( ParseState &parse_state ) const {
					if constexpr( daw::is_detected_v<json_nullable_member_type_t,
					                                 JsonMember> ) {
						return parse_value_null<JsonMember, KnownBounds>(
						  parse_state,
						  tagged_variant_parser<json_nullable_member_type_t<JsonMember>,
							                      GetIndex>{ get_index } );
					} else {
						return parse_visit<
						  json_result_t<JsonMember>,
						  typename JsonMember::json_elements::element_map_t,
						  0,
						  KnownBounds>( get_index( ), parse_state );
					}
				}
			};

			template<typename JsonMember, typename ParseState>
			[[nodiscard]] constexpr json_result_t<JsonMember>
			parse_value_variant_intrusive( ParseState &parse_state ) {
				auto const index = [&] {
					using tag_submember = typename JsonMember::tag_submember;
					using class_wrapper_t =
					  typename JsonMember::tag_submember_class_wrapper;
					// The class is parsed again after its tag, so the tag is not
					// decoded in place
					auto parse_state2 = parse_state.without_string_mutation( );
					using switcher_t = typename JsonMember::switcher;
					if constexpr( is_an_ordered_member_v<tag_submember> ) {
						return switcher_t{ }( std::get<0>(
						  parse_value<class_wrapper_t,
							            false,
							            class_wrapper_t::expected_type>( parse_state2 ) ) );
					} else {
						return switcher_t{ }( std::get<0>(
						  parse_value<class_wrapper_t,
							            false,
							            class_wrapper_t::expected_type>( parse_state2 )
						    .members ) );
					}
				}( );

				return parse_visit<json_result_t<JsonMember>,
				                   typename JsonMember::json_elements::element_map_t>(
				  index, parse_state );
			}

			/// Skip the elements left in an array whose leading elements were
			/// read, and its closing ]. Each is skipped as a value: skip_array
			/// would take an array as the first of them for the opening bracket.
			/// AtSeparator is true when parse_state is at the comma or ] after the
			/// last element read, and false when it is past that comma
			template<bool AtSeparator, typename ParseState>
			constexpr void skip_rest_of_array( ParseState &parse_state ) {
				parse_state.trim_left_checked( );
				if constexpr( AtSeparator ) {
					if( parse_state.has_more( ) and parse_state.front( ) == ',' ) {
						parse_state.remove_prefix( );
						parse_state.trim_left_checked( );
					}
				}
				while( parse_state.has_more( ) and parse_state.front( ) != ']' ) {
					(void)skip_value( parse_state );
					parse_state.move_next_member_or_end( );
				}
				daw_json_assert_weak( parse_state.has_more( ),
				                      ErrorReason::UnexpectedEndOfData,
				                      parse_state );
				parse_state.remove_prefix( );
				parse_state.trim_left_checked( );
			}

			template<bool AllMembersMustExist, typename ParseState,
			         typename OldClassPos, bool AtSeparator = true>
			DAW_ATTRIB_INLINE constexpr void ordered_class_cleanup(
			  ParseState &parse_state,
			  OldClassPos const
			    &old_class_pos ) noexcept( not use_daw_json_exceptions_v ) {
				if constexpr( AllMembersMustExist ) {
					parse_state.trim_left( );
					daw_json_assert_weak( parse_state.front( ) == ']',
					                      ErrorReason::UnknownMember,
					                      parse_state );
					parse_state.remove_prefix( );
					parse_state.trim_left_checked( );
				} else {
					skip_rest_of_array<AtSeparator>( parse_state );
				}
				parse_state.set_class_position( old_class_pos );
			}

			namespace pocm_details {
				/***
				 * Maybe skip json members
				 * @tparam ParseState see IteratorRange
				 * @param parse_state JSON data
				 * @param current_position current member index
				 * @param desired_position desired member index
				 */
				template<bool Nullable, typename ParseState>
				constexpr void maybe_skip_members( ParseState &parse_state,
				                                   std::size_t &current_position,
				                                   std::size_t desired_position ) {

					daw_json_assert_weak( current_position <= desired_position,
					                      ErrorReason::OutOfOrderOrderedMembers,
					                      parse_state );
					using skip_check_end =
					  std::bool_constant<( ParseState::is_unchecked_input and Nullable )>;
					while( ( current_position < desired_position ) &
					       ( skip_check_end::value or parse_state.front( ) != ']' ) ) {
						(void)skip_value( parse_state );
						parse_state.move_next_member_or_end_after_value( );
						++current_position;
						daw_json_assert_weak( parse_state.has_more( ),
						                      ErrorReason::UnexpectedEndOfData,
						                      parse_state );
					}
				}

#if defined( DAW_JSON_BUGFIX_MSVC_EVAL_ORDER_002 )
				template<typename ParseState>
				struct position_info {
					std::size_t index;
					ParseState state{ };

					constexpr explicit operator bool( ) const {
						return not state.is_null( );
					}
				};

				/***
				 * Maybe skip json members
				 * @tparam ParseState see IteratorRange
				 * @param parse_state JSON data
				 * @param current_position current member index
				 * @param desired_position desired member index
				 */
				template<bool Nullable, typename ParseState, std::size_t N>
				DAW_ATTRIB_INLINE static constexpr ParseState maybe_skip_members(
				  ParseState &parse_state, std::size_t &current_position,
				  std::size_t desired_position,
				  std::array<position_info<ParseState>, N> &parse_locations ) {

					auto const desired = daw::algorithm::find_if(
					  std::data( parse_locations ),
					  daw::data_end( parse_locations ),
					  [desired_position]( position_info<ParseState> const &loc ) {
						  return loc.index == desired_position;
					  } );
					if( *desired ) {
						return desired->state;
					}
#if not defined( NDEBUG )
					daw_json_ensure( desired != daw::data_end( parse_locations ),
					                 ErrorReason::UnexpectedEndOfData,
					                 parse_state );
#endif
					using skip_check_end =
					  std::bool_constant<( ParseState::is_unchecked_input and Nullable )>;
					while( ( current_position < desired_position ) &
					       ( skip_check_end::value or parse_state.front( ) != ']' ) ) {
						auto const current = daw::algorithm::find_if(
						  std::data( parse_locations ),
						  daw::data_end( parse_locations ),
						  [current_position]( position_info<ParseState> const &loc ) {
							  return loc.index == current_position;
						  } );
						auto state = skip_value( parse_state );
						if( current != daw::data_end( parse_locations ) ) {
							current->state = state;
						}
						parse_state.move_next_member_or_end_after_value( );
						++current_position;
						daw_json_assert_weak( parse_state.has_more( ),
						                      ErrorReason::UnexpectedEndOfData,
						                      parse_state );
					}
					return parse_state;
				}
#endif
				DAW_JSON_MAKE_REQ_TRAIT( has_member_index_v, T::member_index );

				template<typename T>
				struct member_index_t {
					static constexpr std::size_t value = T::member_index;
				};

				template<typename Idx, typename JsonMember>
				inline constexpr std::size_t member_index_v =
				  daw::conditional_t<has_member_index_v<JsonMember>,
					                   member_index_t<JsonMember>, Idx>::value;
			} // namespace pocm_details

			template<typename JsonMember, bool KnownBounds, typename ParseState,
			         std::size_t... Is>
			DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_tuple_value( ParseState &parse_state, std::index_sequence<Is...> ) {
				parse_state.trim_left( );
				daw_json_assert_weak( parse_state.is_opening_bracket_checked( ),
				                      ErrorReason::InvalidArrayStart,
				                      parse_state );

				auto const old_class_pos = parse_state.get_class_position( );
				parse_state.set_class_position( );
				parse_state.remove_prefix( );
				parse_state.trim_left( );
				daw_json_assert_weak( not parse_state.has_more( ) or
				                        parse_state.front( ) != ',',
				                      ErrorReason::InvalidStartOfValue,
				                      parse_state );
				using tuple_t = json_base_type_t<JsonMember>;
				using tuple_members = typename JsonMember::sub_member_list;

#if defined( DAW_JSON_BUGFIX_MSVC_EVAL_ORDER_002 )
				using position_info_t = pocm_details::position_info<ParseState>;
				std::size_t parse_locations_last_index = 0U;
				std::array<position_info_t, sizeof...( Is )> parse_locations{
				  [&]( auto Index ) mutable -> position_info_t {
					  constexpr std::size_t index = decltype( Index )::value;
					  using member_t = std::tuple_element_t<index, tuple_members>;
					  if constexpr( is_an_ordered_member_v<member_t> ) {
						  parse_locations_last_index = member_t::member_index;
						  return { member_t::member_index };
					  } else {
						  return { parse_locations_last_index++ };
					  }
				  }(daw::constant_v<Is>)... };
#endif
				auto const parse_value_help = [&]( auto PackIdx,
				                                   std::size_t &ClassIdx ) {
					using index_t = decltype( PackIdx );
					using CurrentMember =
					  std::tuple_element_t<index_t::value, tuple_members>;

					using json_member_t = ordered_member_subtype_t<CurrentMember>;

#if defined( DAW_JSON_BUGFIX_MSVC_EVAL_ORDER_002 )
					ParseState parse_state2 =
					  pocm_details::maybe_skip_members<is_json_nullable_v<json_member_t>>(
					    parse_state,
					    ClassIdx, /*index_t::value*/
					    pocm_details::member_index_v<index_t, CurrentMember>,
					    parse_locations );
					if constexpr( sizeof...( Is ) > 1 ) {
						++ClassIdx;
						if( parse_state2.first == parse_state.first ) {
							if constexpr( is_pinned_type_v<json_result_t<JsonMember>> ) {
								auto const run_after_parse = daw::on_exit_success( [&] {
									parse_state.move_next_member_or_end( );
								} );
								(void)run_after_parse;
								return parse_value<json_member_t,
								                   false,
								                   json_member_t::expected_type>( parse_state );
							} else {
								auto result =
								  parse_value<json_member_t,
									            false,
									            json_member_t::expected_type>( parse_state );
								parse_state.move_next_member_or_end( );
								return result;
							}
						} else {
							// Known Bounds, the element was skipped
							if( not parse_state2.is_null( ) ) {
								check_skipped_value<json_member_t>( parse_state2 );
							}
							return parse_value<json_member_t,
							                   true,
							                   json_member_t::expected_type>( parse_state2 );
						}
					} else {
#endif
						if constexpr( is_an_ordered_member_v<CurrentMember> ) {
							pocm_details::maybe_skip_members<
							  is_json_nullable_v<json_member_t>>(
							  parse_state, ClassIdx, CurrentMember::member_index );
						} else {
							daw_json_assert_weak( parse_state.has_more( ),
							                      ErrorReason::UnexpectedEndOfData,
							                      parse_state );
						}
						++ClassIdx;
						if constexpr( is_pinned_type_v<json_result_t<JsonMember>> ) {
							auto const run_after_parse = daw::on_exit_success( [&] {
								parse_state.move_next_member_or_end( );
							} );
							(void)run_after_parse;
							return parse_value<json_member_t,
							                   false,
							                   json_member_t::expected_type>( parse_state );
						} else {
							auto result =
							  parse_value<json_member_t, false, json_member_t::expected_type>(
							    parse_state );
							parse_state.move_next_member_or_end( );
							return result;
						}
#if defined( DAW_JSON_BUGFIX_MSVC_EVAL_ORDER_002 )
					}
#endif
				};

				static_assert( is_a_json_type_v<JsonMember> );
				using Constructor = json_constructor_t<JsonMember>;

				parse_state.trim_left( );

				std::size_t class_idx = 0;
				if constexpr( is_pinned_type_v<json_result_t<JsonMember>> ) {
					auto const run_after_parse = daw::on_exit_success( [&] {
						// Each element moves past its comma
						ordered_class_cleanup<
						  all_json_members_must_exist_v<JsonMember, ParseState>,
						  ParseState,
						  decltype( old_class_pos ), false>( parse_state, old_class_pos );
					} );
					(void)run_after_parse;
					if constexpr( should_construct_explicitly_v<Constructor,
					                                            tuple_t,
					                                            ParseState> ) {
						return tuple_t{
						  parse_value_help( daw::constant_v<Is>, class_idx )... };
					} else {
						return construct_value_tp<tuple_t, Constructor>(
						  parse_state,
						  fwd_pack{
						    parse_value_help( daw::constant_v<Is>, class_idx )... } );
					}
				} else {
					auto result = [&] {
						if constexpr( should_construct_explicitly_v<Constructor,
						                                            tuple_t,
						                                            ParseState> ) {
							return tuple_t{
							  parse_value_help( daw::constant_v<Is>, class_idx )... };
						} else {
							return construct_value_tp<tuple_t, Constructor>(
							  parse_state,
							  fwd_pack{
							    parse_value_help( daw::constant_v<Is>, class_idx )... } );
						}
					}( );
					if constexpr( all_json_members_must_exist_v<tuple_t, ParseState> ) {
						parse_state.trim_left( );
						daw_json_assert_weak( parse_state.front( ) == ']',
						                      ErrorReason::UnknownMember,
						                      parse_state );
						parse_state.remove_prefix( );
						parse_state.trim_left( );
					} else {
						// Each element moved past its comma
						skip_rest_of_array<false>( parse_state );
					}
					parse_state.set_class_position( old_class_pos );
					return result;
				}
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			static constexpr json_result_t<JsonMember>
			parse_value_tuple( ParseState &parse_state ) {
				using element_pack =
				  typename JsonMember::sub_member_list; // tuple_elements_pack<tuple_t>;

				return parse_tuple_value<JsonMember, KnownBounds>(
				  parse_state,
				  std::make_index_sequence<std::tuple_size_v<element_pack>>{ } );
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value_unknown( ParseState &parse_state ) {
				using constructor_t = json_constructor_t<JsonMember>;
				if constexpr( KnownBounds ) {
					return construct_value<json_result_t<JsonMember>, constructor_t>(
					  parse_state, std::data( parse_state ), std::size( parse_state ) );
				} else {
					auto value_parse_state = skip_value<true>( parse_state );
					return construct_value<json_result_t<JsonMember>, constructor_t>(
					  parse_state,
					  std::data( value_parse_state ),
					  std::size( value_parse_state ) );
				}
			}

			template<typename JsonMember, bool KnownBounds, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value_submember( ParseState &parse_state ) {
				auto submember_state = [&] {
					if constexpr( KnownBounds ) {
						return parse_state;
					} else {
						return skip_value( parse_state );
					}
				}( );

				auto const found =
				  find_range2( submember_state, JsonMember::json_path );
				daw_json_ensure(
				  found, ErrorReason::JSONPathNotFound, submember_state );

				using member_type = typename JsonMember::member_type;
				return parse_value<member_type, false, member_type::expected_type>(
				  submember_state );
			}

			template<typename JsonMember, bool KnownBounds, JsonParseTypes PTag,
			         typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_value( ParseState &parse_state ) {
				if constexpr( PTag == JsonParseTypes::Real ) {
					return parse_value_real<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::Signed ) {
					return parse_value_signed<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::Unsigned ) {
					return parse_value_unsigned<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::Null ) {
					return parse_value_null<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::Bool ) {
					return parse_value_bool<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::StringRaw ) {
					return parse_value_string_raw<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::StringInsitu ) {
					return parse_value_string_escaped<JsonMember, KnownBounds>(
					  parse_state );
				} else if constexpr( PTag == JsonParseTypes::StringEscaped ) {
					return parse_value_string_escaped<JsonMember, KnownBounds>(
					  parse_state );
				} else if constexpr( PTag == JsonParseTypes::Date ) {
					return parse_value_date<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::Custom ) {
					return parse_value_custom<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::Class ) {
					return parse_value_class<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::KeyValue ) {
					return parse_value_keyvalue<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::KeyValueArray ) {
					return parse_value_keyvalue_array<JsonMember, KnownBounds>(
					  parse_state );
				} else if constexpr( PTag == JsonParseTypes::Array ) {
					return parse_value_array<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::SizedArray ) {
					return parse_value_sz_array<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::Variant ) {
					return parse_value_variant<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::VariantTagged ) {
					return parse_value_variant_tagged<JsonMember>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::VariantIntrusive ) {
					return parse_value_variant_intrusive<JsonMember>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::Tuple ) {
					return parse_value_tuple<JsonMember, KnownBounds>( parse_state );
				} else if constexpr( PTag == JsonParseTypes::Submember ) {
					return parse_value_submember<JsonMember, KnownBounds>( parse_state );
#if defined( DAW_JSON_HAS_REFLECTION )
				} else if constexpr( PTag == JsonParseTypes::ReflectedClass ) {
					return parse_value_reflected_class<JsonMember, KnownBounds>(
					  parse_state );
#endif
				} else /*if constexpr( PTag == JsonParseTypes::Unknown )*/ {
					static_assert( PTag == JsonParseTypes::Unknown,
					               "Unexpected JsonParseType" );
					return parse_value_unknown<JsonMember, KnownBounds>( parse_state );
				}
			}

			template<std::size_t N, typename JsonClass, bool KnownBounds,
			         typename... JsonClasses, typename ParseState>
			DAW_ATTRIB_INLINE constexpr json_result_t<JsonClass>
			parse_nth_class( std::size_t idx, ParseState &parse_state ) {
				// Precondition of caller to verify/ensure.
				DAW_ASSUME( idx < sizeof...( JsonClasses ) );
				using T = json_base_type_t<JsonClass>;
				using Constructor = json_constructor_t<JsonClass>;
				if constexpr( sizeof...( JsonClasses ) >= N + 8 ) {
					switch( idx ) {
					case N + 0: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 0, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 1: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 1, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 2: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 2, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 3: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 3, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 4: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 4, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 5: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 5, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 6: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 6, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 7: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 7, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					default:
						if constexpr( sizeof...( JsonClasses ) >= N + 8 ) {
							return parse_nth_class<N + 8,
							                       JsonClass,
							                       KnownBounds,
							                       JsonClasses...>( idx, parse_state );
						} else {
							DAW_UNREACHABLE( );
						}
					}
				} else if constexpr( sizeof...( JsonClasses ) == N + 7 ) {
					switch( idx ) {
					case N + 0: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 0, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 1: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 1, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 2: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 2, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 3: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 3, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 4: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 4, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 5: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 5, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					default: {
						DAW_ASSUME( idx == N + 6 );
						using cur_json_class_t =
						  daw::traits::nth_element<N + 6, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					}
				} else if constexpr( sizeof...( JsonClasses ) == N + 6 ) {
					switch( idx ) {
					case N + 0: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 0, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 1: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 1, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 2: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 2, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 3: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 3, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 4: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 4, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					default: {
						DAW_ASSUME( idx == N + 5 );
						using cur_json_class_t =
						  daw::traits::nth_element<N + 5, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					}
				} else if constexpr( sizeof...( JsonClasses ) == N + 5 ) {
					switch( idx ) {
					case N + 0: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 0, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 1: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 1, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 2: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 2, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 3: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 3, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					default: {
						DAW_ASSUME( idx == N + 4 );
						using cur_json_class_t =
						  daw::traits::nth_element<N + 4, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					}
				} else if constexpr( sizeof...( JsonClasses ) == N + 4 ) {
					switch( idx ) {
					case N + 0: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 0, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 1: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 1, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 2: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 2, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					default: {
						DAW_ASSUME( idx == N + 3 );
						using cur_json_class_t =
						  daw::traits::nth_element<N + 3, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					}
				} else if constexpr( sizeof...( JsonClasses ) == N + 3 ) {
					switch( idx ) {
					case N + 0: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 0, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					case N + 1: {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 1, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					default: {
						DAW_ASSUME( idx == N + 2 );
						using cur_json_class_t =
						  daw::traits::nth_element<N + 2, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					}
				} else if constexpr( sizeof...( JsonClasses ) == N + 2 ) {
					if( idx == N ) {
						using cur_json_class_t =
						  daw::traits::nth_element<N + 0, JsonClasses...>;
						return construct_value<T, Constructor>(
						  parse_state,
						  parse_value<cur_json_class_t,
							            false,
							            cur_json_class_t::expected_type>( parse_state ) );
					}
					using cur_json_class_t =
					  daw::traits::nth_element<N + 1, JsonClasses...>;
					return construct_value<T, Constructor>(
					  parse_state,
					  parse_value<cur_json_class_t,
						            false,
						            cur_json_class_t::expected_type>( parse_state ) );
				} else {
					using cur_json_class_t =
					  daw::traits::nth_element<N + 0, JsonClasses...>;
					return construct_value<T, Constructor>(
					  parse_state,
					  parse_value<cur_json_class_t,
						            false,
						            cur_json_class_t::expected_type>( parse_state ) );
				}
			}
		} // namespace json_details
	} // namespace DAW_JSON_VER
} // namespace daw::json

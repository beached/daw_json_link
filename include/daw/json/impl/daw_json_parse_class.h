// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "version.h"

#include "daw/json/daw_json_exception.h"
#include "daw/json/impl/daw_json_assert.h"
#include "daw/json/impl/daw_json_location_info.h"
#include "daw/json/impl/daw_json_name.h"
#include "daw/json/impl/daw_json_parse_common.h"
#include "daw/json/impl/daw_json_parse_value.h"
#include "daw/json/impl/daw_json_skip.h"

#include <daw/daw_callable.h>
#include <daw/daw_constinit.h>
#include <daw/daw_likely.h>
#include <daw/daw_traits.h>
#include <daw/traits/daw_traits_nth_element.h>

#include <cstddef>
#include <type_traits>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details {

			///
			/// Parse a class member in an ordered json class(class as array).  These
			/// are often referred to as JSON tuples
			/// @tparam JsonMember type mapping of member to parse
			/// @tparam ParseState The state/policy type for current parse @link
			/// daw_json_parse_policy.h @endlink
			/// @param member_index current position in array
			/// @param parse_state JSON data
			/// @return A reified value of type json_result_t<JsonMember>
			/// @pre parse_state.has_more( ) == true
			/// @pre parse_state.front( ) == '['
			///
			template<typename JsonMember, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_result_t<JsonMember>
			parse_ordered_class_member( std::size_t &member_index,
			                            ParseState &parse_state ) {

				using json_member_t = ordered_member_subtype_t<JsonMember>;

				parse_state.move_next_member_or_end( );
				///
				/// @brief Some members specify their index so there may be gaps between
				/// member data elements in the array.
				///
				if constexpr( is_an_ordered_member_v<JsonMember> ) {
					pocm_details::maybe_skip_members<is_json_nullable_v<json_member_t>>(
					  parse_state, member_index, JsonMember::member_index );
				} else {
					daw_json_assert_weak( parse_state.has_more( ),
					                      ErrorReason::UnexpectedEndOfData,
					                      parse_state );
				}

				// this is an out value, get position ready
				++member_index;

				if( DAW_UNLIKELY( parse_state.front( ) == ']' ) ) {
					if constexpr( is_json_nullable_v<json_member_t> ) {

						auto loc = ParseState{ };
						return parse_value<json_member_t,
						                   true,
						                   json_member_t::expected_type>( loc );
					} else {
						daw_json_error(
						  true, missing_member( "ordered_class_member" ), parse_state );
					}
				}
				return parse_value<json_member_t, false, json_member_t::expected_type>(
				  parse_state );
			}

			/// Custom members whose converter is given null: JsonCustomTypes::Literal
			/// and Any
			template<typename JsonMember, typename = void>
			inline constexpr bool is_custom_text_member_v = false;

			template<typename JsonMember>
			inline constexpr bool is_custom_text_member_v<
			  JsonMember,
			  std::enable_if_t<JsonMember::expected_type == JsonParseTypes::Custom>> =
			  JsonMember::custom_json_type != options::JsonCustomTypes::String;

			///
			///@brief Parse a member from a json_class
			///@tparam member_position position in json_class member list
			///@tparam JsonMember type description of member to parse
			///@tparam N Number of members in json_class
			///@tparam ParseState see IteratorRange
			///@param locations location info for members
			///@param parse_state JSON data
			///@return parsed value from JSON data
			///
			/// @param member_parser parses the member's value
			template<typename JsonMember, bool NeedsClassPositions,
			         typename ParseState,
			         typename MemberParser = value_parser<without_name<JsonMember>>>
			[[nodiscard]] constexpr json_result_t<JsonMember> parse_class_member_impl(
			  ParseState &parse_state, find_result<ParseState> fr,
			  MemberParser const &member_parser = MemberParser{ } ) {

				auto [loc, known] = fr;

				// If the member was found loc will have it's position
				if( not known ) {
					// When checked, the value is followed by a comma or the end of the
					// class.  The comma is moved past so the next member starts at its
					// name
					constexpr bool check_after = not ParseState::is_unchecked_input;
					[[maybe_unused]] auto const cf = parse_state.class_first;
					[[maybe_unused]] auto const cl = parse_state.class_last;
					[[maybe_unused]] auto const after_value = [&] {
						if constexpr( NeedsClassPositions ) {
							parse_state.class_first = cf;
							parse_state.class_last = cl;
						}
						if constexpr( check_after ) {
							parse_state.move_next_member_or_end_after_value( );
						}
					};
					if constexpr( is_pinned_type_v<
					                json_result_t<without_name<JsonMember>>> ) {
						if constexpr( NeedsClassPositions or check_after ) {
							auto const after_parse = daw::on_exit_success( after_value );
							return member_parser.template parse<false>( parse_state );
						} else {
							return member_parser.template parse<false>( parse_state );
						}
					} else if constexpr( NeedsClassPositions or check_after ) {
						auto result = member_parser.template parse<false>( parse_state );
						after_value( );
						return result;
					} else {
						return member_parser.template parse<false>( parse_state );
					}
				}
				// We cannot find the member, check if the member is nullable
				if( loc.is_null( ) ) {
					if constexpr( is_json_nullable_v<JsonMember> ) {
						return member_parser.template parse<true>( loc );
					} else if constexpr( is_custom_text_member_v<
					                       without_name<JsonMember>> ) {
						// A null that was skipped has an empty range.  As when it is
						// parsed in order, a Literal converter is given its text and an
						// Any converter is given an empty string
						using member_t = without_name<JsonMember>;
						daw_json_ensure(
						  loc.counter == location_info_t<>::null_value,
						  missing_member( std::string_view(
						    std::data( JsonMember::name ), std::size( JsonMember::name ) ) ),
						  parse_state );
						return construct_value<json_result_t<member_t>,
						                       typename member_t::from_converter_t>(
						  parse_state,
						  member_t::custom_json_type == options::JsonCustomTypes::Literal
						    ? std::string_view( "null" )
						    : std::string_view( ) );
					} else {
						daw_json_ensure( not loc.is_null( ),
						                 missing_member( std::string_view(
						                   std::data( JsonMember::name ),
						                   std::size( JsonMember::name ) ) ),
						                 parse_state );
					}
				}

				// Member was previously skipped
				check_skipped_value<without_name<JsonMember>>( loc );
				return member_parser.template parse<true>( loc );
			}

			/// @brief Parse the member that JsonMember depends on, the tag of a
			/// tagged variant or the size of a sized array.  Its position was
			/// recorded when its name was passed, or the class is scanned forward
			/// until it is.  It is never decoded in place, as its bytes are read
			/// again when the class is parsed
			template<typename JsonMember, AllMembersMustExist must_exist,
			         typename ParseState, std::size_t N, typename Names>
			[[nodiscard]] constexpr auto parse_class_dependent(
			  ParseState &parse_state,
			  locations_info_t<N, typename ParseState::iterator, Names> &locations ) {
				using dependent_member =
				  typename class_dependent_member<JsonMember>::dependent_member;
				using dependent_t = without_name<dependent_member>;
				constexpr std::size_t dependent_pos =
				  Names::template dependent_index<JsonMember>( );

				if( locations.dependent_first[dependent_pos] == nullptr ) {
					find_class_dependent<dependent_pos, must_exist>( parse_state,
					                                                 locations );
				}
				auto dependent_state = parse_state.without_string_mutation( );
				dependent_state.first = locations.dependent_first[dependent_pos];
				if( dependent_state.first == nullptr ) {
					if constexpr( is_json_nullable_v<dependent_t> ) {
						dependent_state.last = nullptr;
						return parse_value_null<dependent_t, true>( dependent_state );
					} else {
						daw_json_error( true,
						                missing_member( std::string_view(
						                  std::data( dependent_member::name ),
						                  std::size( dependent_member::name ) ) ),
						                parse_state );
					}
				}
				return parse_value<dependent_t, false, dependent_t::expected_type>(
				  dependent_state );
			}

			/// @brief The parser of a member that depends on another member,
			/// get_dependent parses that member
			template<typename JsonMember, typename GetDependent>
			[[nodiscard]] constexpr auto
			make_dependent_parser( GetDependent const &get_dependent ) {
				using base_member =
				  typename class_dependent_member<JsonMember>::base_member;
				if constexpr( base_member::expected_type ==
				              JsonParseTypes::VariantTagged ) {
					auto const get_index = [get_dependent] {
						return static_cast<std::size_t>(
						  typename base_member::switcher{ }( get_dependent( ) ) );
					};
					return tagged_variant_parser<without_name<JsonMember>,
					                             decltype( get_index )>{ get_index };
				} else {
					return sized_array_parser<without_name<JsonMember>, GetDependent>{
					  get_dependent };
				}
			}

			template<std::size_t member_position, typename JsonMember,
			         AllMembersMustExist must_exist, bool NeedsClassPositions,
			         typename ParseState, std::size_t N, typename Names>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr json_result_t<JsonMember>
			parse_class_member(
			  ParseState &parse_state,
			  locations_info_t<N, typename ParseState::iterator, Names> &locations ) {
				if constexpr( ParseState::is_unchecked_input ) {
					parse_state.move_next_member_or_end( );
				} else {
					// The previous member, if any, moved past its comma
					parse_state.trim_left_checked( );
				}

				daw_json_assert_weak( not parse_state.empty( ) and
				                        parse_state.is_at_next_class_member( ),
				                      ErrorReason::MissingMemberNameOrEndOfClass,
				                      parse_state );

				if constexpr( has_class_dependent_v<JsonMember> ) {
					constexpr std::size_t dependent_pos =
					  Names::template dependent_index<JsonMember>( );
					auto fr = find_class_member<member_position, must_exist>(
					  parse_state,
					  locations,
					  is_json_nullable_v<JsonMember>,
					  JsonMember::name );
					if( not fr.known and
					    locations.dependent_first[dependent_pos] == nullptr ) {
						// The value comes before the member it depends on.  Keep its
						// position, that member is looked for if the value is not null
						locations[member_position].skip_and_set_range( parse_state );
						parse_state.move_next_member_or_end_after_value( );
						fr = find_result<ParseState>{
						  locations[member_position].template get_range<ParseState>( ),
						  true };
						if constexpr( ParseState::has_allocator ) {
							fr.location = fr.location.with_allocator( parse_state );
						}
					}
					auto const get_dependent = [&] {
						return parse_class_dependent<JsonMember, must_exist>( parse_state,
						                                                      locations );
					};
					return parse_class_member_impl<JsonMember, NeedsClassPositions>(
					  parse_state,
					  fr,
					  make_dependent_parser<JsonMember>( get_dependent ) );
				} else {
					return parse_class_member_impl<JsonMember, NeedsClassPositions>(
					  parse_state,
					  find_class_member<member_position, must_exist>(
					    parse_state,
					    locations,
					    is_json_nullable_v<JsonMember>,
					    JsonMember::name ) );
				}
			}

			template<bool IsExactClass, typename ParseState, typename OldClassPos>
			DAW_ATTRIB_INLINE static constexpr void
			class_cleanup_now( ParseState &parse_state,
			                   OldClassPos const &old_class_pos ) {
				daw_json_assert_weak( parse_state.has_more( ),
				                      ErrorReason::UnexpectedEndOfData,
				                      parse_state );
				if constexpr( ParseState::is_unchecked_input ) {
					parse_state.move_next_member_or_end( );
					// If we fulfill the contract before all values are parses
					parse_state.move_to_next_class_member( );
				} else {
					// The last member parsed moved past its comma, so a member name or
					// the end of the class is next
					parse_state.trim_left_checked( );
					daw_json_assert_weak(
					  parse_state.has_more( ) and
					    ( parse_state.front( ) == '"' or parse_state.front( ) == '}' ),
					  ErrorReason::MissingMemberNameOrEndOfClass,
					  parse_state );
				}
				if constexpr( IsExactClass ) {
					daw_json_assert_weak( parse_state.front( ) == '}',
					                      ErrorReason::UnknownMember,
					                      parse_state );
					parse_state.remove_prefix( );
				} else {
					// Usually every member has been parsed and we are at the end
					if( parse_state.has_more( ) and parse_state.front( ) == '}' ) {
						parse_state.remove_prefix( );
					} else {
						(void)parse_state.skip_class( );
					}
					// Yes this must be checked.  We maybe at the end of document. After
					// the 2nd try, give up
				}
				parse_state.trim_left_checked( );
				parse_state.set_class_position( old_class_pos );
			}

			///
			/// @brief Parse to the user supplied class.  The parser will run
			/// left->right if it can when the JSON document's order matches that of
			/// the order of the supplied classes ctor.  If there is an order
			/// mismatch, store the start/finish of JSON members we are interested in
			/// and return that to the members parser when needed.
			///
			template<typename JsonClass, typename... JsonMembers, typename ParseState,
			         std::size_t... Is>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr json_result_t<JsonClass>
			parse_json_class( ParseState &parse_state, std::index_sequence<Is...> ) {
				static_assert( is_a_json_type_v<JsonClass> );
				using T = json_result_t<JsonClass>;
				using Constructor = json_constructor_t<JsonClass>;
				static_assert( has_json_data_contract_trait_v<T>, "Unexpected type" );
				using must_exist =
				  daw::constant<( all_json_members_must_exist_v<T, ParseState>
				                    ? AllMembersMustExist::yes
				                    : AllMembersMustExist::no )>;

				parse_state.trim_left( );
				// TODO, use member name
				daw_json_assert_weak( parse_state.is_opening_brace_checked( ),
				                      ErrorReason::InvalidClassStart,
				                      parse_state );

				auto const old_class_pos = parse_state.get_class_position( );
				parse_state.set_class_position( );
				parse_state.remove_prefix( );
				parse_state.trim_left( );

				if constexpr( sizeof...( JsonMembers ) == 0 ) {
					// Clang-CL with MSVC has issues if we don't do empties this way
					class_cleanup_now<all_json_members_must_exist_v<T, ParseState>>(
					  parse_state, old_class_pos );

					if constexpr( should_construct_explicitly_v<Constructor,
					                                            T,
					                                            ParseState> ) {
						return T{ };
					} else {
						return construct_value_tp<T, Constructor>( parse_state,
						                                           fwd_pack{ } );
					}
				} else {
					using NeedClassPositions = std::bool_constant<(
					  ( must_be_class_member_v<typename JsonMembers::without_name> or
					    ... ) )>;

#if defined( DAW_JSON_BUGFIX_MSVC_KNOWN_LOC_ICE_003 )
					auto known_locations =
					  make_locations_info<ParseState, JsonMembers...>( );
#else
					auto known_locations = DAW_AS_CONSTANT(
					  ( make_locations_info<ParseState, JsonMembers...>( ) ) );
#endif

					if constexpr( is_pinned_type_v<json_result_t<JsonClass>> ) {
						/// Because the return type is pinned(no copy/move).  We cannot rely
						/// on NRVO. This requires on_exit_success that on some platforms
						/// can cost a bunch because it checks std::uncaught_exceptions
						auto const run_after_parse = daw::on_exit_success( [&] {
							class_cleanup_now<all_json_members_must_exist_v<T, ParseState>>(
							  parse_state, old_class_pos );
						} );
						(void)run_after_parse;

						if constexpr( should_construct_explicitly_v<Constructor,
						                                            T,
						                                            ParseState> ) {
							return T{
							  parse_class_member<Is,
							                     daw::traits::nth_element<Is, JsonMembers...>,
							                     must_exist::value,
							                     NeedClassPositions::value>(
							    parse_state, known_locations )... };
						} else {
							return construct_value_tp<T, Constructor>(
							  parse_state,
							  fwd_pack{ parse_class_member<
							    Is,
							    daw::traits::nth_element<Is, JsonMembers...>,
							    must_exist::value,
							    NeedClassPositions::value>( parse_state,
							                                known_locations )... } );
						}
					} else {
						if constexpr( should_construct_explicitly_v<Constructor,
						                                            T,
						                                            ParseState> ) {
							auto result = T{
							  parse_class_member<Is,
							                     daw::traits::nth_element<Is, JsonMembers...>,
							                     must_exist::value,
							                     NeedClassPositions::value>(
							    parse_state, known_locations )... };

							class_cleanup_now<all_json_members_must_exist_v<T, ParseState>>(
							  parse_state, old_class_pos );
							return result;
						} else {
							auto result = construct_value_tp<T, Constructor>(
							  parse_state,
							  fwd_pack{ parse_class_member<
							    Is,
							    daw::traits::nth_element<Is, JsonMembers...>,
							    must_exist::value,
							    NeedClassPositions::value>( parse_state,
							                                known_locations )... } );

							class_cleanup_now<all_json_members_must_exist_v<T, ParseState>>(
							  parse_state, old_class_pos );
							return result;
						}
					}
				}
			}
#if defined( DAW_JSON_HAS_REFLECTION )
			template<typename JsonClass, typename... JsonMembers, typename ParseState,
			         std::size_t... Is>
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr json_result_t<JsonClass>
			parse_json_reflected_class( ParseState &parse_state,
			                            std::index_sequence<Is...> ) {
				static_assert( sizeof...( JsonMembers ) > 0 );
				using T = json_result_t<JsonClass>;
				static_assert( refl_details::PotentiallyReflectable<T> );

				static constexpr auto must_exist =
				  all_json_members_must_exist_v<T, ParseState>
				    ? AllMembersMustExist::yes
				    : AllMembersMustExist::no;

				parse_state.trim_left( );

				daw_json_assert_weak( parse_state.is_opening_brace_checked( ),
				                      ErrorReason::InvalidClassStart,
				                      parse_state );

				auto const old_class_pos = parse_state.get_class_position( );
				parse_state.set_class_position( );
				parse_state.remove_prefix( );
				parse_state.trim_left( );

				static constexpr auto NeedClassPositions =
				  ( must_be_class_member_v<typename JsonMembers::without_name> or ... );

				auto known_locations =
				  make_locations_info<ParseState, JsonMembers...>( );

				auto result = T{ parse_class_member<Is,
				                                    JsonMembers...[Is],
				                                    must_exist,
				                                    NeedClassPositions>(
				  parse_state, known_locations )... };

				class_cleanup_now<all_json_members_must_exist_v<T, ParseState>>(
				  parse_state, old_class_pos );
				return result;
			}
#endif
			///
			/// @brief Parse to a class where the members are constructed from the
			/// values of a JSON array. Often this is used for geometric types like
			/// Point
			///
			template<typename JsonClass, typename... JsonMembers, typename ParseState>
			[[nodiscard]] static constexpr json_result_t<JsonClass>
			parse_json_tuple_class( ParseState &parse_state ) {
				static_assert( is_a_json_type_v<JsonClass> );
				using T = json_base_type_t<JsonClass>;
				using Constructor = json_constructor_t<JsonClass>;
				static_assert( has_json_data_contract_trait_v<T>, "Unexpected type" );
				static_assert(
				  daw::is_callable_v<Constructor, json_result_t<JsonMembers>...>,
				  "Supplied types cannot be used for construction of this type" );

				parse_state.trim_left( ); // Move to array start '['
				daw_json_assert_weak( parse_state.is_opening_bracket_checked( ),
				                      ErrorReason::InvalidArrayStart,
				                      parse_state );
				auto const old_class_pos = parse_state.get_class_position( );
				parse_state.set_class_position( );
				parse_state.remove_prefix( );
				parse_state.trim_left( );
				// Each member moves past the comma before it, the first has none
				daw_json_assert_weak( not parse_state.has_more( ) or
				                        parse_state.front( ) != ',',
				                      ErrorReason::InvalidStartOfValue,
				                      parse_state );

				std::size_t current_idx = 0;

				if constexpr( is_pinned_type_v<json_result_t<JsonClass>> ) {
					auto const run_after_parse = daw::on_exit_success( [&] {
						ordered_class_cleanup<all_json_members_must_exist_v<T, ParseState>,
						                      ParseState,
						                      decltype( old_class_pos )>( parse_state,
						                                                  old_class_pos );
					} );
					(void)run_after_parse;
					if constexpr( should_construct_explicitly_v<Constructor,
					                                            T,
					                                            ParseState> ) {
						return T{ parse_ordered_class_member<JsonMembers>(
						  current_idx, parse_state )... };
					} else {
						return construct_value_tp<T, Constructor>(
						  parse_state,
						  fwd_pack{ parse_ordered_class_member<JsonMembers>(
						    current_idx, parse_state )... } );
					}
				} else {
					auto result = [&] {
						if constexpr( should_construct_explicitly_v<Constructor,
						                                            T,
						                                            ParseState> ) {
							return T{ parse_ordered_class_member<JsonMembers>(
							  current_idx, parse_state )... };
						} else {
							return construct_value_tp<T, Constructor>(
							  parse_state,
							  fwd_pack{ parse_ordered_class_member<JsonMembers>(
							    current_idx, parse_state )... } );
						}
					}( );
					if constexpr( all_json_members_must_exist_v<T, ParseState> ) {
						parse_state.trim_left( );
						daw_json_assert_weak( parse_state.front( ) == ']',
						                      ErrorReason::UnknownMember,
						                      parse_state );
						parse_state.remove_prefix( );
						parse_state.trim_left( );
					} else {
						skip_rest_of_array<true>( parse_state );
					}
					parse_state.set_class_position( old_class_pos );
					return result;
				}
			}
		} // namespace json_details
	} // namespace DAW_JSON_VER
} // namespace daw::json

// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, version 1.0. (see accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include "daw/json/daw_json_switches.h"
#include "daw/json/impl/daw_json_link_types_fwd.h"
#include "daw/json/impl/daw_json_reflection_impl.h"
#include "daw/json/impl/daw_json_serialize_impl.h"
#include "daw/json/impl/daw_json_traits.h"

#include <daw/daw_attributes.h>
#include <daw/daw_callable.h>
#include <daw/daw_cpp_feature_check.h>
#include <daw/daw_string_view.h>
#include <daw/daw_traits.h>
#include <daw/daw_visit.h>
#include <daw/traits/daw_traits_conditional.h>
#include <daw/traits/daw_traits_first_type.h>
#include <daw/traits/daw_traits_identity.h>

#include <cstddef>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		/**
		 *
		 * @tparam JsonMembers JSON classes that map the relation ship from the json
		 * data to the classes constructor
		 */
		template<typename... JsonMembers>
		struct json_member_list {
			static constexpr auto member_count = sizeof...( JsonMembers );

			using i_am_a_json_member_list = void;
			static_assert( json_details::are_json_types_v<JsonMembers...>,
			               "Only JSON Link mapping types can appear in a "
			               "json_member_list(e.g. json_number, json_string...)" );

			static_assert( json_details::all_have_name_v<JsonMembers...>,
			               "All members must have a name and not no_name in a "
			               "json_member_list" );
			/**
			 * Serialize a C++ class to JSON data
			 * @tparam OutputIterator An output iterator with a char value_type
			 * @tparam Value Value type being serialized
			 * @param it OutputIterator to append string data to
			 * @param args members from C++ class
			 * @param v value to be serialized as JSON object
			 * @return the OutputIterator it atposition
			 */
			template<typename OutputIterator, typename Value,
			         template<class...> class Tuple, typename... Ts>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr OutputIterator
			serialize( OutputIterator it, Tuple<Ts...> const &args, Value const &v ) {
				static_assert(
				  sizeof...( Ts ) == sizeof...( JsonMembers ),
				  "The method to_json_data in the json_data_contract does not match "
				  "the mapping.  The number of members is not the same." );
				static_assert(
				  ( ( not std::is_rvalue_reference_v<Ts> ) and ... ),
				  "The Tuple contains rvalue references.  The values "
				  "passed are now dangling.  daw::forward_nonrvalue_as_tuple in "
				  "<daw/daw_tuple_forward.h> can forward only non-rvalue refs and "
				  "store the temporaries" );
				return json_details::serialize_json_class<JsonMembers...>(
				  it, args, v, std::index_sequence_for<Ts...>{ } );
			}

			template<typename Constructor>
			using result_type =
			  json_details::json_class_parse_result_t<Constructor, JsonMembers...>;
			/**
			 *
			 * Parse JSON data and construct a C++ class.  This is used by parse_value
			 * to get back into a mode with a JsonMembers...
			 * @tparam JsonClass The result of parsing json_class
			 * @tparam ParseState Input range type
			 * @param parse_state JSON data to parse
			 * @return A T object
			 */
			template<typename JsonClass, bool /*KnownBounds*/, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_details::
			  json_result_t<JsonClass>
			  parse_to_class( ParseState &parse_state ) {

				static_assert( json_details::is_no_name_v<JsonClass> );
				static_assert( json_details::is_a_json_type_v<JsonClass> );
				static_assert( json_details::has_json_data_contract_trait_v<
				                 json_details::json_result_t<JsonClass>>,
				               "Unexpected type" );
				return json_details::parse_json_class<JsonClass, JsonMembers...>(
				  parse_state, std::index_sequence_for<JsonMembers...>{ } );
			}
		};
		///
		/// Deduce the json type mapping based on common types and types already
		/// mapped.
		template<JSONNAMETYPE Name, typename T>
		using json_link = typename json_details::ensure_mapped_t<
		  json_details::json_deduced_type<T>>::template with_name<Name>;

		///
		/// Deduce the json type mapping based on common types and types already
		/// mapped. This version is for when a name is unneeded, such as array
		/// element types.
		template<typename T>
		using json_link_no_name =
		  json_details::ensure_mapped_t<json_details::json_deduced_type<T>>;

		namespace json_details {
			/// @brief This adapts the default mapping of KV pairs so that literal
			/// types like json_number/json_bool are mapped as always quoted.
			/// The key for json_key_value must be a string
			template<typename JsonMember>
			using json_key_lit_fix_t = typename daw::conditional_t<
			  json_details::is_literal_json_type_v<
			    json_details::json_deduced_type<JsonMember>>,
			  json_details::ident_trait<json_details::literal_json_type_as_string,
			                            json_link_no_name<JsonMember>>,
			  daw::traits::identity<JsonMember>>::type;

			template<typename T, typename = void>
			struct key_type_if_avail {
				using type = json_base::json_string<std::string>;
			};

			template<typename T>
			struct key_type_if_avail<
			  T, std::void_t<json_link_no_name<typename T::key_type>>> {
				using type = json_link_no_name<typename T::key_type>;
			};
			template<typename T>
			using key_type_if_avail_t = typename key_type_if_avail<T>::type;

		} // namespace json_details

		/***
		 * @brief Allow the JsonMember type to parse like JsonMember.  This is
		 * required to be aliased to type in a json_data_contract specialization.
		 * Assuming T is the specialized type, it's constructor must have an
		 * overload for that of what would be expected for the JsonMember's
		 * parse_to_t
		 * @note using type = json_type_alias<json_class<T>>;
		 * @tparam JsonMember This is the json_ type to be aliased
		 */
		template<typename JsonMember>
		struct json_type_alias {
			using i_am_a_json_member_list = void;
			using i_am_a_json_map_alias = void;
			using json_member = json_details::json_deduced_type<JsonMember>;
			static_assert( json_details::is_a_json_type_v<json_member>,
			               "Only JSON Link mapping types can appear in a "
			               "json_type_alias(e.g. json_number, json_string...)" );

			static_assert(
			  json_details::is_no_name_v<json_member>,
			  "The JSONMember cannot be named, it does not make sense in "
			  "this context" );

			template<typename OutputIterator, typename Member, typename Value>
			[[nodiscard]] static constexpr OutputIterator
			serialize( OutputIterator it, Member const &m, Value const & ) {
				return json_details::member_to_string<json_member>( it, m );
			}

			template<typename Constructor>
			using result_type =
			  json_details::json_class_parse_result_t<Constructor, json_member>;

			template<typename JsonClass, bool KnownBounds, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_details::
			  json_result_t<JsonClass>
			  parse_to_class( ParseState &parse_state ) {
				static_assert( json_details::is_a_json_type_v<JsonClass> );
				static_assert( json_details::has_json_data_contract_trait_v<
				                 json_details::json_result_t<JsonClass>>,
				               "Unexpected type" );
				// Using construct_value here as the result of aliased type is used to
				// construct our result and the Constructor maybe different.  This
				// happens with BigInt and string.
				return json_details::construct_value<
				  JsonClass,
				  daw::construct_a_t<json_details::json_result_t<JsonClass>>>(
				  parse_state,
				  json_details::
				    parse_value<json_member, KnownBounds, json_member::expected_type>(
				      parse_state ) );
			}
		};

		namespace json_details {
			DAW_JSON_MAKE_REQ_TYPE_ALIAS_TRAIT( is_a_json_map_alias_v,
			                                    T::i_am_a_json_map_alias );
		}

		template<typename JsonType>
		struct json_details::is_json_class_map<json_type_alias<JsonType>>
		  : std::true_type {};

		/***
		 *
		 * Allows specifying an unnamed json mapping where the
		 * result is a tuple
		 */
		template<typename... Members>
		struct tuple_json_mapping {
			std::tuple<json_details::json_result_t<Members>...> members;

			template<typename... Ts>
			explicit constexpr tuple_json_mapping( Ts &&...values )
			  : members{ DAW_FWD( values )... } {}
		};

		template<typename... Members>
		struct json_data_contract<tuple_json_mapping<Members...>> {
			using type = json_member_list<Members...>;

			[[nodiscard]] static inline auto const &
			to_json_data( tuple_json_mapping<Members...> const &value ) {
				return value.members;
			}
		};

		/***
		 * In a json_tuple_member_list, this allows specifying the position in the
		 * array to parse this member from
		 * @tparam Index Position in array where member is
		 * @tparam JsonMember type of value( e.g. int, json_string )
		 */
		template<std::size_t Index, typename JsonMember>
		struct json_tuple_member {
			using i_am_a_json_ordered_member = void;
			using i_am_a_json_type = void;
			static constexpr std::size_t member_index = Index;
			static_assert(
			  json_details::has_json_deduced_type_v<JsonMember>,
			  "Missing specialization of daw::json::json_data_contract for class "
			  "mapping or specialization of daw::json::json_link_basic_type_map" );
			using json_member = json_details::json_deduced_type<JsonMember>;
			using parse_to_t = json_details::json_result_t<json_member>;
		};

		template<std::size_t Index, typename JsonMember>
		using ordered_json_member
		  [[deprecated( "Use json_tuple_member, removal in v4" )]] =
		    json_tuple_member<Index, JsonMember>;

		namespace json_details {
			template<typename JsonMember>
			using json_tuple_member_wrapper =
			  daw::conditional_t<is_an_ordered_member_v<JsonMember>, JsonMember,
			                     json_deduced_type<JsonMember>>;
		} // namespace json_details

		/// @brief Allow extracting elements from a JSON array and constructing from
		/// it. Members can be either normal C++ no_name members, or an
		/// ordered_member with a position. All ordered members must have a value
		/// greater than the previous.  The first element in the list, unless it is
		/// specified as an ordered_member, is 0.  A non-ordered_member item will be
		/// 1 more than the previous item in the list.  All items must have an index
		/// greater than the previous. In Javascript these are also called tuples.
		/// @tparam JsonMembers A list of json_TYPE mappings or a json_TYPE mapping
		/// wrapped into a json_tuple_member
		///
		template<typename... JsonMembers>
		struct json_tuple_member_list {
			using i_am_a_json_member_list = void;
			using i_am_a_json_tuple_member_list = void;
			static_assert( json_details::are_no_name_v<JsonMembers...>,
			               "Json Tuple class members are unnamed" );
			/**
			 * Serialize a C++ class to JSON data
			 * @tparam OutputIterator An output iterator with a char value_type
			 * @tparam Ts  tuple of values that map to the JSON members
			 * @param it OutputIterator to append string data to
			 * @param args members from C++ class
			 * @param v value to serialize
			 * @return the OutputIterator it
			 */
			template<typename OutputIterator, typename Value,
			         template<class...> class Tuple, typename... Ts>
			[[nodiscard]] static constexpr OutputIterator
			serialize( OutputIterator it, Tuple<Ts...> const &args, Value const &v ) {
				static_assert( sizeof...( Ts ) == sizeof...( JsonMembers ),
				               "Argument count is incorrect" );
				static_assert(
				  not( std::is_rvalue_reference_v<Ts> or ... ),
				  "The Tuple contains rvalue references.  The values "
				  "passed are now dangling.  daw::forward_nonrvalue_as_tuple in "
				  "<daw/daw_tuple_forward.h> can forward only non-rvalue refs and "
				  "store the temporaries" );
				static_assert(
				  json_details::are_json_types_v<
				    json_details::json_tuple_member_wrapper<JsonMembers>...>,
				  "Only value JSON types can be used" );
				return json_details::serialize_ordered_json_class<
				  json_details::json_tuple_member_wrapper<JsonMembers>...>(
				  it, args, v, std::index_sequence_for<Ts...>{ } );
			}

			template<typename Constructor>
			using result_type = json_details::json_class_parse_result_t<
			  Constructor, json_details::ordered_member_subtype_t<
			                 json_details::json_deduced_type<JsonMembers>>...>;
			/**
			 *
			 * Parse JSON data and construct a C++ class.  This is used by parse_value
			 * to get back into a mode with a JsonMembers...
			 * @tparam JsonClass The result of parsing json_class
			 * @tparam ParseState Input range type
			 * @param parse_state JSON data to parse
			 * @return A T object
			 */
			template<typename JsonClass, bool /*KnownBounds*/, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_details::
			  json_result_t<JsonClass>
			  parse_to_class( ParseState &parse_state ) {
				static_assert( json_details::is_a_json_type_v<JsonClass> );
				static_assert( json_details::has_json_data_contract_trait_v<
				                 json_details::json_base_type_t<JsonClass>>,
				               "Unexpected type" );

				return json_details::parse_json_tuple_class<
				  JsonClass,
				  json_details::json_tuple_member_wrapper<JsonMembers>...>(
				  parse_state );
			}
		};

		template<typename... JsonMembers>
		using json_ordered_member_list
		  [[deprecated( "Use json_tuple_member_list, removal in v4" )]] =
		    json_tuple_member_list<JsonMembers...>;

		/***
		 * Parse a tagged variant like class where the tag member is in the same
		 * class that is being discriminated.  The container type, that will
		 * specialize json_data_construct on, must support the get_if, get_index
		 * @tparam TagMember JSON element to pass to Switcher. Does not have to be
		 * declared in member list
		 * @tparam Switcher A callable that returns an index into JsonClasses when
		 * passed the TagMember object
		 * @tparam JsonClasses List of alternative classes that are mapped via a
		 * json_data_contract
		 */
		template<typename TagMember, typename Switcher, typename... JsonClasses>
		struct json_submember_tagged_variant {
			using i_am_a_json_member_list = void;
			using i_am_a_json_submember_tagged_variant = void;

			/**
			 * Serialize a C++ class to JSON data
			 * @tparam OutputIterator An output iterator with a char value_type
			 * @param it OutputIterator to append string data to
			 * @param v Value to serialzie
			 * @return the OutputIterator it
			 */
			template<typename OutputIterator, typename Value>
			[[nodiscard]] static constexpr OutputIterator
			serialize( OutputIterator it, Value const &v ) {
				return daw::visit_nt( v, [&it]( auto const &alternative ) {
					using Alternative = DAW_TYPEOF( alternative );
					static_assert( ( std::is_same_v<Alternative, JsonClasses> or ... ),
					               "Unexpected alternative type" );
					static_assert( json_details::has_json_to_json_data_v<Alternative>,
					               "Alternative type does not have a to_json_data_member "
					               "in it's json_data_contract specialization" );

					return json_details::member_to_string<
					  json_base::json_class<Alternative>>( it, alternative );
				} );
			}

			template<typename Constructor>
			using result_type = json_details::json_class_parse_result_t<
			  Constructor, json_details::json_deduced_type<
			                 daw::traits::first_type<JsonClasses...>>>;
			/**
			 *
			 * Parse JSON data and construct a C++ class.  This is used by parse_value
			 * to get back into a mode with a JsonMembers...
			 * @tparam JsonClass The result of parsing json_class
			 * @tparam ParseState Input range type
			 * @param parse_state JSON data to parse
			 * @return A T object
			 */
			template<typename JsonClass, bool /*KnownBounds*/, typename ParseState>
			[[nodiscard]] DAW_ATTRIB_INLINE static constexpr json_details::
			  from_json_result_t<JsonClass>
			  parse_to_class( ParseState &parse_state ) {
				static_assert( json_details::is_a_json_type_v<JsonClass> );
				static_assert( json_details::has_json_data_contract_trait_v<
				                 json_details::json_base_type_t<JsonClass>>,
				               "Unexpected type" );
				using tag_class_t = tuple_json_mapping<TagMember>;

				std::size_t const idx = [parse_state]( ) mutable {
					return Switcher{ }( std::get<0>(
					  json_details::parse_value_class<json_base::json_class<tag_class_t>,
					                                  false>( parse_state )
					    .members ) );
				}( );
				daw_json_assert_weak( idx < sizeof...( JsonClasses ),
				                      ErrorReason::UnexpectedJSONVariantType );
				return json_details::parse_nth_class<
				  0,
				  JsonClass,
				  false,
				  json_base::json_class<JsonClasses>...>( idx, parse_state );
			}
		};

		/**************************************************
		 * Member types - These are the mapping classes to
		 * describe the constructor of your classes
		 **************************************************/

		namespace json_base {
			template<typename T, json_options_t Options, typename Constructor>
			struct json_number {
				using i_am_a_json_type = void;
				using wrapped_type = T;

				static_assert( daw::is_arithmetic_v<T>,
				               "json_number requires an arithmetic type" );

				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     default_constructor<T>, Constructor>;
				using parse_to_t =
				  typename json_details::construction_result<constructor_t, T>::type;

				static constexpr auto expected_type =
				  json_details::number_parse_type_v<T>;

				static constexpr options::LiteralAsStringOpt literal_as_string =
				  json_details::get_bits_for<options::LiteralAsStringOpt>( number_opts,
				                                                           Options );

				static constexpr options::JsonRangeCheck range_check =
				  json_details::get_bits_for<options::JsonRangeCheck>( number_opts,
				                                                       Options );

				static constexpr options::FPOutputFormat fp_output_format =
				  json_details::get_bits_for<options::FPOutputFormat>( number_opts,
				                                                       Options );

				static constexpr options::NegativeZeroOutput negative_zero_output =
				  json_details::get_bits_for<options::NegativeZeroOutput>( number_opts,
				                                                           Options );

				static constexpr options::JsonNumberErrors allow_number_errors =
				  json_details::get_bits_for<options::JsonNumberErrors>( number_opts,
				                                                         Options );

				static_assert( allow_number_errors == options::JsonNumberErrors::None or
				                 literal_as_string !=
				                   options::LiteralAsStringOpt::Never,
				               "Cannot allow NaN/Inf/-Inf when numbers cannot be "
				               "serialized/parsed as a string" );

				static constexpr auto underlying_json_type = JsonBaseParseTypes::Number;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_number<NewName, T, Options, Constructor>;

				using as_string =
				  json_number<T,
				              json_details::number_opts_set<
				                Options, options::LiteralAsStringOpt::Always>,
				              Constructor>;
			};
		} // namespace json_base

		/**
		 * The member is a range checked number
		 * @tparam Name name of json member
		 * @tparam T type of number(e.g. double, int, unsigned...) to pass to
		 * Constructor
		 * @tparam Options set options for this number parser
		 * @tparam Constructor Callable used to construct result
		 */
		template<JSONNAMETYPE Name, typename T, json_options_t Options,
		         typename Constructor>
		struct json_number : json_base::json_number<T, Options, Constructor> {

			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_number<T, Options, Constructor>;
		};

		template<typename T = double, json_options_t Options = number_opts_def,
		         typename Constructor = use_default>
		using json_number_no_name = json_base::json_number<T, Options, Constructor>;

		template<typename T = std::optional<double>,
		         json_options_t Options = number_opts_def,
		         typename Constructor = use_default>
		using json_number_null_no_name = json_base::json_nullable<
		  T, json_base::json_number<json_details::unwrapped_t<T>, Options>,
		  JsonNullable::NullVisible, Constructor>;

		/**
		 * The member is a range checked number
		 * @tparam T type of number(e.g. double, int, unsigned...) to pass to
		 * Constructor
		 * @tparam Constructor Callable used to construct result
		 */
		template<typename T = double, json_options_t Options = number_opts_def,
		         typename Constructor = use_default>
		using json_checked_number_no_name = json_base::json_number<
		  T,
		  json_details::number_opts_set<Options,
		                                options::JsonRangeCheck::CheckForNarrowing>,
		  Constructor>;

		/**
		 * The member is a nullable range checked number
		 * @tparam T type of number(e.g. optional<double>, optional<int>,
		 * optional<unsigned>...) to pass to Constructor
		 * @tparam Constructor Callable used to construct result
		 */
		template<typename T = std::optional<double>,
		         json_options_t Options = number_opts_def,
		         typename Constructor = use_default>
		using json_checked_number_null_no_name = json_base::json_nullable<
		  T,
		  json_base::json_number<
		    json_details::unwrapped_t<T>,
		    json_details::number_opts_set<
		      Options, options::JsonRangeCheck::CheckForNarrowing>>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			/**
			 * Base mapping for a floating-point JSON number. Serialization supports
			 * four output formats:
			 *
			 * - `Auto` selects decimal notation for decimal-point positions [-4, 6]
			 *   and scientific notation otherwise.
			 * - `Decimal` uses fixed-point notation.
			 * - `Scientific` uses scientific notation.
			 * - `Minimum` uses an unpadded decimal representation.
			 *
			 * `Precision` is a significant-digit count for `Auto` and `Minimum`, and
			 * the number of digits after the decimal point for `Decimal` and
			 * `Scientific`. Values are rounded to the requested precision; fixed and
			 * scientific formats pad with zeroes as needed. A value of
			 * `daw::max_value<unsigned>` disables the explicit precision limit and
			 * uses the shortest available representation.
			 *
			 * @tparam T Floating-point type to parse and serialize
			 * @tparam Format Floating-point output format
			 * @tparam Precision Floating-point output precision
			 * @tparam Options JSON options created with `options::fp_opt`
			 * @tparam Constructor Callable used to construct the parsed value
			 */
			template<typename T, options::FPOutputFormat Format, unsigned Precision,
			         json_options_t Options, typename Constructor>
			struct json_fp {
				using i_am_a_json_type = void;
				using wrapped_type = T;

				static_assert( daw::is_floating_point_v<T>,
				               "json_fp requires a floating point type" );
				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     default_constructor<T>, Constructor>;
				using parse_to_t =
				  typename json_details::construction_result<constructor_t, T>::type;

				static constexpr auto expected_type =
				  json_details::number_parse_type_v<T>;

				static constexpr options::LiteralAsStringOpt literal_as_string =
				  json_details::get_bits_for<options::LiteralAsStringOpt>( fp_opts,
				                                                           Options );

				static constexpr options::JsonRangeCheck range_check =
				  json_details::get_bits_for<options::JsonRangeCheck>( fp_opts,
				                                                       Options );

				static constexpr options::FPOutputFormat fp_output_format = Format;
				static constexpr unsigned precision = Precision;

				static constexpr options::NegativeZeroOutput negative_zero_output =
				  json_details::get_bits_for<options::NegativeZeroOutput>( fp_opts,
				                                                           Options );

				static constexpr options::JsonNumberErrors allow_number_errors =
				  json_details::get_bits_for<options::JsonNumberErrors>( fp_opts,
				                                                         Options );

				static_assert( allow_number_errors == options::JsonNumberErrors::None or
				                 literal_as_string !=
				                   options::LiteralAsStringOpt::Never,
				               "Cannot allow NaN/Inf/-Inf when numbers cannot be "
				               "serialized/parsed as a string" );

				static constexpr auto underlying_json_type = JsonBaseParseTypes::Number;

				template<JSONNAMETYPE NewName>
				using with_name = daw::json::json_fp<NewName, T, Format, Precision,
				                                     Options, Constructor>;

				using as_string =
				  json_fp<T, Format, Precision,
				          json_details::fp_opts_set<
				            Options, options::LiteralAsStringOpt::Always>,
				          Constructor>;
			};
		} // namespace json_base

		/**
		 * Maps a named JSON number to a floating-point value and provides explicit
		 * control over its serialized format and precision.
		 * @tparam Name Name of the JSON member
		 * @tparam T Floating-point type to parse and pass to Constructor
		 * @tparam Format Serialization format:
		 *   - `Auto` (default) rounds to `Precision` significant digits and uses
		 *     decimal notation for decimal-point positions [-4, 6], otherwise
		 *     scientific notation.
		 *   - `Decimal` uses fixed-point notation with `Precision` digits after
		 *     the decimal point.
		 *   - `Scientific` uses scientific notation with `Precision` digits after
		 *     the decimal point.
		 *   - `Minimum` rounds to `Precision` significant digits and uses the
		 *     shortest decimal notation without padding.
		 * @tparam Precision The precision for `Format`: significant digits for
		 * `Auto` and `Minimum`, fractional digits for `Decimal` and `Scientific`.
		 * `daw::max_value<unsigned>` disables the explicit precision limit.
		 * @tparam Options Options created with options::fp_opt
		 * @tparam Constructor Callable used to construct the result
		 */
		template<JSONNAMETYPE Name, typename T, options::FPOutputFormat Format,
		         unsigned Precision, json_options_t Options, typename Constructor>
		struct json_fp
		  : json_base::json_fp<T, Format, Precision, Options, Constructor> {

			static constexpr daw::string_view name = Name;

			using without_name =
			  json_base::json_fp<T, Format, Precision, Options, Constructor>;
		};

		/**
		 * Maps an unnamed JSON number to a floating-point value and provides
		 * explicit control over its serialized format and precision.
		 * @tparam T Floating-point type to parse and pass to Constructor
		 * @tparam Format Formatting used during serialization; see `json_fp` for
		 * the `Auto`, `Decimal`, `Scientific`, and `Minimum` behaviours.
		 * @tparam Precision Precision used by `Format`: significant digits for
		 * `Auto`/`Minimum`, fractional digits for `Decimal`/`Scientific`.
		 * `daw::max_value<unsigned>` disables the explicit precision limit.
		 * @tparam Options Options created with options::fp_opt
		 * @tparam Constructor Callable used to construct the result
		 */
		template<typename T = double,
		         options::FPOutputFormat Format = options::FPOutputFormat::Auto,
		         unsigned Precision = daw::max_value<unsigned>,
		         json_options_t Options = fp_opts_def,
		         typename Constructor = use_default>
		using json_fp_no_name =
		  json_base::json_fp<T, Format, Precision, Options, Constructor>;

		/**
		 * Maps an unnamed JSON number or null to a nullable floating-point value.
		 * An empty value is emitted as null because an unnamed array or tuple
		 * element cannot be omitted.
		 * @tparam T Nullable type whose underlying value is floating point
		 * @tparam Format Formatting used during serialization; see `json_fp` for
		 * the `Auto`, `Decimal`, `Scientific`, and `Minimum` behaviours. The
		 * nullable wrapper emits `null` for an empty value.
		 * @tparam Precision Precision used by `Format`: significant digits for
		 * `Auto`/`Minimum`, fractional digits for `Decimal`/`Scientific`.
		 * `daw::max_value<unsigned>` disables the explicit precision limit.
		 * @tparam Options Options created with options::fp_opt
		 * @tparam Constructor Callable used to construct the nullable result
		 */
		template<typename T = std::optional<double>,
		         options::FPOutputFormat Format = options::FPOutputFormat::Auto,
		         unsigned Precision = daw::max_value<unsigned>,
		         json_options_t Options = fp_opts_def,
		         typename Constructor = use_default>
		using json_fp_null_no_name =
		  json_base::json_nullable<T,
		                           json_base::json_fp<json_details::unwrapped_t<T>,
		                                              Format, Precision, Options>,
		                           JsonNullable::NullVisible, Constructor>;

		/**
		 * Maps an unnamed JSON number to a floating-point value with narrowing
		 * checks enabled and provides explicit control over its serialized format
		 * and precision.
		 * @tparam T Floating-point type to parse and pass to Constructor
		 * @tparam Format Formatting used during serialization; see `json_fp` for
		 * the `Auto`, `Decimal`, `Scientific`, and `Minimum` behaviours.
		 * Narrowing checks affect parsing only.
		 * @tparam Precision Precision used by `Format`: significant digits for
		 * `Auto`/`Minimum`, fractional digits for `Decimal`/`Scientific`.
		 * `daw::max_value<unsigned>` disables the explicit precision limit.
		 * @tparam Options Options created with options::fp_opt; narrowing checks
		 * are enabled by this alias
		 * @tparam Constructor Callable used to construct the result
		 */
		template<typename T = double, json_options_t Options = fp_opts_def,
		         options::FPOutputFormat Format = options::FPOutputFormat::Auto,
		         unsigned Precision = daw::max_value<unsigned>,
		         typename Constructor = use_default>
		using json_checked_fp_no_name =
		  json_base::json_fp<T, Format, Precision,
		                     json_details::fp_opts_set<
		                       Options, options::JsonRangeCheck::CheckForNarrowing>,
		                     Constructor>;

		/**
		 * Maps an unnamed JSON number or null to a nullable floating-point value
		 * with narrowing checks enabled. An empty value is emitted as null because
		 * an unnamed array or tuple element cannot be omitted.
		 * @tparam T Nullable type whose underlying value is floating point
		 * @tparam Format Formatting used during serialization; see `json_fp` for
		 * the `Auto`, `Decimal`, `Scientific`, and `Minimum` behaviours. Narrowing
		 * checks affect parsing only; the nullable wrapper emits `null` for an
		 * empty value.
		 * @tparam Precision Precision used by `Format`: significant digits for
		 * `Auto`/`Minimum`, fractional digits for `Decimal`/`Scientific`.
		 * `daw::max_value<unsigned>` disables the explicit precision limit.
		 * @tparam Options Options created with options::fp_opt; narrowing checks
		 * are enabled by this alias
		 * @tparam Constructor Callable used to construct the nullable result
		 */
		template<typename T = std::optional<double>,
		         options::FPOutputFormat Format = options::FPOutputFormat::Auto,
		         unsigned Precision = daw::max_value<unsigned>,
		         json_options_t Options = fp_opts_def,
		         typename Constructor = use_default>
		using json_checked_fp_null_no_name = json_base::json_nullable<
		  T,
		  json_base::json_fp<
		    json_details::unwrapped_t<T>, Format, Precision,
		    json_details::fp_opts_set<Options,
		                              options::JsonRangeCheck::CheckForNarrowing>>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename T, json_options_t Options, typename Constructor>
			struct json_bool {
				using i_am_a_json_type = void;

				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     default_constructor<T>, Constructor>;

				static_assert(
				  daw::is_callable_v<constructor_t, T>,
				  "Constructor must support copy and/or move construction" );
				using parse_to_t = std::invoke_result_t<constructor_t, T>;

				static constexpr auto expected_type = JsonParseTypes::Bool;

				static constexpr options::LiteralAsStringOpt literal_as_string =
				  json_details::get_bits_for<options::LiteralAsStringOpt>( bool_opts,
				                                                           Options );

				static constexpr auto underlying_json_type = JsonBaseParseTypes::Bool;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_bool<NewName, T, Options, Constructor>;

				using as_string =
				  json_bool<T,
				            json_details::bool_opts_set<
				              Options, options::LiteralAsStringOpt::Always>,
				            Constructor>;
			};
		} // namespace json_base

		/**
		 * The member is a nullable boolean
		 * @tparam Name name of json member
		 * @tparam T result type to pass to Constructor
		 * @tparam Constructor Callable used to construct result
		 */
		template<JSONNAMETYPE Name, typename T, json_options_t Options,
		         typename Constructor>
		struct json_bool : json_base::json_bool<T, Options, Constructor> {

			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_bool<T, Options, Constructor>;
		};

		template<typename T = bool, json_options_t Options = bool_opts_def,
		         typename Constructor = use_default>
		using json_bool_no_name = json_base::json_bool<T, Options, Constructor>;

		template<typename T = std::optional<bool>,
		         json_options_t Options = bool_opts_def,
		         typename Constructor = use_default>
		using json_bool_null_no_name = json_base::json_nullable<
		  T, json_base::json_bool<json_details::unwrapped_t<T>, Options>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			/// String - A raw string as is.  Escapes are left in.
			template<typename String, json_options_t Options, typename Constructor>
			struct json_string_raw {
				using i_am_a_json_type = void;

				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     default_constructor<String>, Constructor>;

				static_assert(
				  daw::is_callable_v<constructor_t, String>,
				  "Constructor must support copy and/or move construction" );
				using parse_to_t = std::invoke_result_t<constructor_t, String>;

				static constexpr auto expected_type = JsonParseTypes::StringRaw;

				static constexpr auto underlying_json_type = JsonBaseParseTypes::String;

				static constexpr options::EightBitModes eight_bit_mode =
				  json_details::get_bits_for<options::EightBitModes>( string_raw_opts,
				                                                      Options );

				static constexpr options::AllowEscapeCharacter allow_escape_character =
				  json_details::get_bits_for<options::AllowEscapeCharacter>(
				    string_raw_opts, Options );
				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_string_raw<NewName, String, Options, Constructor>;

				using as_string = json_string_raw;
			};
		} // namespace json_base

		/**
		 * String - A raw string as is.  Escapes are left in.
		 * @tparam Name of json member
		 * @tparam String result type constructed by Constructor
		 * @tparam Constructor a callable taking as arguments ( char const *,
		 * std::size_t )
		 */
		template<JSONNAMETYPE Name, typename String, json_options_t Options,
		         typename Constructor>
		struct json_string_raw
		  : json_base::json_string_raw<String, Options, Constructor> {
			using i_am_a_json_type = void;

			static constexpr daw::string_view name = Name;

			using without_name =
			  json_base::json_string_raw<String, Options, Constructor>;
		};

		template<typename T = std::string,
		         json_options_t Options = string_raw_opts_def,
		         typename Constructor = use_default>
		using json_string_raw_no_name =
		  json_base::json_string_raw<T, Options, Constructor>;

		template<typename T = std::optional<std::string>,
		         json_options_t Options = string_raw_opts_def,
		         typename Constructor = use_default>
		using json_string_raw_null_no_name = json_base::json_nullable<
		  T, json_base::json_string_raw<json_details::unwrapped_t<T>, Options>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename String, json_options_t Options, typename Constructor>
			struct json_string {
				using i_am_a_json_type = void;

				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     default_constructor<String>, Constructor>;

				static_assert(
				  daw::is_callable_v<constructor_t, String>,
				  "Constructor must support copy and/or move construction" );
				using parse_to_t = std::invoke_result_t<constructor_t, String>;

				static constexpr auto expected_type = JsonParseTypes::StringEscaped;

				static constexpr options::EightBitModes eight_bit_mode =
				  json_details::get_bits_for<options::EightBitModes>( string_opts,
				                                                      Options );

				static constexpr auto escape_output =
				  json_details::get_bits_for<options::EscapeValidUTF8>( string_opts,
				                                                        Options );

				static constexpr auto underlying_json_type = JsonBaseParseTypes::String;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_string<NewName, String, Options, Constructor>;

				using as_string = json_string;
			};
		} // namespace json_base

		/**
		 * Member is an escaped string and requires unescaping and escaping of
		 * string data
		 * @tparam Name of json member
		 * @tparam String result type constructed by Constructor
		 * @tparam Constructor a callable taking as arguments ( InputIterator,
		 * InputIterator ).  If others are needed use the Constructor callable
		 * convert
		 */
		template<JSONNAMETYPE Name, typename String, json_options_t Options,
		         typename Constructor>
		struct json_string : json_base::json_string<String, Options, Constructor> {
			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_string<String, Options, Constructor>;
		};

		template<typename T = std::string, json_options_t Options = string_opts_def,
		         typename Constructor = use_default>
		using json_string_no_name = json_base::json_string<T, Options, Constructor>;

		template<typename T = std::optional<std::string>,
		         json_options_t Options = string_opts_def,
		         typename Constructor = use_default>
		using json_string_null_no_name = json_base::json_nullable<
		  T, json_base::json_string<json_details::unwrapped_t<T>, Options>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename String, json_options_t Options, typename Constructor>
			struct json_string_insitu {
				using i_am_a_json_type = void;

				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     default_constructor<String>, Constructor>;

				static_assert(
				  daw::is_callable_v<constructor_t, String>,
				  "Constructor must support copy and/or move construction" );
				using parse_to_t = std::invoke_result_t<constructor_t, String>;

				static constexpr auto expected_type = JsonParseTypes::StringInsitu;

				static constexpr options::EightBitModes eight_bit_mode =
				  json_details::get_bits_for<options::EightBitModes>( string_opts,
				                                                      Options );

				static constexpr auto escape_output =
				  json_details::get_bits_for<options::EscapeValidUTF8>( string_opts,
				                                                        Options );

				static constexpr auto underlying_json_type = JsonBaseParseTypes::String;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_string_insitu<NewName, String, Options, Constructor>;

				using as_string = json_string_insitu;
			};
		} // namespace json_base

		/**
		 * Decode a JSON string in place and borrow its storage by default.
		 * Requires AllowStringMutation::yes (normally via from_json_insitu).
		 * The input is consumed: it must not be parsed again after mutation.
		 * Keep its storage alive and at a stable address while using views.
		 * No null terminator is written; embedded nulls are supported.
		 * Constructor receives (char *, std::size_t).
		 */

		template<JSONNAMETYPE Name, typename String, json_options_t Options,
		         typename Constructor>
		struct json_string_insitu : json_base::json_string_insitu<String, Options, Constructor> {
			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_string_insitu<String, Options, Constructor>;
		};

		template<typename T = std::string_view, json_options_t Options = string_opts_def,
		         typename Constructor = use_default>
		using json_string_insitu_no_name = json_base::json_string_insitu<T, Options, Constructor>;

		template<typename T = std::optional<std::string_view>,
		         json_options_t Options = string_opts_def,
		         typename Constructor = use_default>
		using json_string_insitu_null_no_name = json_base::json_nullable<
		  T, json_base::json_string_insitu<json_details::unwrapped_t<T>, Options>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename T, typename Constructor>
			struct json_date {
				using clock_type = typename T::clock;
				using duration_type = typename T::duration;
				using i_am_a_json_type = void;
				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     construct_from_iso8601_timestamp<T>, Constructor>;

				using wrapped_type = T;

				using parse_to_t = T;

				static constexpr auto expected_type = JsonParseTypes::Date;
				static constexpr auto underlying_json_type = JsonBaseParseTypes::String;

				template<JSONNAMETYPE NewName>
				using with_name = daw::json::json_date<NewName, T, Constructor>;
			};
		} // namespace json_base

		/**
		 * Link to a JSON string representing a nullable date
		 * @tparam Name name of JSON member to link to
		 * @tparam T C++ type to construct, by default is a time_point
		 * @tparam Constructor A Callable used to construct a T.
		 * Must accept a char pointer and size as argument to the date/time string.
		 */
		template<JSONNAMETYPE Name, typename T, typename Constructor>
		struct json_date : json_base::json_date<T, Constructor> {
			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_date<T, Constructor>;
		};

		template<typename T, typename Constructor = use_default>
		using json_date_no_name = json_base::json_date<T, Constructor>;

		template<typename T, typename Constructor = use_default>
		using json_date_null_no_name = json_base::json_nullable<
		  T, json_base::json_date<json_details::unwrapped_t<T>>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			/// @brief Mark a member as nullable
			/// @tparam T type of the value being mapped to(e.g. std::optional<Foo>)
			/// @tparam JsonMember Json Type or type of value when present, deduced
			/// from T if not specified
			/// @tparam Constructor Specify a Constructor type or use
			/// the default nullable_constructor<T>
			template<typename T, typename JsonMember, JsonNullable NullableType,
			         typename Constructor, typename IsNull>
			struct json_nullable {
				using i_am_a_json_type = void;
				using i_am_a_json_nullable = void;
				static constexpr auto nullable = NullableType;
				using wrapped_type = T;
				using raw_member_type = typename daw::conditional_t<
				  not std::is_same_v<JsonMember, use_default>,
				  daw::traits::identity<JsonMember>,
				  daw::conditional_t<
				    concepts::is_nullable_value_v<T>,
				    json_details::ident_trait<concepts::nullable_value_type_t, T>,
				    std::conditional<json_details::has_op_star_v<T>,
				                     json_details::unwrapped_t<T>, T>>>::type;

				using member_type = typename daw::conditional_t<
				  json_details::is_a_json_type_v<raw_member_type>,
				  daw::traits::identity<raw_member_type>,
				  json_details::ident_trait<json_details::json_deduced_type,
				                            raw_member_type>>::type;
				using is_null_checker = IsNull;
				static_assert( json_details::is_no_name_v<member_type>,
				               "JsonMember template paramater must be noname type" );
				using parse_to_t = T;
				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     nullable_constructor<T>, Constructor>;

				static constexpr auto expected_type = JsonParseTypes::Null;

				static constexpr auto base_expected_type = member_type::expected_type;

				static constexpr auto underlying_json_type =
				  member_type::underlying_json_type;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_nullable<NewName, T, JsonMember, NullableType,
				                           Constructor, IsNull>;
			};
		} // namespace json_base

		namespace json_details {
			// Will be specialized
			template<typename T, typename JsonMember, JsonNullable NullableType,
			         typename Constructor>
			inline constexpr bool must_be_class_member_v<
			  json_base::json_nullable<T, JsonMember, NullableType, Constructor>> =
			  true;

			template<typename T, typename JsonMember, JsonNullable NullableType,
			         typename Constructor>
			struct json_base_type<
			  json_base::json_nullable<T, JsonMember, NullableType, Constructor>> {
				using member_type =
				  typename json_base::json_nullable<T, JsonMember, NullableType,
				                                    Constructor>::member_type;
				using type = json_details::json_result_t<member_type>;
			};
		} // namespace json_details

		/// @brief Mark a member as nullable
		/// @tparam T type of the value being mapped to(e.g. std::optional<Foo>)
		/// @tparam JsonMember Json Type or type of value when present, deduced from
		/// T if not specified
		/// @tparam NullableType Whether an empty class member may be omitted or
		/// must be emitted as null
		/// @tparam Constructor Specify a Constructor type or use
		/// the default nullable_constructor<T>
		/// @tparam IsNull Specify a callable that returns true if the T is null.
		template<typename T, typename JsonMember = use_default,
		         typename Constructor = use_default, typename IsNull = use_default>
		using json_nullable_no_name =
		  json_base::json_nullable<T, JsonMember, JsonNullable::NullVisible,
		                           Constructor, IsNull>;

		/// @brief Mark a member as nullable
		/// @tparam Name name of JSON member
		/// @tparam T type of the value being mapped to(e.g. std::optional<Foo>)
		/// @tparam JsonMember Json Type or type of value when present, deduced from
		/// T if not specified
		/// @tparam NullableType Whether an empty class member may be omitted or
		/// must be emitted as null
		/// @tparam Constructor Specify a Constructor type or use
		/// the default nullable_constructor<T>
		/// @tparam IsNull Specify a callable that returns true if the T is null.
		template<JSONNAMETYPE Name, typename T, typename JsonMember,
		         JsonNullable NullableType, typename Constructor, typename IsNull>
		struct json_nullable : json_base::json_nullable<T, JsonMember, NullableType,
		                                                Constructor, IsNull> {

			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_nullable<T, JsonMember, NullableType,
			                                              Constructor, IsNull>;
		};

		namespace json_base {
			template<typename T, typename Constructor>
			struct json_class {
				using i_am_a_json_type = void;
				using wrapped_type = T;

				using constructor_t = daw::conditional_t<
				  json_details::is_a_json_map_alias_v<T>, daw::construct_a_t<T>,
				  json_details::json_class_constructor_t<T, Constructor>>;

				using json_member_list = json_data_contract_trait_t<T>;

				using data_contract = json_data_contract_trait_t<T>;

				using parse_to_t = typename daw::conditional_t<
				  force_aggregate_construction_v<T>, daw::traits::identity<T>,
				  daw::traits::identity<
				    typename data_contract::template result_type<constructor_t>>>::type;

				static constexpr auto expected_type = JsonParseTypes::Class;

				static constexpr auto underlying_json_type = JsonBaseParseTypes::Class;

				template<JSONNAMETYPE NewName>
				using with_name = daw::json::json_class<NewName, T, Constructor>;
			};
		} // namespace json_base

		/**
		 * Link to a JSON class
		 * @tparam Name name of JSON member to link to
		 * @tparam T type that has specialization of
		 * daw::json::json_data_contract
		 * @tparam Constructor A callable used to construct T.  The
		 * default supports normal and aggregate construction
		 */
		template<JSONNAMETYPE Name, typename T, typename Constructor>
		struct json_class : json_base::json_class<T, Constructor> {

			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_class<T, Constructor>;
		};

		template<typename T, typename Constructor = use_default>
		using json_class_no_name = json_base::json_class<T, Constructor>;

		namespace json_base {
			template<JSONNAMETYPE JsonPath, typename JsonMember>
			struct json_submember {
				using i_am_a_json_type = void;
				static_assert(
				  json_details::has_unnamed_default_type_mapping_v<JsonMember>,
				  "Missing specialization of daw::json::json_data_contract for class "
				  "mapping or specialization of daw::json::json_link_basic_type_map" );
				using member_type = json_details::json_deduced_type<JsonMember>;

				static_assert( json_details::is_a_json_type_v<member_type>,
				               "JsonMember must be a JSON Link mapping or a type with a "
				               "deduced mapping" );
				static_assert( json_details::is_no_name_v<member_type>,
				               "JsonMember must be an unnamed mapping" );

				static constexpr daw::string_view json_path = JsonPath;
				static_assert( not json_path.empty( ),
				               "json_submember requires a non-empty JsonPath" );
				static_assert(
				  [] {
					  // An odd number of trailing backslashes leaves the last one
					  // escaping nothing
					  bool unpaired = false;
					  auto n = std::size( json_path );
					  while( n > 0 and json_path[n - 1U] == '\\' ) {
						  unpaired = not unpaired;
						  --n;
					  }
					  return not unpaired;
				  }( ),
				  "json_submember JsonPath ends in a backslash that escapes "
				  "nothing.  Write \\\\ for a backslash at the end of a name" );

				using parse_to_t = json_details::json_result_t<member_type>;
				static constexpr auto expected_type = JsonParseTypes::Submember;
				static constexpr auto underlying_json_type = JsonBaseParseTypes::None;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_submember<NewName, JsonPath, JsonMember>;
			};
		} // namespace json_base

		/**
		 * Parse the value at JsonPath within the named JSON class/array member.
		 * JsonPath uses the same syntax as the path overloads of from_json.
		 *
		 * @par Invariants
		 * - JsonPath is non-empty and JsonMember is an unnamed mapping.
		 * - Each path step must match its JSON container: member names require an
		 *   object and indexes require an array.
		 * - The outer member and the complete inner path must exist when parsing.
		 * - Serialization emits only the minimal object/array hierarchy described
		 *   by JsonPath; JSON members not represented by the mapping are not
		 *   reconstructed.
		 * - Serialization supports only array index `[0]`. Any other array index
		 *   reports ErrorReason::OutputError.
		 * - A contract must not use more than one json_submember with the same Name.
		 *
		 * A missing inner path reports ErrorReason::JSONPathNotFound. A path step
		 * whose container type does not match reports ErrorReason::InvalidJSONPath.
		 */
		template<JSONNAMETYPE Name, JSONNAMETYPE JsonPath, typename JsonMember>
		struct json_submember
		  : json_base::json_submember<JsonPath, JsonMember> {
			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_submember<JsonPath, JsonMember>;
		};

		template<typename T, typename Constructor = use_default>
		using json_class_null_no_name = json_base::json_nullable<
		  T, json_base::json_class<json_details::unwrapped_t<T>>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			/**
			 * A class mapping that delays access to T's data contract. This allows T
			 * to appear recursively in its own contract through a finite indirection,
			 * such as a container.
			 */
			template<typename T, typename Constructor = use_default>
			struct json_recursive_class {
				using i_am_a_json_type = void;
				using wrapped_type = T;

				using constructor_t =
				  json_details::json_class_constructor_t<T, Constructor>;
				using parse_to_t = T;

				static constexpr auto expected_type = JsonParseTypes::Class;
				static constexpr auto underlying_json_type = JsonBaseParseTypes::Class;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_recursive_class<NewName, T, Constructor>;
			};
		} // namespace json_base

		/**
		 * Link to a recursively mapped JSON class member without eagerly
		 * instantiating T's data contract.
		 */
		template<JSONNAMETYPE Name, typename T, typename Constructor>
		struct json_recursive_class
		  : json_base::json_recursive_class<T, Constructor> {
			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_recursive_class<T, Constructor>;
		};

		template<typename T, typename Constructor = use_default>
		using json_recursive_class_no_name =
		  json_base::json_recursive_class<T, Constructor>;

#if defined( DAW_JSON_HAS_REFLECTION )
		/**
		 * Link to a JSON class
		 * @tparam Name name of JSON member to link to
		 * @tparam T type that has specialization of
		 * daw::json::json_data_contract
		 * @tparam Constructor A callable used to construct T.  The
		 * default supports normal and aggregate construction
		 */
		template<JSONNAMETYPE Name, typename T>
		struct json_reflected_class : json_base::json_reflected_class<T> {

			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_reflected_class<T>;
		};
		template<typename T>
		using json_reflected_class_no_name = json_base::json_reflected_class<T>;

		namespace json_base {
			template<typename T>
			struct json_reflected_class {
				using i_am_a_json_type = void;
				using wrapped_type = T;

				using parse_to_t = T;

				static constexpr auto expected_type = JsonParseTypes::ReflectedClass;
				using constructor_t = default_constructor<T>;

				static constexpr auto underlying_json_type = JsonBaseParseTypes::Class;

				template<JSONNAMETYPE NewName>
				using with_name = daw::json::json_reflected_class<NewName, T>;

				static constexpr std::size_t member_count =
				  refl_details::get_non_ignored_reflectible_members<T>( ).size( );

				/// The member links parse_to_class parses with
				using json_member_list_t =
				  typename decltype( []<std::size_t... Idx>(
				                       std::index_sequence<Idx...> ) {
					  return daw::traits::identity<
					    json_member_list<refl_details::get_member_link_t<T, Idx>...>>{ };
				  }( std::make_index_sequence<member_count>{ } ) )::type;

				[[nodiscard]] static constexpr T parse_to_class( auto &parse_state ) {
					return [&]<std::size_t... Idx>( std::index_sequence<Idx...> seq ) {
						return json_details::parse_json_reflected_class<
						  json_reflected_class,
						  refl_details::get_member_link_t<T, Idx>...>( parse_state, seq );
					}( std::make_index_sequence<member_count>{ } );
				}

				template<typename OutputIterator, typename Value>
				[[nodiscard]] static constexpr OutputIterator
				serialize( OutputIterator it, Value const &v ) {
					static constexpr auto member_count =
					  refl_details::get_non_ignored_reflectible_members<T>( ).size( );

					return [&]<std::size_t... Idx>( std::index_sequence<Idx...> seq ) {
						return json_details::serialize_json_class<
						  refl_details::get_member_link_t<T, Idx>...>(
						  it, refl_details::to_tuple( v ), v, seq );
					}( std::make_index_sequence<member_count>{ } );
				}
			};
		} // namespace json_base
#endif

		/***
		 * A type to hold the types for parsing variants.
		 * @tparam JsonElements Up to one of a JsonElement that is a JSON number,
		 * string, object, or array
		 */
		template<typename... JsonElements>
		using json_tagged_variant_type_list
		  [[deprecated( "Use json_variant_type_list, removal in v4" )]] =
		    json_variant_type_list<JsonElements...>;

		template<typename>
		struct non_discriminated_variant_base_map;

		/// This ensures that we only map to up to one of each of the basic JSON
		/// types(Number, Bool, String, Array, Class) plus being optionally
		/// nullable.
		/// \tparam JsonElements The types we are mapping to
		template<typename... JsonElements>
		struct non_discriminated_variant_base_map<
		  json_variant_type_list<JsonElements...>> {
			static_assert(
			  sizeof...( JsonElements ) <= 5U,
			  "There can be at most 5 items, one for each JsonBaseParseTypes" );

			static_assert(
			  json_details::all_have_deduced_type_v<JsonElements...>,
			  "Missing specialization of daw::json::json_data_contract for class "
			  "mapping or specialization of daw::json::json_link_basic_type_map" );

			static_assert(
			  json_details::all_unique_base_types<JsonElements...>( ),
			  "Can only have 1 of each boolean, number, string, class, array" );

			static constexpr std::size_t base_map[5] = {
			  json_details::find_json_element<JsonBaseParseTypes::Number>(
			    { json_details::json_deduced_type<
			      JsonElements>::underlying_json_type... } ),
			  json_details::find_json_element<JsonBaseParseTypes::Bool>(
			    { json_details::json_deduced_type<
			      JsonElements>::underlying_json_type... } ),
			  json_details::find_json_element<JsonBaseParseTypes::String>(
			    { json_details::json_deduced_type<
			      JsonElements>::underlying_json_type... } ),
			  json_details::find_json_element<JsonBaseParseTypes::Class>(
			    { json_details::json_deduced_type<
			      JsonElements>::underlying_json_type... } ),
			  json_details::find_json_element<JsonBaseParseTypes::Array>(
			    { json_details::json_deduced_type<
			      JsonElements>::underlying_json_type... } ) };
		};

		namespace json_base {
			template<typename Variant, typename JsonElements, typename Constructor>
			struct json_variant {
				using i_am_a_json_type = void;

				using json_elements = typename daw::conditional_t<
				  std::is_same_v<JsonElements, use_default>,
				  json_details::variant_alternatives_list<Variant>,
				  daw::traits::identity<JsonElements>>::type;
				using base_map = non_discriminated_variant_base_map<json_elements>;

				static_assert(
				  json_details::is_variant_type_list_v<json_elements>,
				  "Expected a json_variant_type_list or could not deduce alternatives "
				  "from Variant" );

				using constructor_t =
				  json_details::json_class_constructor_t<Variant, Constructor>;
				using parse_to_t = Variant;

				static constexpr auto expected_type = JsonParseTypes::Variant;

				static constexpr auto underlying_json_type = JsonBaseParseTypes::None;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_variant<NewName, Variant, JsonElements, Constructor>;
			};
		} // namespace json_base

		/***
		 * Link to a basic variant type that has no more than one of each of string,
		 * boolean, number, class, or array.
		 * @tparam Name name of JSON member to link to
		 * @tparam JsonElements a json_variant_type_list
		 * @tparam Constructor A callable used to construct T.  The
		 * default supports normal and aggregate construction
		 */
		template<JSONNAMETYPE Name, typename Variant, typename JsonElements,
		         typename Constructor>
		struct json_variant
		  : json_base::json_variant<Variant, JsonElements, Constructor> {
			static constexpr daw::string_view name = Name;

			using without_name =
			  json_base::json_variant<Variant, JsonElements, Constructor>;
		};

		template<typename Variant, typename JsonElements = use_default,
		         typename Constructor = use_default>
		using json_variant_no_name =
		  json_base::json_variant<Variant, JsonElements, Constructor>;

		template<typename Variant, typename JsonElements = use_default,
		         typename Constructor = use_default>
		using json_variant_null_no_name = json_base::json_nullable<
		  Variant,
		  json_base::json_variant<json_details::unwrapped_t<Variant>, JsonElements>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename T, typename TagMember, typename Switcher,
			         typename JsonElements, typename Constructor>
			struct json_tagged_variant {
				using i_am_a_json_type = void;
				using i_am_a_json_tagged_variant = void;

				using json_elements = typename daw::conditional_t<
				  std::is_same_v<JsonElements, use_default>,
				  json_details::variant_alternatives_list<T>,
				  daw::traits::identity<JsonElements>>::type;
				static_assert(
				  json_details::is_variant_type_list_v<json_elements>,
				  "Expected a json_variant_type_list or could not deduce alternatives "
				  "from Variant" );

				static_assert( json_details::is_a_json_type_v<TagMember>,
				               "The TagMember type must have a name and be a "
				               "member of the same object as this" );

				using dependent_member = TagMember;

				static_assert( json_details::is_an_ordered_member_v<dependent_member> or
				                 ( json_details::is_a_json_type_v<dependent_member> and
				                   not json_details::is_no_name_v<TagMember> ),
				               "Must specify the location in tuple or name of member "
				               "for TagMember" );

				using tag_member = typename daw::conditional_t<
				  json_details::is_a_json_type_v<TagMember>,
				  daw::traits::identity<TagMember>,
				  daw::traits::identity<json_details::json_deduced_type<TagMember>>>::
				  type;

				using tag_member_class_wrapper = daw::conditional_t<
				  json_details::is_an_ordered_member_v<tag_member>,
				  json_tuple<std::tuple<json_details::json_result_t<tag_member>>,
				             json_tuple_types_list<tag_member>>,
				  json_details::json_deduced_type<tuple_json_mapping<tag_member>>>;

				using switcher = Switcher;
				using constructor_t =
				  json_details::json_class_constructor_t<T, Constructor>;

				using parse_to_t = T;

				static constexpr auto expected_type = JsonParseTypes::VariantTagged;

				static constexpr auto underlying_json_type = JsonBaseParseTypes::None;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_tagged_variant<NewName, T, TagMember, Switcher,
				                                 JsonElements, Constructor>;
			};
		} // namespace json_base

		/***
		 * Link to a nullable variant like data type that is discriminated via
		 * another member.
		 * @tparam Name name of JSON member to link to
		 * @tparam T type of value to construct
		 * @tparam TagMember JSON element to pass to Switcher. Does not have to be
		 * declared in member list
		 * @tparam Switcher A callable that returns an index into JsonElements when
		 * passed the TagMember object in parent member list
		 * @tparam JsonElements a json_tagged_variant_type_list, defaults to type
		 * elements of T when T is a std::variant and they are all auto mappable
		 * @tparam Constructor A callable used to construct T.  The
		 * default supports normal and aggregate construction
		 */
		template<JSONNAMETYPE Name, typename T, typename TagMember,
		         typename Switcher, typename JsonElements, typename Constructor>
		struct json_tagged_variant
		  : json_base::json_tagged_variant<T, TagMember, Switcher, JsonElements,
		                                   Constructor> {

			static constexpr daw::string_view name = Name;

			using without_name =
			  json_base::json_tagged_variant<T, TagMember, Switcher, JsonElements,
			                                 Constructor>;
		};

		template<typename T, typename TagMember, typename Switcher,
		         typename JsonElements = use_default,
		         typename Constructor = use_default>
		using json_tagged_variant_no_name =
		  json_base::json_tagged_variant<T, TagMember, Switcher, JsonElements,
		                                 Constructor>;

		template<typename T, typename TagMember, typename Switcher,
		         typename JsonElements = use_default,
		         typename Constructor = use_default>
		using json_tagged_variant_null_no_name = json_base::json_nullable<
		  T,
		  json_base::json_tagged_variant<json_details::unwrapped_t<T>, TagMember,
		                                 Switcher, JsonElements>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename T, typename FromJsonConverter, typename ToJsonConverter,
			         json_options_t Options>
			struct json_custom {
				using i_am_a_json_type = void;

				using from_converter_t = typename daw::conditional_t<
				  std::is_same_v<use_default, FromJsonConverter>,
				  json_details::ident_trait<default_from_json_converter_t, T>,
				  daw::traits::identity<FromJsonConverter>>::type;

				using to_converter_t = typename daw::conditional_t<
				  std::is_same_v<use_default, ToJsonConverter>,
				  json_details::ident_trait<default_to_json_converter_t, T>,
				  daw::traits::identity<ToJsonConverter>>::type;

				using constructor_t = from_converter_t;

				static_assert(
				  daw::is_callable_v<from_converter_t, std::string_view>,
				  "Constructor must support construction from std::string_view" );
				using parse_to_t =
				  std::invoke_result_t<from_converter_t, std::string_view>;

				static_assert(
				  daw::is_callable_v<to_converter_t, parse_to_t> or
				    daw::is_callable_r_v<char *, to_converter_t, char *, parse_to_t>,
				  "ToConverter must be callable with T or T and and OutputIterator" );

				static constexpr auto expected_type = JsonParseTypes::Custom;
				static constexpr auto base_expected_type = JsonParseTypes::Custom;

				static constexpr options::JsonCustomTypes custom_json_type =
				  json_details::get_bits_for<options::JsonCustomTypes>(
				    json_custom_opts, Options );

				static constexpr auto underlying_json_type = JsonBaseParseTypes::String;

				template<JSONNAMETYPE NewName>
				using with_name = daw::json::json_custom<NewName, T, FromJsonConverter,
				                                         ToJsonConverter, Options>;
			};
		} // namespace json_base

		/// @brief Allow parsing of a type that does not fit
		/// @tparam Name Name of JSON member to link to
		/// @tparam T type of value being constructed
		/// @tparam FromJsonConverter Callable that accepts a std::string_view of
		/// the range to parse
		/// @tparam ToJsonConverter Returns a string from the value
		template<JSONNAMETYPE Name, typename T, typename FromJsonConverter,
		         typename ToJsonConverter, json_options_t Options>
		struct json_custom
		  : json_base::json_custom<T, FromJsonConverter, ToJsonConverter, Options> {

			static constexpr daw::string_view name = Name;

			using without_name =
			  json_base::json_custom<T, FromJsonConverter, ToJsonConverter, Options>;
		};

		template<typename T, typename FromJsonConverter = use_default,
		         typename ToJsonConverter = use_default,
		         json_options_t Options = json_custom_opts_def>
		using json_custom_no_name =
		  json_base::json_custom<T, FromJsonConverter, ToJsonConverter, Options>;

		template<typename T, typename FromJsonConverter = use_default,
		         typename ToJsonConverter = use_default,
		         json_options_t Options = json_custom_opts_def>
		using json_custom_lit_no_name =
		  json_base::json_custom<T, FromJsonConverter, ToJsonConverter,
		                         json_details::json_custom_opts_set<
		                           Options, options::JsonCustomTypes::Literal>>;

		template<typename T, typename FromJsonConverter = use_default,
		         typename ToJsonConverter = use_default,
		         json_options_t Options = json_custom_opts_def,
		         typename Constructor = use_default>
		using json_custom_null_no_name = json_base::json_nullable<
		  T,
		  json_base::json_custom<json_details::unwrapped_t<T>, FromJsonConverter,
		                         ToJsonConverter, Options>,
		  JsonNullable::NullVisible, Constructor>;

		template<typename T, typename FromJsonConverter = use_default,
		         typename ToJsonConverter = use_default,
		         json_options_t Options = json_custom_opts_def,
		         typename Constructor = use_default>
		using json_custom_lit_null_no_name = json_base::json_nullable<
		  T,
		  json_base::json_custom<json_details::unwrapped_t<T>, FromJsonConverter,
		                         ToJsonConverter,
		                         json_details::json_custom_opts_set<
		                           Options, options::JsonCustomTypes::Literal>>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename JsonElement, typename Container, typename Constructor>
			struct json_array {
				using i_am_a_json_type = void;

				static_assert(
				  json_details::has_unnamed_default_type_mapping_v<JsonElement>,
				  "Missing specialization of daw::json::json_data_contract for class "
				  "mapping or specialization of daw::json::json_link_basic_type_map" );
				using json_element_t = json_details::json_deduced_type<JsonElement>;

				static_assert(
				  not is_missing_data_contract_or_unknown_type_v<json_element_t>,
				  "Unknown JsonElement type." );
				static_assert( json_details::is_no_name_v<json_element_t>,
				               "Array elements must not have names" );
				static_assert( json_details::is_a_json_type_v<json_element_t>,
				               "Error determining element type" );

				static constexpr auto expected_type = JsonParseTypes::Array;

				static_assert( json_details::is_no_name_v<json_element_t>,
				               "All elements of json_array must be have no_name" );
				static constexpr auto underlying_json_type = JsonBaseParseTypes::Array;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_array<NewName, JsonElement, Container, Constructor>;
			};
		} // namespace json_base

		/** Link to a JSON array
		 * @tparam Name name of JSON member to link to
		 * @tparam Container type of C++ container being constructed(e.g.
		 * vector<int>)
		 * @tparam JsonElement Json type being parsed e.g. json_number,
		 * json_string...
		 * @tparam Constructor A callable used to make Container,
		 * default will use the Containers constructor.  Both normal and aggregate
		 * are supported
		 */
		template<JSONNAMETYPE Name, typename JsonElement, typename Container,
		         typename Constructor>
		struct json_array
		  : json_base::json_array<JsonElement, Container, Constructor> {

			static constexpr daw::string_view name = Name;

			// This is needed because json_base::json_array does not have a parse_to_t
			using parse_to_t = json_details::json_result_t<
			  json_base::json_array<JsonElement, Container, Constructor>>;

			using without_name =
			  json_base::json_array<JsonElement, Container, Constructor>;
		};

		template<typename JsonElement, typename Container = use_default,
		         typename Constructor = use_default>
		using json_array_no_name =
		  json_base::json_array<JsonElement, Container, Constructor>;

		template<typename JsonElement, typename WrappedContainer,
		         typename Constructor = use_default>
		using json_array_null_no_name = json_base::json_nullable<
		  WrappedContainer,
		  json_base::json_array<JsonElement,
		                        json_details::unwrapped_t<WrappedContainer>>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename JsonElement, typename SizeMember,
			         typename Container = use_default,
			         typename Constructor = use_default>
			struct json_sized_array {
				using i_am_a_json_type = void;
				static_assert(
				  json_details::has_unnamed_default_type_mapping_v<JsonElement>,
				  "Missing specialization of daw::json::json_data_contract for class "
				  "mapping or specialization of daw::json::json_link_basic_type_map" );
				using json_element_t = json_details::json_deduced_type<JsonElement>;
				static_assert(
				  not is_missing_data_contract_or_unknown_type_v<json_element_t>,
				  "Unknown JsonElement type." );
				static_assert( json_details::is_a_json_type_v<json_element_t>,
				               "Error determining element type" );

				using json_element_parse_to_t =
				  json_details::json_result_t<json_element_t>;

				using container_t =
				  daw::conditional_t<std::is_same_v<Container, use_default>,
				                     std::vector<json_element_parse_to_t>, Container>;
				using constructor_t =
				  daw::conditional_t<std::is_same_v<Constructor, use_default>,
				                     default_constructor<container_t>, Constructor>;

				static_assert( json_details::is_a_json_type_v<SizeMember>,
				               "The SizeMember type must have a name and be a "
				               "member of the same object as this" );
				static_assert( SizeMember::expected_type != JsonParseTypes::Null,
				               "The SizeMember cannot be a nullable type" );
				using dependent_member = SizeMember;

				static_assert(
				  daw::is_callable_v<constructor_t, json_element_parse_to_t const *,
				                     json_element_parse_to_t const *, std::size_t>,
				  "Constructor must support copy and/or move construction" );
				using parse_to_t =
				  std::invoke_result_t<constructor_t, json_element_parse_to_t const *,
				                       json_element_parse_to_t const *, std::size_t>;

				static constexpr auto expected_type = JsonParseTypes::SizedArray;

				static_assert( json_details::is_no_name_v<json_element_t>,
				               "All elements of json_array must be have	no_name" );
				static constexpr auto underlying_json_type = JsonBaseParseTypes::Array;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_sized_array<NewName, JsonElement, SizeMember,
				                              Container, Constructor>;
			};
		} // namespace json_base

		namespace json_details {
			template<typename JsonElement, typename SizeMember, typename Container,
			         typename Constructor>
			inline constexpr bool must_be_class_member_v<json_base::json_sized_array<
			  JsonElement, SizeMember, Container, Constructor>> = true;
		}

		template<JSONNAMETYPE Name, typename JsonElement, typename SizeMember,
		         typename Container, typename Constructor>
		struct json_sized_array
		  : json_base::json_sized_array<JsonElement, SizeMember, Container,
		                                Constructor> {

			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_sized_array<JsonElement, SizeMember,
			                                                 Container, Constructor>;
		};

		template<typename JsonElement, typename SizeMember,
		         typename Container = use_default,
		         typename Constructor = use_default>
		using json_sized_array_no_name =
		  json_base::json_sized_array<JsonElement, SizeMember, Container,
		                              Constructor>;

		template<typename JsonElement, typename SizeMember,
		         typename WrappedContainer, typename Constructor = use_default>
		using json_sized_array_null_no_name = json_base::json_nullable<
		  WrappedContainer,
		  json_base::json_sized_array<JsonElement, SizeMember,
		                              json_details::unwrapped_t<WrappedContainer>>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename Container, typename JsonValueType, typename JsonKeyType,
			         typename Constructor>
			struct json_key_value {
				using i_am_a_json_type = void;

				using value_type_t = typename daw::conditional_t<
				  std::is_same_v<use_default, JsonValueType>,
				  json_details::ident_trait<json_details::mapped_type_t, Container>,
				  daw::traits::identity<JsonValueType>>::type;

				using key_type_t = typename daw::conditional_t<
				  std::is_same_v<use_default, JsonKeyType>,
				  json_details::ident_trait<
				    json_details::json_key_lit_fix_t,
				    json_details::key_type_if_avail_t<Container>>,
				  json_details::ident_trait<json_details::json_key_lit_fix_t,
				                            JsonKeyType>>::type;

				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     default_constructor<Container>, Constructor>;

				static_assert(
				  json_details::has_unnamed_default_type_mapping_v<value_type_t>,
				  "Missing specialization of daw::json::json_data_contract for class "
				  "mapping or specialization of daw::json::json_link_basic_type_map" );

				using json_element_t = json_details::json_deduced_type<value_type_t>;

				static_assert(
				  not is_missing_data_contract_or_unknown_type_v<json_element_t>,
				  "Unknown JsonValueType type." );

				static_assert( json_details::is_no_name_v<json_element_t>,
				               "Value member name must be the default no_name" );
				static_assert(
				  json_details::has_unnamed_default_type_mapping_v<key_type_t>,
				  "Missing specialization of daw::json::json_data_contract for class "
				  "mapping or specialization of daw::json::json_link_basic_type_map" );

				using json_key_t = json_details::json_deduced_type<key_type_t>;

				static_assert(
				  not is_missing_data_contract_or_unknown_type_v<json_key_t>,
				  "Unknown JsonKeyType type." );
				static_assert( json_details::is_no_name_v<json_key_t>,
				               "Key member name must be the default no_name" );

				using parse_to_t = Container;

				static constexpr auto expected_type = JsonParseTypes::KeyValue;
				static constexpr auto underlying_json_type = JsonBaseParseTypes::Class;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_key_value<NewName, Container, JsonValueType,
				                            JsonKeyType, Constructor>;
			};
		} // namespace json_base

		/** Map a KV type json class { "Key StringRaw": ValueType, ... }
		 *  to a c++ class.  Keys are Always string like and the destination
		 *  needs to be constructable with a pointer, size
		 *  @tparam Name name of JSON member to link to
		 *  @tparam Container type to put values in
		 *  @tparam JsonValueType Json type of value in kv pair( e.g. json_number,
		 *  json_string, ... ). It also supports basic types like numbers, bool, and
		 * mapped classes and enums(mapped to numbers)
		 *  @tparam JsonKeyType type of key in kv pair.  As with value it supports
		 * basic types too
		 *  @tparam Constructor A callable used to make Container, default will use
		 * the Containers constructor.  Both normal and aggregate are supported
		 */
		template<JSONNAMETYPE Name, typename Container, typename JsonValueType,
		         typename JsonKeyType, typename Constructor>
		struct json_key_value
		  : json_base::json_key_value<Container, JsonValueType, JsonKeyType,
		                              Constructor> {

			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_key_value<Container, JsonValueType,
			                                               JsonKeyType, Constructor>;
		};

		template<typename Container,
		         typename JsonValueType = typename Container::mapped_type,
		         typename JsonKeyType = typename Container::key_type,
		         typename Constructor = use_default>
		using json_key_value_no_name =
		  json_base::json_key_value<Container, JsonValueType, JsonKeyType,
		                            Constructor>;

		template<typename WrappedContainer,
		         typename JsonValueType = typename json_details::unwrapped_t<
		           WrappedContainer>::mapped_type,
		         typename JsonKeyType =
		           typename json_details::unwrapped_t<WrappedContainer>::key_type,
		         typename Constructor = use_default>
		using json_key_value_null_no_name = json_base::json_nullable<
		  WrappedContainer,
		  json_base::json_key_value<json_details::unwrapped_t<WrappedContainer>,
		                            JsonValueType, JsonKeyType>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename Container, typename JsonValueType, typename JsonKeyType,
			         typename Constructor>
			struct json_key_value_array {
				using i_am_a_json_type = void;

				using value_type_t = typename daw::conditional_t<
				  std::is_same_v<use_default, JsonValueType>,
				  json_details::ident_trait<json_details::mapped_type_t, Container>,
				  daw::traits::identity<JsonValueType>>::type;

				using key_type_t = typename daw::conditional_t<
				  std::is_same_v<use_default, JsonKeyType>,
				  json_details::ident_trait<json_details::key_type_t, Container>,
				  daw::traits::identity<JsonKeyType>>::type;

				using constructor_t =
				  daw::conditional_t<std::is_same_v<use_default, Constructor>,
				                     default_constructor<Container>, Constructor>;

				static_assert(
				  daw::is_callable_v<constructor_t, Container>,
				  "Constructor must support copy and/or move construction" );
				using parse_to_t = std::invoke_result_t<constructor_t, Container>;

				using json_key_t = json_details::copy_name_when_noname<
				  json_details::json_deduced_type<key_type_t>, default_key_name>;

				static_assert(
				  not is_missing_data_contract_or_unknown_type_v<json_key_t>,
				  "Unknown JsonKeyType type." );
				static_assert( json_details::has_name_v<json_key_t>,
				               "Must supply a valid key member name" );
				using json_value_t = json_details::copy_name_when_noname<
				  json_details::json_deduced_type<value_type_t>, default_value_name>;

				using json_class_t =
				  json_class<tuple_json_mapping<json_key_t, json_value_t>>;

				static_assert(
				  not is_missing_data_contract_or_unknown_type_v<json_value_t>,
				  "Unknown JsonValueType type." );
				static_assert( json_details::has_name_v<json_value_t>,
				               "Must supply a valid value member name" );
				static_assert( json_key_t::name != json_value_t::name,
				               "Key and Value member names cannot be the same" );
				static constexpr auto expected_type = JsonParseTypes::KeyValueArray;
				static constexpr auto underlying_json_type = JsonBaseParseTypes::Array;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_key_value_array<NewName, Container, JsonValueType,
				                                  JsonKeyType, Constructor>;
			};
		} // namespace json_base

		/// @brief Map a KV type json array [ {"key": ValueOfKeyType, "value":
		/// ValueOfValueType},... ] to a c++ class. needs to be constructable with a
		/// pointer, size
		///  @tparam Name name of JSON member to link to
		///  @tparam Container type to put values in
		///  @tparam JsonValueType Json type of value in kv pair( e.g. json_number,
		///  json_string, ... ).  If specific json member type isn't specified, the
		/// member name defaults to "value"
		///  @tparam JsonKeyType type of key in kv pair.  If specific json member
		/// type isn't specified, the key name defaults to "key"
		///  @tparam Constructor A callable used to make Container, default will use
		/// the Containers constructor.  Both normal and aggregate are supported
		///
		template<JSONNAMETYPE Name, typename Container, typename JsonValueType,
		         typename JsonKeyType, typename Constructor>
		struct json_key_value_array
		  : json_base::json_key_value_array<Container, JsonValueType, JsonKeyType,
		                                    Constructor> {

			static constexpr daw::string_view name = Name;

			using without_name =
			  json_base::json_key_value_array<Container, JsonValueType, JsonKeyType,
			                                  Constructor>;
		};

		template<typename Container, typename JsonValueType = use_default,
		         typename JsonKeyType = use_default,
		         typename Constructor = use_default>
		using json_key_value_array_no_name =
		  json_base::json_key_value_array<Container, JsonValueType, JsonKeyType,
		                                  Constructor>;

		template<typename WrappedContainer, typename JsonValueType = use_default,
		         typename JsonKeyType = use_default,
		         typename Constructor = use_default>
		using json_key_value_array_null_no_name =
		  json_base::json_nullable<WrappedContainer,
		                           json_base::json_key_value_array<
		                             json_details::unwrapped_t<WrappedContainer>,
		                             JsonValueType, JsonKeyType>,
		                           JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename Tuple, typename JsonTupleTypesList,
			         typename Constructor>
			struct json_tuple {
				using i_am_a_json_type = void;

				using wrapped_type = Tuple;

				static constexpr bool force_aggregate_construction = false;

				using sub_member_list = typename daw::conditional_t<
				  std::is_same_v<JsonTupleTypesList, use_default>,
				  json_details::identity_parts<json_details::tuple_types_list, Tuple>,
				  json_details::identity_parts<json_details::tuple_types_list,
				                               JsonTupleTypesList>>::type::types;

				using constructor_t =
				  json_details::json_class_constructor_t<Tuple, Constructor>;

				static_assert(
				  daw::is_callable_v<constructor_t, Tuple>,
				  "Constructor must support copy and/or move construction" );
				using parse_to_t = std::invoke_result_t<constructor_t, Tuple>;

				static constexpr auto expected_type = JsonParseTypes::Tuple;
				static constexpr auto underlying_json_type = JsonBaseParseTypes::Array;

				template<JSONNAMETYPE NewName>
				using with_name =
				  daw::json::json_tuple<NewName, Tuple, JsonTupleTypesList,
				                        Constructor>;
			};
		} // namespace json_base

		template<JSONNAMETYPE Name, typename Tuple, typename JsonTupleTypesList,
		         typename Constructor>
		struct json_tuple
		  : json_base::json_tuple<Tuple, JsonTupleTypesList, Constructor> {
			static constexpr daw::string_view name = Name;

			using without_name =
			  json_base::json_tuple<Tuple, JsonTupleTypesList, Constructor>;
		};

		/// @brief Map an unnamed tuple-like value to a JSON heterogeneous array
		/// @tparam Tuple Tuple-like C++ type to parse to
		/// @tparam JsonTupleTypesList Explicit element mappings, or use_default to
		/// deduce them from Tuple
		/// @tparam Constructor Callable used to construct Tuple
		template<typename Tuple, typename JsonTupleTypesList = use_default,
		         typename Constructor = use_default>
		using json_tuple_no_name =
		  json_base::json_tuple<Tuple, JsonTupleTypesList, Constructor>;

		/// @brief Map an unnamed nullable tuple-like value
		/// @tparam WrappedTuple Nullable tuple-like C++ type to parse to
		/// @tparam JsonTupleTypesList Explicit element mappings, or use_default to
		/// deduce them from WrappedTuple
		/// @tparam Constructor Callable used to construct WrappedTuple
		template<typename WrappedTuple, typename JsonTupleTypesList = use_default,
		         typename Constructor = use_default>
		using json_tuple_null_no_name = json_base::json_nullable<
		  WrappedTuple,
		  json_base::json_tuple<json_details::unwrapped_t<WrappedTuple>,
		                        JsonTupleTypesList>,
		  JsonNullable::NullVisible, Constructor>;

		namespace json_base {
			template<typename Variant, typename TagMember, typename Switcher,
			         typename JsonElements = use_default,
			         typename Constructor = use_default>
			struct json_intrusive_variant {
				using i_am_a_json_type = void;
				using i_am_a_json_tagged_variant = void;

				using json_elements = typename daw::conditional_t<
				  std::is_same_v<JsonElements, use_default>,
				  json_details::variant_alternatives_list<Variant>,
				  daw::traits::identity<JsonElements>>::type;

				static_assert(
				  json_details::is_variant_type_list_v<json_elements>,
				  "Expected a json_variant_type_list or could not deduce alternatives "
				  "from Variant" );

				using tag_submember = typename daw::conditional_t<
				  json_details::is_an_ordered_member_v<TagMember>,
				  daw::traits::identity<TagMember>,
				  daw::traits::identity<json_details::json_deduced_type<TagMember>>>::
				  type;

				static_assert( json_details::is_a_json_type_v<tag_submember>,
				               "The TagMember type must have a name and be a "
				               "member of the same object as this" );

				static_assert(
				  daw::is_callable_v<Switcher,
				                     json_details::json_result_t<tag_submember>>,
				  "There is a mismatch between the Switcher and the TagMember's parsed "
				  "result" );

				using switcher = Switcher;

				using tag_submember_class_wrapper = daw::conditional_t<
				  json_details::is_an_ordered_member_v<tag_submember>,
				  json_tuple<std::tuple<json_details::json_result_t<tag_submember>>,
				             json_tuple_types_list<tag_submember>>,
				  json_details::json_deduced_type<tuple_json_mapping<tag_submember>>>;

				using constructor_t =
				  json_details::json_class_constructor_t<Variant, Constructor>;

				using parse_to_t = Variant;

				static constexpr auto expected_type = JsonParseTypes::VariantIntrusive;
				static constexpr auto underlying_json_type = JsonBaseParseTypes::None;

				using json_container_type = daw::conditional_t<
				  (json_details::is_an_ordered_member_v<
				     json_details::json_deduced_type<tag_submember>> or
				   json_details::is_no_name_v<
				     json_details::json_deduced_type<tag_submember>>),
				  json_tuple<std::tuple<json_details::json_result_t<
				               json_details::json_deduced_type<tag_submember>>>,
				             json_tuple_types_list<tag_submember>>,
				  tuple_json_mapping<tag_submember>>;

				template<JSONNAMETYPE NewName>
				using with_name = daw::json::json_intrusive_variant<
				  NewName, Variant, TagMember, Switcher, JsonElements, Constructor>;
			};
		} // namespace json_base
		/***
		 * Link to a variant like data type that is discriminated via
		 * another member.
		 * @tparam Name name of JSON member to link to
		 * @tparam T type of value to construct
		 * @tparam TagMember JSON element to pass to Switcher. Does not have to be
		 * declared in member list
		 * @tparam Switcher A callable that returns an index into JsonElements when
		 * passed the TagMember object in parent member list
		 * @tparam JsonElements a json_tagged_variant_type_list, defaults to type
		 * elements of T when T is a std::variant and they are all auto mappable
		 * @tparam Constructor A callable used to construct T.  The
		 * default supports normal and aggregate construction
		 */
		template<JSONNAMETYPE Name, typename T, typename TagMember,
		         typename Switcher, typename JsonElements, typename Constructor>
		struct json_intrusive_variant
		  : json_base::json_intrusive_variant<T, TagMember, Switcher, JsonElements,
		                                      Constructor> {

			static constexpr daw::string_view name = Name;

			using without_name =
			  json_base::json_intrusive_variant<T, TagMember, Switcher, JsonElements,
			                                    Constructor>;
		};

		template<typename T, typename TagMember, typename Switcher,
		         typename JsonElements = use_default,
		         typename Constructor = use_default>
		using json_intrusive_variant_no_name =
		  json_base::json_intrusive_variant<T, TagMember, Switcher, JsonElements,
		                                    Constructor>;

		template<typename T, typename TagMember, typename Switcher,
		         typename JsonElements = use_default,
		         typename Constructor = use_default>
		using json_intrusive_variant_null_no_name = json_base::json_nullable<
		  T,
		  json_base::json_intrusive_variant<json_details::unwrapped_t<T>, TagMember,
		                                    Switcher, JsonElements>,
		  JsonNullable::NullVisible, Constructor>;

		/***
		 * A name/value pair of string_view/json_value.  This is used for iterating
		 * class members in a json_value
		 */
		using json_pair = basic_json_pair<>;

		/***
		 * json_raw allows for raw JSON access to the member data. It requires a
		 * type that is constructable from (char const *, std::size_t) arguments and
		 * for serialization requires that it can be passed to std::begin/std::end
		 * and the iterator returned has a value_type of char
		 * @tparam Name json member name
		 * @tparam T type to hold raw JSON data, defaults to json_value
		 * @tparam Constructor A callable used to construct T.
		 * have a null value
		 */
		template<JSONNAMETYPE Name, typename T = json_value,
		         typename Constructor = use_default>
		struct json_raw;

		namespace json_base {
			/***
			 * json_raw allows for raw JSON access to the member data. It requires a
			 * type that is constructable from (char const *, std::size_t) arguments
			 * and for serialization requires that it can be passed to
			 * std::begin/std::end and the iterator returned has a value_type of char.
			 * Any whitespace surrounding the value may not be preserved.  The default
			 * T json_value allows for delaying the parsing of this member until later
			 * @tparam T type to hold raw JSON data, defaults to json_value
			 * @tparam Constructor A callable used to construct T.
			 */
			template<typename T, typename Constructor>
			struct json_raw {
				using i_am_a_json_type = void;

				using wrapped_type = json_value;
				using constructor_t =
				  json_details::json_class_constructor_t<T, Constructor>;

				static_assert(
				  daw::is_callable_v<constructor_t, char const *, std::size_t>,
				  "Constructor must be constructible from char const *, std::size_t" );
				using parse_to_t =
				  std::invoke_result_t<constructor_t, char const *, std::size_t>;

				static constexpr auto expected_type = JsonParseTypes::Unknown;
				static constexpr auto base_expected_type = JsonParseTypes::Unknown;
				static constexpr auto underlying_json_type = JsonBaseParseTypes::None;
				static constexpr options::EightBitModes eight_bit_mode =
				  options::EightBitModes::AllowFull;

				template<JSONNAMETYPE NewName>
				using with_name = daw::json::json_raw<NewName, T, Constructor>;
			};
		} // namespace json_base

		/***
		 * json_raw allows for raw JSON access to the member data. It requires a
		 * type that is constructable from (char const *, std::size_t) arguments and
		 * for serialization requires that it can be passed to std::begin/std::end
		 * and the iterator returned has a value_type of char. Any whitespace
		 * surrounding the value may not be preserved.  The default T json_value
		 * allows for delaying the parsing of this member until later
		 * @tparam Name json member name
		 * @tparam T type to hold raw JSON data, defaults to json_value
		 * @tparam Constructor A callable used to construct T.
		 */
		template<JSONNAMETYPE Name, typename T, typename Constructor>
		struct json_raw : json_base::json_raw<T, Constructor> {
			static constexpr daw::string_view name = Name;

			using without_name = json_base::json_raw<T, Constructor>;
		};

		template<JSONNAMETYPE Name, typename T = json_value,
		         typename Constructor = use_default, auto...>
		using json_delayed
		  [[deprecated( "Was renamed to json_raw, will be removed in v4" )]] =
		    json_raw<Name, T, Constructor>;

		/***
		 * json_raw_null allows for raw JSON access to the nullable member data.
		 * It requires a type that is constructable from (char const *,
		 * std::size_t) arguments and for serialization requires that it can be
		 * passed to std::begin/std::end and the iterator returned has a
		 * value_type of char. Any whitespace
		 * surrounding the value may not be preserved.  The default T json_value
		 * allows for delaying the parsing of this member until later
		 * @tparam Name json member name
		 * @tparam T type to hold raw JSON data, defaults to json_value
		 * @tparam Constructor A callable used to construct T.
		 */
		template<JSONNAMETYPE Name, typename T = std::optional<json_value>,
		         JsonNullable NullableType = JsonNullable::Nullable,
		         typename Constructor = use_default>
		using json_raw_null =
		  json_nullable<Name, T, json_base::json_raw<json_details::unwrapped_t<T>>,
		                NullableType, Constructor>;

		template<JSONNAMETYPE Name, typename T = std::optional<json_value>,
		         JsonNullable NullableType = JsonNullable::Nullable,
		         typename Constructor = use_default>
		using json_delayed_null
		  [[deprecated( "Was renamed to json_raw_null, will be removed in v4" )]] =
		    json_raw_null<Name, T, NullableType, Constructor>;

		/***
		 * json_raw allows for raw JSON access to the member data. It requires a
		 * type that is constructable from (char const *, std::size_t) arguments and
		 * for serialization requires that it can be passed to std::begin/std::end
		 * and the iterator returned has a value_type of char. Any whitespace
		 * surrounding the value may not be preserved.  The default T json_value
		 * allows for delaying the parsing of this member until later
		 * @tparam T type to hold raw JSON data, defaults to json_value
		 * @tparam Constructor A callable used to construct T.
		 */
		template<typename T = json_value, typename Constructor = use_default>
		using json_raw_no_name = json_base::json_raw<T, Constructor>;

		/***
		 * json_raw_null allows for raw JSON access to the nullable member data.
		 * It requires a type that is constructable from (char const *,
		 * std::size_t) arguments and for serialization requires that it can be
		 * passed to std::begin/std::end and the iterator returned has a
		 * value_type of char. Any whitespace
		 * surrounding the value may not be preserved.  The default T json_value
		 * allows for delaying the parsing of this member until later
		 * @tparam T type to hold raw JSON data, defaults to json_value
		 * @tparam Constructor A callable used to construct T.
		 */
		template<typename T = std::optional<json_value>,
		         typename Constructor = use_default>
		using json_raw_null_no_name = json_base::json_nullable<
		  T, json_base::json_raw<json_details::unwrapped_t<T>>,
		  JsonNullable::NullVisible, Constructor>;

		template<json_options_t PolicyFlags, typename Allocator>
		struct json_data_contract<basic_json_value<PolicyFlags, Allocator>> {
			using type = json_type_alias<
			  json_base::json_raw<basic_json_value<PolicyFlags, Allocator>>>;
		};
	} // namespace DAW_JSON_VER
} // namespace daw::json

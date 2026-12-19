// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "impl/version.h"

#include "daw/json/daw_from_json_fwd.h"
#include "daw/json/impl/daw_json_parse_policy.h"
#include "daw/json/impl/daw_json_value.h"

#include <daw/daw_cpp20_concept.h>
#include <daw/daw_move.h>
#include <daw/daw_string_view.h>
#include <daw/daw_utility.h>

#include <cstddef>
#include <daw/stdinc/declval.h>
#include <daw/stdinc/move_fwd_exch.h>
#include <optional>
#include <utility>
#include <vector>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		enum json_parse_handler_result {
			/// Continue parsing with next element/member
			Continue,
			/// Skip the rest of this class or array
			SkipClassArray,
			/// We are completed and do not wish to see any more
			Complete
		};

		namespace json_details {
			struct handler_result_holder {
				json_parse_handler_result value = json_parse_handler_result::Continue;

				handler_result_holder( ) = default;

				constexpr handler_result_holder( bool b )
				  : value( b ? Continue : Complete ) {}

				constexpr handler_result_holder( json_parse_handler_result r )
				  : value( r ) {}

				constexpr explicit operator bool( ) const {
					return value == json_parse_handler_result::Continue;
				}
			};

			namespace hnd_checks {
				// On Next Value
				DAW_JSON_MAKE_REQ_TRAIT2(
				  has_on_value_handler_impl,
				  std::declval<T>( ).handle_on_value( std::declval<U>( ) ) );

				template<typename Handler, json_options_t P, typename A>
				DAW_CPP20_CONCEPT has_on_value_handler_v =
				  has_on_value_handler_impl<Handler, basic_json_pair<P, A>>;

				// On Array Start
				DAW_JSON_MAKE_REQ_TRAIT2(
				  has_on_array_start_handler_impl,
				  std::declval<T>( ).handle_on_array_start( std::declval<U>( ) ) );

				template<typename Handler, json_options_t P, typename A>
				DAW_CPP20_CONCEPT has_on_array_start_handler_v =
				  has_on_array_start_handler_impl<Handler, basic_json_value<P, A>>;

				// On Array End
				DAW_JSON_MAKE_REQ_TRAIT( has_on_array_end_handler_v,
				                         std::declval<T>( ).handle_on_array_end( ) );

				// On Class Start
				DAW_JSON_MAKE_REQ_TRAIT2(
				  has_on_class_start_handler_impl,
				  std::declval<T>( ).handle_on_class_start( std::declval<U>( ) ) );

				template<typename Handler, json_options_t P, typename A>
				DAW_CPP20_CONCEPT has_on_class_start_handler_v =
				  has_on_class_start_handler_impl<Handler, basic_json_value<P, A>>;

				// On Class End
				DAW_JSON_MAKE_REQ_TRAIT( has_on_class_end_handler_v,
				                         std::declval<T>( ).handle_on_class_end( ) );

				// On Number
				DAW_JSON_MAKE_REQ_TRAIT2(
				  has_on_number_handler_jv_impl,
				  std::declval<T>( ).handle_on_number( std::declval<U>( ) ) );

				template<typename Handler, json_options_t P, typename A>
				DAW_CPP20_CONCEPT has_on_number_handler_jv_v =
				  has_on_number_handler_jv_impl<Handler, basic_json_value<P, A>>;

				DAW_JSON_MAKE_REQ_TRAIT( has_on_number_handler_dbl_v,
				                         std::declval<T>( ).handle_on_number( 0.0 ) );

				// On Bool // T = Handler, U = JValue
				DAW_JSON_MAKE_REQ_TRAIT2(
				  has_on_bool_handler_jv_impl,
				  std::declval<T>( ).handle_on_bool( std::declval<U>( ) ) );

				template<typename Handler, json_options_t P, typename A>
				DAW_CPP20_CONCEPT has_on_bool_handler_jv_v =
				  has_on_bool_handler_jv_impl<Handler, basic_json_value<P, A>>;

				DAW_JSON_MAKE_REQ_TRAIT( has_on_bool_handler_bl_v,
				                         std::declval<T>( ).handle_on_bool( true ) );

				// On String // T = Handler, U = JValue
				DAW_JSON_MAKE_REQ_TRAIT2(
				  has_on_string_handler_impl,
				  std::declval<T>( ).handle_on_string( std::declval<U>( ) ) );

				template<typename Handler, json_options_t P, typename A>
				DAW_CPP20_CONCEPT has_on_string_handler_jv_v =
				  has_on_string_handler_impl<Handler, basic_json_value<P, A>>;

				DAW_JSON_MAKE_REQ_TRAIT(
				  has_on_string_handler_str_v,
				  std::declval<T>( ).handle_on_string( std::declval<std::string>( ) ) );

				// On Null, T = Handler, U = JValue
				DAW_JSON_MAKE_REQ_TRAIT2(
				  has_on_null_handler_impl,
				  std::declval<T>( ).handle_on_null( std::declval<U>( ) ) );

				template<typename Handler, json_options_t P, typename A>
				DAW_CPP20_CONCEPT has_on_null_handler_jv_v =
				  has_on_null_handler_impl<Handler, basic_json_value<P, A>>;

				DAW_JSON_MAKE_REQ_TRAIT( has_on_null_handler_v,
				                         std::declval<T>( ).handle_on_null( ) );

				// On Error
				DAW_JSON_MAKE_REQ_TRAIT2(
				  has_on_error_handler_impl,
				  std::declval<T>( ).handle_on_error( std::declval<U>( ) ) );

				template<typename Handler, json_options_t P, typename A>
				DAW_CPP20_CONCEPT has_on_error_handler_v =
				  has_on_error_handler_impl<Handler, basic_json_value<P, A>>;
			} // namespace hnd_checks

			template<typename T>
			constexpr daw::remove_cvref_t<T> as_copy( T &&value ) {
				return value;
			}

			template<typename Handler, json_options_t P, typename A>
			constexpr handler_result_holder
			handle_on_value( Handler &&handler, basic_json_pair<P, A> p ) {
				if constexpr( hnd_checks::has_on_value_handler_v<Handler, P, A> ) {
					return handler.handle_on_value( std::move( p ) );
				} else {
					(void)p;
					return handler_result_holder{ };
				}
			}

			template<typename Handler, json_options_t P, typename A>
			constexpr handler_result_holder
			handle_on_array_start( Handler &&handler, basic_json_value<P, A> jv ) {
				if constexpr( hnd_checks::
				                has_on_array_start_handler_v<Handler, P, A> ) {
					return handler.handle_on_array_start( std::move( jv ) );
				} else {
					(void)jv;
					return handler_result_holder{ };
				}
			}

			template<typename Handler>
			constexpr handler_result_holder handle_on_array_end( Handler &&handler ) {
				if constexpr( hnd_checks::has_on_array_end_handler_v<Handler> ) {
					return handler.handle_on_array_end( );
				} else {
					return handler_result_holder{ };
				}
			}

			template<typename Handler, json_options_t P, typename A>
			constexpr handler_result_holder
			handle_on_class_start( Handler &&handler, basic_json_value<P, A> jv ) {
				if constexpr( hnd_checks::
				                has_on_class_start_handler_v<Handler, P, A> ) {
					return handler.handle_on_class_start( std::move( jv ) );
				} else {
					(void)jv;
					return handler_result_holder{ };
				}
			}

			template<typename Handler>
			constexpr handler_result_holder handle_on_class_end( Handler &&handler ) {
				if constexpr( hnd_checks::has_on_class_end_handler_v<Handler> ) {
					return handler.handle_on_class_end( );
				} else {
					return handler_result_holder{ };
				}
			}

			template<typename Handler, json_options_t P, typename A>
			constexpr handler_result_holder
			handle_on_number( Handler &&handler, basic_json_value<P, A> &jv ) {
				if constexpr( hnd_checks::has_on_number_handler_jv_v<Handler, P, A> ) {
					return handler.handle_on_number( as_copy( jv ) );
				} else if constexpr( hnd_checks::has_on_number_handler_dbl_v<
				                       Handler> ) {
					return handler.handle_on_number( from_json<double>( jv ) );
				} else {
					(void)jv;
					return handler_result_holder{ };
				}
			}

			template<typename Handler, json_options_t P, typename A>
			constexpr handler_result_holder
			handle_on_bool( Handler &&handler, basic_json_value<P, A> jv ) {
				if constexpr( hnd_checks::has_on_bool_handler_jv_v<Handler, P, A> ) {
					return handler.handle_on_bool( as_copy( jv ) );
				} else if constexpr( hnd_checks::has_on_bool_handler_bl_v<Handler> ) {
					return handler.handle_on_bool( from_json<bool>( jv ) );
				} else {
					(void)jv;
					return handler_result_holder{ };
				}
			}

			template<typename Handler, json_options_t P, typename A>
			constexpr handler_result_holder
			handle_on_string( Handler &&handler, basic_json_value<P, A> &jv ) {
				if constexpr( hnd_checks::has_on_string_handler_jv_v<Handler, P, A> ) {
					return handler.handle_on_string( as_copy( jv ) );
				} else if constexpr( hnd_checks::has_on_string_handler_str_v<
				                       Handler> ) {
					return handler.handle_on_string( jv.get_string( ) );
				} else {
					(void)jv;
					return handler_result_holder{ };
				}
			}

			template<typename Handler, json_options_t P, typename A>
			constexpr handler_result_holder
			handle_on_null( Handler &&handler, basic_json_value<P, A> &jv ) {
				if constexpr( hnd_checks::has_on_null_handler_jv_v<Handler, P, A> ) {
					return handler.handle_on_null( as_copy( jv ) );
				} else if constexpr( hnd_checks::has_on_null_handler_v<Handler> ) {
					return handler.handle_on_null( );
				} else {
					return handler_result_holder{ };
				}
			}

			template<typename Handler, json_options_t P, typename A>
			constexpr handler_result_holder
			handle_on_error( Handler &&handler, basic_json_value<P, A> jv ) {
				if constexpr( hnd_checks::has_on_error_handler_v<Handler, P, A> ) {
					return handler.handle_on_error( std::move( jv ) );
				} else {
					(void)jv;
					return handler_result_holder{ };
				}
			}

		} // namespace json_details

		enum class StackParseStateType { Class, Array };

		template<json_options_t P, typename A>
		struct JsonEventParserStackValue {
			using iterator = basic_json_value_iterator<P, A>;
			StackParseStateType type;
			std::pair<iterator, iterator> value;
		};

		template<typename StackValue, typename StackType = std::vector<StackValue>>
		class DefaultJsonEventParserStackPolicy {
			using stack_t = StackType;
			stack_t m_stack{ };

		public:
			using value_type = StackValue;
			using reference = StackValue &;
			using size_type = std::size_t;
			using difference_type = std::ptrdiff_t;

			DefaultJsonEventParserStackPolicy( ) = default;

			CPP20CONSTEXPR void push_back( value_type &&v ) {
				m_stack.push_back( std::move( v ) );
			}

			[[nodiscard]] CPP20CONSTEXPR reference back( ) {
				return m_stack.back( );
			}

			CPP20CONSTEXPR void clear( ) {
				m_stack.clear( );
			}

			CPP20CONSTEXPR void pop_back( ) {
				m_stack.pop_back( );
			}

			[[nodiscard]] CPP20CONSTEXPR bool empty( ) const {
				return m_stack.empty( );
			}
		};

		template<typename StackContainerPolicy = use_default,
		         std::size_t MaxDepth = daw::max_value<std::size_t>,
		         json_options_t P, typename A, typename Handler,
		         auto... ParseFlags>
		constexpr void json_event_parser( basic_json_value<P, A> bjv,
		                                  Handler &&handler,
		                                  options::parse_flags_t<ParseFlags...> ) {

			using ParseState =
			  TryDefaultParsePolicy<typename BasicParsePolicy<P, A>::
			                          template SetPolicyOptions<ParseFlags...>>;

			using value_iterator =
			  basic_json_value_iterator<ParseState::policy_flags( ), A>;
			using json_value_t = typename value_iterator::json_pair;
			using stack_value_t =
			  JsonEventParserStackValue<ParseState::policy_flags( ), A>;
			auto jvalue = basic_json_value( bjv );

			auto parent_stack = [] DAW_CPP23_STATIC_CALL_OP {
				if constexpr( std::is_same_v<StackContainerPolicy, use_default> ) {
					return DefaultJsonEventParserStackPolicy<stack_value_t>{ };
				} else {
					return StackContainerPolicy{ };
				}
			}( );
			long long class_depth = 0;
			long long array_depth = 0;

			// Complete means the caller deliberately stopped early, possibly from
			// inside a nested array/class; the class_depth/array_depth invariant
			// checked below no longer applies in that case.
			bool user_completed = false;
			auto const complete_now = [&]( ) {
				parent_stack.clear( );
				user_completed = true;
			};

			// Skip remaining elements/members of the current class/array without
			// firing further value events, by walking (not jumping to end( ), which
			// is a sentinel with no real position) until the raw cursor lands on
			// the container's closing bracket. This is what lets the subsequent
			// "container exhausted" check and the matching end event fire
			// correctly, same as reaching the end normally would.
			auto const move_to_last = [&]( ) {
				// The root value has no class/array around it, so there is nothing
				// left to skip
				if( parent_stack.empty( ) ) {
					return;
				}
				auto &top = parent_stack.back( );
				while( top.value.first ) {
					++top.value.first;
				}
			};

			auto const process_value = [&]( json_value_t p ) {
				{
					auto result = json_details::handle_on_value( handler, p );
					switch( result.value ) {
					case json_parse_handler_result::Complete:
						complete_now( );
						return;
					case json_parse_handler_result::SkipClassArray:
						move_to_last( );
						return;
					case json_parse_handler_result::Continue:
						break;
					}
				}

				auto &jv = p.value;
				switch( jv.type( ) ) {
				case JsonBaseParseTypes::Array: {
					++array_depth;
					auto result = json_details::handle_on_array_start( handler, jv );
					if( result.value == json_parse_handler_result::Complete ) {
						complete_now( );
						return;
					}
					daw_json_ensure(
					  static_cast<std::size_t>( class_depth + array_depth ) <=
					    MaxDepth,
					  ErrorReason::MaxDepthExceeded );
					parent_stack.push_back(
					  { StackParseStateType::Array,
					    std::pair<value_iterator, value_iterator>( jv.begin( ), jv.end( ) ) } );
					if( result.value == json_parse_handler_result::SkipClassArray ) {
						// Skip only the array that just opened, its end event still fires
						move_to_last( );
					}
				} break;
				case JsonBaseParseTypes::Class: {
					++class_depth;
					auto result = json_details::handle_on_class_start( handler, jv );
					if( result.value == json_parse_handler_result::Complete ) {
						complete_now( );
						return;
					}
					daw_json_ensure(
					  static_cast<std::size_t>( class_depth + array_depth ) <=
					    MaxDepth,
					  ErrorReason::MaxDepthExceeded );
					parent_stack.push_back(
					  { StackParseStateType::Class,
					    std::pair<value_iterator, value_iterator>( jv.begin( ), jv.end( ) ) } );
					if( result.value == json_parse_handler_result::SkipClassArray ) {
						// Skip only the class that just opened, its end event still fires
						move_to_last( );
					}
				} break;
				case JsonBaseParseTypes::Number: {
					auto result = json_details::handle_on_number( handler, jv );
					switch( result.value ) {
					case json_parse_handler_result::Complete:
						complete_now( );
						return;
					case json_parse_handler_result::SkipClassArray:
						move_to_last( );
						return;
					case json_parse_handler_result::Continue:
						break;
					}
				} break;
				case JsonBaseParseTypes::Bool: {
					auto result = json_details::handle_on_bool( handler, jv );
					switch( result.value ) {
					case json_parse_handler_result::Complete:
						complete_now( );
						return;
					case json_parse_handler_result::SkipClassArray:
						move_to_last( );
						return;
					case json_parse_handler_result::Continue:
						break;
					}
				} break;
				case JsonBaseParseTypes::String: {
					auto result = json_details::handle_on_string( handler, jv );
					switch( result.value ) {
					case json_parse_handler_result::Complete:
						complete_now( );
						return;
					case json_parse_handler_result::SkipClassArray:
						move_to_last( );
						return;
					case json_parse_handler_result::Continue:
						break;
					}
				} break;
				case JsonBaseParseTypes::Null: {
					auto result = json_details::handle_on_null( handler, jv );
					switch( result.value ) {
					case json_parse_handler_result::Complete:
						complete_now( );
						return;
					case json_parse_handler_result::SkipClassArray:
						move_to_last( );
						return;
					case json_parse_handler_result::Continue:
						break;
					}
				} break;
				case JsonBaseParseTypes::None:
				default: {
					auto result = json_details::handle_on_error( handler, jv );
					switch( result.value ) {
					case json_parse_handler_result::Complete:
						complete_now( );
						return;
					case json_parse_handler_result::SkipClassArray:
						move_to_last( );
						return;
					case json_parse_handler_result::Continue:
						break;
					}
				} break;
				}
			};

			// Move the parent's iterator past a child class/array that has just
			// been walked, whose closing bracket is at child_end.  Skipping the
			// child again with operator++ would read it twice, and would find an
			// error in it before any of its events fired
			auto const move_parent_past_child = [&]( value_iterator const &child_end ) {
				if( parent_stack.empty( ) ) {
					return;
				}
				auto &parent = parent_stack.back( ).value.first;
				auto state = parent.get_raw_state( );
				state.first = child_end.get_raw_state( ).first + 1;
				state.move_next_member_or_end_after_value( );
				parent = value_iterator( state );
			};

			// Values are processed in document order before the parent moves past
			// them, so events fire, and errors are found, where they are in the
			// document
			auto const process_range = [&]( stack_value_t v ) {
				if( v.value.first != v.value.second ) {
					auto jv = *v.value.first;
					// From the first character, type( ) can report an error before the
					// value's events fire
					auto const &raw = jv.value.get_raw_state( );
					bool const is_class_or_array =
					  raw.has_more( ) and ( raw.front( ) == '{' or raw.front( ) == '[' );
					parent_stack.push_back( std::move( v ) );
					process_value( std::move( jv ) );
					if( user_completed ) {
						return;
					}
					if( not is_class_or_array ) {
						// A class or array moves its parent past itself when it ends.
						// If the value was skipped the parent is already at its end
						++parent_stack.back( ).value.first;
					}
				} else {
					switch( v.type ) {
					case StackParseStateType::Class: {
						daw_json_assert_weak(
						  ( class_depth > 0 ) &
						    ( v.value.first.get_raw_state( ).has_more( ) and
						      v.value.first.get_raw_state( ).front( ) == '}' ),
						  ErrorReason::InvalidEndOfValue );
						--class_depth;
						auto result = json_details::handle_on_class_end( handler );
						switch( result.value ) {
						case json_parse_handler_result::Complete:
							complete_now( );
							return;
						case json_parse_handler_result::SkipClassArray:
						case json_parse_handler_result::Continue:
							break;
						}
						move_parent_past_child( v.value.first );
					} break;
					case StackParseStateType::Array: {
						daw_json_assert_weak(
						  ( array_depth > 0 ) &
						    ( v.value.first.get_raw_state( ).has_more( ) and
						      v.value.first.get_raw_state( ).front( ) == ']' ),
						  ErrorReason::InvalidEndOfValue );
						--array_depth;
						auto result = json_details::handle_on_array_end( handler );
						switch( result.value ) {
						case json_parse_handler_result::Complete:
							complete_now( );
							return;
						case json_parse_handler_result::SkipClassArray:
						case json_parse_handler_result::Continue:
							break;
						}
						move_parent_past_child( v.value.first );
					} break;
					}
				}
			};

			process_value( json_value_t{ std::nullopt, std::move( jvalue ) } );

			while( not parent_stack.empty( ) ) {
				auto v = std::move( parent_stack.back( ) );
				parent_stack.pop_back( );
				process_range( v );
			}
			daw_json_ensure( user_completed or
			                   ( class_depth == 0 and array_depth == 0 ),
			                 ErrorReason::InvalidEndOfValue );
		}

		template<typename StackContainerPolicy = use_default,
		         std::size_t MaxDepth = daw::max_value<std::size_t>,
		         json_options_t P, typename A, typename Handler>
		DAW_ATTRIB_INLINE constexpr void
		json_event_parser( basic_json_value<P, A> bjv, Handler &&handler ) {
			json_event_parser<StackContainerPolicy, MaxDepth>(
			  std::move( bjv ), DAW_FWD( handler ), options::parse_flags<> );
		}

		template<typename StackContainerPolicy = use_default,
		         std::size_t MaxDepth = daw::max_value<std::size_t>,
		         typename Handler, auto... ParseFlags>
		DAW_ATTRIB_INLINE void
		json_event_parser( daw::string_view json_document, Handler &&handler,
		                   options::parse_flags_t<ParseFlags...> pflags ) {

			return json_event_parser<StackContainerPolicy, MaxDepth>(
			  basic_json_value( json_document ), DAW_FWD( handler ), pflags );
		}

		template<typename StackContainerPolicy = use_default,
		         std::size_t MaxDepth = daw::max_value<std::size_t>,
		         typename Handler>
		DAW_ATTRIB_INLINE void json_event_parser( daw::string_view json_document,
		                                          Handler &&handler ) {

			return json_event_parser<StackContainerPolicy, MaxDepth>(
			  basic_json_value( json_document ),
			  DAW_FWD( handler ),
			  options::parse_flags<> );
		}

	} // namespace DAW_JSON_VER
} // namespace daw::json

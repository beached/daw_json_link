// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include "daw/json/impl/daw_json_link_types_fwd.h"
#include "daw/json/impl/daw_json_parse_class.h"
#include "daw/json/impl/daw_json_value.h"

#include <daw/daw_cxmath.h>
#include <daw/daw_move.h>
#include <daw/daw_scope_guard.h>
#include <daw/daw_traits.h>
#include <daw/daw_utility.h>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		/// @brief Iterator for iterating over JSON array's
		/// @tparam JsonElement type under underlying element in array. If
		/// heterogeneous, a basic_json_value_iterator may be more appropriate
		template<typename JsonElement = json_value, auto... PolicyFlags>
		class json_lines_iterator {
			using ParseState = TryDefaultParsePolicy<BasicParsePolicy<
			  options::details::make_parse_flags<PolicyFlags...>( ).value>>;

		public:
			using element_type = json_details::json_deduced_type<JsonElement>;
			static_assert( not std::is_same_v<element_type, void>,
			               "Unknown JsonElement type." );
			using value_type = json_details::json_result_t<element_type>;
			using reference = value_type;
			using pointer = json_details::arrow_proxy<value_type>;
			using difference_type = std::ptrdiff_t;
			// Can do forward iteration and be stored
			using iterator_category = std::input_iterator_tag;

		private:
			ParseState m_state = ParseState( );
			/***
			 * This lets us fastpath and just skip n characters as we have already
			 * parsed them
			 */
			mutable char const *m_can_skip = nullptr;

		public:
			explicit json_lines_iterator( ) = default;

			explicit constexpr json_lines_iterator( daw::string_view json_lines_doc )
			  : m_state( ParseState( std::data( json_lines_doc ),
			                         daw::data_end( json_lines_doc ) ) ) {

				m_state.trim_left( );
			}

			/// @brief Parse the current element
			/// @pre good( ) returns true
			/// @return The parsed result of ParseElement
			[[nodiscard]] constexpr value_type operator*( ) const {
				daw_json_assert_weak(
				  m_state.has_more( ), ErrorReason::UnexpectedEndOfData, m_state );

				auto tmp = m_state;
				auto const run_after_parse = daw::on_scope_exit( [&] {
					m_can_skip = tmp.first;
				} );
				(void)run_after_parse;
				return json_details::
				  parse_value<element_type, false, element_type::expected_type>( tmp );
			}

			/// @brief A dereferencable value proxy holding the result of operator* .
			/// This is for compatibility with the Iterator concepts and should be
			/// avoided
			/// @pre good( ) returns true
			/// @return an arrow_proxy of the operator* result
			[[nodiscard]] constexpr pointer operator->( ) const {
				return pointer{ operator*( ) };
			}

			/// @brief Move the parse state to the next element
			/// @return iterator after moving
			constexpr json_lines_iterator &operator++( ) {
				daw_json_assert_weak(
				  m_state.has_more( ), ErrorReason::UnexpectedEndOfData, m_state );
				if( m_can_skip ) {
					m_state.first = m_can_skip;
					m_can_skip = nullptr;
				} else {
					(void)json_details::skip_known_value<element_type>( m_state );
				}
				m_state.move_next_member_or_end( );
				return *this;
			}

			/// @brief Move the parse state to the next element
			constexpr void operator++( int ) & {
				(void)operator++( );
			}

			/// @brief Is it ok to dereference iterator
			/// @return true when there is parse data available
			[[nodiscard]] constexpr bool good( ) const {
				return not m_state.is_null( ) and m_state.has_more( );
			}

			/// @brief Are we good( )
			/// @return result of good( )
			[[nodiscard]] explicit constexpr operator bool( ) const {
				return good( );
			}

			/// @brief Compare rhs for equivalence
			/// @param rhs Another json_lines_iterator
			/// @return true when equivalent to rhs
			[[nodiscard]] constexpr bool
			operator==( json_lines_iterator const &rhs ) const {
				if( not( *this ) ) {
					return not rhs;
				}
				if( not rhs ) {
					return false;
				}
				return ( m_state.first == rhs.m_state.first );
			}

			/// @brief Check if the other iterator is not equivalent
			/// @param rhs another json_lines_iterator
			/// @return true when rhs is not equivalent
			[[nodiscard]] constexpr bool
			operator!=( json_lines_iterator const &rhs ) const {
				if( not( *this ) ) {
					return static_cast<bool>( rhs );
				}
				if( not rhs ) {
					return true;
				}
				return m_state.first != rhs.m_state.first;
			}

			constexpr std::string_view get_raw_json_document( ) const {
				return std::string_view( m_state.first, m_state.size( ) );
			}
		};
		json_lines_iterator( daw::string_view ) -> json_lines_iterator<>;

		/// @brief A range of json_lines_iterators
		/// @tparam JsonElement Type of each element in array
		/// @tparam ParsePolicy parsing policy type
		template<typename JsonElement = json_value, auto... PolicyFlags>
		struct json_lines_range {
			using ParsePolicy = TryDefaultParsePolicy<BasicParsePolicy<
			  options::details::make_parse_flags<PolicyFlags...>( ).value>>;
			using iterator = json_lines_iterator<JsonElement, PolicyFlags...>;

		private:
			iterator m_first{ };
			iterator m_last{ };

		public:
			explicit json_lines_range( ) = default;

			explicit constexpr json_lines_range( iterator first,
			                                     iterator last = iterator( ) )
			  : m_first( first )
			  , m_last( last ) {}

			explicit constexpr json_lines_range( daw::string_view json_lines_doc )
			  : m_first( json_lines_doc ) {}

			/// @return first item in range
			[[nodiscard]] constexpr iterator begin( ) const {
				return m_first;
			}

			/// @return one past last item in range
			[[nodiscard]] constexpr iterator end( ) const {
				return m_last;
			}

			/// @brief Are there any elements in range
			/// @return true when begin( ) == end( )
			[[nodiscard]] constexpr bool empty( ) const {
				return m_first == m_last;
			}
		};
		json_lines_range( daw::string_view ) -> json_lines_range<>;

		template<typename JsonElement, auto... PolicyFlags>
		json_lines_range( json_lines_iterator<JsonElement, PolicyFlags...>,
		                  json_lines_iterator<JsonElement, PolicyFlags...> )
		  -> json_lines_range<JsonElement, PolicyFlags...>;

		/// @brief Divides a JSON Lines document into blocks of about block_size
		/// bytes that can be parsed independently, for parsing on several threads
		/// (this replaces partition_jsonl_document).
		/// Each block boundary is moved forward to just after a line feed, so no
		/// line is split: block i holds the lines that start in
		/// [i * block_size, (i + 1) * block_size). The blocks cover the document
		/// and do not overlap. A block is empty when its bytes all fall inside one
		/// line that started in an earlier block.
		/// Threads should claim blocks from a shared counter rather than each
		/// taking a fixed share: threads start one after another, and with fixed
		/// shares the call lasts until the last thread to start finishes its share.
		/// @code
		/// auto const blocks = json_lines_blocks<T>( doc );
		/// std::atomic<std::size_t> next{ 0 };
		/// // on each thread
		/// for( std::size_t i; ( i = next.fetch_add( 1 ) ) < blocks.size( ); ) {
		///   for( T const & v : blocks[i] ) { ... }
		/// }
		/// @endcode
		/// @pre Each document is on one line: a line feed only occurs between
		/// documents
		/// @tparam JsonElement The type of each line, as for json_lines_range
		template<typename JsonElement = json_value, auto... PolicyFlags>
		class json_lines_blocks {
			daw::string_view m_doc{ };
			std::size_t m_block_size = 1;

			/// The first line start at or after pos
			[[nodiscard]] constexpr std::size_t line_start( std::size_t pos ) const {
				if( pos == 0 ) {
					return 0;
				}
				if( pos >= m_doc.size( ) ) {
					return m_doc.size( );
				}
				// pos starts a line when the byte before it is a line feed
				auto const lf = m_doc.find( '\n', pos - 1 );
				if( lf == daw::string_view::npos ) {
					return m_doc.size( );
				}
				return lf + 1;
			}

		public:
			using range_type = json_lines_range<JsonElement, PolicyFlags...>;

			explicit json_lines_blocks( ) = default;

			/// @param jsonl_doc The JSON Lines document. It must outlive the blocks
			/// @param block_size Nominal block size, before moving to line ends. A
			/// line longer than this is not split; it leaves the blocks it covers
			/// empty. Larger than most lines; smaller blocks balance the work
			/// between threads better
			explicit constexpr json_lines_blocks( daw::string_view jsonl_doc,
			                                      std::size_t block_size = 64U *
			                                                               1024U )
			  : m_doc( jsonl_doc )
			  , m_block_size( block_size == 0 ? 1 : block_size ) {}

			/// @return The number of blocks, including empty ones
			[[nodiscard]] constexpr std::size_t size( ) const {
				return m_doc.size( ) / m_block_size +
				       static_cast<std::size_t>( m_doc.size( ) % m_block_size != 0 );
			}

			/// @return The text of block index; empty when no line starts in it
			/// @pre index < size( )
			[[nodiscard]] constexpr std::string_view
			block_document( std::size_t index ) const {
				auto const first = line_start( index * m_block_size );
				auto const last = line_start( ( index + 1 ) * m_block_size );
				return std::string_view( m_doc.data( ) + first,
				                         first < last ? last - first : 0 );
			}

			/// @return The lines of block index
			/// @pre index < size( )
			[[nodiscard]] constexpr range_type
			operator[]( std::size_t index ) const {
				return range_type( block_document( index ) );
			}
		};
	} // namespace DAW_JSON_VER
} // namespace daw::json

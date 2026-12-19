// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include "daw/simd/daw_simd.h"

#include <daw/daw_cpp_feature_check.h>
#include <daw/daw_span.h>

#if defined( DAW_HAS_MSVC_LIKE )
#include <intrin.h>
#endif

#include <array>
#include <cstddef>
#include <cstdint>

#if defined( DAW_HAS_SIMD )

#define DAW_JSON_HAS_SERIALIZE_STRING_SIMD 1

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details::serialize_string_simd {
			using byte_simd_t = daw::simd::vec<unsigned char>;
			inline constexpr std::size_t block_size = byte_simd_t::size( );
			static_assert( block_size <= 64 and
			                 ( block_size & ( block_size - 1U ) ) == 0,
			               "Block size must be a power of two no larger than 64" );

			/// Index of the lowest set bit.  value must not be 0
			[[nodiscard]] inline std::size_t lowest_set_bit( std::uint64_t value ) {
#if DAW_HAS_BUILTIN( __builtin_ctzll )
				return static_cast<std::size_t>( __builtin_ctzll( value ) );
#elif defined( DAW_HAS_MSVC_LIKE ) and \
  ( defined( _M_X64 ) or defined( _M_ARM64 ) )
				unsigned long index;
				_BitScanForward64( &index, value );
				return static_cast<std::size_t>( index );
#else
				auto result = std::size_t{ 0 };
				while( ( value & 1U ) == 0 ) {
					value >>= 1U;
					++result;
				}
				return result;
#endif
			}

			/// Bit n is set when byte n of the aligned block must be escaped: '"',
			/// '\\', < 0x20.  With StopAtHigh, also when it is >= 0x80, the start
			/// of a non-ASCII sequence.  [first_addr, last_addr) is the part of the
			/// string, the block holds at least one byte of it.
			template<bool StopAtHigh>
			[[nodiscard]] inline std::uint64_t
			escape_mask( std::uintptr_t block_addr, std::uintptr_t first_addr,
			             std::uintptr_t last_addr ) {
				auto const block = daw::simd::load_aligned_block<byte_simd_t>(
				  block_addr, first_addr, last_addr );
				auto needs_escape =
				  ( block == byte_simd_t( static_cast<unsigned char>( '"' ) ) ) |
				  ( block == byte_simd_t( static_cast<unsigned char>( '\\' ) ) ) |
				  ( block <= byte_simd_t( static_cast<unsigned char>( 0x1FU ) ) );
				if constexpr( StopAtHigh ) {
					needs_escape =
					  needs_escape |
					  ( block >= byte_simd_t( static_cast<unsigned char>( 0x80U ) ) );
				}
				return needs_escape.to_ullong( );
			}

			/// Finds the bytes in [first, last) that must be escaped, and with
			/// StopAtHigh those that start a non-ASCII sequence.  Every load is of
			/// an aligned block holding at least one byte of [first, last).  The
			/// mask of the current block is kept between calls so a block with
			/// many hits is only loaded once.
			template<bool StopAtHigh>
			class basic_escape_scanner {
				std::uintptr_t m_first;
				std::uintptr_t m_last;
				std::uintptr_t m_block;
				std::uint64_t m_mask;

			public:
				/// first must be less than last
				basic_escape_scanner( char const *first, char const *last )
				  : m_first( reinterpret_cast<std::uintptr_t>( first ) )
				  , m_last( reinterpret_cast<std::uintptr_t>( last ) )
				  , m_block( m_first & ~std::uintptr_t{ block_size - 1U } )
				  , m_mask( escape_mask<StopAtHigh>( m_block, m_first, m_last ) ) {}

				/// The first hit at or after pos, or last if there are none.  pos
				/// must be less than last and not before the previous pos.
				[[nodiscard]] char const *next( char const *pos ) {
					auto const pos_addr = reinterpret_cast<std::uintptr_t>( pos );
					if( pos_addr - m_block >= block_size ) {
						m_block = pos_addr & ~std::uintptr_t{ block_size - 1U };
						m_mask = escape_mask<StopAtHigh>( m_block, m_first, m_last );
					}
					m_mask &= ~std::uint64_t{ 0 } << ( pos_addr - m_block );
					while( m_mask == 0 ) {
						m_block += block_size;
						if( m_block >= m_last ) {
							return reinterpret_cast<char const *>( m_last );
						}
						m_mask = escape_mask<StopAtHigh>( m_block, m_first, m_last );
					}
					auto const hit_addr = m_block + lowest_set_bit( m_mask );
					if( hit_addr >= m_last ) {
						return reinterpret_cast<char const *>( m_last );
					}
					return pos + ( hit_addr - pos_addr );
				}
			};

			/// Stops at escapes and at the start of each non-ASCII sequence
			using escape_scanner = basic_escape_scanner<true>;

			/// The first byte in [first, last) that must be escaped or starts a
			/// non-ASCII sequence, or last.  first must be less than last.
			[[nodiscard]] inline char const *find_next_escape( char const *first,
			                                                   char const *last ) {
				return escape_scanner( first, last ).next( first );
			}

			/// Bits [0, n) set.  n <= 64
			[[nodiscard]] DAW_ATTRIB_INLINE constexpr std::uint64_t
			low_bits( std::size_t n ) {
				return n >= 64U ? ~std::uint64_t{ 0 }
				                : ( std::uint64_t{ 1 } << n ) - 1U;
			}

			/// UTF-8 validation with the lookup algorithm of Keiser and Lemire,
			/// "Validating UTF-8 In Less Than One Instruction Per Byte" (2021).
			/// Three 16 entry tables, indexed by the nibbles of each byte and of
			/// the byte before it, flag the errors of each pair of bytes.  The
			/// bytes two and three back say where a continuation is required.
			namespace utf8_validate {
				inline constexpr unsigned char too_short = 1U << 0U;
				inline constexpr unsigned char too_long = 1U << 1U;
				inline constexpr unsigned char overlong_3 = 1U << 2U;
				inline constexpr unsigned char too_large = 1U << 3U;
				inline constexpr unsigned char surrogate = 1U << 4U;
				inline constexpr unsigned char overlong_2 = 1U << 5U;
				inline constexpr unsigned char too_large_1000 = 1U << 6U;
				inline constexpr unsigned char overlong_4 = 1U << 6U;
				inline constexpr unsigned char two_conts = 1U << 7U;
				inline constexpr unsigned char carry = too_short | too_long | two_conts;
				inline constexpr unsigned char large =
				  carry | too_large | too_large_1000;

				/// By the high nibble of the previous byte
				alignas( 16 ) inline constexpr unsigned char byte_1_high[16] = {
				  // 0_______ ASCII
				  too_long,
				  too_long,
				  too_long,
				  too_long,
				  too_long,
				  too_long,
				  too_long,
				  too_long,
				  // 10______ continuation
				  two_conts,
				  two_conts,
				  two_conts,
				  two_conts,
				  // 1100____ two byte lead, C0/C1 are overlong
				  too_short | overlong_2,
				  // 1101____ two byte lead
				  too_short,
				  // 1110____ three byte lead
				  too_short | overlong_3 | surrogate,
				  // 1111____ four byte lead
				  too_short | too_large | too_large_1000 | overlong_4 };

				/// By the low nibble of the previous byte
				alignas( 16 ) inline constexpr unsigned char byte_1_low[16] = {
				  carry | overlong_3 | overlong_2 | overlong_4, // ____0000
				  carry | overlong_2,                           // ____0001
				  carry,                                        // ____0010
				  carry,                                        // ____0011
				  carry | too_large,                            // ____0100
				  large,                                        // ____0101
				  large,                                        // ____0110
				  large,                                        // ____0111
				  large,                                        // ____1000
				  large,                                        // ____1001
				  large,                                        // ____1010
				  large,                                        // ____1011
				  large,                                        // ____1100
				  large | surrogate,                            // ____1101
				  large,                                        // ____1110
				  large };                                      // ____1111

				/// By the high nibble of the current byte
				alignas( 16 ) inline constexpr unsigned char byte_2_high[16] = {
				  // 0_______ ASCII
				  too_short,
				  too_short,
				  too_short,
				  too_short,
				  too_short,
				  too_short,
				  too_short,
				  too_short,
				  // 1000____
				  too_long | overlong_2 | two_conts | overlong_3 | too_large_1000 |
				    overlong_4,
				  // 1001____
				  too_long | overlong_2 | two_conts | overlong_3 | too_large,
				  // 101_____
				  too_long | overlong_2 | two_conts | surrogate | too_large,
				  too_long | overlong_2 | two_conts | surrogate | too_large,
				  // 11______ lead
				  too_short,
				  too_short,
				  too_short,
				  too_short };

				/// A lane above its entry is a lead byte whose sequence does not
				/// end in the block: E0 and up in the last three lanes, F0 and up
				/// in the last two, C0 and up in the last
				alignas( 64 ) inline constexpr auto incomplete_max = [] {
					auto result = std::array<unsigned char, block_size>{ };
					for( auto &c : result ) {
						c = 0xFFU;
					}
					result[block_size - 3U] = 0xEFU;
					result[block_size - 2U] = 0xDFU;
					result[block_size - 1U] = 0xBFU;
					return result;
				}( );

				/// block_size zeros then block_size 0xFF.  The block_size bytes
				/// at block_size - n are n zero lanes then 0xFF lanes
				alignas( 64 ) inline constexpr auto lane_window = [] {
					auto result = std::array<unsigned char, block_size * 2U>{ };
					for( std::size_t n = block_size; n < block_size * 2U; ++n ) {
						result[n] = 0xFFU;
					}
					return result;
				}( );

				/// Lanes before n are 0, the rest are 0xFF.  n <= block_size
				[[nodiscard]] inline byte_simd_t lanes_from( std::size_t n ) {
					return daw::simd::unchecked_load<byte_simd_t>(
					  daw::span( lane_window.data( ) + ( block_size - n ), block_size ) );
				}

				class validator {
					byte_simd_t m_error = byte_simd_t( 0 );
					byte_simd_t m_previous = byte_simd_t( 0 );
					byte_simd_t m_incomplete = byte_simd_t( 0 );

				public:
					DAW_ATTRIB_INLINE void check( byte_simd_t input ) {
						if( ( input & byte_simd_t( 0x80U ) ).is_zero( ) ) {
							// A sequence left open by the previous block is cut short
							m_error = m_error | m_incomplete;
							m_incomplete = byte_simd_t( 0 );
							m_previous = input;
							return;
						}
						auto const prev1 = input.template prev<1>( m_previous );
						auto const special_cases =
						  prev1.template shr<4>( ).lookup16( byte_1_high ) &
						  prev1.lookup16( byte_1_low ) &
						  input.template shr<4>( ).lookup16( byte_2_high );
						// Lanes 2 or 3 after a three or four byte lead must be
						// continuations.  Only E0+ two back and F0+ three back are
						// left with the high bit set
						auto const prev2 = input.template prev<2>( m_previous );
						auto const prev3 = input.template prev<3>( m_previous );
						auto const must_be_continuation =
						  ( sub_sat( prev2, byte_simd_t( 0xE0U - 0x80U ) ) |
							  sub_sat( prev3, byte_simd_t( 0xF0U - 0x80U ) ) ) &
						  byte_simd_t( 0x80U );
						m_error = m_error | ( must_be_continuation ^ special_cases );
						m_incomplete =
						  sub_sat( input,
							         daw::simd::unchecked_load<byte_simd_t>(
						             daw::span( incomplete_max.data( ), block_size ) ) );
						m_previous = input;
					}

					/// An error was found in a block already checked.  A sequence left
					/// open at the end of the last block is not counted yet
					[[nodiscard]] DAW_ATTRIB_INLINE bool has_error( ) const {
						return not m_error.is_zero( );
					}

					[[nodiscard]] bool is_valid( ) const {
						return ( m_error | m_incomplete ).is_zero( );
					}
				};
			} // namespace utf8_validate

			/// True when [first, last) is valid UTF-8: no overlong forms, no
			/// surrogates, nothing past U+10FFFF and no sequence cut short.  It
			/// reads the aligned blocks holding the string, the lanes outside of
			/// it are cleared so they read as ASCII.  first must be less than
			/// last
			[[nodiscard]] inline bool is_valid_utf8( char const *first,
			                                         char const *last ) {
				using namespace utf8_validate;
				auto const first_addr = reinterpret_cast<std::uintptr_t>( first );
				auto const last_addr = reinterpret_cast<std::uintptr_t>( last );
				constexpr auto align_mask = ~std::uintptr_t{ block_size - 1U };
				auto block_addr = first_addr & align_mask;
				auto const last_block_addr = ( last_addr - 1U ) & align_mask;

				auto v = validator( );
				auto input = daw::simd::load_aligned_block<byte_simd_t>(
				               block_addr, first_addr, last_addr ) &
				             lanes_from( first_addr - block_addr );
				while( block_addr != last_block_addr ) {
					v.check( input );
					block_addr += block_size;
					input = daw::simd::load_aligned_block<byte_simd_t>(
					  block_addr, first_addr, last_addr );
				}
				// Lanes from last on are cleared
				input = input &
				        ( lanes_from( last_addr - block_addr ) ^ byte_simd_t( 0xFFU ) );
				v.check( input );
				return v.is_valid( );
			}

			/// What fused_scan found
			struct fused_scan_result {
				enum kind_t : unsigned char { escapes, end, invalid };
				/// escapes: the start of the aligned block holding them, it may be
				/// before first
				char const *block;
				/// escapes: bit n is set when block[n] must be escaped.  Only bits
				/// for bytes in [first, last) are set
				std::uint64_t mask;
				kind_t kind;
			};

			/// Checks [first, last) as UTF-8 and looks for '"', '\\' and control
			/// characters in the same loads, a block at a time.  It stops at the
			/// first block with an escape, the bytes before the escapes are then
			/// valid UTF-8.  Errors are only looked at when it stops, invalid
			/// means something from first on is not valid.  Nothing is kept
			/// between calls: an escape is ASCII, so after one the next call
			/// starts at a codepoint boundary.  first must be less than last
			[[nodiscard]] DAW_ATTRIB_INLINE fused_scan_result
			fused_scan( char const *first, char const *last ) {
				using namespace utf8_validate;
				constexpr auto align_mask = ~std::uintptr_t{ block_size - 1U };
				auto const first_addr = reinterpret_cast<std::uintptr_t>( first );
				auto const last_addr = reinterpret_cast<std::uintptr_t>( last );
				auto block_addr = first_addr & align_mask;
				auto const last_block_addr = ( last_addr - 1U ) & align_mask;
				auto const block_ptr = [&] {
					return first + ( static_cast<std::ptrdiff_t>( block_addr ) -
					                 static_cast<std::ptrdiff_t>( first_addr ) );
				};
				auto const escape_bits = []( byte_simd_t input ) {
					return ( ( input ==
					           byte_simd_t( static_cast<unsigned char>( '"' ) ) ) |
					         ( input ==
					           byte_simd_t( static_cast<unsigned char>( '\\' ) ) ) |
					         ( input <=
					           byte_simd_t( static_cast<unsigned char>( 0x1FU ) ) ) )
					  .to_ullong( );
				};

				auto v = validator( );
				auto const first_lane = first_addr - block_addr;
				auto range = ~std::uint64_t{ 0 } << first_lane;
				auto input = daw::simd::load_aligned_block<byte_simd_t>(
				               block_addr, first_addr, last_addr ) &
				             lanes_from( first_lane );
				while( block_addr != last_block_addr ) {
					v.check( input );
					if( auto const m = escape_bits( input ) & range; m != 0 ) {
						if( v.has_error( ) )
							DAW_UNLIKELY_BRANCH {
								return { nullptr, 0, fused_scan_result::invalid };
							}
						return { block_ptr( ), m, fused_scan_result::escapes };
					}
					block_addr += block_size;
					range = ~std::uint64_t{ 0 };
					input = daw::simd::load_aligned_block<byte_simd_t>(
					  block_addr, first_addr, last_addr );
				}
				auto const end_lane = last_addr - block_addr;
				input = input & ( lanes_from( end_lane ) ^ byte_simd_t( 0xFFU ) );
				range &= low_bits( end_lane );
				v.check( input );
				if( auto const m = escape_bits( input ) & range; m != 0 ) {
					if( v.has_error( ) )
						DAW_UNLIKELY_BRANCH {
							return { nullptr, 0, fused_scan_result::invalid };
						}
					return { block_ptr( ), m, fused_scan_result::escapes };
				}
				if( not v.is_valid( ) )
					DAW_UNLIKELY_BRANCH {
						return { nullptr, 0, fused_scan_result::invalid };
					}
				return { nullptr, 0, fused_scan_result::end };
			}
		} // namespace json_details::serialize_string_simd
	} // namespace DAW_JSON_VER
} // namespace daw::json

#endif

// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include "daw/json/impl/version.h"

#include <type_traits>

namespace daw::json {
	inline namespace DAW_JSON_VER {
		namespace json_details {
			/// @brief __float128, the GNU binary128 type.  It is not
			/// std::is_floating_point_v in strict modes, and is a different type
			/// from std::float128_t
			template<typename Real>
			inline constexpr bool is_gnu_float128_v = false;

#if defined( __SIZEOF_FLOAT128__ ) and not defined( _MSC_VER )
			template<>
			inline constexpr bool is_gnu_float128_v<__float128> = true;
#endif

			/// @brief A floating point type built into the compiler: the std ones
			/// and __float128
			template<typename Real>
			inline constexpr bool is_builtin_float_v =
			  std::is_floating_point_v<Real> or is_gnu_float128_v<Real>;
		} // namespace json_details
	} // namespace DAW_JSON_VER
} // namespace daw::json

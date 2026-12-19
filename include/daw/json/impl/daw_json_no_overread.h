// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

// Some SIMD paths read a whole block that extends past the bytes they need,
// e.g. the digit tail of a known bounds real, the window ending at the last
// digit of a known bounds integer, or a short string being serialized.  The
// load never crosses a page so it cannot fault, but sanitizers report the
// bytes outside the range.  Under a sanitizer only the needed bytes are read
#if defined( __SANITIZE_ADDRESS__ ) or defined( __SANITIZE_HWADDRESS__ )
#define DAW_JSON_NO_OVERREAD 1
#elif defined( __has_feature )
#if __has_feature( address_sanitizer ) or \
  __has_feature( hwaddress_sanitizer ) or __has_feature( memory_sanitizer )
#define DAW_JSON_NO_OVERREAD 1
#endif
#endif

# Copyright (c) Darrell Wright
#
# Distributed under the Boost Software License, Version 1.0. (See accompanying
# file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
#
# Official repository: https://github.com/beached/daw_json_link
#

include( FetchContent )

# Test builds use the latest header_libraries, not the release
if( DAW_ENABLE_TESTING OR DAW_EXTERN_USE_LATEST )
	set( DAW_HEADER_LIBRARIES_TAG v2 )
else()
	set( DAW_HEADER_LIBRARIES_TAG master )
endif()
message( STATUS "Using header_libraries branch ${DAW_HEADER_LIBRARIES_TAG}" )

# Scoped to this directory; prevents building the dependency's tests
set( DAW_ENABLE_TESTING OFF )

FetchContent_Declare(
	daw_header_libraries
	GIT_REPOSITORY https://github.com/beached/header_libraries.git
	GIT_TAG ${DAW_HEADER_LIBRARIES_TAG}
	GIT_SHALLOW 1
)
FetchContent_MakeAvailable( daw_header_libraries )

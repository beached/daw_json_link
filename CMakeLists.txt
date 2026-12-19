# Copyright (c) Darrell Wright
#
# Distributed under the Boost Software License, Version 1.0. (See accompanying
# file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
#
# Official repository: https://github.com/beached/daw_json_link
#

cmake_minimum_required( VERSION 3.14 )

project( "daw-json-link"
				 VERSION "3.45.0"
				 DESCRIPTION "Static JSON parsing in C++"
				 HOMEPAGE_URL "https://github.com/beached/daw_json_link"
				 LANGUAGES C CXX )

include( CMakeDependentOption )
include( CMakePackageConfigHelpers )
include( GNUInstallDirs )

set( PROJECT_INCLUDE_DIR ${PROJECT_SOURCE_DIR}/include )

########################
# Build options
########################
option( DAW_USE_PACKAGE_MANAGEMENT "Do not use FetchContent and assume dependencies are installed" OFF )
option( DAW_ENABLE_TESTING "Build unit tests and examples" OFF )
set( json_link_INSTALL_CMAKEDIR
		 "${CMAKE_INSTALL_DATAROOTDIR}/${PROJECT_NAME}/cmake"
		 CACHE STRING
		 "The install directory to use for CMake package config files" )

########################
# Dependencies
########################
if( NOT DAW_USE_PACKAGE_MANAGEMENT )
	add_subdirectory( extern )
else()
	find_package( daw-header-libraries REQUIRED )
endif()

########################
# Library target
########################
add_library( ${PROJECT_NAME} INTERFACE )
add_library( daw::${PROJECT_NAME} ALIAS ${PROJECT_NAME} )
add_library( daw::json_link ALIAS ${PROJECT_NAME} )

if( NOT DAW_USE_PACKAGE_MANAGEMENT )
	target_link_libraries( ${PROJECT_NAME} INTERFACE daw::daw-header-libraries )
endif()
target_compile_features( ${PROJECT_NAME} INTERFACE cxx_std_17 )
target_include_directories( ${PROJECT_NAME}
														INTERFACE
														"$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
														"$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
														)

########################
# Library options
#
# These must come after the library target and before the tests.  The defines
# are directory wide and only reach subdirectories that are added after them
########################

# Declare an option, OFF by default, that adds a source definition when it is ON.
# The definition is the option's name unless another is given as a third argument
function( daw_json_define_option name description )
	option( ${name} "Define: ${description}" OFF )
	if( ${name} )
		set( definition ${name} )
		if( ARGC GREATER 2 )
			set( definition ${ARGV2} )
		endif()
		message( STATUS "${name}=ON: ${description}" )
		add_compile_definitions( ${definition} )
	endif()
endfunction()

# API and names
set( DAW_JSON_VER_OVERRIDE OFF CACHE STRING "Override the default inline namespace name used for API versioning" )
if( DAW_JSON_VER_OVERRIDE )
	message( STATUS "DAW_JSON_VER_OVERRIDE is set to '${DAW_JSON_VER_OVERRIDE}', overriding inline namespace for API version" )
	add_compile_definitions( DAW_JSON_VER_OVERRIDE=${DAW_JSON_VER_OVERRIDE} )
endif()
daw_json_define_option( DAW_USE_CPP17_NAMES "Use the C++17 names instead of CNTTP/Static Strings" DAW_USE_CPP17_ABI )
daw_json_define_option( DAW_JSON_CNTTP_JSON_NAME "Force CNTTP member names to allow literals on compilers that don't set feature flags but support it" )
if( DAW_JSON_NO_FAIL_ON_NO_NAME_NAME )
	message( STATUS "DAW_JSON_NO_FAIL_ON_NO_NAME_NAME=ON: Disabling check for no_name named members" )
	add_compile_definitions( DAW_JSON_NO_FAIL_ON_NO_NAME_NAME )
endif()

# Errors and diagnostics
if( CMAKE_CXX_FLAGS MATCHES "-fno-exceptions" )
	option( DAW_USE_EXCEPTIONS "Define: Throw exceptions when json errors occur or terminate" OFF )
	if( DAW_USE_EXCEPTIONS )
		message( FATAL_ERROR "CXX_FLAGS contains -fno-exceptions and -DDAW_USE_EXCEPTIONS=ON has been requested.  Cannot do both" )
	endif()
else()
	option( DAW_USE_EXCEPTIONS "Define: Throw exceptions when json errors occur or terminate" ON )
endif()
if( DAW_USE_EXCEPTIONS )
	message( STATUS "DAW_USE_EXCEPTIONS=ON: Errors throw json_exception" )
	add_compile_definitions( DAW_USE_EXCEPTIONS=true )
else()
	message( STATUS "DAW_USE_EXCEPTIONS=OFF: Errors call std::terminate" )
	add_compile_definitions( DAW_DONT_USE_EXCEPTIONS=true )
endif()
daw_json_define_option( DAW_JSON_SHOW_ERROR_BEFORE_TERMINATE "Output error reason to stderr before calling terminate in non-exception builds" DAW_JSON_SHOW_ERROR_BEFORE_TERMINATE=1 )
daw_json_define_option( DAW_JSON_PARSER_DIAGNOSTICS "Output debug info while parsing" )

# Optimization
if( DEFINED ( CMAKE_BUILD_TYPE ))
	if( ${CMAKE_BUILD_TYPE} STREQUAL "Debug" )
		option( DAW_NO_FLATTEN "Define: Disable function flattening optimization" ON )
	else()
		option( DAW_NO_FLATTEN "Define: Disable function flattening optimization" OFF )
	endif()
endif()
daw_json_define_option( DAW_NO_FLATTEN "Disable function flattening optimization" )
daw_json_define_option( DAW_NO_FORCED_INLINE "Disable forced inline optimization" )
daw_json_define_option( DAW_JSON_ENABLE_FULL_RVO "Enables RVO in places so that non-copy/moveable types can be returned.  This can cause perf issues as it forces a call to std::uncaught_exceptions( )" )

# Writers
daw_json_define_option( DAW_JSON_NO_DEFAULT_OSTREAM_WRITER "Do not include json/concepts/daw_writable_output_ostream.h by default" )
daw_json_define_option( DAW_JSON_NO_DEFAULT_CSTDIO_WRITER "Do not include json/concepts/daw_writable_output_cstdio.h by default" )
option( DAW_JSON_NO_LESS_SAFE_STRING_WRITER "Define: string_writer grows its string with resize( ), zero filling it, instead of leaving the new bytes uninitialized with resize_and_overwrite" OFF )
if( DAW_JSON_NO_LESS_SAFE_STRING_WRITER )
	message( STATUS "DAW_JSON_NO_LESS_SAFE_STRING_WRITER=ON: string_writer zero fills when it grows" )
	# On the target so that projects using json_link get it too
	target_compile_definitions( ${PROJECT_NAME} INTERFACE DAW_JSON_NO_LESS_SAFE_STRING_WRITER )
endif()

# Platform
option( DAW_JSON_FORCE_INT128 "Define: Force support for 128bit int" OFF )
if( DAW_JSON_FORCE_INT128 AND NOT DAW_JSON_NO_INT128 )
	message( STATUS "Forcing support of int128" )
	add_compile_definitions( DAW_HAS_INT128 )
endif()

########################
# Install and package
########################
configure_package_config_file(
		"${PROJECT_SOURCE_DIR}/cmake/${PROJECT_NAME}Config.cmake.in"
		"${PROJECT_BINARY_DIR}/${PROJECT_NAME}Config.cmake"
		INSTALL_DESTINATION
		${json_link_INSTALL_CMAKEDIR} )

write_basic_package_version_file( "${PROJECT_NAME}ConfigVersion.cmake"
																	VERSION ${PROJECT_VERSION}
																	COMPATIBILITY SameMajorVersion )

install( TARGETS ${PROJECT_NAME}
				 EXPORT ${PROJECT_NAME}_Targets
				 ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
				 LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
				 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} )

install( EXPORT ${PROJECT_NAME}_Targets
				 FILE ${PROJECT_NAME}Targets.cmake
				 NAMESPACE daw::
				 DESTINATION ${json_link_INSTALL_CMAKEDIR} )

install( FILES "${PROJECT_BINARY_DIR}/${PROJECT_NAME}Config.cmake"
				 "${PROJECT_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake"
				 DESTINATION ${json_link_INSTALL_CMAKEDIR} )

install( DIRECTORY ${PROJECT_SOURCE_DIR}/include/ DESTINATION include/ )

########################
# Tests
########################
if( DAW_ENABLE_TESTING )
	if( NOT EXISTS ${PROJECT_SOURCE_DIR}/test_data/cities.json )
		include( FetchContent )
		FetchContent_Declare(
				daw_json_link_test_data
				GIT_REPOSITORY https://github.com/beached/daw_json_link_test_data.git
				GIT_TAG release
				GIT_SHALLOW 1
				SOURCE_DIR ${PROJECT_SOURCE_DIR}/test_data
				FETCHCONTENT_UPDATES_DISCONNECTED ON
				)
		FetchContent_MakeAvailable( daw_json_link_test_data )
	endif()
	enable_testing()
	add_subdirectory( tests )
endif()

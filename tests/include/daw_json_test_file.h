// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/daw_json_link
//

#pragma once

#include <daw/daw_read_file.h>

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <utility>

namespace daw::json_test {
	/// Read a test data file, failing the test with a clear message when the
	/// file is missing or unreadable.  Missing files usually mean the local
	/// test_data checkout is older than the tests; CI always fetches it fresh.
	[[nodiscard]] inline std::string
	read_test_file( std::filesystem::path const &path ) {
		auto ec = std::error_code{ };
		if( not std::filesystem::exists( path, ec ) or ec ) {
			auto const full_path = std::filesystem::absolute( path, ec );
			std::cerr << "Error: test data file not found: '"
			          << ( ec ? path : full_path ).string( ) << "'\n"
			          << "If it lives in test_data/, the local checkout may be "
			             "out of date. Update it with: git -C test_data pull\n";
			std::exit( EXIT_FAILURE );
		}
		auto result = daw::read_file( path.string( ) );
		if( not result ) {
			std::cerr << "Error: could not read test data file: '" << path.string( )
			          << "'\n";
			std::exit( EXIT_FAILURE );
		}
		return std::move( *result );
	}
} // namespace daw::json_test

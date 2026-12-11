# Contributing to JSON Link

Thanks for your interest in JSON Link! The most helpful way to contribute is
by opening an issue: bug reports, questions, confusing docs and feature ideas
are all welcome. If you're new to open source or to C++ libraries like this
one, you're very welcome here too. Don't worry about getting everything
perfect; we can work it out together.

## Use the `v3` branch

Development currently happens on the **`v3`** branch. The default `release`
branch is updated from `v3` from time to time, so it can be a little behind.

If you find a bug, please report it against `v3`. If you can, check whether it
still happens on the latest `v3` first, since it may already be fixed.

## Reporting a bug

Open an issue at <https://github.com/beached/daw_json_link/issues>. Anything
that helps us reproduce the problem is useful, for example:

* the JSON you were parsing and the C++ type/mapping you used
* what you expected to happen and what happened instead
* your compiler, its version, and the C++ standard you built with

A small example program is the most helpful thing you can include, but it's
fine if you don't have one. A partial report is still better than no report.

Questions are welcome as issues too. If something in the docs was confusing,
that's worth telling us about.

## Building and running the tests

The library is header-only, and CMake can fetch its dependencies for you:

```bash
git clone -b v3 https://github.com/beached/daw_json_link.git
cd daw_json_link
cmake -S . -B build -DDAW_ENABLE_TESTING=ON
cmake --build build --target ci_tests
ctest --test-dir build
```

The tests live in [`tests/src`](tests/src) and are good examples of how the
library is used. The [cookbook](docs/cookbook) is another good place to start.

## Issues rather than pull requests

Please open an issue instead of a pull request, even if you already have a fix
in mind. An issue lets us talk about the problem and the best way to solve it,
and the fix may touch parts of the library that are changing on `v3`.

If you've worked out a fix, you're welcome to describe it or paste the relevant
code in the issue. A small program or test that shows the problem is
especially useful. [`tests/src`](tests/src) has examples, such as
[`issue_512_test.cpp`](tests/src/issue_512_test.cpp).

## License

JSON Link is distributed under the [Boost Software License 1.0](LICENSE).
Contributions are accepted under the same license.

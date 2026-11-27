# TestRunner

A simple C++ unit test framework.
Don't use this framework in your project. There are much better frameworks available. For example, Google's googletest (https://github.com/google/googletest).

TestRunner is header-only and uses no macros: tests are plain functions marked with a C++26 annotation, and C++26 reflection finds them at compile time. This currently (November, 2026) requires GCC 16 or newer, with `-std=c++26 -freflection`.

# Why?

This framework was created mainly for research purposes to see how it could be done. It was also originally created to test AVR code with minimal external dependencies.

# Simplest possible test

your_first_test.cc:

    #include <testrunner/testrunner.hh>

    namespace my_tests {

    [[=testrunner::test]] void this_test_never_fails() {
      testrunner::assert_true(true);
    }

    consteval { testrunner::register_tests(); }

    }  // namespace my_tests

Compile it together with `src/main.cc`:

    g++ -std=c++26 -freflection -Iinclude src/main.cc your_first_test.cc -o tests
    ./tests -v

That's it :)

# Writing tests

    #include <stdexcept>
    #include <vector>
    #include <testrunner/testrunner.hh>

    namespace math_tests {
    using namespace testrunner;

    [[=test]] void addition() { expect_eq(2 + 2, 4); }

    [[=test]] void vector_at_throws() {
      const std::vector<int> empty;
      expect_throw<std::out_of_range>([&] { (void)empty.at(0); });
    }

    [[=test_must_fail]] void wrong_sum_is_caught() { expect_eq(2 + 2, 5); }

    consteval { register_tests(); }  // last: registers this namespace's tests

    }  // namespace math_tests

- A test is a `void name()` function marked `[[=test]]`, or `[[=test_must_fail]]` for a test that must fail.
- Assertions: `assert_true`, `assert_false`, `expect_eq`, `expect_ne`, `expect_approx_eq`, `expect_throw` (any exception) or `expect_throw<E>` (`E` or a type derived from it), and `fail`. Each takes an optional message.
- End each test namespace with `consteval { register_tests(); }`. It registers the tests declared before it, in order. Use one test namespace per file.
- Mistakes are compile errors: no tests in the namespace, or a test that isn't `void name()`.
- Test names include their namespace, such as `math_tests::addition`. A failure is reported at the assertion's `file:line:col`.
- `expect_eq`, `expect_ne` and `expect_approx_eq` print both values when they fail:

      math_tests.cc:7:43: expect_eq: values differ
        lhs: 4
        rhs: 5

  Numbers, `bool`, characters, strings, pointers, `std::optional`, enums (by name) and ranges print out of the box. Strings are escaped and truncated, and ranges are capped. Other types print as `<unprintable T>`. To print your own type, declare a `testrunner_print` function next to it:

      void testrunner_print(std::string& out, const Point& point) {
        out += '(' + std::to_string(point.x) + ", " + std::to_string(point.y) + ')';
      }

Command line options (`-h` for help):

    -1 <name>  Run only tests whose name starts with <name>, e.g. -1 math_tests::
    -c         Continue after a test fails
    -v         Verbose output; lists all test results
    -t         Verbose output with timing for each test
    -q         Quiet mode; only reports failures

If your test binary already has a `main()`, call `testrunner::run(argc, argv)` from it instead of compiling `src/main.cc`.

# Using as a submodule

    git submodule add <url> third_party/testrunner

Add `third_party/testrunner/include` to the include path, compile `third_party/testrunner/src/main.cc` with your tests, and build with `-std=c++26 -freflection`. With CMake:

    add_executable(tests third_party/testrunner/src/main.cc tests/math_tests.cc)
    target_include_directories(tests PRIVATE third_party/testrunner/include)
    target_compile_options(tests PRIVATE -std=c++26 -freflection)

# Building TestRunner itself

The build uses [Ninja](https://ninja-build.org/). Run `ninja` to build and run the self test with GCC (the default), or pick a configuration:

    ninja                 # GCC, C++26 (default)
    ninja test-clang      # Clang, C++26
    ninja test            # both
    ninja -f clang.ninja  # one configuration on its own
    ninja tidy            # clang-tidy

Build output goes to `build/gcc/` and `build/clang/`. Clang doesn't support C++26 reflection yet, so the Clang build compiles everything else and runs 0 tests.

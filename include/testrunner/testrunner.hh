// TestRunner - A simple C++ unit test framework
// Copyright (C) 2020 Andre Eisenbach
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// See LICENSE for a copy of the GNU General Public License or see
// it online at <http://www.gnu.org/licenses/>.

// Header-only. Everything with a body is `inline` (or a template), so this
// header can be included from any number of files in the same program.
//
//   namespace my_tests {
//   using namespace testrunner;
//
//   [[=test]] void addition() { expect_eq(2 + 2, 4); }
//   [[=test_must_fail]] void wrong_sum() { expect_eq(2 + 2, 5); }
//
//   consteval { register_tests(); }  // last in the namespace
//   }
//
// Tests are discovered with C++26 reflection (GCC 16: -std=c++26 -freflection).
// Without reflection the header still compiles, but register_tests() is not
// available.

#ifndef TESTRUNNER_TESTRUNNER_HH
#define TESTRUNNER_TESTRUNNER_HH

#include <algorithm>
#include <array>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <functional>
#include <optional>
#include <source_location>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#ifdef __cpp_impl_reflection
#include <meta>
#endif

namespace testrunner {

enum class OutputMode : uint8_t { QUIET = 0, COMPACT, VERBOSE, TIMING };

enum class OnError : uint8_t { FAIL, CONTINUE };

struct Parameters {
  OutputMode output_mode{OutputMode::COMPACT};
  OnError on_error{OnError::FAIL};
  std::string_view test_name;
};

// Thrown by all assertions. There are deliberately no default arguments: every
// throw site must pass the caller's location so failures point at the test.
struct AssertionFailure : std::runtime_error {
  std::source_location where;

  AssertionFailure(std::string_view message, std::source_location location)
      : std::runtime_error(std::string(message)), where(location) {}
};

// ---------------------------------------------------------------------------
// Annotations: [[=testrunner::test]] and [[=testrunner::test_must_fail]]
// ---------------------------------------------------------------------------

struct TestAnnotation {
  bool expected_to_pass = true;
};

inline constexpr TestAnnotation test{};
inline constexpr TestAnnotation test_must_fail{.expected_to_pass = false};

}  // namespace testrunner

namespace testrunner::detail {

// One test, fully known at compile time.
struct TestCase {
  std::string_view name;
  std::source_location location;
  bool expected_to_pass = true;
  void (*function)()    = nullptr;
};

class Runner {
 public:
  static void add(std::span<const TestCase> tests) noexcept;
  static auto run(const Parameters& parameters) -> std::size_t;

 private:
  static auto get() noexcept -> Runner&;
  [[nodiscard]] auto run_tests(const Parameters& parameters) const
      -> std::size_t;

  std::vector<const TestCase*> tests_;
};

}  // namespace testrunner::detail

namespace testrunner {

// ---------------------------------------------------------------------------
// Assertions
// ---------------------------------------------------------------------------

inline void assert_true(
    bool condition,
    std::string_view message      = "assert_true: condition is false",
    std::source_location location = std::source_location::current()) {
  if (!condition) {
    throw AssertionFailure(message, location);
  }
}

inline void assert_false(
    bool condition,
    std::string_view message      = "assert_false: condition is true",
    std::source_location location = std::source_location::current()) {
  if (condition) {
    throw AssertionFailure(message, location);
  }
}

template <typename A, typename B>
  requires std::equality_comparable_with<A, B>
inline void expect_eq(
    const A& lhs, const B& rhs,
    std::string_view message      = "expect_eq: values differ",
    std::source_location location = std::source_location::current()) {
  if (!(lhs == rhs)) {
    throw AssertionFailure(message, location);
  }
}

template <typename A, typename B>
  requires std::equality_comparable_with<A, B>
inline void expect_ne(
    const A& lhs, const B& rhs,
    std::string_view message      = "expect_ne: values are equal",
    std::source_location location = std::source_location::current()) {
  if (lhs == rhs) {
    throw AssertionFailure(message, location);
  }
}

template <std::floating_point T>
inline void expect_approx_eq(
    // NOLINTNEXTLINE(*-magic-numbers,bugprone-easily-swappable-parameters)
    T first, T second, T epsilon = static_cast<T>(0.0001),
    std::string_view message = "expect_approx_eq: difference exceeds epsilon",
    std::source_location location = std::source_location::current()) {
  const T delta = (first > second) ? (first - second) : (second - first);
  if (delta > epsilon) {
    throw AssertionFailure(message, location);
  }
}

// expect_throw([&] { ... })                     passes if anything is thrown
// expect_throw<std::out_of_range>([&] { ... })  passes if that type (or one
//                                               derived from it) is thrown
template <typename Exception = void, std::invocable Body>
inline void expect_throw(
    Body&& body, std::string_view message = "expect_throw: nothing was thrown",
    std::source_location location = std::source_location::current()) {
  try {
    std::invoke(std::forward<Body>(body));
  } catch (...) {
    if constexpr (std::is_void_v<Exception>) {
      return;
    } else {
      try {
        throw;
      } catch (const Exception&) {
        return;
      } catch (...) {
        throw AssertionFailure("expect_throw: wrong exception type", location);
      }
    }
  }
  throw AssertionFailure(message, location);
}

[[noreturn]] inline void fail(
    std::string_view message,
    std::source_location location = std::source_location::current()) {
  throw AssertionFailure(message, location);
}

}  // namespace testrunner

// ---------------------------------------------------------------------------
// Test discovery (C++26 reflection)
// ---------------------------------------------------------------------------

#ifdef __cpp_impl_reflection

// clang-format does not understand C++26 reflection yet.
// clang-format off

namespace testrunner::detail {

// "outer::inner::name"; unnamed namespaces are skipped.
consteval auto qualified_name(std::meta::info entity) -> std::string {
  std::string name{identifier_of(entity)};
  for (auto scope = parent_of(entity); scope != ^^::;
       scope = parent_of(scope)) {
    if (has_identifier(scope)) {
      name = std::string{identifier_of(scope)} + "::" + name;
    }
  }
  return name;
}

consteval auto annotated_tests(std::meta::info scope)
    -> std::vector<std::meta::info> {
  std::vector<std::meta::info> found;
  for (const auto member :
       members_of(scope, std::meta::access_context::unchecked())) {
    if (is_function(member) and
        not annotations_of_with_type(member, ^^TestAnnotation).empty()) {
      found.push_back(member);
    }
  }
  return found;
}

template <std::meta::info Scope>
inline constexpr auto test_functions =
    std::define_static_array(annotated_tests(Scope));

template <std::meta::info Scope>
consteval auto collect_tests() {
  static_assert(not test_functions<Scope>.empty(),
                "testrunner::register_tests(): no [[=test]] or "
                "[[=test_must_fail]] functions in this namespace");

  std::array<TestCase, test_functions<Scope>.size()> cases{};
  std::size_t index = 0;
  template for (constexpr auto function : test_functions<Scope>) {
    constexpr bool is_void_function =
        type_of(function) == ^^void() or type_of(function) == ^^void() noexcept;
    static_assert(is_void_function,
                  std::string_view{std::define_static_string(
                      "testrunner: a test must be 'void name()': " +
                      qualified_name(function))});
    if constexpr (is_void_function) {
      constexpr auto annotation = [:constant_of(
          annotations_of_with_type(function, ^^TestAnnotation)[0]):];
      cases.at(index++) = {
          .name = std::define_static_string(qualified_name(function)),
          .location = source_location_of(function),
          .expected_to_pass = annotation.expected_to_pass,
          .function = &[:function:]};
    }
  }
  return cases;
}

template <std::meta::info Scope>
inline constexpr auto test_cases = collect_tests<Scope>();

// Referring to this variable (see register_tests) makes the compiler emit it;
// its initializer then registers the tests before main().
template <std::meta::info Scope>
inline const bool registered = (Runner::add(test_cases<Scope>), true);

}  // namespace testrunner::detail

namespace testrunner {

// Registers every [[=test]] / [[=test_must_fail]] function declared so far
// directly in the namespace it is called from (or in `scope`), in declaration
// order. Put it last in the test namespace:
//
//   consteval { testrunner::register_tests(); }
//
// Use one test namespace per file: files that register the same namespace each
// see only their own tests, which breaks the one-definition rule.
consteval void register_tests(
    std::meta::info scope = std::meta::access_context::current().scope()) {
  // A consteval block is specified as a lambda; register its namespace.
  while (not is_namespace(scope)) {
    scope = parent_of(scope);
  }
  (void)std::meta::extract<const bool&>(std::meta::substitute(
      ^^detail::registered, {std::meta::reflect_constant(scope)}));
}

}  // namespace testrunner

// clang-format on

#endif  // __cpp_impl_reflection

// ---------------------------------------------------------------------------
// Runner. Uses <cstdio> and <ctime> rather than <print> and <chrono>, which
// would more than double the compile time of every test file.
// ---------------------------------------------------------------------------

namespace testrunner::detail {

inline constexpr std::string_view GREEN = "\033[32m";
inline constexpr std::string_view RED   = "\033[31m";
inline constexpr std::string_view NOCOL = "\033[0m";

inline constexpr std::size_t SEPARATOR_WIDTH    = 72;
inline constexpr std::size_t NUMBER_BUFFER_SIZE = 32;  // fits any integer or
                                                       // "%.4f" of a duration

using NumberBuffer = std::array<char, NUMBER_BUFFER_SIZE>;

// One past the last character, for std::to_chars. (std::to_address would need
// <memory>, which adds ~0.1 s to every test file's compile time.)
inline auto buffer_end(NumberBuffer& buffer) noexcept -> char* {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  return buffer.data() + buffer.size();
}

inline void write(std::FILE* out, std::string_view text) noexcept {
  std::fwrite(text.data(), 1, text.size(), out);
}

inline void write(std::FILE* out, std::integral auto value) noexcept {
  NumberBuffer buffer{};
  const auto result = std::to_chars(buffer.data(), buffer_end(buffer), value);
  write(out, std::string_view(buffer.data(), result.ptr));
}

// print(stdout, "Running ", count, " test(s)\n"): strings and integers only.
template <typename... Args>
inline void print(std::FILE* out, const Args&... args) noexcept {
  // String literals intentionally decay to const char* -> std::string_view.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
  (write(out, args), ...);
}

inline void write_spaces(std::FILE* out, std::size_t count) noexcept {
  for (std::size_t i = 0; i < count; ++i) {
    std::fputc(' ', out);
  }
}

// Seconds with four decimals, right-aligned to at least Width characters.
template <std::size_t Width = 0>
inline void write_seconds(std::FILE* out, double seconds) noexcept {
  constexpr int DECIMALS = 4;
  NumberBuffer buffer{};
  const auto result = std::to_chars(buffer.data(), buffer_end(buffer), seconds,
                                    std::chars_format::fixed, DECIMALS);
  const auto text   = std::string_view(buffer.data(), result.ptr);
  if (text.size() < Width) {
    write_spaces(out, Width - text.size());
  }
  print(out, text, "s");
}

inline auto seconds_now() noexcept -> double {
  constexpr double NANOSECONDS_PER_SECOND = 1e9;
  std::timespec now{};
  std::timespec_get(&now, TIME_UTC);
  return static_cast<double>(now.tv_sec) +
         (static_cast<double>(now.tv_nsec) / NANOSECONDS_PER_SECOND);
}

inline auto run_test(const TestCase& test_case, OutputMode output,
                     std::size_t max_name_length) -> bool {
  const auto started_at = seconds_now();

  const auto print_timing = [&] -> void {
    if (output == OutputMode::TIMING) {
      constexpr std::size_t TIMING_WIDTH = 7;
      write_seconds<TIMING_WIDTH>(stdout, seconds_now() - started_at);
      write(stdout, " | ");
    }
  };

  const auto print_name_if_not_verbose = [&] -> void {
    if (output < OutputMode::VERBOSE) {
      print(stdout, test_case.name, " ... ");
    }
  };

  if (output >= OutputMode::VERBOSE) {
    write(stdout, test_case.name);
    write_spaces(stdout, max_name_length - test_case.name.size());
    write(stdout, " | ");
  }

  std::optional<AssertionFailure> failure;
  try {
    test_case.function();
  } catch (const AssertionFailure& caught) {
    failure = caught;
  }

  if (failure.has_value() != test_case.expected_to_pass) {
    print_timing();
    if (output >= OutputMode::VERBOSE) {
      print(stdout, GREEN,
            test_case.expected_to_pass ? "PASS" : "PASS (failed as expected)",
            NOCOL, "\n");
    }
    return true;
  }

  print_name_if_not_verbose();
  if (failure) {
    // Report the assertion's location, in the compiler's "file:line:col:" form.
    print(stdout, RED, "FAIL", NOCOL, "\n");
    print(stderr, failure->where.file_name(), ":", failure->where.line(), ":",
          failure->where.column(), ": ", failure->what(), "\n");
  } else {
    // A must-fail test that passed has no assertion location; use the test's.
    print(stdout, RED, "PASSED - It shouldn't have!", NOCOL, "\n");
    print(stderr, test_case.location.file_name(), ":",
          test_case.location.line(), ": test was expected to fail\n");
  }
  return false;
}

inline void Runner::add(std::span<const TestCase> tests) noexcept {
  for (const auto& test_case : tests) {
    get().tests_.push_back(&test_case);
  }
}

inline auto Runner::run(const Parameters& parameters) -> std::size_t {
  return get().run_tests(parameters);
}

inline auto Runner::get() noexcept -> Runner& {
  static Runner runner;
  return runner;
}

inline void print_separator() {
  print(stdout, std::string(SEPARATOR_WIDTH, '-'), "\n");
}

struct Results {
  std::size_t total  = 0;
  std::size_t passed = 0;
  std::size_t failed = 0;
  double seconds     = 0.0;

  [[nodiscard]] auto skipped() const -> std::size_t {
    return total - passed - failed;
  }
};

inline void print_summary(const Parameters& parameters,
                          const Results& results) {
  const OutputMode mode = parameters.output_mode;

  if (mode >= OutputMode::VERBOSE) {
    print_separator();
  }

  if (mode != OutputMode::QUIET and results.passed == results.total) {
    print(stdout, "All done. ", results.passed, " test(s) passed.\n");
  }

  if (results.failed != 0 or
      (results.skipped() != 0 and mode != OutputMode::QUIET)) {
    print(stdout, results.passed, " tests passed, ", results.failed, " failed");
    if (results.skipped() != 0) {
      print(stdout, " (", results.skipped(), " skipped)");
    }
    write(stdout, "\n");
  }

  if (mode == OutputMode::TIMING) {
    write(stdout, "Tests completed in ");
    write_seconds(stdout, results.seconds);
    write(stdout, ".\n");
  }
}

inline auto Runner::run_tests(const Parameters& parameters) const
    -> std::size_t {
  if (parameters.output_mode >= OutputMode::VERBOSE) {
    if (parameters.test_name.empty()) {
      print(stdout, "Running ", tests_.size(), " test(s) ...\n");
    } else {
      print(stdout, "Running tests matching '", parameters.test_name,
            "' ...\n");
    }
    print_separator();
  }

  std::size_t max_name_length = 0;
  for (const auto* test_case : tests_) {
    max_name_length = std::max(max_name_length, test_case->name.size());
  }

  Results results{.total = tests_.size()};
  const auto started_at = seconds_now();

  for (const auto* test_case : tests_) {
    if (not test_case->name.starts_with(parameters.test_name)) {
      continue;
    }
    if (run_test(*test_case, parameters.output_mode, max_name_length)) {
      ++results.passed;
    } else {
      ++results.failed;
      if (parameters.on_error == OnError::FAIL) {
        break;
      }
    }
  }

  results.seconds = seconds_now() - started_at;

  if (!parameters.test_name.empty() and results.skipped() == results.total) {
    print(stderr, "No test matching '", parameters.test_name, "' found.\n");
    return 1;
  }

  print_summary(parameters, results);
  return results.failed;
}

inline void usage(std::string_view program) {
  print(stdout, "Usage: ", program,
        " [-v] [-q] [-c] [-1 <test_name>] [-h]\n\n"
        "  -1  Run single test case <test_name>\n"
        "  -c  Continue after a test fails\n"
        "  -v  Verbose output; lists all test results\n"
        "  -t  Verbose output with timing for each test\n"
        "  -q  Quiet mode; only reports failures\n\n"
        "      Default output mode is 'compact', which reports test\n"
        "      statistics. Use -q for less detail and -v for more.\n\n");
}

}  // namespace testrunner::detail

namespace testrunner {

// Parses the command line and runs the registered tests. Returns the process
// exit code: 0 when every test passed. A test binary's main() is just:
//
//   auto main(int argc, char* argv[]) -> int {
//     return testrunner::run(argc, argv);
//   }
inline auto run(int argc, char** argv) -> int {
  try {
    const auto args    = std::span(argv, static_cast<std::size_t>(argc));
    const auto program = args.empty() ? std::string_view{"test"}
                                      : std::string_view{args.front()};
    auto parameters    = Parameters{};

    const auto flags = args.empty() ? args : args.subspan(1);
    for (auto flag_it = flags.begin(); flag_it != flags.end(); ++flag_it) {
      const auto flag = std::string_view{*flag_it};
      if (flag == "-v") {
        parameters.output_mode = OutputMode::VERBOSE;

      } else if (flag == "-t") {
        parameters.output_mode = OutputMode::TIMING;

      } else if (flag == "-q") {
        parameters.output_mode = OutputMode::QUIET;

      } else if (flag == "-c") {
        parameters.on_error = OnError::CONTINUE;

      } else if (flag == "-1") {
        if (++flag_it == flags.end()) {
          detail::print(stderr, "Must specify test name for '-1' flag.\n\n");
          detail::usage(program);
          return 1;
        }
        parameters.test_name = std::string_view{*flag_it};

      } else {
        detail::usage(program);
        return 2;
      }
    }

    return (detail::Runner::run(parameters) == 0 ? 0 : 1);
  } catch (const std::exception& exception) {
    detail::print(stderr, exception.what(), "\n");
    return 3;
  }
}

}  // namespace testrunner

#endif  // TESTRUNNER_TESTRUNNER_HH

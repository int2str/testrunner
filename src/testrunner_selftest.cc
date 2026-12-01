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

// The self-test needs C++26 reflection. Without it (e.g. Clang 23) this file
// compiles to nothing and the test binary reports 0 tests.
#ifdef __cpp_impl_reflection

#include <array>
#include <concepts>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <print>  // std::print must not clash with detail::print via ADL
#include <source_location>
#include <stdexcept>
#include <string>
#include <vector>

#include "testrunner/testrunner.hh"

// NOLINTBEGIN(*-magic-numbers)
// clang-format does not understand C++26 annotations yet.
// clang-format off

namespace testrunner::selftest {

[[=test]] void assert_true_passes() { assert_true(true); }
[[=test_must_fail]] void assert_true_fails() { assert_true(false); }
[[=test_must_fail]] void assert_true_fails_with_message() {
  assert_true(false, "custom message");
}

[[=test]] void assert_false_passes() { assert_false(false); }
[[=test_must_fail]] void assert_false_fails() { assert_false(true); }

[[=test]] void expect_eq_passes() { expect_eq(42, 42); }
[[=test_must_fail]] void expect_eq_fails() { expect_eq('A', 'B'); }

[[=test]] void expect_ne_passes() { expect_ne(41, 42); }
[[=test_must_fail]] void expect_ne_fails() { expect_ne('A', 'A'); }

[[=test]] void expect_eq_string_literal_passes() {
  expect_eq(std::string{"abc"}, "abc");
  expect_eq("abc", std::string_view{"abc"});
  expect_ne(std::string{"abc"}, "abd");
}
[[=test_must_fail]] void expect_eq_string_literal_fails() {
  expect_eq(std::string{"abc"}, "abd");
}

// Still compile errors: two literals (char[N] == char[N] is ill-formed in
// C++26, so there is no silent address comparison), and unrelated types.
static_assert(not detail::ComparableWith<char[4], char[4]>);
static_assert(not detail::ComparableWith<int, std::string>);

[[=test]] void expect_throw_passes() {
  expect_throw([] { throw std::runtime_error("Forced throw"); });
}
[[=test]] void expect_throw_type_passes() {
  expect_throw<std::logic_error>([] { throw std::out_of_range("derived"); });
}
[[=test_must_fail]] void expect_throw_fails() {
  expect_throw([] {});
}
[[=test_must_fail]] void expect_throw_wrong_type_fails() {
  expect_throw<std::logic_error>([] { throw std::runtime_error("other"); });
}

[[=test]] void expect_approx_eq_float_passes() {
  expect_approx_eq(1.0F, 1.00005F);
}
[[=test_must_fail]] void expect_approx_eq_float_fails() {
  expect_approx_eq(1.0F, 2.0F);
}

[[=test]] void expect_approx_eq_double_passes() {
  expect_approx_eq(1.0, 1.00005);
}
[[=test_must_fail]] void expect_approx_eq_double_fails() {
  expect_approx_eq(1.0, 2.0);
}

[[=test_must_fail]] void forced_fail() { fail("Forced fail"); }

// --- Failure messages -------------------------------------------------------

// The message of the AssertionFailure that `body` throws.
auto failure_message(std::invocable auto body) -> std::string {
  try {
    body();
  } catch (const AssertionFailure& failure) {
    return failure.what();
  }
  fail("expected an assertion failure");
}

[[=test]] void expect_eq_message_shows_both_sides() {
  expect_eq(failure_message([] { expect_eq(2 + 2, 5); }),
            std::string{"expect_eq: values differ\n  lhs: 4\n  rhs: 5"});
}

[[=test]] void expect_eq_custom_message_keeps_values() {
  expect_eq(failure_message([] { expect_eq(1, 2, "sum"); }),
            std::string{"sum\n  lhs: 1\n  rhs: 2"});
}

[[=test]] void expect_ne_message_shows_both_sides() {
  expect_eq(failure_message([] { expect_ne(std::string{"a"}, "a"); }),
            std::string{"expect_ne: values are equal\n"
                        "  lhs: \"a\"\n  rhs: \"a\""});
}

[[=test]] void expect_approx_eq_message_shows_delta() {
  expect_eq(failure_message([] { expect_approx_eq(1.0, 2.0); }),
            std::string{"expect_approx_eq: difference exceeds epsilon\n"
                        "  first:   1\n  second:  2\n"
                        "  delta:   1\n  epsilon: 0.0001"});
}

[[=test_must_fail]] void expect_approx_eq_nan_fails() {
  expect_approx_eq(std::numeric_limits<double>::quiet_NaN(), 1.0);
}

// --- Printing values ----------------------------------------------------------

using detail::describe;

[[=test]] void prints_bools_and_numbers() {
  expect_eq(describe(true), std::string{"true"});
  expect_eq(describe(-42), std::string{"-42"});
  expect_eq(describe(42ULL), std::string{"42"});
  expect_eq(describe(0.1F), std::string{"0.1"});
  // Shortest round trip: values that differ must not print the same.
  expect_eq(describe(0.1 + 0.2), std::string{"0.30000000000000004"});
  expect_eq(describe(1e-5), std::string{"1e-05"});
}

[[=test]] void prints_chars_with_code() {
  expect_eq(describe('A'), std::string{"'A' (65)"});
  expect_eq(describe('\''), std::string{"'\\'' (39)"});
  expect_eq(describe('\x01'), std::string{"'\\x01' (1)"});
  expect_eq(describe(static_cast<unsigned char>(200)),
            std::string{"'\\xc8' (200)"});
  expect_eq(describe(static_cast<signed char>(-1)),
            std::string{"'\\xff' (-1)"});
  expect_eq(describe(u8'A'), std::string{"'A' (65)"});
  expect_eq(describe(U'A'), std::string{"U+0041"});
  expect_eq(describe(U'\U0001F600'), std::string{"U+1F600"});
}

[[=test]] void escapes_strings() {
  expect_eq(describe(std::string{"a\033[2Jb"}),
            std::string{"\"a\\x1b[2Jb\""});
  expect_eq(describe(std::string{"a\0b\n\"\\", 6}),
            std::string{"\"a\\0b\\n\\\"\\\\\""});
  expect_eq(describe(std::string_view{"caf\xc3\xa9"}),
            std::string{"\"caf\\xc3\\xa9\""});
}

[[=test]] void truncates_long_strings() {
  const std::string text(300, 'x');
  expect_eq(describe(text),
            '"' + std::string(256, 'x') + "\"... (300 bytes)");
}

[[=test]] void prints_char_arrays_within_bounds() {
  expect_eq(describe("abc"), std::string{"\"abc\""});
  const char unterminated[4] = {'a', 'b', 'c', 'd'};
  expect_eq(describe(unterminated), std::string{"\"abcd\""});
}

[[=test]] void prints_c_strings_with_address() {
  const char* null_string = nullptr;
  expect_eq(describe(null_string), std::string{"nullptr"});

  const char* text = "abc";
  const auto printed = describe(text);
  assert_true(printed.starts_with("0x") and printed.ends_with(" \"abc\""),
              printed);

  const std::string long_text(1000, 'y');
  assert_true(describe(long_text.c_str()).ends_with("y\"..."));
}

[[=test]] void prints_pointers() {
  expect_eq(describe(nullptr), std::string{"nullptr"});
  int* null_int = nullptr;
  expect_eq(describe(null_int), std::string{"nullptr"});
  int value = 0;
  assert_true(describe(&value).starts_with("0x"));

  // Not read through: volatile, and function pointers, print addresses only.
  char buffer[] = "abc";
  volatile char* volatile_text = buffer;
  assert_true(not describe(volatile_text).contains('"'));
  void (*function)() = &forced_fail;
  assert_true(describe(function).starts_with("0x"));
}

enum class Color : std::uint8_t { red, green };
enum Plain : char { first = 'a' };

[[=test]] void prints_enums_by_name() {
  expect_eq(describe(Color::green), std::string{"Color::green"});
  expect_eq(describe(static_cast<Color>(7)), std::string{"Color(7)"});
  expect_eq(describe(first), std::string{"Plain::first"});
  expect_eq(describe(static_cast<Plain>(1)), std::string{"Plain(1)"});
}

[[=test]] void prints_ranges() {
  expect_eq(describe(std::vector<int>{}), std::string{"[]"});
  expect_eq(describe(std::vector<int>{1, 2, 3}), std::string{"[1, 2, 3]"});
  expect_eq(describe(std::vector<std::string>{"a", "b"}),
            std::string{"[\"a\", \"b\"]"});
  expect_eq(describe(std::vector<bool>{true, false}),
            std::string{"[true, false]"});
  const int numbers[] = {4, 5};
  expect_eq(describe(numbers), std::string{"[4, 5]"});
}

[[=test]] void prints_optionals() {
  expect_eq(describe(std::nullopt), std::string{"std::nullopt"});
  expect_eq(describe(std::optional<int>{}), std::string{"std::nullopt"});
  expect_eq(describe(std::optional<int>{42}), std::string{"optional(42)"});
  expect_eq(describe(std::optional<std::string>{"hi"}),
            std::string{"optional(\"hi\")"});
  expect_eq(describe(std::optional<std::optional<int>>{std::optional<int>{}}),
            std::string{"optional(std::nullopt)"});
  expect_eq(describe(std::vector<std::optional<int>>{1, std::nullopt}),
            std::string{"[optional(1), std::nullopt]"});
  expect_eq(
      failure_message([] { expect_eq(std::optional<int>{42}, std::nullopt); }),
      std::string{"expect_eq: values differ\n"
                  "  lhs: optional(42)\n"
                  "  rhs: std::nullopt"});
}

[[=test]] void caps_ranges() {
  const std::vector<int> zeros(40, 0);
  std::string expected = "[";
  for (int i = 0; i < 32; ++i) {
    expected += "0, ";
  }
  expected += "...]";
  expect_eq(describe(zeros), expected);

  using V = std::vector<int>;
  const std::vector<std::vector<std::vector<std::vector<V>>>> deep{{{{{1}}}}};
  expect_eq(describe(deep), std::string{"[[[[[...]]]]]"});
}

// Iterating it yields itself, like std::filesystem::path.
struct SelfRange {
  [[nodiscard]] auto begin() const -> const SelfRange* { return this; }
  [[nodiscard]] auto end() const -> const SelfRange* { return this; }
};

struct Opaque {
  int value = 0;
  auto operator==(const Opaque&) const -> bool = default;
};

[[=test]] void unprintable_types_show_their_name() {
  expect_eq(describe(Opaque{}),
            std::string{"<unprintable testrunner::selftest::Opaque>"});
  expect_eq(describe(SelfRange{}),
            std::string{"<unprintable testrunner::selftest::SelfRange>"});
}

[[=test]] void unprintable_types_still_compare() {
  expect_eq(failure_message([] { expect_eq(Opaque{1}, Opaque{2}); }),
            std::string{"expect_eq: values differ\n"
                        "  lhs: <unprintable testrunner::selftest::Opaque>\n"
                        "  rhs: <unprintable testrunner::selftest::Opaque>"});
}

struct Point {
  int x = 0;
  int y = 0;
  auto operator==(const Point&) const -> bool = default;
};

void testrunner_print(std::string& out, const Point& point) {
  out += '(' + std::to_string(point.x) + ", " + std::to_string(point.y) + ')';
}

struct Explosive {
  auto operator==(const Explosive&) const -> bool { return false; }
};

void testrunner_print(std::string& out, const Explosive& /*unused*/) {
  out += "partial";
  throw std::runtime_error("printing failed");
}

[[=test]] void uses_user_printer() {
  expect_eq(describe(Point{1, 2}), std::string{"(1, 2)"});
  expect_eq(describe(std::vector<Point>{{3, 4}}), std::string{"[(3, 4)]"});
}

[[=test]] void throwing_printer_does_not_hide_failure() {
  expect_eq(failure_message([] { expect_eq(Explosive{}, Explosive{}); }),
            std::string{"expect_eq: values differ\n"
                        "  lhs: <exception while printing value>\n"
                        "  rhs: <exception while printing value>"});
}

// --- Runner exception handling ----------------------------------------------

class TempFile {
 public:
  TempFile() : file_(std::tmpfile()) {
    assert_true(file_ != nullptr, "std::tmpfile failed");
  }
  ~TempFile() {
    if (file_ != nullptr) {
      (void)std::fclose(file_);
    }
  }
  TempFile(const TempFile&)                    = delete;
  auto operator=(const TempFile&) -> TempFile& = delete;
  TempFile(TempFile&&)                         = delete;
  auto operator=(TempFile&&) -> TempFile&      = delete;

  [[nodiscard]] auto get() const -> std::FILE* { return file_; }

  [[nodiscard]] auto read_all() const -> std::string {
    std::rewind(file_);
    std::string contents;
    std::array<char, 256> buffer{};
    while (const std::size_t count =
               std::fread(buffer.data(), 1, buffer.size(), file_)) {
      contents.append(buffer.data(), count);
    }
    return contents;
  }

 private:
  std::FILE* file_ = nullptr;
};

struct RunOutput {
  bool passed = false;
  std::string out;
  std::string err;
};

auto run_isolated(const detail::TestCase& test_case, OutputMode mode)
    -> RunOutput {
  const TempFile out;
  const TempFile err;
  const bool passed = detail::run_test(test_case, mode, test_case.name.size(),
                                       {.out = out.get(), .err = err.get()});
  return {.passed = passed, .out = out.read_all(), .err = err.read_all()};
}

[[=test]] void unhandled_std_exception_fails_test() {
  const detail::TestCase test_case{
      .name             = "suite::throws_std",
      .location         = std::source_location::current(),
      .expected_to_pass = true,
      .function         = [] { throw std::out_of_range("bad index"); },
  };

  const auto compact = run_isolated(test_case, OutputMode::COMPACT);
  assert_false(compact.passed);
  assert_true(compact.out.starts_with("suite::throws_std ... "), compact.out);
  assert_true(compact.out.contains("FAIL") and compact.out.ends_with('\n'),
              compact.out);
  assert_true(compact.err.contains("unhandled exception: bad index"),
              compact.err);

  const auto verbose = run_isolated(test_case, OutputMode::VERBOSE);
  assert_false(verbose.passed);
  assert_true(verbose.out.starts_with("suite::throws_std | "), verbose.out);
  assert_true(verbose.out.contains("FAIL") and verbose.out.ends_with('\n'),
              verbose.out);
  assert_true(verbose.err.contains("unhandled exception: bad index"),
              verbose.err);
}

[[=test]] void unhandled_non_std_exception_fails_test() {
  const detail::TestCase test_case{
      .name             = "suite::throws_int",
      .location         = std::source_location::current(),
      .expected_to_pass = true,
      .function         = [] { throw 42; },
  };

  const auto result = run_isolated(test_case, OutputMode::COMPACT);
  assert_false(result.passed);
  assert_true(result.out.starts_with("suite::throws_int ... "), result.out);
  assert_true(result.out.contains("FAIL") and result.out.ends_with('\n'),
              result.out);
  assert_true(result.err.contains("unhandled non-std::exception"), result.err);
}

[[=test]] void unhandled_exception_fails_must_fail_test() {
  const detail::TestCase test_case{
      .name             = "suite::must_fail_throws_std",
      .location         = std::source_location::current(),
      .expected_to_pass = false,
      .function         = [] { throw std::runtime_error("unexpected"); },
  };

  const auto result = run_isolated(test_case, OutputMode::VERBOSE);
  assert_false(result.passed);
  assert_true(result.out.contains("FAIL") and result.out.ends_with('\n'),
              result.out);
  assert_true(result.err.contains("unhandled exception: unexpected"),
              result.err);
}

consteval { register_tests(); }

}  // namespace testrunner::selftest

// clang-format on
// NOLINTEND(*-magic-numbers)

#endif  // __cpp_impl_reflection

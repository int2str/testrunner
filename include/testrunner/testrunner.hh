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
#include <initializer_list>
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

inline constexpr std::size_t NUMBER_BUFFER_SIZE = 32;  // fits any integer,
                                                       // shortest float or
                                                       // "%.4f" of a duration

using NumberBuffer = std::array<char, NUMBER_BUFFER_SIZE>;

// One past the last character, for std::to_chars. (std::to_address would need
// <memory>, which adds ~0.1 s to every test file's compile time.)
inline auto buffer_end(NumberBuffer& buffer) noexcept -> char* {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  return buffer.data() + buffer.size();
}

}  // namespace testrunner::detail

// ---------------------------------------------------------------------------
// Value printing, for assertion failure messages. It runs only when an
// assertion fails, and never stops a comparison from compiling: a type it
// cannot print comes out as <unprintable T>. To print your own type, declare
// this next to it (it is found by argument-dependent lookup):
//
//   void testrunner_print(std::string& out, const Point& point);
//
// Printing is defensive: strings are escaped (no raw control characters or
// non-ASCII bytes reach the terminal) and truncated, ranges are capped, and an
// exception thrown while printing is replaced by a placeholder.
// ---------------------------------------------------------------------------

namespace testrunner::detail {

inline constexpr std::size_t MAX_PRINTED_CHARS    = 256;  // per string
inline constexpr std::size_t MAX_PRINTED_ELEMENTS = 32;   // per range
inline constexpr int MAX_PRINT_DEPTH              = 4;    // nested ranges

template <typename T>
concept Char = std::same_as<T, char> or std::same_as<T, signed char> or
               std::same_as<T, unsigned char> or std::same_as<T, char8_t>;

template <typename T>
concept WideChar = std::same_as<T, wchar_t> or std::same_as<T, char16_t> or
                   std::same_as<T, char32_t>;

template <typename T>
concept UserPrintable = requires(std::string& out, const T& value) {
  testrunner_print(out, value);
};

template <typename T>
inline constexpr bool is_optional = false;

template <typename T>
inline constexpr bool is_optional<std::optional<T>> = true;

template <typename T>
concept Optional = is_optional<std::remove_cv_t<T>>;

template <typename T>
concept Iterable = requires(const T& range) {
  std::begin(range);
  std::end(range);
};

template <typename T>
using element_t =
    std::remove_cvref_t<decltype(*std::begin(std::declval<const T&>()))>;

// A range whose elements are the range type itself (std::filesystem::path)
// would recurse forever; such types are not printed as ranges.
template <typename T>
concept PrintableRange =
    Iterable<T> and not std::same_as<element_t<T>, std::remove_cv_t<T>>;

template <typename T>
inline void append_number(std::string& out, T value) {
  NumberBuffer buffer{};
  std::to_chars_result result{};
  if constexpr (std::floating_point<T>) {
    result = std::to_chars(buffer.data(), buffer_end(buffer), value,
                           std::chars_format::general);
  } else {
    result = std::to_chars(buffer.data(), buffer_end(buffer), value);
  }
  if (result.ec == std::errc{}) {
    out.append(buffer.data(), result.ptr);
  } else {
    out += '?';
  }
}

enum class HexCase : uint8_t { LOWER, UPPER };

// At least MinDigits hex digits, zero-padded.
template <std::size_t MinDigits, HexCase Case = HexCase::LOWER>
inline void append_hex(std::string& out, std::uintmax_t value) {
  constexpr int HEX = 16;
  NumberBuffer buffer{};
  const auto result =
      std::to_chars(buffer.data(), buffer_end(buffer), value, HEX);
  const auto digits = std::string_view(buffer.data(), result.ptr);
  if (digits.size() < MinDigits) {
    out.append(MinDigits - digits.size(), '0');
  }
  for (const char digit : digits) {
    const bool letter = digit >= 'a' and digit <= 'f';
    out += (Case == HexCase::UPPER and letter)
               ? static_cast<char>(digit - 'a' + 'A')
               : digit;
  }
}

// One character, as it would be written inside `quote`s in C++ source.
inline void append_escaped(std::string& out, char character, char quote) {
  constexpr unsigned char FIRST_PRINTABLE = 0x20;
  constexpr unsigned char LAST_PRINTABLE  = 0x7e;
  switch (character) {
    case '\\':
      out += "\\\\";
      return;
    case '\n':
      out += "\\n";
      return;
    case '\r':
      out += "\\r";
      return;
    case '\t':
      out += "\\t";
      return;
    case '\0':
      out += "\\0";
      return;
    default:
      break;
  }
  const auto byte = static_cast<unsigned char>(character);
  if (character == quote) {
    out += '\\';
    out += character;
  } else if (byte >= FIRST_PRINTABLE and byte <= LAST_PRINTABLE) {
    out += character;
  } else {
    out += "\\x";
    append_hex<2>(out, byte);
  }
}

// "text", escaped. Longer text is cut at MAX_PRINTED_CHARS and followed by its
// full size, or by just "..." when the size isn't known (C strings).
inline void append_quoted(std::string& out, std::string_view text,
                          bool size_known = true) {
  out += '"';
  for (const char character : text.substr(0, MAX_PRINTED_CHARS)) {
    append_escaped(out, character, '"');
  }
  out += '"';
  if (text.size() > MAX_PRINTED_CHARS) {
    out += "...";
    if (size_known) {
      out += " (";
      append_number(out, text.size());
      out += " bytes)";
    }
  }
}

// Reads at most MAX_PRINTED_CHARS + 1 characters, so a string that is missing
// its terminator is not followed far.
inline void append_c_string(std::string& out, const char* text) {
  std::size_t length = 0;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  while (length <= MAX_PRINTED_CHARS and text[length] != '\0') {
    ++length;
  }
  append_quoted(out, std::string_view(text, length), false);
}

// 0x7ffe..., followed by the text for a C string. nullptr when null.
template <typename Pointer>
inline void append_pointer(std::string& out, Pointer pointer) {
  if (pointer == nullptr) {
    out += "nullptr";
    return;
  }
  constexpr std::size_t MIN_DIGITS = 4;
  out += "0x";
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  append_hex<MIN_DIGITS>(out, reinterpret_cast<std::uintptr_t>(pointer));
  if constexpr (std::same_as<
                    std::remove_const_t<std::remove_pointer_t<Pointer>>,
                    char>) {
    // expect_eq compares C strings by address; show the text as well.
    out += ' ';
    append_c_string(out, pointer);
  }
}

template <typename T>
inline void append_enum(std::string& out, T value);

template <typename T>
inline void append_unprintable(std::string& out);

template <int Depth, typename T>
inline void append_value(std::string& out, const T& value);

template <int Depth, typename T>
inline void append_range(std::string& out, const T& range) {
  if constexpr (Depth >= MAX_PRINT_DEPTH) {
    out += "[...]";
    return;
  }
  out += '[';
  std::size_t count = 0;
  for (const auto& element : range) {
    if (count != 0) {
      out += ", ";
    }
    if (count == MAX_PRINTED_ELEMENTS) {
      out += "...";  // not counted: the range may be long or endless
      break;
    }
    append_value<Depth + 1>(out, element);
    ++count;
  }
  out += ']';
}

template <int Depth, typename T>
inline void append_value(std::string& out, const T& value) {
  using Element = std::remove_cv_t<std::remove_extent_t<T>>;

  if constexpr (UserPrintable<T>) {
    testrunner_print(out, value);
  } else if constexpr (std::same_as<T, bool>) {
    out += value ? "true" : "false";
  } else if constexpr (Char<T>) {
    out += '\'';
    append_escaped(out, static_cast<char>(value), '\'');
    out += "' (";
    append_number(out, +value);
    out += ')';
  } else if constexpr (WideChar<T>) {
    out += "U+";
    append_hex<4, HexCase::UPPER>(out, static_cast<std::uint32_t>(value));
  } else if constexpr (std::integral<T> or std::floating_point<T>) {
    append_number(out, value);
  } else if constexpr (std::is_enum_v<T>) {
    append_enum(out, value);
  } else if constexpr (std::is_null_pointer_v<T>) {
    out += "nullptr";
  } else if constexpr (std::same_as<std::remove_cv_t<T>, std::nullopt_t>) {
    out += "std::nullopt";
  } else if constexpr (Optional<T>) {
    // C++26 makes std::optional a range; handle it before PrintableRange.
    if (value.has_value()) {
      out += "optional(";
      append_value<Depth>(out, *value);
      out += ')';
    } else {
      out += "std::nullopt";
    }
  } else if constexpr (std::is_array_v<T> and std::same_as<Element, char>) {
    // Bounded by the array: it need not be terminated.
    const auto* const end = std::find(std::begin(value), std::end(value), '\0');
    append_quoted(out, std::string_view(std::begin(value), end));
  } else if constexpr (std::is_pointer_v<T>) {
    append_pointer(out, value);
  } else if constexpr (std::convertible_to<const T&, std::string_view>) {
    append_quoted(out, std::string_view(value));
  } else if constexpr (PrintableRange<T>) {
    append_range<Depth>(out, value);
  } else {
    append_unprintable<T>(out);
  }
}

// The value as text for a failure message. Never throws for the value's sake:
// if printing it throws, the text is a placeholder instead.
template <typename T>
inline auto describe(const T& value) -> std::string {
  std::string text;
  try {
    append_value<0>(text, value);
  } catch (...) {
    text = "<exception while printing value>";
  }
  return text;
}

// What expect_eq and expect_ne need: `lhs == rhs`, usable as a bool. Unlike
// std::equality_comparable_with this does not require each side to compare
// with itself, which rules out string literals: char[N] == char[N] is
// ill-formed in C++26, so expect_eq(text, "literal") would not compile.
template <typename A, typename B>
concept ComparableWith = requires(const A& lhs, const B& rhs) {
  { lhs == rhs } -> std::convertible_to<bool>;
};

struct LabeledValue {
  std::string_view label;
  std::string text;
};

// message, then one "  label: value" line per value.
[[noreturn]] inline void throw_failure(
    std::string_view message, std::initializer_list<LabeledValue> values,
    std::source_location location) {
  std::string text{message};
  for (const auto& value : values) {
    text += "\n  ";
    text += value.label;
    text += value.text;
  }
  throw AssertionFailure(text, location);
}

}  // namespace testrunner::detail

#ifdef __cpp_impl_reflection

// clang-format does not understand C++26 reflection yet.
// clang-format off

namespace testrunner::detail {

template <typename T>
inline constexpr std::string_view type_name =
    std::define_static_string(display_string_of(^^T));

template <typename T>
inline constexpr std::string_view enum_name =
    has_identifier(^^T) ? std::define_static_string(identifier_of(^^T)) : "";

template <typename T>
inline constexpr auto enumerators =
    std::define_static_array(enumerators_of(^^T));

// Color::green, or Color(7) for a value without an enumerator.
template <typename T>
inline void append_enum(std::string& out, T value) {
  template for (constexpr auto enumerator : enumerators<T>) {
    if (value == [:enumerator:]) {
      constexpr std::string_view name =
          std::define_static_string(identifier_of(enumerator));
      if (not enum_name<T>.empty()) {
        out += enum_name<T>;
        out += "::";
      }
      out += name;
      return;
    }
  }
  out += enum_name<T>;
  out += '(';
  append_number(out, +std::to_underlying(value));
  out += ')';
}

template <typename T>
inline void append_unprintable(std::string& out) {
  out += "<unprintable ";
  out += type_name<T>;
  out += '>';
}

}  // namespace testrunner::detail

// clang-format on

#else  // no reflection: no names

namespace testrunner::detail {

template <typename T>
inline void append_enum(std::string& out, T value) {
  append_number(out, +std::to_underlying(value));
}

template <typename T>
inline void append_unprintable(std::string& out) {
  out += "<unprintable>";
}

}  // namespace testrunner::detail

#endif  // __cpp_impl_reflection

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
  requires detail::ComparableWith<A, B>
inline void expect_eq(
    const A& lhs, const B& rhs,
    std::string_view message      = "expect_eq: values differ",
    std::source_location location = std::source_location::current()) {
  if (!(lhs == rhs)) {
    detail::throw_failure(message,
                          {
                              {.label = "lhs: ", .text = detail::describe(lhs)},
                              {.label = "rhs: ", .text = detail::describe(rhs)},
                          },
                          location);
  }
}

template <typename A, typename B>
  requires detail::ComparableWith<A, B>
inline void expect_ne(
    const A& lhs, const B& rhs,
    std::string_view message      = "expect_ne: values are equal",
    std::source_location location = std::source_location::current()) {
  if (lhs == rhs) {
    detail::throw_failure(message,
                          {
                              {.label = "lhs: ", .text = detail::describe(lhs)},
                              {.label = "rhs: ", .text = detail::describe(rhs)},
                          },
                          location);
  }
}

template <std::floating_point T>
inline void expect_approx_eq(
    // NOLINTNEXTLINE(*-magic-numbers,bugprone-easily-swappable-parameters)
    T first, T second, T epsilon = static_cast<T>(0.0001),
    std::string_view message = "expect_approx_eq: difference exceeds epsilon",
    std::source_location location = std::source_location::current()) {
  const T delta = (first > second) ? (first - second) : (second - first);
  // !(delta <= epsilon) so that a NaN on either side fails.
  if (!(delta <= epsilon)) {
    detail::throw_failure(
        message,
        {
            {.label = "first:   ", .text = detail::describe(first)},
            {.label = "second:  ", .text = detail::describe(second)},
            {.label = "delta:   ", .text = detail::describe(delta)},
            {.label = "epsilon: ", .text = detail::describe(epsilon)},
        },
        location);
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
    constexpr bool has_single_annotation =
        annotations_of_with_type(function, ^^TestAnnotation).size() == 1;
    static_assert(has_single_annotation,
                  std::string_view{std::define_static_string(
                      "testrunner: a test must have only one [[=test]] or "
                      "[[=test_must_fail]] annotation: " +
                      qualified_name(function))});
    if constexpr (is_void_function and has_single_annotation) {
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

inline constexpr std::size_t SEPARATOR_WIDTH = 72;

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
  detail::print(out, text, "s");
}

inline auto seconds_now() noexcept -> double {
  constexpr double NANOSECONDS_PER_SECOND = 1e9;
  std::timespec now{};
  std::timespec_get(&now, TIME_UTC);
  return static_cast<double>(now.tv_sec) +
         (static_cast<double>(now.tv_nsec) / NANOSECONDS_PER_SECOND);
}

struct OutputStreams {
  std::FILE* out = stdout;
  std::FILE* err = stderr;
};

inline auto run_test(const TestCase& test_case, OutputMode output,
                     std::size_t max_name_length,
                     OutputStreams streams = {}) -> bool {
  const auto started_at = seconds_now();

  const auto print_timing = [&] -> void {
    if (output == OutputMode::TIMING) {
      constexpr std::size_t TIMING_WIDTH = 7;
      write_seconds<TIMING_WIDTH>(streams.out, seconds_now() - started_at);
      write(streams.out, " | ");
    }
  };

  const auto print_name_if_not_verbose = [&] -> void {
    if (output < OutputMode::VERBOSE) {
      detail::print(streams.out, test_case.name, " ... ");
    }
  };

  const auto report_unexpected = [&](std::string_view prefix,
                                     std::string_view detail = {}) -> bool {
    print_name_if_not_verbose();
    detail::print(streams.out, RED, "FAIL", NOCOL, "\n");
    detail::print(streams.err, test_case.location.file_name(), ":",
                  test_case.location.line(), ": ", prefix, detail, "\n");
    return false;
  };

  if (output >= OutputMode::VERBOSE) {
    write(streams.out, test_case.name);
    write_spaces(streams.out, max_name_length - test_case.name.size());
    write(streams.out, " | ");
  }

  std::optional<AssertionFailure> failure;
  try {
    test_case.function();
  } catch (const AssertionFailure& caught) {
    failure = caught;
  } catch (const std::exception& caught) {
    return report_unexpected("unhandled exception: ", caught.what());
  } catch (...) {
    return report_unexpected("unhandled non-std::exception");
  }

  if (failure.has_value() != test_case.expected_to_pass) {
    print_timing();
    if (output >= OutputMode::VERBOSE) {
      detail::print(
          streams.out, GREEN,
          test_case.expected_to_pass ? "PASS" : "PASS (failed as expected)",
          NOCOL, "\n");
    }
    return true;
  }

  print_name_if_not_verbose();
  if (failure) {
    // Report the assertion's location, in the compiler's "file:line:col:" form.
    detail::print(streams.out, RED, "FAIL", NOCOL, "\n");
    detail::print(streams.err, failure->where.file_name(), ":",
                  failure->where.line(), ":", failure->where.column(), ": ",
                  failure->what(), "\n");
  } else {
    // A must-fail test that passed has no assertion location; use the test's.
    detail::print(streams.out, RED, "PASSED - It shouldn't have!", NOCOL, "\n");
    detail::print(streams.err, test_case.location.file_name(), ":",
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
  detail::print(stdout, std::string(SEPARATOR_WIDTH, '-'), "\n");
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
    detail::print(stdout, "All done. ", results.passed, " test(s) passed.\n");
  }

  if (results.failed != 0 or
      (results.skipped() != 0 and mode != OutputMode::QUIET)) {
    detail::print(stdout, results.passed, " tests passed, ", results.failed,
                  " failed");
    if (results.skipped() != 0) {
      detail::print(stdout, " (", results.skipped(), " skipped)");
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
      detail::print(stdout, "Running ", tests_.size(), " test(s) ...\n");
    } else {
      detail::print(stdout, "Running tests matching '", parameters.test_name,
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
    detail::print(stderr, "No test matching '", parameters.test_name,
                  "' found.\n");
    return 1;
  }

  print_summary(parameters, results);
  return results.failed;
}

inline void usage(std::string_view program, std::FILE* out = stdout) {
  detail::print(
      out, "Usage: ", program,
      " [-v] [-t] [-q] [-c] [-1 <test_name>] [-h]\n\n"
      "  -1  Run only tests whose name starts with <test_name>\n"
      "  -c  Continue after a test fails\n"
      "  -v  Verbose output; lists all test results\n"
      "  -t  Verbose output with timing for each test\n"
      "  -q  Quiet mode; only reports failures\n"
      "  -h  Show this help message\n\n"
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
          detail::usage(program, stderr);
          return 1;
        }
        parameters.test_name = std::string_view{*flag_it};

      } else if (flag == "-h") {
        detail::usage(program);
        return 0;

      } else {
        detail::usage(program, stderr);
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

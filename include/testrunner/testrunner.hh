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

#ifndef TESTRUNNER_CORE_H
#define TESTRUNNER_CORE_H

#include <concepts>
#include <cstdint>
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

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

};  // namespace testrunner

namespace testrunner::detail {

class Test {
 public:
  Test(std::string_view name, std::source_location location,
       bool expected_to_pass) noexcept;
  virtual ~Test() = default;

  Test(const Test&)                     = delete;
  Test(Test&&)                          = delete;
  auto operator=(const Test&) -> Test&  = delete;
  auto operator=(const Test&&) -> Test& = delete;

  [[nodiscard]] auto run(OutputMode output, size_t max_name_length) const
      -> bool;

  [[nodiscard]] auto name() const -> std::string_view;

 protected:
  virtual void run_internal() const = 0;

 private:
  const std::string_view name_;
  const std::source_location location_;
  const bool expected_to_pass_;
};

class Runner {
 public:
  static void add(const Test* p_test) noexcept;
  static auto run(const Parameters& parameters) -> size_t;
  static auto get() noexcept -> Runner&;

  [[nodiscard]] auto runTests(const Parameters& parameters) const -> size_t;

 private:
  Runner() = default;
  std::vector<const Test*> tests_;
};

}  // namespace testrunner::detail

namespace testrunner {

// ---------------------------------------------------------------------------
// Assertion functions (formerly macros)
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

[[noreturn]] inline void fail(
    std::string_view message,
    std::source_location location = std::source_location::current()) {
  throw AssertionFailure(message, location);
}

// ---------------------------------------------------------------------------
// TEST / TEST_MUST_FAIL — these two must remain macros because they inject a
// struct definition and a static instance into the translation unit, which
// cannot be done with templates or functions.
// ---------------------------------------------------------------------------
// NOLINTBEGIN(cppcoreguidelines-macro-usage)

#define TEST(NAME)                                                         \
  namespace {                                                              \
  struct NAME : testrunner::detail::Test {                                 \
    NAME() noexcept : Test(#NAME, std::source_location::current(), true) { \
      testrunner::detail::Runner::add(this);                               \
    }                                                                      \
                                                                           \
   protected:                                                              \
    void run_internal() const override;                                    \
  };                                                                       \
  const NAME _instance_of_##NAME;                                          \
  }                                                                        \
  void NAME::run_internal() const

#define TEST_MUST_FAIL(NAME)                                                \
  namespace {                                                               \
  struct NAME : testrunner::detail::Test {                                  \
    NAME() noexcept : Test(#NAME, std::source_location::current(), false) { \
      testrunner::detail::Runner::add(this);                                \
    }                                                                       \
                                                                            \
   protected:                                                               \
    void run_internal() const override;                                     \
  };                                                                        \
  const NAME _instance_of_##NAME;                                           \
  }                                                                         \
  void NAME::run_internal() const

// EXPECT_THROW must stay a macro: the statement `st` must be wrapped in a
// try/catch at the call site — it cannot be passed to a function without a
// lambda, which would silently change semantics for statements that capture
// local variables or use break/continue/return.
#define EXPECT_THROW(st)                           \
  {                                                \
    bool did_throw = false;                        \
    try {                                          \
      st;                                          \
    } catch (...) {                                \
      did_throw = true;                            \
    }                                              \
    if (!did_throw)                                \
      throw testrunner::AssertionFailure(          \
          "EXPECT_THROW: statement did not throw", \
          std::source_location::current());        \
  }

// NOLINTEND(cppcoreguidelines-macro-usage)

}  // namespace testrunner

#endif  // TESTRUNNER_CORE_H

// TestRunner - A simple C++ unit test framework
// Copyright (C) 2020-2024 Andre Eisenbach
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

#include "testrunner/testrunner.hh"

#include <algorithm>
#include <chrono>
#include <cstddef>  // IWYU pragma: keep; For size_t
#include <optional>
#include <print>
#include <ranges>
#include <source_location>
#include <string>
#include <string_view>

namespace TestRunner::detail {

using namespace std::literals;

constexpr auto GREEN = "\033[32m"sv;
constexpr auto RED   = "\033[31m"sv;
constexpr auto NOCOL = "\033[0m"sv;

constexpr auto SEPARATOR_WIDTH = 72U;

Test::Test(std::string_view name, std::source_location location,
           bool expected_to_pass) noexcept
    : name_(name), location_(location), expected_to_pass_(expected_to_pass) {}

[[nodiscard]] auto Test::run(OutputMode output, size_t max_name_length) const
    -> bool {
  using clock = std::chrono::high_resolution_clock;

  const auto print_timing = [&, test_started_at = clock::now()] -> void {
    if (output == OutputMode::TIMING) {
      const auto elapsed =
          std::chrono::duration<double>(clock::now() - test_started_at);
      std::print("{:7.4F}s | ", elapsed.count());
    }
  };

  const auto print_name_if_not_verbose = [&] -> void {
    if (output < OutputMode::VERBOSE) std::print("{} ... ", name_);
  };

  if (output >= OutputMode::VERBOSE) {
    std::print("{}{} | ", name_,
               std::string(max_name_length - name_.length(), ' '));
  }

  std::optional<AssertionFailure> failure;
  try {
    run_internal();
  } catch (const AssertionFailure& caught) {
    failure = caught;
  }

  if (failure.has_value() != expected_to_pass_) {
    print_timing();
    if (output >= OutputMode::VERBOSE) {
      std::println("{}{}{}", GREEN,
                   expected_to_pass_ ? "PASS" : "PASS (failed as expected)",
                   NOCOL);
    }
    return true;
  }

  print_name_if_not_verbose();
  if (failure) {
    // Report the assertion's location, in the compiler's "file:line:col:" form.
    std::println("{}FAIL{}", RED, NOCOL);
    std::println(stderr, "{}:{}:{}: {}", failure->where.file_name(),
                 failure->where.line(), failure->where.column(),
                 failure->what());
  } else {
    // A must-fail test that passed has no assertion location; use the test's.
    std::println("{}PASSED - It shouldn't have!{}", RED, NOCOL);
    std::println(stderr, "{}:{}: test was expected to fail",
                 location_.file_name(), location_.line());
  }
  return false;
}

[[nodiscard]] auto Test::name() const -> std::string_view { return name_; }

void Runner::add(const Test* p_test) noexcept {
  get().tests_.push_back(p_test);
}

auto Runner::run(const Parameters& parameters) -> size_t {
  return get().runTests(parameters);
}

auto Runner::get() noexcept -> Runner& {
  static Runner test_runner;
  return test_runner;
}

[[nodiscard]] auto Runner::runTests(const Parameters& parameters) const
    -> size_t {
  auto passed = size_t{};
  auto failed = size_t{};

  if (parameters.output_mode >= OutputMode::VERBOSE) {
    if (parameters.test_name.empty()) {
      std::println("Running {} test(s) ...", tests_.size());
    } else {
      std::println("Running tests matching '{}' ...", parameters.test_name);
    }
    std::println("{}", std::string(SEPARATOR_WIDTH, '-'));
  }

  const auto max_name_length =
      std::ranges::fold_left(tests_                                    //
                                 | std::views::transform(&Test::name)  //
                                 | std::views::transform(std::ranges::size),
                             size_t{}, std::ranges::max);

  using clock                 = std::chrono::high_resolution_clock;
  const auto tests_started_at = clock::now();

  const auto test_included = [&](const auto* test) -> bool {
    return (parameters.test_name.empty() or
            test->name().starts_with(parameters.test_name));
  };

  for (const auto* test : tests_ | std::views::filter(test_included)) {
    if (test->run(parameters.output_mode, max_name_length)) {
      ++passed;
    } else {
      ++failed;
      if (parameters.on_error == OnError::FAIL) break;
    }
  }

  const auto tests_finished_at = clock::now();

  const size_t skipped = tests_.size() - passed - failed;
  if (!parameters.test_name.empty() and skipped == tests_.size()) {
    std::println(stderr, "No test matching '{}' found.", parameters.test_name);
    return 1;
  }

  if (parameters.output_mode >= OutputMode::VERBOSE)
    std::println("{}", std::string(SEPARATOR_WIDTH, '-'));

  if (parameters.output_mode != OutputMode::QUIET and passed == tests_.size()) {
    std::println("All done. {} test(s) passed.", passed);
  }

  if (failed != 0 or
      (skipped != 0 and parameters.output_mode != OutputMode::QUIET)) {
    std::print("{} tests passed, {} failed", passed, failed);
    if (skipped != 0) std::print(" ({} skipped)", skipped);
    std::println("");
  }

  if (parameters.output_mode == OutputMode::TIMING) {
    const auto elapsed =
        std::chrono::duration<double>(tests_finished_at - tests_started_at);
    std::println("Tests completed in {:0.4F}s.", elapsed.count());
  }

  return failed;
}

}  // namespace TestRunner::detail

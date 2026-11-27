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

#include <stdexcept>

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

consteval { register_tests(); }

}  // namespace testrunner::selftest

// clang-format on
// NOLINTEND(*-magic-numbers)

#endif  // __cpp_impl_reflection

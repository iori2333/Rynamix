#pragma once

#include <cmath>
#include <format>
#include <source_location>
#include <stdexcept>
#include <string_view>

namespace test {
inline void expect(bool condition, std::string_view message,
                   std::source_location at = std::source_location::current()) {
  if (!condition) {
    throw std::runtime_error(
        std::format("{}:{}: {}", at.file_name(), at.line(), message));
  }
}

inline void near(double actual, double expected, double tolerance,
                 std::string_view message,
                 std::source_location at = std::source_location::current()) {
  expect(std::isfinite(actual) && std::abs(actual - expected) < tolerance,
         std::format("{} (actual={}, expected={}, tolerance={})", message,
                     actual, expected, tolerance),
         at);
}
} // namespace test
using test::expect;
using test::near;

inline void check(bool condition, std::string_view message,
                  std::source_location at = std::source_location::current()) {
  test::expect(condition, message, at);
}

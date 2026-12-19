#pragma once

#include <chrono>
#include <thread>

#include <dnx/tests/test.h>

namespace test {
// Use a caller-supplied pump: native audio sleeps; application waits process
// real frames. A condition is checked before pumping, and every wait is
// bounded.
template <class Predicate, class Pump>
void waitUntil(Predicate ready, std::chrono::milliseconds timeout, Pump pump,
               std::string_view message,
               std::source_location at = std::source_location::current()) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (!ready()) {
    expect(std::chrono::steady_clock::now() < deadline, message, at);
    pump();
  }
}

template <class Predicate>
void waitUntil(Predicate ready, std::chrono::milliseconds timeout,
               std::string_view message,
               std::source_location at = std::source_location::current()) {
  const auto spinUntil =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
  waitUntil(
      ready, timeout,
      [spinUntil] {
        if (std::chrono::steady_clock::now() < spinUntil) {
          std::this_thread::yield();
        } else {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
      },
      message, at);
}
} // namespace test

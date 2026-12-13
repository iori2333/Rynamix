#include <atomic>
#include <stdexcept>

#include <dnx/task.h>
#include <dnx/tests/test.h>

int testMain() {
  std::promise<void> started, release;
  auto gate = release.get_future();
  std::atomic<bool> stale = false;
  dnx::Task<int> task;
  task.start([&] {
    started.set_value();
    gate.wait();
    return 1;
  });
  started.get_future().wait();
  dnx::Task<int> independent;
  independent.start([] { return 4; });
  const auto other = independent.get();
  task.start([&] {
    stale = true;
    return 2;
  });
  task.start([] { return 3; });
  release.set_value();
  expect(other == 4 && task.get() == 3 && !stale,
         "independent slots run in parallel and superseded work is skipped");

  task.start([]() -> int { throw std::runtime_error("failed"); });
  bool failed = false;

  try {
    task.get();
  } catch (const std::runtime_error &) {
    failed = true;
  }

  expect(failed && !task.valid(), "errors reach the owner");
  task.start([] { return 5; });
  task.cancel();
  expect(!task.valid() && !task.ready(), "cancel discards the result");
  return 0;
}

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

  // Canceling skips queued work and reset() joins a running worker cleanly.
  std::promise<void> blockStarted, blockRelease;
  auto blockGate = blockRelease.get_future();
  std::atomic<bool> canceledRan = false;
  std::atomic<bool> joinedDone = false;
  task.start([&] {
    blockStarted.set_value();
    blockGate.wait();
    joinedDone = true;
    return 10;
  });
  blockStarted.get_future().wait();
  task.start([&] {
    canceledRan = true;
    return 11;
  });
  task.cancel();
  expect(!task.valid() && !task.ready(), "cancel clears handle state");
  blockRelease.set_value();
  task.reset();
  expect(joinedDone && !canceledRan,
         "cancel skips queued work and reset joins the in-flight worker");
  return 0;
}

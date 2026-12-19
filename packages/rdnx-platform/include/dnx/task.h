#pragma once

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <utility>

namespace dnx {
namespace detail {
class Executor;

class TaskSlot {
public:
  TaskSlot() = default;
  TaskSlot(const TaskSlot &) = delete;
  TaskSlot &operator=(const TaskSlot &) = delete;
  ~TaskSlot();
  void schedule(std::function<void()> job);
  void cancel(bool wait);

private:
  friend class Executor;
  Executor *executor_ = nullptr;
  std::function<void()> next_;
  bool running_ = false;
};
} // namespace detail

// Single-owner handle. Replacing a job discards its result without waiting.
// Destruction cancels queued work and joins any running job in this slot.
// Keep borrowed resources alive until then. Workers must not wait on this pool.
template <typename T> class Task {
public:
  template <typename F> void start(F &&work) {
    auto job = std::make_shared<std::packaged_task<T()>>(std::forward<F>(work));
    auto result = job->get_future();
    slot_.schedule([job] { (*job)(); });
    result_ = std::move(result);
  }

  void cancel() {
    slot_.cancel(false);
    result_ = {};
  }

  void reset() {
    slot_.cancel(true);
    result_ = {};
  }

  bool valid() const { return result_.valid(); }

  bool ready() const {
    return valid() && result_.wait_for(std::chrono::seconds(0)) ==
                          std::future_status::ready;
  }

  T get() { return result_.get(); }

private:
  std::future<T> result_;
  detail::TaskSlot slot_;
};
} // namespace dnx

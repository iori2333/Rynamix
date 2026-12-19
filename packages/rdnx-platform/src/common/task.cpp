#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include <dnx/task.h>

namespace dnx::detail {
class Executor {
public:
  Executor() {
    // Two independent image decodes leave a worker for audio or startup.
    try {
      for (int i = 0; i < 3; ++i) {
        workers_.emplace_back([this] { run(); });
      }
    } catch (...) {
      stop();
      throw;
    }
  }

  ~Executor() { stop(); }

  void schedule(TaskSlot &slot, std::function<void()> job) {
    {
      std::lock_guard lock(mutex_);
      if (!slot.running_ && !slot.next_) {
        queue_.push_back(&slot);
      }
      slot.next_.swap(job);
    }
    available_.notify_one();
  }

  void cancel(TaskSlot &slot, bool wait) {
    std::function<void()> discarded;
    std::unique_lock lock(mutex_);
    if (slot.next_) {
      discarded.swap(slot.next_);
      std::erase(queue_, &slot);
    }
    if (wait) {
      finished_.wait(lock, [&] { return !slot.running_; });
    }
  }

private:
  void run() {
    std::unique_lock lock(mutex_);
    for (;;) {
      available_.wait(lock, [&] { return stopping_ || !queue_.empty(); });
      if (queue_.empty()) {
        return;
      }

      auto *slot = queue_.front();
      queue_.pop_front();
      slot->running_ = true;
      std::function<void()> work;
      work.swap(slot->next_);
      lock.unlock();
      work();
      work = {};
      lock.lock();
      slot->running_ = false;
      if (slot->next_) {
        queue_.push_back(slot);
      }
      finished_.notify_all();
    }
  }

  void stop() {
    {
      std::lock_guard lock(mutex_);
      stopping_ = true;
    }
    available_.notify_all();
    for (auto &worker : workers_) {
      worker.join();
    }
  }

  std::mutex mutex_;
  std::condition_variable available_, finished_;
  std::deque<TaskSlot *> queue_;
  std::vector<std::thread> workers_;
  bool stopping_ = false;
};

void TaskSlot::schedule(std::function<void()> job) {
  static Executor pool;
  executor_ = &pool;
  pool.schedule(*this, std::move(job));
}

void TaskSlot::cancel(bool wait) {
  if (executor_) {
    executor_->cancel(*this, wait);
  }
}

TaskSlot::~TaskSlot() {
  if (executor_) {
    executor_->cancel(*this, true);
  }
}
} // namespace dnx::detail

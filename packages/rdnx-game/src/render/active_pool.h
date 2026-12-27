#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace dnx::game {
// Fixed-capacity ordered pool retaining the newest entries up to `capacity`,
// sorted in ascending key order (oldest first for back-to-front rendering).
template <class T, std::size_t MaxCapacity> class ActiveSlotPool {
public:
  struct Entry {
    double key = 0;
    T value{};
  };

  explicit ActiveSlotPool(std::size_t capacity = MaxCapacity)
      : capacity_(std::min(capacity, MaxCapacity)) {}

  void clear() { count_ = 0; }
  std::size_t size() const { return count_; }
  bool empty() const { return count_ == 0; }

  void insert(double key, const T &value) {
    if (capacity_ == 0) {
      return;
    }
    const auto begin = slots_.begin();
    const auto end = begin + static_cast<std::ptrdiff_t>(count_);
    auto pos =
        std::upper_bound(begin, end, key, [](double k, const Entry &entry) {
          return k < entry.key;
        });
    if (count_ == capacity_) {
      if (pos == begin) {
        return;
      }
      std::move(begin + 1, pos, begin);
      --pos;
    } else {
      std::move_backward(pos, end, end + 1);
      ++count_;
    }
    *pos = {key, value};
  }

  std::span<const Entry> entries() const { return {slots_.data(), count_}; }

private:
  std::array<Entry, MaxCapacity> slots_{};
  std::size_t capacity_ = MaxCapacity;
  std::size_t count_ = 0;
};
} // namespace dnx::game

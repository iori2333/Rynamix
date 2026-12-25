#pragma once

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace dnx {
// Returns indices into `items` ordered according to `savedOrder`.
// Items whose IDs appear in `savedOrder` come first in that order;
// remaining items follow in their original order.
template <typename Item, typename GetId>
std::vector<std::size_t> orderedIndices(std::span<const Item> items,
                                        std::span<const std::string> savedOrder,
                                        GetId getId) {
  std::unordered_map<std::string_view, std::size_t> rank;
  rank.reserve(savedOrder.size());
  for (std::size_t i = 0; i < savedOrder.size(); ++i) {
    rank.try_emplace(savedOrder[i], i);
  }
  std::vector<std::size_t> indices(items.size());
  for (std::size_t i = 0; i < items.size(); ++i) {
    indices[i] = i;
  }
  std::ranges::stable_sort(indices, [&](std::size_t a, std::size_t b) {
    const auto ra = rank.find(getId(items[a]));
    const auto rb = rank.find(getId(items[b]));
    const std::size_t pa = ra == rank.end() ? savedOrder.size() : ra->second;
    const std::size_t pb = rb == rank.end() ? savedOrder.size() : rb->second;
    return pa < pb;
  });
  return indices;
}

// Builds a rank table mapping each item index i to its position in
// `orderedIndices`.
template <typename Item, typename GetId>
std::vector<std::size_t> orderRanks(std::span<const Item> items,
                                    std::span<const std::string> savedOrder,
                                    GetId getId) {
  const auto ordered = orderedIndices(items, savedOrder, getId);
  std::vector<std::size_t> ranks(items.size(), items.size());
  for (std::size_t pos = 0; pos < ordered.size(); ++pos) {
    ranks[ordered[pos]] = pos;
  }
  return ranks;
}

// Moves the element at `from` to `to` in `ids`. Returns true if changed.
inline bool moveOrder(std::vector<std::string> &ids, std::size_t from,
                      std::size_t to) {
  if (from >= ids.size() || to >= ids.size() || from == to) {
    return false;
  }
  auto item = std::move(ids[from]);
  ids.erase(ids.begin() + static_cast<std::ptrdiff_t>(from));
  ids.insert(ids.begin() + static_cast<std::ptrdiff_t>(to), std::move(item));
  return true;
}
} // namespace dnx

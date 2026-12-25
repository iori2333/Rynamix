#pragma once

#include <span>
#include <string>

#include <dnx/chart.h>
#include <dnx/text.h>

namespace dnx {
enum class SongOrder { Dynamix, Title, Author, Duration };

struct ContentOrder {
  std::span<const std::string> packages;
  std::span<const std::string> standaloneSongs;
};

TextId songOrderText(SongOrder order);
void sortSongs(std::vector<int> &songs, const Library &library, SongOrder order,
               bool ascending = true, ContentOrder customOrder = {});
} // namespace dnx

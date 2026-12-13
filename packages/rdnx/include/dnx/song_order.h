#pragma once

#include <dnx/chart.h>
#include <dnx/text.h>

namespace dnx {
enum class SongOrder { Dynamix, Title, Author, Duration };
TextId songOrderText(SongOrder order);
void sortSongs(std::vector<int> &songs, const Library &library, SongOrder order,
               bool ascending = true);
} // namespace dnx

#pragma once
#include "dnx/chart.h"

namespace dnx {
enum class SongOrder { Dynamix, Title, Author, Duration };
const char *songOrderName(SongOrder order);
void sortSongs(std::vector<int> &songs, const Library &library, SongOrder order,
               bool ascending = true);
} // namespace dnx

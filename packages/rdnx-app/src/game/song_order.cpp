#include "dnx/song_order.h"
#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <utility>

namespace dnx {
const char *songOrderName(SongOrder order) {
  switch (order) {
  case SongOrder::Dynamix:
    return "默认";
  case SongOrder::Title:
    return "曲名";
  case SongOrder::Author:
    return "作者";
  case SongOrder::Duration:
    return "时长";
  }
  std::unreachable();
}
void sortSongs(std::vector<int> &songs, const Library &library, SongOrder order,
               bool ascending) {
  std::ranges::stable_sort(songs, [&](int left, int right) {
    if (!ascending) {
      std::swap(left, right);
    }
    const auto &a = library.songs[left];
    const auto &b = library.songs[right];
    const auto byOrder = [&] {
      if (a.defaultOrder != b.defaultOrder) {
        return a.defaultOrder < b.defaultOrder;
      }
      if (a.id != b.id) {
        return a.id < b.id;
      }
      return a.packageIndex != b.packageIndex &&
             library.packages.at(a.packageIndex).id <
                 library.packages.at(b.packageIndex).id;
    };
    if (order == SongOrder::Dynamix) {
      return byOrder();
    }
    if (order == SongOrder::Duration &&
        a.charts.front().media.duration != b.charts.front().media.duration) {
      return a.charts.front().media.duration < b.charts.front().media.duration;
    }
    if (order == SongOrder::Author) {
      const int authors = SDL_strcasecmp(a.author.c_str(), b.author.c_str());
      if (authors != 0) {
        return authors < 0;
      }
    }
    const int titles = SDL_strcasecmp(a.name.c_str(), b.name.c_str());
    return titles != 0 ? titles < 0 : byOrder();
  });
}
} // namespace dnx

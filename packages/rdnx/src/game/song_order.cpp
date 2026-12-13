#include <algorithm>
#include <utility>

#include <dnx/platform.h>
#include <dnx/song_order.h>

namespace dnx {
TextId songOrderText(SongOrder order) {
  switch (order) {
  case SongOrder::Dynamix:
    return TextId::SortDefault;
  case SongOrder::Title:
    return TextId::SortTitle;
  case SongOrder::Author:
    return TextId::SortArtist;
  case SongOrder::Duration:
    return TextId::SortDuration;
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
             library.songKey(a) < library.songKey(b);
    };

    if (order == SongOrder::Dynamix) {
      return byOrder();
    }

    if (order == SongOrder::Duration &&
        a.charts.front().media.duration != b.charts.front().media.duration) {
      return a.charts.front().media.duration < b.charts.front().media.duration;
    }

    if (order == SongOrder::Author) {
      const int authors = platform::compareUtf8IgnoreCase(a.author, b.author);
      if (authors != 0) {
        return authors < 0;
      }
    }

    const int titles = platform::compareUtf8IgnoreCase(a.name, b.name);
    return titles != 0 ? titles < 0 : byOrder();
  });
}
} // namespace dnx

#include <algorithm>
#include <unordered_map>
#include <utility>

#include <dnx/content_order.h>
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
               bool ascending, ContentOrder customOrder) {
  const auto pkgRank = orderRanks(
      std::span<const MusicPackage>(library.packages), customOrder.packages,
      [](const MusicPackage &pkg) -> std::string_view { return pkg.id; });
  std::unordered_map<std::string_view, std::size_t> standaloneRank;
  standaloneRank.reserve(customOrder.standaloneSongs.size());
  for (std::size_t i = 0; i < customOrder.standaloneSongs.size(); ++i) {
    standaloneRank.try_emplace(customOrder.standaloneSongs[i], i);
  }
  const auto standalonePos = [&](const SongEntry &entry) {
    const auto it = standaloneRank.find(entry.resourceRoot.path());
    return it == standaloneRank.end() ? customOrder.standaloneSongs.size()
                                      : it->second;
  };

  std::ranges::stable_sort(songs, [&](int left, int right) {
    const auto &a = library.songs[left];
    const auto &b = library.songs[right];

    const auto byOrder = [&] {
      if (a.packageIndex.has_value() != b.packageIndex.has_value()) {
        return a.packageIndex.has_value();
      }
      if (a.packageIndex) {
        const auto pa = pkgRank[*a.packageIndex];
        const auto pb = pkgRank[*b.packageIndex];
        if (pa != pb) {
          return pa < pb;
        }
        if (a.orderInPackage != b.orderInPackage) {
          return a.orderInPackage < b.orderInPackage;
        }
        return a.id < b.id;
      }
      const auto sa = standalonePos(a);
      const auto sb = standalonePos(b);
      if (sa != sb) {
        return sa < sb;
      }
      const int names = platform::compareUtf8IgnoreCase(a.name, b.name);
      if (names != 0) {
        return names < 0;
      }
      if (a.id != b.id) {
        return a.id < b.id;
      }
      return a.resourceRoot.path() < b.resourceRoot.path();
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
  if (!ascending) {
    std::ranges::reverse(songs);
  }
}
} // namespace dnx

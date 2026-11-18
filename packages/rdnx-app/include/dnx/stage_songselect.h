// Song select: pick a song, then a difficulty, using the library index.
#pragma once

#include "dnx/library_selection.h"
#include "dnx/resources.h"
#include <array>
#include <string>
#include <vector>

#include "dnx/song_order.h"

struct ImVec2;

namespace dnx {
class App;
struct AppState;
struct GameOptions;

class SongSelectStage {
public:
  void restoreSelection(AppState &st);
  void enter(AppState &st);
  void update(AppState &st, double dt);
  bool draw(App &app);

  void moveSong(int delta, AppState &st);
  void moveChart(int delta, AppState &st);

  int selectedSongIndex() const { return song_; }
  int selectedChartIndex() const { return chart_; }

  // Index into AppState::library.songs (the cursor is over visible_, which is
  // a filtered view of that list).
  int selectedLibraryIndex() const {
    if (visible_.empty()) {
      return -1;
    }
    if (song_ < 0 || song_ >= static_cast<int>(visible_.size())) {
      return -1;
    }
    return visible_[song_];
  }

private:
  void drawCollection(AppState &st);
  void drawSearch(AppState &st);
  void drawSortMenu(AppState &st, ImVec2 position, float height);
  void drawSongList(AppState &st);
  void drawPackageFilter(AppState &st);
  void drawSongRow(AppState &st, int index);
  void drawSongInformation(const SongEntry &song, float width, float height);
  bool drawDifficulties(const SongEntry &song, float width);
  bool drawGameOptions(GameOptions &options, float width, bool hasBga);
  bool drawPreview(App &app);
  void rebuildFilter(AppState &st);
  void reorder(AppState &st);
  void loadSelection(AppState &st, double fadeIn = 0);

  int song_ = 0;  // index into visible_
  int chart_ = 0; // index into the song's charts
  float anim_ = 0;

  SongOrder order_ = SongOrder::Dynamix;
  bool ascending_ = false;
  std::string filter_;
  std::string packageFilter_;
  MusicFilter filterScope_ = MusicFilter::All;
  std::vector<int> visible_; // indices into AppState::library.songs

  std::array<char, 256> search_{};
  bool scrollToSelection_ = false;
  bool touchListActive_ = false, touchScrolling_ = false;
  ResourceId previewPath_;
};

} // namespace dnx

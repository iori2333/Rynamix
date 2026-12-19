#pragma once

#include <dnx/library_selection.h>
#include <dnx/replay.h>
#include <dnx/resources.h>
#include <dnx/song_order.h>
#include <dnx/ui/screens/selection.h>

namespace dnx {
class App;
class SelectionScreen;
struct AppState;

class SongSelectStage {
public:
  void restoreSelection(AppState &st);
  void enter(AppState &st);
  void refreshLibrary(AppState &st);
  void reload(AppState &st);
  void refresh(App &, AppState &, SelectionScreen &);
  void handle(App &, AppState &, SelectionScreen &, ui::SelectionEvent);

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
  struct Filter {
    MusicFilter scope;
    std::string package;
  };

  void updateList(AppState &, SelectionScreen &);
  void updateDetail(App &, AppState &, SelectionScreen &);
  void readReplays(App &, AppState &);
  std::string subtitle(const AppState &, int index) const;
  void rebuildFilter(AppState &st);
  void reorder(AppState &st);
  void loadSelection(AppState &st, double fadeIn = 0);

  int song_ = 0;                   // index into visible_
  int chart_ = 0;                  // index into the song's charts
  std::string selectedDifficulty_; // Retained while no songs match the filter.

  SongOrder order_ = SongOrder::Dynamix;
  bool ascending_ = false;
  std::string filter_;
  std::string packageFilter_;
  MusicFilter filterScope_ = MusicFilter::All;
  std::vector<int> visible_; // indices into AppState::library.songs

  std::vector<Filter> filters_;
  ResourceId previewPath_;
  std::vector<ReplaySummary> replays_;
  int bestReplaySong_ = -1;
  int bestReplayChart_ = -1;
};

} // namespace dnx

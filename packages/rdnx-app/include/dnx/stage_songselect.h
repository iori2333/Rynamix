// Song select: pick a song, then a difficulty, using the library index.
#pragma once

#include "dnx/decoration_motion.h"
#include "dnx/decoration_view.h"
#include "dnx/grade_badge.h"
#include "dnx/library_selection.h"
#include "dnx/replay.h"
#include "dnx/resources.h"
#include <array>
#include <imgui.h>
#include <string>
#include <vector>

#include "dnx/song_order.h"

struct ImVec2;

namespace dnx {
class App;
struct AppState;
struct GameOptions;

namespace selectUi {
bool beginPage(const char *id, const char *columns, Texts tr);
void endPage();
bool beginFilter(const char *popup, const char *label, const std::string &count,
                 bool active);
bool filterChoice(const char *label, bool selected);
void endFilter();
void drawInformation(const std::string &name, const std::string &subtitle,
                     const std::string &metadata, float width, float height,
                     float remainingHeight);
bool drawGameOptions(GameOptions &options, float width, bool hasBga, Texts tr,
                     bool rank = false);
struct PreviewFooter {
  float y, height, width, playX, replayX;
  ImVec2 popupAnchor;
};
PreviewFooter previewFooter(float y, float height);
bool drawFooter(const PreviewFooter &footer, const char *label, bool available);
bool beginReplayMenu(ImVec2 anchor);
void drawScoreCard(Renderer &renderer, float y, float height, float width,
                   int score, const std::optional<std::array<int, 3>> &judgments,
                   Texts tr, JudgeMode judgeMode, GradeBadge &badge,
                   Grade grade, double elapsed);
} // namespace selectUi

class SongSelectStage {
public:
  void restoreSelection(AppState &st);
  void enter(AppState &st);
  void update(AppState &st, double dt);
  bool draw(App &app);
  void drawDecoration(AppState &st, float characterRate);
  bool processDecorationInput(const PointerInput::Event &event, bool canGrab);
  void stopDecoration() { decorationMotion_.stop(); }
  void releaseDecoration();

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
  void drawSongInformation(const AppState &st, const SongEntry &song,
                           float width, float height);
  bool drawDifficulties(const SongEntry &song, float width, Texts tr);
  bool drawPreview(App &app);
  void drawBestReplay(Renderer &renderer, float footerY, float playHeight,
                      float availableWidth, Texts tr);
  void drawReplayMenu(App &app, ImVec2 anchor);
  void rebuildFilter(AppState &st);
  void reorder(AppState &st);
  void loadSelection(AppState &st, double fadeIn = 0);

  int song_ = 0;                   // index into visible_
  int chart_ = 0;                  // index into the song's charts
  std::string selectedDifficulty_; // Retained while no songs match the filter.
  double elapsed_ = 0;
  DecorationView decoration_;
  DecorationMotion decorationMotion_{{956, 120}};
  double decorationFrameTime_ = 0;

  SongOrder order_ = SongOrder::Dynamix;
  bool ascending_ = false;
  std::string filter_;
  std::string packageFilter_;
  MusicFilter filterScope_ = MusicFilter::All;
  std::vector<int> visible_; // indices into AppState::library.songs

  std::array<char, 256> search_{};
  bool scrollToSelection_ = false;
  ResourceId previewPath_;
  ReplayChart replayChart_;
  std::vector<ReplaySummary> replays_;
  GradeBadge replayGrade_;
  int bestReplaySong_ = -1;
  int bestReplayChart_ = -1;
};

} // namespace dnx

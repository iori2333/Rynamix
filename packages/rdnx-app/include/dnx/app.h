// Application shell: window, main loop, stage switching.
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "dnx/app_state.h"
#include "dnx/decoration_motion.h"
#include "dnx/game/judgment.h"
#include "dnx/grade_badge.h"
#include "dnx/input.h"
#include "dnx/interface.h"
#include "dnx/platform.h"
#include "dnx/scene_presentation.h"
#include "dnx/ui/screen_host.h"

namespace dnx {

class SongSelectStage;
class SelectionScreen;
namespace ui {
struct SelectionEvent;
}
class GameplayStage;
class SettingsStage;
class DecorationStage;
class ResultsStage;
enum class ResultAction;
class StartupStage;
struct StartupContent;
enum class StartupMode { Direct, Interactive };
enum class Stage {
  SongSelect,
  Gameplay,
  Settings,
  Results,
  Startup,
  Decorations,
  RankSelect
};

class App {
public:
  App();
  ~App(); // out-of-line so the unique_ptr<Stage> members may stay incomplete

  // The default catalog is at the resource root.
  bool
  init(const ResourceId &libraryIndex = ResourceId("packages/index.json"),
       const std::filesystem::path &settingsFile = {},
       const std::optional<std::filesystem::path> &musicPackages = std::nullopt,
       StartupMode startup = StartupMode::Direct,
       const std::optional<std::filesystem::path> &themes = std::nullopt);
  void run();
  void shutdown();

  // Runs a few frames, writes one PNG, then exits.
  // Used to verify layout without a display capture.

  // Run the real frame loop for `seconds`, printing the audio position and
  // bar clock, then return. Used to verify playback without a human.
  void runFor(double seconds);

  // Jumps straight to the gameplay stage with the given song/chart.
  bool loadChartAt(int songIndex, int chartIndex,
                   std::optional<ReplayId> replayId = std::nullopt);

  AppState &state() { return state_; }
  bool loadSelectedChart();
  void seekBars(double bars);
  Stage stage() const { return stage_; }
  bool transitioning() const { return screens_.active(); }
  double fps() const { return state_.render.device().fps(); }
  const PointerFrame &input() const { return input_; }
  ui::TouchUi &touchUi() { return interface_.touch(); }
  void openSettings();
  void closeSettings();
  void openDecorations();
  void closeDecorations();
  void applySettings(bool persist);
  void saveSettings();
  void setFrameMode(FrameMode mode, bool persist = true);
  void setPlayback(bool playing);
  void togglePlayback();
  void restartPlayback();
  void startSelected();
  bool startReplay(ReplayId id);
  // A lookup without candidate records can omit the content hash.
  ReplayChart replayChartFor(const SongEntry &song, const ChartRef &ref) const;
  std::vector<ReplaySummary> replaysFor(const ReplayChart &chart) const;
  void startTutorial();
  void retryResult();
  const ResultsStage &results() const { return *results_; }
  const JudgmentRun &judgments() const;
  void setStage(Stage target);

private:
  enum class Entry { Current, Selection, Retry, Tutorial, Replay, Rank };
  void enterSelection();
  void refreshSelection();
  void applySelection();
  void cancelMenuInput();
  void processMenuInput(const SDL_Event &, const PointerFrame::Event *);
  void syncSearchInput();
  void refreshRanks();
  void updateRankDetail();
  void handleRank(ui::SelectionEvent);
  void prepareRankCovers();
  void playRankPreview();
  void startRank(bool replay = false);
  std::string rankKey() const;
  std::optional<std::pair<int, int>>
  resolveRankStage(const RankStageRef &ref) const;
  void commitTutorial();
  void leaveTutorial();
  void attachChartAudio();
  void requestStage(Stage target, Entry entry = Entry::Current);
  void applyStage(Stage target);
  void commitStage();
  void acceptContent(StartupContent content);
  void syncTheme();
  void step(double dt);
  void render(float seconds);
  void drawFrame(float seconds);
  void processEvents();
  void handleLifecycle(platform::LifecycleEvent event);
  void runLoop(std::optional<double> seconds);
  std::filesystem::path replayDatabase() const;
  std::optional<Replay> takeRecordedReplay(game::RunResult &result);

  AppState state_;
  ui::ScreenHost screens_;
  std::string activeTheme_;
  std::unique_ptr<SongSelectStage> select_;
  Stage libraryStage_ = Stage::SongSelect;
  DecorationMotion selectionMotion_{{1434, 180}};
  std::unique_ptr<SelectionScreen> selection_;
  std::optional<PointerFrame::Id> menuPointer_;
  std::unique_ptr<GameplayStage> gameplay_;
  std::unique_ptr<SettingsStage> settings_;
  std::unique_ptr<DecorationStage> decorations_;
  std::unique_ptr<ResultsStage> results_;
  std::unique_ptr<StartupStage> startup_;
  bool startupReveal_ = false;
  bool keepPreview_ = false;
  ScenePresentation presentation_;
  ResourceId chartAudio_;
  ResourceBytes chartBytes_;
  Stage pendingStage_ = Stage::SongSelect;
  Entry pendingEntry_ = Entry::Current;
  int pendingSong_ = -1;
  int pendingChart_ = 0;
  std::optional<ReplayId> pendingReplay_;
  std::optional<Tutorial> pendingTutorial_;
  std::size_t selectedRank_ = 0;
  std::vector<std::size_t> rankRows_;
  std::vector<std::size_t> rankPackages_;
  std::vector<bool> rankCoversLoaded_;
  std::vector<std::optional<std::pair<int, int>>> rankCharts_;
  std::optional<std::size_t> selectedRankStage_;
  std::optional<std::size_t> rankPackage_;
  ResourceId rankPreview_;
  BackgroundDisplay rankBackground_ = BackgroundDisplay::Bga;
  std::vector<std::pair<int, int>> rankStages_;
  std::vector<Score> rankScores_;
  std::vector<Replay> rankRecording_;
  bool replayingRank_ = false;
  std::string rankScoreKey_;
  std::optional<RankReplayScore> rankBest_;
  std::size_t rankStage_ = 0;
  bool rankFailed_ = false;
  Interface interface_;
  PointerFrame input_;
  std::filesystem::path settingsPath_;
  Stage stage_ = Stage::SongSelect;
  bool quit_ = false;
  bool suspended_ = false;
  bool resumeAudio_ = false;
  bool resetClock_ = false;
  double tutorialPlaybackRate_ = 1;
  Stage tutorialReturnStage_ = Stage::SongSelect;
  std::unique_ptr<platform::LifecycleMonitor> lifecycle_;
};

} // namespace dnx

// Application shell: window, main loop, stage switching.
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <dnx/app_state.h>
#include <dnx/content_flow.h>
#include <dnx/decoration_assets.h>
#include <dnx/game/judgment.h>
#include <dnx/input.h>
#include <dnx/platform.h>
#include <dnx/scene_presentation.h>
#include <dnx/task.h>
#include <dnx/ui/decoration_view.h>
#include <dnx/ui/screen_host.h>
#include <dnx/ui_assets.h>

namespace dnx {

class SongSelectStage;
class SelectionScreen;
namespace ui {
class Dialog;
struct SelectionEvent;
} // namespace ui
class GameplayStage;
class SettingsStage;
class CalibrationStage;
class PackagesStage;
class DecorationStage;
class ResultsStage;
class StartupStage;
struct StartupContent;
enum class StartupMode { Direct, Interactive };
enum class TutorialKind { Basic, Advanced };

enum class Stage {
  SongSelect,
  Gameplay,
  Settings,
  Calibration,
  Packages,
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
  init(StartupMode startup,
       const ResourceId &libraryIndex = ResourceId("packages/index.json"),
       const std::filesystem::path &settingsFile = {},
       const std::optional<std::filesystem::path> &musicPackages = std::nullopt,
       const std::optional<std::filesystem::path> &themes = std::nullopt);
  void run();
  void shutdown();

  // Run the real frame loop for `seconds`, printing the audio position and
  // bar clock, then return. Used to verify playback without a human.
  void runFor(double seconds);

  // Jumps straight to the gameplay stage with the given song/chart.
  bool loadChartAt(int songIndex, int chartIndex,
                   std::optional<ReplayId> replayId = std::nullopt);

  const AppState &state() const { return state_; }

  void setGameOptions(const GameOptions &options) {
    state_.settings.gameOptions = options;
  }

  bool loadSelectedChart();
  void seekBars(double bars);
  Stage stage() const { return stage_; }
  bool transitioning() const { return screens_.active(); }
  double fps() const { return state_.render.device().fps(); }
  const PointerFrame &input() const { return input_; }
  void openSettings();
  void closeSettings();
  void openCalibration();
  void closeCalibration();
  void openPackages();
  void closePackages();
  void openDecorations();
  void closeDecorations();
  void onContentOrderChanged();
  void onThemeStackChanged();
  bool contentPending() const { return content_.pending(); }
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
  bool tutorialAvailable(TutorialKind kind) const;
  void startTutorial(TutorialKind kind);
  void openMusicImport();
  void openThemeImport();
  void requestDeleteMusic(std::string id);
  void requestDeleteSong(std::string id);
  void requestDeleteTheme(std::string id);
  void requestResetSettings();
  void requestExitToStartup();
  void retryResult();
  const ResultsStage &results() const { return *results_; }
  const JudgmentRun &judgments() const;
  void setStage(Stage target);

private:
  friend struct AppTestAccess;
  enum class Entry { Current, Selection, Retry, Tutorial, Replay, Rank };
  enum class PendingConfirm { ResetSettings, ExitGame, OverwriteImport };
  void enterStartup();
  void enterSelection();
  void refreshSelection();
  void applySelection();
  void applyResults();
  void cancelMenuInput();
  void processMenuInput(const SDL_Event &, const PointerFrame::Event *);
  void syncSearchInput();
  void refreshRanks();
  void updateRankDetail();
  void handleRank(ui::SelectionEvent);
  void playRankPreview();
  void startRank(bool replay = false);
  std::string rankKey() const;
  std::optional<std::pair<int, int>>
  resolveRankStage(const RankStageRef &ref) const;
  void commitTutorial();
  void leaveTutorial();

  struct LoadedChart {
    ResourceBytes bytes;
    PreparedChart prepared;
  };

  auto chartLoader(const SongEntry &, const ChartRef &) const;
  bool activateChart(int songIndex, int chartIndex,
                     std::optional<ReplayId> replayId, LoadedChart loaded);
  void attachChartAudio();
  bool deferPreviewFade() const;
  void requestStage(Stage target, Entry entry = Entry::Current);
  void applyStage(Stage target);
  void commitStage();
  void acceptContent(StartupContent content);
  void syncTheme();
  void step(double dt);
  void stepFrame(double dt);
  void render(float seconds);
  void drawFrame(float seconds);
  void processEvents();
  void handleLifecycle(platform::LifecycleEvent event);
  void runLoop(std::optional<double> seconds);
  std::filesystem::path replayDatabase() const;
  std::optional<Replay> takeRecordedReplay(game::RunResult &result);
  void beginImport(ContentKind kind);
  void requestDelete(ContentKind kind, std::string id);
  void applyContentUpdate(ContentUpdate update);
  void prepareModal();
  void showNotice(std::string title, std::string message);
  void showConfirm(std::string title, std::string message);
  void pollDialogs();
  ui::Dialog *activeDialog();
  const ui::Dialog *activeDialog() const;
  void refreshImportedMusic(bool reset = false);
  void sortRanks();
  void applyRankRewardsFromReplays();

  AppState state_;
  ui::ScreenHost screens_;
  std::string activeTheme_;
  std::unique_ptr<SongSelectStage> select_;
  Stage libraryStage_ = Stage::SongSelect;
  ui::DecorationMotion selectionMotion_;
  DecorationAssets selectionDecorations_;
  std::unique_ptr<SelectionScreen> selection_;
  std::optional<PointerFrame::Id> menuPointer_;
  std::unique_ptr<GameplayStage> gameplay_;
  std::unique_ptr<SettingsStage> settings_;
  std::unique_ptr<CalibrationStage> calibration_;
  std::unique_ptr<PackagesStage> packages_;
  std::unique_ptr<DecorationStage> decorations_;
  std::unique_ptr<ResultsStage> results_;
  std::unique_ptr<StartupStage> startup_;
  bool startupReveal_ = false;
  Color startupBackground_ = Color::white();
  bool keepPreview_ = false;
  ScenePresentation presentation_;
  ResourceId chartAudio_;
  Task<LoadedChart> chartTask_;
  ResourceBytes chartBytes_;
  Stage pendingStage_ = Stage::SongSelect;
  Entry pendingEntry_ = Entry::Current;
  int pendingSong_ = -1;
  int pendingChart_ = 0;
  std::optional<ReplayId> pendingReplay_;
  std::optional<Tutorial> pendingTutorial_;
  TutorialKind pendingTutorialKind_ = TutorialKind::Basic;
  std::size_t selectedRank_ = 0;
  std::vector<std::size_t> rankRows_;
  std::vector<std::size_t> rankPackages_;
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
  UiAssets uiAssets_;
  PointerFrame input_;
  std::filesystem::path settingsPath_;
  ContentFlow content_;
  std::optional<ContentNotice> pendingNotice_;
  struct PendingDeletion {
    ContentKind kind;
    std::string id;
  };
  std::optional<PendingDeletion> pendingDeletion_;
  std::optional<PendingConfirm> pendingConfirm_;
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

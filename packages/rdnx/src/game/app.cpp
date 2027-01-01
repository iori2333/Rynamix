#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <tuple>

#include <SDL3/SDL.h>

#include <dnx/app.h>
#include <dnx/content_order.h>
#include <dnx/music_package.h>
#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/print.h>
#include <dnx/resources.h>
#include <dnx/selection_screen.h>
#include <dnx/stage_calibration.h>
#include <dnx/stage_decorations.h>
#include <dnx/stage_gameplay.h>
#include <dnx/stage_packages.h>
#include <dnx/stage_results.h>
#include <dnx/stage_settings.h>
#include <dnx/stage_songselect.h>
#include <dnx/stage_startup.h>
#include <dnx/ui/dialog.h>
#include <dnx/window.h>
#include "diagnostics/trace.h"

namespace dnx {

namespace {
int normalizedChartIndex(const SongEntry &song, int index) {
  return index >= 0 && index < static_cast<int>(song.charts.size()) ? index : 0;
}

ReplayChart chartIdentity(const Library &library, const SongEntry &song,
                          const ChartRef &ref) {
  return {library.songKey(song), song.id, ref.mapId, {}, ref.difficulty};
}

#ifdef SDL_PLATFORM_OPENHARMONY
void reportForegroundGameScene(Stage stage) {
  using platform::GameScene;
  const auto scene = stage == Stage::Startup    ? GameScene::Startup
                     : stage == Stage::Gameplay ? GameScene::Playing
                                                : GameScene::Menu;
  platform::reportGameScene(scene);
}
#endif

bool isLibraryMenu(Stage stage) {
  return stage == Stage::Settings || stage == Stage::Packages ||
         stage == Stage::Decorations;
}

float pageShade(Stage stage, const ViewerSettings &settings) {
  return stage == Stage::Gameplay
             ? settings.gameplayBackgroundTransparency * 255
             : 190.f;
}

std::size_t chartCount(const Library &lib) {
  std::size_t n = 0;
  for (const auto &s : lib.songs) {
    n += s.charts.size();
  }
  return n;
}
} // namespace

App::App() = default;
App::~App() = default;

bool App::init(StartupMode startup, const ResourceId &libraryIndex,
               const std::filesystem::path &settingsFile,
               const std::optional<std::filesystem::path> &musicPackages,
               const std::optional<std::filesystem::path> &themes) {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    dnx::println(stderr, "SDL_Init: {}", SDL_GetError());
    return false;
  }

  lifecycle_ = std::make_unique<platform::LifecycleMonitor>();
  // Menu input consumes SDL finger events directly, including cancellation.
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  screens_.context().images().setLoader(
      [](const std::string &id) { return readImage(ResourceId{id}); });
  state_.audio.init();
  settingsPath_ =
      settingsFile.empty() ? platform::settingsFile() : settingsFile;
  state_.settings = ViewerSettings::load(settingsPath_);
  const std::string requestedRenderer = state_.settings.rendererBackend;
  const auto availableRenderers = state_.render.availableDrivers();

  if (state_.settings.rendererBackend != "auto" &&
      std::ranges::find(availableRenderers, state_.settings.rendererBackend) ==
          availableRenderers.end()) {
    dnx::println(stderr, "renderer backend {} is unavailable; using auto",
                 state_.settings.rendererBackend);
    state_.settings.rendererBackend = "auto";
  }

  SDL_Window *win = platform::createWindow(
      state_.settings.texts()(TextId::AppTitle), canvas::width, canvas::height);

  if (!win) {
    dnx::println(stderr, "SDL_CreateWindow: {}", SDL_GetError());
    return false;
  }

  if (!state_.render.init(win, state_.settings.rendererBackend)) {
    dnx::println(stderr, "renderer init failed");
    return false;
  }

  if (requestedRenderer != state_.settings.rendererBackend) {
    saveSettings();
  }

  if (requestedRenderer != "auto" &&
      requestedRenderer != state_.render.driverName()) {
    dnx::println(stderr, "renderer backend {} failed; using auto ({})",
                 requestedRenderer, state_.render.driverName());
    state_.settings.rendererBackend = "auto";
    saveSettings();
  }

#ifdef SDL_PLATFORM_OPENHARMONY
  state_.render.device().setVSyncWait([] { return platform::waitForVSync(); });
#endif
  state_.render.device().setFrameMode(state_.settings.frameMode);
  state_.render.device().setFrameMetricsEnabled(state_.settings.debugHud);
  state_.audio.setVolume(state_.settings.volume);
  state_.audio.setBgmVolume(state_.settings.bgmVolume);
  state_.audio.setEffectsVolume(state_.settings.hitSoundVolume);
  dnx::println(stderr, "renderer ready: {}", state_.render.driverName());

  const auto themeDirectory = themes.value_or(platform::themesDirectory());
  state_.themes = loadThemes(themeDirectory);
  std::erase_if(state_.settings.enabledThemes, [&](const std::string &id) {
    return id == defaultThemeId ||
           std::ranges::none_of(state_.themes.entries, [&](const Theme &entry) {
             return entry.id == id;
           });
  });
  state_.refreshTheme();
  syncTheme();
  settings_ = std::make_unique<SettingsStage>(screens_.context());
  calibration_ = std::make_unique<CalibrationStage>(screens_.context());
  packages_ = std::make_unique<PackagesStage>(screens_.context());
  decorations_ = std::make_unique<DecorationStage>();
  results_ = std::make_unique<ResultsStage>();
  select_ = std::make_unique<SongSelectStage>();
  gameplay_ = std::make_unique<GameplayStage>();
  RDNX_TRACE(gameplay_->timing.enableCapture(settingsPath_.parent_path() /
                                             "gameplay-trace"));
  const auto directory =
      musicPackages.value_or(platform::musicPackagesDirectory());
  content_.configure(directory, themeDirectory, libraryIndex);

  if (startup == StartupMode::Interactive) {
    stage_ = Stage::Startup;
#ifdef SDL_PLATFORM_OPENHARMONY
    reportForegroundGameScene(stage_);
#endif
    enterStartup();
  } else {
    try {
      initializeReplayDatabase(replayDatabase());
    } catch (const std::exception &error) {
      dnx::println(stderr, "initialize replay database: {}", error.what());
    }
    acceptContent(loadStartupContent(libraryIndex, directory));
    select_->restoreSelection(state_);
    enterSelection();
  }

  return true;
}

void App::sortRanks() {
  const auto pkgRank = orderRanks(
      std::span<const MusicPackage>(state_.library.packages),
      state_.settings.packageOrder,
      [](const MusicPackage &pkg) -> std::string_view { return pkg.id; });
  std::ranges::sort(state_.library.ranks, [&](const auto &a, const auto &b) {
    return std::tie(pkgRank[a.packageIndex], a.orderInPackage, a.id) <
           std::tie(pkgRank[b.packageIndex], b.orderInPackage, b.id);
  });
}

void App::acceptContent(StartupContent content) {
  state_.library = std::move(content.library);
  sortRanks();
  state_.libraryLoaded = true;
  applyRankRewardsFromReplays();

  dnx::println(stderr, "library: {} songs, {} charts",
               state_.library.songs.size(), chartCount(state_.library));
}

void App::applyRankRewardsFromReplays() {
  std::unordered_map<std::string, Grade> grades;

  try {
    grades = rankReplayGrades(replayDatabase());
  } catch (const std::exception &error) {
    dnx::println(stderr, "read rank reward progress: {}", error.what());
  }

  bool rewardsChanged = false;

  for (const auto &rank : state_.library.ranks) {
    const auto key =
        state_.library.packages[rank.packageIndex].id + "/" + rank.id;
    const auto saved = grades.find(key);
    const auto grade =
        saved == grades.end() ? std::nullopt : std::optional{saved->second};
    rewardsChanged |= applyRankRewards(state_.library.decorations, rank, grade,
                                       state_.settings.unlockedDecorations);
  }

  if (rewardsChanged) {
    saveSettings();
  }
}

void App::openMusicImport() { beginImport(ContentKind::Music); }

void App::openThemeImport() { beginImport(ContentKind::Theme); }

void App::requestDeleteMusic(std::string id) {
  requestDelete(ContentKind::Music, std::move(id));
}

void App::requestDeleteSong(std::string id) {
  requestDelete(ContentKind::Song, std::move(id));
}

void App::requestDeleteTheme(std::string id) {
  requestDelete(ContentKind::Theme, std::move(id));
}

void App::requestResetSettings() {
  if (pendingDeletion_ || pendingConfirm_ || content_.pending() ||
      (activeDialog() && activeDialog()->open())) {
    return;
  }
  auto *dialog = activeDialog();
  if (!dialog) {
    return;
  }
  pendingConfirm_ = PendingConfirm::ResetSettings;
  prepareModal();
  const auto &tr = state_.settings.texts();
  dialog->show(tr(TextId::ResetSettings), tr(TextId::ResetSettingsPrompt),
               tr(TextId::Confirm), tr(TextId::Cancel));
}

void App::requestExitToStartup() {
  if (pendingDeletion_ || pendingConfirm_ || content_.pending() ||
      (activeDialog() && activeDialog()->open())) {
    return;
  }
  auto *dialog = activeDialog();
  if (!dialog) {
    return;
  }
  pendingConfirm_ = PendingConfirm::ExitGame;
  prepareModal();
  const auto &tr = state_.settings.texts();
  dialog->show(tr(TextId::ExitGame), tr(TextId::ExitGamePrompt),
               tr(TextId::Confirm), tr(TextId::Cancel));
}

void App::requestDelete(ContentKind kind, std::string id) {
  if (pendingDeletion_ || pendingConfirm_ || content_.pending() ||
      (activeDialog() && activeDialog()->open()) ||
      !content_.isDeletable(state_, kind, id)) {
    return;
  }
  pendingDeletion_ = PendingDeletion{kind, id};
  const auto prompt = content_.deletePrompt(state_, kind, id);
  showConfirm(prompt.title, prompt.message);
}

void App::beginImport(ContentKind kind) {
  if (pendingDeletion_ || pendingConfirm_ ||
      (activeDialog() && activeDialog()->open())) {
    return;
  }
  std::string error;
  if (!content_.openImport(kind, state_.render.window(), error)) {
    if (content_.pending()) {
      return;
    }
    showNotice(state_.settings.texts()(TextId::ImportFailed), error);
  }
}

ui::Dialog *App::activeDialog() {
  if (stage_ == Stage::Settings && settings_) {
    return &settings_->dialog();
  }
  if (stage_ == Stage::Packages && packages_) {
    return &packages_->dialog();
  }
  if (selection_) {
    return &selection_->page.dialog();
  }
  return nullptr;
}

const ui::Dialog *App::activeDialog() const {
  if (stage_ == Stage::Settings && settings_) {
    return &settings_->dialog();
  }
  if (stage_ == Stage::Packages && packages_) {
    return &packages_->dialog();
  }
  if (selection_) {
    return &selection_->page.dialog();
  }
  return nullptr;
}

void App::prepareModal() {
  menuPointer_.reset();
  if (selection_) {
    selection_->stopMotion();
    selection_->page.search().blur();
    syncSearchInput();
  }
  auto &context = screens_.context();
  context.cancel();
  context.closePopup();
  context.hover({-1, -1});
}

void App::showNotice(std::string title, std::string message) {
  pendingDeletion_.reset();
  if (pendingConfirm_ == PendingConfirm::OverwriteImport) {
    (void)content_.cancelOverwrite(state_);
  }
  pendingConfirm_.reset();
  const auto confirm = state_.settings.texts()(TextId::Confirm);
  if (auto *dialog = activeDialog()) {
    prepareModal();
    dialog->showNotice(title, message, confirm);
  } else {
    pendingNotice_ = ContentNotice{std::move(title), std::move(message)};
  }
}

void App::showConfirm(std::string title, std::string message) {
  auto *dialog = activeDialog();
  if (!dialog) {
    pendingDeletion_.reset();
    return;
  }
  prepareModal();
  const auto &tr = state_.settings.texts();
  dialog->show(title, message, tr(TextId::Delete), tr(TextId::Cancel));
}

void App::pollDialogs() {
  auto *dialog = activeDialog();
  if (!dialog) {
    return;
  }
  const auto choice = dialog->takeChoice();
  if (!choice) {
    return;
  }
  if (const auto confirm = std::exchange(pendingConfirm_, std::nullopt)) {
    if (*confirm == PendingConfirm::OverwriteImport) {
      if (*choice == ui::Dialog::Choice::Primary) {
        state_.audio.clearCache();
        screens_.context().images().clear();
        presentation_.clear();
        applyContentUpdate(content_.confirmOverwrite(state_));
      } else {
        applyContentUpdate(content_.cancelOverwrite(state_));
      }
      return;
    }
    if (*choice == ui::Dialog::Choice::Primary) {
      if (*confirm == PendingConfirm::ResetSettings) {
        ViewerSettings defaults;
        defaults.librarySelection = std::move(state_.settings.librarySelection);
        defaults.decorations = std::move(state_.settings.decorations);
        defaults.unlockedDecorations =
            std::move(state_.settings.unlockedDecorations);
        defaults.packageOrder = std::move(state_.settings.packageOrder);
        defaults.standaloneSongOrder =
            std::move(state_.settings.standaloneSongOrder);
        defaults.themeOrder = std::move(state_.settings.themeOrder);
        defaults.language = state_.settings.language;
        state_.settings = std::move(defaults);
        state_.refreshTheme();
        applySettings(true);
        syncTheme();
      } else {
        requestStage(Stage::Startup);
      }
    }
    return;
  }
  if (!pendingDeletion_) {
    return;
  }
  const auto pending = std::exchange(pendingDeletion_, std::nullopt);
  if (*choice == ui::Dialog::Choice::Primary) {
    if (pending->kind != ContentKind::Theme) {
      state_.audio.clearCache();
      screens_.context().images().clear();
      presentation_.clear();
    }
    applyContentUpdate(content_.remove(state_, pending->kind, pending->id));
  }
}

void App::applyContentUpdate(ContentUpdate update) {
  if (update.importStarted) {
    if (auto *dialog = activeDialog()) {
      prepareModal();
      const auto tr = state_.settings.texts();
      dialog->showStatus(tr(TextId::Importing), tr(TextId::ImportingMessage));
    }
  }
  if (update.musicChanged) {
    refreshImportedMusic(update.musicReset);
    if (packages_) {
      packages_->invalidate();
    }
  }
  if (update.themesChanged) {
    const auto removed = std::erase_if(
        state_.settings.enabledThemes, [&](const std::string &id) {
          return id == defaultThemeId ||
                 std::ranges::none_of(
                     state_.themes.entries,
                     [&](const Theme &entry) { return entry.id == id; });
        });
    if (removed > 0) {
      saveSettings();
    }
    state_.refreshTheme();
    syncTheme();
    if (packages_) {
      packages_->invalidate();
    }
  }
  if (update.importStarted || update.importFinished) {
    if (packages_) {
      packages_->invalidate();
    }
  }
  if (update.overwriteConfirm) {
    if (auto *dialog = activeDialog()) {
      prepareModal();
      pendingDeletion_.reset();
      pendingConfirm_ = PendingConfirm::OverwriteImport;
      const auto tr = state_.settings.texts();
      dialog->show(update.overwriteConfirm->title,
                   update.overwriteConfirm->message, tr(TextId::Overwrite),
                   tr(TextId::Cancel));
    } else {
      applyContentUpdate(content_.cancelOverwrite(state_));
    }
  } else if (update.notice) {
    showNotice(std::move(update.notice->title),
               std::move(update.notice->message));
  } else if (update.importFinished) {
    if (auto *dialog = activeDialog()) {
      dialog->close();
    }
  }
}

void App::refreshImportedMusic(bool reset) {
  std::optional<std::pair<std::string, std::string>> previousRank;
  std::optional<std::string> previousRankPackage;
  if (!reset) {
    if (selectedRank_ < state_.library.ranks.size()) {
      const auto &rank = state_.library.ranks[selectedRank_];
      previousRank = {state_.library.packages[rank.packageIndex].id, rank.id};
    }
    if (rankPackage_ && *rankPackage_ < state_.library.packages.size()) {
      previousRankPackage = state_.library.packages[*rankPackage_].id;
    }
  }
  sortRanks();
  applyRankRewardsFromReplays();

  if (reset) {
    screens_.context().images().clear();
    presentation_.clear();
  }

  if (select_) {
    if (reset) {
      select_->reload(state_);
    } else {
      select_->refreshLibrary(state_);
    }
  }

  if (reset) {
    rankPackage_.reset();
    rankScoreKey_.clear();
  } else if (previousRankPackage) {
    const auto pkg = std::ranges::find(state_.library.packages,
                                       *previousRankPackage, &MusicPackage::id);
    if (pkg != state_.library.packages.end()) {
      rankPackage_ =
          static_cast<std::size_t>(pkg - state_.library.packages.begin());
    } else {
      rankPackage_.reset();
    }
  }
  const auto &ranks = state_.library.ranks;
  std::optional<std::size_t> nextRank;
  if (previousRank) {
    const auto it = std::ranges::find_if(ranks, [&](const auto &rank) {
      return state_.library.packages[rank.packageIndex].id ==
                 previousRank->first &&
             rank.id == previousRank->second &&
             (!rankPackage_ || rank.packageIndex == *rankPackage_);
    });
    if (it != ranks.end()) {
      nextRank = static_cast<std::size_t>(it - ranks.begin());
    }
  }
  if (!nextRank && rankPackage_) {
    const auto first =
        std::ranges::find(ranks, *rankPackage_, &RankEntry::packageIndex);
    if (first != ranks.end()) {
      nextRank = static_cast<std::size_t>(first - ranks.begin());
    } else {
      rankPackage_.reset();
    }
  }
  const std::size_t targetRank = nextRank.value_or(0);
  const bool rankChanged =
      reset || !previousRank || targetRank != selectedRank_;
  selectedRank_ = targetRank;
  if (rankChanged) {
    selectedRankStage_.reset();
    rankScoreKey_.clear();
    rankPreview_ = {};
  }
  rankCharts_.clear();

  if (!selection_) {
    return;
  }
  if (stage_ == Stage::RankSelect) {
    playRankPreview();
  }
  refreshSelection();
}

void App::onContentOrderChanged() { refreshImportedMusic(false); }

void App::onThemeStackChanged() {
  state_.refreshTheme();
  syncTheme();
}

bool App::loadSelectedChart() {
  // The song-select stage keeps its own cursor over the filtered list; push
  // it into the shared state before loading, otherwise the app-level indices
  // stay at -1 and nothing can be opened.
  if (select_) {
    state_.currentSong = select_->selectedLibraryIndex();
    state_.currentChart = select_->selectedChartIndex();
  }
  return loadChartAt(state_.currentSong, state_.currentChart);
}

auto App::chartLoader(const SongEntry &song, const ChartRef &ref) const {
  const auto &options = state_.gameOptions();
  const ChartRules rules{options.mirror, options.narrow, options.judgeMode};
  return [file = state_.library.resolve(song, ref.file),
          difficulty = ref.difficulty, rules] {
    auto bytes = resources().read(file);
    auto chart = parseChart(bytes);
    chart.difficulty = difficulty;
    return LoadedChart{std::move(bytes), prepareChart(std::move(chart), rules)};
  };
}

bool App::loadChartAt(int songIndex, int chartIndex,
                      std::optional<ReplayId> replayId) {
  if (songIndex < 0 ||
      songIndex >= static_cast<int>(state_.library.songs.size())) {
    return false;
  }
  const SongEntry &song = state_.library.songs[songIndex];
  if (song.charts.empty()) {
    return false;
  }

  chartIndex = normalizedChartIndex(song, chartIndex);
  const auto load = chartLoader(song, song.charts[chartIndex]);
  return activateChart(songIndex, chartIndex, replayId, load());
}

bool App::activateChart(int songIndex, int chartIndex,
                        std::optional<ReplayId> replayId, LoadedChart loaded) {
  const auto &song = state_.library.songs[songIndex];
  const auto &ref = song.charts[chartIndex];
  auto &[bytes, prepared] = loaded;

  if (state_.tutorial) {
    leaveTutorial();
  }

  auto replayChart = chartIdentity(state_.library, song, ref);

  if (replayId) {
    replayChart.sha256 = replayChartHash(bytes);
    state_.replay = loadReplay(replayDatabase(), replayChart, *replayId);
    if (!state_.replay) {
      return false;
    }
  }

  if (state_.replay) {
    if (replayChart.sha256.empty()) {
      replayChart.sha256 = replayChartHash(bytes);
    }
    if (state_.replay->chart != replayChart ||
        replayChartSignature(prepared.chart) != state_.replay->chartSignature) {
      return false;
    }
  }

  prepared.chart.mapId = ref.mapId;
  prepared.chart.songName = song.name;
  prepared.chart.author = song.author;
  prepared.chart.level = ref.level;
  prepared.chart.bpm = ref.media.bpm;
  state_.session = game::Session(std::move(prepared));
  state_.replayChart = std::move(replayChart);
  // Hash the exact chart that was played if this run produces a saved replay.
  chartBytes_ = std::move(bytes);

  state_.chartLoaded = true;
  state_.currentSong = songIndex;
  state_.currentChart = chartIndex;

  chartAudio_ = ref.media.audio.empty()
                    ? ResourceId{}
                    : state_.library.resolve(song, ref.media.audio);
  attachChartAudio();
  return true;
}

bool App::deferPreviewFade() const {
#ifdef SDL_PLATFORM_OPENHARMONY
  // OHAudio may suspend fast output after four seconds of silence. Keep the
  // library preview playing while the chart, replay and song are loading.
  return selection_ && screens_.active() && pendingStage_ == Stage::Gameplay;
#else
  return false;
#endif
}

void App::attachChartAudio() {
  if (!chartAudio_.empty()) {
    const double fade = deferPreviewFade() ? ui::Transition::scene.fadeOut : 0;
    state_.audio.loadSong(chartAudio_, fade);
    state_.audio.setRate(state_.gameRate());
  } else {
    state_.audio.unload();
  }
}

void App::seekBars(double bars) {
  input_.reset();
  gameplay_->seek(state_, bars);
}

void App::saveSettings() { state_.settings.save(settingsPath_); }

void App::applySettings(bool persist) {
  if (state_.render.device().frameMode() != state_.settings.frameMode) {
    state_.render.device().setFrameMode(state_.settings.frameMode);
  }
  state_.render.device().setFrameMetricsEnabled(state_.settings.debugHud);
  state_.audio.setVolume(state_.settings.volume);
  state_.audio.setBgmVolume(state_.settings.bgmVolume);
  state_.audio.setEffectsVolume(state_.settings.hitSoundVolume);
  if (persist) {
    saveSettings();
  }
}

void App::setFrameMode(FrameMode mode, bool persist) {
  state_.settings.frameMode = mode;
  applySettings(persist);
}

void App::openSettings() {
  if (selection_) {
    requestStage(Stage::Settings);
  }
}

void App::closeSettings() {
  if (stage_ == Stage::Settings) {
    requestStage(libraryStage_);
  }
}

void App::openCalibration() {
  if (stage_ == Stage::Settings) {
    requestStage(Stage::Calibration);
  }
}

void App::closeCalibration() {
  if (stage_ == Stage::Calibration) {
    requestStage(Stage::Settings);
  }
}

void App::openPackages() {
  if (stage_ == Stage::Settings || selection_) {
    requestStage(Stage::Packages);
  }
}

void App::closePackages() {
  if (stage_ == Stage::Packages) {
    requestStage(Stage::Settings);
  }
}

void App::openDecorations() {
  if (selection_) {
    requestStage(Stage::Decorations);
  }
}

void App::closeDecorations() {
  if (stage_ == Stage::Decorations) {
    requestStage(libraryStage_);
  }
}

void App::setPlayback(bool playing) {
  if (state_.session.preparing() || state_.session.ending().active()) {
    return;
  }
  if (playing != state_.session.playing()) {
    input_.reset();
    gameplay_->cancelInput();
  }
  state_.session.setPlaying(playing);
  if (playing) {
    state_.audio.play();
  } else {
    state_.audio.pause();
  }
}

void App::togglePlayback() { setPlayback(!state_.session.playing()); }

void App::restartPlayback() {
  input_.reset();
  gameplay_->restart(state_);
  setPlayback(true);
}

void App::startSelected() { requestStage(Stage::Gameplay, Entry::Selection); }

std::filesystem::path App::replayDatabase() const {
  return settingsPath_.parent_path() / "replays.sqlite3";
}

std::optional<Replay> App::takeRecordedReplay(game::RunResult &result) {
  auto replay = gameplay_->takeReplay(result);
  if (replay) {
    if (state_.replayChart.sha256.empty()) {
      state_.replayChart.sha256 = replayChartHash(chartBytes_);
    }
    replay->data.chart.sha256 = state_.replayChart.sha256;
  }
  return replay;
}

ReplayChart App::replayChartFor(const SongEntry &song,
                                const ChartRef &ref) const {
  auto chart = chartIdentity(state_.library, song, ref);
  if (hasReplayCandidates(replayDatabase(), chart)) {
    chart.sha256 = replayChartHash(
        resources().read(state_.library.resolve(song, ref.file)));
  }
  return chart;
}

std::vector<ReplaySummary> App::replaysFor(const ReplayChart &chart) const {
  return chart.sha256.empty() ? std::vector<ReplaySummary>{}
                              : listReplays(replayDatabase(), chart);
}

bool App::startReplay(ReplayId id) {
  if (stage_ != Stage::SongSelect || screens_.active() ||
      select_->selectedLibraryIndex() < 0) {
    return false;
  }
  state_.replayError.reset();
  pendingReplay_ = id;
  requestStage(Stage::Gameplay, Entry::Replay);
  return true;
}

ResourceId tutorialResource(TutorialKind kind) {
  return gameAssets / "tutorial" /
         (kind == TutorialKind::Advanced ? "advanced.json" : "tutorial.json");
}

bool App::tutorialAvailable(TutorialKind kind) const {
  return resources().exists(tutorialResource(kind));
}

void App::startTutorial(TutorialKind kind) {
  if (stage_ == Stage::Settings && !screens_.active() &&
      tutorialAvailable(kind)) {
    pendingTutorialKind_ = kind;
    requestStage(Stage::Gameplay, Entry::Tutorial);
  }
}

void App::commitTutorial() {
  auto tutorial = std::move(pendingTutorial_.value());
  pendingTutorial_.reset();
  state_.audio.loadSong(tutorial.audio);
  tutorialReturnStage_ =
      stage_ == Stage::Settings ? Stage::Settings : Stage::SongSelect;
  tutorialPlaybackRate_ = state_.playbackRate;
  state_.playbackRate = 1;
  state_.audio.setRate(1);
  const auto windows = JudgeWindows::forLevel(LevelName::Basic)
                           .scaledForTempo(tutorial.chart.barPerMin);
  state_.session = game::Session({std::move(tutorial.chart), windows});
  state_.chartLoaded = true;
  chartBytes_.clear();
  chartAudio_.clear();
  state_.replayChart = {};
  state_.tutorial = std::move(tutorial.hints);
}

void App::leaveTutorial() {
  state_.tutorial.reset();
  state_.session.setPlaying(false);
  state_.chartLoaded = false;
  state_.session = {};
  state_.playbackRate = tutorialPlaybackRate_;
  state_.audio.stop();
  if (libraryStage_ == Stage::RankSelect &&
      tutorialReturnStage_ == Stage::Settings) {
    rankPreview_ = {};
    playRankPreview();
  } else {
    select_->restoreSelection(state_);
  }
  SDL_SetWindowTitle(state_.render.window(),
                     state_.settings.texts()(TextId::AppTitle));
}

void App::retryResult() {
  if (state_.rankOptions && !screens_.active()) {
    rankStage_ = 0;
    rankScores_.clear();
    rankRecording_.clear();
    rankFailed_ = false;
    state_.rankHealth.reset();
    requestStage(Stage::Gameplay, Entry::Rank);
    return;
  }
  requestStage(Stage::Gameplay,
               state_.tutorial ? Entry::Current : Entry::Retry);
}

void App::requestStage(Stage target, Entry entry) {
  if (screens_.active() || content_.importing()) {
    return;
  }

  if (selection_) {
    cancelMenuInput();
  }

  if (stage_ == Stage::Decorations) {
    decorations_->stopMotion();
  }

  if (stage_ == Stage::Gameplay) {
    gameplay_->cancelInput();
  }

  input_.reset();

  if (target == Stage::Gameplay) {
    gameplay_->prepareVisuals(state_.theme());
  }

  pendingStage_ = target;
  pendingEntry_ = entry;
  pendingSong_ = -1;

  if (entry == Entry::Selection || entry == Entry::Replay) {
    pendingSong_ = select_->selectedLibraryIndex();
    pendingChart_ = select_->selectedChartIndex();
  }

  if (entry == Entry::Rank) {
    std::tie(pendingSong_, pendingChart_) = rankStages_.at(rankStage_);
  }

  if (entry == Entry::Tutorial) {
    pendingTutorial_ = loadTutorial(tutorialResource(pendingTutorialKind_),
                                    state_.settings.language);
    state_.audio.prepareSong(pendingTutorial_->audio);
  } else if (entry == Entry::Retry) {
    if (!chartAudio_.empty()) {
      state_.audio.prepareSong(chartAudio_);
    }
  } else if (pendingSong_ >= 0 &&
             pendingSong_ < static_cast<int>(state_.library.songs.size())) {
    const auto &song = state_.library.songs[pendingSong_];
    if (!song.charts.empty()) {
      pendingChart_ = normalizedChartIndex(song, pendingChart_);
      const auto &ref = song.charts[pendingChart_];
      chartTask_.start(chartLoader(song, ref));
      const auto &audio = ref.media.audio;
      if (!audio.empty()) {
        state_.audio.prepareSong(state_.library.resolve(song, audio));
      }
    }
  }

  // Menu visits retain the source selection. Switching between songs and
  // ranks still changes the preview and uses the scene transition.
  keepPreview_ = (selection_ && isLibraryMenu(target)) ||
                 (isLibraryMenu(stage_) &&
                  (target == libraryStage_ || isLibraryMenu(target)));
  const auto timing =
      keepPreview_ ? ui::Transition::menu : ui::Transition::scene;
  screens_.begin(timing);

  // A finishing chart already owns its fade, even if the audio thread
  // is still playing the last buffer when the scene transition starts.
  if (!keepPreview_ && !deferPreviewFade() && state_.audio.isPlaying() &&
      !(stage_ == Stage::Gameplay && state_.session.ending().active())) {
    state_.audio.fadeOut(timing.fadeOut);
  }
}

void App::commitStage() {
  presentation_.captureBackground();
#ifdef SDL_PLATFORM_OPENHARMONY
  if (pendingStage_ == Stage::Gameplay) {
    platform::reportGameScene(platform::GameScene::Loading);
  }
#endif
  if (pendingEntry_ == Entry::Rank || pendingEntry_ == Entry::Replay ||
      pendingEntry_ == Entry::Selection) {
    const bool rank = pendingEntry_ == Entry::Rank;
    auto replayId = std::exchange(pendingReplay_, std::nullopt);
    if (rank && replayingRank_) {
      replayId = rankBest_->stages.at(rankStage_).replayId;
    }
    try {
      state_.replay.reset();
      if (!chartTask_.valid() || !activateChart(pendingSong_, pendingChart_,
                                                replayId, chartTask_.get())) {
        throw std::runtime_error("Chart or replay unavailable");
      }
    } catch (const std::exception &error) {
      dnx::println(stderr, "load gameplay: {}", error.what());
      state_.replay.reset();
      if (!rank && replayId) {
        state_.replayError = TextId::ReplayChartUnavailable;
      }
      pendingStage_ = rank ? Stage::RankSelect : Stage::SongSelect;
    }
  } else if (pendingEntry_ == Entry::Retry) {
    if (state_.chartLoaded) {
      attachChartAudio();
    } else {
      if (state_.replay) {
        state_.replayError = TextId::ReplayChartUnavailable;
      }
      pendingStage_ = Stage::SongSelect;
    }
  } else if (pendingEntry_ == Entry::Tutorial) {
    commitTutorial();
  }

  const bool leavingStartup = stage_ == Stage::Startup;

  if (leavingStartup) {
    startup_.reset();
  }

  if (leavingStartup && pendingStage_ == Stage::SongSelect) {
    stage_ = Stage::SongSelect;
    state_.audio.stop();
    select_->restoreSelection(state_);
    enterSelection();
  } else {
    applyStage(pendingStage_);
  }

  if (stage_ == Stage::Gameplay) {
    selectionDecorations_.clear();
    state_.session.beginLeadIn();
  }
#ifdef SDL_PLATFORM_OPENHARMONY
  reportForegroundGameScene(stage_);
#endif
}

void App::setStage(Stage target) {
  chartTask_.cancel();
  screens_.reset();
  startupReveal_ = false;
  pendingTutorial_.reset();
  presentation_.resetBackgroundTransition();
  applyStage(target);
}

const JudgmentRun &App::judgments() const { return state_.session.judgments(); }

void App::applyStage(Stage target) {
  const Stage previous = stage_;

  if (previous == Stage::Gameplay) {
    gameplay_->cancelInput();
  }

  cancelMenuInput();
  pendingDeletion_.reset();
  if (pendingConfirm_ == PendingConfirm::OverwriteImport) {
    (void)content_.cancelOverwrite(state_);
  }
  pendingConfirm_.reset();
  selection_.reset();

  if (stage_ == Stage::Decorations && target != Stage::Decorations) {
    decorations_->leave();
  }

  if (stage_ == Stage::Calibration && target != Stage::Calibration) {
    calibration_->leave(state_);
  }

  input_.reset();
  state_.session.cancelLeadIn();
  const bool leavingTutorial = state_.tutorial && target != Stage::Gameplay;

  if (leavingTutorial) {
    if (target == Stage::Results) {
      target = tutorialReturnStage_;
    }
    leaveTutorial();
  }

  stage_ = target;

  if (target == Stage::Startup) {
    state_.rankOptions.reset();
    state_.rankHealth.reset();
    state_.replay.reset();
    rankRecording_.clear();
    replayingRank_ = false;
    state_.session.setPlaying(false);
    libraryStage_ = Stage::SongSelect;
    state_.libraryLoaded = false;
    state_.library = {};
    state_.currentSong = 0;
    state_.currentChart = 0;
    state_.chartLoaded = false;
    state_.audio.stop();
    state_.audio.clearCache();
    screens_.context().images().clear();
    presentation_.clear();
    selectionDecorations_.clear();
    gameplay_ = std::make_unique<GameplayStage>();
    gameplay_->setMinimumTouch(uiAssets_.touchSize());
    RDNX_TRACE(gameplay_->timing.enableCapture(settingsPath_.parent_path() /
                                               "gameplay-trace"));
    state_.themes = {};
    state_.themes = loadThemes(content_.themesDirectory());
    std::erase_if(state_.settings.enabledThemes, [&](const std::string &id) {
      return id == defaultThemeId ||
             std::ranges::none_of(
                 state_.themes.entries,
                 [&](const Theme &entry) { return entry.id == id; });
    });
    state_.refreshTheme();
    activeTheme_.clear();
    syncTheme();
    enterStartup();
    return;
  }

  if (target == Stage::Settings) {
    if (previous == Stage::Calibration) {
      if (libraryStage_ == Stage::RankSelect) {
        rankPreview_ = {};
        playRankPreview();
      } else {
        select_->restoreSelection(state_);
      }
    }
    settings_->enter(*this, uiAssets_);
    if (pendingNotice_) {
      auto notice = std::exchange(pendingNotice_, std::nullopt);
      showNotice(std::move(notice->title), std::move(notice->message));
    }
    return;
  }

  if (target == Stage::Calibration) {
    calibration_->enter(*this, state_, uiAssets_);
    return;
  }

  if (target == Stage::Packages) {
    packages_->enter(*this, uiAssets_);
    if (pendingNotice_) {
      auto notice = std::exchange(pendingNotice_, std::nullopt);
      showNotice(std::move(notice->title), std::move(notice->message));
    }
    return;
  }

  if (target == Stage::Decorations) {
    decorations_->enter(state_, screens_.context(), uiAssets_);
    return;
  }

  if (stage_ == Stage::SongSelect) {
    state_.replay.reset();
    state_.session.setPlaying(false);
    if (!leavingTutorial && !isLibraryMenu(previous)) {
      state_.audio.pause();
      if (previous == Stage::RankSelect) {
        select_->restoreSelection(state_);
      } else {
        select_->enter(state_);
      }
    }
    enterSelection();
  } else if (stage_ == Stage::RankSelect) {
    state_.rankOptions.reset();
    state_.rankHealth.reset();
    state_.replay.reset();
    rankRecording_.clear();
    replayingRank_ = false;
    state_.session.setPlaying(false);
    if (!isLibraryMenu(previous) || libraryStage_ != Stage::RankSelect) {
      rankPreview_ = {};
      rankCharts_.clear();
      playRankPreview();
    }
    enterSelection();
  } else if (stage_ == Stage::Results) {
    results_->mount(screens_.context(), uiAssets_);

    if (state_.rankOptions) {
      results_->enterRank(state_, state_.library.ranks.at(selectedRank_),
                          rankScores_, rankFailed_);
      return;
    }

    auto result = state_.session.takeResult();

    if (result) {
      if (auto replay = takeRecordedReplay(*result)) {
        try {
          saveReplays(replayDatabase(), std::span(&*replay, 1));
        } catch (const std::exception &error) {
          dnx::println(stderr, "save replay: {}", error.what());
          state_.replayError = TextId::ReplaySaveError;
        }
      }
    }

    results_->enter(state_, result ? result->score : judgments().score(),
                    result ? result->failed : judgments().failed());
  } else if (stage_ == Stage::Gameplay) {
    syncTheme();
    gameplay_->enter(state_, uiAssets_);
  }
}

void App::step(double dt) {
  if (suspended_) {
    return;
  }
  applyContentUpdate(content_.pollImport(state_));
  pollDialogs();
  if (stage_ == Stage::Startup) {
    if (auto content = startup_->poll()) {
      acceptContent(std::move(*content));
    }

    if (state_.libraryLoaded && startup_->activated() && !screens_.active()) {
      startupReveal_ = true;
      bool firstRun = false;
      try {
        firstRun = initializeReplayDatabase(replayDatabase());
      } catch (const std::exception &error) {
        dnx::println(stderr, "initialize replay database: {}", error.what());
      }
      if (firstRun && tutorialAvailable(TutorialKind::Basic)) {
        pendingTutorialKind_ = TutorialKind::Basic;
        requestStage(Stage::Gameplay, Entry::Tutorial);
      } else {
        requestStage(Stage::SongSelect);
      }
    }
  }

  if (stage_ != Stage::Gameplay && stage_ != Stage::Calibration &&
      (keepPreview_ || !screens_.transition().fadingOut())) {
    state_.audio.updatePreview();
  }

  const bool wasTransitioning = screens_.active();
  const bool chartReady =
      (!chartTask_.valid() || chartTask_.ready()) &&
      (pendingStage_ != Stage::Gameplay || gameplay_->visualsReady());

  if (screens_.advance(dt, chartReady &&
                               (keepPreview_ || state_.audio.songReady()))) {
    commitStage();
  }

  if (!screens_.active()) {
    startupReveal_ = false;
  }

  if (stage_ == Stage::Gameplay) {
    if (state_.session.preparing()) {
      if (!wasTransitioning && state_.session.advanceLeadIn(dt)) {
        input_.reset();
        state_.audio.play();
      }
      return;
    }

    if (gameplay_->update(state_, input_, !screens_.active(), dt) &&
        !screens_.active()) {
      if (state_.rankOptions) {
        auto result = state_.session.takeResult();

        if (!result) {
          return;
        }

        rankScores_.push_back(result->score);
        rankFailed_ = result->failed;

        if (auto replay = takeRecordedReplay(*result)) {
          rankRecording_.push_back(std::move(*replay));
        }

        if (!rankFailed_ && rankStage_ + 1 < rankStages_.size()) {
          state_.rankHealth = result->health;
          ++rankStage_;
          requestStage(Stage::Gameplay, Entry::Rank);
        } else {
          if (!rankRecording_.empty()) {
            try {
              const bool completed =
                  !rankFailed_ && rankRecording_.size() == rankStages_.size();
              const auto result =
                  saveReplays(replayDatabase(), rankRecording_,
                              completed ? rankKey() : std::string{});
              if (completed &&
                  applyRankRewards(state_.library.decorations,
                                   state_.library.ranks.at(selectedRank_),
                                   result.grade,
                                   state_.settings.unlockedDecorations)) {
                saveSettings();
              }
              rankScoreKey_.clear();
            } catch (const std::exception &error) {
              dnx::println(stderr, "save rank replay: {}", error.what());
            }
          }

          requestStage(Stage::Results);
        }
      } else {
        requestStage(state_.tutorial ? tutorialReturnStage_ : Stage::Results);
      }
    }
  } else if (stage_ == Stage::Results && screens_.transition().opacity() > 0) {
    results_->update(dt);
  } else if (stage_ == Stage::Decorations) {
    decorations_->update(dt);
  } else if (stage_ == Stage::Calibration) {
    calibration_->update(dt);
  }
}

void App::enterStartup() {
  const auto &theme = state_.theme();
  startup_ = std::make_unique<StartupStage>();
  state_.audio.loadMusic(theme, "audio.music.startup");
  state_.audio.play(true);
  ThemeLoader loader(state_.render, theme);
  std::optional<AnimationAsset> startupScene;
  const auto loadScene = [&](const ResourceId &file) {
    auto scene = loader.loadAnimation(file);
    if (scene.composition().duration > 60) {
      throw std::invalid_argument("invalid startup animation duration");
    }
    return scene;
  };
  if (const auto clip = theme.startupAnimation()) {
    try {
      startupScene = loadScene(*clip);
    } catch (const std::exception &error) {
      dnx::println(stderr, "theme {} / animations.startup: {}", theme.id,
                   error.what());
      if (!theme.overrides.contains("startup.logo")) {
        if (const auto it = theme.defaults->find("animations.startup");
            it != theme.defaults->end() && it->second != *clip) {
          startupScene = loadScene(it->second);
        }
      }
    }
  }
  startupBackground_ = theme.startupBackground;
  startup_->begin(loader.image("startup.logo"), std::move(startupScene),
                  startupBackground_, state_.settings.texts(),
                  content_.libraryIndex(), content_.musicPackagesDirectory());
  screens_.context().mount(startup_->page());
  screens_.context().setStyle(uiAssets_.menuStyle());
}

void App::enterSelection() {
  const auto mode = stage_ == Stage::SongSelect ? ui::SelectionMode::Songs
                                                : ui::SelectionMode::Ranks;
  libraryStage_ = stage_;
  selection_ = std::make_unique<SelectionScreen>(mode, selectionMotion_,
                                                 selectionDecorations_);
  screens_.context().mount(selection_->page);
  screens_.context().setStyle(uiAssets_.selectionStyle());
  refreshSelection();
  if (pendingNotice_) {
    auto notice = std::exchange(pendingNotice_, std::nullopt);
    showNotice(std::move(notice->title), std::move(notice->message));
  }
}

void App::refreshSelection() {
  if (stage_ == Stage::SongSelect) {
    select_->refresh(*this, state_, *selection_);
  } else {
    refreshRanks();
  }
}

void App::applySelection() {
  using Action = ui::SelectionAction;
  for (const auto &event : selection_->page.takeEvents()) {
    switch (event.action) {
    case Action::Songs:
      requestStage(Stage::SongSelect);
      break;
    case Action::Ranks:
      requestStage(Stage::RankSelect);
      break;
    case Action::Settings:
      openSettings();
      break;
    case Action::Decorations:
      openDecorations();
      break;
    default:
      if (stage_ == Stage::SongSelect) {
        select_->handle(*this, state_, *selection_, event);
      } else {
        handleRank(event);
      }
      break;
    }

    if (screens_.active()) {
      break;
    }
  }
}

void App::applyResults() {
  for (const auto &event : results_->takeEvents()) {
    switch (event.action) {
    case ui::ResultAction::Stage:
      results_->selectStage(state_, event.index);
      break;
    case ui::ResultAction::Retry:
      retryResult();
      return;
    case ui::ResultAction::Continue:
      requestStage(state_.rankOptions ? Stage::RankSelect : Stage::SongSelect);
      return;
    }
  }
}

void App::syncTheme() {
  if (activeTheme_ == state_.theme().id) {
    return;
  }
  const auto &theme = state_.theme();
  state_.audio.loadEffects(theme);
  uiAssets_.load(state_.render, theme);
  activeTheme_ = theme.id;
  if (selection_) {
    screens_.context().setStyle(uiAssets_.selectionStyle());
    selection_->page.invalidateHeading();
    refreshSelection();
  } else if (stage_ == Stage::Settings || stage_ == Stage::Calibration ||
             stage_ == Stage::Packages) {
    screens_.context().setStyle(uiAssets_.menuStyle());
  }
}

void App::drawFrame(float seconds) {
  state_.render.beginFrame(stage_ == Stage::Startup ? startupBackground_
                                                    : Color::rgb(0, 0, 0));

  if (stage_ == Stage::Startup) {
    startup_->update(state_.libraryLoaded, seconds);
    screens_.draw(state_.render.device());
    return;
  }

  const auto source = isLibraryMenu(stage_) || stage_ == Stage::Calibration
                          ? libraryStage_
                          : stage_;
  const bool songSelection = source == Stage::SongSelect;
  const int songIndex =
      songSelection ? select_->selectedLibraryIndex() : state_.currentSong;
  SceneBackground background;
  float decorationRate = 1;
  const bool preparingGameplay = state_.session.preparing();

  if ((source == Stage::RankSelect ||
       (stage_ == Stage::Results && state_.rankOptions)) &&
      selectedRank_ < state_.library.ranks.size()) {
    const auto &rank = state_.library.ranks[selectedRank_];
    background.cover =
        stage_ == Stage::Results ? results_->rankCover(state_) : rank.cover;
    if (source == Stage::RankSelect && selectedRankStage_ &&
        *selectedRankStage_ < rank.stages.size()) {
      if (const auto stage = rankCharts_.at(*selectedRankStage_)) {
        const auto &song = state_.library.songs[stage->first];
        const auto &media = song.charts[stage->second].media;
        if (media.bpm > 0) {
          decorationRate = media.bpm / 180;
        }
        if (!media.cover.empty()) {
          background.cover = state_.library.resolve(song, media.cover);
        }
      }
    }
  } else if (source != Stage::RankSelect && songIndex >= 0 &&
             !(stage_ == Stage::Gameplay && state_.tutorial)) {
    const auto &song = state_.library.songs[songIndex];
    const int chartIndex =
        songSelection ? select_->selectedChartIndex() : state_.currentChart;
    const auto &media = song.charts[chartIndex].media;
    if (songSelection && media.bpm > 0) {
      // CAvatorBehavior::Update scales the character Animator by BPM / 180.
      decorationRate = media.bpm / 180;
    }
    const auto display = stage_ == Stage::Gameplay
                             ? state_.gameOptions().backgroundDisplay
                             : BackgroundDisplay::Image;
    background =
        SceneBackground::forChart(state_.library, song, media, display);
  }

  const auto backgroundTime = background.bga.path.empty() || preparingGameplay
                                  ? std::optional<double>{0}
                                  : state_.session.backgroundTime();
  const auto &transition = screens_.transition();
  const float opacity = transition.opacity();
  const float shade = pageShade(stage_, state_.settings);
  const float blend = transition.fadingOut() || startupReveal_ ? 1.f : opacity;
  const bool backgroundReady = presentation_.background(
      state_.render, background, backgroundTime, blend,
      transition.fadingOut()
          ? std::lerp(pageShade(pendingStage_, state_.settings), shade, opacity)
          : shade,
      seconds, selection_ ? &screens_.context().images() : nullptr);

  if (startupReveal_) {
    transition.drawReveal(state_.render.canvas(), tint(startupBackground_));
  }

  if (stage_ != Stage::Gameplay) {
    if (stage_ == Stage::Settings) {
      settings_->prepare(*this, uiAssets_);
    } else if (stage_ == Stage::Calibration) {
      calibration_->prepare(*this, uiAssets_);
    } else if (stage_ == Stage::Packages) {
      packages_->prepare(*this, uiAssets_);
    } else if (selection_) {
      selection_->prepare(state_, screens_.context().images(), seconds,
                          decorationRate);
    } else if (stage_ == Stage::Decorations) {
      decorations_->prepare(state_, screens_.context(), decorationRate);
    }
    screens_.draw(state_.render.device(), backgroundReady);
    return;
  }

  ui::HudAction gameAction = ui::HudAction::None;
  RDNX_TRACE(gameplay_->timing.background(backgroundReady));
  screens_.drawImmediate(state_.render.device(), backgroundReady, [&] {
    gameAction = gameplay_->draw(state_, seconds);
    RDNX_TRACE(gameplay_->timing.hud());
  });

  if (gameAction == ui::HudAction::Pause ||
      gameAction == ui::HudAction::Resume) {
    setPlayback(gameAction == ui::HudAction::Resume);
  } else if (gameAction == ui::HudAction::Exit) {
    requestStage(state_.rankOptions ? Stage::RankSelect
                 : state_.tutorial  ? tutorialReturnStage_
                                    : Stage::SongSelect);
  } else if (gameAction == ui::HudAction::Retry) {
    retryResult();
  }
}

void App::render(float seconds) {
  drawFrame(seconds);
  RDNX_TRACE(gameplay_->timing.compose());
  state_.render.endFrame();
}

void App::processEvents() {
  input_.beginFrame();
  SDL_Event event;

  while (SDL_PollEvent(&event)) {
    const bool blocked = screens_.active() || suspended_;
    const auto pointEvent =
        blocked ? std::nullopt : logicalPointer(event, state_.render);
    const bool consumed = pointEvent && stage_ == Stage::Gameplay &&
                          gameplay_->consume(state_, *pointEvent);
    const bool pointer = pointEvent && !consumed && input_.push(*pointEvent);
    bool decorationHandled = false;

    if (pointer) {
      const auto &point = input_.events().back();
      if (selection_) {
        decorationHandled = selection_->processDecorationInput(
            point,
            screens_.context().popupOpen() || selection_->page.dialog().open());
      } else if (stage_ == Stage::Decorations) {
        decorationHandled = decorations_->processInput(point);
      } else if (stage_ == Stage::Calibration) {
        decorationHandled = calibration_->handlePointer(*this, state_, point);
      }
    }

    if (selection_ || stage_ == Stage::Settings ||
        stage_ == Stage::Calibration || stage_ == Stage::Packages ||
        stage_ == Stage::Results || stage_ == Stage::Decorations ||
        (stage_ == Stage::Startup && startup_->dialogOpen())) {
      if (!blocked && !decorationHandled) {
        processMenuInput(event, pointer ? &input_.events().back() : nullptr);
      }
    }

    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      cancelMenuInput();
      if (stage_ == Stage::Gameplay) {
        gameplay_->cancelInput();
      }
      input_.reset();
      decorations_->stopMotion();
    }

    if (event.type == SDL_EVENT_RENDER_TARGETS_RESET ||
        event.type == SDL_EVENT_RENDER_DEVICE_RESET) {
      screens_.invalidate();
      if (event.type == SDL_EVENT_RENDER_DEVICE_RESET) {
        uiAssets_.invalidateIcons();
      }
      if (selection_) {
        selection_->page.invalidateHeading();
      }
    }

    if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
        event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
      uiAssets_.refreshTouch();
      screens_.context().setMinimumTouch(uiAssets_.touchSize());
      gameplay_->setMinimumTouch(uiAssets_.touchSize());
    }

    if (event.type == SDL_EVENT_QUIT) {
      quit_ = true;
    }
  }

  if (stage_ == Stage::Startup && !startup_->dialogOpen() &&
      !screens_.active() &&
      input_.pressedInside(0, 0, canvas::width, canvas::height)) {
    startup_->activate();
  }

  for (const auto event : lifecycle_->takeEvents()) {
    handleLifecycle(event);
  }
}

void App::handleLifecycle(platform::LifecycleEvent event) {
  if (event == platform::LifecycleEvent::Suspend && !suspended_) {
    cancelMenuInput();

    if (stage_ == Stage::Gameplay) {
      gameplay_->cancelInput();
    }

    input_.reset();
    decorations_->stopMotion();
    resumeAudio_ =
        (state_.audio.isPlaying() || state_.audio.isFailureSoundPlaying()) &&
        (stage_ != Stage::Gameplay || state_.session.ending().active());

    if (stage_ == Stage::Gameplay && !state_.session.ending().active()) {
      state_.session.setPlaying(false);
    }

    state_.audio.pause();
    suspended_ = true;
#ifdef SDL_PLATFORM_OPENHARMONY
    platform::reportGameScene(platform::GameScene::Ended);
#endif
  } else if (event == platform::LifecycleEvent::Resume && suspended_) {
    suspended_ = false;
    resetClock_ = true;
    if (resumeAudio_) {
      state_.audio.play();
    }
    resumeAudio_ = false;
#ifdef SDL_PLATFORM_OPENHARMONY
    reportForegroundGameScene(stage_);
#endif
  }
}

void App::stepFrame(double dt) {
  processEvents();
  if (stage_ == Stage::Settings) {
    settings_->apply(*this, state_);
  } else if (stage_ == Stage::Calibration) {
    calibration_->apply(*this, state_);
  } else if (stage_ == Stage::Packages) {
    packages_->apply(*this, state_);
  } else if (!screens_.active() && !suspended_) {
    if (selection_) {
      applySelection();
    } else if (stage_ == Stage::Results) {
      applyResults();
    } else if (stage_ == Stage::Decorations) {
      decorations_->apply(*this, state_);
    }
  }
  syncTheme();
  step(dt);
  render(suspended_ ? 0.f : static_cast<float>(dt));
}

void App::runLoop(std::optional<double> seconds) {
  auto previous = platform::ticks();
  const auto start = previous;
  double nextReport = .5;
  std::uint64_t frames = 0;

  if (seconds) {
    dnx::println(stderr, "run: mode={} playing={} audioLoaded={}",
                 frameModeName(state_.settings.frameMode),
                 state_.session.playing(), state_.audio.isLoaded());
  }

  while (!quit_) {
    RDNX_TRACE(gameplay_->timing.begin(
        stage_ == Stage::Gameplay ||
        (screens_.active() && pendingStage_ == Stage::Gameplay)));
    processEvents();
    RDNX_TRACE(gameplay_->timing.input());

    if (stage_ == Stage::Settings) {
      settings_->apply(*this, state_);
    } else if (stage_ == Stage::Calibration) {
      calibration_->apply(*this, state_);
    } else if (stage_ == Stage::Packages) {
      packages_->apply(*this, state_);
    } else if (!screens_.active() && !suspended_) {
      if (selection_) {
        applySelection();
      } else if (stage_ == Stage::Results) {
        applyResults();
      } else if (stage_ == Stage::Decorations) {
        decorations_->apply(*this, state_);
      }
    }

    syncTheme();
    const auto now = platform::ticks();
    const double dt =
        resetClock_ ? 0 : std::chrono::duration<double>(now - previous).count();
    resetClock_ = false;
    previous = now;
    step(dt);
    RDNX_TRACE(gameplay_->timing.setup());
    render(suspended_ ? 0.f : static_cast<float>(dt));
    RDNX_TRACE(gameplay_->timing.finish(
        state_, input_, stage_ == Stage::Gameplay && !suspended_));

    if (!seconds) {
      continue;
    }

    ++frames;
    const double elapsed =
        std::chrono::duration<double>(platform::ticks() - start).count();

    if (elapsed >= nextReport) {
      const auto &score = state_.session.judgments().score();
      dnx::println(stderr,
                   "run t={:.1f}s audioPos={:.3f}s playing={} bar={:.3f} "
                   "fps={:.1f} P={} G={} M={}",
                   elapsed, state_.audio.position(), state_.audio.isPlaying(),
                   state_.session.nowBars(), fps(), score.perfect, score.good,
                   score.miss);
      nextReport += .5;
    }

    if (elapsed >= *seconds) {
      dnx::println(
          stderr, "frames={} elapsed={:.3f}s averageFPS={:.2f} mode={}", frames,
          elapsed, frames / elapsed, frameModeName(state_.settings.frameMode));
      break;
    }
  }
}

void App::run() { runLoop(std::nullopt); }
void App::runFor(double seconds) { runLoop(seconds); }

void App::shutdown() {
  content_.shutdown();
  chartTask_.reset();

  if (select_ && state_.libraryLoaded && stage_ != Stage::Startup) {
    auto saved = ViewerSettings::load(settingsPath_);
    saved.librarySelection = state_.settings.librarySelection;
    saved.save(settingsPath_);
  }

  startup_.reset();
  lifecycle_.reset();

  if (selection_) {
    cancelMenuInput();
  }

  screens_.reset();
  screens_.context().images().clear();
  uiAssets_.clear();
  activeTheme_.clear();
  selection_.reset();
  selectionDecorations_.clear();
  results_.reset();
  decorations_.reset();
  packages_.reset();
  calibration_.reset();
  settings_.reset();
  gameplay_.reset();
  select_.reset();
  presentation_.clear();
  state_.audio.shutdown();
  state_.render.shutdown();
  SDL_Quit();
}

} // namespace dnx

#include "dnx/app.h"
#include "dnx/music_package.h"
#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "dnx/print.h"
#include "dnx/resources.h"
#include "dnx/window.h"

#include <SDL3/SDL.h>
#include <cstdint>

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <tuple>

#include "dnx/selection_screen.h"
#include "dnx/stage_decorations.h"
#include "dnx/stage_gameplay.h"
#include "dnx/stage_results.h"
#include "dnx/stage_settings.h"
#include "dnx/stage_songselect.h"
#include "dnx/stage_startup.h"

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

bool usesLegacyUI(Stage stage) {
  return stage == Stage::Startup || stage == Stage::Decorations ||
         stage == Stage::Results;
}

bool isLibraryMenu(Stage stage) {
  return stage == Stage::Settings || stage == Stage::Decorations;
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

bool App::init(const ResourceId &libraryIndex,
               const std::filesystem::path &settingsFile,
               const std::optional<std::filesystem::path> &musicPackages,
               StartupMode startup,
               const std::optional<std::filesystem::path> &themes) {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    dnx::println(stderr, "SDL_Init: {}", SDL_GetError());
    return false;
  }

  lifecycle_ = std::make_unique<platform::LifecycleMonitor>();
  // The interface consumes SDL finger events directly, including cancellation.
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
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
  state_.render.device().setFrameMode(state_.settings.frameMode);
  state_.audio.setVolume(state_.settings.volume);
  state_.audio.setBgmVolume(state_.settings.bgmVolume);
  state_.audio.setEffectsVolume(state_.settings.hitSoundVolume);
  dnx::println(stderr, "renderer ready: {}", state_.render.driverName());

  state_.themes = loadThemes(themes.value_or(platform::themesDirectory()));
  const auto &theme = state_.themes.selected(state_.settings.gameplayTheme);
  if (theme.id != state_.settings.gameplayTheme) {
    dnx::println(stderr, "theme {} not available, using default",
                 state_.settings.gameplayTheme);
  }
  state_.settings.gameplayTheme = theme.id;
  interface_.init(state_.render);
  syncTheme();
  settings_ = std::make_unique<SettingsStage>(screens_.context());
  decorations_ = std::make_unique<DecorationStage>();
  results_ = std::make_unique<ResultsStage>();
  select_ = std::make_unique<SongSelectStage>();
  gameplay_ = std::make_unique<GameplayStage>();
  const auto directory =
      musicPackages.value_or(platform::musicPackagesDirectory());
  if (startup == StartupMode::Interactive) {
    stage_ = Stage::Startup;
    startup_ = std::make_unique<StartupStage>();
#ifdef SDL_PLATFORM_OPENHARMONY
    reportForegroundGameScene(stage_);
#endif
    state_.audio.loadMusic(theme, "audio.music.startup");
    state_.audio.play(true);
    startup_->begin(theme.image(state_.render, "startup.logo"), libraryIndex,
                    directory);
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

void App::acceptContent(StartupContent content) {
  state_.library = std::move(content.library);
  std::ranges::sort(state_.library.ranks, [&](const auto &a, const auto &b) {
    const auto &packages = state_.library.packages;
    return std::tie(packages[a.packageIndex].id, a.order, a.id) <
           std::tie(packages[b.packageIndex].id, b.order, b.id);
  });
  state_.libraryLoaded = true;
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
  dnx::println(stderr, "library: {} songs, {} charts",
               state_.library.songs.size(), chartCount(state_.library));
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
  const ChartRef &ref = song.charts[chartIndex];

  if (state_.tutorial) {
    leaveTutorial();
  }
  auto bytes = resources().read(state_.library.resolve(song, ref.file));
  auto replayChart = chartIdentity(state_.library, song, ref);
  if (replayId) {
    replayChart.sha256 = replayChartHash(bytes);
    state_.replay = loadReplay(replayDatabase(), replayChart, *replayId);
    if (!state_.replay) {
      return false;
    }
  }
  auto chart = parseChart(bytes);
  chart.difficulty = ref.difficulty;
  const auto &options = state_.gameOptions();
  auto prepared = prepareChart(
      std::move(chart), {options.mirror, options.narrow, options.judgeMode});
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

void App::attachChartAudio() {
  if (!chartAudio_.empty()) {
    state_.audio.loadSong(chartAudio_);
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
  if (selection_)
    requestStage(Stage::Settings);
}

void App::closeSettings() {
  if (stage_ == Stage::Settings)
    requestStage(libraryStage_);
}

void App::openDecorations() {
  if (selection_)
    requestStage(Stage::Decorations);
}

void App::closeDecorations() {
  if (stage_ == Stage::Decorations)
    requestStage(libraryStage_);
}

void App::setPlayback(bool playing) {
  if (state_.session.preparing() || state_.session.ending().active())
    return;
  if (playing != state_.session.playing()) {
    input_.reset();
    gameplay_->cancelInput();
  }
  state_.session.setPlaying(playing);
  if (playing)
    state_.audio.play();
  else
    state_.audio.pause();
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
void App::startTutorial() {
  if (stage_ == Stage::Settings && !screens_.active()) {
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
  if (screens_.active()) {
    return;
  }
  touchUi().cancel();
  if (selection_)
    cancelMenuInput();
  if (stage_ == Stage::Decorations) {
    decorations_->stopMotion();
  }
  if (stage_ == Stage::Gameplay) {
    gameplay_->cancelInput();
    input_.reset();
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
    pendingTutorial_ = loadTutorial(gameAssets / "tutorial/tutorial.json",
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
      const auto &audio = song.charts[pendingChart_].media.audio;
      if (!audio.empty()) {
        state_.audio.prepareSong(state_.library.resolve(song, audio));
      }
    }
  }
  // Menu visits retain the source selection. Switching between songs and
  // ranks still changes the preview and uses the scene transition.
  keepPreview_ = (selection_ && isLibraryMenu(target)) ||
                 (isLibraryMenu(stage_) && target == libraryStage_);
  const auto timing =
      keepPreview_ ? ui::Transition::menu : ui::Transition::scene;
  screens_.begin(timing);
  // A finishing chart already owns its fade, even if the audio thread
  // is still playing the last buffer when the scene transition starts.
  if (!keepPreview_ && state_.audio.isPlaying() &&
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
      if (!loadChartAt(pendingSong_, pendingChart_, replayId)) {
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
    state_.session.beginLeadIn();
  }
#ifdef SDL_PLATFORM_OPENHARMONY
  reportForegroundGameScene(stage_);
#endif
}
void App::setStage(Stage target) {
  screens_.reset();
  startupReveal_ = false;
  pendingTutorial_.reset();
  presentation_.resetBackgroundTransition();
  applyStage(target);
}
const JudgmentRun &App::judgments() const { return state_.session.judgments(); }
void App::applyStage(Stage target) {
  touchUi().cancel();
  const Stage previous = stage_;
  if (previous == Stage::Gameplay)
    gameplay_->cancelInput();
  cancelMenuInput();
  selection_.reset();
  if (stage_ == Stage::Decorations && target != Stage::Decorations) {
    decorations_->leave();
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
  if (target == Stage::Settings) {
    settings_->enter(*this, interface_);
    return;
  }
  if (target == Stage::Decorations) {
    decorations_->enter();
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
    gameplay_->enter(state_, interface_.assets());
  }
}

void App::step(double dt) {
  if (suspended_) {
    return;
  }
  if (stage_ == Stage::Startup) {
    startup_->update(dt);
    if (startup_->ready()) {
      acceptContent(startup_->takeContent());
    }
    if (state_.libraryLoaded && startup_->activated() && !screens_.active()) {
      startupReveal_ = true;
      bool firstRun = false;
      try {
        firstRun = initializeReplayDatabase(replayDatabase());
      } catch (const std::exception &error) {
        dnx::println(stderr, "initialize replay database: {}", error.what());
      }
      if (firstRun) {
        requestStage(Stage::Gameplay, Entry::Tutorial);
      } else {
        requestStage(Stage::SongSelect);
      }
    }
  }
  const bool wasTransitioning = screens_.active();
  if (screens_.advance(dt, keepPreview_ || state_.audio.songReady())) {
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
        if (!result)
          return;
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
  }
}

void App::enterSelection() {
  const auto mode = stage_ == Stage::SongSelect ? ui::SelectionMode::Songs
                                                : ui::SelectionMode::Ranks;
  libraryStage_ = stage_;
  selection_ = std::make_unique<SelectionScreen>(mode, selectionMotion_);
  screens_.context().mount(selection_->page);
  selection_->configure(state_, interface_, screens_.context());
  refreshSelection();
}

void App::refreshSelection() {
  if (stage_ == Stage::SongSelect)
    select_->refresh(*this, *selection_);
  else
    refreshRanks();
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
      if (stage_ == Stage::SongSelect)
        select_->handle(*this, *selection_, event);
      else
        handleRank(event);
      break;
    }
    if (screens_.active())
      break;
  }
}

void App::syncTheme() {
  if (activeTheme_ == state_.settings.gameplayTheme)
    return;
  const auto &theme = state_.theme();
  state_.audio.loadEffects(theme);
  interface_.useTheme(state_.render, theme);
  activeTheme_ = theme.id;
}

void App::drawFrame(float seconds) {
  state_.render.beginFrame(stage_ == Stage::Startup ? Color::white()
                                                    : Color::rgb(0, 0, 0));
  if (usesLegacyUI(stage_))
    interface_.beginFrame();
  if (stage_ == Stage::Startup) {
    screens_.drawImmediate(state_.render.device(), true, [&] {
      startup_->draw(state_.render, state_.libraryLoaded,
                     state_.settings.texts());
      interface_.endFrame(state_.render, screens_.popupLayer(), seconds);
    });
    return;
  }
  const auto source = isLibraryMenu(stage_) ? libraryStage_ : stage_;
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
        if (media.bpm > 0)
          decorationRate = media.bpm / 180;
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
      seconds);
  if (startupReveal_) {
    state_.render.fillRect(
        0, 0, canvas::width, canvas::height,
        {255, 255, 255, static_cast<std::uint8_t>((1 - opacity) * 255)});
  }
  if (stage_ == Stage::Settings) {
    settings_->prepare(*this, interface_);
    screens_.draw(state_.render.device(), backgroundReady);
    return;
  }
  if (selection_) {
    auto &screen = *selection_;
    if (screen.configure(state_, interface_, screens_.context()))
      refreshSelection();
    screen.page.prepare(state_.render.device(), seconds);
    if (stage_ == Stage::RankSelect)
      prepareRankCovers();
    screens_.draw(state_.render.device(), backgroundReady, [&](float alpha) {
      screen.drawDecoration(state_, seconds, decorationRate, alpha);
      if (!songSelection || songIndex >= 0)
        screen.drawBadge(state_.render, alpha, seconds);
    });
    return;
  }
  ResultAction result = ResultAction::None;
  ui::HudAction gameAction = ui::HudAction::None;
  screens_.drawImmediate(state_.render.device(), backgroundReady, [&] {
    if (stage_ == Stage::Gameplay) {
      gameAction = gameplay_->draw(state_, seconds);
      return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.f);
    ImGui::BeginDisabled(screens_.active());
    if (stage_ == Stage::Results) {
      result = results_->draw(state_);
    } else if (stage_ == Stage::Decorations) {
      decorations_->draw(*this, decorationRate);
    }
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    interface_.endFrame(state_.render, screens_.popupLayer(), seconds);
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
  if (result == ResultAction::Retry) {
    retryResult();
  } else if (result == ResultAction::Library) {
    requestStage(state_.rankOptions ? Stage::RankSelect : Stage::SongSelect);
  }
}
void App::render(float seconds) {
  drawFrame(seconds);
  state_.render.endFrame();
}
void App::processEvents() {
  const bool legacy = usesLegacyUI(stage_);
  if (legacy)
    interface_.ensureLegacy();
  input_.beginFrame();
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    const auto pointEvent = logicalPointer(event, state_.render);
    const bool consumed = pointEvent && stage_ == Stage::Gameplay &&
                          (screens_.active() || suspended_ ||
                           gameplay_->consume(state_, *pointEvent));
    const bool pointer = pointEvent && !consumed && input_.push(*pointEvent);
    bool decorationHandled = false;
    if (pointer && !screens_.active()) {
      const auto &point = input_.events().back();
      if (selection_) {
        decorationHandled = selection_->processDecorationInput(
            point, screens_.context().popupOpen());
      } else if (stage_ == Stage::Decorations) {
        decorationHandled = decorations_->processInput(point);
      }
    }
    if (selection_ || stage_ == Stage::Settings) {
      if (!screens_.active() && !suspended_ && !decorationHandled)
        processMenuInput(event, pointer ? &input_.events().back() : nullptr);
    } else if (legacy && !decorationHandled) {
      interface_.processEvent(event);
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      cancelMenuInput();
      if (stage_ == Stage::Gameplay)
        gameplay_->cancelInput();
      input_.reset();
      decorations_->stopMotion();
    }
    if (event.type == SDL_EVENT_RENDER_TARGETS_RESET ||
        event.type == SDL_EVENT_RENDER_DEVICE_RESET) {
      screens_.invalidate();
      if (selection_)
        selection_->page.invalidateHeading();
    }
    if (event.type == SDL_EVENT_QUIT) {
      quit_ = true;
    }
  }
  if (stage_ == Stage::Startup && !screens_.active() &&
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
    if (stage_ == Stage::Gameplay)
      gameplay_->cancelInput();
    input_.reset();
    touchUi().cancel();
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
    processEvents();
    if (stage_ == Stage::Settings)
      settings_->apply(*this);
    else if (selection_ && !screens_.active() && !suspended_)
      applySelection();
    syncTheme();
    const auto now = platform::ticks();
    const double dt =
        resetClock_ ? 0 : std::chrono::duration<double>(now - previous).count();
    resetClock_ = false;
    previous = now;
    step(dt);
    render(suspended_ ? 0.f : static_cast<float>(dt));
    ++frames;
    const double elapsed =
        std::chrono::duration<double>(platform::ticks() - start).count();
    if (seconds && elapsed >= nextReport) {
      const auto &score = state_.session.judgments().score();
      dnx::println(stderr,
                   "run t={:.1f}s audioPos={:.3f}s playing={} bar={:.3f} "
                   "fps={:.1f} P={} G={} M={}",
                   elapsed, state_.audio.position(), state_.audio.isPlaying(),
                   state_.session.nowBars(), fps(), score.perfect, score.good,
                   score.miss);
      nextReport += .5;
    }
    if (seconds && elapsed >= *seconds) {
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
  if (select_ && state_.libraryLoaded && stage_ != Stage::Startup) {
    auto saved = ViewerSettings::load(settingsPath_);
    saved.librarySelection = state_.settings.librarySelection;
    saved.save(settingsPath_);
  }
  startup_.reset();
  lifecycle_.reset();
  if (selection_)
    cancelMenuInput();
  screens_.reset();
  interface_.shutdown();
  activeTheme_.clear();
  selection_.reset();
  results_.reset();
  decorations_.reset();
  settings_.reset();
  gameplay_.reset();
  select_.reset();
  presentation_.clear();
  state_.audio.shutdown();
  state_.render.shutdown();
  SDL_Quit();
}

} // namespace dnx

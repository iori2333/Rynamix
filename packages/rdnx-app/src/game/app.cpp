#include "dnx/app.h"
#include "dnx/hit_sound.h"
#include "dnx/music_package.h"
#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "dnx/print.h"
#include "dnx/resources.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <stdexcept>
#include <string_view>

#include "dnx/stage_gameplay.h"
#include "dnx/stage_decorations.h"
#include "dnx/stage_results.h"
#include "dnx/stage_settings.h"
#include "dnx/stage_songselect.h"
#include "dnx/stage_startup.h"

namespace dnx {

namespace {
const auto tutorialAudio = gameAssets / "audio/tutorial6.ogg";

int normalizedChartIndex(const SongEntry &song, int index) {
  return index >= 0 && index < static_cast<int>(song.charts.size()) ? index : 0;
}

ReplayChart chartIdentity(const Library &library, const SongEntry &song,
                          const ChartRef &ref) {
  return {library.songKey(song), song.id, ref.mapId, {}, ref.difficulty};
}

#ifdef SDL_PLATFORM_OPENHARMONY
void reportForegroundGameScene(int stage) {
  using platform::GameScene;
  const auto scene = stage == 4   ? GameScene::Startup
                     : stage == 1 ? GameScene::Playing
                                  : GameScene::Menu;
  platform::reportGameScene(scene);
}
#endif

constexpr int kWinW = 1280;
constexpr int kWinH = 720;
float pageShade(int stage, const ViewerSettings &settings) {
  return stage == 1 ? settings.gameplayBackgroundTransparency * 255 : 190.f;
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
               StartupMode startup) {
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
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

  SDL_Window *win = platform::createWindow("Rynamix", kWinW, kWinH);
  if (!win) {
    dnx::println(stderr, "SDL_CreateWindow: {}", SDL_GetError());
    return false;
  }
  if (!state_.render.init(win, kWinW, kWinH,
                          state_.settings.rendererBackend)) {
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
  framePacer_.setMode(state_.render.handle(), state_.settings.frameMode);
  state_.audio.setVolume(state_.settings.volume);
  state_.audio.hitSound().setVolume(state_.settings.hitSoundVolume);
  dnx::println(stderr, "renderer ready: {}", state_.render.driverName());

  interface_.init(state_.render);
  settings_ = std::make_unique<SettingsStage>();
  decorations_ = std::make_unique<DecorationStage>();
  results_ = std::make_unique<ResultsStage>();
  select_ = std::make_unique<SongSelectStage>();
  gameplay_ = std::make_unique<GameplayStage>();
  const auto directory =
      musicPackages.value_or(platform::musicPackagesDirectory());
  if (startup == StartupMode::Interactive) {
    stage_ = 4;
    startup_ = std::make_unique<StartupStage>();
#ifdef SDL_PLATFORM_OPENHARMONY
    reportForegroundGameScene(stage_);
#endif
    state_.audio.load(gameAssets / "audio" / "intro_loop.ogg");
    state_.audio.play(true);
    startup_->begin(state_.render, libraryIndex, directory);
  } else {
    acceptContent(loadStartupContent(libraryIndex, directory));
    select_->restoreSelection(state_);
  }
  return true;
}

void App::acceptContent(StartupContent content) {
  state_.library = std::move(content.library);
  state_.layout = std::move(content.layout);
  state_.calibration = std::move(content.calibration);
  state_.libraryLoaded = true;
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

bool App::loadChartAt(int songIndex, int chartIndex) {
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
  auto chart = parseChart(bytes);
  const float authoredOffset = chart.timeOffset;
  chart.timeOffset =
      state_.calibration.offsetFor(chart.songId, chart.mapId, authoredOffset);
  dnx::println(stderr, "timing: {} offset {:.6f} -> {:.6f} bars", chart.mapId,
               authoredOffset, chart.timeOffset);
  if (state_.settings.gameOptions.mirror) {
    for (auto &note : chart.notes) {
      note.position = 5.f - note.position - note.width;
    }
    std::swap(chart.notesLeft, chart.notesRight);
    std::swap(chart.leftRegion, chart.rightRegion);
  }
  applyNarrow(chart, state_.settings.gameOptions.narrow);

  chart.difficulty = ref.difficulty;
  if (state_.replay) {
    replayChart.sha256 = state_.replay->chart.sha256;
    if (state_.replay->chart != replayChart ||
        replayChartSignature(chart) != state_.replay->chartSignature ||
        replayChartHash(bytes) != replayChart.sha256) {
      return false;
    }
  }
  state_.chart = std::move(chart);
  state_.chart.mapId = ref.mapId;
  state_.chart.songName = song.name;
  state_.chart.level = ref.level;
  state_.chart.bpm = ref.media.bpm;
  state_.windows = JudgeWindows::forDifficulty(ref.difficulty)
                       .scaledForTempo(state_.chart.barPerMin,
                                       state_.settings.gameOptions.judgeMode);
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

void App::seekBars(double bars) { gameplay_->seek(state_, bars); }

void App::saveSettings() { state_.settings.save(settingsPath_); }
void App::applySettings(bool persist) {
  if (framePacer_.mode() != state_.settings.frameMode) {
    framePacer_.setMode(state_.render.handle(), state_.settings.frameMode);
  }
  state_.audio.setVolume(state_.settings.volume);
  state_.audio.hitSound().setVolume(state_.settings.hitSoundVolume);
  if (persist) {
    saveSettings();
  }
}
void App::setFrameMode(FrameMode mode, bool persist) {
  state_.settings.frameMode = mode;
  applySettings(persist);
}
void App::openSettings() {
  if (stage_ == 0) {
    touchUi().cancel();
    stage_ = 2;
  }
}
void App::closeSettings() {
  saveSettings();
  touchUi().cancel();
  stage_ = 0;
}
void App::openDecorations() {
  if (stage_ == 0) {
    touchUi().cancel();
    decorations_->enter();
    stage_ = decorationStage;
  }
}
void App::closeDecorations() {
  touchUi().cancel();
  stage_ = 0;
}
void App::togglePlayback() {
  if (gameplayLeadIn_ > 0) {
    return;
  }
  state_.playing = !state_.playing;
  if (state_.playing) {
    state_.audio.play();
  } else {
    state_.audio.pause();
  }
}
void App::restartPlayback() {
  gameplayLeadIn_ = 0;
  gameplay_->restart(state_);
  state_.playing = true;
  state_.audio.play();
}
void App::startSelected() { requestStage(1, Entry::Selection); }
std::filesystem::path App::replayDatabase() const {
  return settingsPath_.parent_path() / "replays.sqlite3";
}
ReplayChart App::replayChartFor(const SongEntry &song, const ChartRef &ref) const {
  auto chart = chartIdentity(state_.library, song, ref);
  if (hasReplayCandidates(replayDatabase(), chart)) {
    chart.sha256 =
        replayChartHash(resources().read(state_.library.resolve(song, ref.file)));
  }
  return chart;
}
std::vector<ReplaySummary> App::replaysFor(const ReplayChart &chart) const {
  return chart.sha256.empty() ? std::vector<ReplaySummary>{}
                              : listReplays(replayDatabase(), chart);
}
std::optional<Replay> App::replayFor(const ReplayChart &chart, std::int64_t id) const {
  return loadReplay(replayDatabase(), chart, id);
}
bool App::startReplay(Replay replay) {
  if (stage_ != 0 || transition_.active() || replay.frames.empty() ||
      select_->selectedLibraryIndex() < 0) {
    return false;
  }
  const auto &song = state_.library.songs[select_->selectedLibraryIndex()];
  const auto &ref = song.charts[select_->selectedChartIndex()];
  if (state_.library.songKey(song) != replay.chart.songKey ||
      ref.mapId != replay.chart.chartId || ref.difficulty != replay.chart.difficulty) {
    return false;
  }
  state_.replayError.clear();
  pendingReplay_ = std::move(replay);
  requestStage(1, Entry::Replay);
  return true;
}
void App::startTutorial() {
  if (stage_ == 2 && !transition_.active()) {
    saveSettings();
    requestStage(1, Entry::Tutorial);
  }
}
void App::loadTutorial() {
  auto chart = loadChart(gameAssets / "data/tutorial.json");
  state_.audio.loadSong(tutorialAudio);
  tutorialReturnStage_ = stage_ == 2 ? 2 : 0;
  tutorialPlaybackRate_ = state_.playbackRate;
  state_.playbackRate = 1;
  state_.audio.setRate(1);
  state_.chart = std::move(chart);
  state_.chartLoaded = true;
  chartBytes_.clear();
  chartAudio_.clear();
  state_.replayChart = {};
  state_.tutorial = true;
  state_.windows = JudgeWindows::forLevel(LevelName::Basic)
                       .scaledForTempo(state_.chart.barPerMin);
}
void App::leaveTutorial() {
  state_.tutorial = false;
  state_.playing = false;
  state_.chartLoaded = false;
  state_.chart = {};
  state_.playbackRate = tutorialPlaybackRate_;
  state_.audio.stop();
  select_->restoreSelection(state_);
  SDL_SetWindowTitle(SDL_GetRenderWindow(state_.render.handle()), "Rynamix");
}
void App::retryResult() {
  requestStage(1, state_.tutorial ? Entry::Current : Entry::Retry);
}
void App::requestStage(int which, Entry entry) {
  if (transition_.active()) {
    return;
  }
  touchUi().cancel();
  if (stage_ == 0) {
    select_->stopDecoration();
  }
  pendingStage_ = which;
  pendingEntry_ = entry;
  pendingSong_ = -1;
  if (entry == Entry::Selection || entry == Entry::Replay) {
    pendingSong_ = select_->selectedLibraryIndex();
    pendingChart_ = select_->selectedChartIndex();
  }
  if (entry == Entry::Tutorial) {
    state_.audio.prepareSong(tutorialAudio);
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
  transition_.begin(pageShade(stage_, state_.settings),
                    pageShade(which, state_.settings));
  if (state_.audio.isPlaying()) {
    state_.audio.fadeOut(SceneTransition::outDuration);
  }
}
void App::commitStage() {
  presentation_.captureBackground();
#ifdef SDL_PLATFORM_OPENHARMONY
  if (pendingStage_ == 1) {
    platform::reportGameScene(platform::GameScene::Loading);
  }
#endif
  if (pendingEntry_ == Entry::Replay) {
    state_.replay = std::exchange(pendingReplay_, std::nullopt);
    if (!loadChartAt(pendingSong_, pendingChart_)) {
      state_.replay.reset();
      state_.replayError = "谱面已更新或不可用，无法播放此回放";
      pendingStage_ = 0;
    }
  } else if (pendingEntry_ == Entry::Selection &&
             !loadChartAt(pendingSong_, pendingChart_)) {
    pendingStage_ = 0;
  } else if (pendingEntry_ == Entry::Retry) {
    if (state_.chartLoaded) {
      attachChartAudio();
    } else {
      if (state_.replay) {
        state_.replayError = "谱面已更新或不可用，无法播放此回放";
      }
      pendingStage_ = 0;
    }
  } else if (pendingEntry_ == Entry::Tutorial) {
    loadTutorial();
  }
  const bool leavingStartup = stage_ == 4;
  if (leavingStartup) {
    startup_.reset();
  }
  if (leavingStartup && pendingStage_ == 0) {
    stage_ = 0;
    state_.audio.stop();
    select_->restoreSelection(state_);
  } else {
    applyStage(pendingStage_);
  }
  if (stage_ == 1) {
    state_.playing = false;
    gameplayLeadIn_ = GameplayStage::leadInDuration;
  }
#ifdef SDL_PLATFORM_OPENHARMONY
  reportForegroundGameScene(stage_);
#endif
}
void App::setStage(int which) {
  transition_.reset();
  presentation_.resetBackgroundTransition();
  applyStage(which);
}
const JudgmentRun &App::judgments() const {
  return gameplay_->judgments();
}
void App::applyStage(int which) {
  touchUi().cancel();
  if (stage_ == 0 && which != 0) {
    select_->releaseDecoration();
  }
  gameplayLeadIn_ = 0;
  const bool leavingTutorial = state_.tutorial && which != 1;
  if (leavingTutorial) {
    if (which == 3) {
      which = tutorialReturnStage_;
    }
    leaveTutorial();
    stage_ = 0;
  }
  if (which == 2) {
    openSettings();
    return;
  }
  if (which == decorationStage) {
    openDecorations();
    return;
  }
  stage_ = which;
  if (stage_ == 0) {
    state_.replay.reset();
    state_.playing = false;
    if (!leavingTutorial) {
      state_.audio.pause();
      select_->enter(state_);
    }
  } else if (stage_ == 3) {
    if (auto replay = gameplay_->takeReplay()) {
      try {
        if (state_.replayChart.sha256.empty()) {
          state_.replayChart.sha256 = replayChartHash(chartBytes_);
        }
        replay->chart.sha256 = state_.replayChart.sha256;
        saveReplay(replayDatabase(), *replay);
      } catch (const std::exception &error) {
        dnx::println(stderr, "save replay: {}", error.what());
        state_.replayError = "无法保存回放";
      }
    }
    results_->enter(state_, gameplay_->judgments().score(),
                    gameplay_->judgments().failed());
  } else {
    gameplay_->enter(state_);
  }
}

void App::step(double dt) {
  if (suspended_) {
    return;
  }
  if (stage_ == 4) {
    startup_->update(dt);
    if (startup_->ready()) {
      acceptContent(startup_->takeContent());
    }
    if (state_.libraryLoaded && startup_->activated() &&
        !transition_.active()) {
      startupReveal_ = true;
      bool firstRun = false;
      try {
        firstRun = createReplayDatabaseIfMissing(replayDatabase());
      } catch (const std::exception &error) {
        dnx::println(stderr, "initialize replay database: {}", error.what());
      }
      if (firstRun) {
        requestStage(1, Entry::Tutorial);
      } else {
        requestStage(0);
      }
    }
  }
  const bool wasTransitioning = transition_.active();
  if (transition_.update(dt, state_.audio.songReady())) {
    commitStage();
  }
  if (!transition_.active()) {
    startupReveal_ = false;
  }
  if (stage_ == 0) {
    select_->update(state_, dt);
  } else if (stage_ == 1) {
    if (gameplayLeadIn_ > 0) {
      if (!wasTransitioning) {
        gameplayLeadIn_ = std::max(0.0, gameplayLeadIn_ - dt);
        if (gameplayLeadIn_ == 0) {
          input_.reset();
          state_.playing = true;
          state_.audio.play();
        }
      }
      return;
    }
    if (gameplay_->update(state_, input_, !transition_.active(), dt) &&
        !transition_.active()) {
      requestStage(state_.tutorial ? tutorialReturnStage_ : 3);
    }
  } else if (stage_ == 3) {
    results_->update(dt);
  } else if (stage_ == decorationStage) {
    decorations_->update(dt);
  }
}

void App::drawFrame() {
  state_.render.beginFrame(stage_ == 4 ? Color::white() : Color::rgb(0, 0, 0));
  interface_.beginFrame();
  if (stage_ == 4) {
    startup_->draw(state_.render, state_.libraryLoaded, transition_.opacity());
    interface_.endFrame(state_.render);
    return;
  }
  const bool libraryPage = stage_ == 0 || stage_ == 2 || stage_ == decorationStage;
  const int songIndex = libraryPage
                            ? select_->selectedLibraryIndex()
                            : state_.currentSong;
  ResourceId cover;
  ResourceId bga;
  float decorationRate = 1;
  const bool preparingGameplay = gameplayLeadIn_ > 0;
  if (songIndex >= 0 && !(stage_ == 1 && state_.tutorial)) {
    const auto &song = state_.library.songs[songIndex];
    const int chartIndex = libraryPage
                               ? select_->selectedChartIndex()
                               : state_.currentChart;
    const auto &media = song.charts[chartIndex].media;
    if ((stage_ == 0 || stage_ == decorationStage) && media.bpm > 0) {
      // CAvatorBehavior::Update scales the character Animator by BPM / 180.
      decorationRate = media.bpm / 180;
    }
    const auto display = state_.settings.gameOptions.backgroundDisplay;
    if (!media.cover.empty() &&
        (stage_ != 1 || display != BackgroundDisplay::Off)) {
      cover = state_.library.resolve(song, media.cover);
    }
    if (stage_ == 1 && display == BackgroundDisplay::Bga && !media.bga.empty()) {
      bga = state_.library.resolveBga(song, media.bga);
    }
  }
  std::optional<double> backgroundTime = 0;
  if (!bga.empty() && !preparingGameplay) {
    if (gameplay_->finishing()) {
      backgroundTime.reset();
    } else {
      backgroundTime = audioSeconds(state_.nowBars, state_.chart);
    }
  }
  const bool backgroundReady = presentation_.background(
      state_.render, cover, bga, backgroundTime,
      transition_.fadingOut() ? 1 : transition_.opacity(),
      transition_.shade(pageShade(stage_, state_.settings)));
  const float opacity = transition_.opacity();
  if (startupReveal_) {
    state_.render.fillRect(
        0, 0, 1280, 720,
        {255, 255, 255, static_cast<Uint8>((1 - opacity) * 255)});
  }
  const bool layered = opacity < 1;
  if (layered) {
    presentation_.beginForeground(state_.render);
  }
  ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.f);
  ImGui::BeginDisabled(transition_.active());
  bool playSelected = false;
  ResultAction result = ResultAction::None;
  GameplayAction gameAction = GameplayAction::None;
  if (stage_ == 0) {
    select_->drawDecoration(state_, decorationRate);
    playSelected = select_->draw(*this);
  } else if (stage_ == 1) {
    gameAction = gameplay_->draw(state_, gameplayLeadIn_);
  } else if (stage_ == 3) {
    result = results_->draw(state_);
  } else if (stage_ == decorationStage) {
    decorations_->draw(*this, decorationRate);
  } else {
    settings_->draw(*this);
  }
  interface_.drawNavigation(*this);
  ImGui::EndDisabled();
  ImGui::PopStyleVar();
  interface_.endFrame(state_.render);
  if (layered) {
    presentation_.composeForeground(state_.render, opacity);
  }
  if (backgroundReady) {
    transition_.framePrepared();
  }
  if (gameAction == GameplayAction::TogglePlayback) {
    togglePlayback();
  } else if (gameAction == GameplayAction::Library) {
    requestStage(state_.tutorial ? tutorialReturnStage_ : 0);
  } else if (gameAction == GameplayAction::Restart) {
    retryResult();
  }
  if (playSelected) {
    startSelected();
  }
  if (result == ResultAction::Retry) {
    retryResult();
  } else if (result == ResultAction::Library) {
    requestStage(0);
  }
}
void App::render() {
  const int drawnStage = stage_;
  drawFrame();
  state_.render.endFrame();
  if (drawnStage != stage_) {
    if (drawnStage == decorationStage) {
      decorations_->leave();
    } else if (drawnStage == 0) {
      select_->releaseDecoration();
    }
  }
}
void App::processEvents() {
  input_.beginFrame();
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    const bool pointer = input_.processEvent(event, state_.render);
    bool decorationHandled = false;
    if (pointer && !transition_.active()) {
      const auto &point = input_.events().back();
      if (stage_ == 0) {
        const bool canGrab =
            !interface_.navigationContains(point.x, point.y) &&
            !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
        decorationHandled = select_->processDecorationInput(point, canGrab);
      } else if (stage_ == decorationStage) {
        decorationHandled = decorations_->processInput(point);
      }
    }
    if (!decorationHandled) {
      interface_.processEvent(event);
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      input_.reset();
      select_->stopDecoration();
      decorations_->stopMotion();
    }
    if (event.type == SDL_EVENT_QUIT) {
      quit_ = true;
    }
  }
  if (stage_ == 4 && !transition_.active() &&
      input_.pressedInside(0, 0, state_.render.logicalW(),
                           state_.render.logicalH())) {
    startup_->activate();
  }
  for (const auto event : lifecycle_->takeEvents()) {
    handleLifecycle(event);
  }
}
void App::handleLifecycle(platform::LifecycleEvent event) {
  if (event == platform::LifecycleEvent::Suspend && !suspended_) {
    input_.reset();
    touchUi().cancel();
    select_->stopDecoration();
    decorations_->stopMotion();
    resumeAudio_ =
        (state_.audio.isPlaying() || state_.audio.isFailureSoundPlaying()) &&
        (stage_ != 1 || gameplay_->finishing());
    if (stage_ == 1 && !gameplay_->finishing()) {
      state_.playing = false;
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
  Uint64 previous = SDL_GetTicksNS();
  const Uint64 start = previous;
  double nextReport = .5;
  std::uint64_t frames = 0;
  if (seconds) {
    dnx::println(stderr, "run: mode={} playing={} audioLoaded={}",
                 frameModeName(state_.settings.frameMode), state_.playing,
                 state_.audio.isLoaded());
  }
  while (!quit_) {
    processEvents();
    const Uint64 now = SDL_GetTicksNS();
    const double dt =
        resetClock_ ? 0 : static_cast<double>(now - previous) / 1000000000.0;
    resetClock_ = false;
    previous = now;
    step(dt);
    render();
    framePacer_.finishFrame();
    ++frames;
    const double elapsed =
        static_cast<double>(SDL_GetTicksNS() - start) / 1000000000.0;
    if (seconds && elapsed >= nextReport) {
      const auto &score = gameplay_->judgments().score();
      dnx::println(stderr,
                   "run t={:.1f}s audioPos={:.3f}s playing={} bar={:.3f} "
                   "fps={:.1f} P={} G={} M={}",
                   elapsed, state_.audio.position(), state_.audio.isPlaying(),
                   state_.nowBars, framePacer_.fps(), score.perfect, score.good,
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
  if (select_ && state_.libraryLoaded && stage_ != 4) {
    auto saved = ViewerSettings::load(settingsPath_);
    saved.librarySelection = state_.settings.librarySelection;
    saved.save(settingsPath_);
  }
  startup_.reset();
  lifecycle_.reset();
  interface_.shutdown();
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

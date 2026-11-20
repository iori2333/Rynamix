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
#include "dnx/stage_results.h"
#include "dnx/stage_settings.h"
#include "dnx/stage_songselect.h"
#include "dnx/stage_startup.h"

namespace dnx {

namespace {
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
  state_.developmentResult = false;
  if (songIndex < 0 ||
      songIndex >= static_cast<int>(state_.library.songs.size())) {
    return false;
  }
  const SongEntry &song = state_.library.songs[songIndex];
  if (song.charts.empty()) {
    return false;
  }

  if (chartIndex < 0 || chartIndex >= static_cast<int>(song.charts.size())) {
    chartIndex = 0;
  }
  const ChartRef &ref = song.charts[chartIndex];

  if (state_.tutorial) {
    leaveTutorial();
  }
  const auto bytes = resources().read(state_.library.resolve(song, ref.file));
  const ReplayChart replayChart{state_.library.songKey(song), song.id, ref.mapId,
                                 replayChartHash(bytes), ref.difficulty};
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

  // Judge windows follow the chart's own LevelName, exactly as
  // CMapPlayer.<load>d__105::MoveNext does.
  LevelName lv = LevelName::Hard;
  if (ref.difficulty == "BASIC") {
    lv = LevelName::Basic;
  } else if (ref.difficulty == "NORMAL") {
    lv = LevelName::Normal;
  } else if (ref.difficulty == "MEGA") {
    lv = LevelName::Mega;
  } else if (ref.difficulty == "GIGA") {
    lv = LevelName::Giga;
  }
  const auto windows = JudgeWindows::forLevel(lv);
  if (state_.replay &&
      (state_.replay->chart != replayChart ||
       replayChartSignature(chart, windows) != state_.replay->chartSignature)) {
    return false;
  }
  state_.chart = std::move(chart);
  state_.chart.mapId = ref.mapId;
  state_.chart.songName = song.name;
  state_.chart.difficulty = ref.difficulty;
  state_.chart.level = ref.level;
  state_.chart.bpm = ref.media.bpm;
  state_.windows = windows;
  state_.replayChart = replayChart;

  state_.chartLoaded = true;
  state_.currentSong = songIndex;
  state_.currentChart = chartIndex;

  if (!ref.media.audio.empty()) {
    state_.audio.load(state_.library.resolve(song, ref.media.audio));
    state_.audio.setRate(state_.gameRate());
  } else {
    state_.audio.unload();
  }
  return true;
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
void App::togglePlayback() {
  state_.playing = !state_.playing;
  if (state_.playing) {
    state_.audio.play();
  } else {
    state_.audio.pause();
  }
}
void App::restartPlayback() {
  gameplay_->restart(state_);
  state_.playing = true;
  state_.audio.play();
}
void App::startSelected() { requestStage(1, Entry::Selection); }
std::filesystem::path App::replayDatabase() const {
  return settingsPath_.parent_path() / "replays.sqlite3";
}
ReplayChart App::replayChartFor(const SongEntry &song, const ChartRef &ref) const {
  return {state_.library.songKey(song), song.id, ref.mapId,
          replayChartHash(resources().read(state_.library.resolve(song, ref.file))),
          ref.difficulty};
}
std::vector<ReplaySummary> App::replaysFor(const ReplayChart &chart) const {
  return listReplays(replayDatabase(), chart);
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
  state_.audio.load(gameAssets / "audio/tutorial6.ogg");
  tutorialPlaybackRate_ = state_.playbackRate;
  state_.playbackRate = 1;
  state_.audio.setRate(1);
  state_.chart = std::move(chart);
  state_.chartLoaded = true;
  state_.tutorial = true;
  state_.developmentResult = false;
  state_.windows = JudgeWindows::forLevel(LevelName::Basic);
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
  touchUi().cancel();
  pendingStage_ = which;
  pendingEntry_ = entry;
  transitionSourceDisplay_ = BackgroundDisplay::Image;
  returningBga_ = ResourceId{};
  if (stage_ == 1 && which == 0 && state_.chartLoaded &&
      state_.currentSong >= 0 &&
      state_.currentSong < static_cast<int>(state_.library.songs.size())) {
    const auto &media =
        state_.library.songs[state_.currentSong]
            .charts[state_.currentChart]
            .media;
    transitionSourceDisplay_ = state_.settings.gameOptions.backgroundDisplay;
    if (transitionSourceDisplay_ == BackgroundDisplay::Bga &&
        !media.bga.empty()) {
      returningBga_ = state_.library.resolve(
          state_.library.songs[state_.currentSong], media.bga);
    }
  }
  transition_.begin(pageShade(stage_, state_.settings),
                    pageShade(which, state_.settings));
  if (state_.audio.isPlaying()) {
    state_.audio.fadeOut(SceneTransition::outDuration);
  }
}
void App::commitStage() {
#ifdef SDL_PLATFORM_OPENHARMONY
  if (pendingStage_ == 1) {
    platform::reportGameScene(platform::GameScene::Loading);
  }
#endif
  if (pendingEntry_ == Entry::Replay) {
    const int index = select_->selectedLibraryIndex();
    state_.replay = std::exchange(pendingReplay_, std::nullopt);
    if (!loadChartAt(index, select_->selectedChartIndex())) {
      state_.replay.reset();
      state_.replayError = "谱面已更新或不可用，无法播放此回放";
      pendingStage_ = 0;
    }
  } else if (pendingEntry_ == Entry::Selection && !loadSelectedChart()) {
    pendingStage_ = 0;
  } else if (pendingEntry_ == Entry::Retry) {
    if (!loadChartAt(state_.currentSong, state_.currentChart)) {
      if (state_.replay) {
        state_.replayError = "谱面已更新或不可用，无法播放此回放";
      }
      pendingStage_ = 0;
    }
  } else if (pendingEntry_ == Entry::Tutorial) {
    loadTutorial();
  }
  if (stage_ == 4) {
    stage_ = 0;
    state_.audio.stop();
    select_->restoreSelection(state_);
    startup_.reset();
  } else {
    applyStage(pendingStage_);
  }
  if (pendingStage_ == 1) {
    state_.playing = true;
    state_.audio.play(false, SceneTransition::inDuration);
  }
#ifdef SDL_PLATFORM_OPENHARMONY
  reportForegroundGameScene(stage_);
#endif
}
void App::previewResult(DevelopmentResult result, bool skipAnimation) {
  if (state_.tutorial) {
    return;
  }
  transition_.reset();
  if (stage_ == 0 || stage_ == 2) {
    if (!loadSelectedChart()) {
      return;
    }
    setStage(1);
  } else if (stage_ == 3) {
    loadChartAt(state_.currentSong, state_.currentChart);
    setStage(1);
  }
  state_.developmentResult = true;
  gameplay_->preview(state_, result);
  if (skipAnimation) {
    setStage(3);
  }
}
void App::setStage(int which) {
  transition_.reset();
  applyStage(which);
}
const JudgmentRun &App::judgments() const {
  return gameplay_->judgments();
}
void App::applyStage(int which) {
  touchUi().cancel();
  if (state_.tutorial && which != 1) {
    if (which == 3) {
      which = 2;
    }
    leaveTutorial();
    stage_ = 0;
  }
  if (which == 2) {
    openSettings();
    return;
  }
  stage_ = which;
  if (stage_ == 0) {
    state_.replay.reset();
    state_.playing = false;
    state_.audio.pause();
    select_->enter(state_);
  } else if (stage_ == 3) {
    if (auto replay = gameplay_->takeReplay()) {
      try {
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
    if (state_.chartLoaded && !state_.tutorial) {
      const auto &song = state_.library.songs[state_.currentSong];
      const auto &media = song.charts[state_.currentChart].media;
      const bool useBga =
          state_.settings.gameOptions.backgroundDisplay ==
              BackgroundDisplay::Bga &&
          !media.bga.empty();
      presentation_.prepareBga(
          state_.render,
          useBga ? state_.library.resolve(song, media.bga) : ResourceId{});
    }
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
      requestStage(0);
    }
  }
  if (transition_.update(dt)) {
    commitStage();
  }
  if (!transition_.active()) {
    startupReveal_ = false;
  }
  if (stage_ == 0) {
    select_->update(state_, dt);
  } else if (stage_ == 1) {
    if (gameplay_->update(state_, input_, !transition_.active(), dt) &&
        !transition_.active()) {
      requestStage(state_.tutorial ? 2 : 3);
    }
  } else if (stage_ == 3) {
    results_->update(dt);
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
  const int songIndex = (stage_ == 0 || stage_ == 2)
                            ? select_->selectedLibraryIndex()
                            : state_.currentSong;
  ResourceId cover;
  ResourceId bga;
  float coverOpacity = 1;
  bool enteringLibrary = false;
  if (songIndex >= 0 && !(stage_ == 1 && state_.tutorial)) {
    const auto &song = state_.library.songs[songIndex];
    const int chartIndex = (stage_ == 0 || stage_ == 2)
                               ? select_->selectedChartIndex()
                               : state_.currentChart;
    const auto &media = song.charts[chartIndex].media;
    const bool gameplayBackground = stage_ == 1;
    const bool useBga = gameplayBackground &&
                        state_.settings.gameOptions.backgroundDisplay ==
                            BackgroundDisplay::Bga &&
                        !media.bga.empty();
    const bool enteringGameplay = stage_ == 1 && pendingStage_ == 1 &&
                                 transition_.active();
    enteringLibrary = stage_ == 0 && pendingStage_ == 0 &&
                      transition_.active();
    if (!media.cover.empty() &&
        (!gameplayBackground ||
         ((state_.settings.gameOptions.backgroundDisplay !=
               BackgroundDisplay::Off &&
           !useBga) ||
          (enteringGameplay &&
           (useBga ||
            state_.settings.gameOptions.backgroundDisplay ==
                BackgroundDisplay::Off))))) {
      cover = state_.library.resolve(song, media.cover);
    }
    if (useBga) {
      bga = state_.library.resolve(song, media.bga);
    }
    if (enteringLibrary && !returningBga_.empty()) {
      bga = returningBga_;
    }
    if (enteringGameplay &&
        (useBga ||
         state_.settings.gameOptions.backgroundDisplay ==
             BackgroundDisplay::Off)) {
      coverOpacity =
          transition_.fadingIn() ? 1 - transition_.opacity() : 1;
    }
    if (enteringLibrary &&
        (transitionSourceDisplay_ == BackgroundDisplay::Off ||
         !returningBga_.empty())) {
      coverOpacity = transition_.opacity();
    }
  }
  float bgaOpacity = transition_.opacity();
  if (transition_.fadingOut()) {
    bgaOpacity = 1;
  } else if (enteringLibrary && !returningBga_.empty()) {
    bgaOpacity = 1 - transition_.opacity();
  }
  presentation_.background(
      state_.render, cover,
      transition_.shade(pageShade(stage_, state_.settings)), bga,
      state_.nowBars,
      bga.empty() ? 0 : audioSeconds(state_.nowBars, state_.chart),
      bgaOpacity, state_.nowBars - state_.chart.timeOffset,
      stage_ == 1 ? gameplay_->judgments().events()
                  : std::span<const JudgmentEvent>{},
      coverOpacity);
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
    playSelected = select_->draw(*this);
  } else if (stage_ == 1) {
    gameAction = gameplay_->draw(state_);
  } else if (stage_ == 3) {
    result = results_->draw(state_);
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
  transition_.framePrepared();
  if (gameAction == GameplayAction::TogglePlayback) {
    togglePlayback();
  } else if (gameAction == GameplayAction::Library) {
    requestStage(state_.tutorial ? 2 : 0);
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
  drawFrame();
  state_.render.endFrame();
}
void App::processEvents() {
  input_.beginFrame();
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    interface_.processEvent(event);
    input_.processEvent(event, state_.render);
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      input_.reset();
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

bool App::screenshot(const std::string &outPath,
                     int frames) { // Let the stage settle (covers decode, lists
                                   // lay out) before grabbing.
  for (int i = 0; i < frames; ++i) {
    SDL_PumpEvents();
    step(1.0 / 60.0);
    drawFrame();
    // No endFrame(): the backbuffer must still hold the frame for reading.
  }
  bool ok = state_.render.saveScreenshot(outPath);
  state_.render.endFrame();
  return ok;
}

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
  settings_.reset();
  gameplay_.reset();
  select_.reset();
  presentation_.clear();
  state_.audio.shutdown();
  state_.render.shutdown();
  SDL_Quit();
}

} // namespace dnx

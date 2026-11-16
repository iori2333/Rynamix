#include "dnx/app.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <print>
#include <string_view>

#include "dnx/stage_gameplay.h"
#include "dnx/stage_songselect.h"

namespace dnx {

namespace {
constexpr int kWinW = 1280;
constexpr int kWinH = 720;

std::size_t chartCount(const Library& lib) {
    std::size_t n = 0;
    for (const auto& s : lib.songs) n += s.charts.size();
    return n;
}
}

App::App() = default;
App::~App() = default;

bool App::init(const std::string& songsRoot) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::println(stderr, "SDL_Init: {}", SDL_GetError());
        return false;
    }

    SDL_Window* win = SDL_CreateWindow("Dynamix Viewer", kWinW, kWinH,
                                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!win) {
        std::println(stderr, "SDL_CreateWindow: {}", SDL_GetError());
        return false;
    }
    if (!state_.render.init(win, kWinW, kWinH)) {
        std::println(stderr, "renderer init failed");
        return false;
    }
    std::println(stderr, "renderer ready");

    if (!ttfInit()) {
        std::println(stderr, "SDL3_ttf init failed");
        return false;
    }
    if (!state_.font.loadGameFonts(22.f)) {
        std::println(stderr, "warning: no usable font; text will be blank");
    } else {
        std::println(stderr, "font loaded ({})",
                     state_.font.usingGameFont() ? "game" : "system");
    }
    state_.fontSmall.loadGameFonts(16.f);
    std::println(stderr, "fonts ready");

    // One ~380 KB index read instead of walking the tree and parsing every chart.
    auto lib = loadLibrary(songsRoot);
    if (!lib) {
        std::println(stderr,
                     "no library index; run: python tools/extract/build_library.py");
        return false;
    }
    state_.library = std::move(*lib);
    state_.libraryLoaded = true;
    std::println(stderr, "library: {} songs, {} charts",
                 state_.library.songs.size(), chartCount(state_.library));

    // Scene anchors for the play field. Optional: without it the gameplay
    // stage falls back to the values baked into docs/layout.md.
    if (!state_.layout.load("viewer/assets/layout.json")) {
        std::println(stderr, "warning: no layout.json; using compiled-in anchors");
    }

    select_ = std::make_unique<SongSelectStage>();
    gameplay_ = std::make_unique<GameplayStage>();
    select_->enter(state_);
    std::println(stderr, "song select ready");

    return true;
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
    if (songIndex < 0 || songIndex >= (int)state_.library.songs.size()) return false;
    const SongEntry& song = state_.library.songs[songIndex];
    if (song.charts.empty()) return false;

    if (chartIndex < 0 || chartIndex >= (int)song.charts.size()) chartIndex = 0;
    const ChartRef& ref = song.charts[chartIndex];

    auto chart = loadChart(state_.library.resolve(song, ref.file));
    if (!chart) return false;

    state_.chart = std::move(*chart);
    state_.chart.songName = song.name;
    state_.chart.difficulty = ref.difficulty;
    state_.chart.level = ref.level;
    if (state_.chart.bpm <= 0) state_.chart.bpm = song.bpm;

    // Judge windows follow the chart's own LevelName, exactly as
    // CMapPlayer.<load>d__105::MoveNext does.
    LevelName lv = LevelName::Hard;
    if (ref.difficulty == "BASIC")       lv = LevelName::Basic;
    else if (ref.difficulty == "NORMAL") lv = LevelName::Normal;
    else if (ref.difficulty == "MEGA")   lv = LevelName::Mega;
    else if (ref.difficulty == "GIGA")   lv = LevelName::Giga;
    state_.windows = JudgeWindows::forLevel(lv);

    state_.chartLoaded = true;
    state_.currentSong = songIndex;
    state_.currentChart = chartIndex;

    if (!song.audio.empty()) {
        state_.audio.load(state_.library.resolve(song, song.audio));
    } else {
        state_.audio.stop();
    }
    return true;
}

void App::setStage(int which) {
    stage_ = which;
    if (stage_ == 0) {
        select_->enter(state_);
    } else {
        gameplay_->enter(state_);
    }
}

void App::handleKey(const SDL_KeyboardEvent& k) {
    if (!k.down) return;
    switch (k.key) {
        case SDLK_ESCAPE:
            if (stage_ == 1) setStage(0);
            else quit_ = true;
            break;
        case SDLK_UP:
            if (stage_ == 0) select_->moveSong(-1, state_);
            break;
        case SDLK_DOWN:
            if (stage_ == 0) select_->moveSong(1, state_);
            break;
        case SDLK_LEFT:
            if (stage_ == 0) select_->moveChart(-1, state_);
            break;
        case SDLK_RIGHT:
            if (stage_ == 0) select_->moveChart(1, state_);
            break;
        case SDLK_RETURN:
            if (stage_ == 0) {
                if (loadSelectedChart()) {
                    setStage(1);
                    // Entering the chart starts the music; the play field clock
                    // follows the track from here on.
                    state_.playing = true;
                    state_.audio.seek(0);
                    state_.audio.play();
                } else {
                    std::println(stderr, "failed to load the selected chart");
                }
            }
            break;
        case SDLK_SPACE:
            if (stage_ == 1) {
                state_.playing = !state_.playing;
                if (state_.playing) state_.audio.play();
                else                state_.audio.pause();
            }
            break;
        case SDLK_R:
            if (stage_ == 1) {
                gameplay_->restart(state_);
                state_.playing = true;
                state_.audio.play();
            }
            break;
        case SDLK_TAB:
            if (stage_ == 1) gameplay_->toggleAutoplay();
            break;
        case SDLK_F1:
            state_.showDebug = !state_.showDebug;
            break;
        default:
            break;
    }
}

void App::step(double dt) {
    if (stage_ == 0) select_->update(state_, dt);
    else gameplay_->update(state_, dt);
}

void App::render() {
    state_.render.beginFrame(Color::rgb(0, 0, 0));
    if (stage_ == 0) select_->draw(state_);
    else gameplay_->draw(state_);
    state_.render.endFrame();
}

void App::run() {
    Uint64 prev = SDL_GetPerformanceCounter();
    const double freq = (double)SDL_GetPerformanceFrequency();

    while (!quit_) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_EVENT_QUIT:
                    quit_ = true;
                    break;
                case SDL_EVENT_KEY_DOWN:
                    handleKey(ev.key);
                    break;
                default:
                    break;
            }
        }

        Uint64 now = SDL_GetPerformanceCounter();
        double dt = (double)(now - prev) / freq;
        prev = now;
        if (dt > 0.1) dt = 0.1;

        step(dt);
        render();
    }
}

void App::runFor(double seconds) {
    Uint64 prev = SDL_GetPerformanceCounter();
    const double freq = (double)SDL_GetPerformanceFrequency();
    const Uint64 start = prev;
    double nextReport = 0.5;

    std::println(stderr, "run: playing={} audioLoaded={} pos={:.3f}s",
                 state_.playing, state_.audio.isLoaded(), state_.audio.position());

    while (true) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) return;
        }

        const Uint64 now = SDL_GetPerformanceCounter();
        double dt = (double)(now - prev) / freq;
        prev = now;
        if (dt > 0.1) dt = 0.1;

        step(dt);
        render();

        const double elapsed = (double)(now - start) / freq;
        if (elapsed >= nextReport) {
            std::println(stderr,
                         "run t={:.1f}s  audioPos={:.3f}s  playing={}  bar={:.3f}",
                         elapsed, state_.audio.position(),
                         state_.audio.isPlaying(), state_.nowBars);
            nextReport += 0.5;
        }
        if (elapsed >= seconds) break;
    }
}

bool App::screenshot(const std::string& outPath, int frames) {    // Let the stage settle (covers decode, lists lay out) before grabbing.
    for (int i = 0; i < frames; ++i) {
        SDL_PumpEvents();
        step(1.0 / 60.0);
        state_.render.beginFrame(Color::rgb(0, 0, 0));
        if (stage_ == 0) select_->draw(state_);
        else gameplay_->draw(state_);
        // No endFrame(): the backbuffer must still hold the frame for reading.
    }
    bool ok = state_.render.saveScreenshot(outPath);
    state_.render.endFrame();
    return ok;
}

void App::shutdown() {
    gameplay_.reset();
    select_.reset();
    ttfQuit();
    state_.render.shutdown();
    SDL_Quit();
}

}  // namespace dnx

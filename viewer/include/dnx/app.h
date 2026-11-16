// Application shell: window, main loop, stage switching.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "dnx/audio.h"
#include "dnx/chart.h"
#include "dnx/layout.h"
#include "dnx/render.h"
#include "dnx/text.h"

namespace dnx {

class SongSelectStage;
class GameplayStage;

struct AppState {
    Renderer render;
    Font font;
    Font fontSmall;
    Audio audio;
    Library library;
    bool libraryLoaded = false;

    // Scene anchors, extracted from the shipped level via dump_layout.py.
    Layout layout;

    Chart chart;
    JudgeWindows windows;
    bool chartLoaded = false;

    // Playback clock in BARS (matches CNote.m_time units).
    double nowBars = 0;
    bool playing = false;
    double playbackRate = 1.0;

    float dropSpeed = 1.0f;   // CMapPlayer.DROP_SPEED
    bool showDebug = false;

    int currentSong = -1;
    int currentChart = -1;
};

class App {
public:
    App();
    ~App();   // out-of-line so the unique_ptr<Stage> members may stay incomplete

    // songsRoot may be omitted; the library index sits next to it.
    bool init(const std::string& songsRoot);
    void run();
    void shutdown();

    // Runs a few frames, writes one PNG via SDL_RenderReadPixels, then exits.
    // Used to verify layout without a display capture.
    bool screenshot(const std::string& outPath, int frames = 3);

    // Run the real frame loop for `seconds`, printing the audio position and
    // bar clock, then return. Used to verify playback without a human.
    void runFor(double seconds);

    // Jumps straight to the gameplay stage with the given song/chart.
    bool loadChartAt(int songIndex, int chartIndex);

    AppState& state() { return state_; }
    bool loadSelectedChart();
    void setStage(int which);   // 0 = song select, 1 = gameplay

private:
    void handleKey(const SDL_KeyboardEvent& k);
    void step(double dt);
    void render();

    AppState state_;
    std::unique_ptr<SongSelectStage> select_;
    std::unique_ptr<GameplayStage> gameplay_;
    int stage_ = 0;
    bool quit_ = false;
};

}  // namespace dnx

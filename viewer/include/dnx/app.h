// Application shell: window, main loop, stage switching.
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "dnx/audio.h"
#include "dnx/chart.h"
#include "dnx/calibration.h"
#include "dnx/layout.h"
#include "dnx/render.h"
#include "dnx/text.h"
#include "dnx/frame_pacer.h"
#include "dnx/interface.h"
#include "dnx/settings.h"
#include "dnx/judgment.h"
#include "dnx/chart_modifiers.h"
#include "dnx/scene_transition.h"
#include "dnx/scene_presentation.h"

namespace dnx {

class SongSelectStage;
class GameplayStage;
class SettingsStage;
class ResultsStage;

struct AppState {
    Renderer render;
    Font font;
    Font fontSmall;
    Audio audio;
    Library library;
    bool libraryLoaded = false;

    // Scene anchors, extracted from the shipped level via dump_layout.py.
    Layout layout;
    Calibration calibration;

    Chart chart;
    JudgeWindows windows;
    bool chartLoaded = false;

    // Playback clock in BARS (matches CNote.m_time units).
    double nowBars = 0;
    bool playing = false;
    double playbackRate = 1.0;

    ViewerSettings settings;
    bool showDebug = false;
    bool developmentResult=false;

    int currentSong = -1;
    int currentChart = -1;
};

class App {
public:
    App();
    ~App();   // out-of-line so the unique_ptr<Stage> members may stay incomplete

    // songsRoot may be omitted; the library index sits next to it.
    bool init(const std::string& songsRoot,const std::filesystem::path& settingsFile={});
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
    void seekBars(double bars);
    int stage() const { return stage_; }
    bool transitioning() const { return transition_.active(); }
    double fps() const { return framePacer_.fps(); }
    void openSettings();
    void closeSettings();
    void applySettings(bool persist);
    void saveSettings();
    void setFrameMode(FrameMode mode, bool persist=true);
    void togglePlayback();
    void restartPlayback();
    void startSelected();
    void retryResult();
    void previewResult(DevelopmentResult result,bool skipAnimation=false);
    const ResultsStage& results() const { return *results_; }
    void setStage(int which);   // 0 = song select, 1 = gameplay, 2 = settings, 3 = results

private:
    enum class Entry { Current, Selection, Retry };
    void requestStage(int which,Entry entry=Entry::Current);
    void applyStage(int which);
    void commitStage();
    void handleKey(const SDL_KeyboardEvent& k);
    void step(double dt);
    void render();
    void drawFrame();
    void processEvents();
    void runLoop(std::optional<double> seconds);

    AppState state_;
    std::unique_ptr<SongSelectStage> select_;
    std::unique_ptr<GameplayStage> gameplay_;
    std::unique_ptr<SettingsStage> settings_;
    std::unique_ptr<ResultsStage> results_;
    SceneTransition transition_;
    ScenePresentation presentation_;
    int pendingStage_=0;
    Entry pendingEntry_=Entry::Current;
    Interface interface_;
    FramePacer framePacer_;
    std::filesystem::path settingsPath_;
    int stage_ = 0;
    bool quit_ = false;
};

}  // namespace dnx

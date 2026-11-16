#include <cstdlib>
#include <filesystem>
#include <format>
#include <optional>
#include <print>
#include <string>
#include <string_view>

#ifdef _WIN32
#include <crtdbg.h>
#include <windows.h>
#endif

#include "dnx/app.h"

namespace {

struct Options {
    std::string songsRoot = "assets/Dynamix_3.20.01_extracted/songs";
    std::string shot;
    int stage = -1;
    int song = -1;
    int chart = 0;
    std::optional<double> bars;
    int frames = 3;
    std::optional<double> runSeconds;   // headless: run the real loop for N s
};

void usage() {
    std::println(stderr,
        "usage: dnxviewer [songsRoot] [options]\n"
        "\n"
        "  songsRoot            default: assets/Dynamix_3.20.01_extracted/songs\n"
        "  --shot FILE          render one frame to PNG and exit\n"
        "  --stage N            0 = song select, 1 = gameplay\n"
        "  --song N             song index in the library index\n"
        "  --chart N            chart index within that song\n"
        "  --bars T             seek gameplay to bar T before the screenshot\n"
        "  --frames N           frames to settle before the shot (default 3)\n"
        "  --run SECONDS        run the real loop for N seconds, printing the\n"
        "                       audio position and bar clock, then exit");
}

[[noreturn]] void die(std::string_view msg) {
    std::println(stderr, "error: {}", msg);
    std::exit(2);
}

int toInt(std::string_view s, std::string_view what) {
    try {
        return std::stoi(std::string{s});
    } catch (const std::exception&) {
        die(std::format("{} expects an integer, got '{}'", what, s));
    }
}

double toDouble(std::string_view s, std::string_view what) {
    try {
        return std::stod(std::string{s});
    } catch (const std::exception&) {
        die(std::format("{} expects a number, got '{}'", what, s));
    }
}

Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        auto next = [&](std::string_view what) -> std::string_view {
            if (i + 1 >= argc) die(std::format("{} needs a value", what));
            return argv[++i];
        };

        if (a == "--shot")        o.shot = next("--shot");
        else if (a == "--stage")  o.stage = toInt(next("--stage"), "--stage");
        else if (a == "--song")   o.song = toInt(next("--song"), "--song");
        else if (a == "--chart")  o.chart = toInt(next("--chart"), "--chart");
        else if (a == "--bars")   o.bars = toDouble(next("--bars"), "--bars");
        else if (a == "--frames") o.frames = toInt(next("--frames"), "--frames");
        else if (a == "--run")    o.runSeconds = toDouble(next("--run"), "--run");
        else if (a == "-h" || a == "--help") { usage(); std::exit(0); }
        else if (!a.empty() && a.front() != '-') o.songsRoot = a;
        else { usage(); die(std::format("unknown option: {}", a)); }
    }
    return o;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    // Route CRT / driver failures to stderr instead of modal dialogs.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX |
                 SEM_NOOPENFILEERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    // std::println writes UTF-8; make the console agree.
    SetConsoleOutputCP(CP_UTF8);
#endif

    const Options opt = parseArgs(argc, argv);

    std::error_code ec;
    if (!std::filesystem::is_directory(opt.songsRoot, ec)) {
        die(std::format("songs root not found: {}", opt.songsRoot));
    }

    dnx::App app;
    if (!app.init(opt.songsRoot)) {
        app.shutdown();
        return 1;
    }

    if (opt.runSeconds) {
        if (opt.song < 0) die("--run needs --song");
        app.state().currentSong = opt.song;
        app.state().currentChart = opt.chart;
        if (!app.loadSelectedChart()) {
            die(std::format("failed to load song {} chart {}", opt.song, opt.chart));
        }
        app.setStage(1);
        app.state().playing = true;
        app.state().audio.seek(0);
        app.state().audio.play();
        app.runFor(*opt.runSeconds);
        app.shutdown();
        return 0;
    }

    if (!opt.shot.empty()) {
        const int stage = opt.stage >= 0 ? opt.stage : (opt.song >= 0 ? 1 : 0);
        if (opt.song >= 0) {
            app.state().currentSong = opt.song;
            app.state().currentChart = opt.chart;
            if (!app.loadSelectedChart()) {
                std::println(stderr, "failed to load song {} chart {}", opt.song, opt.chart);
                app.shutdown();
                return 1;
            }
        }
        app.setStage(stage);
        if (opt.bars) app.state().nowBars = *opt.bars;

        const bool ok = app.screenshot(opt.shot, opt.frames);
        if (ok) std::println(stderr, "wrote {}", opt.shot);
        else    std::println(stderr, "screenshot failed: {}", opt.shot);
        app.shutdown();
        return ok ? 0 : 1;
    }

    app.run();
    app.shutdown();
    return 0;
}

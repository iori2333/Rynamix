#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <nlohmann/json.hpp>

#include <dnx/audio.h>
#include <dnx/editor/audio_analysis.h>
#include <dnx/editor/document.h>
#include <dnx/editor/protocol.h>
#include <dnx/editor/serializer.h>
#include <dnx/editor/validator.h>
#include <dnx/editor/waveform.h>
#include <dnx/game/playfield_renderer.h>
#include <dnx/game/session.h>
#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/playfield_assets.h>
#include <dnx/print.h>
#include <dnx/render/audio.h>
#include <dnx/render/device.h>
#include <dnx/resources.h>
#include <dnx/theme.h>
#include "gui.h"
#include "ipc.h"
#include "playfield_coords.h"
#include "preview.h"

namespace dnx::editor {
namespace {

enum class Lang { ZhCN, En };
enum class Tool { Select, Tap, Chain, Hold, Bar };
enum class SideMode { Auto, Center, Left, Right };

enum class DragKind {
  None,
  MoveNotes,
  ResizePosStart,
  ResizePosEnd,
  ResizeHoldTail,
  PlaceHold,
  MarqueeSelect,
  ScrubPlayfield,
  ScrubWaveform,
  ScrubOverview,
};

enum class PendingAction { None, NewChart, OpenChart, Quit };

struct DragNoteSnap {
  NoteKey key;
  Note original;
  std::optional<NoteId> pairedSubId;
  std::optional<float> originalSubTime;
  std::optional<float> parentHeadTime; // Set when dragging a Sub tail.
};

struct ClipboardItem {
  NoteSide lane = NoteSide::Center;
  NoteType type = NoteType::Tap;
  float relTime = 0.f;
  float duration = 0.f;
  float position = 0.f;
  float width = 1.f;
};

struct DialogRequest {
  enum class Kind {
    OpenChart,
    OpenAudio,
    OpenCover,
    SaveChartAs,
    ExportSongZip
  };
  Kind kind;
  std::string path;
};

struct PendingDialogs {
  std::mutex mutex;
  std::vector<DialogRequest> completed;
};

// Single background worker thread for heavy file/audio/DSP/export tasks so the
// SDL3 + ImGui UI loop always remains responsive at 60 FPS.
class BackgroundWorker {
public:
  BackgroundWorker() {
    thread_ = std::thread([this] { run(); });
  }
  ~BackgroundWorker() { stop(); }
  BackgroundWorker(const BackgroundWorker &) = delete;
  BackgroundWorker &operator=(const BackgroundWorker &) = delete;

  void post(std::function<void()> task) {
    {
      std::lock_guard lock(mutex_);
      if (stop_) {
        return;
      }
      queue_.push_back(std::move(task));
      ++pending_;
    }
    cv_.notify_one();
  }

  bool busy() const { return pending_.load() > 0; }

  void stop() {
    {
      std::lock_guard lock(mutex_);
      if (stop_) {
        return;
      }
      stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) {
      thread_.join();
    }
  }

private:
  void run() {
    for (;;) {
      std::function<void()> task;
      {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [this] { return stop_ || !queue_.empty(); });
        if (stop_ && queue_.empty()) {
          return;
        }
        task = std::move(queue_.front());
        queue_.pop_front();
      }
      if (task) {
        try {
          task();
        } catch (...) {
        }
      }
      --pending_;
    }
  }

  std::mutex mutex_;
  std::condition_variable cv_;
  std::deque<std::function<void()>> queue_;
  std::atomic<int> pending_{0};
  bool stop_ = false;
  std::thread thread_;
};

void SDLCALL onFileDialogResult(void *userdata, const char *const *filelist,
                                int) {
  auto *state =
      static_cast<std::pair<PendingDialogs *, DialogRequest::Kind> *>(userdata);
  std::unique_ptr<std::pair<PendingDialogs *, DialogRequest::Kind>> guard(
      state);
  if (filelist && filelist[0] && filelist[0][0] != '\0') {
    std::lock_guard lock(state->first->mutex);
    state->first->completed.push_back({state->second, filelist[0]});
  }
}

std::string formatTimecode(double seconds) {
  const bool neg = seconds < 0.0;
  const double absSec = std::abs(seconds);
  const int mins = static_cast<int>(absSec / 60.0);
  const double rem = absSec - mins * 60.0;
  return std::format("{}{:02d}:{:06.3f}", neg ? "-" : "", mins, rem);
}

ImU32 colU32(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

GuiScreenRect rectFromImGuiItem() {
  const auto mn = ImGui::GetItemRectMin();
  const auto mx = ImGui::GetItemRectMax();
  return {mn.x, mn.y, mx.x, mx.y};
}

std::filesystem::path ensureExtension(std::filesystem::path path,
                                      std::string_view ext) {
  if (!path.has_extension()) {
    path += ext;
  }
  return path;
}

void applyEditorStyle(float dpiScale) {
  ImGuiStyle style;
  ImGui::StyleColorsDark(&style);
  style.WindowRounding = 0.f;
  style.ChildRounding = 5.f;
  style.FrameRounding = 4.f;
  style.GrabRounding = 4.f;
  style.TabRounding = 4.f;
  style.PopupRounding = 5.f;
  style.ScrollbarRounding = 5.f;
  style.WindowPadding = {8.f, 6.f};
  style.FramePadding = {8.f, 5.f};
  style.ItemSpacing = {7.f, 6.f};
  style.IndentSpacing = 14.f;
  style.ScrollbarSize = 11.f;

  auto &c = style.Colors;
  c[ImGuiCol_WindowBg] = {0.050f, 0.068f, 0.095f, 1.f};
  c[ImGuiCol_ChildBg] = {0.036f, 0.052f, 0.076f, 1.f};
  c[ImGuiCol_PopupBg] = {0.058f, 0.082f, 0.118f, 0.98f};
  c[ImGuiCol_Border] = {0.20f, 0.30f, 0.38f, 0.52f};
  c[ImGuiCol_FrameBg] = {0.082f, 0.125f, 0.175f, 1.f};
  c[ImGuiCol_FrameBgHovered] = {0.115f, 0.185f, 0.250f, 1.f};
  c[ImGuiCol_FrameBgActive] = {0.145f, 0.240f, 0.320f, 1.f};
  c[ImGuiCol_Button] = {0.105f, 0.170f, 0.240f, 1.f};
  c[ImGuiCol_ButtonHovered] = {0.160f, 0.290f, 0.380f, 1.f};
  c[ImGuiCol_ButtonActive] = {0.205f, 0.430f, 0.530f, 1.f};
  c[ImGuiCol_Header] = {0.120f, 0.290f, 0.360f, 0.85f};
  c[ImGuiCol_HeaderHovered] = {0.170f, 0.400f, 0.480f, 0.95f};
  c[ImGuiCol_HeaderActive] = {0.200f, 0.480f, 0.560f, 1.f};
  c[ImGuiCol_Tab] = {0.075f, 0.115f, 0.165f, 1.f};
  c[ImGuiCol_TabHovered] = {0.150f, 0.310f, 0.390f, 1.f};
  c[ImGuiCol_TabSelected] = {0.140f, 0.350f, 0.430f, 1.f};
  c[ImGuiCol_SliderGrab] = {0.35f, 0.85f, 0.92f, 1.f};
  c[ImGuiCol_SliderGrabActive] = {0.50f, 0.94f, 0.98f, 1.f};
  c[ImGuiCol_CheckMark] = {0.35f, 0.88f, 0.94f, 1.f};
  c[ImGuiCol_Separator] = {0.22f, 0.34f, 0.42f, 0.65f};
  c[ImGuiCol_MenuBarBg] = {0.042f, 0.060f, 0.088f, 1.f};

  style.FontSizeBase = 15.f;
  style.ScaleAllSizes(dpiScale);
  style.FontScaleDpi = dpiScale;
  ImGui::GetStyle() = style;
}

class EditorApp {
public:
  explicit EditorApp(const GuiOptions &options) : options_(options) {}

  int run() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
      dnx::println(stderr, "SDL_Init failed: {}", SDL_GetError());
      return 1;
    }
    struct SdlCleanup {
      ~SdlCleanup() { SDL_Quit(); }
    } sdlCleanup;

    const SDL_DisplayID primaryDisplay = SDL_GetPrimaryDisplay();
    dpiScale_ = std::max(1.f, SDL_GetDisplayContentScale(primaryDisplay));
    if (!std::isfinite(dpiScale_) || dpiScale_ < 1.f) {
      dpiScale_ = 1.f;
    }

    SDL_WindowFlags winFlags =
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (options_.hiddenWindow) {
      winFlags |= SDL_WINDOW_HIDDEN;
    }
    int initW = static_cast<int>(std::lround(1280.f * dpiScale_));
    int initH = static_cast<int>(std::lround(760.f * dpiScale_));
    int minW = static_cast<int>(std::lround(860.f * dpiScale_));
    int minH = static_cast<int>(std::lround(540.f * dpiScale_));
    SDL_Rect usable{};
    if (primaryDisplay != 0 &&
        SDL_GetDisplayUsableBounds(primaryDisplay, &usable) && usable.w > 0 &&
        usable.h > 0) {
      const int maxW = std::max(640, static_cast<int>(usable.w * 0.85));
      const int maxH = std::max(480, static_cast<int>(usable.h * 0.85));
      initW = std::min(initW, maxW);
      initH = std::min(initH, maxH);
      minW = std::min(minW, initW);
      minH = std::min(minH, initH);
    }
    window_ = SDL_CreateWindow("Rynamix Chart Editor", initW, initH, winFlags);
    if (!window_) {
      dnx::println(stderr, "SDL_CreateWindow failed: {}", SDL_GetError());
      return 1;
    }
    SDL_SetWindowMinimumSize(window_, minW, minH);

    device_ = render::Device::open(SDL_GetWindowID(window_), "auto",
                                   {canvas::width, canvas::height});
    if (!device_) {
      dnx::println(stderr, "Failed to initialize renderer device");
      SDL_DestroyWindow(window_);
      return 1;
    }
    device_->setFrameMode(FrameMode::VSync);
    sdlRenderer_ = static_cast<SDL_Renderer *>(device_->nativeRenderer());

    const float winScale = SDL_GetWindowDisplayScale(window_);
    if (std::isfinite(winScale) && winScale >= 0.75f) {
      dpiScale_ = winScale;
    }

    audio_.init();
    audio_.setVolume(1.f);
    audio_.setBgmVolume(musicVolume_);
    audio_.setEffectsVolume(sfxVolume_);

    if (options_.assetSource) {
      resources().useSource(pathFromUtf8(*options_.assetSource));
    }
    const auto themeDir =
        options_.themesDir.value_or(platform::themesDirectory());
    try {
      themes_ = loadThemes(themeDir);
    } catch (const std::exception &error) {
      dnx::println(stderr, "loadThemes warning: {}", error.what());
    }
    if (!themes_.entries.empty()) {
      selectTheme(options_.themeId);
    }

    playfieldTarget_ = device_->createTarget({canvas::width, canvas::height});

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    // Deliberately do NOT enable ImGuiConfigFlags_NavEnableKeyboard:
    // otherwise Space/Enter activate whichever button last had focus and
    // conflict with Play/Pause and chart shortcuts.
    loadGuiFonts(io);
    applyEditorStyle(dpiScale_);
    ImGui_ImplSDL3_InitForSDLRenderer(window_, sdlRenderer_);
    ImGui_ImplSDLRenderer3_Init(sdlRenderer_);

    if (options_.chartPath) {
      openChartFile(*options_.chartPath, !options_.audioPath.has_value(),
                    !options_.coverPath.has_value());
    }
    if (options_.audioPath) {
      if (options_.maxFrames) {
        try {
          openAudioFileOrThrow(*options_.audioPath);
        } catch (const std::exception &error) {
          setStatus(std::string(tr("打开音频失败: ", "Open audio failed: ")) +
                    error.what());
        }
      } else {
        openAudioFile(*options_.audioPath);
      }
    }
    if (options_.coverPath) {
      openCoverFile(*options_.coverPath);
    }
    rebuildPlayfield();

    if (options_.enableIpc) {
      startIpc(options_.ipcPort);
    }

    int framesRendered = 0;
    auto lastTicks = SDL_GetTicksNS();
    while (!quit_) {
      SDL_Event event;
      while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT) {
          requestAction(PendingAction::Quit);
        } else if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
          const float nextScale = SDL_GetWindowDisplayScale(window_);
          if (std::isfinite(nextScale) && nextScale >= 0.75f &&
              std::abs(nextScale - dpiScale_) > 0.01f) {
            dpiScale_ = nextScale;
            applyEditorStyle(dpiScale_);
          }
        }
      }

      pollFileDialogs();
      drainUiCallbacks();
      if (ipc_.running()) {
        ipc_.pollAsync([this](std::string_view method,
                              const nlohmann::json &params,
                              IpcServer::RpcResponder respond) {
          handleRpcAsync(method, params, std::move(respond));
        });
      }

      const auto now = SDL_GetTicksNS();
      const double dt = std::clamp((now - lastTicks) * 1e-9, 0.0, 0.1);
      lastTicks = now;

      stepPlayback(dt);
      renderPlayfieldToTarget();

      ImGui_ImplSDLRenderer3_NewFrame();
      ImGui_ImplSDL3_NewFrame();
      ImGui::NewFrame();
      handleShortcuts();
      drawWorkspace();
      drawDirtyModal();
      ImGui::Render();

      SDL_SetRenderLogicalPresentation(sdlRenderer_, 0, 0,
                                       SDL_LOGICAL_PRESENTATION_DISABLED);
      SDL_SetRenderDrawColor(sdlRenderer_, 10, 14, 21, 255);
      SDL_RenderClear(sdlRenderer_);
      ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), sdlRenderer_);
      ++framesRendered;

      if (options_.onFrame) {
        GuiFrameSnapshot snap;
        snap.frame = framesRendered;
        snap.windowId = SDL_GetWindowID(window_);
        snap.ipcPort = ipc_.running() ? ipc_.port() : 0;
        snap.dpiScale = dpiScale_;
        snap.playing = playing_;
        snap.playheadBar = playheadBar_;
        snap.playbackRate = playbackRate_;
        snap.scrollSpeed = scrollSpeed_;
        snap.gridDiv = gridDiv_;
        snap.undoDepth = doc_.undoDepth();
        snap.redoDepth = doc_.redoDepth();
        snap.selectedCount = selection_.size();
        snap.chart = &doc_.chart();
        snap.playButton = lastPlayBtnRect_;
        snap.stopButton = lastStopBtnRect_;
        snap.playfield = lastPlayfieldRect_;
        snap.waveform = lastWaveformRect_;
        snap.overviewBar = lastOverviewRect_;
        options_.onFrame(snap);
      }

      if (options_.captureWindowPng &&
          framesRendered == options_.maxFrames.value_or(3)) {
        const auto sz = device_->outputSize();
        if (sz.width > 0 && sz.height > 0) {
          const auto rgba = device_->readPixels(0, 0, sz);
          platform::writeFile(*options_.captureWindowPng,
                              encodePngRgba(rgba, sz.width, sz.height));
        }
      }
      device_->present();
      if (options_.maxFrames && framesRendered >= *options_.maxFrames) {
        break;
      }
    }

    ipc_.stop();
    worker_.stop();
    drainUiCallbacks();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    songTrack_.reset();
    editorAudioDevice_.reset();
    audio_.shutdown();
    playfieldTarget_ = {};
    playfieldAssets_.reset();
    device_.reset();
    SDL_DestroyWindow(window_);
    return 0;
  }

private:
  const char *tr(const char *zh, const char *en) const {
    return lang_ == Lang::ZhCN ? zh : en;
  }

  float px(float logical) const { return logical * dpiScale_; }

  const char *sideLabel(NoteSide s) const {
    switch (s) {
    case NoteSide::Center:
      return tr("中", "Center");
    case NoteSide::Left:
      return tr("左", "Left");
    case NoteSide::Right:
      return tr("右", "Right");
    }
    return "";
  }

  const char *regionLabel(RegionType r) const {
    switch (r) {
    case RegionType::None:
      return tr("关闭", "Off");
    case RegionType::Mixer:
      return "Mixer";
    case RegionType::Pad:
      return "Pad";
    case RegionType::Auto:
      return tr("自动", "Auto");
    }
    return "";
  }

  void loadGuiFonts(ImGuiIO &io) {
    ImFontConfig baseCfg;
    baseCfg.OversampleH = 2;
    baseCfg.OversampleV = 2;
    bool loadedPrimary = false;
#ifdef _WIN32
    const std::filesystem::path candidates[] = {"C:/Windows/Fonts/msyh.ttc",
                                                "C:/Windows/Fonts/simhei.ttf",
                                                "C:/Windows/Fonts/segoeui.ttf"};
#elif defined(__APPLE__)
    const std::filesystem::path candidates[] = {
        "/System/Library/Fonts/PingFang.ttc",
        "/System/Library/Fonts/STHeiti Medium.ttc"};
#else
    const std::filesystem::path candidates[] = {
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"};
#endif
    for (const auto &path : candidates) {
      if (std::filesystem::exists(path)) {
        if (io.Fonts->AddFontFromFileTTF(pathToUtf8(path).c_str(), 0.f,
                                         &baseCfg)) {
          loadedPrimary = true;
          break;
        }
      }
    }
    if (!loadedPrimary && activeTheme_) {
      try {
        const auto raw = resources().read(activeTheme_->file("fonts.text"));
        if (!raw.empty()) {
          void *copy = IM_ALLOC(raw.size());
          std::memcpy(copy, raw.data(), raw.size());
          if (io.Fonts->AddFontFromMemoryTTF(copy, static_cast<int>(raw.size()),
                                             0.f, &baseCfg)) {
            loadedPrimary = true;
          }
        }
      } catch (const std::exception &) {
      }
    }
    if (!loadedPrimary) {
      io.Fonts->AddFontDefaultVector();
    }
  }

  void pushLog(std::string entry) {
    ipcLog_.push_front(std::move(entry));
    while (ipcLog_.size() > 50) {
      ipcLog_.pop_back();
    }
  }

  void setStatus(std::string text) { statusMessage_ = std::move(text); }

  void selectTheme(std::string_view id) {
    if (themes_.entries.empty()) {
      return;
    }
    const auto it = std::ranges::find(themes_.entries, id, &Theme::id);
    activeTheme_ =
        it != themes_.entries.end() ? &*it : &themes_.entries.front();
    activeThemeId_ = activeTheme_->id;
    playfieldAssets_.reset();
    if (device_ && activeTheme_) {
      try {
        ThemeLoader loader(*device_, *activeTheme_);
        auto assets = std::make_unique<PlayfieldAssets>();
        assets->loadField(loader);
        assets->loadNotes(loader, true);
        assets->loadHits(loader);
        playfieldAssets_ = std::move(assets);
        audio_.loadEffects(*activeTheme_);
      } catch (const std::exception &error) {
        setStatus(std::string("Theme load error: ") + error.what());
      }
    }
    syncedRevision_ = static_cast<std::uint64_t>(-1);
  }

  double staticSeekEpsilon() const { return 1e-4; }

  void syncSessionToPlayhead() {
    if (syncedRevision_ != doc_.revision()) {
      rebuildPlayfield();
      return;
    }
    // When paused, seek slightly before playheadBar_ under FullAuto so:
    //  - Notes sitting exactly at playheadBar_ stay unjudged and crisp on the
    //    judgment line.
    //  - In-progress Holds spanning playheadBar_ stay marked as held instead
    //    of vanishing with Miss fade.
    const double target =
        playing_ ? playheadBar_ : playheadBar_ - staticSeekEpsilon();
    session_.seek(target);
    session_.setPlaying(true);
    playfield_.seek(session_, scrollSpeed_);
  }

  void rebuildPlayfield() {
    const auto &chart = doc_.chart();
    auto prepared =
        prepareChart(chart, {false, NarrowMode::Off, JudgeMode::Default});
    playfield_.prepare(prepared.chart, chordHighlight_);
    if (device_ && playfieldAssets_) {
      playfield_.prepareHits(device_->canvas(), prepared.chart,
                             playfieldAssets_->visuals().hits,
                             ParticleDetail::More);
    }
    session_ = game::Session(std::move(prepared));
    game::StartInfo info{};
    info.autoplay.mode = AutoMode::FullAuto;
    info.rate = playbackRate_;
    session_.start(info);
    syncedRevision_ = doc_.revision();
    syncSessionToPlayhead();
    diagnostics_ = validateChart(chart);
    report_ = inspectChart(chart);
    pruneSelection();
    updateWindowTitle();
  }

  void pruneSelection() {
    std::erase_if(selection_,
                  [&](const NoteKey &k) { return !doc_.find(k).has_value(); });
  }

  void updateWindowTitle() {
    if (!window_) {
      return;
    }
    const std::string title = std::format(
        "{} - {}{} [{} Lv.{}]", tr("Rynamix 制谱器", "Rynamix Chart Editor"),
        doc_.chart().songName, doc_.dirty() ? " *" : "",
        doc_.chart().difficulty, doc_.chart().level);
    SDL_SetWindowTitle(window_, title.c_str());
  }

  void requestAction(PendingAction action) {
    if (action == PendingAction::None) {
      return;
    }
    if (doc_.dirty() && !options_.maxFrames.has_value()) {
      pendingAction_ = action;
      openDirtyModal_ = true;
      return;
    }
    executeAction(action);
  }

  void executeAction(PendingAction action) {
    switch (action) {
    case PendingAction::NewChart:
      setPlaying(false);
      doc_.reset(ChartDocument{}.chart());
      doc_.markSaved();
      chartPath_.reset();
      selection_.clear();
      dragKind_ = DragKind::None;
      seekBar(0.0);
      syncedRevision_ = static_cast<std::uint64_t>(-1);
      setStatus(tr("已新建空白谱面", "Created new chart"));
      break;
    case PendingAction::OpenChart:
      openDialog(DialogRequest::Kind::OpenChart, false);
      break;
    case PendingAction::Quit:
      quit_ = true;
      break;
    case PendingAction::None:
      break;
    }
  }

  void tryAutoLoadSiblingMedia(const std::filesystem::path &chartPath,
                               bool loadAudio, bool loadCover) {
    if (!loadAudio && !loadCover) {
      return;
    }
    const auto chartDir = chartPath.parent_path();
    const auto parentDir = chartDir.parent_path();
    std::vector<std::filesystem::path> dirs;
    if (!chartDir.empty()) {
      dirs.push_back(chartDir);
    }
    if (!parentDir.empty() && parentDir != chartDir) {
      dirs.push_back(parentDir);
    }

    bool foundAudio = !loadAudio;
    bool foundCover = !loadCover;

    // Check song.json first for audio, cover, author, and genre.
    for (const auto &dir : dirs) {
      const auto songJson = dir / "song.json";
      if (!std::filesystem::exists(songJson)) {
        continue;
      }
      try {
        const auto raw = platform::readFile(songJson);
        const auto j = nlohmann::json::parse(raw.begin(), raw.end());
        if (j.contains("author") && j.at("author").is_string() &&
            !j.at("author").get<std::string>().empty()) {
          songAuthor_ = j.at("author").get<std::string>();
          chartDraftRev_ = static_cast<std::uint64_t>(-1);
        }
        if (j.contains("genre") && j.at("genre").is_string() &&
            !j.at("genre").get<std::string>().empty()) {
          songGenre_ = j.at("genre").get<std::string>();
          chartDraftRev_ = static_cast<std::uint64_t>(-1);
        }
        if (!foundAudio && j.contains("audio") && j.at("audio").is_string()) {
          const auto candidate =
              dir / pathFromUtf8(j.at("audio").get<std::string>());
          if (std::filesystem::exists(candidate)) {
            openAudioFile(candidate);
            foundAudio = true;
          }
        }
        if (!foundCover && j.contains("cover") && j.at("cover").is_string()) {
          const auto candidate =
              dir / pathFromUtf8(j.at("cover").get<std::string>());
          if (std::filesystem::exists(candidate)) {
            openCoverFile(candidate);
            foundCover = true;
          }
        }
      } catch (const std::exception &) {
      }
    }

    const std::string stem = pathToUtf8(chartPath.stem());
    if (!foundAudio) {
      for (const auto &dir : dirs) {
        for (const std::string &name :
             {stem + ".ogg", stem + ".wav", std::string("audio.ogg"),
              std::string("audio.wav"), std::string("music.ogg"),
              std::string("music.wav")}) {
          const auto candidate = dir / pathFromUtf8(name);
          if (std::filesystem::exists(candidate)) {
            openAudioFile(candidate);
            foundAudio = true;
            break;
          }
        }
        if (foundAudio) {
          break;
        }
      }
    }
    if (!foundCover) {
      for (const auto &dir : dirs) {
        for (const std::string &name :
             {std::string("cover.png"), std::string("cover.jpg"),
              std::string("cover.jpeg"), std::string("cover.webp"),
              stem + ".png", stem + ".jpg"}) {
          const auto candidate = dir / pathFromUtf8(name);
          if (std::filesystem::exists(candidate)) {
            openCoverFile(candidate);
            foundCover = true;
            break;
          }
        }
        if (foundCover) {
          break;
        }
      }
    }
  }

  void openChartFileOrThrow(const std::filesystem::path &path,
                            bool autoLoadAudio = true,
                            bool autoLoadCover = true) {
    setPlaying(false);
    const auto bytes = platform::readFile(path);
    doc_.reset(parseChartBytes(bytes));
    doc_.markSaved();
    chartPath_ = path;
    if (!doc_.chart().author.empty()) {
      songAuthor_ = doc_.chart().author;
    }
    selection_.clear();
    dragKind_ = DragKind::None;
    playheadBar_ = std::max(0.0, static_cast<double>(doc_.chart().timeOffset));
    syncedRevision_ = static_cast<std::uint64_t>(-1);
    rebuildPlayfield();
    setStatus(std::string(tr("已打开谱面: ", "Opened chart: ")) +
              pathToUtf8(path.filename()));
    tryAutoLoadSiblingMedia(path, autoLoadAudio, autoLoadCover);
  }

  void openChartFile(const std::filesystem::path &path,
                     bool autoLoadAudio = true, bool autoLoadCover = true) {
    try {
      openChartFileOrThrow(path, autoLoadAudio, autoLoadCover);
    } catch (const std::exception &error) {
      setStatus(std::string(tr("打开谱面失败: ", "Open chart failed: ")) +
                error.what());
    }
  }

  void openAudioFileOrThrow(const std::filesystem::path &path) {
    if (playing_) {
      setPlaying(false);
    }
    auto bytes = platform::readFile(path);
    auto wf = decodeWaveform(bytes, 240);
    if (!editorAudioDevice_) {
      editorAudioDevice_ = std::make_unique<render::AudioDevice>();
    }
    auto clip =
        editorAudioDevice_->decode(bytes, render::AudioDecode::OnDemand);
    const double dur =
        clip.duration() > 0.0 ? clip.duration() : wf.durationSeconds;
    auto track = std::make_unique<render::AudioTrack>(*editorAudioDevice_,
                                                      std::move(clip));
    track->setVolume(musicVolume_);
    track->setRate(playbackRate_);

    if (songTrack_) {
      songTrack_->stop();
    }
    audioBytes_ = std::move(bytes);
    audioPath_ = path;
    audioDuration_ = dur;
    waveform_ = std::move(wf);
    cachedAnalysisPcm_.samples.clear();
    songTrack_ = std::move(track);
    seekBar(playheadBar_);
    setStatus(std::format("{}: {} ({:.1f}s)", tr("已加载音频", "Loaded audio"),
                          pathToUtf8(path.filename()), audioDuration_));
  }

  void openAudioFile(const std::filesystem::path &path) {
    setStatus(std::format("{}: {}...", tr("正在加载音频", "Loading audio"),
                          pathToUtf8(path.filename())));
    const std::uint64_t token = ++audioLoadToken_;
    worker_.post([this, path, token] {
      try {
        auto bytes = platform::readFile(path);
        auto wf = decodeWaveform(bytes, 240);
        postUi([this, path, token, bytes = std::move(bytes),
                wf = std::move(wf)]() mutable {
          if (token != audioLoadToken_) {
            return;
          }
          try {
            installDecodedAudio(path, std::move(bytes), std::move(wf));
          } catch (const std::exception &error) {
            setStatus(std::string(tr("打开音频失败: ", "Open audio failed: ")) +
                      error.what());
          }
        });
      } catch (const std::exception &error) {
        const std::string msg = error.what();
        postUi([this, token, msg] {
          if (token == audioLoadToken_) {
            setStatus(std::string(tr("打开音频失败: ", "Open audio failed: ")) +
                      msg);
          }
        });
      }
    });
  }

  void installDecodedAudio(const std::filesystem::path &path,
                           std::vector<std::uint8_t> bytes, WaveformData wf) {
    if (playing_) {
      setPlaying(false);
    }
    if (!editorAudioDevice_) {
      editorAudioDevice_ = std::make_unique<render::AudioDevice>();
    }
    auto clip =
        editorAudioDevice_->decode(bytes, render::AudioDecode::OnDemand);
    const double dur =
        clip.duration() > 0.0 ? clip.duration() : wf.durationSeconds;
    auto track = std::make_unique<render::AudioTrack>(*editorAudioDevice_,
                                                      std::move(clip));
    track->setVolume(musicVolume_);
    track->setRate(playbackRate_);

    if (songTrack_) {
      songTrack_->stop();
    }
    audioBytes_ = std::move(bytes);
    audioPath_ = path;
    audioDuration_ = dur;
    waveform_ = std::move(wf);
    cachedAnalysisPcm_.samples.clear();
    songTrack_ = std::move(track);
    seekBar(playheadBar_);
    setStatus(std::format("{}: {} ({:.1f}s)", tr("已加载音频", "Loaded audio"),
                          pathToUtf8(path.filename()), audioDuration_));
  }

  void postUi(std::function<void()> fn) {
    std::lock_guard lock(uiCallbacksMutex_);
    uiCallbacks_.push_back(std::move(fn));
  }

  void drainUiCallbacks() {
    std::deque<std::function<void()>> ready;
    {
      std::lock_guard lock(uiCallbacksMutex_);
      ready.swap(uiCallbacks_);
    }
    for (auto &fn : ready) {
      if (fn) {
        fn();
      }
    }
  }

  void openCoverFileOrThrow(const std::filesystem::path &path) {
    auto bytes = platform::readFile(path);
    if (bytes.empty()) {
      throw std::runtime_error("Cover image file is empty");
    }
    coverBytes_ = std::move(bytes);
    coverPath_ = path;
    setStatus(std::format("{}: {}", tr("已加载封面", "Loaded cover"),
                          pathToUtf8(path.filename())));
  }

  void openCoverFile(const std::filesystem::path &path) {
    try {
      openCoverFileOrThrow(path);
    } catch (const std::exception &error) {
      setStatus(std::string(tr("加载封面失败: ", "Open cover failed: ")) +
                error.what());
    }
  }

  void clearCover() {
    coverBytes_.clear();
    coverPath_.reset();
    setStatus(tr("已清除封面", "Cleared cover"));
  }

  bool saveChartTo(std::filesystem::path path) {
    try {
      path = ensureExtension(std::move(path), ".json");
      const auto text = serializeChart(doc_.chart());
      platform::writeFile(
          path,
          {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});
      chartPath_ = path;
      doc_.markSaved();
      updateWindowTitle();
      setStatus(std::string(tr("已保存: ", "Saved: ")) +
                pathToUtf8(path.filename()));
      return true;
    } catch (const std::exception &error) {
      setStatus(std::string(tr("保存失败: ", "Save failed: ")) + error.what());
      return false;
    }
  }

  bool exportSongZipTo(std::filesystem::path outPath,
                       const nlohmann::json &overrides = {}) {
    try {
      outPath = ensureExtension(std::move(outPath), ".zip");
      if (audioBytes_.empty() || !audioPath_) {
        throw std::runtime_error(
            tr("导出单曲 ZIP 前请先加载音频文件",
               "Load an audio file before exporting a song ZIP"));
      }
      const auto &chart = doc_.chart();
      SongExportSpec spec;
      spec.id = overrides.value("id", chart.songId.empty() ? "custom_song"
                                                           : chart.songId);
      spec.name = overrides.value(
          "name", chart.songName.empty() ? spec.id : chart.songName);
      spec.author = overrides.value(
          "author", !songAuthor_.empty()
                        ? songAuthor_
                        : (chart.author.empty() ? "Unknown" : chart.author));
      spec.genre = overrides.value("genre", !songGenre_.empty()
                                                ? songGenre_
                                                : std::string("Electronic"));
      spec.bpm = chart.barPerMin > 0.f ? chart.barPerMin * 4.f : 120.f;
      spec.durationSeconds =
          audioDuration_ > 0.0
              ? audioDuration_
              : std::max(1.0, audioSeconds(chart.lastNoteTime(), chart));
      spec.audioName = pathToUtf8(audioPath_->filename());
      spec.audioBytes = audioBytes_;
      if (overrides.contains("cover") && !overrides.at("cover").is_null()) {
        const auto coverStr = overrides.at("cover").get<std::string>();
        if (!coverStr.empty()) {
          const auto coverPath = pathFromUtf8(coverStr);
          spec.coverBytes = platform::readFile(coverPath);
          spec.coverName = pathToUtf8(coverPath.filename());
        }
      } else if (!coverBytes_.empty() && coverPath_) {
        spec.coverBytes = coverBytes_;
        spec.coverName = pathToUtf8(coverPath_->filename());
      }
      const std::string chartFile =
          chartPath_ ? "maps/" + pathToUtf8(chartPath_->filename())
                     : "maps/" + chart.mapId + ".json";
      spec.charts.push_back(
          {chart.mapId.empty() ? "chart_0" : chart.mapId, chartFile, chart});
      const auto zip = buildStandaloneSongZip(spec);
      platform::writeFile(outPath, zip);
      setStatus(std::format("{}: {} ({} bytes)",
                            tr("已导出单曲 ZIP", "Exported song ZIP"),
                            pathToUtf8(outPath.filename()), zip.size()));
      return true;
    } catch (const std::exception &error) {
      setStatus(std::string(tr("导出 ZIP 失败: ", "Export ZIP failed: ")) +
                error.what());
      return false;
    }
  }

  void syncAudioToPlayhead() {
    if (!songTrack_ || !songTrack_->isLoaded() ||
        !(doc_.chart().barPerMin > 0.f)) {
      return;
    }
    const double sec = audioSeconds(playheadBar_, doc_.chart());
    const bool inRange =
        sec >= 0.0 && (audioDuration_ <= 0.0 || sec < audioDuration_ - 0.01);
    if (!playing_) {
      songTrack_->pause();
      if (inRange) {
        songTrack_->seek(sec);
      }
      return;
    }
    if (inRange) {
      songTrack_->setRate(playbackRate_);
      songTrack_->seek(sec);
      if (!songTrack_->isPlaying()) {
        songTrack_->play(false);
      }
    } else {
      songTrack_->pause();
    }
  }

  bool hasSongBounds() const {
    return audioDuration_ > 0.0 && doc_.chart().barPerMin > 0.f;
  }

  double songEndBar() const {
    if (hasSongBounds()) {
      return std::max(0.0, chartBars(audioDuration_, doc_.chart()));
    }
    return std::max(16.0,
                    static_cast<double>(doc_.chart().lastNoteTime()) + 4.0);
  }

  double clampPlayheadBar(double bar) const {
    if (hasSongBounds()) {
      return std::clamp(bar, 0.0, songEndBar());
    }
    return std::max(0.0, bar);
  }

  void seekBar(double bar) {
    playheadBar_ = clampPlayheadBar(bar);
    syncAudioToPlayhead();
    syncSessionToPlayhead();
    lastBeatIndex_ = static_cast<int>(std::floor(playheadBar_ * 4.0));
  }

  void setPlaying(bool play) {
    if (playing_ == play) {
      return;
    }
    playing_ = play;
    if (playing_) {
      if (loopEnabled_ && loopEnd_ > loopStart_ &&
          (playheadBar_ < loopStart_ || playheadBar_ >= loopEnd_)) {
        playheadBar_ = clampPlayheadBar(loopStart_);
      } else if (hasSongBounds() && playheadBar_ >= songEndBar() - 1e-4) {
        playheadBar_ = 0.0;
      }
    }
    syncSessionToPlayhead();
    syncAudioToPlayhead();
    lastBeatIndex_ = static_cast<int>(std::floor(playheadBar_ * 4.0));
  }

  void setPlaybackRate(double rate) {
    playbackRate_ = std::clamp(rate, 0.25, 2.0);
    if (songTrack_) {
      songTrack_->setRate(playbackRate_);
    }
    rebuildPlayfield();
  }

  void stepPlayback(double dt) {
    if (doc_.revision() != syncedRevision_) {
      rebuildPlayfield();
    }
    if (!playing_) {
      return;
    }

    const auto &chart = doc_.chart();
    const double prevSec =
        chart.barPerMin > 0.f ? audioSeconds(playheadBar_, chart) : 0.0;
    const bool hasAudio =
        songTrack_ && songTrack_->isLoaded() && chart.barPerMin > 0.f;
    const bool bounded = hasSongBounds();
    const double endBar = bounded ? songEndBar() : 0.0;
    bool reachedSongEnd = false;

    if (hasAudio && prevSec >= 0.0 &&
        (audioDuration_ <= 0.0 || prevSec < audioDuration_ - 0.02)) {
      if (!songTrack_->isPlaying()) {
        songTrack_->setRate(playbackRate_);
        songTrack_->seek(prevSec);
        songTrack_->play(false);
      }
      if (songTrack_->isPlaying()) {
        playheadBar_ = chartBars(songTrack_->position(), chart);
      } else if (bounded && songTrack_->position() >= audioDuration_ - 0.05) {
        playheadBar_ = endBar;
        reachedSongEnd = true;
      } else {
        playheadBar_ += dt * (chart.barPerMin / 60.0) * playbackRate_;
      }
    } else if (chart.barPerMin > 0.f) {
      // Lead-in before audio start: advance smoothly without jumping.
      playheadBar_ += dt * (chart.barPerMin / 60.0) * playbackRate_;
      if (hasAudio) {
        const double nextSec = audioSeconds(playheadBar_, chart);
        if (prevSec < 0.0 && nextSec >= 0.0 &&
            (audioDuration_ <= 0.0 || nextSec < audioDuration_ - 0.02)) {
          songTrack_->setRate(playbackRate_);
          songTrack_->seek(nextSec);
          songTrack_->play(false);
        }
      }
    }

    if (loopEnabled_ && loopEnd_ > loopStart_ && playheadBar_ >= loopEnd_) {
      seekBar(loopStart_);
      return;
    }

    if (bounded && (reachedSongEnd || playheadBar_ >= endBar - 1e-4)) {
      playheadBar_ = endBar;
      setPlaying(false);
      return;
    }

    const double songSec =
        chart.barPerMin > 0.f ? audioSeconds(playheadBar_, chart) : 0.0;
    const double durSec =
        audioDuration_ > 0.0 ? audioDuration_ : std::max(songSec + 10.0, 60.0);
    PointerFrame emptyInput;
    const auto stepOut =
        session_.step({emptyInput,
                       dt,
                       static_cast<std::uint64_t>(platform::ticks().count()),
                       false,
                       game::AudioSnapshot{songSec, durSec, true},
                       {}});
    if (session_.ending().active()) {
      syncSessionToPlayhead();
    }
    playfield_.update(session_, dt, scrollSpeed_);

    if (sfxVolume_ > 0.f) {
      for (const auto &hit : stepOut.hits) {
        audio_.playHitSound(hit.type, hit.result);
      }
    }

    if (metronomeEnabled_ && sfxVolume_ > 0.f) {
      const int beat = static_cast<int>(std::floor(playheadBar_ * 4.0));
      if (beat > lastBeatIndex_) {
        audio_.playHitSound(beat % 4 == 0 ? NoteType::Tap : NoteType::Chain,
                            beat % 4 == 0 ? Judgment::Perfect : Judgment::Good);
      }
      lastBeatIndex_ = beat;
    }
  }

  void renderPlayfieldToTarget() {
    if (!device_ || !playfieldTarget_.valid() || !playfieldAssets_) {
      return;
    }
    const render::AnimationComposition emptyEnding{};
    const game::EndingClips noEndings{emptyEnding, emptyEnding, emptyEnding};
    const game::PlayfieldOptions opts{.scrollSpeed = scrollSpeed_,
                                      .accel = false,
                                      .apFcIndicator = true,
                                      .showMeasureGuides = showMeasureGuides_,
                                      .chainCenterPattern = chainCenterPattern_,
                                      .particleDetail = ParticleDetail::More};

    render::Device::Target target(*device_, playfieldTarget_,
                                  {canvas::width, canvas::height});
    device_->canvas().clear({0.032f, 0.050f, 0.078f, 1.f});
    playfield_.draw(device_->canvas(), session_, playfieldAssets_->visuals(),
                    noEndings, opts);
  }

  void startIpc(std::uint16_t port) {
    std::string err;
    if (ipc_.start(port, err)) {
      ipcPort_ = ipc_.port();
      pushLog(std::format("IPC listening on 127.0.0.1:{}", ipcPort_));
      setStatus(std::format("IPC 127.0.0.1:{}", ipcPort_));
    } else {
      setStatus("IPC start failed: " + err);
    }
  }

  void handleRpcAsync(std::string_view method, const nlohmann::json &params,
                      IpcServer::RpcResponder respond) {
    pushLog(std::format("RPC {}", method));

    // Async editor.open when audio decoding is requested so UI never stalls.
    if (method == "editor.open") {
      const bool hasExplicitAudio =
          params.contains("audio") && !params.at("audio").is_null() &&
          !params.at("audio").get<std::string>().empty();
      const bool hasExplicitCover =
          params.contains("cover") && !params.at("cover").is_null();
      const bool autoMedia = params.value("autoLoadMedia", true);

      try {
        if (params.value("newChart", false)) {
          executeAction(PendingAction::NewChart);
          rebuildPlayfield();
        }
        if (params.contains("chart") && !params.at("chart").is_null()) {
          const auto p = params.at("chart").get<std::string>();
          if (!p.empty()) {
            openChartFileOrThrow(pathFromUtf8(p),
                                 autoMedia && !hasExplicitAudio,
                                 autoMedia && !hasExplicitCover);
          }
        }
        if (hasExplicitCover) {
          const auto p = params.at("cover").get<std::string>();
          if (p.empty()) {
            clearCover();
          } else {
            openCoverFileOrThrow(pathFromUtf8(p));
          }
        }
        if (params.contains("author") && params.at("author").is_string()) {
          songAuthor_ = params.at("author").get<std::string>();
          chartDraftRev_ = static_cast<std::uint64_t>(-1);
        }
        if (params.contains("genre") && params.at("genre").is_string()) {
          songGenre_ = params.at("genre").get<std::string>();
          chartDraftRev_ = static_cast<std::uint64_t>(-1);
        }
      } catch (const std::exception &error) {
        respond(std::nullopt, error.what());
        return;
      }

      const auto buildOpenResult = [this]() -> nlohmann::json {
        return {
            {"ok", true},
            {"chartPath", chartPath_ ? pathToUtf8(*chartPath_) : ""},
            {"audioPath", audioPath_ ? pathToUtf8(*audioPath_) : ""},
            {"coverPath", coverPath_ ? pathToUtf8(*coverPath_) : ""},
            {"audioDuration", audioDuration_},
            {"author", songAuthor_},
            {"genre", songGenre_},
            {"revision", doc_.revision()},
            {"combo", doc_.comboCount()},
            {"song", doc_.chart().songName},
            {"bpm", doc_.chart().barPerMin * 4.f},
            {"timeOffset", doc_.chart().timeOffset},
        };
      };

      if (!hasExplicitAudio) {
        respond(buildOpenResult(), {});
        return;
      }

      const auto audioPath =
          pathFromUtf8(params.at("audio").get<std::string>());
      const std::uint64_t token = ++audioLoadToken_;
      setStatus(std::format("{}: {}...", tr("正在加载音频", "Loading audio"),
                            pathToUtf8(audioPath.filename())));
      worker_.post([this, audioPath, token, buildOpenResult,
                    respond = std::move(respond)]() mutable {
        try {
          auto bytes = platform::readFile(audioPath);
          auto wf = decodeWaveform(bytes, 240);
          postUi([this, audioPath, token, bytes = std::move(bytes),
                  wf = std::move(wf), buildOpenResult,
                  respond = std::move(respond)]() mutable {
            try {
              if (token == audioLoadToken_) {
                installDecodedAudio(audioPath, std::move(bytes), std::move(wf));
              }
              respond(buildOpenResult(), {});
            } catch (const std::exception &error) {
              respond(std::nullopt, error.what());
            }
          });
        } catch (const std::exception &error) {
          respond(std::nullopt, error.what());
        }
      });
      return;
    }

    // Heavy offline audio/ZIP/DSP/spectrogram RPCs execute off the UI thread.
    if (method == "editor.render_audio") {
      AudioPreviewOptions opts;
      opts.fromBar = params.value("fromBar", std::max(0.0, playheadBar_));
      if (params.contains("toBar") && !params.at("toBar").is_null()) {
        opts.toBar = params.at("toBar").get<double>();
      }
      opts.metronome = params.value("metronome", false);
      opts.musicVolume = params.value("musicVol", musicVolume_);
      opts.sfxVolume = params.value("sfxVol", sfxVolume_);
      const auto outPath = pathFromUtf8(params.at("out").get<std::string>());
      auto chartCopy = doc_.chart();
      auto audioCopy = audioBytes_;
      std::optional<Theme> themeCopy =
          activeTheme_ ? std::optional<Theme>(*activeTheme_) : std::nullopt;
      worker_.post([opts, outPath, chartCopy = std::move(chartCopy),
                    audioCopy = std::move(audioCopy),
                    themeCopy = std::move(themeCopy),
                    respond = std::move(respond)]() mutable {
        try {
          const auto rendered = renderAudioPreview(
              chartCopy, themeCopy ? &*themeCopy : nullptr, audioCopy, opts);
          platform::writeFile(outPath, rendered.wav);
          respond(nlohmann::json{{"ok", true},
                                 {"output", pathToUtf8(outPath)},
                                 {"sampleRate", rendered.sampleRate},
                                 {"durationSeconds", rendered.durationSeconds},
                                 {"hitEvents", rendered.hitEvents},
                                 {"bytes", rendered.wav.size()}},
                  {});
        } catch (const std::exception &error) {
          respond(std::nullopt, error.what());
        }
      });
      return;
    }

    if (method == "editor.export_song_zip") {
      const auto outPath = ensureExtension(
          pathFromUtf8(params.at("out").get<std::string>()), ".zip");
      if (audioBytes_.empty() || !audioPath_) {
        respond(std::nullopt, "Load an audio file before exporting a song ZIP");
        return;
      }
      const auto &chart = doc_.chart();
      SongExportSpec spec;
      spec.id = params.value("id", chart.songId.empty() ? "custom_song"
                                                        : chart.songId);
      spec.name = params.value("name", chart.songName.empty() ? spec.id
                                                              : chart.songName);
      spec.author = params.value(
          "author", !songAuthor_.empty()
                        ? songAuthor_
                        : (chart.author.empty() ? "Unknown" : chart.author));
      spec.genre = params.value("genre", !songGenre_.empty()
                                             ? songGenre_
                                             : std::string("Electronic"));
      spec.bpm = chart.barPerMin > 0.f ? chart.barPerMin * 4.f : 120.f;
      spec.durationSeconds =
          audioDuration_ > 0.0
              ? audioDuration_
              : std::max(1.0, audioSeconds(chart.lastNoteTime(), chart));
      spec.audioName = pathToUtf8(audioPath_->filename());
      spec.audioBytes = audioBytes_;
      std::optional<std::filesystem::path> overrideCoverPath;
      if (params.contains("cover") && !params.at("cover").is_null()) {
        const auto s = params.at("cover").get<std::string>();
        if (!s.empty()) {
          overrideCoverPath = pathFromUtf8(s);
        }
      } else if (!coverBytes_.empty() && coverPath_) {
        spec.coverBytes = coverBytes_;
        spec.coverName = pathToUtf8(coverPath_->filename());
      }
      const std::string chartFile =
          chartPath_ ? "maps/" + pathToUtf8(chartPath_->filename())
                     : "maps/" + chart.mapId + ".json";
      spec.charts.push_back(
          {chart.mapId.empty() ? "chart_0" : chart.mapId, chartFile, chart});
      worker_.post([this, outPath, spec = std::move(spec), overrideCoverPath,
                    respond = std::move(respond)]() mutable {
        try {
          if (overrideCoverPath) {
            spec.coverBytes = platform::readFile(*overrideCoverPath);
            spec.coverName = pathToUtf8(overrideCoverPath->filename());
          }
          const auto zip = buildStandaloneSongZip(spec);
          platform::writeFile(outPath, zip);
          const auto sz = zip.size();
          postUi([this, outPath, sz] {
            setStatus(std::format("{}: {} ({} bytes)",
                                  tr("已导出单曲 ZIP", "Exported song ZIP"),
                                  pathToUtf8(outPath.filename()), sz));
          });
          respond(nlohmann::json{{"ok", true}, {"output", pathToUtf8(outPath)}},
                  {});
        } catch (const std::exception &error) {
          respond(std::nullopt, error.what());
        }
      });
      return;
    }

    if (method == "editor.analyze_tempo" ||
        method == "editor.analyze_sections" ||
        method == "editor.extract_onsets" ||
        method == "editor.render_spectrogram") {
      std::string methodStr(method);
      std::optional<std::filesystem::path> overridePath;
      if (params.contains("audio") && params.at("audio").is_string()) {
        const auto p = params.at("audio").get<std::string>();
        if (!p.empty()) {
          overridePath = pathFromUtf8(p);
        }
      }
      if (!overridePath && audioBytes_.empty()) {
        respond(std::nullopt,
                "No audio loaded in editor and no 'audio' file path provided");
        return;
      }
      auto audioCopy = overridePath ? std::vector<std::uint8_t>{} : audioBytes_;
      auto cachedPcmCopy =
          (!overridePath && !cachedAnalysisPcm_.samples.empty())
              ? std::optional<DecodedMonoPcm>(cachedAnalysisPcm_)
              : std::nullopt;
      auto chartCopy = doc_.chart();
      const double curPlayhead = playheadBar_;
      const int curGridDiv = gridDiv_;
      const std::uint64_t audioToken = audioLoadToken_;

      worker_.post([this, methodStr = std::move(methodStr), params,
                    overridePath, audioCopy = std::move(audioCopy),
                    cachedPcmCopy = std::move(cachedPcmCopy),
                    chartCopy = std::move(chartCopy), curPlayhead, curGridDiv,
                    audioToken, respond = std::move(respond)]() mutable {
        try {
          std::vector<std::uint8_t> loadedOverride;
          std::span<const std::uint8_t> rawAudio = audioCopy;
          if (overridePath) {
            loadedOverride = platform::readFile(*overridePath);
            rawAudio = loadedOverride;
          }
          auto ensurePcm = [&]() -> const DecodedMonoPcm & {
            if (!cachedPcmCopy) {
              cachedPcmCopy = decodeMonoPcm(rawAudio, 22050);
              if (!overridePath) {
                auto pcmForUi = *cachedPcmCopy;
                postUi([this, audioToken,
                        pcmForUi = std::move(pcmForUi)]() mutable {
                  if (audioToken == audioLoadToken_) {
                    cachedAnalysisPcm_ = std::move(pcmForUi);
                  }
                });
              }
            }
            return *cachedPcmCopy;
          };

          if (methodStr == "editor.analyze_tempo") {
            TempoOptions opts;
            opts.minBpm = params.value("minBpm", 65.0);
            opts.maxBpm = params.value("maxBpm", 220.0);
            opts.maxCandidates = params.value("maxCandidates", 5);
            const auto &pcm = ensurePcm();
            respond(toJson(estimateTempo(pcm.samples, pcm.sampleRate, opts)),
                    {});
            return;
          }

          const double barPerMin =
              params.contains("bpm")
                  ? params.at("bpm").get<double>() / 4.0
                  : (chartCopy.barPerMin > 0.f ? chartCopy.barPerMin : 30.0);
          const double offset =
              params.value("offset", static_cast<double>(chartCopy.timeOffset));

          if (methodStr == "editor.analyze_sections") {
            const auto &pcm = ensurePcm();
            respond(toJson(analyzeSections(pcm.samples, pcm.sampleRate,
                                           barPerMin, offset)),
                    {});
            return;
          }

          if (methodStr == "editor.extract_onsets") {
            OnsetExtractOptions opts;
            opts.barPerMin = barPerMin;
            opts.timeOffset = offset;
            if (params.contains("fromBar") && !params.at("fromBar").is_null()) {
              opts.fromBar = params.at("fromBar").get<double>();
            }
            if (params.contains("toBar") && !params.at("toBar").is_null()) {
              opts.toBar = params.at("toBar").get<double>();
            }
            opts.gridDiv = params.value("gridDiv", curGridDiv);
            if (params.contains("band") && params.at("band").is_string()) {
              const auto b =
                  parseBandName(params.at("band").get<std::string>());
              if (!b) {
                throw std::invalid_argument(
                    "band must be 'all', 'low', 'mid', or 'high'");
              }
              opts.band = *b;
            }
            opts.sensitivity = params.value("sensitivity", 0.55f);
            opts.minIntervalMs = params.value("minIntervalMs", 55.0);
            opts.maxEvents = params.value("maxEvents", 1000);
            const auto &pcm = ensurePcm();
            respond(toJson(extractOnsets(pcm.samples, pcm.sampleRate, opts)),
                    {});
            return;
          }

          // editor.render_spectrogram
          SpectrogramPreviewOptions opts;
          opts.barPerMin = barPerMin;
          opts.timeOffset = offset;
          opts.fromBar = params.value("fromBar", std::max(0.0, curPlayhead));
          opts.toBar = params.value("toBar", opts.fromBar + 4.0);
          opts.width = params.value("width", 1280);
          opts.height = params.value("height", 540);
          opts.gridDiv = params.value("gridDiv", curGridDiv);
          if (params.contains("band") && params.at("band").is_string()) {
            const auto b = parseBandName(params.at("band").get<std::string>());
            if (!b) {
              throw std::invalid_argument(
                  "band must be 'all', 'low', 'mid', or 'high'");
            }
            opts.band = *b;
          }
          opts.sensitivity = params.value("sensitivity", 0.55f);
          const bool overlayChart = params.value("overlayChart", true);
          const auto img = renderSpectrogramPreview(
              rawAudio, overlayChart ? &chartCopy : nullptr, opts);
          nlohmann::json resp{
              {"ok", true},           {"width", img.width},
              {"height", img.height}, {"fromBar", opts.fromBar},
              {"toBar", opts.toBar},  {"bytes", img.png.size()}};
          if (params.contains("out") && !params.at("out").is_null()) {
            const auto outPath =
                pathFromUtf8(params.at("out").get<std::string>());
            platform::writeFile(outPath, img.png);
            resp["output"] = pathToUtf8(outPath);
          }
          if (params.value("includeBase64", true)) {
            resp["base64Png"] = encodeBase64(img.png);
          }
          respond(std::move(resp), {});
        } catch (const std::exception &error) {
          respond(std::nullopt, error.what());
        }
      });
      return;
    }

    // All fast lightweight RPCs respond immediately on the main thread.
    try {
      respond(handleRpcSync(method, params), {});
    } catch (const std::exception &error) {
      respond(std::nullopt, error.what());
    }
  }

  nlohmann::json handleRpcSync(std::string_view method,
                               const nlohmann::json &params) {

    if (method == "editor.get_state") {
      nlohmann::json sel = nlohmann::json::array();
      for (const auto &k : selection_) {
        sel.push_back(toJson(k));
      }
      return {
          {"chartPath", chartPath_ ? pathToUtf8(*chartPath_) : ""},
          {"audioPath", audioPath_ ? pathToUtf8(*audioPath_) : ""},
          {"coverPath", coverPath_ ? pathToUtf8(*coverPath_) : ""},
          {"audioDuration", audioDuration_},
          {"author", songAuthor_},
          {"genre", songGenre_},
          {"playheadBar", playheadBar_},
          {"playheadSeconds", doc_.chart().barPerMin > 0.f
                                  ? audioSeconds(playheadBar_, doc_.chart())
                                  : 0.0},
          {"playing", playing_},
          {"playbackRate", playbackRate_},
          {"loopEnabled", loopEnabled_},
          {"loopStart", loopStart_},
          {"loopEnd", loopEnd_},
          {"gridDiv", gridDiv_},
          {"dirty", doc_.dirty()},
          {"revision", doc_.revision()},
          {"undoDepth", doc_.undoDepth()},
          {"redoDepth", doc_.redoDepth()},
          {"selectedNotes", std::move(sel)},
          {"theme", activeThemeId_},
      };
    }

    if (method == "editor.inspect") {
      return toJson(inspectChart(doc_.chart()));
    }

    if (method == "editor.validate") {
      const auto diags = validateChart(doc_.chart());
      nlohmann::json list = nlohmann::json::array();
      for (const auto &d : diags) {
        list.push_back(toJson(d));
      }
      return {{"valid", !hasValidationErrors(diags)},
              {"diagnostics", std::move(list)}};
    }

    if (method == "editor.query") {
      const auto filter = parseQueryFilter(params);
      const auto notes = doc_.query(filter);
      nlohmann::json items = nlohmann::json::array();
      for (const auto &n : notes) {
        items.push_back(toJson(n));
      }
      return {{"count", notes.size()}, {"notes", std::move(items)}};
    }

    if (method == "editor.apply_ops") {
      const auto ops = parseEditOps(params);
      const auto label =
          params.value("label", std::format("Agent ({} ops)", ops.size()));
      const auto res = doc_.apply(ops, label);
      auto out = toJson(res);
      if (res.ok) {
        rebuildPlayfield();
        out["combo"] = doc_.comboCount();
        out["valid"] = !hasValidationErrors(diagnostics_);
        nlohmann::json diags = nlohmann::json::array();
        for (const auto &d : diagnostics_) {
          diags.push_back(toJson(d));
        }
        out["diagnostics"] = std::move(diags);
      }
      return out;
    }

    if (method == "editor.undo") {
      const bool ok = doc_.undo();
      if (ok) {
        rebuildPlayfield();
      }
      return {{"ok", ok},
              {"revision", doc_.revision()},
              {"undoDepth", doc_.undoDepth()},
              {"redoDepth", doc_.redoDepth()}};
    }

    if (method == "editor.redo") {
      const bool ok = doc_.redo();
      if (ok) {
        rebuildPlayfield();
      }
      return {{"ok", ok},
              {"revision", doc_.revision()},
              {"undoDepth", doc_.undoDepth()},
              {"redoDepth", doc_.redoDepth()}};
    }

    if (method == "editor.seek") {
      double bar = playheadBar_;
      if (params.contains("bar")) {
        bar = params.at("bar").get<double>();
      } else if (params.contains("seconds") && doc_.chart().barPerMin > 0.f) {
        bar = chartBars(params.at("seconds").get<double>(), doc_.chart());
      }
      seekBar(bar);
      return {{"ok", true},
              {"playheadBar", playheadBar_},
              {"playheadSeconds", doc_.chart().barPerMin > 0.f
                                      ? audioSeconds(playheadBar_, doc_.chart())
                                      : 0.0}};
    }

    if (method == "editor.playback") {
      if (params.contains("rate")) {
        setPlaybackRate(params.at("rate").get<double>());
      }
      if (params.contains("loopEnabled")) {
        loopEnabled_ = params.at("loopEnabled").get<bool>();
      }
      if (params.contains("loopStart")) {
        loopStart_ = params.at("loopStart").get<double>();
      }
      if (params.contains("loopEnd")) {
        loopEnd_ = params.at("loopEnd").get<double>();
      }
      if (params.contains("playing")) {
        setPlaying(params.at("playing").get<bool>());
      }
      return {{"ok", true},
              {"playing", playing_},
              {"playbackRate", playbackRate_},
              {"loopEnabled", loopEnabled_},
              {"loopStart", loopStart_},
              {"loopEnd", loopEnd_}};
    }

    if (method == "editor.capture_preview") {
      const std::string view = params.value("view", std::string("playfield"));
      RenderedImage img;
      if (view == "playfield") {
        if (!activeTheme_) {
          throw std::runtime_error("No active theme loaded");
        }
        PlayfieldPreviewOptions opts;
        opts.bar = params.value("bar", playheadBar_);
        if (params.contains("fromBar") && params.contains("toBar")) {
          opts.fromBar = params.at("fromBar").get<double>();
          opts.toBar = params.at("toBar").get<double>();
        }
        opts.step = params.value("step", 0.25);
        opts.cols = params.value("cols", 4);
        opts.width = params.value("width", 960);
        opts.height = params.value("height", 540);
        opts.scrollSpeed = params.value("speed", scrollSpeed_);
        opts.chordHighlight = params.value("chordHighlight", chordHighlight_);
        opts.showMeasureGuides =
            params.value("showMeasureGuides", showMeasureGuides_);
        img = renderPlayfieldPreview(doc_.chart(), *activeTheme_, opts);
      } else if (view == "timeline") {
        TimelinePreviewOptions opts;
        opts.fromBar =
            params.value("fromBar", std::max(0.0, playheadBar_ - 1.0));
        opts.toBar = params.value("toBar", opts.fromBar + 4.0);
        opts.width = params.value("width", 960);
        opts.height = params.value("height", 1080);
        opts.gridDiv = params.value("gridDiv", gridDiv_);
        opts.showNoteIds = params.value("showNoteIds", true);
        img = renderTimelinePreview(doc_.chart(), activeTheme_,
                                    waveform_.empty() ? nullptr : &waveform_,
                                    opts);
      } else {
        throw std::invalid_argument("view must be 'playfield' or 'timeline'");
      }

      nlohmann::json resp{{"ok", true},
                          {"view", view},
                          {"width", img.width},
                          {"height", img.height},
                          {"frames", img.frameCount},
                          {"bytes", img.png.size()}};
      if (params.contains("out") && !params.at("out").is_null()) {
        const auto outPath = pathFromUtf8(params.at("out").get<std::string>());
        platform::writeFile(outPath, img.png);
        resp["output"] = pathToUtf8(outPath);
      }
      if (params.value("includeBase64", true)) {
        resp["base64Png"] = encodeBase64(img.png);
      }
      return resp;
    }

    if (method == "editor.export_chart") {
      const auto outPath =
          params.contains("out") && !params.at("out").is_null()
              ? pathFromUtf8(params.at("out").get<std::string>())
              : chartPath_.value_or(pathFromUtf8("chart.json"));
      const bool ok = saveChartTo(outPath);
      return {{"ok", ok}, {"output", pathToUtf8(outPath)}};
    }

    throw std::invalid_argument("Unknown RPC method: " + std::string(method));
  }

  void openDialog(DialogRequest::Kind kind, bool save) {
    auto *payload =
        new std::pair<PendingDialogs *, DialogRequest::Kind>(&dialogs_, kind);
    static constexpr SDL_DialogFileFilter jsonFilters[] = {
        {"Rynamix Chart (*.json)", "json"}};
    static constexpr SDL_DialogFileFilter audioFilters[] = {
        {"Audio (*.ogg;*.wav)", "ogg;wav"}};
    static constexpr SDL_DialogFileFilter coverFilters[] = {
        {"Cover Image (*.png;*.jpg;*.jpeg;*.webp)", "png;jpg;jpeg;webp"}};
    static constexpr SDL_DialogFileFilter zipFilters[] = {
        {"Song Package (*.zip)", "zip"}};

    const SDL_DialogFileFilter *filters =
        kind == DialogRequest::Kind::OpenAudio       ? audioFilters
        : kind == DialogRequest::Kind::OpenCover     ? coverFilters
        : kind == DialogRequest::Kind::ExportSongZip ? zipFilters
                                                     : jsonFilters;
    if (save) {
      SDL_ShowSaveFileDialog(onFileDialogResult, payload, window_, filters, 1,
                             nullptr);
    } else {
      SDL_ShowOpenFileDialog(onFileDialogResult, payload, window_, filters, 1,
                             nullptr, false);
    }
  }

  void pollFileDialogs() {
    std::vector<DialogRequest> ready;
    {
      std::lock_guard lock(dialogs_.mutex);
      ready.swap(dialogs_.completed);
    }
    for (const auto &req : ready) {
      const auto path = pathFromUtf8(req.path);
      switch (req.kind) {
      case DialogRequest::Kind::OpenChart:
        openChartFile(path, true, true);
        break;
      case DialogRequest::Kind::OpenAudio:
        openAudioFile(path);
        break;
      case DialogRequest::Kind::OpenCover:
        openCoverFile(path);
        break;
      case DialogRequest::Kind::SaveChartAs:
        saveChartTo(path);
        break;
      case DialogRequest::Kind::ExportSongZip:
        exportSongZipTo(path);
        break;
      }
    }
  }

  void ensureSideEnabled(NoteSide side) {
    if (side == NoteSide::Left && doc_.chart().leftRegion == RegionType::None) {
      SetMetadataOp meta;
      meta.leftRegion = RegionType::Auto;
      doc_.apply(meta, "Enable left lane");
      setStatus(tr("已自动启用左轨 (自动)", "Enabled Left lane (Auto)"));
    } else if (side == NoteSide::Right &&
               doc_.chart().rightRegion == RegionType::None) {
      SetMetadataOp meta;
      meta.rightRegion = RegionType::Auto;
      doc_.apply(meta, "Enable right lane");
      setStatus(tr("已自动启用右轨 (自动)", "Enabled Right lane (Auto)"));
    }
  }

  void cycleSideRegion(bool isLeft) {
    const RegionType cur =
        isLeft ? doc_.chart().leftRegion : doc_.chart().rightRegion;
    const RegionType next = cur == RegionType::Auto    ? RegionType::Pad
                            : cur == RegionType::Pad   ? RegionType::Mixer
                            : cur == RegionType::Mixer ? RegionType::None
                                                       : RegionType::Auto;
    SetMetadataOp meta;
    if (isLeft) {
      meta.leftRegion = next;
    } else {
      meta.rightRegion = next;
    }
    doc_.apply(meta, isLeft ? "Switch left region" : "Switch right region");
  }

  std::optional<NoteId> findParentHoldId(NoteSide side, NoteId subId) const {
    for (const auto &n : notesFor(doc_.chart(), side)) {
      if (n.type == NoteType::Hold && n.subId == subId) {
        return n.id;
      }
    }
    return std::nullopt;
  }

  void copySelection() {
    if (selection_.empty()) {
      return;
    }
    clipboard_.clear();
    float minBar = 1e9f;
    std::vector<LocatedNote> picked;
    for (const auto &key : selection_) {
      if (const auto found = doc_.find(key)) {
        if (found->note.type == NoteType::Sub) {
          continue;
        }
        picked.push_back(*found);
        minBar = std::min(minBar, found->note.time);
      }
    }
    for (const auto &item : picked) {
      ClipboardItem ci;
      ci.lane = item.lane;
      ci.type = item.note.type;
      ci.relTime = item.note.time - minBar;
      ci.position = item.note.position;
      ci.width = item.note.width;
      if (item.note.type == NoteType::Hold && item.note.subId != noNote) {
        if (const auto sub = doc_.find({item.lane, item.note.subId})) {
          ci.duration = std::max(0.0625f, sub->note.time - item.note.time);
        }
      }
      clipboard_.push_back(ci);
    }
    setStatus(lang_ == Lang::ZhCN
                  ? std::format("已复制 {} 个音符", clipboard_.size())
                  : std::format("Copied {} note(s)", clipboard_.size()));
  }

  void pasteClipboard(std::optional<float> targetBar = std::nullopt) {
    if (clipboard_.empty()) {
      return;
    }
    const float baseBar =
        targetBar.value_or(snapBar(static_cast<float>(playheadBar_)));
    std::vector<EditOp> ops;
    ops.reserve(clipboard_.size());
    for (const auto &item : clipboard_) {
      if (item.type == NoteType::Hold && item.duration > 0.f) {
        ops.push_back(AddHoldOp{item.lane, baseBar + item.relTime,
                                baseBar + item.relTime + item.duration,
                                item.position, item.width});
      } else {
        ops.push_back(AddNoteOp{item.lane, item.type, baseBar + item.relTime,
                                item.position, item.width});
      }
    }
    const auto res = doc_.apply(ops, "Paste notes");
    if (res.ok) {
      selection_ = res.created;
      setStatus(lang_ == Lang::ZhCN
                    ? std::format("已粘贴 {} 个音符到 B{:.2f}",
                                  clipboard_.size(), baseBar)
                    : std::format("Pasted {} note(s) at B{:.2f}",
                                  clipboard_.size(), baseBar));
    }
  }

  void duplicateSelection(float barOffset) {
    if (selection_.empty()) {
      return;
    }
    std::vector<EditOp> ops;
    for (const auto &key : selection_) {
      const auto found = doc_.find(key);
      if (!found || found->note.type == NoteType::Sub) {
        continue;
      }
      const auto &n = found->note;
      if (n.type == NoteType::Hold && n.subId != noNote) {
        if (const auto sub = doc_.find({found->lane, n.subId})) {
          ops.push_back(AddHoldOp{found->lane, n.time + barOffset,
                                  sub->note.time + barOffset, n.position,
                                  n.width});
        }
      } else {
        ops.push_back(AddNoteOp{found->lane, n.type, n.time + barOffset,
                                n.position, n.width});
      }
    }
    if (!ops.empty()) {
      const auto res = doc_.apply(ops, "Duplicate selection");
      if (res.ok) {
        selection_ = res.created;
      }
    }
  }

  void mirrorSelection() {
    if (selection_.empty()) {
      return;
    }
    std::vector<EditOp> ops;
    std::vector<NoteKey> nextSel;
    std::unordered_set<int> handled;
    for (const auto &key : selection_) {
      const auto found = doc_.find(key);
      if (!found) {
        continue;
      }
      const int idNum = std::to_underlying(found->note.id);
      if (found->note.type == NoteType::Sub) {
        if (const auto headId = findParentHoldId(found->lane, found->note.id)) {
          if (isSelected({found->lane, *headId})) {
            continue;
          }
        }
      }
      if (!handled.insert(idNum).second) {
        continue;
      }
      UpdateNoteOp upd;
      upd.id = found->note.id;
      upd.lane = found->lane;
      NoteSide dst = found->lane;
      if (found->lane == NoteSide::Center) {
        upd.position =
            std::clamp(5.f - (found->note.position + found->note.width), 0.f,
                       5.f - found->note.width);
      } else {
        dst = found->lane == NoteSide::Left ? NoteSide::Right : NoteSide::Left;
        upd.targetLane = dst;
      }
      ops.push_back(upd);
      nextSel.push_back({dst, found->note.id});
    }
    if (!ops.empty() && doc_.apply(ops, "Mirror selection").ok) {
      selection_ = std::move(nextSel);
    }
  }

  void deleteSelection() {
    if (selection_.empty()) {
      return;
    }
    DeleteNotesOp del;
    del.notes = selection_;
    if (doc_.apply(del, "Delete selection").ok) {
      selection_.clear();
    }
  }

  void handleShortcuts() {
    const auto &io = ImGui::GetIO();
    if (io.WantTextInput ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
      return;
    }
    const bool ctrl = io.KeyCtrl;
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) {
      if (io.KeyShift) {
        doc_.redo();
      } else {
        doc_.undo();
      }
    } else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) {
      doc_.redo();
    } else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_C, false)) {
      copySelection();
    } else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) {
      pasteClipboard();
    } else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) {
      duplicateSelection(1.f / static_cast<float>(gridDiv_));
    } else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
      if (chartPath_) {
        saveChartTo(*chartPath_);
      } else {
        openDialog(DialogRequest::Kind::SaveChartAs, true);
      }
    } else if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
      setPlaying(!playing_);
    } else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true)) {
      const double step = io.KeyShift ? 1.0 : (1.0 / gridDiv_);
      seekBar(std::round((playheadBar_ + step) * gridDiv_) / gridDiv_);
    } else if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) {
      const double step = io.KeyShift ? 1.0 : (1.0 / gridDiv_);
      seekBar(std::max(0.0, std::round((playheadBar_ - step) * gridDiv_) /
                                gridDiv_));
    } else if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket, false)) {
      stepGridDiv(-1);
    } else if (ImGui::IsKeyPressed(ImGuiKey_RightBracket, false)) {
      stepGridDiv(+1);
    } else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      if (dragKind_ != DragKind::None) {
        dragKind_ = DragKind::None;
        dragSnaps_.clear();
      } else {
        selection_.clear();
      }
    } else if ((ImGui::IsKeyPressed(ImGuiKey_Delete, false) ||
                ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) &&
               !selection_.empty()) {
      deleteSelection();
    }

    if (!ctrl) {
      if (ImGui::IsKeyPressed(ImGuiKey_V, false)) {
        tool_ = Tool::Select;
      } else if (ImGui::IsKeyPressed(ImGuiKey_1, false)) {
        tool_ = Tool::Tap;
      } else if (ImGui::IsKeyPressed(ImGuiKey_2, false)) {
        tool_ = Tool::Chain;
      } else if (ImGui::IsKeyPressed(ImGuiKey_3, false)) {
        tool_ = Tool::Hold;
      } else if (ImGui::IsKeyPressed(ImGuiKey_4, false)) {
        tool_ = Tool::Bar;
      }

      if (ImGui::IsKeyPressed(ImGuiKey_Q, false)) {
        sideMode_ = SideMode::Left;
        ensureSideEnabled(NoteSide::Left);
      } else if (ImGui::IsKeyPressed(ImGuiKey_W, false)) {
        sideMode_ = SideMode::Center;
      } else if (ImGui::IsKeyPressed(ImGuiKey_E, false)) {
        sideMode_ = SideMode::Right;
        ensureSideEnabled(NoteSide::Right);
      } else if (ImGui::IsKeyPressed(ImGuiKey_A, false)) {
        sideMode_ = SideMode::Auto;
      }
    }
  }

  void stepGridDiv(int delta) {
    static constexpr std::array divs{4, 6, 8, 12, 16, 24, 32};
    auto it = std::ranges::find(divs, gridDiv_);
    int idx = it == divs.end() ? 4 : static_cast<int>(it - divs.begin());
    idx = std::clamp(idx + delta, 0, static_cast<int>(divs.size()) - 1);
    gridDiv_ = divs[static_cast<std::size_t>(idx)];
  }

  bool isSelected(NoteKey key) const {
    return std::ranges::find(selection_, key) != selection_.end();
  }

  float snapBar(float bar, bool freeSnap = false) const {
    const float step = 1.f / static_cast<float>(gridDiv_);
    return std::max(0.f, playfield_geo::snapValue(bar, step, freeSnap));
  }

  float snapPos(float pos, bool freeSnap = false) const {
    return std::clamp(playfield_geo::snapValue(pos, posSnap_, freeSnap), 0.f,
                      5.f);
  }

  double songTotalBars() const {
    if (hasSongBounds()) {
      return std::max(1.0, songEndBar());
    }
    return std::max(16.0,
                    static_cast<double>(doc_.chart().lastNoteTime()) + 4.0);
  }

  void drawWorkspace() {
    const auto &io = ImGui::GetIO();
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(io.DisplaySize);
    constexpr ImGuiWindowFlags rootFlags =
        ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("##EditorRoot", nullptr, rootFlags);
    drawMenuBar();
    drawToolbar();
    ImGui::Separator();

    const float statusH = px(26.f);
    const float availH =
        std::max(px(220.f), ImGui::GetContentRegionAvail().y - statusH);
    const float totalW = std::max(px(640.f), ImGui::GetContentRegionAvail().x);
    const float splitterW = px(7.f);
    const float rightW = showSidebar_
                             ? std::clamp(std::floor(totalW * sidebarRatio_),
                                          px(280.f), totalW * 0.36f)
                             : 0.f;
    const float mainW = showSidebar_
                            ? std::max(px(480.f), totalW - rightW - splitterW)
                            : totalW;

    // Left/Main Stage: Dominant 1:1 3-Side Playfield Canvas + Bottom Waveform
    // Dock.
    ImGui::BeginChild("##MainStage", {mainW, availH}, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar |
                          ImGuiWindowFlags_NoScrollWithMouse);
    const float waveDockH = px(114.f);
    const float fieldH = std::max(px(200.f), ImGui::GetContentRegionAvail().y -
                                                 waveDockH - px(6.f));

    ImGui::BeginChild(
        "##PlayfieldStage", {0.f, fieldH}, ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    drawPlayfieldStage();
    ImGui::EndChild();

    ImGui::BeginChild(
        "##WaveformDock", {0.f, waveDockH}, ImGuiChildFlags_Borders,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    drawWaveformDock();
    ImGui::EndChild();
    ImGui::EndChild();

    if (showSidebar_) {
      ImGui::SameLine(0.f, 0.f);
      ImGui::InvisibleButton("##SidebarSplit", {splitterW, availH});
      if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
      }
      if (ImGui::IsItemActive()) {
        const float dx = ImGui::GetIO().MouseDelta.x;
        if (dx != 0.f && totalW > 1.f) {
          const float nextRight =
              std::clamp(rightW - dx, px(280.f), totalW * 0.36f);
          sidebarRatio_ = nextRight / totalW;
        }
      }
      const auto rMin = ImGui::GetItemRectMin();
      const auto rMax = ImGui::GetItemRectMax();
      const float cx = (rMin.x + rMax.x) * 0.5f;
      ImGui::GetWindowDrawList()->AddLine(
          {cx, rMin.y + px(8.f)}, {cx, rMax.y - px(8.f)},
          ImGui::IsItemHovered() || ImGui::IsItemActive()
              ? colU32(95, 224, 240, 220)
              : colU32(55, 86, 105, 130),
          px(2.f));
      ImGui::SameLine(0.f, 0.f);

      ImGui::BeginChild("##Sidebar", {rightW, availH}, ImGuiChildFlags_Borders);
      drawSidebar();
      ImGui::EndChild();
    }

    ImGui::Separator();
    drawStatusBar();
    ImGui::End();
  }

  void drawMenuBar() {
    if (!ImGui::BeginMenuBar()) {
      return;
    }
    if (ImGui::BeginMenu(tr("文件###MenuFile", "File###MenuFile"))) {
      if (ImGui::MenuItem(tr("新建谱面###New", "New Chart###New"))) {
        requestAction(PendingAction::NewChart);
      }
      if (ImGui::MenuItem(tr("打开谱面...###OpenC", "Open Chart...###OpenC"))) {
        requestAction(PendingAction::OpenChart);
      }
      if (ImGui::MenuItem(tr("加载音频...###OpenA", "Open Audio...###OpenA"))) {
        openDialog(DialogRequest::Kind::OpenAudio, false);
      }
      if (ImGui::MenuItem(
              tr("加载封面...###OpenCov", "Open Cover...###OpenCov"))) {
        openDialog(DialogRequest::Kind::OpenCover, false);
      }
      ImGui::Separator();
      if (ImGui::MenuItem(tr("保存###Save", "Save###Save"), "Ctrl+S")) {
        if (chartPath_) {
          saveChartTo(*chartPath_);
        } else {
          openDialog(DialogRequest::Kind::SaveChartAs, true);
        }
      }
      if (ImGui::MenuItem(tr("另存为...###SaveAs", "Save As...###SaveAs"))) {
        openDialog(DialogRequest::Kind::SaveChartAs, true);
      }
      if (ImGui::MenuItem(
              tr("导出单曲 ZIP...###ExpZip", "Export Song ZIP...###ExpZip"))) {
        openDialog(DialogRequest::Kind::ExportSongZip, true);
      }
      ImGui::Separator();
      if (ImGui::MenuItem(tr("退出###Quit", "Quit###Quit"))) {
        requestAction(PendingAction::Quit);
      }
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(tr("编辑###MenuEdit", "Edit###MenuEdit"))) {
      if (ImGui::MenuItem(tr("撤销###Undo", "Undo###Undo"), "Ctrl+Z", false,
                          doc_.canUndo())) {
        doc_.undo();
      }
      if (ImGui::MenuItem(tr("重做###Redo", "Redo###Redo"), "Ctrl+Y", false,
                          doc_.canRedo())) {
        doc_.redo();
      }
      ImGui::Separator();
      if (ImGui::MenuItem(tr("复制###Copy", "Copy###Copy"), "Ctrl+C", false,
                          !selection_.empty())) {
        copySelection();
      }
      if (ImGui::MenuItem(
              tr("粘贴到当前位置###Paste", "Paste at Playhead###Paste"),
              "Ctrl+V", false, !clipboard_.empty())) {
        pasteClipboard();
      }
      if (ImGui::MenuItem(tr("删除选中###Del", "Delete Selected###Del"), "Del",
                          false, !selection_.empty())) {
        deleteSelection();
      }
      ImGui::Separator();
      if (ImGui::MenuItem(
              tr("水平镜像选中###MirSel", "Mirror Selected###MirSel"), nullptr,
              false, !selection_.empty())) {
        mirrorSelection();
      }
      if (ImGui::MenuItem(
              tr("全谱水平镜像###MirAll", "Mirror Full Chart###MirAll"))) {
        doc_.apply(MirrorRangeOp{-1e6, 1e6, true}, "Mirror full chart");
      }
      if (ImGui::MenuItem(tr("全谱量化到当前网格###QAll",
                             "Quantize Chart to Grid###QAll"))) {
        doc_.apply(QuantizeRangeOp{-1e6, 1e6, gridDiv_, {}},
                   std::format("Quantize 1/{}", gridDiv_));
      }
      ImGui::EndMenu();
    }

    if (ImGui::BeginMenu(tr("视图###MenuView", "View###MenuView"))) {
      ImGui::MenuItem(
          tr("编辑网格覆盖###GridOv", "Playfield Beat Grid###GridOv"), nullptr,
          &showEditGrid_);
      ImGui::MenuItem(tr("音符编号###NoteIds", "Note IDs Overlay###NoteIds"),
                      nullptr, &showNoteIds_);
      if (ImGui::MenuItem(tr("双押高亮###ChordHi", "Chord Highlight###ChordHi"),
                          nullptr, &chordHighlight_)) {
        rebuildPlayfield();
      }
      ImGui::MenuItem(tr("小节辅助线###MeasG", "Measure Guides###MeasG"),
                      nullptr, &showMeasureGuides_);
      ImGui::MenuItem(tr("右侧属性栏###SideP", "Right Sidebar###SideP"),
                      nullptr, &showSidebar_);
      ImGui::Separator();
      if (ImGui::MenuItem("语言: 简体中文###LangZh", nullptr,
                          lang_ == Lang::ZhCN)) {
        lang_ = Lang::ZhCN;
        updateWindowTitle();
      }
      if (ImGui::MenuItem("Language: English###LangEn", nullptr,
                          lang_ == Lang::En)) {
        lang_ = Lang::En;
        updateWindowTitle();
      }
      ImGui::EndMenu();
    }
    ImGui::EndMenuBar();
  }

  void drawToolbar() {
    // 1. Playback Controls.
    const bool wasPlaying = playing_;
    if (wasPlaying) {
      ImGui::PushStyleColor(ImGuiCol_Button, {0.15f, 0.48f, 0.34f, 1.f});
    }
    const auto playLbl = std::format(
        "{}###PlayBtn", wasPlaying ? tr("暂停", "Pause") : tr("播放", "Play"));
    if (ImGui::Button(playLbl.c_str(), {px(66.f), 0.f})) {
      setPlaying(!wasPlaying);
    }
    lastPlayBtnRect_ = rectFromImGuiItem();
    if (wasPlaying) {
      ImGui::PopStyleColor();
    }

    ImGui::SameLine();
    const auto stopLbl = std::format("{}###StopBtn", tr("停止", "Stop"));
    if (ImGui::Button(stopLbl.c_str(), {px(54.f), 0.f})) {
      setPlaying(false);
      seekBar(loopEnabled_ ? loopStart_ : 0.0);
    }
    lastStopBtnRect_ = rectFromImGuiItem();

    ImGui::SameLine();
    ImGui::SetNextItemWidth(px(82.f));
    double barInput = playheadBar_;
    if (ImGui::InputDouble("##BarJump", &barInput, 0, 0, "B %.2f",
                           ImGuiInputTextFlags_EnterReturnsTrue)) {
      seekBar(barInput);
    }

    ImGui::SameLine();
    const double sec = doc_.chart().barPerMin > 0.f
                           ? audioSeconds(playheadBar_, doc_.chart())
                           : 0.0;
    ImGui::Text("%s", formatTimecode(sec).c_str());

    ImGui::SameLine();
    ImGui::SetNextItemWidth(px(64.f));
    const auto rateLabel = std::format("{:.2f}x", playbackRate_);
    if (ImGui::BeginCombo("##Rate", rateLabel.c_str())) {
      for (const double r : {0.25, 0.5, 0.75, 1.0, 1.25, 1.5}) {
        const auto lbl = std::format("{:.2f}x", r);
        if (ImGui::Selectable(lbl.c_str(),
                              std::abs(playbackRate_ - r) < 0.01)) {
          setPlaybackRate(r);
        }
      }
      ImGui::EndCombo();
    }

    ImGui::SameLine();
    ImGui::Checkbox("A-B##Loop", &loopEnabled_);
    ImGui::SameLine();
    if (ImGui::Button("A##SetA")) {
      loopStart_ = playheadBar_;
      if (loopEnd_ <= loopStart_) {
        loopEnd_ = loopStart_ + 4.0;
      }
    }
    ImGui::SameLine();
    if (ImGui::Button("B##SetB")) {
      loopEnd_ = std::max(loopStart_ + 0.25, playheadBar_);
    }
    ImGui::SameLine();
    ImGui::Checkbox(tr("节拍器###Metro", "Metro###Metro"), &metronomeEnabled_);

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    // 2. Tools.
    const auto toolBtn = [&](const char *zh, const char *en, const char *id,
                             Tool t) {
      const bool active = (tool_ == t);
      if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, {0.16f, 0.50f, 0.62f, 1.f});
      }
      const auto lbl = std::format("{}###{}", tr(zh, en), id);
      if (ImGui::Button(lbl.c_str())) {
        tool_ = t;
      }
      if (active) {
        ImGui::PopStyleColor();
      }
      ImGui::SameLine();
    };
    toolBtn("选择", "Select", "ToolSel", Tool::Select);
    toolBtn("Tap", "Tap", "ToolTap", Tool::Tap);
    toolBtn("Chain", "Chain", "ToolChain", Tool::Chain);
    toolBtn("Hold", "Hold", "ToolHold", Tool::Hold);
    toolBtn("Bar", "Bar", "ToolBar", Tool::Bar);

    ImGui::TextDisabled("|");
    ImGui::SameLine();

    // 3. Grid / PosSnap / IPC.
    ImGui::SetNextItemWidth(px(72.f));
    const auto gridLabel = std::format("1/{}", gridDiv_);
    if (ImGui::BeginCombo("##GridDiv", gridLabel.c_str())) {
      for (const int div : {4, 6, 8, 12, 16, 24, 32}) {
        const auto lbl = std::format("1/{}", div);
        if (ImGui::Selectable(lbl.c_str(), gridDiv_ == div)) {
          gridDiv_ = div;
        }
      }
      ImGui::EndCombo();
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(px(86.f));
    const auto snapLabel =
        posSnap_ <= 0.f ? std::string(tr("自由吸附", "Free X"))
                        : std::format("{} {:.3g}", tr("格", "X"), posSnap_);
    if (ImGui::BeginCombo("##PosSnap", snapLabel.c_str())) {
      for (const float s : {0.f, 0.05f, 0.1f, 0.125f, 0.25f, 0.5f, 1.f}) {
        const auto lbl = s <= 0.f ? std::string(tr("自由", "Free"))
                                  : std::format("{:.3g}", s);
        if (ImGui::Selectable(lbl.c_str(), std::abs(posSnap_ - s) < 0.001f)) {
          posSnap_ = s;
        }
      }
      ImGui::EndCombo();
    }

    ImGui::SameLine();
    const bool ipcOn = ipc_.running();
    if (ipcOn) {
      ImGui::PushStyleColor(ImGuiCol_Button, {0.13f, 0.46f, 0.28f, 1.f});
    }
    const auto ipcLbl =
        ipcOn ? std::format("IPC :{}###IpcBtn", ipc_.port())
              : std::format("{}###IpcBtn", tr("启动 IPC", "Start IPC"));
    if (ImGui::Button(ipcLbl.c_str())) {
      if (ipcOn) {
        ipc_.stop();
        setStatus(tr("IPC 已停止", "IPC stopped"));
      } else {
        startIpc(ipcPort_ ? ipcPort_ : defaultIpcPort);
      }
    }
    if (ipcOn) {
      ImGui::PopStyleColor();
    }
  }

  void drawPlayfieldStage() {
    const auto &chart = doc_.chart();

    // Compact stage header bar: Active placement side + quick Left/Right region
    // switchers + Scroll speed + Sidebar toggle.
    const auto sidePill = [&](const char *zh, const char *en, const char *id,
                              SideMode mode, std::optional<NoteSide> ensure) {
      const bool active = (sideMode_ == mode);
      if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, {0.18f, 0.48f, 0.56f, 1.f});
      }
      const auto lbl = std::format("{}###{}", tr(zh, en), id);
      if (ImGui::SmallButton(lbl.c_str())) {
        sideMode_ = mode;
        if (ensure) {
          ensureSideEnabled(*ensure);
        }
      }
      if (active) {
        ImGui::PopStyleColor();
      }
      ImGui::SameLine();
    };

    ImGui::TextDisabled("%s", tr("编辑面:", "Side:"));
    ImGui::SameLine();
    sidePill("自动(A)", "Auto(A)", "SideAuto", SideMode::Auto, std::nullopt);
    sidePill("左(Q)", "L(Q)", "SideL", SideMode::Left, NoteSide::Left);
    sidePill("中(W)", "C(W)", "SideC", SideMode::Center, std::nullopt);
    sidePill("右(E)", "R(E)", "SideR", SideMode::Right, NoteSide::Right);

    ImGui::TextDisabled("|");
    ImGui::SameLine();
    const auto formatSideReg = [&](const char *title, NoteSide side,
                                   const char *id) {
      const RegionType declared = chart.declaredRegion(side);
      const RegionType active = chart.regionAt(side, playheadBar_);
      if (declared == RegionType::Auto) {
        return std::format("{}: {}({})###{}", title,
                           regionLabel(RegionType::Auto), regionLabel(active),
                           id);
      }
      return std::format("{}: {}###{}", title, regionLabel(declared), id);
    };
    const auto leftRegLbl =
        formatSideReg(tr("左轨", "Left"), NoteSide::Left, "LeftRegBtn");
    if (ImGui::SmallButton(leftRegLbl.c_str())) {
      cycleSideRegion(true);
    }
    ImGui::SameLine();
    const auto rightRegLbl =
        formatSideReg(tr("右轨", "Right"), NoteSide::Right, "RightRegBtn");
    if (ImGui::SmallButton(rightRegLbl.c_str())) {
      cycleSideRegion(false);
    }

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(px(95.f));
    ImGui::SliderFloat(tr("流速###ScrollHdr", "Speed###ScrollHdr"),
                       &scrollSpeed_, 0.2f, 2.5f, "%.2fx");

    ImGui::SameLine();
    ImGui::TextDisabled("| %s: %d", tr("物量", "Combo"), report_.combo);

    const auto toggleSideLbl = std::format(
        "{}###ToggleSidebar", showSidebar_ ? tr("收起侧栏 >", "Hide >")
                                           : tr("< 展开侧栏", "< Panel"));
    const float toggleW =
        ImGui::CalcTextSize(toggleSideLbl.c_str(), nullptr, true).x + px(16.f);
    if (ImGui::GetContentRegionAvail().x > toggleW + px(12.f)) {
      ImGui::SameLine(ImGui::GetWindowWidth() - toggleW - px(8.f));
      if (ImGui::SmallButton(toggleSideLbl.c_str())) {
        showSidebar_ = !showSidebar_;
      }
    }

    // Compute exact 16:9 letterboxed Playfield viewport in remaining area.
    const ImVec2 stageOrigin = ImGui::GetCursorScreenPos();
    const ImVec2 stageAvail = ImGui::GetContentRegionAvail();
    if (stageAvail.x < px(160.f) || stageAvail.y < px(90.f)) {
      return;
    }

    const PlayfieldViewport vp = PlayfieldViewport::fit16x9(
        stageOrigin.x, stageOrigin.y, stageAvail.x, stageAvail.y);
    lastPlayfieldRect_ = {vp.screen.x0, vp.screen.y0, vp.screen.x1,
                          vp.screen.y1};

    auto *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(
        stageOrigin,
        {stageOrigin.x + stageAvail.x, stageOrigin.y + stageAvail.y},
        colU32(7, 11, 17));

    // Draw the 1:1 Rynamix PlayfieldRenderer texture.
    if (playfieldTarget_.valid() && vp.screen.valid()) {
      auto *tex = device_->nativeTexture(playfieldTarget_.view());
      dl->AddImage(reinterpret_cast<ImTextureID>(tex),
                   {vp.screen.x0, vp.screen.y0}, {vp.screen.x1, vp.screen.y1});
    }
    dl->AddRect({vp.screen.x0, vp.screen.y0}, {vp.screen.x1, vp.screen.y1},
                colU32(62, 108, 132, 175), 0.f, 0, px(1.2f));

    // Single interaction capture button spanning the entire playfield stage.
    ImGui::SetCursorScreenPos({vp.screen.x0, vp.screen.y0});
    ImGui::InvisibleButton(
        "##PlayfieldCanvas", {vp.screen.width(), vp.screen.height()},
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
            ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    const auto &io = ImGui::GetIO();
    const ImVec2 mouseIm = io.MousePos;
    const Point mouseScreen{mouseIm.x, mouseIm.y};
    const Point mouseCanvas = vp.toCanvas(mouseScreen);
    const bool freeSnap = io.KeyAlt;

    const ScrollTiming timing =
        scrollTiming(scrollSpeed_, std::max(1.f, chart.barPerMin), false);
    const double travelBars = timing.travelBars();
    const double visibleEndBar = playheadBar_ + travelBars;

    // Resolve effective placement side for grid & ghost preview.
    NoteSide activeSide = NoteSide::Center;
    switch (sideMode_) {
    case SideMode::Auto:
      activeSide = playfield_geo::inferAutoSide(mouseCanvas, chart);
      break;
    case SideMode::Center:
      activeSide = NoteSide::Center;
      break;
    case SideMode::Left:
      activeSide = NoteSide::Left;
      break;
    case SideMode::Right:
      activeSide = NoteSide::Right;
      break;
    }

    // Handle mouse wheel directly over the playfield!
    if (hovered && io.MouseWheel != 0.f && dragKind_ == DragKind::None) {
      if (io.KeyCtrl) {
        scrollSpeed_ = std::clamp(
            scrollSpeed_ + (io.MouseWheel > 0.f ? 0.1f : -0.1f), 0.2f, 2.5f);
      } else if (io.KeyShift && tool_ != Tool::Select) {
        const float step = posSnap_ > 0.f ? posSnap_ : 0.1f;
        defaultWidth_ = std::clamp(
            defaultWidth_ + (io.MouseWheel > 0.f ? step : -step), 0.05f, 5.f);
      } else {
        // Scroll up advances time forward (notes fall toward judgment line).
        const double step = 1.0 / static_cast<double>(gridDiv_);
        const double next =
            std::round((playheadBar_ + io.MouseWheel * step) / step) * step;
        seekBar(std::max(0.0, next));
      }
    }

    dl->PushClipRect({vp.screen.x0, vp.screen.y0}, {vp.screen.x1, vp.screen.y1},
                     true);

    // 1. Draw interactive 3-side beat & lane grid directly in playfield space.
    if (showEditGrid_) {
      drawPlayfieldGridOverlay(dl, vp, activeSide, timing, visibleEndBar);
    }

    // 2. Compute live drag preview deltas when dragging/resizing notes.
    float dragDeltaBars = 0.f;
    float dragDeltaPos = 0.f;
    if ((dragKind_ == DragKind::MoveNotes ||
         dragKind_ == DragKind::ResizePosStart ||
         dragKind_ == DragKind::ResizePosEnd ||
         dragKind_ == DragKind::ResizeHoldTail) &&
        !dragSnaps_.empty()) {
      const auto curCoord = playfield_geo::canvasToLane(
          dragAnchorSide_, mouseCanvas, playheadBar_, timing);
      dragDeltaBars = curCoord.bar - dragStartCoord_.bar;
      dragDeltaPos = curCoord.pos - dragStartCoord_.pos;
    }

    const auto computePreviewNote = [&](NoteSide side, const Note &n,
                                        Note &out) -> bool {
      out = n;
      if (dragKind_ != DragKind::MoveNotes &&
          dragKind_ != DragKind::ResizePosStart &&
          dragKind_ != DragKind::ResizePosEnd &&
          dragKind_ != DragKind::ResizeHoldTail) {
        return false;
      }
      const float minHoldStep =
          freeSnap ? 0.01f : (1.f / static_cast<float>(gridDiv_));
      const float minW = freeSnap ? 0.01f : 0.05f;
      for (const auto &snap : dragSnaps_) {
        if (snap.key.lane == side && snap.key.id == n.id) {
          if (dragKind_ == DragKind::MoveNotes) {
            out.time = snapBar(snap.original.time + dragDeltaBars, freeSnap);
            out.position = std::clamp(
                snapPos(snap.original.position + dragDeltaPos, freeSnap), 0.f,
                std::max(0.f, 5.f - out.width));
          } else if (dragKind_ == DragKind::ResizePosEnd) {
            const float endPos = snapPos(snap.original.position +
                                             snap.original.width + dragDeltaPos,
                                         freeSnap);
            out.width =
                std::clamp(endPos - snap.original.position, minW,
                           std::max(minW, 5.f - snap.original.position));
          } else if (dragKind_ == DragKind::ResizePosStart) {
            const float endPos = snap.original.position + snap.original.width;
            const float startPos = std::clamp(
                snapPos(snap.original.position + dragDeltaPos, freeSnap), 0.f,
                std::max(0.f, endPos - minW));
            out.position = startPos;
            out.width = std::max(minW, endPos - startPos);
          } else if (dragKind_ == DragKind::ResizeHoldTail) {
            const float minTail =
                snap.parentHeadTime.value_or(0.f) + minHoldStep;
            out.time = std::max(
                minTail, snapBar(snap.original.time + dragDeltaBars, freeSnap));
          }
          return true;
        }
        // Keep paired Sub synced visually when dragging/resizing its Hold head.
        if (snap.key.lane == side && snap.pairedSubId &&
            *snap.pairedSubId == n.id) {
          if (dragKind_ == DragKind::MoveNotes) {
            const float newHead =
                snapBar(snap.original.time + dragDeltaBars, freeSnap);
            const float dur =
                snap.originalSubTime.value_or(snap.original.time + 0.25f) -
                snap.original.time;
            out.time = newHead + dur;
            out.position = std::clamp(
                snapPos(snap.original.position + dragDeltaPos, freeSnap), 0.f,
                std::max(0.f, 5.f - snap.original.width));
          } else if (dragKind_ == DragKind::ResizePosEnd) {
            const float endPos = snapPos(snap.original.position +
                                             snap.original.width + dragDeltaPos,
                                         freeSnap);
            out.width =
                std::clamp(endPos - snap.original.position, minW,
                           std::max(minW, 5.f - snap.original.position));
          } else if (dragKind_ == DragKind::ResizePosStart) {
            const float endPos = snap.original.position + snap.original.width;
            const float startPos = std::clamp(
                snapPos(snap.original.position + dragDeltaPos, freeSnap), 0.f,
                std::max(0.f, endPos - minW));
            out.position = startPos;
            out.width = std::max(minW, endPos - startPos);
          }
          return true;
        }
      }
      return false;
    };

    // 3. Hit-test visible notes across all enabled lanes + draw selection
    // outlines, resize handles, and live drag ghosts.
    struct HitCandidate {
      NoteKey key;
      NoteHitZone zone = NoteHitZone::Move;
      Note note;
      RectF screenRect;
      int priority = 0;
    };
    std::optional<HitCandidate> bestHit;
    const float edgeGrabPx = px(9.f);
    const auto laneEnabled = [&](NoteSide s) {
      return s == NoteSide::Center || chart.laneEverActive(s);
    };

    // Draw live dragged Hold shafts first when dragging.
    if (dragKind_ == DragKind::MoveNotes ||
        dragKind_ == DragKind::ResizePosStart ||
        dragKind_ == DragKind::ResizePosEnd ||
        dragKind_ == DragKind::ResizeHoldTail) {
      for (const auto side : noteSides) {
        if (!laneEnabled(side)) {
          continue;
        }
        const auto notes = notesFor(chart, side);
        for (const auto &n : notes) {
          if (n.type != NoteType::Hold || n.subId == noNote) {
            continue;
          }
          const auto subIt = findNoteById(notes, n.subId);
          if (subIt == notes.end()) {
            continue;
          }
          Note ph, ps;
          const bool hChanged = computePreviewNote(side, n, ph);
          const bool sChanged = computePreviewNote(side, *subIt, ps);
          if (!hChanged && !sChanged) {
            continue;
          }
          const RectF shaftS = vp.toScreen(playfield_geo::holdShaftCanvasRect(
              side, ph.time, ps.time, ph.position, ph.width, playheadBar_,
              timing));
          dl->AddRectFilled({shaftS.x0, shaftS.y0}, {shaftS.x1, shaftS.y1},
                            colU32(84, 240, 178, 90), px(3.f));
          dl->AddRect({shaftS.x0, shaftS.y0}, {shaftS.x1, shaftS.y1},
                      colU32(140, 255, 215, 220), px(3.f), 0, px(1.8f));
        }
      }
    }

    for (const auto side : noteSides) {
      if (!laneEnabled(side)) {
        continue;
      }
      const auto notes = notesFor(chart, side);
      for (const auto &n : notes) {
        if (n.type == NoteType::Bar) {
          continue;
        }
        Note dn;
        const bool isDragged = computePreviewNote(side, n, dn);
        if (dn.time < playheadBar_ - 0.05 || dn.time > visibleEndBar + 0.05) {
          continue;
        }

        const float halfThick = dn.type == NoteType::Sub ? 18.f : 24.f;
        const RectF capC = playfield_geo::noteCapCanvasRect(
            side, dn.time, dn.position, dn.width, playheadBar_, timing,
            halfThick);
        const RectF capS = vp.toScreen(capC);
        const NoteKey key{side, n.id};
        const bool sel = isSelected(key);

        if (isDragged) {
          const ImU32 ghostCol =
              dn.type == NoteType::Tap     ? colU32(78, 228, 246, 155)
              : dn.type == NoteType::Chain ? colU32(255, 214, 98, 155)
                                           : colU32(84, 240, 178, 155);
          dl->AddRectFilled({capS.x0, capS.y0}, {capS.x1, capS.y1}, ghostCol,
                            px(3.f));
        }

        if (sel) {
          dl->AddRect({capS.x0 - px(2.f), capS.y0 - px(2.f)},
                      {capS.x1 + px(2.f), capS.y1 + px(2.f)},
                      colU32(255, 255, 255, 240), px(3.f), 0, px(2.4f));
          // Tactile resize grip bars on width edges (or tail marker on Sub).
          if (dn.type == NoteType::Sub) {
            const float cx = (capS.x0 + capS.x1) * 0.5f;
            const float cy = (capS.y0 + capS.y1) * 0.5f;
            dl->AddCircleFilled({cx, cy}, px(5.f), colU32(110, 255, 200, 245));
            dl->AddCircle({cx, cy}, px(5.f), colU32(12, 24, 30, 255), 0,
                          px(1.5f));
          } else if (side == NoteSide::Center) {
            dl->AddRectFilled({capS.x0 - px(2.f), capS.y0},
                              {capS.x0 + px(4.f), capS.y1},
                              colU32(95, 238, 255, 240));
            dl->AddRectFilled({capS.x1 - px(4.f), capS.y0},
                              {capS.x1 + px(2.f), capS.y1},
                              colU32(95, 238, 255, 240));
          } else {
            dl->AddRectFilled({capS.x0, capS.y0 - px(2.f)},
                              {capS.x1, capS.y0 + px(4.f)},
                              colU32(95, 238, 255, 240));
            dl->AddRectFilled({capS.x0, capS.y1 - px(4.f)},
                              {capS.x1, capS.y1 + px(2.f)},
                              colU32(95, 238, 255, 240));
          }
        } else if (dn.type == NoteType::Sub) {
          // Subtle indicator on Hold tail so users know tails are directly
          // draggable!
          dl->AddRect({capS.x0, capS.y0}, {capS.x1, capS.y1},
                      colU32(130, 245, 205, 115), px(2.f), 0, px(1.2f));
        }

        if (showNoteIds_) {
          const auto txt = std::format("#{}", std::to_underlying(n.id));
          dl->AddText({capS.x0 + px(3.f), capS.y0 - px(16.f)},
                      colU32(236, 248, 255, 225), txt.c_str());
        }

        if (hovered && capS.contains(mouseScreen.x, mouseScreen.y, px(3.f))) {
          const auto zone = playfield_geo::classifyHitZone(
              side, dn.type, capS, mouseScreen, edgeGrabPx);
          const int prio = (sel ? 100 : 0) + (side == activeSide ? 20 : 0) +
                           (dn.type == NoteType::Sub ? 5 : 0);
          if (!bestHit || prio > bestHit->priority) {
            bestHit = HitCandidate{key, zone, dn, capS, prio};
          }
        }
      }
    }

    // Highlight hovered note gently when idle in Select mode.
    if (bestHit && dragKind_ == DragKind::None && tool_ == Tool::Select &&
        !isSelected(bestHit->key)) {
      dl->AddRect(
          {bestHit->screenRect.x0 - px(1.f), bestHit->screenRect.y0 - px(1.f)},
          {bestHit->screenRect.x1 + px(1.f), bestHit->screenRect.y1 + px(1.f)},
          colU32(120, 232, 250, 210), px(3.f), 0, px(1.8f));
    }

    // 4. Placement Ghost Preview (Tap / Chain / Hold / Bar) on activeSide.
    if (hovered && tool_ != Tool::Select && dragKind_ == DragKind::None) {
      const auto raw = playfield_geo::canvasToLane(activeSide, mouseCanvas,
                                                   playheadBar_, timing);
      const float snappedBar = snapBar(raw.bar, freeSnap);
      const float snappedPos =
          std::clamp(snapPos(raw.pos - defaultWidth_ * 0.5f, freeSnap), 0.f,
                     std::max(0.f, 5.f - defaultWidth_));
      if (snappedBar >= playheadBar_ - 0.02 &&
          snappedBar <= visibleEndBar + 0.05) {
        if (tool_ == Tool::Bar) {
          const Point a = playfield_geo::laneToCanvas(
              activeSide, snappedBar, 0.f, playheadBar_, timing);
          const Point b = playfield_geo::laneToCanvas(
              activeSide, snappedBar, 5.f, playheadBar_, timing);
          const Point sa = vp.toScreen(a);
          const Point sb = vp.toScreen(b);
          dl->AddLine({sa.x, sa.y}, {sb.x, sb.y}, colU32(255, 255, 255, 220),
                      px(2.5f));
        } else {
          const RectF gc = playfield_geo::noteCapCanvasRect(
              activeSide, snappedBar, snappedPos, defaultWidth_, playheadBar_,
              timing, 22.f);
          const RectF gs = vp.toScreen(gc);
          const ImU32 fill = tool_ == Tool::Tap     ? colU32(78, 228, 246, 110)
                             : tool_ == Tool::Chain ? colU32(255, 214, 98, 110)
                                                    : colU32(84, 240, 178, 110);
          dl->AddRectFilled({gs.x0, gs.y0}, {gs.x1, gs.y1}, fill, px(3.f));
          dl->AddRect({gs.x0, gs.y0}, {gs.x1, gs.y1},
                      colU32(235, 252, 255, 225), px(3.f), 0, px(1.8f));
        }
      }
    }

    // 5. Active Hold Placement Preview.
    if (dragKind_ == DragKind::PlaceHold) {
      const auto raw = playfield_geo::canvasToLane(placeHoldLane_, mouseCanvas,
                                                   playheadBar_, timing);
      const float minStep =
          freeSnap ? 0.01f : (1.f / static_cast<float>(gridDiv_));
      placeHoldEndBar_ =
          std::max(placeHoldStartBar_ + minStep, snapBar(raw.bar, freeSnap));
      const RectF shaftS = vp.toScreen(playfield_geo::holdShaftCanvasRect(
          placeHoldLane_, placeHoldStartBar_, placeHoldEndBar_, placeHoldPos_,
          defaultWidth_, playheadBar_, timing));
      const RectF headS = vp.toScreen(playfield_geo::noteCapCanvasRect(
          placeHoldLane_, placeHoldStartBar_, placeHoldPos_, defaultWidth_,
          playheadBar_, timing, 20.f));
      const RectF tailS = vp.toScreen(playfield_geo::noteCapCanvasRect(
          placeHoldLane_, placeHoldEndBar_, placeHoldPos_, defaultWidth_,
          playheadBar_, timing, 16.f));
      dl->AddRectFilled({shaftS.x0, shaftS.y0}, {shaftS.x1, shaftS.y1},
                        colU32(84, 240, 178, 110), px(3.f));
      dl->AddRect({shaftS.x0, shaftS.y0}, {shaftS.x1, shaftS.y1},
                  colU32(220, 255, 240, 230), px(3.f), 0, px(1.8f));
      dl->AddRectFilled({headS.x0, headS.y0}, {headS.x1, headS.y1},
                        colU32(84, 240, 178, 200), px(3.f));
      dl->AddRectFilled({tailS.x0, tailS.y0}, {tailS.x1, tailS.y1},
                        colU32(150, 255, 220, 210), px(3.f));
      ImGui::SetTooltip("Hold [%s]: B%.3f -> B%.3f (%.3f) | P%.2f W%.2f",
                        sideLabel(placeHoldLane_), placeHoldStartBar_,
                        placeHoldEndBar_, placeHoldEndBar_ - placeHoldStartBar_,
                        placeHoldPos_, defaultWidth_);
    }

    // 6. Marquee Box Selection Overlay.
    if (dragKind_ == DragKind::MarqueeSelect) {
      const float x0 = std::min(marqueeStart_.x, mouseScreen.x);
      const float y0 = std::min(marqueeStart_.y, mouseScreen.y);
      const float x1 = std::max(marqueeStart_.x, mouseScreen.x);
      const float y1 = std::max(marqueeStart_.y, mouseScreen.y);
      dl->AddRectFilled({x0, y0}, {x1, y1}, colU32(80, 210, 245, 45));
      dl->AddRect({x0, y0}, {x1, y1}, colU32(140, 238, 255, 215), 0.f, 0,
                  px(1.5f));
    }

    // 7. Tactile mouse cursor feedback.
    const auto cursorForZone = [&](NoteSide side, NoteHitZone zone) {
      if (zone == NoteHitZone::ResizePosStart ||
          zone == NoteHitZone::ResizePosEnd) {
        return side == NoteSide::Center ? ImGuiMouseCursor_ResizeEW
                                        : ImGuiMouseCursor_ResizeNS;
      }
      if (zone == NoteHitZone::ResizeHoldTail) {
        return side == NoteSide::Center ? ImGuiMouseCursor_ResizeNS
                                        : ImGuiMouseCursor_ResizeEW;
      }
      return ImGuiMouseCursor_ResizeAll;
    };
    if (dragKind_ == DragKind::MoveNotes) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    } else if (dragKind_ == DragKind::ResizePosStart ||
               dragKind_ == DragKind::ResizePosEnd) {
      ImGui::SetMouseCursor(
          cursorForZone(dragAnchorSide_, NoteHitZone::ResizePosEnd));
    } else if (dragKind_ == DragKind::ResizeHoldTail) {
      ImGui::SetMouseCursor(
          cursorForZone(dragAnchorSide_, NoteHitZone::ResizeHoldTail));
    } else if (dragKind_ == DragKind::ScrubPlayfield) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    } else if (hovered && bestHit && tool_ == Tool::Select) {
      ImGui::SetMouseCursor(cursorForZone(bestHit->key.lane, bestHit->zone));
    }

    // 8. Mouse Press Dispatch (strict single-owner state machine!).
    if (hovered && dragKind_ == DragKind::None) {
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
        dragKind_ = DragKind::ScrubPlayfield;
        scrubStartY_ = mouseScreen.y;
        scrubStartBar_ = playheadBar_;
      } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        contextClickSide_ = activeSide;
        const auto c = playfield_geo::canvasToLane(activeSide, mouseCanvas,
                                                   playheadBar_, timing);
        contextClickBar_ = snapBar(c.bar, freeSnap);
        if (bestHit) {
          if (!isSelected(bestHit->key)) {
            selection_ = {bestHit->key};
          }
          contextHitNote_ = bestHit->key;
        } else {
          contextHitNote_.reset();
        }
        ImGui::OpenPopup("##PlayfieldContext");
      } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (tool_ == Tool::Select) {
          if (bestHit) {
            if (io.KeyShift) {
              if (isSelected(bestHit->key)) {
                std::erase(selection_, bestHit->key);
              } else {
                selection_.push_back(bestHit->key);
              }
            } else if (!isSelected(bestHit->key)) {
              selection_ = {bestHit->key};
            }
            if (isSelected(bestHit->key)) {
              beginNoteDrag(*bestHit, mouseCanvas, timing);
            }
          } else {
            if (!io.KeyShift) {
              selection_.clear();
            }
            dragKind_ = DragKind::MarqueeSelect;
            marqueeStart_ = mouseScreen;
          }
        } else {
          // Placement tools: ensure target side is enabled before placing.
          ensureSideEnabled(activeSide);
          const auto raw = playfield_geo::canvasToLane(activeSide, mouseCanvas,
                                                       playheadBar_, timing);
          const float bar = snapBar(raw.bar, freeSnap);
          const float pos =
              std::clamp(snapPos(raw.pos - defaultWidth_ * 0.5f, freeSnap), 0.f,
                         std::max(0.f, 5.f - defaultWidth_));
          const bool strictMixer =
              activeSide != NoteSide::Center &&
              chart.declaredRegion(activeSide) == RegionType::Mixer;
          if (tool_ == Tool::Hold && !strictMixer) {
            dragKind_ = DragKind::PlaceHold;
            placeHoldLane_ = activeSide;
            placeHoldStartBar_ = bar;
            placeHoldEndBar_ = bar + 1.f / static_cast<float>(gridDiv_);
            placeHoldPos_ = pos;
          } else {
            NoteType nt = tool_ == Tool::Tap     ? NoteType::Tap
                          : tool_ == Tool::Chain ? NoteType::Chain
                          : tool_ == Tool::Hold  ? NoteType::Chain
                                                 : NoteType::Bar;
            if (strictMixer && nt != NoteType::Bar && nt != NoteType::Chain) {
              nt = NoteType::Chain;
              setStatus(tr("Mixer 轨道仅支持 Chain，已自动放置 Chain",
                           "Mixer lanes only accept Chain notes"));
            }
            const auto res = doc_.apply(
                AddNoteOp{activeSide, nt, bar, nt == NoteType::Bar ? 0.f : pos,
                          nt == NoteType::Bar ? 0.f : defaultWidth_},
                std::format("Add {}", noteTypeName(nt)));
            if (res.ok && !res.created.empty()) {
              selection_ = {res.created.front()};
            }
          }
        }
      }
    }

    // 9. Active Drag Continuation & Commit on Mouse Release.
    if (dragKind_ == DragKind::ScrubPlayfield) {
      const double deltaBars =
          static_cast<double>(scrubStartY_ - mouseScreen.y) /
          std::max(1.0, static_cast<double>(vp.screen.height())) * travelBars *
          1.2;
      seekBar(std::max(0.0, scrubStartBar_ + deltaBars));
      if (ImGui::IsMouseReleased(ImGuiMouseButton_Middle)) {
        dragKind_ = DragKind::None;
      }
    } else if (dragKind_ == DragKind::MarqueeSelect &&
               ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
      const RectF box{std::min(marqueeStart_.x, mouseScreen.x),
                      std::min(marqueeStart_.y, mouseScreen.y),
                      std::max(marqueeStart_.x, mouseScreen.x),
                      std::max(marqueeStart_.y, mouseScreen.y)};
      for (const auto side : noteSides) {
        if (!laneEnabled(side)) {
          continue;
        }
        for (const auto &n : notesFor(chart, side)) {
          if (n.type == NoteType::Bar || n.time < playheadBar_ - 0.05 ||
              n.time > visibleEndBar + 0.05) {
            continue;
          }
          const RectF capS = vp.toScreen(playfield_geo::noteCapCanvasRect(
              side, n.time, n.position, n.width, playheadBar_, timing, 20.f));
          if (capS.intersects(box)) {
            const NoteKey k{side, n.id};
            if (!isSelected(k)) {
              selection_.push_back(k);
            }
          }
        }
      }
      dragKind_ = DragKind::None;
    } else if (dragKind_ == DragKind::PlaceHold &&
               ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
      const auto res =
          doc_.apply(AddHoldOp{placeHoldLane_, placeHoldStartBar_,
                               placeHoldEndBar_, placeHoldPos_, defaultWidth_},
                     "Add Hold");
      if (res.ok && !res.created.empty()) {
        selection_ = {res.created.front()};
      }
      dragKind_ = DragKind::None;
    } else if ((dragKind_ == DragKind::MoveNotes ||
                dragKind_ == DragKind::ResizePosStart ||
                dragKind_ == DragKind::ResizePosEnd ||
                dragKind_ == DragKind::ResizeHoldTail) &&
               !dragSnaps_.empty()) {
      Note pn;
      computePreviewNote(dragSnaps_.front().key.lane,
                         dragSnaps_.front().original, pn);
      ImGui::SetTooltip("[%s] B%.3f | P%.2f | W%.2f",
                        sideLabel(dragSnaps_.front().key.lane), pn.time,
                        pn.position, pn.width);
      if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        commitNoteDrag(computePreviewNote);
        dragKind_ = DragKind::None;
        dragSnaps_.clear();
      }
    }

    // 10. Crisp translucent HUD overlay in top-left corner of playfield.
    {
      const auto hoverCoord = playfield_geo::canvasToLane(
          activeSide, mouseCanvas, playheadBar_, timing);
      const auto hud =
          hovered ? std::format("{} | B{:.3f} P{:.2f} | 1/{} | W{:.2f}",
                                sideLabel(activeSide),
                                snapBar(hoverCoord.bar, freeSnap),
                                snapPos(hoverCoord.pos, freeSnap), gridDiv_,
                                defaultWidth_)
                  : std::format("{} | B{:.2f} | 1/{} | W{:.2f}",
                                sideLabel(activeSide), playheadBar_, gridDiv_,
                                defaultWidth_);
      const ImVec2 ts = ImGui::CalcTextSize(hud.c_str());
      const ImVec2 p0{vp.screen.x0 + px(10.f), vp.screen.y0 + px(8.f)};
      dl->AddRectFilled(p0, {p0.x + ts.x + px(14.f), p0.y + ts.y + px(8.f)},
                        colU32(8, 16, 26, 185), px(4.f));
      dl->AddRect(p0, {p0.x + ts.x + px(14.f), p0.y + ts.y + px(8.f)},
                  colU32(80, 180, 210, 140), px(4.f));
      dl->AddText({p0.x + px(7.f), p0.y + px(4.f)}, colU32(215, 242, 252, 240),
                  hud.c_str());
    }

    dl->PopClipRect();

    // Right-click Context Menu.
    drawPlayfieldContextMenu();
  }

  void drawPlayfieldGridOverlay(ImDrawList *dl, const PlayfieldViewport &vp,
                                NoteSide activeSide, ScrollTiming timing,
                                double visibleEndBar) const {
    const auto &chart = doc_.chart();
    (void)chart;

    // 1. Position guide lines (0..5) along activeSide's travel corridor.
    const ImU32 posLineCol =
        activeSide == NoteSide::Center ? colU32(95, 210, 238, 65)
        : activeSide == NoteSide::Left ? colU32(178, 138, 245, 70)
                                       : colU32(98, 224, 178, 70);
    for (int p = 0; p <= 5; ++p) {
      const Point a = playfield_geo::laneToCanvas(activeSide, playheadBar_,
                                                  static_cast<float>(p),
                                                  playheadBar_, timing);
      const Point b = playfield_geo::laneToCanvas(activeSide, visibleEndBar,
                                                  static_cast<float>(p),
                                                  playheadBar_, timing);
      const Point sa = vp.toScreen(a);
      const Point sb = vp.toScreen(b);
      dl->AddLine({sa.x, sa.y}, {sb.x, sb.y}, posLineCol,
                  (p == 0 || p == 5) ? px(1.5f) : 1.f);
      const auto lbl = std::to_string(p);
      if (activeSide == NoteSide::Center) {
        dl->AddText({sa.x - px(4.f), sa.y + px(8.f)},
                    colU32(165, 225, 242, 200), lbl.c_str());
      } else if (activeSide == NoteSide::Left) {
        dl->AddText({sa.x - px(18.f), sa.y - px(7.f)},
                    colU32(205, 175, 250, 210), lbl.c_str());
      } else {
        dl->AddText({sa.x + px(8.f), sa.y - px(7.f)},
                    colU32(145, 238, 202, 210), lbl.c_str());
      }
    }

    // 2. Beat & subdivision lines across [playheadBar_, visibleEndBar].
    const int firstStep =
        static_cast<int>(std::ceil(playheadBar_ * gridDiv_ - 1e-4));
    const int lastStep = static_cast<int>(std::floor(visibleEndBar * gridDiv_));
    const int maxLines = 160;
    const int stepStride = (lastStep - firstStep) > maxLines
                               ? std::max(1, (lastStep - firstStep) / maxLines)
                               : 1;
    for (int step = firstStep; step <= lastStep; step += stepStride) {
      const double bar = static_cast<double>(step) / gridDiv_;
      const bool isBar = (step % gridDiv_ == 0);
      const bool isBeat =
          !isBar && (gridDiv_ % 4 == 0) && (step % (gridDiv_ / 4) == 0);
      const ImU32 lineCol = isBar    ? colU32(180, 236, 250, 175)
                            : isBeat ? colU32(110, 176, 200, 105)
                                     : colU32(72, 118, 142, 52);
      const Point a = playfield_geo::laneToCanvas(activeSide, bar, 0.f,
                                                  playheadBar_, timing);
      const Point b = playfield_geo::laneToCanvas(activeSide, bar, 5.f,
                                                  playheadBar_, timing);
      const Point sa = vp.toScreen(a);
      const Point sb = vp.toScreen(b);
      dl->AddLine({sa.x, sa.y}, {sb.x, sb.y}, lineCol, isBar ? px(1.6f) : 1.f);
      if (isBar) {
        const auto barTxt = std::format("B{}", step / gridDiv_);
        if (activeSide == NoteSide::Center) {
          dl->AddText({sa.x + px(4.f), sa.y - px(16.f)},
                      colU32(205, 240, 252, 220), barTxt.c_str());
        } else {
          dl->AddText({sb.x - px(10.f), sb.y - px(18.f)},
                      colU32(205, 240, 252, 220), barTxt.c_str());
        }
      }
    }
  }

  template <typename HitT>
  void beginNoteDrag(const HitT &hit, Point mouseCanvas, ScrollTiming timing) {
    dragAnchorSide_ = hit.key.lane;
    dragStartCoord_ = playfield_geo::canvasToLane(dragAnchorSide_, mouseCanvas,
                                                  playheadBar_, timing);
    dragSnaps_.clear();

    const auto addSnap = [&](NoteKey key) {
      const auto found = doc_.find(key);
      if (!found) {
        return;
      }
      DragNoteSnap snap{key, found->note, std::nullopt, std::nullopt,
                        std::nullopt};
      if (found->note.type == NoteType::Hold && found->note.subId != noNote) {
        snap.pairedSubId = found->note.subId;
        if (const auto sub = doc_.find({key.lane, found->note.subId})) {
          snap.originalSubTime = sub->note.time;
        }
      } else if (found->note.type == NoteType::Sub) {
        if (const auto headId = findParentHoldId(key.lane, found->note.id)) {
          if (const auto head = doc_.find({key.lane, *headId})) {
            snap.parentHeadTime = head->note.time;
          }
        }
      }
      dragSnaps_.push_back(snap);
    };

    switch (hit.zone) {
    case NoteHitZone::Move: {
      dragKind_ = DragKind::MoveNotes;
      // Deduplicate: if both Hold head and its Sub tail are selected, only snap
      // the Hold head (its pairedSubId moves the Sub cleanly in lockstep).
      for (const auto &k : selection_) {
        if (const auto found = doc_.find(k)) {
          if (found->note.type == NoteType::Sub) {
            if (const auto headId = findParentHoldId(k.lane, k.id)) {
              if (isSelected({k.lane, *headId})) {
                continue;
              }
            }
            // Dragging a lone selected Sub adjusts the Hold tail cleanly!
            continue;
          }
        }
        addSnap(k);
      }
      if (dragSnaps_.empty()) {
        // Only Sub(s) were selected: fall back to resizing the clicked Sub.
        dragKind_ = DragKind::ResizeHoldTail;
        addSnap(hit.key);
      }
      break;
    }
    case NoteHitZone::ResizePosStart:
      dragKind_ = DragKind::ResizePosStart;
      addSnap(hit.key);
      break;
    case NoteHitZone::ResizePosEnd:
      dragKind_ = DragKind::ResizePosEnd;
      addSnap(hit.key);
      break;
    case NoteHitZone::ResizeHoldTail:
      dragKind_ = DragKind::ResizeHoldTail;
      addSnap(hit.key);
      break;
    }
  }

  template <typename PreviewFn>
  void commitNoteDrag(PreviewFn &&computePreview) {
    std::vector<EditOp> ops;
    for (const auto &snap : dragSnaps_) {
      Note dst;
      computePreview(snap.key.lane, snap.original, dst);
      const bool changed =
          std::abs(dst.time - snap.original.time) > 1e-4f ||
          std::abs(dst.position - snap.original.position) > 1e-4f ||
          std::abs(dst.width - snap.original.width) > 1e-4f;
      if (!changed) {
        continue;
      }
      if (dragKind_ == DragKind::MoveNotes && snap.pairedSubId &&
          snap.originalSubTime) {
        const float deltaT = dst.time - snap.original.time;
        UpdateNoteOp subUpd;
        subUpd.id = *snap.pairedSubId;
        subUpd.lane = snap.key.lane;
        subUpd.time = *snap.originalSubTime + deltaT;

        UpdateNoteOp headUpd;
        headUpd.id = snap.key.id;
        headUpd.lane = snap.key.lane;
        headUpd.time = dst.time;
        headUpd.position = dst.position;
        headUpd.width = dst.width;

        if (deltaT >= 0.f) {
          ops.push_back(subUpd);
          ops.push_back(headUpd);
        } else {
          ops.push_back(headUpd);
          ops.push_back(subUpd);
        }
      } else {
        UpdateNoteOp upd;
        upd.id = snap.key.id;
        upd.lane = snap.key.lane;
        upd.time = dst.time;
        upd.position = dst.position;
        upd.width = dst.width;
        ops.push_back(upd);
      }
    }
    if (!ops.empty()) {
      const char *lbl = dragKind_ == DragKind::MoveNotes ? "Move note(s)"
                        : dragKind_ == DragKind::ResizeHoldTail
                            ? "Adjust Hold tail"
                            : "Resize note width";
      doc_.apply(ops, lbl);
    }
  }

  void drawPlayfieldContextMenu() {
    if (!ImGui::BeginPopup("##PlayfieldContext")) {
      return;
    }
    if (contextHitNote_ && !selection_.empty()) {
      if (ImGui::MenuItem(tr("复制 (Ctrl+C)", "Copy (Ctrl+C)"))) {
        copySelection();
      }
      if (ImGui::MenuItem(tr("向后复制 1 格 (Ctrl+D)", "Duplicate +1 Grid"))) {
        duplicateSelection(1.f / static_cast<float>(gridDiv_));
      }
      if (ImGui::MenuItem(tr("水平镜像选中", "Mirror Selection"))) {
        mirrorSelection();
      }
      if (selection_.size() == 1) {
        if (const auto found = doc_.find(selection_.front())) {
          if (found->note.type == NoteType::Tap ||
              found->note.type == NoteType::Chain) {
            const NoteType nextT = found->note.type == NoteType::Tap
                                       ? NoteType::Chain
                                       : NoteType::Tap;
            const auto lbl = std::format("{} {}", tr("切换为", "Convert to"),
                                         noteTypeName(nextT));
            if (ImGui::MenuItem(lbl.c_str())) {
              UpdateNoteOp upd;
              upd.id = found->note.id;
              upd.lane = found->lane;
              upd.type = nextT;
              doc_.apply(upd, "Convert note type");
            }
          }
          if (ImGui::BeginMenu(tr("移动到轨", "Move to Lane"))) {
            for (const auto dst : noteSides) {
              if (ImGui::MenuItem(sideLabel(dst), nullptr,
                                  dst == found->lane)) {
                if (dst != found->lane) {
                  ensureSideEnabled(dst);
                  UpdateNoteOp upd;
                  upd.id = found->note.id;
                  upd.lane = found->lane;
                  upd.targetLane = dst;
                  if (doc_.apply(upd, "Move note lane").ok) {
                    selection_ = {{dst, found->note.id}};
                  }
                }
              }
            }
            ImGui::EndMenu();
          }
        }
      }
      ImGui::Separator();
      if (ImGui::MenuItem(tr("删除选中 (Del)", "Delete Selected (Del)"))) {
        deleteSelection();
      }
    } else {
      if (ImGui::MenuItem(tr("在此处粘贴", "Paste Here"), "Ctrl+V", false,
                          !clipboard_.empty())) {
        pasteClipboard(contextClickBar_);
      }
      if (ImGui::MenuItem(tr("设此处为循环起点 A", "Set Loop Start A"))) {
        loopStart_ = contextClickBar_;
        if (loopEnd_ <= loopStart_) {
          loopEnd_ = loopStart_ + 4.0;
        }
        loopEnabled_ = true;
      }
      if (ImGui::MenuItem(tr("设此处为循环终点 B", "Set Loop End B"))) {
        loopEnd_ =
            std::max(loopStart_ + 0.25, static_cast<double>(contextClickBar_));
        loopEnabled_ = true;
      }
      ImGui::Separator();
      if (ImGui::MenuItem(tr("清空选择", "Clear Selection"), "Esc", false,
                          !selection_.empty())) {
        selection_.clear();
      }
      if (ImGui::MenuItem(tr("重置流速 1.00x", "Reset Speed 1.00x"))) {
        scrollSpeed_ = 1.0f;
      }
    }
    ImGui::EndPopup();
  }

  void drawWaveformDock() {
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (avail.x < px(120.f) || avail.y < px(48.f)) {
      return;
    }

    const float gap = px(6.f);
    const float overviewH = px(22.f);
    const float waveH = std::max(px(36.f), avail.y - overviewH - gap);

    const RectF waveRect{origin.x, origin.y, origin.x + avail.x,
                         origin.y + waveH};
    const RectF overRect{origin.x, waveRect.y1 + gap, origin.x + avail.x,
                         waveRect.y1 + gap + overviewH};
    lastWaveformRect_ = {waveRect.x0, waveRect.y0, waveRect.x1, waveRect.y1};
    lastOverviewRect_ = {overRect.x0, overRect.y0, overRect.x1, overRect.y1};

    const auto &chart = doc_.chart();
    const double totalBars = songTotalBars();
    const double halfSpan = waveWindowBars_ * 0.5;
    const double winStart = playheadBar_ - halfSpan;
    const double winEnd = playheadBar_ + halfSpan;

    auto *dl = ImGui::GetWindowDrawList();
    const auto &io = ImGui::GetIO();
    const ImVec2 mouse = io.MousePos;

    // 1. Zoomed Local Waveform + Measure Grid + L/C/R Note Ticks.
    ImGui::SetCursorScreenPos({waveRect.x0, waveRect.y0});
    ImGui::InvisibleButton("##WaveCanvas",
                           {waveRect.width(), waveRect.height()},
                           ImGuiButtonFlags_MouseButtonLeft);
    const bool waveHovered = ImGui::IsItemHovered();
    if (waveHovered && io.MouseWheel != 0.f) {
      if (io.KeyCtrl) {
        waveWindowBars_ = std::clamp(
            waveWindowBars_ * (io.MouseWheel > 0.f ? 0.85 : 1.18), 2.0, 32.0);
      } else {
        const double step = 1.0 / static_cast<double>(gridDiv_);
        seekBar(std::max(0.0, playheadBar_ + io.MouseWheel * step));
      }
    }
    if (waveHovered && dragKind_ == DragKind::None &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      dragKind_ = DragKind::ScrubWaveform;
      waveScrubStartX_ = mouse.x;
      waveScrubStartBar_ = playheadBar_;
    }
    if (dragKind_ == DragKind::ScrubWaveform) {
      // Dragging left moves playhead forward (like grabbing a tape strip),
      // clicking jumps directly if mouse didn't move far.
      const float dx = mouse.x - waveScrubStartX_;
      if (std::abs(dx) > px(3.f)) {
        const double deltaBars =
            -static_cast<double>(dx) /
            std::max(1.0, static_cast<double>(waveRect.width())) *
            waveWindowBars_;
        seekBar(std::max(0.0, waveScrubStartBar_ + deltaBars));
      }
      if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        if (std::abs(dx) <= px(3.f)) {
          const double frac = std::clamp(
              static_cast<double>(mouse.x - waveRect.x0) /
                  std::max(1.0, static_cast<double>(waveRect.width())),
              0.0, 1.0);
          seekBar(std::max(0.0, winStart + frac * waveWindowBars_));
        }
        dragKind_ = DragKind::None;
      }
    }

    dl->PushClipRect({waveRect.x0, waveRect.y0}, {waveRect.x1, waveRect.y1},
                     true);
    dl->AddRectFilled({waveRect.x0, waveRect.y0}, {waveRect.x1, waveRect.y1},
                      colU32(9, 14, 22));

    const auto xForWinBar = [&](double bar) {
      return waveRect.x0 +
             static_cast<float>((bar - winStart) / waveWindowBars_) *
                 waveRect.width();
    };

    // A-B loop tint in waveform.
    if (loopEnabled_ && loopEnd_ > loopStart_) {
      const float xa =
          std::clamp(xForWinBar(loopStart_), waveRect.x0, waveRect.x1);
      const float xb =
          std::clamp(xForWinBar(loopEnd_), waveRect.x0, waveRect.x1);
      if (xb > xa) {
        dl->AddRectFilled({xa, waveRect.y0}, {xb, waveRect.y1},
                          colU32(72, 225, 170, 34));
      }
    }

    // Audio waveform peaks.
    const float midY = (waveRect.y0 + waveRect.y1) * 0.5f;
    if (!waveform_.empty() && chart.barPerMin > 0.f) {
      const float stepX = std::max(1.5f, px(1.5f));
      const float maxAmpH = waveRect.height() * 0.42f;
      for (float x = waveRect.x0; x < waveRect.x1; x += stepX) {
        const double bar =
            winStart +
            static_cast<double>(x - waveRect.x0) /
                std::max(1.0, static_cast<double>(waveRect.width())) *
                waveWindowBars_;
        const auto pk = waveform_.peakAtSeconds(audioSeconds(bar, chart));
        const float amp =
            std::clamp(std::max(std::abs(pk.min), std::abs(pk.max)), 0.f, 1.f);
        if (amp > 0.004f) {
          const float h = amp * maxAmpH;
          dl->AddLine({x, midY - h}, {x, midY + h}, colU32(66, 188, 214, 175),
                      stepX);
        }
      }
    } else {
      const char *hint =
          tr("未加载音频（文件 -> 加载音频 以显示波形）",
             "No audio loaded (File -> Open Audio for waveform)");
      const ImVec2 ts = ImGui::CalcTextSize(hint);
      dl->AddText(
          {waveRect.x0 + (waveRect.width() - ts.x) * 0.5f, midY - ts.y * 0.5f},
          colU32(110, 140, 162, 160), hint);
    }

    // Measure & beat vertical lines.
    const int b0 = static_cast<int>(std::floor(winStart * 4.0));
    const int b1 = static_cast<int>(std::ceil(winEnd * 4.0));
    for (int q = b0; q <= b1; ++q) {
      const double bar = q * 0.25;
      const float x = xForWinBar(bar);
      if (x < waveRect.x0 || x > waveRect.x1) {
        continue;
      }
      const bool isBar = (q % 4 == 0);
      dl->AddLine({x, waveRect.y0}, {x, waveRect.y1},
                  isBar ? colU32(150, 218, 238, 155) : colU32(75, 112, 134, 65),
                  isBar ? px(1.3f) : 1.f);
      if (isBar) {
        const auto lbl = std::format("B{}", q / 4);
        dl->AddText({x + px(3.f), waveRect.y0 + px(2.f)},
                    colU32(180, 216, 232, 210), lbl.c_str());
      }
    }

    // L / C / R note marker ticks along waveform strip.
    for (const auto side : noteSides) {
      const float rowY = side == NoteSide::Left     ? waveRect.y0 + px(18.f)
                         : side == NoteSide::Center ? midY
                                                    : waveRect.y1 - px(10.f);
      const ImU32 mc = side == NoteSide::Center ? colU32(78, 228, 246, 225)
                       : side == NoteSide::Left ? colU32(182, 142, 250, 225)
                                                : colU32(94, 234, 178, 225);
      for (const auto &n : notesFor(chart, side)) {
        if (n.type == NoteType::Bar || n.time < winStart || n.time > winEnd) {
          continue;
        }
        const float x = xForWinBar(n.time);
        dl->AddRectFilled({x - px(1.5f), rowY - px(4.f)},
                          {x + px(1.5f), rowY + px(4.f)}, mc);
      }
    }

    // Automatic note-driven side mode switch markers on waveform strip.
    for (const auto side : {NoteSide::Left, NoteSide::Right}) {
      for (const auto &sw : chart.sideSwitches(side)) {
        if (sw.switchBar < winStart || sw.switchBar > winEnd) {
          continue;
        }
        const float x = xForWinBar(sw.switchBar);
        const ImU32 col = sw.toRegion == RegionType::Mixer
                              ? colU32(92, 236, 178)
                              : colU32(184, 146, 252);
        dl->AddLine({x, waveRect.y0}, {x, waveRect.y1}, col, px(1.8f));
        const char sideCh = side == NoteSide::Left ? 'L' : 'R';
        const char regCh = sw.toRegion == RegionType::Mixer ? 'M' : 'P';
        const auto badge = std::format("{}:{}", sideCh, regCh);
        const float by = side == NoteSide::Left ? waveRect.y0 + px(14.f)
                                                : waveRect.y1 - px(16.f);
        dl->AddText({x + px(3.f), by}, col, badge.c_str());
      }
    }

    // Shade regions outside [0, totalBars] when audio duration bounds the
    // timeline.
    if (hasSongBounds()) {
      const float xStart = xForWinBar(0.0);
      if (xStart > waveRect.x0) {
        dl->AddRectFilled({waveRect.x0, waveRect.y0},
                          {std::min(xStart, waveRect.x1), waveRect.y1},
                          colU32(4, 6, 10, 170));
      }
      const float xEnd = xForWinBar(totalBars);
      if (xEnd < waveRect.x1) {
        dl->AddRectFilled({std::max(xEnd, waveRect.x0), waveRect.y0},
                          {waveRect.x1, waveRect.y1}, colU32(4, 6, 10, 170));
        if (xEnd >= waveRect.x0) {
          dl->AddLine({xEnd, waveRect.y0}, {xEnd, waveRect.y1},
                      colU32(255, 168, 92, 220), px(1.8f));
        }
      }
    }

    // Center playhead needle.
    const float phX = xForWinBar(playheadBar_);
    dl->AddLine({phX, waveRect.y0}, {phX, waveRect.y1},
                colU32(255, 92, 124, 245), px(2.2f));
    dl->AddRect({waveRect.x0, waveRect.y0}, {waveRect.x1, waveRect.y1},
                colU32(58, 92, 114, 180));
    dl->PopClipRect();

    // 2. Full-Song Overview Scrub Bar.
    ImGui::SetCursorScreenPos({overRect.x0, overRect.y0});
    ImGui::InvisibleButton("##OverviewBar",
                           {overRect.width(), overRect.height()},
                           ImGuiButtonFlags_MouseButtonLeft);
    const bool overHovered = ImGui::IsItemHovered();
    if (overHovered && dragKind_ == DragKind::None &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      dragKind_ = DragKind::ScrubOverview;
    }
    if (dragKind_ == DragKind::ScrubOverview) {
      const double frac =
          std::clamp(static_cast<double>(mouse.x - overRect.x0) /
                         std::max(1.0, static_cast<double>(overRect.width())),
                     0.0, 1.0);
      seekBar(frac * totalBars);
      if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        dragKind_ = DragKind::None;
      }
    }

    dl->PushClipRect({overRect.x0, overRect.y0}, {overRect.x1, overRect.y1},
                     true);
    dl->AddRectFilled({overRect.x0, overRect.y0}, {overRect.x1, overRect.y1},
                      colU32(10, 15, 24));
    const auto xForTotalBar = [&](double bar) {
      return overRect.x0 +
             static_cast<float>(std::clamp(bar / totalBars, 0.0, 1.0)) *
                 overRect.width();
    };
    if (loopEnabled_ && loopEnd_ > loopStart_) {
      dl->AddRectFilled({xForTotalBar(loopStart_), overRect.y0},
                        {xForTotalBar(loopEnd_), overRect.y1},
                        colU32(72, 225, 170, 50));
    }
    for (const auto side : noteSides) {
      const float ry = side == NoteSide::Left ? overRect.y0 + px(4.f)
                       : side == NoteSide::Center
                           ? (overRect.y0 + overRect.y1) * 0.5f
                           : overRect.y1 - px(4.f);
      const ImU32 mc = side == NoteSide::Center ? colU32(78, 228, 246, 175)
                       : side == NoteSide::Left ? colU32(176, 138, 245, 175)
                                                : colU32(92, 228, 172, 175);
      for (const auto &n : notesFor(chart, side)) {
        if (n.type == NoteType::Bar) {
          continue;
        }
        const float x = xForTotalBar(n.time);
        dl->AddRectFilled({x, ry - px(2.f)}, {x + px(1.5f), ry + px(2.f)}, mc);
      }
    }
    const float w0 = xForTotalBar(std::max(0.0, winStart));
    const float w1 = xForTotalBar(std::min(totalBars, winEnd));
    dl->AddRectFilled({w0, overRect.y0}, {w1, overRect.y1},
                      colU32(130, 232, 250, 48));
    dl->AddRect({w0, overRect.y0}, {w1, overRect.y1},
                colU32(140, 235, 250, 195));
    const float ox = xForTotalBar(playheadBar_);
    dl->AddLine({ox, overRect.y0}, {ox, overRect.y1}, colU32(255, 96, 128, 245),
                px(2.f));
    dl->AddRect({overRect.x0, overRect.y0}, {overRect.x1, overRect.y1},
                colU32(58, 92, 114, 180));
    dl->PopClipRect();
  }

  void drawSidebar() {
    if (!ImGui::BeginTabBar("##SidebarTabs")) {
      return;
    }

    if (ImGui::BeginTabItem(tr("属性###TabInsp", "Inspector###TabInsp"))) {
      drawInspectorTab();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(tr("谱面###TabChart", "Chart###TabChart"))) {
      drawChartTab();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(tr("诊断###TabIssues", "Issues###TabIssues"))) {
      drawIssuesTab();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("IPC###TabIpc")) {
      drawIpcTab();
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }

  void syncNoteDraft(const LocatedNote &found) {
    if (noteDraftKey_ == NoteKey{found.lane, found.note.id} &&
        noteDraftRev_ == doc_.revision()) {
      return;
    }
    noteDraftKey_ = {found.lane, found.note.id};
    noteDraftRev_ = doc_.revision();
    noteDraftTime_ = found.note.time;
    noteDraftPos_ = found.note.position;
    noteDraftWidth_ = found.note.width;
    noteDraftEndTime_ = found.note.time + 0.25f;
    if (found.note.type == NoteType::Hold && found.note.subId != noNote) {
      if (const auto sub = doc_.find({found.lane, found.note.subId})) {
        noteDraftEndTime_ = sub->note.time;
      }
    } else if (found.note.type == NoteType::Sub) {
      noteDraftEndTime_ = found.note.time;
      if (const auto headId = findParentHoldId(found.lane, found.note.id)) {
        if (const auto head = doc_.find({found.lane, *headId})) {
          noteDraftTime_ = head->note.time;
        }
      }
    }
  }

  void drawInspectorTab() {
    ImGui::TextDisabled("%s", tr("落键与预览设置", "Placement & Preview"));
    ImGui::SliderFloat(tr("默认宽度###DefW", "Default Width###DefW"),
                       &defaultWidth_, 0.05f, 5.f, "%.2f");
    float musicPct = musicVolume_ * 100.f;
    if (ImGui::SliderFloat(tr("音乐音量###MusV", "Music Vol###MusV"), &musicPct,
                           0.f, 100.f, "%.0f%%")) {
      musicVolume_ = musicPct / 100.f;
      if (songTrack_) {
        songTrack_->setVolume(musicVolume_);
      }
    }
    float sfxPct = sfxVolume_ * 100.f;
    if (ImGui::SliderFloat(tr("打击音效###SfxV", "Hit SFX###SfxV"), &sfxPct,
                           0.f, 100.f, "%.0f%%")) {
      sfxVolume_ = sfxPct / 100.f;
      audio_.setEffectsVolume(sfxVolume_);
    }
    if (!themes_.entries.empty()) {
      if (ImGui::BeginCombo(tr("主题###ThemeSel", "Theme###ThemeSel"),
                            activeThemeId_.c_str())) {
        for (const auto &entry : themes_.entries) {
          if (ImGui::Selectable(entry.id.c_str(), entry.id == activeThemeId_)) {
            selectTheme(entry.id);
          }
        }
        ImGui::EndCombo();
      }
    }

    ImGui::Separator();

    if (selection_.size() == 1) {
      if (const auto found = doc_.find(selection_.front())) {
        syncNoteDraft(*found);
        const auto &n = found->note;
        ImGui::Text("%s #%d  (%s / %s)", tr("音符", "Note"),
                    std::to_underlying(n.id), sideLabel(found->lane),
                    std::string(noteTypeName(n.type)).c_str());

        const bool isHoldPair =
            (n.type == NoteType::Hold && n.subId != noNote) ||
            n.type == NoteType::Sub;

        if (!isHoldPair) {
          ImGui::DragFloat(tr("小节时间###NoteT", "Time (bar)###NoteT"),
                           &noteDraftTime_, 0.01f, 0.f, 9999.f, "%.4f");
          if (ImGui::IsItemDeactivatedAfterEdit()) {
            UpdateNoteOp upd;
            upd.id = n.id;
            upd.lane = found->lane;
            upd.time = std::max(0.f, noteDraftTime_);
            doc_.apply(upd, "Edit note time");
          }
        } else {
          const NoteId headId =
              n.type == NoteType::Hold
                  ? n.id
                  : findParentHoldId(found->lane, n.id).value_or(noNote);
          const NoteId subId = n.type == NoteType::Sub ? n.id : n.subId;

          ImGui::DragFloat(tr("起始小节###HoldStart", "Start Bar###HoldStart"),
                           &noteDraftTime_, 0.01f, 0.f, 9999.f, "%.4f");
          if (ImGui::IsItemDeactivatedAfterEdit() && headId != noNote) {
            const float clamped =
                std::clamp(noteDraftTime_, 0.f, noteDraftEndTime_ - 0.01f);
            UpdateNoteOp upd;
            upd.id = headId;
            upd.lane = found->lane;
            upd.time = clamped;
            doc_.apply(upd, "Edit Hold start");
          }

          ImGui::DragFloat(tr("结束小节###HoldEnd", "End Bar###HoldEnd"),
                           &noteDraftEndTime_, 0.01f, noteDraftTime_ + 0.01f,
                           9999.f, "%.4f");
          if (ImGui::IsItemDeactivatedAfterEdit() && subId != noNote) {
            UpdateNoteOp upd;
            upd.id = subId;
            upd.lane = found->lane;
            upd.time = std::max(noteDraftTime_ + 0.01f, noteDraftEndTime_);
            doc_.apply(upd, "Edit Hold end");
          }

          float dur = std::max(0.01f, noteDraftEndTime_ - noteDraftTime_);
          ImGui::DragFloat(tr("持续长度###HoldDur", "Duration###HoldDur"), &dur,
                           0.01f, 0.01f, 128.f, "%.4f");
          if (ImGui::IsItemDeactivatedAfterEdit() && subId != noNote) {
            UpdateNoteOp upd;
            upd.id = subId;
            upd.lane = found->lane;
            upd.time = noteDraftTime_ + std::max(0.01f, dur);
            doc_.apply(upd, "Edit Hold duration");
          }
        }

        ImGui::DragFloat(tr("轨道位置###NoteP", "Position###NoteP"),
                         &noteDraftPos_, 0.05f, -1.f, 6.f, "%.3f");
        if (ImGui::IsItemDeactivatedAfterEdit()) {
          UpdateNoteOp upd;
          upd.id = n.id;
          upd.lane = found->lane;
          upd.position = noteDraftPos_;
          doc_.apply(upd, "Edit note position");
        }

        if (n.type != NoteType::Bar) {
          ImGui::DragFloat(tr("宽度###NoteW", "Width###NoteW"),
                           &noteDraftWidth_, 0.05f, 0.01f, 10.f, "%.3f");
          if (ImGui::IsItemDeactivatedAfterEdit()) {
            UpdateNoteOp upd;
            upd.id = n.id;
            upd.lane = found->lane;
            upd.width = std::max(0.01f, noteDraftWidth_);
            doc_.apply(upd, "Edit note width");
          }
        }

        int laneIdx = static_cast<int>(found->lane);
        const char *laneOpts[] = {sideLabel(NoteSide::Center),
                                  sideLabel(NoteSide::Left),
                                  sideLabel(NoteSide::Right)};
        if (ImGui::Combo(tr("所在面###NoteLane", "Lane###NoteLane"), &laneIdx,
                         laneOpts, 3)) {
          const auto dst = static_cast<NoteSide>(laneIdx);
          if (dst != found->lane) {
            ensureSideEnabled(dst);
            UpdateNoteOp upd;
            upd.id = n.id;
            upd.lane = found->lane;
            upd.targetLane = dst;
            if (doc_.apply(upd, "Move note lane").ok) {
              selection_ = {{dst, n.id}};
            }
          }
        }

        if (n.type == NoteType::Tap || n.type == NoteType::Chain) {
          int typeIdx = n.type == NoteType::Tap ? 0 : 1;
          const char *typeOpts[] = {"Tap", "Chain"};
          if (ImGui::Combo(tr("类型###NoteType", "Type###NoteType"), &typeIdx,
                           typeOpts, 2)) {
            UpdateNoteOp upd;
            upd.id = n.id;
            upd.lane = found->lane;
            upd.type = typeIdx == 0 ? NoteType::Tap : NoteType::Chain;
            doc_.apply(upd, "Change note type");
          }
        }

        ImGui::Spacing();
        if (ImGui::Button(tr("镜像###MirOne", "Mirror###MirOne"))) {
          mirrorSelection();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("复制###DupOne", "Duplicate###DupOne"))) {
          duplicateSelection(1.f / static_cast<float>(gridDiv_));
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("删除###DelOne", "Delete###DelOne"))) {
          deleteSelection();
        }
      }
    } else if (selection_.empty()) {
      ImGui::TextWrapped(
          "%s",
          tr("在主画布上：\n• 滚轮：按细分前后推时间\n• 选择模式(V)：点击选键、"
             "拖动移动、拖边缘改宽、拖 Hold 尾判伸缩、空白处框选\n• 落键模式"
             "(1/2/3)：在选定面上直接落键，Q/W/E 切左/中/右面",
             "On the Playfield:\n• Wheel: Step playhead by grid\n• Select(V): "
             "Click, drag move, drag edges to resize, drag Hold tail to "
             "stretch/shorten, box-select\n• Place(1/2/3): Click/drag on "
             "active side (Q/W/E = L/C/R)"));
    } else {
      ImGui::Text(tr("已选中 %zu 个音符", "%zu notes selected"),
                  selection_.size());
      if (ImGui::Button(tr("镜像选中###MirM", "Mirror###MirM"))) {
        mirrorSelection();
      }
      ImGui::SameLine();
      if (ImGui::Button(tr("复制###CopyM", "Copy###CopyM"))) {
        copySelection();
      }
      ImGui::SameLine();
      if (ImGui::Button(tr("删除###DelM", "Delete###DelM"))) {
        deleteSelection();
      }
    }
  }

  void syncChartDraft() {
    if (chartDraftRev_ == doc_.revision()) {
      return;
    }
    chartDraftRev_ = doc_.revision();
    const auto &c = doc_.chart();
    std::snprintf(chartDraftSong_, sizeof(chartDraftSong_), "%s",
                  c.songName.c_str());
    std::snprintf(chartDraftAuthor_, sizeof(chartDraftAuthor_), "%s",
                  songAuthor_.c_str());
    std::snprintf(chartDraftGenre_, sizeof(chartDraftGenre_), "%s",
                  songGenre_.c_str());
    std::snprintf(chartDraftDiff_, sizeof(chartDraftDiff_), "%s",
                  c.difficulty.c_str());
    chartDraftLevel_ = c.level;
    chartDraftBpm_ = c.barPerMin * 4.f;
    chartDraftOffset_ = c.timeOffset;
  }

  void drawChartTab() {
    syncChartDraft();
    const auto &chart = doc_.chart();

    ImGui::InputText(tr("曲名###SongName", "Song###SongName"), chartDraftSong_,
                     sizeof(chartDraftSong_));
    if (ImGui::IsItemDeactivatedAfterEdit() &&
        chart.songName != chartDraftSong_) {
      SetMetadataOp meta;
      meta.song = chartDraftSong_;
      doc_.apply(meta, "Edit song title");
    }

    ImGui::InputText(tr("曲师###SongAuthor", "Author###SongAuthor"),
                     chartDraftAuthor_, sizeof(chartDraftAuthor_));
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      songAuthor_ = chartDraftAuthor_;
    }

    ImGui::InputText(tr("风格###SongGenre", "Genre###SongGenre"),
                     chartDraftGenre_, sizeof(chartDraftGenre_));
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      songGenre_ = chartDraftGenre_;
    }

    ImGui::InputText(tr("难度###DiffName", "Difficulty###DiffName"),
                     chartDraftDiff_, sizeof(chartDraftDiff_));
    if (ImGui::IsItemDeactivatedAfterEdit() &&
        chart.difficulty != chartDraftDiff_) {
      SetMetadataOp meta;
      meta.difficulty = chartDraftDiff_;
      doc_.apply(meta, "Edit difficulty");
    }

    ImGui::InputInt(tr("定数/等级###ChartLv", "Level###ChartLv"),
                    &chartDraftLevel_);
    if (ImGui::IsItemDeactivatedAfterEdit() &&
        chart.level != std::max(0, chartDraftLevel_)) {
      SetMetadataOp meta;
      meta.level = std::max(0, chartDraftLevel_);
      doc_.apply(meta, "Edit level");
    }

    ImGui::DragFloat("BPM###ChartBpm", &chartDraftBpm_, 0.1f, 20.f, 400.f,
                     "%.2f");
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      SetMetadataOp meta;
      meta.barPerMin = std::max(1.f, chartDraftBpm_ / 4.f);
      doc_.apply(meta, "Edit BPM");
    }

    ImGui::DragFloat(tr("偏移 (小节)###ChartOff", "Offset (bar)###ChartOff"),
                     &chartDraftOffset_, 0.001f, -20.f, 20.f, "%.4f");
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      SetMetadataOp meta;
      meta.timeOffset = chartDraftOffset_;
      doc_.apply(meta, "Edit timeOffset");
    }
    for (const float nudge : {-0.01f, -0.001f, 0.001f, 0.01f}) {
      const auto lbl = std::format("{:+.3g}", nudge);
      if (ImGui::SmallButton(lbl.c_str())) {
        SetMetadataOp meta;
        meta.timeOffset = chart.timeOffset + nudge;
        doc_.apply(meta, "Nudge offset");
      }
      ImGui::SameLine();
    }
    ImGui::NewLine();

    const char *regions[] = {regionLabel(RegionType::None), "Mixer", "Pad",
                             regionLabel(RegionType::Auto)};
    int leftR = static_cast<int>(chart.leftRegion);
    if (ImGui::Combo(tr("左轨模式###LeftRegC", "Left Side###LeftRegC"), &leftR,
                     regions, 4)) {
      SetMetadataOp meta;
      meta.leftRegion = static_cast<RegionType>(leftR);
      doc_.apply(meta, "Edit left region");
    }
    int rightR = static_cast<int>(chart.rightRegion);
    if (ImGui::Combo(tr("右轨模式###RightRegC", "Right Side###RightRegC"),
                     &rightR, regions, 4)) {
      SetMetadataOp meta;
      meta.rightRegion = static_cast<RegionType>(rightR);
      doc_.apply(meta, "Edit right region");
    }

    ImGui::Separator();
    ImGui::TextDisabled("%s: %s", tr("音频", "Audio"),
                        audioPath_ ? pathToUtf8(audioPath_->filename()).c_str()
                                   : tr("未加载", "None"));
    ImGui::TextDisabled("%s: %s", tr("封面", "Cover"),
                        coverPath_ ? pathToUtf8(coverPath_->filename()).c_str()
                                   : tr("未加载", "None"));
    if (coverPath_) {
      ImGui::SameLine();
      if (ImGui::SmallButton(tr("清除###ClrCov", "Clear###ClrCov"))) {
        clearCover();
      }
    }

    if (ImGui::Button(
            tr("打开谱面...###BtnOpenC", "Open Chart...###BtnOpenC"))) {
      requestAction(PendingAction::OpenChart);
    }
    ImGui::SameLine();
    if (ImGui::Button(
            tr("加载音频...###BtnOpenA", "Open Audio...###BtnOpenA"))) {
      openDialog(DialogRequest::Kind::OpenAudio, false);
    }
    if (ImGui::Button(
            tr("加载封面...###BtnOpenCov", "Open Cover...###BtnOpenCov"))) {
      openDialog(DialogRequest::Kind::OpenCover, false);
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("导出单曲 ZIP...###BtnExpZip",
                         "Export Song ZIP...###BtnExpZip"))) {
      openDialog(DialogRequest::Kind::ExportSongZip, true);
    }
  }

  void drawIssuesTab() {
    ImGui::Text("%s: %d | %s: %.1f NPS (B%d)", tr("总物量", "Combo"),
                report_.combo, tr("峰值", "Peak"), report_.peakNps,
                report_.peakBar);
    ImGui::Text("%s:%d  %s:%d  %s:%d", sideLabel(NoteSide::Left),
                report_.laneCounts[1], sideLabel(NoteSide::Center),
                report_.laneCounts[0], sideLabel(NoteSide::Right),
                report_.laneCounts[2]);
    ImGui::Separator();
    if (diagnostics_.empty()) {
      ImGui::TextColored({0.55f, 0.93f, 0.67f, 1.f}, "%s",
                         tr("未检测到谱面问题。", "No issues detected."));
      return;
    }
    for (std::size_t i = 0; i < diagnostics_.size(); ++i) {
      const auto &d = diagnostics_[i];
      const ImVec4 col = d.severity == DiagnosticSeverity::Error
                             ? ImVec4{1.f, 0.42f, 0.42f, 1.f}
                             : ImVec4{1.f, 0.84f, 0.42f, 1.f};
      ImGui::PushStyleColor(ImGuiCol_Text, col);
      const auto lbl = std::format(
          "[{}] {}##Diag{}",
          d.severity == DiagnosticSeverity::Error ? "E" : "W", d.message, i);
      if (ImGui::Selectable(lbl.c_str())) {
        if (d.bar) {
          seekBar(*d.bar);
        }
        if (d.lane && !d.noteIds.empty()) {
          selection_ = {{*d.lane, d.noteIds.front()}};
        }
      }
      ImGui::PopStyleColor();
    }
  }

  void drawIpcTab() {
    if (ipc_.running()) {
      ImGui::TextColored({0.50f, 0.94f, 0.65f, 1.f}, "127.0.0.1:%u",
                         ipc_.port());
      if (ImGui::Button(tr("停止 IPC###IpcStop2", "Stop IPC###IpcStop2"))) {
        ipc_.stop();
      }
    } else {
      ImGui::TextDisabled("%s", tr("IPC 未启动", "IPC inactive"));
      if (ImGui::Button(tr("启动 IPC###IpcStart2", "Start IPC###IpcStart2"))) {
        startIpc(ipcPort_ ? ipcPort_ : defaultIpcPort);
      }
    }
    ImGui::Separator();
    ImGui::TextDisabled("%s", tr("最近 RPC 日志", "Recent RPC Log"));
    for (const auto &entry : ipcLog_) {
      ImGui::TextUnformatted(entry.c_str());
    }
  }

  void drawStatusBar() {
    if (worker_.busy()) {
      ImGui::TextColored({0.45f, 0.90f, 0.98f, 1.f}, "%s",
                         tr("[后台处理中] ", "[Working] "));
      ImGui::SameLine();
    }
    const char *msg =
        statusMessage_.empty() ? tr("就绪", "Ready") : statusMessage_.c_str();
    ImGui::TextUnformatted(msg);
    const char *hint =
        tr("空格:播放 | 滚轮:推时间 | Q/W/E/A:左/中/右/自动 | V/1-4:工具 | "
           "Alt:自由吸附 | 右键:菜单",
           "Space:Play | Wheel:Scrub | Q/W/E/A:L/C/R/Auto | V/1-4:Tools | "
           "Alt:Free snap | Right-click:Menu");
    const float hw = ImGui::CalcTextSize(hint).x;
    if (ImGui::GetContentRegionAvail().x > hw + px(24.f)) {
      ImGui::SameLine(ImGui::GetWindowWidth() - hw - px(12.f));
      ImGui::TextDisabled("%s", hint);
    }
  }

  void drawDirtyModal() {
    const auto modalTitle =
        std::format("{}###DirtyModal", tr("未保存的更改", "Unsaved Changes"));
    if (openDirtyModal_) {
      ImGui::OpenPopup(modalTitle.c_str());
      openDirtyModal_ = false;
    }
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal(modalTitle.c_str(), nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
      ImGui::Text("%s",
                  tr("当前谱面有未保存的更改，是否先保存？",
                     "There are unsaved changes. Save before continuing?"));
      ImGui::Spacing();
      if (ImGui::Button(tr("保存并继续###SaveCont", "Save###SaveCont"))) {
        if (chartPath_) {
          if (saveChartTo(*chartPath_)) {
            const auto act = pendingAction_;
            pendingAction_ = PendingAction::None;
            ImGui::CloseCurrentPopup();
            executeAction(act);
          }
        } else {
          openDialog(DialogRequest::Kind::SaveChartAs, true);
          pendingAction_ = PendingAction::None;
          ImGui::CloseCurrentPopup();
        }
      }
      ImGui::SameLine();
      if (ImGui::Button(tr("不保存###Discard", "Discard###Discard"))) {
        const auto act = pendingAction_;
        pendingAction_ = PendingAction::None;
        ImGui::CloseCurrentPopup();
        executeAction(act);
      }
      ImGui::SameLine();
      if (ImGui::Button(tr("取消###CancelDirty", "Cancel###CancelDirty"))) {
        pendingAction_ = PendingAction::None;
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }
  }

  GuiOptions options_;
  SDL_Window *window_ = nullptr;
  SDL_Renderer *sdlRenderer_ = nullptr;
  std::unique_ptr<render::Device> device_;
  render::Texture playfieldTarget_;
  Audio audio_;
  std::unique_ptr<render::AudioDevice> editorAudioDevice_;
  std::unique_ptr<render::AudioTrack> songTrack_;
  ThemeCatalog themes_;
  const Theme *activeTheme_ = nullptr;
  std::string activeThemeId_ = "default";
  std::unique_ptr<PlayfieldAssets> playfieldAssets_;
  game::PlayfieldRenderer playfield_;
  game::Session session_;

  ChartDocument doc_;
  std::uint64_t syncedRevision_ = static_cast<std::uint64_t>(-1);
  std::vector<ValidationDiagnostic> diagnostics_;
  InspectReport report_;
  std::optional<std::filesystem::path> chartPath_;
  std::optional<std::filesystem::path> audioPath_;
  std::vector<std::uint8_t> audioBytes_;
  double audioDuration_ = 0.0;
  WaveformData waveform_;
  DecodedMonoPcm cachedAnalysisPcm_;
  std::optional<std::filesystem::path> coverPath_;
  std::vector<std::uint8_t> coverBytes_;
  std::string songAuthor_ = "Unknown";
  std::string songGenre_ = "Electronic";

  // Editor state.
  Lang lang_ = Lang::ZhCN;
  bool quit_ = false;
  float dpiScale_ = 1.f;
  bool playing_ = false;
  double playheadBar_ = 0.0;
  double playbackRate_ = 1.0;
  bool loopEnabled_ = false;
  double loopStart_ = 0.0;
  double loopEnd_ = 4.0;
  bool metronomeEnabled_ = false;
  int lastBeatIndex_ = -9999;

  float scrollSpeed_ = 1.0f;
  float musicVolume_ = 0.8f;
  float sfxVolume_ = 0.7f;
  bool chordHighlight_ = true;
  bool showMeasureGuides_ = true;
  bool chainCenterPattern_ = false;
  bool showEditGrid_ = true;
  bool showNoteIds_ = false;
  bool showSidebar_ = true;
  float sidebarRatio_ = 0.22f;
  double waveWindowBars_ = 8.0;

  Tool tool_ = Tool::Select;
  SideMode sideMode_ = SideMode::Auto;
  int gridDiv_ = 16;
  float posSnap_ = 0.1f;
  float defaultWidth_ = 1.0f;

  // Selection, clipboard, drag state machine.
  std::vector<NoteKey> selection_;
  std::vector<ClipboardItem> clipboard_;
  DragKind dragKind_ = DragKind::None;
  NoteSide dragAnchorSide_ = NoteSide::Center;
  LaneCoord dragStartCoord_{};
  std::vector<DragNoteSnap> dragSnaps_;
  NoteSide placeHoldLane_ = NoteSide::Center;
  float placeHoldStartBar_ = 0.f;
  float placeHoldEndBar_ = 0.25f;
  float placeHoldPos_ = 0.f;
  Point marqueeStart_{};
  float scrubStartY_ = 0.f;
  double scrubStartBar_ = 0.0;
  float waveScrubStartX_ = 0.f;
  double waveScrubStartBar_ = 0.0;

  // Context menu state.
  std::optional<NoteKey> contextHitNote_;
  NoteSide contextClickSide_ = NoteSide::Center;
  float contextClickBar_ = 0.f;

  // Draft buffers for Inspector & Chart tabs (no per-frame Undo spam).
  std::optional<NoteKey> noteDraftKey_;
  std::uint64_t noteDraftRev_ = static_cast<std::uint64_t>(-1);
  float noteDraftTime_ = 0.f;
  float noteDraftEndTime_ = 0.25f;
  float noteDraftPos_ = 0.f;
  float noteDraftWidth_ = 1.f;

  std::uint64_t chartDraftRev_ = static_cast<std::uint64_t>(-1);
  char chartDraftSong_[128]{};
  char chartDraftAuthor_[128]{};
  char chartDraftGenre_[64]{};
  char chartDraftDiff_[32]{};
  int chartDraftLevel_ = 1;
  float chartDraftBpm_ = 120.f;
  float chartDraftOffset_ = 0.f;

  // Dirty confirmation modal.
  PendingAction pendingAction_ = PendingAction::None;
  bool openDirtyModal_ = false;

  // Snapshot rects for automated interactive GUI verification.
  GuiScreenRect lastPlayBtnRect_{};
  GuiScreenRect lastStopBtnRect_{};
  GuiScreenRect lastPlayfieldRect_{};
  GuiScreenRect lastWaveformRect_{};
  GuiScreenRect lastOverviewRect_{};

  PendingDialogs dialogs_;
  BackgroundWorker worker_;
  std::mutex uiCallbacksMutex_;
  std::deque<std::function<void()>> uiCallbacks_;
  std::uint64_t audioLoadToken_ = 0;
  IpcServer ipc_;
  std::uint16_t ipcPort_ = defaultIpcPort;
  std::deque<std::string> ipcLog_;
  std::string statusMessage_;
};

} // namespace

int runEditorGui(const GuiOptions &options) {
  EditorApp app(options);
  return app.run();
}

} // namespace dnx::editor

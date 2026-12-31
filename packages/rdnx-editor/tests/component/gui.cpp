#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <format>
#include <numbers>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#undef near
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include <dnx/editor/document.h>
#include <dnx/editor/serializer.h>
#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/tests/test.h>
#include "gui.h"
#include "playfield_coords.h"

namespace {

using namespace dnx;
using namespace dnx::editor;

void pushMouseEnter(std::uint32_t winId) {
  SDL_Event e{};
  e.type = SDL_EVENT_WINDOW_MOUSE_ENTER;
  e.window.windowID = winId;
  SDL_PushEvent(&e);
  SDL_Event f{};
  f.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
  f.window.windowID = winId;
  SDL_PushEvent(&f);
}

void pushMouseMove(std::uint32_t winId, float x, float y) {
  SDL_Event e{};
  e.type = SDL_EVENT_MOUSE_MOTION;
  e.motion.windowID = winId;
  e.motion.x = x;
  e.motion.y = y;
  SDL_PushEvent(&e);
}

void pushMouseButton(std::uint32_t winId, bool down, float x, float y,
                     std::uint8_t btn = SDL_BUTTON_LEFT) {
  SDL_Event e{};
  e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
  e.button.windowID = winId;
  e.button.button = btn;
  e.button.down = down;
  e.button.clicks = 1;
  e.button.x = x;
  e.button.y = y;
  SDL_PushEvent(&e);
}

void pushMouseWheel(std::uint32_t winId, float dy) {
  SDL_Event e{};
  e.type = SDL_EVENT_MOUSE_WHEEL;
  e.wheel.windowID = winId;
  e.wheel.y = dy;
  SDL_PushEvent(&e);
}

void pushKey(std::uint32_t winId, bool down, SDL_Keycode key,
             SDL_Scancode scancode, SDL_Keymod mod = SDL_KMOD_NONE) {
  SDL_Event e{};
  e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  e.key.windowID = winId;
  e.key.key = key;
  e.key.scancode = scancode;
  e.key.mod = mod;
  e.key.down = down;
  SDL_PushEvent(&e);
}

void testPlayfieldCoords() {
  const auto timing = scrollTiming(1.0f, 30.f, false); // 120 BPM
  const double now = 1.0;

  for (const auto side : noteSides) {
    const float bar = 1.1875f;
    const float pos = 2.25f;
    const Point c = playfield_geo::laneToCanvas(side, bar, pos, now, timing);
    const LaneCoord back = playfield_geo::canvasToLane(side, c, now, timing);
    expect(std::abs(back.bar - bar) < 1e-4f,
           "laneToCanvas/canvasToLane bar round-trip");
    expect(std::abs(back.pos - pos) < 1e-4f,
           "laneToCanvas/canvasToLane pos round-trip");
  }

  // Verify Left/Right vertical orientation: higher pos => smaller canvas Y.
  const Point sideP0 =
      playfield_geo::laneToCanvas(NoteSide::Right, 1.0, 0.f, now, timing);
  const Point sideP4 =
      playfield_geo::laneToCanvas(NoteSide::Right, 1.0, 4.f, now, timing);
  expect(sideP4.y < sideP0.y && std::abs(sideP0.y - 900.f) < 1e-3f,
         "side lane pos increases upward from y=900");

  // Verify Hold shaft clamps head to judgment line when head < now < tail.
  const RectF clamped = playfield_geo::holdShaftCanvasRect(
      NoteSide::Center, 0.5f, 1.25f, 1.f, 1.f, now, timing);
  expect(std::abs(clamped.y1 - game::field::pianoY) < 1e-3f,
         "in-progress Hold clamps head to piano judgment line");

  // Verify hit zone classification on Center (horizontal) and Right (vertical).
  const RectF centerRect{100.f, 400.f, 300.f, 430.f};
  expect(playfield_geo::classifyHitZone(NoteSide::Center, NoteType::Tap,
                                        centerRect, {104.f, 415.f},
                                        10.f) == NoteHitZone::ResizePosStart,
         "center left edge => ResizePosStart");
  expect(playfield_geo::classifyHitZone(NoteSide::Center, NoteType::Tap,
                                        centerRect, {296.f, 415.f},
                                        10.f) == NoteHitZone::ResizePosEnd,
         "center right edge => ResizePosEnd");
  expect(playfield_geo::classifyHitZone(NoteSide::Center, NoteType::Tap,
                                        centerRect, {200.f, 415.f},
                                        10.f) == NoteHitZone::Move,
         "center interior => Move");

  const RectF rightRect{700.f, 200.f, 730.f, 400.f};
  expect(playfield_geo::classifyHitZone(NoteSide::Right, NoteType::Tap,
                                        rightRect, {715.f, 396.f},
                                        10.f) == NoteHitZone::ResizePosStart,
         "side bottom edge => ResizePosStart");
  expect(playfield_geo::classifyHitZone(NoteSide::Right, NoteType::Tap,
                                        rightRect, {715.f, 204.f},
                                        10.f) == NoteHitZone::ResizePosEnd,
         "side top edge => ResizePosEnd");
  expect(playfield_geo::classifyHitZone(NoteSide::Right, NoteType::Sub,
                                        rightRect, {715.f, 300.f},
                                        10.f) == NoteHitZone::ResizeHoldTail,
         "Sub note => ResizeHoldTail");

  // Narrow note (e.g. width 0.2) still exposes edge resize zones while
  // preserving interior Move.
  const RectF narrowCenter{100.f, 400.f, 120.f, 420.f};
  expect(playfield_geo::classifyHitZone(NoteSide::Center, NoteType::Tap,
                                        narrowCenter, {102.f, 410.f},
                                        10.f) == NoteHitZone::ResizePosStart,
         "narrow center left edge => ResizePosStart");
  expect(playfield_geo::classifyHitZone(NoteSide::Center, NoteType::Tap,
                                        narrowCenter, {118.f, 410.f},
                                        10.f) == NoteHitZone::ResizePosEnd,
         "narrow center right edge => ResizePosEnd");
  expect(playfield_geo::classifyHitZone(NoteSide::Center, NoteType::Tap,
                                        narrowCenter, {110.f, 410.f},
                                        10.f) == NoteHitZone::Move,
         "narrow center interior => Move");
}

std::vector<std::uint8_t> makeTestWav(double seconds = 4.0) {
  constexpr int rate = 22050;
  const int frames = static_cast<int>(seconds * rate);
  std::vector<float> pcm(static_cast<std::size_t>(frames) * 2);
  for (int i = 0; i < frames; ++i) {
    const double t = static_cast<double>(i) / rate;
    const float env = 0.25f * static_cast<float>(
                                  std::sin(2.0 * std::numbers::pi * 440.0 * t));
    pcm[static_cast<std::size_t>(i) * 2] = env;
    pcm[static_cast<std::size_t>(i) * 2 + 1] = env;
  }
  return encodeWav16(pcm, rate, 2);
}

const Note *findIn(const std::vector<Note> &notes, NoteId id) {
  const auto it = std::ranges::find(notes, id, &Note::id);
  return it != notes.end() ? &*it : nullptr;
}

nlohmann::json postRpc(std::uint16_t port, std::string_view method,
                       const nlohmann::json &params) {
#ifdef _WIN32
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) {
    return {};
  }
#else
  int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s < 0) {
    return {};
  }
#endif
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons(port);
  if (connect(s, reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) !=
      0) {
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
    return {};
  }
  const std::string body = nlohmann::json{
      {"jsonrpc", "2.0"},
      {"id", 1},
      {"method", method},
      {"params", params}}.dump();
  const std::string req =
      std::format("POST /rpc HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: "
                  "application/json\r\nContent-Length: {}\r\nConnection: "
                  "close\r\n\r\n{}",
                  body.size(), body);
  send(s, req.data(), static_cast<int>(req.size()), 0);
  std::string response;
  char buf[2048];
  for (;;) {
    const auto n = recv(s, buf, sizeof(buf), 0);
    if (n <= 0) {
      break;
    }
    response.append(buf, static_cast<std::size_t>(n));
  }
#ifdef _WIN32
  closesocket(s);
#else
  close(s);
#endif
  const auto split = response.find("\r\n\r\n");
  if (split == std::string::npos) {
    return {};
  }
  return nlohmann::json::parse(response.substr(split + 4));
}

} // namespace

int testMain() {
  dnx::platform::initialize();

  testPlayfieldCoords();

  const auto tmpDir =
      std::filesystem::temp_directory_path() / "rdnx_editor_gui_interactive";
  std::error_code ec;
  std::filesystem::remove_all(tmpDir, ec);
  std::filesystem::create_directories(tmpDir, ec);

  const auto chartFile = tmpDir / "test_chart.json";
  const auto wavFile = tmpDir / "audio.wav";
  const auto coverFile = tmpDir / "cover.png";
  const auto exportZipFile = tmpDir / "exported_song.zip";
  const auto pngFile = tmpDir / "window.png";

  // Synthesize a tiny 4x4 RGBA cover PNG.
  const std::vector<std::uint8_t> coverRgba(4 * 4 * 4, 200);
  platform::writeFile(coverFile, encodePngRgba(coverRgba, 4, 4));

  ChartDocument initDoc;
  SetMetadataOp meta;
  meta.song = "Interactive Test";
  meta.barPerMin = 30.f; // 120 BPM (at scroll 1.0x, visible travel = 0.333 bar)
  meta.timeOffset = 0.5f;
  meta.leftRegion = RegionType::Mixer;
  meta.rightRegion = RegionType::Pad;
  initDoc.apply(meta, "init");
  const auto chartJson = serializeChart(initDoc.chart());
  platform::writeFile(chartFile,
                      {reinterpret_cast<const std::uint8_t *>(chartJson.data()),
                       chartJson.size()});
  platform::writeFile(wavFile, makeTestWav(6.0));

  bool checkedPlayClick = false;
  bool checkedSpacePause = false;
  bool checkedStopReset = false;
  bool checkedLeadInNoTeleport = false;
  bool checkedCenterTap = false;
  bool checkedLeftChain = false;
  bool checkedRightHold = false;
  bool checkedTapMoved = false;
  bool checkedTapResized = false;
  bool checkedHoldLengthened = false;
  bool checkedHoldShortened = false;
  bool checkedUndoRedo = false;
  bool checkedWheelScrub = false;
  bool checkedOverviewScrub = false;
  bool checkedSongEndClamp = false;
  std::atomic<bool> checkedLiveIpcOpen{false};
  std::atomic<bool> checkedLiveIpcExport{false};
  std::atomic<bool> checkedSongEndAutoPause{false};
  std::thread ipcClientThread;

  NoteId centerTapId = noNote;
  NoteId rightHoldSubId = noNote;
  float tapMovedTime = 0.f;
  float tapMovedPos = 0.f;
  double barBeforeWheel = 0.0;

  GuiOptions opts;
  opts.assetSource = DNX_TEST_ARCHIVE;
  opts.chartPath = chartFile;
  opts.audioPath = wavFile;
  opts.enableIpc = true;
  opts.ipcPort = 0;
  opts.hiddenWindow = true;
  opts.maxFrames = 90;
  opts.captureWindowPng = pngFile;

  opts.onFrame = [&](const GuiFrameSnapshot &s) {
    const auto w = s.windowId;
    const PlayfieldViewport vp{
        {s.playfield.x0, s.playfield.y0, s.playfield.x1, s.playfield.y1}};
    const auto timing = scrollTiming(s.scrollSpeed, 30.f, false);
    const auto screenFor = [&](NoteSide side, double bar, float pos) {
      return vp.toScreen(
          playfield_geo::laneToCanvas(side, bar, pos, s.playheadBar, timing));
    };

    switch (s.frame) {
    case 1:
      pushMouseEnter(w);
      pushMouseMove(w, s.playButton.cx(), s.playButton.cy());
      break;
    case 2:
      pushMouseButton(w, true, s.playButton.cx(), s.playButton.cy());
      break;
    case 3:
      pushMouseButton(w, false, s.playButton.cx(), s.playButton.cy());
      break;
    case 5:
      expect(s.playing, "clicking Play button starts playback");
      checkedPlayClick = true;
      pushKey(w, true, SDLK_SPACE, SDL_SCANCODE_SPACE);
      break;
    case 6:
      pushKey(w, false, SDLK_SPACE, SDL_SCANCODE_SPACE);
      break;
    case 7:
      expect(!s.playing,
             "Space immediately after clicking Play pauses cleanly (no button "
             "focus double-toggle)");
      checkedSpacePause = true;
      pushMouseMove(w, s.stopButton.cx(), s.stopButton.cy());
      pushMouseButton(w, true, s.stopButton.cx(), s.stopButton.cy());
      break;
    case 8:
      pushMouseButton(w, false, s.stopButton.cx(), s.stopButton.cy());
      break;
    case 9:
      expect(!s.playing && std::abs(s.playheadBar) < 1e-4,
             "Stop resets playhead to 0.0");
      checkedStopReset = true;
      pushKey(w, true, SDLK_SPACE, SDL_SCANCODE_SPACE);
      break;
    case 10:
      pushKey(w, false, SDLK_SPACE, SDL_SCANCODE_SPACE);
      break;
    case 12:
      expect(s.playing && s.playheadBar >= 0.0 && s.playheadBar < 0.45,
             "playing before timeOffset advances smoothly without teleporting "
             "to timeOffset");
      checkedLeadInNoTeleport = true;
      pushMouseMove(w, s.stopButton.cx(), s.stopButton.cy());
      pushMouseButton(w, true, s.stopButton.cx(), s.stopButton.cy());
      break;
    case 13:
      pushMouseButton(w, false, s.stopButton.cx(), s.stopButton.cy());
      break;

    // --- Place Tap on Center at (bar=0.125, pos=2.0) ---
    case 15:
      pushKey(w, true, SDLK_1, SDL_SCANCODE_1);
      pushKey(w, true, SDLK_W, SDL_SCANCODE_W);
      break;
    case 16: {
      pushKey(w, false, SDLK_1, SDL_SCANCODE_1);
      pushKey(w, false, SDLK_W, SDL_SCANCODE_W);
      const Point p = screenFor(NoteSide::Center, 0.125, 2.5f);
      pushMouseMove(w, p.x, p.y);
      break;
    }
    case 17: {
      const Point p = screenFor(NoteSide::Center, 0.125, 2.5f);
      pushMouseButton(w, true, p.x, p.y);
      break;
    }
    case 18: {
      const Point p = screenFor(NoteSide::Center, 0.125, 2.5f);
      pushMouseButton(w, false, p.x, p.y);
      break;
    }
    case 19:
      expect(s.chart->notes.size() == 1 &&
                 s.chart->notes[0].type == NoteType::Tap &&
                 std::abs(s.chart->notes[0].time - 0.125f) < 0.04f,
             "placed Center Tap directly on playfield");
      if (!s.chart->notes.empty()) {
        centerTapId = s.chart->notes[0].id;
        checkedCenterTap = true;
      }
      // --- Place Chain on Left at (bar=0.125, pos=2.5) ---
      pushKey(w, true, SDLK_2, SDL_SCANCODE_2);
      pushKey(w, true, SDLK_Q, SDL_SCANCODE_Q);
      break;
    case 20: {
      pushKey(w, false, SDLK_2, SDL_SCANCODE_2);
      pushKey(w, false, SDLK_Q, SDL_SCANCODE_Q);
      const Point p = screenFor(NoteSide::Left, 0.125, 2.5f);
      pushMouseMove(w, p.x, p.y);
      break;
    }
    case 21: {
      const Point p = screenFor(NoteSide::Left, 0.125, 2.5f);
      pushMouseButton(w, true, p.x, p.y);
      break;
    }
    case 22: {
      const Point p = screenFor(NoteSide::Left, 0.125, 2.5f);
      pushMouseButton(w, false, p.x, p.y);
      break;
    }
    case 23:
      expect(s.chart->notesLeft.size() == 1 &&
                 s.chart->notesLeft[0].type == NoteType::Chain,
             "placed Left Chain directly on playfield");
      if (!s.chart->notesLeft.empty()) {
        checkedLeftChain = true;
      }
      // --- Place Hold on Right from bar=0.0625 to bar=0.1875 ---
      pushKey(w, true, SDLK_3, SDL_SCANCODE_3);
      pushKey(w, true, SDLK_E, SDL_SCANCODE_E);
      break;
    case 24: {
      pushKey(w, false, SDLK_3, SDL_SCANCODE_3);
      pushKey(w, false, SDLK_E, SDL_SCANCODE_E);
      const Point p0 = screenFor(NoteSide::Right, 0.0625, 2.0f);
      pushMouseMove(w, p0.x, p0.y);
      break;
    }
    case 25: {
      const Point p0 = screenFor(NoteSide::Right, 0.0625, 2.0f);
      pushMouseButton(w, true, p0.x, p0.y);
      break;
    }
    case 26: {
      const Point p1 = screenFor(NoteSide::Right, 0.1875, 2.0f);
      pushMouseMove(w, p1.x, p1.y);
      break;
    }
    case 27: {
      const Point p1 = screenFor(NoteSide::Right, 0.1875, 2.0f);
      pushMouseButton(w, false, p1.x, p1.y);
      break;
    }
    case 28: {
      expect(s.chart->notesRight.size() == 2,
             "placed Right Hold+Sub directly on playfield");
      if (s.chart->notesRight.size() == 2) {
        const auto &head = s.chart->notesRight[0];
        const auto &sub = s.chart->notesRight[1];
        expect(head.type == NoteType::Hold && sub.type == NoteType::Sub &&
                   sub.time > head.time + 0.08f,
               "Right Hold duration matches drag");
        rightHoldSubId = sub.id;
        checkedRightHold = true;
      }
      pushKey(w, true, SDLK_V, SDL_SCANCODE_V);
      pushKey(w, true, SDLK_A, SDL_SCANCODE_A);
      break;
    }
    case 29: {
      pushKey(w, false, SDLK_V, SDL_SCANCODE_V);
      pushKey(w, false, SDLK_A, SDL_SCANCODE_A);
      if (const auto *tap = findIn(s.chart->notes, centerTapId)) {
        const Point p = screenFor(NoteSide::Center, tap->time,
                                  tap->position + tap->width * 0.5f);
        pushMouseMove(w, p.x, p.y);
      }
      break;
    }
    case 30: {
      if (const auto *tap = findIn(s.chart->notes, centerTapId)) {
        const Point p = screenFor(NoteSide::Center, tap->time,
                                  tap->position + tap->width * 0.5f);
        pushMouseButton(w, true, p.x, p.y);
      }
      break;
    }
    case 31: {
      const Point dst = screenFor(NoteSide::Center, 0.25, 3.0f);
      pushMouseMove(w, dst.x, dst.y);
      break;
    }
    case 32: {
      const Point dst = screenFor(NoteSide::Center, 0.25, 3.0f);
      pushMouseButton(w, false, dst.x, dst.y);
      break;
    }
    case 33: {
      const auto *it = findIn(s.chart->notes, centerTapId);
      expect(it != nullptr && std::abs(it->time - 0.25f) < 0.04f &&
                 std::abs(it->position - 2.5f) < 0.26f,
             "dragged Center Tap to new bar and position");
      if (it) {
        tapMovedTime = it->time;
        tapMovedPos = it->position;
        checkedTapMoved = true;
        const RectF capS = vp.toScreen(playfield_geo::noteCapCanvasRect(
            NoteSide::Center, it->time, it->position, it->width, s.playheadBar,
            timing, 24.f));
        pushMouseMove(w, capS.x1 - 2.f, (capS.y0 + capS.y1) * 0.5f);
      }
      break;
    }
    case 34: {
      if (const auto *it = findIn(s.chart->notes, centerTapId)) {
        const RectF capS = vp.toScreen(playfield_geo::noteCapCanvasRect(
            NoteSide::Center, it->time, it->position, it->width, s.playheadBar,
            timing, 24.f));
        pushMouseButton(w, true, capS.x1 - 2.f, (capS.y0 + capS.y1) * 0.5f);
      }
      break;
    }
    case 35: {
      const Point wider =
          screenFor(NoteSide::Center, tapMovedTime, tapMovedPos + 2.0f);
      pushMouseMove(w, wider.x, wider.y);
      break;
    }
    case 36: {
      const Point wider =
          screenFor(NoteSide::Center, tapMovedTime, tapMovedPos + 2.0f);
      pushMouseButton(w, false, wider.x, wider.y);
      break;
    }
    case 37: {
      const auto *it = findIn(s.chart->notes, centerTapId);
      expect(it != nullptr && it->width >= 1.75f,
             "resized Center Tap width by dragging edge");
      if (it && it->width >= 1.75f) {
        checkedTapResized = true;
      }
      // LENGTHEN Right Hold tail from ~0.1875 to 0.25!
      if (const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId)) {
        const Point sp = screenFor(NoteSide::Right, subIt->time,
                                   subIt->position + subIt->width * 0.5f);
        pushMouseMove(w, sp.x, sp.y);
      }
      break;
    }
    case 38: {
      if (const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId)) {
        const Point sp = screenFor(NoteSide::Right, subIt->time,
                                   subIt->position + subIt->width * 0.5f);
        pushMouseButton(w, true, sp.x, sp.y);
      }
      break;
    }
    case 39: {
      if (const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId)) {
        const Point longer = screenFor(NoteSide::Right, 0.25,
                                       subIt->position + subIt->width * 0.5f);
        pushMouseMove(w, longer.x, longer.y);
      }
      break;
    }
    case 40: {
      if (const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId)) {
        const Point longer = screenFor(NoteSide::Right, 0.25,
                                       subIt->position + subIt->width * 0.5f);
        pushMouseButton(w, false, longer.x, longer.y);
      }
      break;
    }
    case 41: {
      const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId);
      expect(subIt != nullptr && std::abs(subIt->time - 0.25f) < 0.04f,
             "lengthened Right Hold tail by dragging Sub");
      if (subIt) {
        checkedHoldLengthened = true;
        // SHORTEN Right Hold tail from 0.25 down to 0.125!
        const Point sp = screenFor(NoteSide::Right, subIt->time,
                                   subIt->position + subIt->width * 0.5f);
        pushMouseMove(w, sp.x, sp.y);
      }
      break;
    }
    case 42: {
      if (const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId)) {
        const Point sp = screenFor(NoteSide::Right, subIt->time,
                                   subIt->position + subIt->width * 0.5f);
        pushMouseButton(w, true, sp.x, sp.y);
      }
      break;
    }
    case 43: {
      if (const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId)) {
        const Point shorter = screenFor(NoteSide::Right, 0.125,
                                        subIt->position + subIt->width * 0.5f);
        pushMouseMove(w, shorter.x, shorter.y);
      }
      break;
    }
    case 44: {
      if (const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId)) {
        const Point shorter = screenFor(NoteSide::Right, 0.125,
                                        subIt->position + subIt->width * 0.5f);
        pushMouseButton(w, false, shorter.x, shorter.y);
      }
      break;
    }
    case 45: {
      const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId);
      expect(subIt != nullptr && std::abs(subIt->time - 0.125f) < 0.04f,
             "shortened Right Hold tail by dragging Sub");
      if (subIt) {
        checkedHoldShortened = true;
      }
      pushKey(w, true, SDLK_LCTRL, SDL_SCANCODE_LCTRL, SDL_KMOD_LCTRL);
      pushKey(w, true, SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_LCTRL);
      break;
    }
    case 46:
      pushKey(w, false, SDLK_Z, SDL_SCANCODE_Z, SDL_KMOD_LCTRL);
      pushKey(w, false, SDLK_LCTRL, SDL_SCANCODE_LCTRL, SDL_KMOD_NONE);
      break;
    case 47: {
      const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId);
      expect(subIt != nullptr && std::abs(subIt->time - 0.25f) < 0.04f,
             "Ctrl+Z undid Hold tail shorten");
      pushKey(w, true, SDLK_LCTRL, SDL_SCANCODE_LCTRL, SDL_KMOD_LCTRL);
      pushKey(w, true, SDLK_Y, SDL_SCANCODE_Y, SDL_KMOD_LCTRL);
      break;
    }
    case 48:
      pushKey(w, false, SDLK_Y, SDL_SCANCODE_Y, SDL_KMOD_LCTRL);
      pushKey(w, false, SDLK_LCTRL, SDL_SCANCODE_LCTRL, SDL_KMOD_NONE);
      break;
    case 49: {
      const auto *subIt = findIn(s.chart->notesRight, rightHoldSubId);
      expect(subIt != nullptr && std::abs(subIt->time - 0.125f) < 0.04f,
             "Ctrl+Y redid Hold tail shorten");
      checkedUndoRedo = true;
      barBeforeWheel = s.playheadBar;
      pushMouseMove(w, s.playfield.cx(), s.playfield.cy());
      pushMouseWheel(w, 2.0f);
      break;
    }
    case 51:
      expect(s.playheadBar > barBeforeWheel + 0.05,
             "mouse wheel over playfield advances playhead cleanly");
      checkedWheelScrub = true;
      // Click overview scrub bar at 25% width!
      pushMouseMove(w, s.overviewBar.x0 + s.overviewBar.width() * 0.25f,
                    s.overviewBar.cy());
      pushMouseButton(w, true, s.overviewBar.x0 + s.overviewBar.width() * 0.25f,
                      s.overviewBar.cy());
      break;
    case 52:
      pushMouseButton(w, false,
                      s.overviewBar.x0 + s.overviewBar.width() * 0.25f,
                      s.overviewBar.cy());
      break;
    case 54:
      // 6.0s audio at 30 barPerMin + 0.5 offset => songEndBar = 3.5; 25% ~=
      // 0.875.
      expect(s.playheadBar > 0.5 && s.playheadBar < 1.5,
             "clicking overview scrub bar jumps playhead cleanly within song "
             "range");
      checkedOverviewScrub = true;
      // Click far right of overview bar and wheel forward to verify end clamp.
      pushMouseMove(w, s.overviewBar.x1 - 1.f, s.overviewBar.cy());
      pushMouseButton(w, true, s.overviewBar.x1 - 1.f, s.overviewBar.cy());
      break;
    case 55:
      pushMouseButton(w, false, s.overviewBar.x1 - 1.f, s.overviewBar.cy());
      break;
    case 56:
      pushMouseMove(w, s.playfield.cx(), s.playfield.cy());
      pushMouseWheel(w, 4.0f);
      break;
    case 58:
      expect(s.playheadBar >= 3.45 && s.playheadBar <= 3.501,
             "timeline clamps playhead to loaded song end bar");
      checkedSongEndClamp = true;
      // Reset back to bar 0.0 so the captured screenshot shows all 3 lanes!
      pushMouseMove(w, s.stopButton.cx(), s.stopButton.cy());
      pushMouseButton(w, true, s.stopButton.cx(), s.stopButton.cy());
      break;
    case 59:
      pushMouseButton(w, false, s.stopButton.cx(), s.stopButton.cy());
      break;
    case 60:
      if (s.ipcPort != 0 && !ipcClientThread.joinable()) {
        const std::uint16_t port = s.ipcPort;
        ipcClientThread = std::thread([&, port] {
          const auto openResp = postRpc(port, "editor.open",
                                        {{"cover", pathToUtf8(coverFile)},
                                         {"author", "McpArtist"},
                                         {"genre", "Drumstep"}});
          const auto stateResp = postRpc(port, "editor.get_state", {});
          if (openResp.contains("result") &&
              openResp["result"].value("ok", false) &&
              stateResp.contains("result") &&
              !stateResp["result"].value("coverPath", std::string{}).empty() &&
              stateResp["result"].value("author", std::string{}) ==
                  "McpArtist") {
            checkedLiveIpcOpen = true;
          }
          // Verify IPC seek clamps to song end and playback auto-pauses at EOF.
          const auto seekClamp = postRpc(port, "editor.seek", {{"bar", 99.0}});
          const double clampedBar =
              seekClamp.contains("result")
                  ? seekClamp["result"].value("playheadBar", -1.0)
                  : -1.0;
          postRpc(port, "editor.seek", {{"bar", 3.495}});
          postRpc(port, "editor.playback", {{"playing", true}});
          bool pausedAtEnd = false;
          for (int i = 0; i < 40; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            const auto st = postRpc(port, "editor.get_state", {});
            if (st.contains("result") && !st["result"].value("playing", true) &&
                st["result"].value("playheadBar", 0.0) >= 3.49 &&
                st["result"].value("playheadBar", 0.0) <= 3.501) {
              pausedAtEnd = true;
              break;
            }
          }
          if (clampedBar >= 3.49 && clampedBar <= 3.501 && pausedAtEnd) {
            checkedSongEndAutoPause = true;
          }
          postRpc(port, "editor.seek", {{"bar", 0.0}});
          const auto expResp = postRpc(port, "editor.export_song_zip",
                                       {{"out", pathToUtf8(exportZipFile)}});
          if (expResp.contains("result") &&
              expResp["result"].value("ok", false) &&
              std::filesystem::exists(exportZipFile)) {
            const auto zipBytes = platform::readFile(exportZipFile);
            const std::string_view zipView(
                reinterpret_cast<const char *>(zipBytes.data()),
                zipBytes.size());
            if (zipView.find("cover.png") != std::string_view::npos &&
                zipView.find("audio.wav") != std::string_view::npos) {
              checkedLiveIpcExport = true;
            }
          }
        });
      }
      break;
    default:
      break;
    }
  };

  const int code = runEditorGui(opts);
  if (ipcClientThread.joinable()) {
    ipcClientThread.join();
  }
  expect(code == 0,
         "editor GUI runs full interactive workflow and shuts down cleanly");
  expect(checkedLiveIpcOpen.load(),
         "verified live IPC editor.open attaches cover/author/genre");
  expect(checkedLiveIpcExport.load(),
         "verified live IPC export_song_zip bundles attached cover and audio");
  expect(checkedSongEndClamp, "verified playhead clamps to song end");
  expect(checkedSongEndAutoPause.load(),
         "verified playback auto-pauses at song end");
  expect(checkedPlayClick, "verified Play button click");
  expect(checkedSpacePause, "verified Space pause without focus conflict");
  expect(checkedStopReset, "verified Stop reset");
  expect(checkedLeadInNoTeleport, "verified pre-timeOffset playback");
  expect(checkedCenterTap, "verified Center Tap placement");
  expect(checkedLeftChain, "verified Left Chain placement");
  expect(checkedRightHold, "verified Right Hold placement");
  expect(checkedTapMoved, "verified note drag move");
  expect(checkedTapResized, "verified note edge width resize");
  expect(checkedHoldLengthened, "verified Hold tail lengthen");
  expect(checkedHoldShortened, "verified Hold tail shorten");
  expect(checkedUndoRedo, "verified Ctrl+Z / Ctrl+Y undo/redo");
  expect(checkedWheelScrub, "verified playfield mouse wheel scrub");
  expect(checkedOverviewScrub, "verified bottom overview bar scrub");

  const auto png = dnx::platform::readFile(pngFile);
  const std::uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  expect(png.size() > 1000 && std::memcmp(png.data(), sig, 8) == 0,
         "editor GUI renders non-empty window frame");
  std::filesystem::remove_all(tmpDir, ec);
  return 0;
}

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <dnx/editor/document.h>
#include <dnx/editor/serializer.h>
#include <dnx/game/playfield_renderer.h>
#include <dnx/game/session.h>
#include <dnx/playfield_assets.h>
#include <dnx/render/audio.h>
#include <dnx/render/device.h>
#include <dnx/render/font.h>
#include <dnx/resources.h>
#include "preview.h"

namespace dnx::editor {
namespace {

constexpr double twoPi = 6.28318530717958647692;

std::vector<float> makeSyntheticClick(int sampleRate, double freqHz,
                                      double decaySec, float amp) {
  const int frames =
      std::max(1, static_cast<int>(std::round(sampleRate * (decaySec * 5.0))));
  std::vector<float> stereo(static_cast<std::size_t>(frames) * 2u, 0.f);
  for (int i = 0; i < frames; ++i) {
    const double t = static_cast<double>(i) / sampleRate;
    const double env = (1.0 - std::exp(-t / 0.0004)) * std::exp(-t / decaySec);
    const float sample =
        static_cast<float>(amp * env *
                           (0.75 * std::sin(twoPi * freqHz * t) +
                            0.25 * std::sin(twoPi * freqHz * 2.1 * t)));
    stereo[static_cast<std::size_t>(i) * 2u] = sample;
    stereo[static_cast<std::size_t>(i) * 2u + 1u] = sample;
  }
  return stereo;
}

void mixInto(std::vector<float> &dst, std::size_t startFrame,
             std::span<const float> srcStereo, float gain) {
  const std::size_t dstFrames = dst.size() / 2u;
  const std::size_t srcFrames = srcStereo.size() / 2u;
  if (startFrame >= dstFrames) {
    return;
  }
  const std::size_t count = std::min(srcFrames, dstFrames - startFrame);
  for (std::size_t i = 0; i < count; ++i) {
    dst[(startFrame + i) * 2u] += srcStereo[i * 2u] * gain;
    dst[(startFrame + i) * 2u + 1u] += srcStereo[i * 2u + 1u] * gain;
  }
}

std::vector<float> decodeClipStereo(std::span<const std::uint8_t> encoded,
                                    int sampleRate) {
  auto device = render::AudioDevice::offline(sampleRate, 2);
  auto clip = device.decode(encoded, render::AudioDecode::Preload);
  const double dur = clip.duration();
  if (!(dur > 0.0)) {
    return {};
  }
  const auto frames =
      static_cast<std::size_t>(std::ceil(dur * sampleRate)) + 64u;
  std::vector<float> pcm(frames * 2u, 0.f);
  render::AudioTrack track(device, std::move(clip));
  track.play(false);
  device.mix(pcm);
  return pcm;
}

std::optional<render::Font> loadThemeFont(const Theme *theme, float size) {
  if (!theme) {
    return std::nullopt;
  }
  try {
    const auto &file = theme->file("fonts.text");
    auto raw = resources().read(file);
    auto bytes =
        std::make_shared<std::vector<std::uint8_t>>(raw.begin(), raw.end());
    auto font = render::Font::load(std::move(bytes), size);
    if (font.view().valid()) {
      return font;
    }
  } catch (const std::exception &) {
  }
  return std::nullopt;
}

void drawBorder(render::Canvas &canvas, render::Rect r, float t,
                render::Color c) {
  canvas.fillRect({r.x, r.y, r.w, t}, c);
  canvas.fillRect({r.x, r.y + r.h - t, r.w, t}, c);
  canvas.fillRect({r.x, r.y, t, r.h}, c);
  canvas.fillRect({r.x + r.w - t, r.y, t, r.h}, c);
}

} // namespace

double probeAudioDuration(std::span<const std::uint8_t> audioBytes) {
  if (audioBytes.empty()) {
    return 0.0;
  }
  auto device = render::AudioDevice::offline(48000, 2);
  auto clip = device.decode(audioBytes, render::AudioDecode::OnDemand);
  return clip.duration();
}

WaveformData decodeWaveform(std::span<const std::uint8_t> audioBytes,
                            int bucketsPerSecond) {
  if (audioBytes.empty()) {
    return {};
  }
  constexpr int rate = 8000;
  auto device = render::AudioDevice::offline(rate, 1);
  auto clip = device.decode(audioBytes, render::AudioDecode::OnDemand);
  const double duration = clip.duration();
  if (!(duration > 0.0)) {
    return {};
  }
  const auto frames = static_cast<std::size_t>(std::ceil(duration * rate));
  std::vector<float> mono(frames, 0.f);
  render::AudioTrack track(device, std::move(clip));
  track.play(false);
  device.mix(mono);
  return buildWaveform(mono, rate, 1, bucketsPerSecond);
}

RenderedImage renderPlayfieldPreview(const Chart &chart, const Theme &theme,
                                     const PlayfieldPreviewOptions &options) {
  if (options.width <= 0 || options.height <= 0) {
    throw std::invalid_argument("Preview dimensions must be positive");
  }

  std::vector<double> bars;
  if (options.fromBar && options.toBar) {
    if (*options.toBar < *options.fromBar || !(options.step > 0.0)) {
      throw std::invalid_argument("Invalid contact-sheet bar range or step");
    }
    constexpr std::size_t maxFrames = 64;
    for (double b = *options.fromBar;
         b <= *options.toBar + 1e-6 && bars.size() < maxFrames;
         b += options.step) {
      bars.push_back(b);
    }
    if (bars.empty()) {
      bars.push_back(*options.fromBar);
    }
  } else {
    bars.push_back(options.bar);
  }

  const int cols =
      bars.size() == 1 ? 1 : std::clamp(options.cols, 1, int(bars.size()));
  const int rows = (static_cast<int>(bars.size()) + cols - 1) / cols;
  const int cellW = options.width;
  const int cellH = options.height;

  auto device = render::Device::offscreen({cellW, cellH},
                                          {canvas::width, canvas::height});
  if (!device) {
    throw std::runtime_error("Failed to create offscreen render device");
  }

  auto prepared =
      prepareChart(chart, {false, NarrowMode::Off, JudgeMode::Default});
  game::PlayfieldRenderer playfield;
  playfield.prepare(prepared.chart, options.chordHighlight);

  ThemeLoader loader(*device, theme);
  PlayfieldAssets assets;
  assets.loadField(loader);
  assets.loadNotes(loader, playfield.needsChordTextures());
  assets.loadHits(loader);
  playfield.prepareHits(device->canvas(), prepared.chart, assets.visuals().hits,
                        ParticleDetail::More);

  game::Session session(std::move(prepared));
  game::StartInfo startInfo{};
  // Keep AutoPlay off during static frame capture so notes landing right on the
  // requested bar remain visible on the judgment line instead of disappearing.
  startInfo.autoplay.mode = AutoMode::Off;
  session.start(startInfo);
  session.setPlaying(true);

  const render::AnimationComposition emptyEnding{};
  const game::EndingClips noEndings{emptyEnding, emptyEnding, emptyEnding};

  const auto labelFont = loadThemeFont(&theme, 34.f);
  const game::PlayfieldOptions drawOpts{
      .scrollSpeed = options.scrollSpeed,
      .accel = false,
      .apFcIndicator = true,
      .showMeasureGuides = options.showMeasureGuides,
      .chainCenterPattern = options.chainCenterPattern,
      .particleDetail = ParticleDetail::More};

  const int sheetW = cols * cellW;
  const int sheetH = rows * cellH;
  std::vector<std::uint8_t> sheet(static_cast<std::size_t>(sheetW) *
                                      static_cast<std::size_t>(sheetH) * 4u,
                                  0);
  // Fill sheet with dark slate background for any unused trailing grid cells.
  for (std::size_t i = 0; i < sheet.size(); i += 4u) {
    sheet[i] = 10;
    sheet[i + 1] = 16;
    sheet[i + 2] = 24;
    sheet[i + 3] = 255;
  }

  for (std::size_t idx = 0; idx < bars.size(); ++idx) {
    const double bar = bars[idx];
    session.seek(bar);
    playfield.seek(session, options.scrollSpeed);

    device->beginFrame({0.04f, 0.06f, 0.09f, 1.f});
    playfield.draw(device->canvas(), session, assets.visuals(), noEndings,
                   drawOpts);

    if (labelFont && labelFont->view().valid()) {
      const auto stamp = chart.barPerMin > 0.f
                             ? std::format("bar {:.2f}  ({:.2f}s)", bar,
                                           audioSeconds(bar, chart))
                             : std::format("bar {:.2f}", bar);
      device->canvas().fillRect({24.f, 20.f, 410.f, 52.f},
                                {0.03f, 0.06f, 0.10f, 0.80f});
      device->canvas().text(
          {38.f, 28.f}, {stamp, labelFont->view(), {0.92f, 0.97f, 1.f, 1.f}});
    }

    const auto cellPixels = device->readPixels(0, 0, {cellW, cellH});
    const int col = static_cast<int>(idx) % cols;
    const int row = static_cast<int>(idx) / cols;
    for (int y = 0; y < cellH; ++y) {
      const std::size_t srcRow =
          static_cast<std::size_t>(y) * static_cast<std::size_t>(cellW) * 4u;
      const std::size_t dstRow = (static_cast<std::size_t>(row * cellH + y) *
                                      static_cast<std::size_t>(sheetW) +
                                  static_cast<std::size_t>(col * cellW)) *
                                 4u;
      std::copy_n(cellPixels.begin() + static_cast<std::ptrdiff_t>(srcRow),
                  static_cast<std::size_t>(cellW) * 4u,
                  sheet.begin() + static_cast<std::ptrdiff_t>(dstRow));
    }
  }

  // Draw crisp 2px separators between grid cells for multi-frame contact
  // sheets.
  if (bars.size() > 1) {
    for (int c = 1; c < cols; ++c) {
      const int x = c * cellW;
      for (int y = 0; y < sheetH; ++y) {
        for (int dx = 0; dx < 2 && x + dx < sheetW; ++dx) {
          const std::size_t p =
              (static_cast<std::size_t>(y) * static_cast<std::size_t>(sheetW) +
               static_cast<std::size_t>(x + dx)) *
              4u;
          sheet[p] = 70;
          sheet[p + 1] = 110;
          sheet[p + 2] = 130;
          sheet[p + 3] = 255;
        }
      }
    }
    for (int r = 1; r < rows; ++r) {
      const int y = r * cellH;
      for (int dy = 0; dy < 2 && y + dy < sheetH; ++dy) {
        for (int x = 0; x < sheetW; ++x) {
          const std::size_t p = (static_cast<std::size_t>(y + dy) *
                                     static_cast<std::size_t>(sheetW) +
                                 static_cast<std::size_t>(x)) *
                                4u;
          sheet[p] = 70;
          sheet[p + 1] = 110;
          sheet[p + 2] = 130;
          sheet[p + 3] = 255;
        }
      }
    }
  }

  return {sheetW, sheetH, static_cast<int>(bars.size()),
          encodePngRgba(sheet, sheetW, sheetH)};
}

RenderedImage renderTimelinePreview(const Chart &chart, const Theme *theme,
                                    const WaveformData *waveform,
                                    const TimelinePreviewOptions &options) {
  if (options.width <= 0 || options.height <= 0 ||
      !(options.toBar > options.fromBar)) {
    throw std::invalid_argument("Invalid timeline preview range or dimensions");
  }

  const int w = options.width;
  const int h = options.height;
  auto device = render::Device::offscreen({w, h}, {w, h});
  if (!device) {
    throw std::runtime_error("Failed to create offscreen timeline device");
  }

  const auto headerFont = loadThemeFont(theme, 20.f);
  const auto smallFont = loadThemeFont(theme, 14.f);

  device->beginFrame({0.045f, 0.065f, 0.095f, 1.f});
  auto &canvas = device->canvas();

  const float headerH = 54.f;
  const float footerPad = 24.f;
  const float rulerW = 92.f;
  const float waveW = (waveform && !waveform->empty()) ? 74.f : 0.f;
  const float gap = 14.f;
  const float marginX = 16.f;
  const float trackTop = headerH + 8.f;
  const float trackH =
      std::max(40.f, static_cast<float>(h) - trackTop - footerPad);
  const float lanesLeft = marginX + rulerW + (waveW > 0 ? waveW + gap : 0.f);
  const float lanesTotalW =
      std::max(120.f, static_cast<float>(w) - lanesLeft - marginX);
  const float sideW = (lanesTotalW - 2.f * gap) * 0.25f;
  const float centerW = (lanesTotalW - 2.f * gap) * 0.50f;

  const std::array<render::Rect, 3> laneRects{
      render::Rect{lanesLeft + sideW + gap, trackTop, centerW, trackH},
      render::Rect{lanesLeft, trackTop, sideW, trackH},
      render::Rect{lanesLeft + sideW + gap + centerW + gap, trackTop, sideW,
                   trackH}};

  // Header bar.
  canvas.fillRect({0.f, 0.f, static_cast<float>(w), headerH},
                  {0.03f, 0.05f, 0.08f, 1.f});
  canvas.fillRect({0.f, headerH - 1.f, static_cast<float>(w), 1.f},
                  {0.25f, 0.40f, 0.48f, 0.6f});
  if (headerFont && headerFont->view().valid()) {
    const auto title =
        std::format("{} [{} Lv.{}]  |  BPM {:.1f}  |  Bars {:.2f} - {:.2f}",
                    chart.songName, chart.difficulty, chart.level,
                    chart.barPerMin > 0.f ? chart.barPerMin * 4.f : chart.bpm,
                    options.fromBar, options.toBar);
    canvas.text({16.f, 14.f},
                {title, headerFont->view(), {0.93f, 0.97f, 0.99f, 1.f}});
  }

  // Time flows upward (bottom = fromBar, top = toBar), matching note fall.
  const double spanBars = options.toBar - options.fromBar;
  const auto yForBar = [&](double bar) {
    const double t = (bar - options.fromBar) / spanBars;
    return trackTop + trackH * static_cast<float>(1.0 - t);
  };

  // Optional audio waveform strip aligned to chart bars.
  if (waveW > 0.f && chart.barPerMin > 0.f) {
    const render::Rect wr{marginX + rulerW, trackTop, waveW, trackH};
    canvas.fillRect(wr, {0.03f, 0.05f, 0.08f, 1.f});
    const float midX = wr.x + wr.w * 0.5f;
    canvas.fillRect({midX, wr.y, 1.f, wr.h}, {0.20f, 0.34f, 0.42f, 0.5f});
    const int pixelRows = static_cast<int>(wr.h);
    for (int py = 0; py < pixelRows; ++py) {
      const double bar =
          options.fromBar +
          spanBars * (1.0 - (static_cast<double>(py) + 0.5) / wr.h);
      const double sec = audioSeconds(bar, chart);
      const auto peak = waveform->peakAtSeconds(sec);
      const float amp = std::clamp(
          std::max(std::abs(peak.min), std::abs(peak.max)), 0.f, 1.f);
      if (amp > 0.005f) {
        const float half = amp * (wr.w * 0.46f);
        canvas.fillRect({midX - half, wr.y + static_cast<float>(py),
                         std::max(1.f, half * 2.f), 1.f},
                        {0.28f, 0.72f, 0.80f, 0.75f});
      }
    }
    drawBorder(canvas, wr, 1.f, {0.20f, 0.32f, 0.40f, 0.6f});
  }

  // Draw lane backgrounds and 5-column vertical guide lines.
  const std::array<std::string, 3> laneTitles{
      "CENTER",
      std::format("LEFT ({}{})", regionTypeName(chart.leftRegion),
                  chart.laneHasMixedModes(NoteSide::Left) ? "*" : ""),
      std::format("RIGHT ({}{})", regionTypeName(chart.rightRegion),
                  chart.laneHasMixedModes(NoteSide::Right) ? "*" : "")};
  for (std::size_t s = 0; s < 3; ++s) {
    const auto &lr = laneRects[s];
    const NoteSide side = s == 0   ? NoteSide::Center
                          : s == 1 ? NoteSide::Left
                                   : NoteSide::Right;
    const bool disabled = !chart.laneEverActive(side);
    canvas.fillRect(lr, disabled ? render::Color{0.03f, 0.04f, 0.06f, 0.85f}
                                 : render::Color{0.06f, 0.09f, 0.13f, 1.f});
    for (int col = 1; col < 5; ++col) {
      const float gx = lr.x + lr.w * (static_cast<float>(col) / 5.f);
      canvas.fillRect({gx, lr.y, 1.f, lr.h}, {0.20f, 0.30f, 0.38f, 0.32f});
    }
    drawBorder(canvas, lr, 1.f, {0.28f, 0.42f, 0.50f, 0.65f});
    if (smallFont && smallFont->view().valid()) {
      canvas.text({lr.x + 8.f, lr.y + 6.f},
                  {laneTitles[s], smallFont->view(),
                   disabled ? render::Color{0.45f, 0.52f, 0.58f, 1.f}
                            : render::Color{0.62f, 0.84f, 0.90f, 1.f}});
    }
  }

  // Draw derived Mixer <-> Pad transition markers on Left / Right lanes.
  for (const auto side : {NoteSide::Left, NoteSide::Right}) {
    const auto &lr = laneRects[side == NoteSide::Left ? 1 : 2];
    for (const auto &sw : chart.sideSwitches(side)) {
      if (sw.switchBar < options.fromBar - 1e-6 ||
          sw.switchBar > options.toBar + 1e-6) {
        continue;
      }
      const float y = yForBar(sw.switchBar);
      const render::Color col = sw.toRegion == RegionType::Mixer
                                    ? render::Color{0.36f, 0.92f, 0.70f, 0.95f}
                                    : render::Color{0.72f, 0.56f, 0.98f, 0.95f};
      canvas.fillRect({lr.x, y - 1.5f, lr.w, 3.f}, col);
      if (smallFont && smallFont->view().valid()) {
        const auto tag = std::format("-> {}", regionTypeName(sw.toRegion));
        canvas.text({lr.x + 6.f, std::max(lr.y + 20.f, y - 16.f)},
                    {tag, smallFont->view(), col});
      }
    }
  }

  // Horizontal measure and subdivision grid lines.
  const int div = std::clamp(options.gridDiv, 1, 32);
  const int firstStep = static_cast<int>(std::floor(options.fromBar * div));
  const int lastStep = static_cast<int>(std::ceil(options.toBar * div));
  for (int step = firstStep; step <= lastStep; ++step) {
    const double bar = static_cast<double>(step) / div;
    if (bar < options.fromBar - 1e-6 || bar > options.toBar + 1e-6) {
      continue;
    }
    const float y = yForBar(bar);
    const bool isMeasure = (step % div == 0);
    const bool isBeat = !isMeasure && (div % 4 == 0) && (step % (div / 4) == 0);
    const render::Color lineColor =
        isMeasure ? render::Color{0.60f, 0.84f, 0.92f, 0.85f}
        : isBeat  ? render::Color{0.35f, 0.50f, 0.60f, 0.45f}
                  : render::Color{0.20f, 0.30f, 0.38f, 0.25f};
    const float thickness = isMeasure ? 2.f : 1.f;
    for (const auto &lr : laneRects) {
      canvas.fillRect({lr.x, y - thickness * 0.5f, lr.w, thickness}, lineColor);
    }
    if (isMeasure && smallFont && smallFont->view().valid()) {
      const int barNum = step / div;
      const auto label =
          chart.barPerMin > 0.f
              ? std::format("B{} {:.1f}s", barNum, audioSeconds(bar, chart))
              : std::format("B{}", barNum);
      canvas.text(
          {marginX, std::clamp(y - 9.f, trackTop, trackTop + trackH - 18.f)},
          {label, smallFont->view(), {0.72f, 0.84f, 0.90f, 1.f}});
    }
  }

  // Draw notes: Hold bodies first, then Tap/Chain/Hold/Sub caps.
  const auto noteBox = [&](const render::Rect &lr, const Note &note,
                           float noteH) {
    const float x0 = lr.x + std::clamp(note.position / 5.f, -0.1f, 1.0f) * lr.w;
    const float x1 =
        lr.x + std::clamp((note.position + note.width) / 5.f, 0.f, 1.1f) * lr.w;
    const float y = yForBar(note.time);
    return render::Rect{x0, y - noteH * 0.5f, std::max(6.f, x1 - x0), noteH};
  };

  for (const auto side : noteSides) {
    const auto &lr = laneRects[static_cast<std::size_t>(side)];
    const auto notes = notesFor(chart, side);
    auto clip = canvas.clip(lr);

    // Pass 1: Hold body rectangles.
    for (const auto &note : notes) {
      if (note.type != NoteType::Hold || note.subId == noNote) {
        continue;
      }
      const auto subIt = findNoteById(notes, note.subId);
      if (subIt == notes.end()) {
        continue;
      }
      if (subIt->time < options.fromBar || note.time > options.toBar) {
        continue;
      }
      const auto head = noteBox(lr, note, 12.f);
      const float yHead = yForBar(note.time);
      const float yTail = yForBar(subIt->time);
      const float topY = std::min(yHead, yTail);
      const float botY = std::max(yHead, yTail);
      canvas.fillRect({head.x + 2.f, topY, std::max(4.f, head.w - 4.f),
                       std::max(2.f, botY - topY)},
                      {0.16f, 0.62f, 0.72f, 0.55f});
      drawBorder(canvas,
                 {head.x + 2.f, topY, std::max(4.f, head.w - 4.f),
                  std::max(2.f, botY - topY)},
                 1.f, {0.42f, 0.90f, 0.95f, 0.85f});
    }

    // Pass 2: Note heads, chains, tails, and bars.
    for (const auto &note : notes) {
      if (note.time < options.fromBar - 0.05 ||
          note.time > options.toBar + 0.05) {
        continue;
      }
      if (note.type == NoteType::Bar) {
        const float y = yForBar(note.time);
        canvas.fillRect({lr.x, y - 1.f, lr.w, 2.f}, {0.95f, 0.98f, 1.f, 0.45f});
        continue;
      }
      const render::Color fill =
          note.type == NoteType::Tap ? render::Color{0.31f, 0.90f, 0.96f, 0.95f}
          : note.type == NoteType::Chain
              ? render::Color{1.00f, 0.85f, 0.42f, 0.95f}
          : note.type == NoteType::Hold
              ? render::Color{0.35f, 0.96f, 0.72f, 0.95f}
              : render::Color{0.58f, 0.92f, 0.98f, 0.85f};
      const float hPx = note.type == NoteType::Sub ? 8.f : 12.f;
      const auto box = noteBox(lr, note, hPx);
      canvas.fillRect(box, fill);
      drawBorder(canvas, box, 1.f, {0.04f, 0.10f, 0.14f, 0.9f});

      if (options.showNoteIds && smallFont && smallFont->view().valid()) {
        const auto idText = std::format("#{}", std::to_underlying(note.id));
        canvas.text({box.x + 3.f, box.y - 15.f},
                    {idText, smallFont->view(), {0.94f, 0.98f, 1.f, 0.92f}});
      }
    }
  }

  const auto rgba = device->readPixels(0, 0, {w, h});
  return {w, h, 1, encodePngRgba(rgba, w, h)};
}

RenderedAudio renderAudioPreview(const Chart &chart, const Theme *theme,
                                 std::span<const std::uint8_t> audioBytes,
                                 const AudioPreviewOptions &options) {
  if (!(chart.barPerMin > 0.f)) {
    throw std::invalid_argument("Chart barPerMin must be positive");
  }
  const double startBar = options.fromBar;
  const double endBar = options.toBar.value_or(std::max(
      startBar + 4.0, static_cast<double>(chart.lastNoteTime()) + 1.0));
  if (!(endBar > startBar)) {
    throw std::invalid_argument("Audio preview endBar must exceed startBar");
  }

  const double startSec = audioSeconds(startBar, chart);
  const double endSec = audioSeconds(endBar, chart);
  const double durationSec = endSec - startSec;
  const int sampleRate = std::clamp(options.sampleRate, 8000, 96000);
  const auto totalFrames =
      static_cast<std::size_t>(std::ceil(durationSec * sampleRate)) +
      static_cast<std::size_t>(sampleRate / 4);

  std::vector<float> mix(totalFrames * 2u, 0.f);

  // Mix music track if supplied.
  if (!audioBytes.empty() && options.musicVolume > 0.f) {
    auto device = render::AudioDevice::offline(sampleRate, 2);
    auto clip = device.decode(audioBytes, render::AudioDecode::Preload);
    const double clipDur = clip.duration();
    if (clipDur > 0.0 && endSec > 0.0 && startSec < clipDur) {
      render::AudioTrack track(device, std::move(clip));
      track.setVolume(options.musicVolume);
      const double seekSec = std::max(0.0, startSec);
      const double delaySec = std::max(0.0, -startSec);
      const auto startFrame =
          static_cast<std::size_t>(std::llround(delaySec * sampleRate));
      const double readableSec =
          std::min(clipDur - seekSec, durationSec - delaySec);
      if (readableSec > 0.0 && startFrame < totalFrames) {
        const auto musicFrames = std::min(
            totalFrames - startFrame,
            static_cast<std::size_t>(std::ceil(readableSec * sampleRate)));
        std::vector<float> musicBuf(musicFrames * 2u, 0.f);
        track.seek(seekSec);
        track.play(false);
        device.mix(musicBuf);
        mixInto(mix, startFrame, musicBuf, 1.f);
      }
    }
  }

  // Decode theme hitsounds (falling back to crisp synthetic ticks when absent).
  std::vector<float> tapSfx;
  std::vector<float> chainSfx;
  if (theme) {
    try {
      tapSfx = decodeClipStereo(
          resources().read(theme->file("audio.effects.hit.perfect")),
          sampleRate);
    } catch (const std::exception &) {
    }
    try {
      chainSfx = decodeClipStereo(
          resources().read(theme->file("audio.effects.chain.perfect")),
          sampleRate);
    } catch (const std::exception &) {
    }
  }
  if (tapSfx.empty()) {
    tapSfx = makeSyntheticClick(sampleRate, 1800.0, 0.012, 0.8f);
  }
  if (chainSfx.empty()) {
    chainSfx = makeSyntheticClick(sampleRate, 2900.0, 0.010, 0.7f);
  }

  // Overlay sample-accurate AutoPlay hitsounds for all judged notes in range.
  int hitCount = 0;
  if (options.sfxVolume > 0.f) {
    for (const auto side : noteSides) {
      if (!chart.laneEverActive(side)) {
        continue;
      }
      for (const auto &note : notesFor(chart, side)) {
        if (note.type == NoteType::Bar) {
          continue;
        }
        if (side != NoteSide::Center &&
            chart.regionAt(side, note.time) == RegionType::None) {
          continue;
        }
        if (note.time < startBar - 1e-6 || note.time > endBar + 1e-6) {
          continue;
        }
        const double relSec = audioSeconds(note.time, chart) - startSec;
        if (relSec < 0.0) {
          continue;
        }
        const auto frame =
            static_cast<std::size_t>(std::llround(relSec * sampleRate));
        const auto &sfx = note.type == NoteType::Chain ? chainSfx : tapSfx;
        mixInto(mix, frame, sfx, options.sfxVolume);
        ++hitCount;
      }
    }
  }

  // Optional beat metronome (4 beats per bar, accented on beat 1).
  if (options.metronome && options.metronomeVolume > 0.f) {
    const auto strongTick = makeSyntheticClick(sampleRate, 1200.0, 0.018, 0.9f);
    const auto weakTick = makeSyntheticClick(sampleRate, 840.0, 0.014, 0.5f);
    const int firstBeat = static_cast<int>(std::ceil(startBar * 4.0 - 1e-6));
    const int lastBeat = static_cast<int>(std::floor(endBar * 4.0 + 1e-6));
    for (int beat = firstBeat; beat <= lastBeat; ++beat) {
      const double bar = static_cast<double>(beat) / 4.0;
      const double relSec = audioSeconds(bar, chart) - startSec;
      if (relSec < 0.0) {
        continue;
      }
      const auto frame =
          static_cast<std::size_t>(std::llround(relSec * sampleRate));
      const bool strong = (beat % 4 == 0);
      mixInto(mix, frame, strong ? strongTick : weakTick,
              options.metronomeVolume);
    }
  }

  // Soft-limit to avoid harsh digital clipping on dense chords.
  float peak = 0.f;
  for (const float s : mix) {
    peak = std::max(peak, std::abs(s));
  }
  if (peak > 0.98f) {
    const float scale = 0.98f / peak;
    for (float &s : mix) {
      s *= scale;
    }
  }

  return {sampleRate, 2, static_cast<double>(totalFrames) / sampleRate,
          hitCount, encodeWav16(mix, sampleRate, 2)};
}

DecodedMonoPcm decodeMonoPcm(std::span<const std::uint8_t> audioBytes,
                             int targetSampleRate) {
  DecodedMonoPcm out;
  out.sampleRate = std::max(8000, targetSampleRate);
  if (audioBytes.empty()) {
    return out;
  }
  auto device = render::AudioDevice::offline(out.sampleRate, 1);
  auto clip = device.decode(audioBytes, render::AudioDecode::OnDemand);
  const double duration = clip.duration();
  if (!(duration > 0.0)) {
    return out;
  }
  out.durationSeconds = duration;
  const auto frames =
      static_cast<std::size_t>(std::ceil(duration * out.sampleRate)) + 64u;
  out.samples.assign(frames, 0.f);
  render::AudioTrack track(device, std::move(clip));
  track.play(false);
  device.mix(out.samples);
  return out;
}

RenderedImage
renderSpectrogramPreview(std::span<const std::uint8_t> audioBytes,
                         const Chart *chart,
                         const SpectrogramPreviewOptions &options) {
  const int w = std::clamp(options.width, 320, 4096);
  const int h = std::clamp(options.height, 200, 2160);
  const double bpmBar =
      (chart && chart->barPerMin > 0.f) ? chart->barPerMin : options.barPerMin;
  const double offset = chart ? chart->timeOffset : options.timeOffset;
  if (!(bpmBar > 0.0) || !(options.toBar > options.fromBar)) {
    throw std::invalid_argument("Invalid spectrogram bar range or barPerMin");
  }

  const auto pcm = decodeMonoPcm(audioBytes, 22050);
  if (pcm.samples.empty()) {
    throw std::runtime_error("Audio buffer is empty or failed to decode");
  }

  const double fromSec = (options.fromBar - offset) * 60.0 / bpmBar;
  const double toSec = (options.toBar - offset) * 60.0 / bpmBar;

  std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * h * 4u, 0);
  const auto blendPixel = [&](int x, int y, std::uint8_t r, std::uint8_t g,
                              std::uint8_t b, std::uint8_t a) {
    if (x < 0 || x >= w || y < 0 || y >= h || a == 0) {
      return;
    }
    const std::size_t idx =
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
         static_cast<std::size_t>(x)) *
        4u;
    if (a == 255) {
      rgba[idx] = r;
      rgba[idx + 1] = g;
      rgba[idx + 2] = b;
      rgba[idx + 3] = 255;
      return;
    }
    const float alpha = a / 255.f;
    const float inv = 1.f - alpha;
    rgba[idx] = static_cast<std::uint8_t>(r * alpha + rgba[idx] * inv);
    rgba[idx + 1] = static_cast<std::uint8_t>(g * alpha + rgba[idx + 1] * inv);
    rgba[idx + 2] = static_cast<std::uint8_t>(b * alpha + rgba[idx + 2] * inv);
    rgba[idx + 3] = 255;
  };
  const auto fillRect = [&](int x0, int y0, int x1, int y1, std::uint8_t r,
                            std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    const int cx0 = std::clamp(x0, 0, w);
    const int cy0 = std::clamp(y0, 0, h);
    const int cx1 = std::clamp(x1, 0, w);
    const int cy1 = std::clamp(y1, 0, h);
    for (int y = cy0; y < cy1; ++y) {
      for (int x = cx0; x < cx1; ++x) {
        blendPixel(x, y, r, g, b, a);
      }
    }
  };

  // Dark slate backdrop.
  fillRect(0, 0, w, h, 10, 15, 23, 255);

  const int padX = 20;
  const int padTop = 18;
  const int padBot = 16;
  const int plotX0 = padX;
  const int plotX1 = w - padX;
  const int plotW = std::max(1, plotX1 - plotX0);
  const int totalH = std::max(1, h - padTop - padBot);
  const int specY0 = padTop;
  const int specH = chart ? static_cast<int>(totalH * 0.66) : totalH;
  const int specY1 = specY0 + specH;

  // Compute & render log-frequency spectrogram heatmap.
  const int specRows = std::clamp(specH, 32, 256);
  const auto grid = computeSpectrogram(pcm.samples, pcm.sampleRate, fromSec,
                                       toSec, plotW, specRows);
  for (int py = 0; py < specH; ++py) {
    const int r = std::clamp(
        specRows - 1 - (py * specRows) / std::max(1, specH), 0, specRows - 1);
    for (int px = 0; px < plotW; ++px) {
      const float v = grid.values[static_cast<std::size_t>(r) * grid.cols + px];
      std::uint8_t cr = 12, cg = 18, cb = 28;
      if (v < 0.35f) {
        const float t = v / 0.35f;
        cr = static_cast<std::uint8_t>(12 + t * 14);
        cg = static_cast<std::uint8_t>(18 + t * 72);
        cb = static_cast<std::uint8_t>(28 + t * 98);
      } else if (v < 0.72f) {
        const float t = (v - 0.35f) / 0.37f;
        cr = static_cast<std::uint8_t>(26 + t * 204);
        cg = static_cast<std::uint8_t>(90 + t * 105);
        cb = static_cast<std::uint8_t>(126 - t * 66);
      } else {
        const float t = (v - 0.72f) / 0.28f;
        cr = static_cast<std::uint8_t>(230 + t * 25);
        cg = static_cast<std::uint8_t>(195 + t * 58);
        cb = static_cast<std::uint8_t>(60 + t * 175);
      }
      blendPixel(plotX0 + px, specY0 + py, cr, cg, cb, 255);
    }
  }

  const auto xForBar = [&](double bar) {
    const double frac = (bar - options.fromBar) /
                        std::max(1e-6, options.toBar - options.fromBar);
    return plotX0 + static_cast<int>(std::llround(frac * plotW));
  };

  // Vertical measure & beat grid lines across spectrogram and lanes.
  const int div = std::clamp(options.gridDiv, 1, 32);
  const int s0 = static_cast<int>(std::ceil(options.fromBar * div - 1e-6));
  const int s1 = static_cast<int>(std::floor(options.toBar * div + 1e-6));
  for (int s = s0; s <= s1; ++s) {
    const double bar = static_cast<double>(s) / div;
    const int x = xForBar(bar);
    const bool isBar = (s % div == 0);
    const bool isBeat = !isBar && (div % 4 == 0) && (s % (div / 4) == 0);
    const std::uint8_t a = isBar ? 190 : isBeat ? 105 : 48;
    const int thick = isBar ? 2 : 1;
    fillRect(x, specY0, x + thick, h - padBot, 210, 238, 255, a);
  }

  // Extract and draw onset pins + sustain bars on top of spectrogram.
  OnsetExtractOptions onsetOpts;
  onsetOpts.barPerMin = bpmBar;
  onsetOpts.timeOffset = offset;
  onsetOpts.fromBar = options.fromBar;
  onsetOpts.toBar = options.toBar;
  onsetOpts.gridDiv = div;
  onsetOpts.band = options.band;
  onsetOpts.sensitivity = options.sensitivity;
  const auto onsets = extractOnsets(pcm.samples, pcm.sampleRate, onsetOpts);

  for (const auto &ev : onsets.events) {
    const int x = xForBar(ev.bar);
    std::uint8_t r = 80, g = 230, b = 250;
    int pinY = specY0 + specH / 2;
    if (ev.dominantBand == FrequencyBand::Low) {
      r = 255;
      g = 110;
      b = 96;
      pinY = specY1 - specH / 6;
    } else if (ev.dominantBand == FrequencyBand::High) {
      r = 255;
      g = 228;
      b = 96;
      pinY = specY0 + specH / 6;
    }
    const int barH = std::max(8, static_cast<int>(ev.strength * 28.f));
    fillRect(x - 1, specY0, x + 1, specY1, r, g, b, 115);
    fillRect(x - 3, pinY - barH / 2, x + 4, pinY + barH / 2, r, g, b, 235);
    if (ev.suggestHold && ev.sustainBars > 0.05) {
      const int xEnd = std::min(plotX1, xForBar(ev.bar + ev.sustainBars));
      fillRect(x, pinY - 3, xEnd, pinY + 3, r, g, b, 165);
    }
  }

  // Spectrogram border.
  fillRect(plotX0, specY0, plotX1, specY0 + 1, 90, 145, 175, 220);
  fillRect(plotX0, specY1 - 1, plotX1, specY1, 90, 145, 175, 220);

  // Optional 3-lane chart alignment strip below spectrogram.
  if (chart) {
    const int lanesY0 = specY1 + 10;
    const int lanesY1 = h - padBot;
    const int lanesH = std::max(24, lanesY1 - lanesY0);
    const int rowH = std::max(8, lanesH / 3);
    // Rows from top to bottom: Left (0), Center (1), Right (2).
    const std::array<NoteSide, 3> order{NoteSide::Left, NoteSide::Center,
                                        NoteSide::Right};
    for (int ri = 0; ri < 3; ++ri) {
      const int ry0 = lanesY0 + ri * rowH;
      const int ry1 = ri == 2 ? lanesY1 : (ry0 + rowH - 2);
      fillRect(plotX0, ry0, plotX1, ry1, 14, 22, 33, 255);
      fillRect(plotX0, ry0, plotX1, ry0 + 1, 55, 86, 108, 180);

      const NoteSide side = order[static_cast<std::size_t>(ri)];
      const auto notes = notesFor(*chart, side);
      for (const auto &n : notes) {
        if (n.type == NoteType::Bar) {
          continue;
        }
        if (n.type == NoteType::Hold && n.subId != noNote) {
          const auto subIt = findNoteById(notes, n.subId);
          if (subIt != notes.end() && subIt->time >= options.fromBar &&
              n.time <= options.toBar) {
            const int x0 = std::max(plotX0, xForBar(n.time));
            const int x1 = std::min(plotX1, xForBar(subIt->time));
            const float posFrac = std::clamp(n.position / 5.f, 0.f, 0.85f);
            const int ny0 =
                ry0 + 3 +
                static_cast<int>((1.f - posFrac) * std::max(4, ry1 - ry0 - 10));
            fillRect(x0, ny0 - 3, std::max(x0 + 4, x1), ny0 + 3, 72, 232, 168,
                     195);
          }
        }
        if (n.time < options.fromBar || n.time > options.toBar) {
          continue;
        }
        const int x = xForBar(n.time);
        const float posFrac = std::clamp(n.position / 5.f, 0.f, 0.85f);
        const int ny =
            ry0 + 4 +
            static_cast<int>((1.f - posFrac) * std::max(4, ry1 - ry0 - 10));
        std::uint8_t nr = 78, ng = 228, nb = 246;
        if (n.type == NoteType::Chain) {
          nr = 255;
          ng = 214;
          nb = 98;
        } else if (n.type == NoteType::Hold || n.type == NoteType::Sub) {
          nr = 84;
          ng = 240;
          nb = 178;
        }
        fillRect(x - 3, ny - 4, x + 4, ny + 4, nr, ng, nb, 245);
      }
    }
  }

  return {w, h, 1, encodePngRgba(rgba, w, h)};
}

} // namespace dnx::editor

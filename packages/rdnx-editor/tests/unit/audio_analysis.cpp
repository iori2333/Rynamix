#include <cmath>
#include <numbers>
#include <vector>

#include <dnx/editor/audio_analysis.h>
#include <dnx/tests/test.h>

namespace {

using namespace dnx::editor;

void addToneBurst(std::vector<float> &buf, int sr, double startSec,
                  double durSec, double freqHz, float amp,
                  bool percussive = false) {
  const auto i0 = static_cast<std::size_t>(std::max(0.0, startSec * sr));
  const auto count = static_cast<std::size_t>(std::max(0.0, durSec * sr));
  for (std::size_t i = 0; i < count && i0 + i < buf.size(); ++i) {
    const double t = static_cast<double>(i) / sr;
    const double env =
        percussive ? std::exp(-t / std::max(0.005, durSec * 0.25))
                   : std::min(1.0, t / 0.006) *
                         std::min(1.0, std::max(0.0, (durSec - t) / 0.015));
    buf[i0 + i] += static_cast<float>(
        amp * env * std::sin(2.0 * std::numbers::pi * freqHz * t));
  }
}

} // namespace

int testMain() {
  constexpr int sr = 22050;

  // 1. Tempo & phase estimation on a 128 BPM click track starting at t=0.25s.
  {
    const double bpm = 128.0;
    const double beatSec = 60.0 / bpm;
    std::vector<float> pcm(static_cast<std::size_t>(sr * 12), 0.f);
    for (int k = 0; k < 24; ++k) {
      const double t = 0.25 + k * beatSec;
      addToneBurst(pcm, sr, t, 0.07, (k % 4 == 0) ? 90.0 : 440.0,
                   (k % 4 == 0) ? 0.9f : 0.65f, true);
    }
    const auto est = estimateTempo(pcm, sr);
    expect(!est.candidates.empty(), "tempo estimator produces candidates");
    const bool matchesBpm = std::abs(est.primaryBpm - bpm) < 2.0 ||
                            std::abs(est.primaryBpm - bpm * 0.5) < 1.5 ||
                            std::abs(est.primaryBpm - bpm * 2.0) < 3.0;
    expect(matchesBpm, "estimated tempo matches 128 BPM click track");
    expect(std::abs(est.primaryBarPerMin - est.primaryBpm / 4.0) < 1e-4,
           "barPerMin equals bpm / 4");
  }

  // 2. Multi-band onset classification (Low 80Hz, Mid 600Hz, High 5000Hz).
  {
    std::vector<float> pcm(static_cast<std::size_t>(sr * 3), 0.f);
    addToneBurst(pcm, sr, 0.50, 0.12, 80.0, 0.85f, true);
    addToneBurst(pcm, sr, 1.10, 0.12, 600.0, 0.85f, true);
    addToneBurst(pcm, sr, 1.70, 0.10, 5000.0, 0.85f, true);

    OnsetExtractOptions opts;
    opts.barPerMin = 30.0; // 120 BPM => 1 bar = 2s
    opts.sensitivity = 0.6f;
    const auto rep = extractOnsets(pcm, sr, opts);
    expect(rep.events.size() == 3, "detected all 3 multi-band onsets");
    if (rep.events.size() == 3) {
      expect(std::abs(rep.events[0].seconds - 0.50) < 0.035 &&
                 rep.events[0].dominantBand == FrequencyBand::Low,
             "80 Hz burst classified as Low band");
      expect(std::abs(rep.events[1].seconds - 1.10) < 0.035 &&
                 rep.events[1].dominantBand == FrequencyBand::Mid,
             "600 Hz burst classified as Mid band");
      expect(std::abs(rep.events[2].seconds - 1.70) < 0.035 &&
                 rep.events[2].dominantBand == FrequencyBand::High,
             "5000 Hz burst classified as High band");
    }
  }

  // 3. Ascending melody pitch contour + short tap vs long hold sustain.
  {
    std::vector<float> pcm(static_cast<std::size_t>(sr * 5), 0.f);
    // C4 (60), E4 (64), G4 (67), C5 (72) — last one sustained for 0.9s.
    addToneBurst(pcm, sr, 0.40, 0.14, 261.63, 0.7f, false);
    addToneBurst(pcm, sr, 1.20, 0.14, 329.63, 0.7f, false);
    addToneBurst(pcm, sr, 2.00, 0.14, 392.00, 0.7f, false);
    addToneBurst(pcm, sr, 2.80, 0.90, 523.25, 0.7f, false);

    OnsetExtractOptions opts;
    opts.barPerMin = 30.0;
    opts.sensitivity = 0.6f;
    const auto rep = extractOnsets(pcm, sr, opts);
    expect(rep.events.size() == 4, "detected all 4 melodic notes");
    if (rep.events.size() == 4) {
      expect(std::abs(rep.events[0].midiNote - 60) <= 1, "C4 pitch ~MIDI 60");
      expect(std::abs(rep.events[1].midiNote - 64) <= 1 &&
                 rep.events[1].contour == "up",
             "E4 pitch ~MIDI 64 with upward contour");
      expect(std::abs(rep.events[2].midiNote - 67) <= 1 &&
                 rep.events[2].contour == "up",
             "G4 pitch ~MIDI 67 with upward contour");
      expect(std::abs(rep.events[3].midiNote - 72) <= 1 &&
                 rep.events[3].contour == "up",
             "C5 pitch ~MIDI 72 with upward contour");
      expect(!rep.events[0].suggestHold, "short 140ms tone is not a Hold");
      expect(rep.events[3].suggestHold && rep.events[3].sustainSeconds >= 0.5,
             "sustained 900ms tone suggests Hold");
    }
  }

  // 4. Section energy profiling (quiet 6 bars -> loud 6 bars).
  {
    // 120 BPM => 1 bar = 2.0s => 12 bars = 24s.
    std::vector<float> pcm(static_cast<std::size_t>(sr * 24), 0.f);
    for (int b = 0; b < 6; ++b) {
      addToneBurst(pcm, sr, b * 2.0 + 0.1, 0.4, 300.0, 0.08f, false);
    }
    for (int b = 6; b < 12; ++b) {
      for (int q = 0; q < 4; ++q) {
        addToneBurst(pcm, sr, b * 2.0 + q * 0.5, 0.35, 110.0, 0.85f, false);
        addToneBurst(pcm, sr, b * 2.0 + q * 0.5, 0.15, 3200.0, 0.55f, true);
      }
    }
    const auto sec = analyzeSections(pcm, sr, 30.0, 0.0);
    expect(sec.bars.size() >= 12, "section analyzer profiles all 12 bars");
    expect(sec.sections.size() >= 2,
           "detects structural transition from quiet to loud");
    expect(sec.sections.front().intensity == "quiet",
           "opening section labeled quiet");
    expect(sec.sections.back().avgEnergy > sec.sections.front().avgEnergy * 3.f,
           "loud section has much higher average energy");
  }

  // 5. Spectrogram computation bounds & JSON serialization.
  {
    std::vector<float> pcm(static_cast<std::size_t>(sr * 2), 0.f);
    addToneBurst(pcm, sr, 0.2, 1.5, 1000.0, 0.7f, false);
    const auto spec = computeSpectrogram(pcm, sr, 0.0, 2.0, 64, 32);
    expect(spec.cols == 64 && spec.rows == 32 &&
               spec.values.size() == 64u * 32u,
           "spectrogram computes requested grid dimensions");
    float maxV = 0.f;
    for (const float v : spec.values) {
      expect(v >= 0.f && v <= 1.f, "spectrogram values normalized to [0,1]");
      maxV = std::max(maxV, v);
    }
    expect(maxV > 0.9f, "spectrogram has strong peak for 1kHz tone");
  }

  return 0;
}

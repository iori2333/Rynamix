#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <dnx/game/model.h>

namespace dnx::editor {

enum class FrequencyBand { All, Low, Mid, High };

std::string_view bandName(FrequencyBand band);
std::optional<FrequencyBand> parseBandName(std::string_view name);

struct TempoCandidate {
  double bpm = 120.0;
  double barPerMin = 30.0;
  double confidence = 0.0;          // Normalized 0..1 relative to top candidate
  double firstBeatSeconds = 0.0;    // Phase offset in [0, beatSeconds)
  double suggestedTimeOffset = 0.0; // Rynamix chart timeOffset placing bar 0 at
                                    // firstBeatSeconds
};

struct TempoEstimate {
  double durationSeconds = 0.0;
  double primaryBpm = 120.0;
  double primaryBarPerMin = 30.0;
  double suggestedTimeOffset = 0.0;
  std::vector<TempoCandidate> candidates;
};

struct TempoOptions {
  double minBpm = 65.0;
  double maxBpm = 220.0;
  int maxCandidates = 5;
};

struct OnsetEvent {
  double seconds = 0.0;
  double bar = 0.0;
  double nearestGridBar = 0.0;
  double snapErrorMs = 0.0;
  float strength = 0.f; // Normalized 0..1
  FrequencyBand dominantBand = FrequencyBand::Mid;
  double sustainSeconds = 0.0;
  double sustainBars = 0.0;
  bool suggestHold = false;
  float pitchHz = 0.f;
  int midiNote = -1;               // -1 when unpitched / percussive
  float pitchConfidence = 0.f;     // 0..1
  std::string contour = "unknown"; // "up", "down", "same", "unknown"
};

struct OnsetExtractOptions {
  double barPerMin = 30.0;
  double timeOffset = 0.0;
  std::optional<double> fromBar;
  std::optional<double> toBar;
  int gridDiv = 16;
  FrequencyBand band = FrequencyBand::All;
  float sensitivity = 0.55f; // 0..1 (higher => more sensitive)
  double minIntervalMs = 55.0;
  int maxEvents = 1000;
};

struct OnsetReport {
  double durationSeconds = 0.0;
  double barPerMin = 30.0;
  double timeOffset = 0.0;
  int gridDiv = 16;
  FrequencyBand band = FrequencyBand::All;
  double fromBar = 0.0;
  double toBar = 0.0;
  std::vector<OnsetEvent> events;
};

struct BarEnergyProfile {
  int bar = 0;
  double startSeconds = 0.0;
  float rms = 0.f;       // Normalized 0..1 against song peak
  float lowRatio = 0.f;  // 20..160 Hz share
  float midRatio = 0.f;  // 160..2000 Hz share
  float highRatio = 0.f; // 2000..10000 Hz share
  float spectralCentroidHz = 0.f;
  int onsetCount = 0;
};

struct SongSection {
  int startBar = 0;
  int endBar = 0; // Exclusive
  double startSeconds = 0.0;
  double endSeconds = 0.0;
  float avgEnergy = 0.f;
  float avgOnsetDensity = 0.f; // Onsets per bar
  std::string intensity;       // "quiet", "medium", "high", "peak"
};

struct SectionReport {
  double durationSeconds = 0.0;
  double barPerMin = 30.0;
  double timeOffset = 0.0;
  int totalBars = 0;
  std::vector<SongSection> sections;
  std::vector<BarEnergyProfile> bars;
};

struct SpectrogramGrid {
  int cols = 0;
  int rows = 0; // row 0 = lowest freq, rows-1 = highest freq
  double fromSeconds = 0.0;
  double toSeconds = 0.0;
  float minFreqHz = 50.f;
  float maxFreqHz = 10000.f;
  std::vector<float> values; // Row-major [row * cols + col], 0..1
};

// Pure DSP analysis functions operating on mono float PCM (-1..1).
TempoEstimate estimateTempo(std::span<const float> mono, int sampleRate,
                            const TempoOptions &options = {});

OnsetReport extractOnsets(std::span<const float> mono, int sampleRate,
                          const OnsetExtractOptions &options = {});

SectionReport analyzeSections(std::span<const float> mono, int sampleRate,
                              double barPerMin, double timeOffset);

SpectrogramGrid computeSpectrogram(std::span<const float> mono, int sampleRate,
                                   double fromSeconds, double toSeconds,
                                   int cols, int rows);

nlohmann::json toJson(const TempoEstimate &report);
nlohmann::json toJson(const OnsetReport &report);
nlohmann::json toJson(const SectionReport &report);

} // namespace dnx::editor

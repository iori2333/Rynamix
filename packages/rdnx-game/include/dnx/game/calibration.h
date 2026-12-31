#pragma once

#include <optional>
#include <vector>

namespace dnx::game {

struct CalibrationSpec {
  double bpm = 120.0;
  int beatsPerBar = 4;
  int bars = 4;
  double targetPhaseSeconds = 0.0;
  double maxTapErrorSeconds = 0.35;
  double minTapIntervalSeconds = 0.8;
  int targetSamples = 8;
  int minSamples = 4;
  int minOffsetMs = -300;
  int maxOffsetMs = 300;

  double beatSeconds() const { return 60.0 / bpm; }
  double barSeconds() const { return beatSeconds() * beatsPerBar; }
  double loopSeconds() const { return barSeconds() * bars; }
};

struct CalibrationBeat {
  int beatIndex = 0;       // 0..beatsPerBar-1 (0 = strong beat / downbeat)
  double beatProgress = 0; // [0, 1) within the current beat
  double barProgress = 0;  // [0, 1) within the current bar
};

enum class TapOutcome { Accepted, OffBeat, TooSoon, Completed };

struct CalibrationTap {
  TapOutcome outcome = TapOutcome::OffBeat;
  int deltaMs = 0;
};

class OffsetCalibrator {
public:
  explicit OffsetCalibrator(CalibrationSpec spec = {});
  void reset();
  CalibrationTap recordTap(double audioSeconds, double monotonicSeconds);
  CalibrationBeat beatAt(double audioSeconds) const;
  const CalibrationSpec &spec() const { return spec_; }
  const std::vector<double> &samples() const { return samples_; }
  int sampleCount() const { return static_cast<int>(samples_.size()); }
  bool ready() const { return sampleCount() >= spec_.minSamples; }
  bool complete() const { return sampleCount() >= spec_.targetSamples; }
  std::optional<int> recommendedOffsetMs() const;

private:
  double signedErrorSeconds(double audioSeconds) const;
  CalibrationSpec spec_;
  std::vector<double> samples_;
  std::optional<double> lastAcceptedMonotonic_;
};

} // namespace dnx::game

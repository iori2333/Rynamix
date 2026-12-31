#include <algorithm>
#include <cmath>
#include <numeric>

#include <dnx/game/calibration.h>

namespace dnx::game {

OffsetCalibrator::OffsetCalibrator(CalibrationSpec spec) : spec_(spec) {}

void OffsetCalibrator::reset() {
  samples_.clear();
  lastAcceptedMonotonic_.reset();
}

double OffsetCalibrator::signedErrorSeconds(double audioSeconds) const {
  const double period = spec_.barSeconds();
  if (!(period > 0) || !std::isfinite(audioSeconds)) {
    return 0;
  }
  double phase = std::fmod(audioSeconds - spec_.targetPhaseSeconds, period);
  if (phase < 0) {
    phase += period;
  }
  return phase >= period * 0.5 ? phase - period : phase;
}

CalibrationBeat OffsetCalibrator::beatAt(double audioSeconds) const {
  const double barSec = spec_.barSeconds();
  const double beatSec = spec_.beatSeconds();
  if (!(barSec > 0) || !(beatSec > 0) || !std::isfinite(audioSeconds)) {
    return {};
  }
  double inBar = std::fmod(audioSeconds - spec_.targetPhaseSeconds, barSec);
  if (inBar < 0) {
    inBar += barSec;
  }
  const int beat = std::clamp(static_cast<int>(std::floor(inBar / beatSec)), 0,
                              spec_.beatsPerBar - 1);
  const double beatProgress =
      std::clamp((inBar - beat * beatSec) / beatSec, 0.0, 1.0);
  return {beat, beatProgress, std::clamp(inBar / barSec, 0.0, 1.0)};
}

CalibrationTap OffsetCalibrator::recordTap(double audioSeconds,
                                           double monotonicSeconds) {
  const double errorSec = signedErrorSeconds(audioSeconds);
  const int deltaMs = static_cast<int>(std::lround(errorSec * 1000.0));
  if (complete()) {
    return {TapOutcome::Completed, deltaMs};
  }
  if (std::abs(errorSec) > spec_.maxTapErrorSeconds) {
    return {TapOutcome::OffBeat, deltaMs};
  }
  if (lastAcceptedMonotonic_ && monotonicSeconds - *lastAcceptedMonotonic_ <
                                    spec_.minTapIntervalSeconds) {
    return {TapOutcome::TooSoon, deltaMs};
  }
  samples_.push_back(errorSec);
  lastAcceptedMonotonic_ = monotonicSeconds;
  return {TapOutcome::Accepted, deltaMs};
}

std::optional<int> OffsetCalibrator::recommendedOffsetMs() const {
  if (samples_.empty()) {
    return std::nullopt;
  }
  std::vector<double> sorted = samples_;
  std::ranges::sort(sorted);
  const std::size_t trim = sorted.size() / 4;
  const auto first = sorted.begin() + static_cast<std::ptrdiff_t>(trim);
  const auto last = sorted.end() - static_cast<std::ptrdiff_t>(trim);
  const auto count = static_cast<double>(last - first);
  const double meanSec = std::accumulate(first, last, 0.0) / count;
  const int ms = static_cast<int>(std::lround(meanSec * 1000.0));
  return std::clamp(ms, spec_.minOffsetMs, spec_.maxOffsetMs);
}

} // namespace dnx::game

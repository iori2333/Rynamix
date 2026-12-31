#pragma once

#include <span>
#include <vector>

namespace dnx::editor {

struct WaveformPeak {
  float min = 0;
  float max = 0;
};

struct WaveformData {
  int sampleRate = 0;
  int samplesPerBucket = 0;
  double durationSeconds = 0;
  std::vector<WaveformPeak> buckets;

  bool empty() const { return buckets.empty(); }
  WaveformPeak peakAtSeconds(double seconds) const;
};

// Reduces interleaved PCM audio into compact min/max buckets (default ~200
// buckets/sec) for fast timeline waveform drawing.
WaveformData buildWaveform(std::span<const float> interleaved, int sampleRate,
                           int channels, int bucketsPerSecond = 200);

} // namespace dnx::editor

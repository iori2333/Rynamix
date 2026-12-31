#include <algorithm>
#include <cmath>

#include <dnx/editor/waveform.h>

namespace dnx::editor {

WaveformPeak WaveformData::peakAtSeconds(double seconds) const {
  if (buckets.empty() || sampleRate <= 0 || samplesPerBucket <= 0 ||
      seconds < 0.0) {
    return {};
  }
  const double bucketRate =
      static_cast<double>(sampleRate) / static_cast<double>(samplesPerBucket);
  const auto index = static_cast<std::size_t>(std::floor(seconds * bucketRate));
  if (index >= buckets.size()) {
    return {};
  }
  return buckets[index];
}

WaveformData buildWaveform(std::span<const float> interleaved, int sampleRate,
                           int channels, int bucketsPerSecond) {
  WaveformData out;
  if (interleaved.empty() || sampleRate <= 0 || channels <= 0 ||
      bucketsPerSecond <= 0) {
    return out;
  }
  const std::size_t frames =
      interleaved.size() / static_cast<std::size_t>(channels);
  if (frames == 0) {
    return out;
  }

  out.sampleRate = sampleRate;
  out.samplesPerBucket = std::max(1, sampleRate / bucketsPerSecond);
  out.durationSeconds = static_cast<double>(frames) / sampleRate;

  const auto bucketStep = static_cast<std::size_t>(out.samplesPerBucket);
  const std::size_t bucketCount = (frames + bucketStep - 1) / bucketStep;
  out.buckets.reserve(bucketCount);

  for (std::size_t start = 0; start < frames; start += bucketStep) {
    const std::size_t end = std::min(frames, start + bucketStep);
    float lo = 0.f;
    float hi = 0.f;
    for (std::size_t f = start; f < end; ++f) {
      float mono = 0.f;
      for (int c = 0; c < channels; ++c) {
        mono += interleaved[f * static_cast<std::size_t>(channels) +
                            static_cast<std::size_t>(c)];
      }
      mono /= static_cast<float>(channels);
      lo = std::min(lo, mono);
      hi = std::max(hi, mono);
    }
    out.buckets.push_back({lo, hi});
  }
  return out;
}

} // namespace dnx::editor

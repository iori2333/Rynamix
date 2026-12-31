#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <numeric>

#include <dnx/editor/audio_analysis.h>

namespace dnx::editor {
namespace {

constexpr int kFftSize = 1024;
constexpr int kHopSize = 256;

double secToBar(double sec, double barPerMin, double timeOffset) {
  return sec * barPerMin / 60.0 + timeOffset;
}

double barToSec(double bar, double barPerMin, double timeOffset) {
  return (bar - timeOffset) * 60.0 / barPerMin;
}

struct FftTables {
  std::array<std::uint16_t, kFftSize> bitRev{};
  std::array<float, kFftSize> hann{};
  std::array<float, kFftSize / 2> cosTable{};
  std::array<float, kFftSize / 2> sinTable{};

  FftTables() {
    for (int i = 0; i < kFftSize; ++i) {
      int r = 0;
      for (int b = 0; b < 10; ++b) {
        r = (r << 1) | ((i >> b) & 1);
      }
      bitRev[static_cast<std::size_t>(i)] = static_cast<std::uint16_t>(r);
      hann[static_cast<std::size_t>(i)] =
          0.5f * (1.f - std::cos(2.f * std::numbers::pi_v<float> * i /
                                 (kFftSize - 1)));
    }
    for (int k = 0; k < kFftSize / 2; ++k) {
      const float ang =
          -2.f * std::numbers::pi_v<float> * k / static_cast<float>(kFftSize);
      cosTable[static_cast<std::size_t>(k)] = std::cos(ang);
      sinTable[static_cast<std::size_t>(k)] = std::sin(ang);
    }
  }
};

const FftTables &fftTables() {
  static const FftTables tables;
  return tables;
}

void fft1024(float *re, float *im) {
  const auto &tbl = fftTables();
  const auto *rev = tbl.bitRev.data();
  for (int i = 0; i < kFftSize; ++i) {
    const int j = rev[i];
    if (i < j) {
      std::swap(re[i], re[j]);
      std::swap(im[i], im[j]);
    }
  }
  const float *ct = tbl.cosTable.data();
  const float *st = tbl.sinTable.data();
  for (int len = 2; len <= kFftSize; len <<= 1) {
    const int half = len >> 1;
    const int step = kFftSize / len;
    for (int i = 0; i < kFftSize; i += len) {
      for (int j = 0; j < half; ++j) {
        const int tw = j * step;
        const float wr = ct[tw];
        const float wi = st[tw];
        const int a = i + j;
        const int b = a + half;
        const float tr = re[b] * wr - im[b] * wi;
        const float ti = re[b] * wi + im[b] * wr;
        re[b] = re[a] - tr;
        im[b] = im[a] - ti;
        re[a] += tr;
        im[a] += ti;
      }
    }
  }
}

struct StftFeatures {
  int sampleRate = 0;
  int hopSize = kHopSize;
  double framePeriod = 0.0;
  std::vector<float> rms;
  std::vector<float> energyLow;
  std::vector<float> energyMid;
  std::vector<float> energyHigh;
  std::vector<float> centroidHz;
  std::vector<float> fluxFull;
  std::vector<float> fluxLow;
  std::vector<float> fluxMid;
  std::vector<float> fluxHigh;
};

StftFeatures computeStft(std::span<const float> mono, int sampleRate) {
  StftFeatures f;
  f.sampleRate = sampleRate;
  f.hopSize = kHopSize;
  if (mono.empty() || sampleRate <= 0) {
    return f;
  }
  f.framePeriod = static_cast<double>(kHopSize) / sampleRate;
  const std::size_t numFrames =
      mono.size() >= kFftSize ? 1 + (mono.size() - kFftSize) / kHopSize : 1;
  f.rms.resize(numFrames, 0.f);
  f.energyLow.resize(numFrames, 0.f);
  f.energyMid.resize(numFrames, 0.f);
  f.energyHigh.resize(numFrames, 0.f);
  f.centroidHz.resize(numFrames, 0.f);
  f.fluxFull.resize(numFrames, 0.f);
  f.fluxLow.resize(numFrames, 0.f);
  f.fluxMid.resize(numFrames, 0.f);
  f.fluxHigh.resize(numFrames, 0.f);

  const float *hann = fftTables().hann.data();
  const float *monoPtr = mono.data();
  const std::size_t monoLen = mono.size();

  constexpr int halfBins = kFftSize / 2 + 1;
  const float binHz = static_cast<float>(sampleRate) / kFftSize;
  const int lowStart = std::max(1, static_cast<int>(std::floor(20.f / binHz)));
  const int lowEnd = std::clamp(static_cast<int>(std::ceil(160.f / binHz)),
                                lowStart + 1, halfBins);
  const int midEnd = std::clamp(static_cast<int>(std::ceil(2000.f / binHz)),
                                lowEnd + 1, halfBins);
  const int highEnd = std::clamp(static_cast<int>(std::ceil(10000.f / binHz)),
                                 midEnd, halfBins);

  float re[kFftSize];
  float im[kFftSize];
  float prevLogMag[halfBins]{};

  for (std::size_t fi = 0; fi < numFrames; ++fi) {
    const std::size_t start = fi * kHopSize;
    double sqSum = 0.0;
    for (int i = 0; i < kFftSize; ++i) {
      const std::size_t idx = start + static_cast<std::size_t>(i);
      const float s = idx < monoLen ? monoPtr[idx] : 0.f;
      sqSum += static_cast<double>(s) * s;
      re[i] = s * hann[i];
      im[i] = 0.f;
    }
    f.rms[fi] = static_cast<float>(std::sqrt(sqSum / kFftSize));

    fft1024(re, im);

    float eLow = 0.f, eMid = 0.f, eHigh = 0.f;
    float fluxL = 0.f, fluxM = 0.f, fluxH = 0.f;
    double weightedFreq = 0.0, magSum = 0.0;

    for (int b = 1; b < halfBins; ++b) {
      const float magSq = re[b] * re[b] + im[b] * im[b];
      const float mag = std::sqrt(magSq);
      const float logMag = std::log1p(10.f * mag);
      const float diff =
          logMag > prevLogMag[b] ? (logMag - prevLogMag[b]) : 0.f;
      prevLogMag[b] = logMag;

      weightedFreq += static_cast<double>(mag) * (b * binHz);
      magSum += static_cast<double>(mag);

      if (b >= lowStart && b < lowEnd) {
        eLow += magSq;
        fluxL += diff;
      } else if (b >= lowEnd && b < midEnd) {
        eMid += magSq;
        fluxM += diff;
      } else if (b >= midEnd && b < highEnd) {
        eHigh += magSq;
        fluxH += diff;
      }
    }

    f.energyLow[fi] = eLow;
    f.energyMid[fi] = eMid;
    f.energyHigh[fi] = eHigh;
    f.centroidHz[fi] =
        magSum > 1e-9 ? static_cast<float>(weightedFreq / magSum) : 0.f;
    if (fi > 0) {
      // Gently normalize per-band flux by log2(binCount + 1) so wide high bands
      // neither overwhelm bass nor get crushed on narrowband tones.
      const float nl =
          fluxL /
          std::log2(static_cast<float>(std::max(1, lowEnd - lowStart) + 1));
      const float nm =
          fluxM /
          std::log2(static_cast<float>(std::max(1, midEnd - lowEnd) + 1));
      const float nh =
          fluxH /
          std::log2(static_cast<float>(std::max(1, highEnd - midEnd) + 1));
      f.fluxLow[fi] = nl;
      f.fluxMid[fi] = nm;
      f.fluxHigh[fi] = nh;
      f.fluxFull[fi] = nl * 0.9f + nm * 1.0f + nh * 0.85f;
    }
  }
  return f;
}

std::vector<float> normalizeEnvelope(std::span<const float> src,
                                     float minDenom = 1e-7f) {
  std::vector<float> out(src.size(), 0.f);
  if (src.empty()) {
    return out;
  }
  const float maxVal = *std::ranges::max_element(src);
  const float denom = std::max(maxVal, minDenom);
  if (!(maxVal > 1e-7f) || !(denom > 1e-7f)) {
    return out;
  }
  for (std::size_t i = 0; i < src.size(); ++i) {
    out[i] = std::clamp(src[i] / denom, 0.f, 1.f);
  }
  return out;
}

// Parabolic peak interpolation in [-0.5, 0.5] around center index.
double refinePeakOffset(double left, double mid, double right) {
  const double denom = left - 2.0 * mid + right;
  if (std::abs(denom) < 1e-12) {
    return 0.0;
  }
  return std::clamp(0.5 * (left - right) / denom, -0.5, 0.5);
}

struct PitchResult {
  float hz = 0.f;
  int midi = -1;
  float confidence = 0.f;
};

// YIN fundamental frequency estimator on a short window after onset attack.
PitchResult estimatePitchYin(std::span<const float> mono, int sampleRate,
                             std::size_t centerSample) {
  PitchResult res;
  if (sampleRate <= 0 || mono.size() < 512) {
    return res;
  }
  const std::size_t halfWin = 512;
  const std::size_t minTau =
      std::max<std::size_t>(2, static_cast<std::size_t>(sampleRate / 1800));
  const std::size_t maxTau = std::min<std::size_t>(
      halfWin - 1, static_cast<std::size_t>(sampleRate / 65));
  if (maxTau <= minTau + 2 || centerSample + halfWin + maxTau >= mono.size()) {
    return res;
  }

  // Check local energy first so silence/very quiet noise returns unpitched.
  double energy = 0.0;
  for (std::size_t i = 0; i < halfWin; ++i) {
    const float s = mono[centerSample + i];
    energy += static_cast<double>(s) * s;
  }
  if (std::sqrt(energy / halfWin) < 0.008) {
    return res;
  }

  std::vector<double> d(maxTau + 1, 0.0);
  for (std::size_t tau = 1; tau <= maxTau; ++tau) {
    double sum = 0.0;
    for (std::size_t j = 0; j < halfWin; ++j) {
      const double diff = mono[centerSample + j] - mono[centerSample + j + tau];
      sum += diff * diff;
    }
    d[tau] = sum;
  }

  std::vector<double> cmnd(maxTau + 1, 1.0);
  double running = 0.0;
  for (std::size_t tau = 1; tau <= maxTau; ++tau) {
    running += d[tau];
    cmnd[tau] = running > 1e-12 ? d[tau] * tau / running : 1.0;
  }

  constexpr double threshold = 0.18;
  std::size_t bestTau = 0;
  for (std::size_t tau = minTau; tau < maxTau; ++tau) {
    if (cmnd[tau] < threshold) {
      while (tau + 1 < maxTau && cmnd[tau + 1] < cmnd[tau]) {
        ++tau;
      }
      bestTau = tau;
      break;
    }
  }
  if (bestTau == 0) {
    // Fallback to global minimum if below weak confidence bound.
    auto it =
        std::min_element(cmnd.begin() + static_cast<std::ptrdiff_t>(minTau),
                         cmnd.begin() + static_cast<std::ptrdiff_t>(maxTau));
    if (*it < 0.35) {
      bestTau = static_cast<std::size_t>(it - cmnd.begin());
    }
  }
  if (bestTau == 0 || bestTau >= maxTau) {
    return res;
  }

  const double shift =
      refinePeakOffset(-cmnd[bestTau - 1], -cmnd[bestTau], -cmnd[bestTau + 1]);
  const double refinedTau = static_cast<double>(bestTau) + shift;
  if (!(refinedTau > 0.0)) {
    return res;
  }
  res.hz = static_cast<float>(sampleRate / refinedTau);
  res.confidence =
      static_cast<float>(std::clamp(1.0 - cmnd[bestTau], 0.0, 1.0));
  res.midi = static_cast<int>(std::lround(
      69.0 + 12.0 * std::log2(static_cast<double>(res.hz) / 440.0)));
  return res;
}

std::vector<std::size_t> pickOnsetFrames(std::span<const float> env,
                                         std::span<const float> rms,
                                         double framePeriod, float sensitivity,
                                         double minIntervalMs) {
  std::vector<std::size_t> peaks;
  if (env.size() < 5 || !(framePeriod > 0.0)) {
    return peaks;
  }
  const float sens = std::clamp(sensitivity, 0.f, 1.f);
  const std::size_t minGap =
      std::max<std::size_t>(1, static_cast<std::size_t>(std::round(
                                   (minIntervalMs * 1e-3) / framePeriod)));
  const std::size_t winRadius =
      std::max<std::size_t>(4, static_cast<std::size_t>(0.35 / framePeriod));

  const float maxEnv = *std::ranges::max_element(env);
  if (!(maxEnv > 1e-6f)) {
    return peaks;
  }
  const float globalFloor = maxEnv * (0.06f + (1.f - sens) * 0.16f);
  const float sigmaMult = 1.65f - sens * 1.15f;

  for (std::size_t i = 2; i + 2 < env.size(); ++i) {
    const float v = env[i];
    if (v < globalFloor) {
      continue;
    }
    if (!(v >= env[i - 1] && v > env[i + 1] && v >= env[i - 2] &&
          v >= env[i + 2])) {
      continue;
    }
    // Reject note-release fade-out sidebands where energy is strictly falling
    // away from a sustained level (instead of rising at a true attack).
    if (i + 2 < rms.size() && rms[i] <= rms[i - 1] * 1.02f &&
        rms[i + 2] < rms[i - 1] * 0.75f) {
      continue;
    }
    const std::size_t w0 = i > winRadius ? i - winRadius : 0;
    const std::size_t w1 = std::min(env.size(), i + winRadius + 1);
    double sum = 0.0, sq = 0.0;
    for (std::size_t k = w0; k < w1; ++k) {
      sum += env[k];
      sq += static_cast<double>(env[k]) * env[k];
    }
    const double n = static_cast<double>(w1 - w0);
    const double mean = sum / n;
    const double var = std::max(0.0, sq / n - mean * mean);
    const double thresh = mean + sigmaMult * std::sqrt(var);
    if (v < thresh) {
      continue;
    }
    if (!peaks.empty() && i - peaks.back() < minGap) {
      if (v > env[peaks.back()]) {
        peaks.back() = i;
      }
      continue;
    }
    peaks.push_back(i);
  }
  return peaks;
}

} // namespace

std::string_view bandName(FrequencyBand band) {
  switch (band) {
  case FrequencyBand::All:
    return "all";
  case FrequencyBand::Low:
    return "low";
  case FrequencyBand::Mid:
    return "mid";
  case FrequencyBand::High:
    return "high";
  }
  return "all";
}

std::optional<FrequencyBand> parseBandName(std::string_view name) {
  if (name == "all" || name == "full") {
    return FrequencyBand::All;
  }
  if (name == "low" || name == "bass" || name == "kick") {
    return FrequencyBand::Low;
  }
  if (name == "mid" || name == "melody" || name == "snare") {
    return FrequencyBand::Mid;
  }
  if (name == "high" || name == "hihat" || name == "lead") {
    return FrequencyBand::High;
  }
  return std::nullopt;
}

TempoEstimate estimateTempo(std::span<const float> mono, int sampleRate,
                            const TempoOptions &options) {
  TempoEstimate out;
  if (mono.empty() || sampleRate <= 0) {
    return out;
  }
  out.durationSeconds = static_cast<double>(mono.size()) / sampleRate;

  const auto stft = computeStft(mono, sampleRate);
  if (stft.fluxFull.size() < 16) {
    return out;
  }

  // Emphasize low+mid transients for stable beat tracking.
  std::vector<float> odf(stft.fluxFull.size(), 0.f);
  for (std::size_t i = 0; i < odf.size(); ++i) {
    odf[i] = stft.fluxLow[i] * 1.15f + stft.fluxMid[i] * 1.0f +
             stft.fluxHigh[i] * 0.45f;
  }

  // Subtract local moving average so steady loudness doesn't bias lag score.
  const std::size_t smoothR = std::max<std::size_t>(
      4, static_cast<std::size_t>(0.5 / stft.framePeriod));
  std::vector<float> norm(odf.size(), 0.f);
  for (std::size_t i = 0; i < odf.size(); ++i) {
    const std::size_t a = i > smoothR ? i - smoothR : 0;
    const std::size_t b = std::min(odf.size(), i + smoothR + 1);
    double sum = 0.0;
    for (std::size_t k = a; k < b; ++k) {
      sum += odf[k];
    }
    norm[i] = std::max(0.f, odf[i] - static_cast<float>(sum / (b - a)));
  }

  const double minBpm = std::clamp(options.minBpm, 40.0, 260.0);
  const double maxBpm = std::clamp(options.maxBpm, minBpm + 5.0, 300.0);
  const int minLag = std::max(
      2, static_cast<int>(std::floor((60.0 / maxBpm) / stft.framePeriod)));
  const int maxLag = std::min<int>(
      static_cast<int>(norm.size() / 2) - 1,
      static_cast<int>(std::ceil((60.0 / minBpm) / stft.framePeriod)));
  if (maxLag <= minLag + 2) {
    return out;
  }

  std::vector<double> ac(static_cast<std::size_t>(maxLag * 2 + 2), 0.0);
  const int maxComputeLag = std::min<int>(static_cast<int>(ac.size()) - 1,
                                          static_cast<int>(norm.size()) - 1);
  for (int lag = 1; lag <= maxComputeLag; ++lag) {
    double acc = 0.0;
    const std::size_t count = norm.size() - static_cast<std::size_t>(lag);
    for (std::size_t i = 0; i < count; ++i) {
      acc += static_cast<double>(norm[i]) *
             norm[i + static_cast<std::size_t>(lag)];
    }
    ac[static_cast<std::size_t>(lag)] = count > 0 ? acc / count : 0.0;
  }

  // Score each candidate lag with harmonic reinforcement and gentle tempo
  // prior.
  std::vector<double> score(static_cast<std::size_t>(maxLag + 1), 0.0);
  for (int lag = minLag; lag <= maxLag; ++lag) {
    const double bpm = 60.0 / (lag * stft.framePeriod);
    const double logDist = std::log2(bpm / 132.0);
    const double prior = std::exp(-0.5 * (logDist / 0.75) * (logDist / 0.75));
    double s = ac[static_cast<std::size_t>(lag)];
    if (lag * 2 <= maxComputeLag) {
      s += 0.55 * ac[static_cast<std::size_t>(lag * 2)];
    }
    if (lag / 2 >= 2) {
      s += 0.25 * ac[static_cast<std::size_t>(lag / 2)];
    }
    score[static_cast<std::size_t>(lag)] = s * (0.65 + 0.35 * prior);
  }

  struct RawPeak {
    double bpm = 0.0;
    double score = 0.0;
  };
  std::vector<RawPeak> peaks;
  for (int lag = minLag + 1; lag < maxLag; ++lag) {
    const double s = score[static_cast<std::size_t>(lag)];
    if (s > 0.0 && s >= score[static_cast<std::size_t>(lag - 1)] &&
        s >= score[static_cast<std::size_t>(lag + 1)]) {
      const double shift =
          refinePeakOffset(score[static_cast<std::size_t>(lag - 1)], s,
                           score[static_cast<std::size_t>(lag + 1)]);
      const double refinedLag = lag + shift;
      const double bpm = 60.0 / (refinedLag * stft.framePeriod);
      if (bpm >= minBpm && bpm <= maxBpm) {
        peaks.push_back({bpm, s});
      }
    }
  }
  std::ranges::sort(peaks, [](const RawPeak &a, const RawPeak &b) {
    return a.score > b.score;
  });

  // Deduplicate near-identical BPM peaks (within 1.5 BPM).
  std::vector<RawPeak> uniquePeaks;
  for (const auto &p : peaks) {
    const bool dup = std::ranges::any_of(uniquePeaks, [&](const RawPeak &u) {
      return std::abs(u.bpm - p.bpm) < 1.5;
    });
    if (!dup) {
      uniquePeaks.push_back(p);
      if (static_cast<int>(uniquePeaks.size()) >=
          std::max(1, options.maxCandidates)) {
        break;
      }
    }
  }

  if (uniquePeaks.empty()) {
    return out;
  }

  const double centerOffset = 0.5 * kFftSize / sampleRate;
  const double topScore = std::max(1e-12, uniquePeaks.front().score);
  const auto estimatePhase = [&](double bpm) {
    const double beatSec = 60.0 / bpm;
    constexpr int steps = 64;
    double bestScore = -1.0;
    int bestStep = 0;
    std::array<double, steps> phaseScores{};
    for (int s = 0; s < steps; ++s) {
      const double phase = (static_cast<double>(s) / steps) * beatSec;
      double total = 0.0;
      for (double t = phase; t < out.durationSeconds; t += beatSec) {
        const double fi = (t - centerOffset) / stft.framePeriod;
        if (fi < 0.0) {
          continue;
        }
        const auto idx = static_cast<std::size_t>(std::llround(fi));
        if (idx < norm.size()) {
          total += norm[idx];
          if (idx > 0) {
            total += 0.35 * norm[idx - 1];
          }
          if (idx + 1 < norm.size()) {
            total += 0.35 * norm[idx + 1];
          }
        }
      }
      phaseScores[static_cast<std::size_t>(s)] = total;
      if (total > bestScore) {
        bestScore = total;
        bestStep = s;
      }
    }
    const int prevS = (bestStep + steps - 1) % steps;
    const int nextS = (bestStep + 1) % steps;
    const double shift =
        refinePeakOffset(phaseScores[static_cast<std::size_t>(prevS)],
                         phaseScores[static_cast<std::size_t>(bestStep)],
                         phaseScores[static_cast<std::size_t>(nextS)]);
    double phaseSec =
        (std::fmod(bestStep + shift + steps, static_cast<double>(steps)) /
         steps) *
        beatSec;
    if (phaseSec < 0.0) {
      phaseSec += beatSec;
    }
    return phaseSec;
  };

  for (const auto &p : uniquePeaks) {
    // Round to 0.1 BPM if very close to a clean tenth/integer? Keep 0.01
    // precision.
    const double roundedBpm = std::round(p.bpm * 100.0) / 100.0;
    const double barPerMin = roundedBpm / 4.0;
    const double firstBeat = estimatePhase(roundedBpm);
    const double offsetBars = -firstBeat * barPerMin / 60.0;
    out.candidates.push_back({roundedBpm, barPerMin,
                              std::clamp(p.score / topScore, 0.0, 1.0),
                              firstBeat, offsetBars});
  }

  out.primaryBpm = out.candidates.front().bpm;
  out.primaryBarPerMin = out.candidates.front().barPerMin;
  out.suggestedTimeOffset = out.candidates.front().suggestedTimeOffset;
  return out;
}

OnsetReport extractOnsets(std::span<const float> mono, int sampleRate,
                          const OnsetExtractOptions &options) {
  OnsetReport report;
  report.barPerMin = options.barPerMin > 0.0 ? options.barPerMin : 30.0;
  report.timeOffset = options.timeOffset;
  report.gridDiv = std::clamp(options.gridDiv, 1, 64);
  report.band = options.band;
  if (mono.empty() || sampleRate <= 0) {
    return report;
  }
  report.durationSeconds = static_cast<double>(mono.size()) / sampleRate;
  report.fromBar = options.fromBar.value_or(
      std::max(0.0, secToBar(0.0, report.barPerMin, report.timeOffset)));
  report.toBar = options.toBar.value_or(
      secToBar(report.durationSeconds, report.barPerMin, report.timeOffset));

  const auto stft = computeStft(mono, sampleRate);
  const float maxLow =
      stft.fluxLow.empty() ? 0.f : *std::ranges::max_element(stft.fluxLow);
  const float maxMid =
      stft.fluxMid.empty() ? 0.f : *std::ranges::max_element(stft.fluxMid);
  const float maxHigh =
      stft.fluxHigh.empty() ? 0.f : *std::ranges::max_element(stft.fluxHigh);
  const float sharedFloor = std::max({maxLow, maxMid, maxHigh}) * 0.12f;

  const auto nLow = normalizeEnvelope(stft.fluxLow, sharedFloor);
  const auto nMid = normalizeEnvelope(stft.fluxMid, sharedFloor);
  const auto nHigh = normalizeEnvelope(stft.fluxHigh, sharedFloor);
  std::vector<float> nFull(nLow.size(), 0.f);
  for (std::size_t i = 0; i < nFull.size(); ++i) {
    nFull[i] = std::max({nLow[i], nMid[i], nHigh[i]});
  }

  const std::span<const float> env =
      options.band == FrequencyBand::Low    ? std::span<const float>(nLow)
      : options.band == FrequencyBand::Mid  ? std::span<const float>(nMid)
      : options.band == FrequencyBand::High ? std::span<const float>(nHigh)
                                            : std::span<const float>(nFull);

  const auto peakFrames =
      pickOnsetFrames(env, stft.rms, stft.framePeriod, options.sensitivity,
                      options.minIntervalMs);
  const double barSec = 60.0 / report.barPerMin;
  const double centerOffset = 0.5 * kFftSize / sampleRate;

  int prevMidi = -1;
  for (std::size_t pi = 0; pi < peakFrames.size(); ++pi) {
    const std::size_t fi = peakFrames[pi];
    const double sub = (fi > 0 && fi + 1 < env.size())
                           ? refinePeakOffset(env[fi - 1], env[fi], env[fi + 1])
                           : 0.0;
    // Hann STFT window for frame fi is centered at fi * hopSize + kFftSize / 2.
    const double sec = std::max(
        0.0, (static_cast<double>(fi) + sub) * stft.framePeriod + centerOffset);
    const double bar = secToBar(sec, report.barPerMin, report.timeOffset);
    if (bar < report.fromBar - 1e-6 || bar > report.toBar + 1e-6) {
      continue;
    }

    const double gridBar =
        std::round(bar * report.gridDiv) / static_cast<double>(report.gridDiv);
    const double snapErrMs = (bar - gridBar) * barSec * 1000.0;

    // Dominant band at onset frame.
    const float fl = nLow[fi], fm = nMid[fi], fh = nHigh[fi];
    FrequencyBand dom = FrequencyBand::Mid;
    if (options.band != FrequencyBand::All) {
      dom = options.band;
    } else if (fl >= fm && fl >= fh) {
      dom = FrequencyBand::Low;
    } else if (fh >= fm && fh > fl) {
      dom = FrequencyBand::High;
    } else {
      dom = FrequencyBand::Mid;
    }

    // Sustain duration estimation: track local RMS until it decays below 32%
    // of peak or reaches next onset.
    const std::size_t nextFrame =
        pi + 1 < peakFrames.size() ? peakFrames[pi + 1] : stft.rms.size();
    const std::size_t maxLookFrames = std::min<std::size_t>(
        nextFrame, fi + static_cast<std::size_t>(std::min(4.0, barSec * 2.0) /
                                                 stft.framePeriod));
    float peakRms = stft.rms[fi];
    for (std::size_t k = fi; k < std::min(stft.rms.size(), fi + 4); ++k) {
      peakRms = std::max(peakRms, stft.rms[k]);
    }
    const float sustainFloor = peakRms * 0.35f;
    std::size_t endFrame = fi;
    for (std::size_t k = fi + 1; k < maxLookFrames; ++k) {
      if (stft.rms[k] >= sustainFloor) {
        endFrame = k;
      } else {
        break;
      }
    }
    const double sustainSec =
        static_cast<double>(endFrame - fi) * stft.framePeriod;
    const double sustainBars = sustainSec / barSec;

    // Pitch estimation slightly after attack (+12 ms) for cleaner harmonicity.
    const std::size_t pitchSample =
        static_cast<std::size_t>(std::max(0.0, (sec + 0.012) * sampleRate));
    const auto pitch = estimatePitchYin(mono, sampleRate, pitchSample);

    std::string contour = "unknown";
    if (pitch.midi >= 0 && pitch.confidence >= 0.55f) {
      if (prevMidi >= 0) {
        if (pitch.midi > prevMidi) {
          contour = "up";
        } else if (pitch.midi < prevMidi) {
          contour = "down";
        } else {
          contour = "same";
        }
      }
      prevMidi = pitch.midi;
    }

    OnsetEvent ev;
    ev.seconds = sec;
    ev.bar = bar;
    ev.nearestGridBar = gridBar;
    ev.snapErrorMs = snapErrMs;
    ev.strength = std::clamp(env[fi], 0.f, 1.f);
    ev.dominantBand = dom;
    ev.sustainSeconds = sustainSec;
    ev.sustainBars = sustainBars;
    ev.suggestHold = (sustainBars >= 0.25 && sustainSec >= 0.28);
    ev.pitchHz = pitch.hz;
    ev.midiNote = pitch.midi;
    ev.pitchConfidence = pitch.confidence;
    ev.contour = std::move(contour);
    report.events.push_back(std::move(ev));

    if (static_cast<int>(report.events.size()) >= options.maxEvents) {
      break;
    }
  }

  return report;
}

SectionReport analyzeSections(std::span<const float> mono, int sampleRate,
                              double barPerMin, double timeOffset) {
  SectionReport report;
  report.barPerMin = barPerMin > 0.0 ? barPerMin : 30.0;
  report.timeOffset = timeOffset;
  if (mono.empty() || sampleRate <= 0) {
    return report;
  }
  report.durationSeconds = static_cast<double>(mono.size()) / sampleRate;
  const auto stft = computeStft(mono, sampleRate);
  if (stft.rms.empty()) {
    return report;
  }

  const auto nFull = normalizeEnvelope(stft.fluxFull);
  const auto onsetFrames =
      pickOnsetFrames(nFull, stft.rms, stft.framePeriod, 0.55f, 55.0);

  const int lastBar =
      std::max(0, static_cast<int>(std::floor(secToBar(
                      report.durationSeconds, report.barPerMin, timeOffset))));
  report.totalBars = lastBar + 1;
  report.bars.resize(static_cast<std::size_t>(report.totalBars));

  std::vector<int> frameCounts(static_cast<std::size_t>(report.totalBars), 0);
  std::vector<double> rmsSum(static_cast<std::size_t>(report.totalBars), 0.0);
  std::vector<double> lowSum(static_cast<std::size_t>(report.totalBars), 0.0);
  std::vector<double> midSum(static_cast<std::size_t>(report.totalBars), 0.0);
  std::vector<double> highSum(static_cast<std::size_t>(report.totalBars), 0.0);
  std::vector<double> centSum(static_cast<std::size_t>(report.totalBars), 0.0);

  for (std::size_t fi = 0; fi < stft.rms.size(); ++fi) {
    const double sec = fi * stft.framePeriod;
    const int b = static_cast<int>(
        std::floor(secToBar(sec, report.barPerMin, timeOffset)));
    if (b < 0 || b >= report.totalBars) {
      continue;
    }
    const auto bi = static_cast<std::size_t>(b);
    ++frameCounts[bi];
    rmsSum[bi] += stft.rms[fi];
    lowSum[bi] += stft.energyLow[fi];
    midSum[bi] += stft.energyMid[fi];
    highSum[bi] += stft.energyHigh[fi];
    centSum[bi] += stft.centroidHz[fi];
  }

  for (const auto fi : onsetFrames) {
    const double sec = fi * stft.framePeriod;
    const int b = static_cast<int>(
        std::floor(secToBar(sec, report.barPerMin, timeOffset)));
    if (b >= 0 && b < report.totalBars) {
      ++report.bars[static_cast<std::size_t>(b)].onsetCount;
    }
  }

  double peakBarRms = 1e-9;
  for (int b = 0; b < report.totalBars; ++b) {
    const auto bi = static_cast<std::size_t>(b);
    if (frameCounts[bi] > 0) {
      peakBarRms = std::max(peakBarRms, rmsSum[bi] / frameCounts[bi]);
    }
  }

  for (int b = 0; b < report.totalBars; ++b) {
    const auto bi = static_cast<std::size_t>(b);
    auto &bp = report.bars[bi];
    bp.bar = b;
    bp.startSeconds = barToSec(b, report.barPerMin, timeOffset);
    if (frameCounts[bi] > 0) {
      bp.rms = static_cast<float>(
          std::clamp((rmsSum[bi] / frameCounts[bi]) / peakBarRms, 0.0, 1.0));
      const double eTotal = lowSum[bi] + midSum[bi] + highSum[bi];
      if (eTotal > 1e-9) {
        bp.lowRatio = static_cast<float>(lowSum[bi] / eTotal);
        bp.midRatio = static_cast<float>(midSum[bi] / eTotal);
        bp.highRatio = static_cast<float>(highSum[bi] / eTotal);
      }
      bp.spectralCentroidHz = static_cast<float>(centSum[bi] / frameCounts[bi]);
    }
  }

  // Detect structural section boundaries across adjacent 4-bar windows.
  const int win = std::min(4, std::max(1, report.totalBars / 2));
  std::vector<int> boundaries{0};
  if (report.totalBars >= win * 2) {
    std::vector<float> novelty(static_cast<std::size_t>(report.totalBars), 0.f);
    for (int b = win; b + win <= report.totalBars; ++b) {
      auto windowFeat = [&](int start, int end) {
        std::array<float, 4> f{};
        const float inv = 1.f / static_cast<float>(std::max(1, end - start));
        for (int k = start; k < end; ++k) {
          const auto &bp = report.bars[static_cast<std::size_t>(k)];
          f[0] += bp.rms * inv;
          f[1] += bp.lowRatio * inv;
          f[2] += bp.highRatio * inv;
          f[3] += std::min(1.f, bp.onsetCount / 16.f) * inv;
        }
        return f;
      };
      const auto left = windowFeat(b - win, b);
      const auto right = windowFeat(b, b + win);
      float dist = 0.f;
      dist += std::abs(right[0] - left[0]) * 1.6f;
      dist += std::abs(right[1] - left[1]) * 0.8f;
      dist += std::abs(right[2] - left[2]) * 0.8f;
      dist += std::abs(right[3] - left[3]) * 1.0f;
      novelty[static_cast<std::size_t>(b)] = dist;
    }

    for (int b = win; b + win <= report.totalBars; ++b) {
      const float nv = novelty[static_cast<std::size_t>(b)];
      if (nv >= 0.42f && nv >= novelty[static_cast<std::size_t>(b - 1)] &&
          nv >= novelty[static_cast<std::size_t>(b + 1)] &&
          b - boundaries.back() >= win) {
        boundaries.push_back(b);
      }
    }
  }
  boundaries.push_back(report.totalBars);

  for (std::size_t i = 0; i + 1 < boundaries.size(); ++i) {
    const int s0 = boundaries[i];
    const int s1 = boundaries[i + 1];
    if (s1 <= s0) {
      continue;
    }
    double sumE = 0.0, sumO = 0.0;
    for (int b = s0; b < s1; ++b) {
      sumE += report.bars[static_cast<std::size_t>(b)].rms;
      sumO += report.bars[static_cast<std::size_t>(b)].onsetCount;
    }
    const float avgE = static_cast<float>(sumE / (s1 - s0));
    const float avgO = static_cast<float>(sumO / (s1 - s0));
    SongSection sec;
    sec.startBar = s0;
    sec.endBar = s1;
    sec.startSeconds = barToSec(s0, report.barPerMin, timeOffset);
    sec.endSeconds = barToSec(s1, report.barPerMin, timeOffset);
    sec.avgEnergy = avgE;
    sec.avgOnsetDensity = avgO;
    sec.intensity = avgE < 0.25f   ? "quiet"
                    : avgE < 0.55f ? "medium"
                    : avgE < 0.78f ? "high"
                                   : "peak";
    report.sections.push_back(std::move(sec));
  }

  return report;
}

SpectrogramGrid computeSpectrogram(std::span<const float> mono, int sampleRate,
                                   double fromSeconds, double toSeconds,
                                   int cols, int rows) {
  SpectrogramGrid grid;
  grid.cols = std::max(0, cols);
  grid.rows = std::max(0, rows);
  grid.fromSeconds = fromSeconds;
  grid.toSeconds = toSeconds;
  if (mono.empty() || sampleRate <= 0 || grid.cols == 0 || grid.rows == 0 ||
      !(toSeconds > fromSeconds)) {
    return grid;
  }

  grid.maxFreqHz = std::min(10000.f, sampleRate * 0.48f);
  grid.values.assign(static_cast<std::size_t>(grid.cols) *
                         static_cast<std::size_t>(grid.rows),
                     0.f);

  const float *hann = fftTables().hann.data();
  const float *monoPtr = mono.data();

  constexpr int halfBins = kFftSize / 2 + 1;
  const double binHz = static_cast<double>(sampleRate) / kFftSize;
  const double logMin = std::log(static_cast<double>(grid.minFreqHz));
  const double logMax = std::log(static_cast<double>(grid.maxFreqHz));

  // Precompute log-frequency bin ranges per row.
  std::vector<std::pair<int, int>> rowBins(static_cast<std::size_t>(grid.rows));
  for (int r = 0; r < grid.rows; ++r) {
    const double f0 = std::exp(logMin + (logMax - logMin) * r / grid.rows);
    const double f1 =
        std::exp(logMin + (logMax - logMin) * (r + 1) / grid.rows);
    const int b0 =
        std::clamp(static_cast<int>(std::floor(f0 / binHz)), 1, halfBins - 1);
    const int b1 =
        std::clamp(static_cast<int>(std::ceil(f1 / binHz)), b0 + 1, halfBins);
    rowBins[static_cast<std::size_t>(r)] = {b0, b1};
  }

  float re[kFftSize];
  float im[kFftSize];
  float maxLogVal = 1e-6f;
  for (int c = 0; c < grid.cols; ++c) {
    const double t =
        fromSeconds + (toSeconds - fromSeconds) * (c + 0.5) / grid.cols;
    const long long center =
        static_cast<long long>(std::llround(t * sampleRate));
    const long long start = center - kFftSize / 2;
    for (int i = 0; i < kFftSize; ++i) {
      const long long idx = start + i;
      const float s = (idx >= 0 && idx < static_cast<long long>(mono.size()))
                          ? monoPtr[static_cast<std::size_t>(idx)]
                          : 0.f;
      re[i] = s * hann[i];
      im[i] = 0.f;
    }
    fft1024(re, im);

    for (int r = 0; r < grid.rows; ++r) {
      const auto [b0, b1] = rowBins[static_cast<std::size_t>(r)];
      float peakSq = 0.f;
      for (int b = b0; b < b1; ++b) {
        const float ms = re[b] * re[b] + im[b] * im[b];
        if (ms > peakSq) {
          peakSq = ms;
        }
      }
      const float v = std::log1p(12.f * std::sqrt(peakSq));
      grid.values[static_cast<std::size_t>(r) * grid.cols + c] = v;
      maxLogVal = std::max(maxLogVal, v);
    }
  }

  for (float &v : grid.values) {
    v = std::clamp(v / maxLogVal, 0.f, 1.f);
  }
  return grid;
}

nlohmann::json toJson(const TempoEstimate &report) {
  nlohmann::json cands = nlohmann::json::array();
  for (const auto &c : report.candidates) {
    cands.push_back({{"bpm", c.bpm},
                     {"barPerMin", c.barPerMin},
                     {"confidence", c.confidence},
                     {"firstBeatSeconds", c.firstBeatSeconds},
                     {"suggestedTimeOffset", c.suggestedTimeOffset}});
  }
  return {{"durationSeconds", report.durationSeconds},
          {"primaryBpm", report.primaryBpm},
          {"primaryBarPerMin", report.primaryBarPerMin},
          {"suggestedTimeOffset", report.suggestedTimeOffset},
          {"candidates", std::move(cands)}};
}

nlohmann::json toJson(const OnsetReport &report) {
  nlohmann::json evs = nlohmann::json::array();
  for (const auto &e : report.events) {
    nlohmann::json item{{"seconds", e.seconds},
                        {"bar", e.bar},
                        {"nearestGridBar", e.nearestGridBar},
                        {"snapErrorMs", e.snapErrorMs},
                        {"strength", e.strength},
                        {"band", std::string(bandName(e.dominantBand))},
                        {"sustainSeconds", e.sustainSeconds},
                        {"sustainBars", e.sustainBars},
                        {"suggestHold", e.suggestHold},
                        {"contour", e.contour}};
    if (e.midiNote >= 0) {
      item["pitchHz"] = e.pitchHz;
      item["midiNote"] = e.midiNote;
      item["pitchConfidence"] = e.pitchConfidence;
    }
    evs.push_back(std::move(item));
  }
  return {{"durationSeconds", report.durationSeconds},
          {"barPerMin", report.barPerMin},
          {"timeOffset", report.timeOffset},
          {"gridDiv", report.gridDiv},
          {"band", std::string(bandName(report.band))},
          {"fromBar", report.fromBar},
          {"toBar", report.toBar},
          {"count", report.events.size()},
          {"events", std::move(evs)}};
}

nlohmann::json toJson(const SectionReport &report) {
  nlohmann::json secs = nlohmann::json::array();
  for (const auto &s : report.sections) {
    secs.push_back({{"startBar", s.startBar},
                    {"endBar", s.endBar},
                    {"startSeconds", s.startSeconds},
                    {"endSeconds", s.endSeconds},
                    {"avgEnergy", s.avgEnergy},
                    {"avgOnsetDensity", s.avgOnsetDensity},
                    {"intensity", s.intensity}});
  }
  nlohmann::json bars = nlohmann::json::array();
  for (const auto &b : report.bars) {
    bars.push_back({{"bar", b.bar},
                    {"startSeconds", b.startSeconds},
                    {"rms", b.rms},
                    {"lowRatio", b.lowRatio},
                    {"midRatio", b.midRatio},
                    {"highRatio", b.highRatio},
                    {"spectralCentroidHz", b.spectralCentroidHz},
                    {"onsetCount", b.onsetCount}});
  }
  return {{"durationSeconds", report.durationSeconds},
          {"barPerMin", report.barPerMin},
          {"timeOffset", report.timeOffset},
          {"totalBars", report.totalBars},
          {"sections", std::move(secs)},
          {"bars", std::move(bars)}};
}

} // namespace dnx::editor

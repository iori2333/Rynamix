#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <dnx/editor/audio_analysis.h>
#include <dnx/editor/waveform.h>
#include <dnx/game/model.h>
#include <dnx/theme.h>

namespace dnx::editor {

struct PlayfieldPreviewOptions {
  double bar = 0.0;
  std::optional<double> fromBar;
  std::optional<double> toBar;
  double step = 0.25;
  int cols = 4;
  int width = 960;
  int height = 540;
  float scrollSpeed = 1.0f;
  bool chordHighlight = true;
  bool showMeasureGuides = true;
  bool chainCenterPattern = true;
};

struct TimelinePreviewOptions {
  double fromBar = 0.0;
  double toBar = 4.0;
  int width = 960;
  int height = 1080;
  int gridDiv = 4;
  bool showNoteIds = true;
};

struct AudioPreviewOptions {
  double fromBar = 0.0;
  std::optional<double> toBar;
  float musicVolume = 0.75f;
  float sfxVolume = 0.85f;
  bool metronome = false;
  float metronomeVolume = 0.35f;
  int sampleRate = 48000;
};

struct SpectrogramPreviewOptions {
  double fromBar = 0.0;
  double toBar = 4.0;
  double barPerMin = 30.0;
  double timeOffset = 0.0;
  int width = 1280;
  int height = 540;
  int gridDiv = 4;
  FrequencyBand band = FrequencyBand::All;
  float sensitivity = 0.55f;
};

struct DecodedMonoPcm {
  int sampleRate = 22050;
  double durationSeconds = 0.0;
  std::vector<float> samples;
};

struct RenderedImage {
  int width = 0;
  int height = 0;
  int frameCount = 1;
  std::vector<std::uint8_t> png;
};

struct RenderedAudio {
  int sampleRate = 48000;
  int channels = 2;
  double durationSeconds = 0;
  int hitEvents = 0;
  std::vector<std::uint8_t> wav;
};

// Decodes an encoded audio buffer (OGG/WAV) into compact waveform peaks.
WaveformData decodeWaveform(std::span<const std::uint8_t> audioBytes,
                            int bucketsPerSecond = 200);

// Returns the duration in seconds of an encoded audio buffer (OGG/WAV).
double probeAudioDuration(std::span<const std::uint8_t> audioBytes);

// Decodes an encoded audio buffer (OGG/WAV/MP3/FLAC) into mono float PCM for
// DSP audio analysis.
DecodedMonoPcm decodeMonoPcm(std::span<const std::uint8_t> audioBytes,
                             int targetSampleRate = 22050);

// Renders a horizontal log-frequency spectrogram overlaid with multi-band onset
// pins, beat/measure grid lines, and optional 3-lane chart notes for alignment.
RenderedImage
renderSpectrogramPreview(std::span<const std::uint8_t> audioBytes,
                         const Chart *chart,
                         const SpectrogramPreviewOptions &options);

// Renders either a single 1:1 gameplay playfield frame or a multi-frame
// contact sheet PNG using rdnx-game::PlayfieldRenderer.
RenderedImage renderPlayfieldPreview(const Chart &chart, const Theme &theme,
                                     const PlayfieldPreviewOptions &options);

// Renders an annotated 2D 3-lane (Left / Center / Right) timeline PNG with
// bar/beat grid, color-coded notes, optional waveform, and note IDs.
RenderedImage renderTimelinePreview(const Chart &chart, const Theme *theme,
                                    const WaveformData *waveform,
                                    const TimelinePreviewOptions &options);

// Offline-mixes song audio + sample-accurate AutoPlay hitsounds + optional
// metronome ticks into a 16-bit PCM stereo WAV.
RenderedAudio renderAudioPreview(const Chart &chart, const Theme *theme,
                                 std::span<const std::uint8_t> audioBytes,
                                 const AudioPreviewOptions &options);

} // namespace dnx::editor

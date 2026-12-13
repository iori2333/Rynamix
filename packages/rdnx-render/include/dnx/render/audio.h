#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace dnx::render {

enum class AudioDecode { Preload, OnDemand };

// Immutable audio shared by tracks and the application cache.
class AudioClip {
public:
  AudioClip() = default;
  explicit operator bool() const { return bool(data_); }
  double duration() const;

private:
  friend class AudioDevice;
  friend class AudioTrack;
  struct Data;
  std::shared_ptr<const Data> data_;
};

class AudioDevice {
public:
  AudioDevice();
  ~AudioDevice();
  AudioDevice(const AudioDevice &) = delete;
  AudioDevice &operator=(const AudioDevice &) = delete;
  // An offline device writes interleaved floating-point PCM instead of
  // opening an output device. No graphics or window initialization required.
  static AudioDevice offline(int sampleRate, int channels);
  void mix(std::span<float> samples);
  // May run on a worker. The input is borrowed only for this call.
  AudioClip decode(std::span<const std::uint8_t> encoded,
                   AudioDecode mode = AudioDecode::Preload) const;
  void setVolume(float volume);

private:
  friend class AudioTrack;
  AudioDevice(int sampleRate, int channels);
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

class AudioTrack {
public:
  explicit AudioTrack(AudioDevice &device, AudioClip clip = {});
  ~AudioTrack();
  AudioTrack(AudioTrack &&) noexcept;
  AudioTrack &operator=(AudioTrack &&) noexcept;
  void attach(AudioClip clip);
  void play(bool loop = false, double fadeInSeconds = 0);
  void restart();
  void pause();
  void resume();
  void stop();
  void fadeOut(double seconds);
  void setVolume(float volume);
  void setRate(double rate);
  // Seek and position refer to seconds in the source, independent of rate.
  void seek(double seconds);
  double position() const;
  double duration() const;
  bool isLoaded() const;
  bool isPlaying() const;
  bool isLooping() const;
  bool isFading() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Fixed simultaneous voices for one sound. Reuse the oldest on overflow.
class VoicePool {
public:
  VoicePool(AudioDevice &device, const AudioClip &clip, std::size_t count);
  void play();
  void stop();
  void setVolume(float volume);

private:
  std::vector<AudioTrack> voices_;
  std::size_t next_ = 0;
  float volume_ = 1;
};
} // namespace dnx::render

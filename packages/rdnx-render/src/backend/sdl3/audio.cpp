#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

#include <SDL3_mixer/SDL_mixer.h>

#include <dnx/render/audio.h>

namespace dnx::render {
namespace {
void require(bool success) {
  if (!success) {
    throw std::runtime_error(SDL_GetError());
  }
}

// MIX_Quit destroys all remaining native resources. Retain this initialization
// until the last decoded clip and the last track on the mixer are gone.
struct Runtime {
  Runtime() { require(MIX_Init()); }
  ~Runtime() { MIX_Quit(); }
};

struct PlayOptions {
  SDL_PropertiesID id = SDL_CreateProperties();
  ~PlayOptions() { SDL_DestroyProperties(id); }
};
} // namespace

struct AudioDevice::Impl {
  std::shared_ptr<Runtime> runtime = std::make_shared<Runtime>();
  std::shared_ptr<MIX_Mixer> mixer;
  int channels = 0;

  explicit Impl(const SDL_AudioSpec *spec) {
    auto *native =
        spec
            ? MIX_CreateMixer(spec)
            : MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    require(native != nullptr);
    mixer = {native,
             [lease = runtime](MIX_Mixer *value) { MIX_DestroyMixer(value); }};
    if (spec) {
      channels = spec->channels;
    }
  }
};

struct AudioClip::Data {
  std::shared_ptr<Runtime> runtime;
  std::unique_ptr<MIX_Audio, decltype(&MIX_DestroyAudio)> audio{
      nullptr, MIX_DestroyAudio};
  int sampleRate = 0;
  Sint64 frames = 0;
};

double AudioClip::duration() const {
  return data_ ? static_cast<double>(data_->frames) / data_->sampleRate : 0;
}

AudioDevice::AudioDevice() : impl_(std::make_unique<Impl>(nullptr)) {}

AudioDevice::AudioDevice(int sampleRate, int channels) {
  if (sampleRate <= 0 || channels <= 0) {
    throw std::invalid_argument("Invalid output format");
  }
  const SDL_AudioSpec spec{SDL_AUDIO_F32, channels, sampleRate};
  impl_ = std::make_unique<Impl>(&spec);
}

AudioDevice::~AudioDevice() = default;

AudioDevice AudioDevice::offline(int sampleRate, int channels) {
  return AudioDevice(sampleRate, channels);
}

void AudioDevice::mix(std::span<float> samples) {
  if (!impl_->channels || samples.size() % impl_->channels ||
      samples.size_bytes() > std::numeric_limits<int>::max()) {
    throw std::invalid_argument(
        "Expected complete frames for an offline mixer");
  }
  if (samples.empty()) {
    return;
  }
  require(MIX_Generate(impl_->mixer.get(), samples.data(),
                       static_cast<int>(samples.size_bytes())) >= 0);
}

void AudioDevice::setVolume(float volume) {
  require(MIX_SetMixerGain(impl_->mixer.get(), volume));
}

AudioClip AudioDevice::decode(std::span<const std::uint8_t> encoded,
                              AudioDecode mode) const {
  if (encoded.empty()) {
    throw std::invalid_argument("Empty audio data");
  }
  auto data = std::make_shared<AudioClip::Data>();
  data->runtime = impl_->runtime;
  auto *stream = SDL_IOFromConstMem(encoded.data(), encoded.size());
  require(stream != nullptr);
  data->audio.reset(MIX_LoadAudio_IO(impl_->mixer.get(), stream,
                                     mode == AudioDecode::Preload, true));
  require(data->audio != nullptr);
  SDL_AudioSpec source{};
  require(MIX_GetAudioFormat(data->audio.get(), &source));
  data->sampleRate = source.freq;
  data->frames = MIX_GetAudioDuration(data->audio.get());
  if (data->sampleRate <= 0 || data->frames < 0) {
    throw std::runtime_error("Invalid decoded audio format");
  }
  AudioClip clip;
  clip.data_ = std::move(data);
  return clip;
}

struct AudioTrack::Impl {
  std::shared_ptr<MIX_Mixer> mixer;
  AudioClip clip;
  std::unique_ptr<MIX_Track, decltype(&MIX_DestroyTrack)> track;
  Sint64 startFrame = 0;
  double rate = 1;

  explicit Impl(std::shared_ptr<MIX_Mixer> output)
      : mixer(std::move(output)),
        track(MIX_CreateTrack(mixer.get()), MIX_DestroyTrack) {
    require(track != nullptr);
  }

  Sint64 fadeMilliseconds(double seconds) const {
    // Mixer fade frames advance in the track's time domain.
    const double ms = seconds * 1000 * rate;
    if (!(ms >= 0 &&
          ms < static_cast<double>(std::numeric_limits<Sint64>::max()))) {
      throw std::invalid_argument("Invalid fade duration");
    }
    return static_cast<Sint64>(ms);
  }
};

AudioTrack::AudioTrack(AudioDevice &device, AudioClip clip)
    : impl_(std::make_unique<Impl>(device.impl_->mixer)) {
  if (clip) {
    attach(std::move(clip));
  }
}

AudioTrack::~AudioTrack() = default;
AudioTrack::AudioTrack(AudioTrack &&) noexcept = default;
AudioTrack &AudioTrack::operator=(AudioTrack &&) noexcept = default;

void AudioTrack::attach(AudioClip clip) {
  stop();
  require(MIX_SetTrackAudio(impl_->track.get(),
                            clip ? clip.data_->audio.get() : nullptr));
  impl_->clip = std::move(clip);
}

void AudioTrack::play(bool loop, double fadeInSeconds) {
  if (!isLoaded() || isPlaying()) {
    return;
  }
  if (MIX_TrackPaused(impl_->track.get())) {
    resume();
    return;
  }
  PlayOptions options;
  require(options.id != 0);
  require(SDL_SetNumberProperty(options.id, MIX_PROP_PLAY_START_FRAME_NUMBER,
                                impl_->startFrame));
  require(SDL_SetNumberProperty(options.id,
                                MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER,
                                impl_->fadeMilliseconds(fadeInSeconds)));
  require(SDL_SetNumberProperty(options.id, MIX_PROP_PLAY_LOOPS_NUMBER,
                                loop ? -1 : 0));
  require(MIX_PlayTrack(impl_->track.get(), options.id));
}

void AudioTrack::restart() {
  if (!isLoaded()) {
    return;
  }
  require(MIX_PlayTrack(impl_->track.get(), 0));
  impl_->startFrame = 0;
}

void AudioTrack::pause() { require(MIX_PauseTrack(impl_->track.get())); }

void AudioTrack::resume() {
  if (MIX_TrackPaused(impl_->track.get())) {
    require(MIX_ResumeTrack(impl_->track.get()));
  }
}

void AudioTrack::stop() {
  require(MIX_StopTrack(impl_->track.get(), 0));
  impl_->startFrame = 0;
}

void AudioTrack::fadeOut(double seconds) {
  auto *track = impl_->track.get();
  require(MIX_StopTrack(
      track, MIX_TrackMSToFrames(track, impl_->fadeMilliseconds(seconds))));
}

void AudioTrack::setVolume(float volume) {
  require(MIX_SetTrackGain(impl_->track.get(), volume));
}

void AudioTrack::setRate(double rate) {
  if (!std::isfinite(rate) || rate <= 0) {
    throw std::invalid_argument("Invalid playback rate");
  }
  require(
      MIX_SetTrackFrequencyRatio(impl_->track.get(), static_cast<float>(rate)));
  impl_->rate = rate;
}

void AudioTrack::seek(double seconds) {
  if (!isLoaded()) {
    return;
  }
  if (!std::isfinite(seconds)) {
    throw std::invalid_argument("Invalid seek position");
  }
  const auto &data = *impl_->clip.data_;
  const auto frame =
      seconds >= duration()
          ? data.frames
          : static_cast<Sint64>(std::max(0., seconds) * data.sampleRate);
  require(MIX_SetTrackPlaybackPosition(impl_->track.get(), frame));
  impl_->startFrame = frame;
}

double AudioTrack::position() const {
  if (!isLoaded()) {
    return 0;
  }
  return static_cast<double>(MIX_GetTrackPlaybackPosition(impl_->track.get())) /
         impl_->clip.data_->sampleRate;
}
double AudioTrack::duration() const { return impl_->clip.duration(); }
bool AudioTrack::isLoaded() const { return bool(impl_->clip); }

bool AudioTrack::isPlaying() const {
  return MIX_TrackPlaying(impl_->track.get());
}

bool AudioTrack::isLooping() const {
  return MIX_GetTrackLoops(impl_->track.get()) == -1;
}

bool AudioTrack::isFading() const {
  return MIX_GetTrackFadeFrames(impl_->track.get()) != 0;
}
} // namespace dnx::render

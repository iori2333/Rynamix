#include "dnx/audio.h"
#include "dnx/hit_sound.h"
#include "dnx/resources.h"
#include <SDL3_mixer/SDL_mixer.h>
#include <algorithm>
#include <chrono>
#include <future>
#include <memory>
#include <stdexcept>

namespace dnx {
namespace {
void require(bool success) {
  if (!success) {
    throw std::runtime_error(SDL_GetError());
  }
}
struct QuitMixer {
  ~QuitMixer() { MIX_Quit(); }
};
} // namespace
struct Audio::Impl {
  using Decoded = std::shared_ptr<MIX_Audio>;

  QuitMixer runtime;
  std::unique_ptr<MIX_Mixer, decltype(&MIX_DestroyMixer)> mixer{
      nullptr, MIX_DestroyMixer};
  Decoded audio;
  std::unique_ptr<MIX_Track, decltype(&MIX_DestroyTrack)> track{
      nullptr, MIX_DestroyTrack};
  std::unique_ptr<MIX_Audio, decltype(&MIX_DestroyAudio)> failureSound{
      nullptr, MIX_DestroyAudio};
  std::unique_ptr<MIX_Track, decltype(&MIX_DestroyTrack)> failureTrack{
      nullptr, MIX_DestroyTrack};
  std::unique_ptr<HitSound> hitSound;
  int sourceRate = 0;
  double duration = 0;
  double rate = 1;
  Sint64 startFrame = 0;
  // Keep the gameplay track available when a preview or results cue takes over.
  ResourceId songPath;
  Decoded song;
  // Destroy this before the mixer and its runtime, including on shutdown.
  std::future<Decoded> songLoading;

  static Decoded decode(MIX_Mixer *mixer, const ResourceId &file) {
    auto *data =
        MIX_LoadAudio_IO(mixer, resources().open(file).release(), true, true);
    require(data != nullptr);
    return {data, MIX_DestroyAudio};
  }

  void attach(Decoded data) {
    SDL_AudioSpec source{};
    require(MIX_GetAudioFormat(data.get(), &source));
    require(MIX_SetTrackAudio(track.get(), data.get()));
    sourceRate = source.freq;
    duration = static_cast<double>(MIX_GetAudioDuration(data.get())) /
               sourceRate;
    audio = std::move(data);
  }
};
Audio::Audio() = default;
Audio::~Audio() = default;
void Audio::init() {
  require(MIX_Init());
  impl_ = std::make_unique<Impl>();
  impl_->mixer.reset(
      MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr));
  require(impl_->mixer != nullptr);
  impl_->track.reset(MIX_CreateTrack(impl_->mixer.get()));
  require(impl_->track != nullptr);
  impl_->hitSound = std::make_unique<HitSound>(
      impl_->mixer.get(), gameAssets / "audio" / "hit.ogg",
      gameAssets / "audio" / "hit_chain.ogg");
  impl_->failureSound.reset(MIX_LoadAudio_IO(
      impl_->mixer.get(),
      resources().open(gameAssets / "audio" / "dead.ogg").release(), true,
      true));
  require(impl_->failureSound != nullptr);
  impl_->failureTrack.reset(MIX_CreateTrack(impl_->mixer.get()));
  require(impl_->failureTrack != nullptr);
  require(
      MIX_SetTrackAudio(impl_->failureTrack.get(), impl_->failureSound.get()));
}
void Audio::shutdown() { impl_.reset(); }
void Audio::unload() {
  impl_->hitSound->stop();
  require(MIX_StopTrack(impl_->track.get(), 0));
  impl_->startFrame = 0;
  require(MIX_SetTrackAudio(impl_->track.get(), nullptr));
  impl_->audio.reset();
  impl_->duration = 0;
}
void Audio::load(const ResourceId &file) {
  require(MIX_StopTrack(impl_->failureTrack.get(), 0));
  unload();
  impl_->attach(Impl::decode(impl_->mixer.get(), file));
}
void Audio::prepareSong(const ResourceId &file) {
  if (file == impl_->songPath && (impl_->song || impl_->songLoading.valid())) {
    return;
  }
  impl_->songPath = file;
  impl_->song.reset();
  impl_->songLoading =
      std::async(std::launch::async, Impl::decode, impl_->mixer.get(), file);
}
bool Audio::songReady() const {
  return !impl_->songLoading.valid() ||
         impl_->songLoading.wait_for(std::chrono::seconds(0)) ==
             std::future_status::ready;
}
void Audio::loadSong(const ResourceId &file) {
  require(MIX_StopTrack(impl_->failureTrack.get(), 0));
  unload();
  if (impl_->songPath != file) {
    impl_->songLoading = {};
    impl_->song.reset();
    impl_->songPath = file;
  }
  if (!impl_->song) {
    impl_->song = impl_->songLoading.valid()
                      ? impl_->songLoading.get()
                      : Impl::decode(impl_->mixer.get(), file);
  }
  impl_->attach(impl_->song);
}
void Audio::play(bool loop, double fadeInSeconds) {
  if (MIX_TrackPaused(impl_->failureTrack.get())) {
    require(MIX_ResumeTrack(impl_->failureTrack.get()));
  }
  if (!isLoaded() || isPlaying()) {
    return;
  }
  if (MIX_TrackPaused(impl_->track.get())) {
    require(MIX_ResumeTrack(impl_->track.get()));
    return;
  }
  const auto options = SDL_CreateProperties();
  SDL_SetNumberProperty(options, MIX_PROP_PLAY_START_FRAME_NUMBER,
                        impl_->startFrame);
  SDL_SetNumberProperty(
      options, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER,
      static_cast<Sint64>(fadeInSeconds * 1000 * impl_->rate));
  SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, loop ? -1 : 0);
  const bool result = MIX_PlayTrack(impl_->track.get(), options);
  SDL_DestroyProperties(options);
  require(result);
}
void Audio::fadeOut(double seconds) {
  require(MIX_StopTrack(
      impl_->track.get(),
      MIX_TrackMSToFrames(impl_->track.get(),
                          static_cast<Sint64>(seconds * 1000 * impl_->rate))));
}
bool Audio::isFading() const {
  return MIX_GetTrackFadeFrames(impl_->track.get()) != 0;
}
void Audio::pause() {
  impl_->hitSound->stop();
  require(MIX_PauseTrack(impl_->failureTrack.get()));
  require(MIX_PauseTrack(impl_->track.get()));
}
HitSound &Audio::hitSound() { return *impl_->hitSound; }
void Audio::playFailureSound() {
  impl_->hitSound->stop();
  require(MIX_PlayTrack(impl_->failureTrack.get(), 0));
}
bool Audio::isFailureSoundPlaying() const {
  return MIX_TrackPlaying(impl_->failureTrack.get());
}
void Audio::stop() {
  impl_->hitSound->stop();
  require(MIX_StopTrack(impl_->failureTrack.get(), 0));
  require(MIX_StopTrack(impl_->track.get(), 0));
  impl_->startFrame = 0;
}
void Audio::seek(double seconds) {
  impl_->hitSound->stop();
  impl_->startFrame = static_cast<Sint64>(
      std::clamp(seconds, 0.0, impl_->duration) * impl_->sourceRate);
  require(MIX_SetTrackPlaybackPosition(impl_->track.get(), impl_->startFrame));
}
void Audio::setVolume(float volume) {
  require(MIX_SetMixerGain(impl_->mixer.get(), volume));
}
void Audio::setBgmVolume(float volume) {
  require(MIX_SetTrackGain(impl_->track.get(), volume));
}
void Audio::setEffectsVolume(float volume) {
  impl_->hitSound->setVolume(volume);
  require(MIX_SetTrackGain(impl_->failureTrack.get(), volume));
}
void Audio::setRate(double rate) {
  impl_->rate = rate;
  require(
      MIX_SetTrackFrequencyRatio(impl_->track.get(), static_cast<float>(rate)));
}
bool Audio::isLoaded() const { return impl_ && impl_->audio != nullptr; }
bool Audio::isPlaying() const { return MIX_TrackPlaying(impl_->track.get()); }
bool Audio::isLooping() const {
  return MIX_GetTrackLoops(impl_->track.get()) == -1;
}
double Audio::position() const {
  return isLoaded() ? static_cast<double>(
                          MIX_GetTrackPlaybackPosition(impl_->track.get())) /
                          impl_->sourceRate
                    : 0.0;
}
double Audio::duration() const { return impl_->duration; }
} // namespace dnx

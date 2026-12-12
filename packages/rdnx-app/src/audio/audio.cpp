#include "dnx/audio.h"
#include "dnx/hit_sound.h"
#include "dnx/render/audio.h"
#include <chrono>
#include <functional>
#include <future>
#include <stdexcept>
#include <utility>

namespace dnx {
namespace {
render::AudioClip decode(render::AudioDevice &device, const ResourceId &file) {
  try {
    return device.decode(resources().read(file));
  } catch (const std::exception &error) {
    throw std::runtime_error(file.uri() + ": " + error.what());
  }
}
} // namespace

struct Audio::Impl {
  render::AudioDevice device;
  render::AudioTrack music{device};
  render::AudioTrack failure{device,
                             decode(device, gameAssets / "audio" / "dead.ogg")};
  HitSound hits{device, decode(device, gameAssets / "audio" / "hit.ogg"),
                decode(device, gameAssets / "audio" / "hit_chain.ogg")};
  // Keep the gameplay song across previews and result cues. The async future
  // is destroyed first so the worker finishes before its device goes away.
  ResourceId songPath;
  render::AudioClip song;
  std::future<render::AudioClip> loading;
};

Audio::Audio() = default;
Audio::~Audio() = default;
void Audio::init() { impl_ = std::make_unique<Impl>(); }
void Audio::shutdown() { impl_.reset(); }
void Audio::unload() {
  impl_->hits.stop();
  impl_->music.attach({});
}
void Audio::load(const ResourceId &file) {
  impl_->failure.stop();
  unload();
  impl_->music.attach(decode(impl_->device, file));
}
void Audio::prepareSong(const ResourceId &file) {
  if (file == impl_->songPath && (impl_->song || impl_->loading.valid()))
    return;
  auto pending =
      std::async(std::launch::async, decode, std::ref(impl_->device), file);
  impl_->loading = std::move(pending);
  impl_->song = {};
  impl_->songPath = file;
}
bool Audio::songReady() const {
  return !impl_->loading.valid() ||
         impl_->loading.wait_for(std::chrono::seconds(0)) ==
             std::future_status::ready;
}
void Audio::loadSong(const ResourceId &file) {
  impl_->failure.stop();
  unload();
  if (impl_->songPath != file) {
    impl_->loading = {};
    impl_->song = {};
    impl_->songPath = file;
  }
  if (!impl_->song)
    impl_->song = impl_->loading.valid() ? impl_->loading.get()
                                         : decode(impl_->device, file);
  impl_->music.attach(impl_->song);
}
void Audio::play(bool loop, double fadeInSeconds) {
  impl_->failure.resume();
  impl_->music.play(loop, fadeInSeconds);
}
void Audio::fadeOut(double seconds) { impl_->music.fadeOut(seconds); }
bool Audio::isFading() const { return impl_->music.isFading(); }
void Audio::pause() {
  impl_->hits.stop();
  impl_->failure.pause();
  impl_->music.pause();
}
void Audio::playHitSound(NoteType type) { impl_->hits.play(type); }
void Audio::playFailureSound() {
  impl_->hits.stop();
  impl_->failure.restart();
}
bool Audio::isFailureSoundPlaying() const { return impl_->failure.isPlaying(); }
void Audio::stop() {
  impl_->hits.stop();
  impl_->failure.stop();
  impl_->music.stop();
}
void Audio::seek(double seconds) {
  impl_->hits.stop();
  impl_->music.seek(seconds);
}
void Audio::setVolume(float volume) { impl_->device.setVolume(volume); }
void Audio::setBgmVolume(float volume) { impl_->music.setVolume(volume); }
void Audio::setEffectsVolume(float volume) {
  impl_->hits.setVolume(volume);
  impl_->failure.setVolume(volume);
}
void Audio::setRate(double rate) { impl_->music.setRate(rate); }
bool Audio::isLoaded() const { return impl_ && impl_->music.isLoaded(); }
bool Audio::isPlaying() const { return impl_->music.isPlaying(); }
bool Audio::isLooping() const { return impl_->music.isLooping(); }
double Audio::position() const { return impl_->music.position(); }
double Audio::duration() const { return impl_->music.duration(); }
} // namespace dnx

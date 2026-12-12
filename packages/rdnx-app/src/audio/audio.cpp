#include "dnx/audio.h"
#include "dnx/hit_sound.h"
#include "dnx/render/audio.h"
#include "dnx/theme.h"
#include <chrono>
#include <functional>
#include <future>
#include <optional>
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
  render::AudioTrack failure{device};
  std::optional<HitSound> hits;
  float effectsVolume = 1;

  void stopHits() {
    if (hits)
      hits->stop();
  }

  render::AudioClip themeClip(const Theme &theme, std::string_view key) {
    return theme.load(key, [&](const ResourceId &file) {
      auto clip = decode(device, file);
      if (clip.duration() <= 0)
        throw std::invalid_argument("empty theme audio");
      return clip;
    });
  }

  void attachMusic(render::AudioClip clip) {
    failure.stop();
    stopHits();
    music.attach(std::move(clip));
  }

  // Keep the gameplay song across previews and result cues. The async future
  // is destroyed first so the worker finishes before its device goes away.
  ResourceId songPath;
  render::AudioClip song;
  std::future<render::AudioClip> loading;
};

Audio::Audio() = default;
Audio::~Audio() = default;
void Audio::init() { impl_ = std::make_unique<Impl>(); }
void Audio::loadEffects(const Theme &theme) {
  HitSound hits(impl_->device, impl_->themeClip(theme, "audio.effects.hit"),
                impl_->themeClip(theme, "audio.effects.chain"));
  hits.setVolume(impl_->effectsVolume);
  impl_->failure.attach(impl_->themeClip(theme, "audio.effects.failed"));
  impl_->hits = std::move(hits);
}
void Audio::loadMusic(const Theme &theme, std::string_view key) {
  impl_->attachMusic(impl_->themeClip(theme, key));
}
void Audio::shutdown() { impl_.reset(); }
void Audio::unload() {
  impl_->stopHits();
  impl_->music.attach({});
}
void Audio::load(const ResourceId &file) {
  impl_->attachMusic(decode(impl_->device, file));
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
  impl_->stopHits();
  impl_->failure.pause();
  impl_->music.pause();
}
void Audio::playHitSound(NoteType type) {
  if (impl_->hits)
    impl_->hits->play(type);
}
void Audio::playFailureSound() {
  impl_->stopHits();
  impl_->failure.restart();
}
bool Audio::isFailureSoundPlaying() const { return impl_->failure.isPlaying(); }
void Audio::stop() {
  impl_->stopHits();
  impl_->failure.stop();
  impl_->music.stop();
}
void Audio::seek(double seconds) {
  impl_->stopHits();
  impl_->music.seek(seconds);
}
void Audio::setVolume(float volume) { impl_->device.setVolume(volume); }
void Audio::setBgmVolume(float volume) { impl_->music.setVolume(volume); }
void Audio::setEffectsVolume(float volume) {
  impl_->effectsVolume = volume;
  if (impl_->hits)
    impl_->hits->setVolume(volume);
  impl_->failure.setVolume(volume);
}
void Audio::setRate(double rate) { impl_->music.setRate(rate); }
bool Audio::isLoaded() const { return impl_ && impl_->music.isLoaded(); }
bool Audio::isPlaying() const { return impl_->music.isPlaying(); }
bool Audio::isLooping() const { return impl_->music.isLooping(); }
double Audio::position() const { return impl_->music.position(); }
double Audio::duration() const { return impl_->music.duration(); }
} // namespace dnx

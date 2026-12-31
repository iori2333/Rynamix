#include <array>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>

#include <dnx/audio.h>
#include <dnx/hit_sound.h>
#include <dnx/print.h>
#include <dnx/render/audio.h>
#include <dnx/task.h>
#include <dnx/theme.h>

namespace dnx {
namespace {
render::AudioClip
decode(render::AudioDevice &device, const ResourceId &file,
       render::AudioDecode mode = render::AudioDecode::Preload) {
  try {
    return device.decode(resources().read(file), mode);
  } catch (const std::exception &error) {
    throw std::runtime_error(file.uri() + ": " + error.what());
  }
}
} // namespace

struct Audio::Impl {
  render::AudioDevice device;
  render::AudioTrack music{device};
  std::optional<render::AudioTrack> fadingPreview;
  float bgmVolume = 1;
  render::AudioTrack failure{device};
  std::optional<HitSound> hits;
  float effectsVolume = 1;

  // Switching between the two library pages reuses the last two previews.
  struct Preview {
    ResourceId path;
    render::AudioClip clip;
  };

  std::array<Preview, 2> previews;
  ResourceId requestedPreview;
  double previewFade = 0;
  Task<render::AudioClip> previewTask;

  void stopHits() {
    if (hits) {
      hits->stop();
    }
  }

  render::AudioClip
  themeClip(const Theme &theme, std::string_view key,
            render::AudioDecode mode = render::AudioDecode::Preload) {
    return theme.load(key, [&](const ResourceId &file) {
      auto clip = decode(device, file, mode);
      if (clip.duration() <= 0) {
        throw std::invalid_argument("empty theme audio");
      }
      return clip;
    });
  }

  void attachMusic(render::AudioClip clip) {
    fadingPreview.reset();
    previewTask.cancel();
    failure.stop();
    stopHits();
    music.attach(std::move(clip));
  }

  void startPreview() {
    attachMusic(previews.front().clip);
    music.setRate(1);
    music.play(true, previewFade);
  }

  // Tasks must finish before the audio device is destroyed.
  ResourceId songPath;
  render::AudioClip song;
  Task<render::AudioClip> loading;
};

Audio::Audio() = default;
Audio::~Audio() = default;
void Audio::init() { impl_ = std::make_unique<Impl>(); }

void Audio::loadEffects(const Theme &theme) {
  std::map<ResourceId, render::AudioClip> clips;
  const auto effectClip = [&](std::string_view key) {
    return theme.load(key, [&](const ResourceId &file) {
      if (const auto it = clips.find(file); it != clips.end()) {
        return it->second;
      }
      auto clip = decode(impl_->device, file, render::AudioDecode::Preload);
      if (clip.duration() <= 0) {
        throw std::invalid_argument("empty theme audio");
      }
      return clips.emplace(file, std::move(clip)).first->second;
    });
  };
  HitSound hits(impl_->device,
                {effectClip("audio.effects.hit.perfect"),
                 effectClip("audio.effects.hit.good")},
                {effectClip("audio.effects.chain.perfect"),
                 effectClip("audio.effects.chain.good")});
  hits.setVolume(impl_->effectsVolume);
  impl_->failure.attach(impl_->themeClip(theme, "audio.effects.failed"));
  impl_->hits = std::move(hits);
}

void Audio::loadMusic(const Theme &theme, std::string_view key) {
  impl_->attachMusic(
      impl_->themeClip(theme, key, render::AudioDecode::OnDemand));
}

void Audio::shutdown() { impl_.reset(); }

void Audio::unload() {
  impl_->fadingPreview.reset();
  impl_->previewTask.cancel();
  impl_->stopHits();
  impl_->music.attach({});
}

void Audio::clearCache() {
  if (!impl_) {
    return;
  }
  impl_->fadingPreview.reset();
  impl_->previewTask.reset();
  impl_->loading.reset();
  impl_->stopHits();
  impl_->music.attach({});
  impl_->previews = {};
  impl_->requestedPreview.clear();
  impl_->song = {};
  impl_->songPath.clear();
}

void Audio::load(const ResourceId &file) {
  impl_->attachMusic(decode(impl_->device, file));
}

void Audio::playPreview(const ResourceId &file, double fadeInSeconds) {
  if (file.empty()) {
    unload();
    return;
  }
  impl_->requestedPreview = file;
  impl_->previewFade = fadeInSeconds;
  auto &[current, previous] = impl_->previews;
  if (previous.path == file) {
    std::swap(current, previous);
  }
  if (current.path == file) {
    impl_->startPreview();
    return;
  }
  impl_->music.stop();
  impl_->previewTask.start([&device = impl_->device, file] {
    return device.decode(resources().read(file), render::AudioDecode::OnDemand);
  });
}

void Audio::updatePreview() {
  if (!impl_->previewTask.ready()) {
    return;
  }
  try {
    auto clip = impl_->previewTask.get();
    auto &[current, previous] = impl_->previews;
    previous = std::move(current);
    current = {impl_->requestedPreview, std::move(clip)};
    impl_->startPreview();
  } catch (const std::exception &error) {
    dnx::println(stderr, "load preview {}: {}", impl_->requestedPreview.uri(),
                 error.what());
    unload();
  }
}

void Audio::prepareSong(const ResourceId &file) {
  if (file == impl_->songPath && (impl_->song || impl_->loading.valid())) {
    return;
  }
  impl_->loading.start(
      [&device = impl_->device, file] { return decode(device, file); });
  impl_->song = {};
  impl_->songPath = file;
}

bool Audio::songReady() const {
  return !impl_->loading.valid() || impl_->loading.ready();
}

void Audio::loadSong(const ResourceId &file, double previewFadeOut) {
  // Let the outgoing preview finish on its own clock. The song can be
  // attached and positioned immediately without waiting for the fade.
  std::optional<render::AudioTrack> preview;
  if (previewFadeOut > 0 && isPlaying() && isLooping()) {
    preview.emplace(impl_->device);
    preview->setVolume(impl_->bgmVolume);
    std::swap(*preview, impl_->music);
    preview->fadeOut(previewFadeOut);
  }
  impl_->failure.stop();
  unload();
  if (impl_->songPath != file) {
    impl_->loading.cancel();
    impl_->song = {};
    impl_->songPath = file;
  }
  if (!impl_->song) {
    impl_->song = impl_->loading.valid() ? impl_->loading.get()
                                         : decode(impl_->device, file);
  }
  impl_->music.attach(impl_->song);
  impl_->fadingPreview = std::move(preview);
}

void Audio::play(bool loop, double fadeInSeconds) {
  impl_->fadingPreview.reset();
  impl_->failure.resume();
  impl_->music.play(loop, fadeInSeconds);
}

void Audio::fadeOut(double seconds) { impl_->music.fadeOut(seconds); }

bool Audio::isFading() const {
  return impl_->music.isFading() ||
         (impl_->fadingPreview && impl_->fadingPreview->isFading());
}

void Audio::pause() {
  impl_->fadingPreview.reset();
  impl_->stopHits();
  impl_->failure.pause();
  impl_->music.pause();
}

void Audio::playHitSound(NoteType type, Judgment result) {
  if (impl_->effectsVolume > 0 && impl_->hits) {
    impl_->hits->play(type, result);
  }
}

void Audio::playFailureSound() {
  impl_->stopHits();
  impl_->failure.restart();
}

bool Audio::isFailureSoundPlaying() const { return impl_->failure.isPlaying(); }

void Audio::stop() {
  impl_->fadingPreview.reset();
  impl_->previewTask.cancel();
  impl_->stopHits();
  impl_->failure.stop();
  impl_->music.stop();
}

void Audio::seek(double seconds) {
  impl_->stopHits();
  impl_->music.seek(seconds);
}

void Audio::setVolume(float volume) { impl_->device.setVolume(volume); }

void Audio::setBgmVolume(float volume) {
  impl_->bgmVolume = volume;
  impl_->music.setVolume(volume);
  if (impl_->fadingPreview) {
    impl_->fadingPreview->setVolume(volume);
  }
}

void Audio::setEffectsVolume(float volume) {
  impl_->effectsVolume = volume;
  if (impl_->hits) {
    impl_->hits->setVolume(volume);
  }
  impl_->failure.setVolume(volume);
}

void Audio::setRate(double rate) { impl_->music.setRate(rate); }
bool Audio::isLoaded() const { return impl_ && impl_->music.isLoaded(); }
bool Audio::isPlaying() const { return impl_->music.isPlaying(); }
bool Audio::isLooping() const { return impl_->music.isLooping(); }
double Audio::position() const { return impl_->music.position(); }
double Audio::duration() const { return impl_->music.duration(); }
} // namespace dnx

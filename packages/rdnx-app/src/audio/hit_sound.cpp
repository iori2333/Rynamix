#include "dnx/hit_sound.h"
#include "dnx/pathutil.h"
#include <SDL3_mixer/SDL_mixer.h>
#include <stdexcept>
#include <vector>

namespace dnx {
namespace {
void require(bool success) {
  if (!success) {
    throw std::runtime_error(SDL_GetError());
  }
}
constexpr auto hitTag = "note-hit";
} // namespace
struct HitSound::Impl {
  MIX_Mixer *mixer;
  std::unique_ptr<MIX_Audio, decltype(&MIX_DestroyAudio)> sound{
      nullptr, MIX_DestroyAudio};
  using Voice = std::unique_ptr<MIX_Track, decltype(&MIX_DestroyTrack)>;
  std::vector<Voice> voices;
  float volume = 1;
  std::size_t nextVoice = 0;
  explicit Impl(MIX_Mixer *value) : mixer(value) {}
};
HitSound::HitSound(MIX_Mixer *mixer, const std::filesystem::path &file)
    : impl_(std::make_unique<Impl>(mixer)) {
  impl_->sound.reset(MIX_LoadAudio(mixer, pathToUtf8(file).c_str(), true));
  require(impl_->sound != nullptr);
  for (int i = 0; i < 2; ++i) {
    Impl::Voice voice{MIX_CreateTrack(mixer), MIX_DestroyTrack};
    require(voice != nullptr);
    require(MIX_SetTrackAudio(voice.get(), impl_->sound.get()));
    require(MIX_TagTrack(voice.get(), hitTag));
    impl_->voices.push_back(std::move(voice));
  }
}
HitSound::~HitSound() = default;
void HitSound::play() {
  if (impl_->volume == 0) {
    return;
  }
  auto *track = impl_->voices[impl_->nextVoice].get();
  impl_->nextVoice = (impl_->nextVoice + 1) % impl_->voices.size();
  require(MIX_PlayTrack(track, 0));
}
void HitSound::stop() {
  require(MIX_StopTag(impl_->mixer, hitTag, 0));
  impl_->nextVoice = 0;
}
void HitSound::setVolume(float volume) {
  impl_->volume = volume;
  require(MIX_SetTagGain(impl_->mixer, hitTag, volume));
}
} // namespace dnx

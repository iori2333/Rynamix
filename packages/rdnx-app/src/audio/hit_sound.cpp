#include "dnx/hit_sound.h"
#include <SDL3_mixer/SDL_mixer.h>
#include <array>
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
  using Voice = std::unique_ptr<MIX_Track, decltype(&MIX_DestroyTrack)>;
  struct Sample {
    std::unique_ptr<MIX_Audio, decltype(&MIX_DestroyAudio)> sound{
        nullptr, MIX_DestroyAudio};
    std::vector<Voice> voices;
    std::size_t nextVoice = 0;
  };
  std::array<Sample, 2> samples;
  float volume = 1;
  explicit Impl(MIX_Mixer *value) : mixer(value) {}
};
HitSound::HitSound(MIX_Mixer *mixer, const ResourceId &tap,
                   const ResourceId &chain)
    : impl_(std::make_unique<Impl>(mixer)) {
  const std::array files{tap, chain};
  for (std::size_t index = 0; index < files.size(); ++index) {
    auto &sample = impl_->samples[index];
    sample.sound.reset(MIX_LoadAudio_IO(
        mixer, resources().open(files[index]).release(), true, true));
    require(sample.sound != nullptr);
    for (int i = 0; i < 2; ++i) {
      Impl::Voice voice{MIX_CreateTrack(mixer), MIX_DestroyTrack};
      require(voice != nullptr);
      require(MIX_SetTrackAudio(voice.get(), sample.sound.get()));
      require(MIX_TagTrack(voice.get(), hitTag));
      sample.voices.push_back(std::move(voice));
    }
  }
}
HitSound::~HitSound() = default;
void HitSound::play(NoteType type) {
  if (impl_->volume == 0) {
    return;
  }
  auto &sample = impl_->samples[type == NoteType::Chain ? 1 : 0];
  auto *track = sample.voices[sample.nextVoice].get();
  sample.nextVoice = (sample.nextVoice + 1) % sample.voices.size();
  require(MIX_PlayTrack(track, 0));
}
void HitSound::stop() {
  require(MIX_StopTag(impl_->mixer, hitTag, 0));
  for (auto &sample : impl_->samples) {
    sample.nextVoice = 0;
  }
}
void HitSound::setVolume(float volume) {
  impl_->volume = volume;
  require(MIX_SetTagGain(impl_->mixer, hitTag, volume));
}
} // namespace dnx

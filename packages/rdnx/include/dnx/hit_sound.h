#pragma once

#include <dnx/game/model.h>
#include <dnx/render/audio.h>

namespace dnx {
class HitSound {
public:
  HitSound(render::AudioDevice &device, const render::AudioClip &tap,
           const render::AudioClip &chain);
  void play(NoteType type);
  void stop();
  void setVolume(float volume);

private:
  render::VoicePool tap_, chain_;
};
} // namespace dnx

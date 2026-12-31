#pragma once

#include <dnx/game/model.h>
#include <dnx/render/audio.h>

namespace dnx {
struct HitSamples {
  render::AudioClip perfect;
  render::AudioClip good;
};

class HitSound {
public:
  HitSound(render::AudioDevice &device, const HitSamples &tap,
           const HitSamples &chain);
  void play(NoteType type, Judgment result = Judgment::Perfect);
  void stop();
  void setVolume(float volume);

private:
  render::VoicePool tapPerfect_, tapGood_, chainPerfect_, chainGood_;
};
} // namespace dnx

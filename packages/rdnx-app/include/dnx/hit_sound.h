#pragma once
#include "dnx/game/model.h"
#include "dnx/resources.h"
#include <memory>

struct MIX_Mixer;

namespace dnx {
class HitSound {
public:
  HitSound(MIX_Mixer *mixer, const ResourceId &tap, const ResourceId &chain);
  ~HitSound();
  void play(NoteType type);
  void stop();
  void setVolume(float volume);

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace dnx

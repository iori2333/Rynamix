#pragma once
#include <filesystem>
#include <memory>

struct MIX_Mixer;

namespace dnx {
class HitSound {
public:
  HitSound(MIX_Mixer *mixer, const std::filesystem::path &file);
  ~HitSound();
  void play();
  void stop();
  void setVolume(float volume);

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace dnx

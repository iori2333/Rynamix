#include <stdexcept>

#include <dnx/render/audio.h>

namespace dnx::render {
VoicePool::VoicePool(AudioDevice &device, const AudioClip &clip,
                     std::size_t count) {
  if (!clip || !count) {
    throw std::invalid_argument(
        "Expected an audio clip and at least one voice");
  }
  voices_.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    voices_.emplace_back(device, clip);
  }
}

void VoicePool::play() {
  if (volume_ == 0) {
    return;
  }
  voices_[next_].restart();
  next_ = (next_ + 1) % voices_.size();
}

void VoicePool::stop() {
  for (auto &voice : voices_) {
    voice.stop();
  }
  next_ = 0;
}

void VoicePool::setVolume(float volume) {
  for (auto &voice : voices_) {
    voice.setVolume(volume);
  }
  volume_ = volume;
}
} // namespace dnx::render

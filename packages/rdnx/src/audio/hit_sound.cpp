#include <dnx/hit_sound.h>

namespace dnx {
HitSound::HitSound(render::AudioDevice &device, const render::AudioClip &tap,
                   const render::AudioClip &chain)
    : tap_(device, tap, 2), chain_(device, chain, 2) {}

void HitSound::play(NoteType type) {
  (type == NoteType::Chain ? chain_ : tap_).play();
}

void HitSound::stop() {
  tap_.stop();
  chain_.stop();
}

void HitSound::setVolume(float volume) {
  tap_.setVolume(volume);
  chain_.setVolume(volume);
}
} // namespace dnx

#include <dnx/hit_sound.h>

namespace dnx {
HitSound::HitSound(render::AudioDevice &device, const HitSamples &tap,
                   const HitSamples &chain)
    : tapPerfect_(device, tap.perfect, 2), tapGood_(device, tap.good, 2),
      chainPerfect_(device, chain.perfect, 2),
      chainGood_(device, chain.good, 2) {}

void HitSound::play(NoteType type, Judgment result) {
  const bool good = result == Judgment::Good;
  auto &pool = type == NoteType::Chain ? (good ? chainGood_ : chainPerfect_)
                                       : (good ? tapGood_ : tapPerfect_);
  pool.play();
}

void HitSound::stop() {
  tapPerfect_.stop();
  tapGood_.stop();
  chainPerfect_.stop();
  chainGood_.stop();
}

void HitSound::setVolume(float volume) {
  tapPerfect_.setVolume(volume);
  tapGood_.setVolume(volume);
  chainPerfect_.setVolume(volume);
  chainGood_.setVolume(volume);
}
} // namespace dnx

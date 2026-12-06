#include "dnx/hit_sound.h"
#include "dnx/resources.h"
#include "runtime.h"
#include "test.h"
#include <SDL3_mixer/SDL_mixer.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <print>
#include <stdexcept>
#include <vector>

int testMain(int, char **) {
  using namespace dnx;
  test::SdlRuntime runtime(SDL_INIT_AUDIO);
  expect(MIX_Init(), "offline mixer runtime initializes");
  {
    SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 48000};
    std::unique_ptr<MIX_Mixer, decltype(&MIX_DestroyMixer)> mixer(
        MIX_CreateMixer(&spec), MIX_DestroyMixer);
    expect(mixer != nullptr, "offline mixer starts");
    HitSound sound(mixer.get(), gameAssets / "audio" / "hit.ogg");
    auto render = [&] {
      std::vector<float> pcm(4800);
      expect(MIX_Generate(mixer.get(), pcm.data(),
                          static_cast<int>(pcm.size() * sizeof(float))) >= 0,
             "native mixer generates hit audio");
      return pcm;
    };
    auto energy = [](const auto &pcm) {
      return std::inner_product(pcm.begin(), pcm.end(), pcm.begin(), 0.0);
    };
    sound.setVolume(.25f);
    sound.play();
    const auto single = render();
    expect(energy(single) > .01, "hit sample is audible");
    sound.play();
    sound.play();
    const auto chord = render();
    expect(
        std::abs(energy(chord) / energy(single) - 4) < .01,
        "simultaneous notes mix independently without cutting each other off");
    for (int i = 0; i < 16; ++i) {
      sound.play();
    }
    expect(std::abs(energy(render()) / energy(chord) - 1) < .01,
           "dense chords are capped at two simultaneous hit voices");
    sound.setVolume(.125f);
    sound.play();
    expect(std::abs(energy(render()) / energy(single) - .25) < .01,
           "sound slider changes native mixer gain");
    sound.setVolume(0);
    sound.play();
    expect(energy(render()) == 0, "zero sound volume is silent");
    sound.setVolume(.25f);
    sound.play();
    sound.stop();
    expect(energy(render()) == 0, "stopping clears all active hit voices");
    sound.play();
    expect(energy(render()) > 0, "hit voices can be reused after stopping");
    expect(MIX_SetMixerGain(mixer.get(), 0),
           "master gain can mute the shared mixer");
    sound.play();
    expect(energy(render()) == 0, "master volume also controls hit sounds");
  }
  MIX_Quit();
  std::println("hit sound mixing, gain, stop and voice reuse checks passed");
  return 0;
}

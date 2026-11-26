#include "dnx/hit_sound.h"
#include "dnx/judgment.h"
#include "dnx/resources.h"
#include "dnx/settings.h"
#include <SDL3_mixer/SDL_mixer.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <print>
#include <stdexcept>
#include <vector>

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
int main() try {
  using namespace dnx;
  expect(SDL_Init(SDL_INIT_AUDIO) && MIX_Init(), "native audio runtime starts");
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
    expect(std::ranges::all_of(single.begin() + 4000, single.end(),
                               [](float sample) { return sample == 0; }),
           "short hit finishes without a lingering tail");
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
  Chart chart;
  chart.leftRegion = RegionType::Mixer;
  chart.rightRegion = RegionType::Pad;
  chart.notes = {{dnx::NoteId{0}, NoteType::Tap, 1, 2, 1},
                 {dnx::NoteId{1}, NoteType::Hold, 2, 2, 1, dnx::NoteId{2}},
                 {dnx::NoteId{2}, NoteType::Sub, 3, 2, 1}};
  chart.notesLeft = {{dnx::NoteId{3}, NoteType::Chain, 1, 2, 1}};
  chart.notesRight = {{dnx::NoteId{4}, NoteType::Tap, 1, 2, 1}};
  JudgmentRun run;
  run.reset(chart, JudgeWindows::forLevel(LevelName::Hard),
            {AutoMode::FullAuto});
  const auto chord = run.advance(1);
  expect(chord.size() == 3,
         "new judgment events include simultaneous notes across all tracks");
  expect(run.advance(1).empty(), "a consumed judgment is not sounded again");
  expect(run.advance(2).front().type == NoteType::Hold,
         "hold press is reported separately");
  expect(run.advance(3).front().type == NoteType::Sub,
         "hold release can be excluded from press sounds");
  run.seek(2.5);
  expect(run.advance(2.5).empty(),
         "seeking reconstructs past judgments without replaying them");
  MIX_Quit();
  SDL_Quit();
  std::println("hit sound mixing, gain, stop and judgment event checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "hit sound check failed: {}", error.what());
  return 1;
}

#include "dnx/hit_sound.h"
#include "dnx/platform.h"
#include "dnx/resources.h"
#include "dnx/tests/test.h"
#include "test_assets.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <print>
#include <stdexcept>
#include <vector>

int testMain() {
  dnx::platform::initialize();
  test::mountAssets();
  using namespace dnx;
  auto device = render::AudioDevice::offline(48000, 1);
  HitSound sound(
      device, device.decode(resources().read(ResourceId("test/hit.wav"))),
      device.decode(resources().read(ResourceId("test/hit_chain.wav"))));
  auto render = [&] {
    std::vector<float> pcm(4800);
    device.mix(pcm);
    return pcm;
  };
  auto energy = [](const auto &pcm) {
    return std::inner_product(pcm.begin(), pcm.end(), pcm.begin(), 0.0);
  };
  sound.setVolume(.25f);
  sound.play(NoteType::Tap);
  const auto single = render();
  expect(energy(single) > 0, "hit sample is audible");
  sound.play(NoteType::Tap);
  sound.play(NoteType::Tap);
  const auto chord = render();
  expect(std::abs(energy(chord) / energy(single) - 4) < .01,
         "simultaneous notes mix independently without cutting each other off");
  sound.play(NoteType::Chain);
  const auto chain = render();
  expect(energy(chain) > 0 && chain != single,
         "Chain has its own audible sample");
  sound.play(NoteType::Hold);
  const auto hold = render();
  expect(hold == single, "Tap and Hold share the same sample");
  sound.play(NoteType::Tap);
  sound.play(NoteType::Chain);
  const auto mixed = render();
  double error = 0;
  for (std::size_t i = 0; i < mixed.size(); ++i) {
    error += std::abs(mixed[i] - single[i] - chain[i]);
  }
  expect(error < .01, "Tap and Chain voices mix independently");
  sound.setVolume(.125f);
  sound.play(NoteType::Tap);
  expect(std::abs(energy(render()) / energy(single) - .25) < .01,
         "sound slider changes native mixer gain");
  sound.setVolume(0);
  sound.play(NoteType::Tap);
  expect(energy(render()) == 0, "zero sound volume is silent");
  sound.setVolume(.25f);
  sound.play(NoteType::Tap);
  sound.play(NoteType::Chain);
  sound.stop();
  expect(energy(render()) == 0, "stopping clears all active hit voices");
  sound.play(NoteType::Tap);
  expect(energy(render()) > 0, "hit voices can be reused after stopping");
  std::println("hit sound mixing, gain, stop and voice reuse checks passed");
  return 0;
}

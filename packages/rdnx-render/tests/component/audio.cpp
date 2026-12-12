#include "dnx/render/audio.h"
#include "dnx/tests/test.h"
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace {
// One second of constant-amplitude 8-bit mono PCM at 8 kHz.
std::vector<std::uint8_t> tone() {
  std::vector<std::uint8_t> bytes{
      'R', 'I', 'F',  'F',  0x64, 0x1f, 0,    0,    'W',  'A', 'V',
      'E', 'f', 'm',  't',  ' ',  16,   0,    0,    0,    1,   0,
      1,   0,   0x40, 0x1f, 0,    0,    0x40, 0x1f, 0,    0,   1,
      0,   8,   0,    'd',  'a',  't',  'a',  0x40, 0x1f, 0,   0};
  bytes.resize(44 + 8000, 160);
  return bytes;
}
} // namespace

int testMain() {
  using namespace dnx::render;
  auto device = AudioDevice::offline(48000, 1);
  std::array<float, 4800> samples;
  auto mix = [&] {
    samples.fill(0);
    device.mix(samples);
    return samples[samples.size() / 2];
  };
  auto clip = device.decode(tone());
  near(clip.duration(), 1, .001, "clip duration uses source rate");
  AudioTrack track(device, clip);
  track.setRate(2);
  track.seek(.25);
  track.play();
  expect(mix() > 0, "decode owns its PCM after releasing the encoded bytes");
  near(track.position(), .45, .01, "rate advances source time");
  track.pause();
  const auto paused = track.position();
  mix();
  near(track.position(), paused, .001, "pause freezes the track");
  track.seek(.5);
  track.resume();
  mix();
  near(track.position(), .7, .01, "seek while paused");
  track.stop();
  track.setRate(1);
  track.play(true, .1);
  expect(track.isLooping() && track.isFading(), "loop with fade-in");
  const auto fading = mix();
  const auto full = mix();
  expect(fading > 0 && fading < full, "fade-in ramps gain");
  track.fadeOut(.05);
  mix();
  expect(!track.isPlaying(), "fade-out stops the track");
  track.attach({});
  expect(!track.isLoaded() && track.duration() == 0, "detach resets duration");
  VoicePool voices(device, clip, 2);
  clip = {};
  voices.play();
  const auto first = mix();
  expect(first > 0, "pool retains its sample");
  voices.play();
  voices.play();
  near(mix(), first * 2, .01, "third trigger reuses a voice");
  voices.setVolume(.5f);
  device.setVolume(.5f);
  near(mix(), first * .5f, .01, "independent mixer and pool gains");
  voices.stop();
  near(mix(), 0, .001, "stopping the pool silences all voices");
  bool rejected = false;
  try {
    (void)device.decode(std::array<std::uint8_t, 3>{1, 2, 3});
  } catch (const std::runtime_error &) {
    rejected = true;
  }
  expect(rejected, "invalid data fails during decode");
  return 0;
}

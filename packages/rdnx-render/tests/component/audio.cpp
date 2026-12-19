#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>

#include <dnx/render/audio.h>
#include <dnx/tests/test.h>

namespace {
// One second of constant-amplitude 8-bit mono PCM.
std::vector<std::uint8_t> tone(std::uint32_t rate = 8000) {
  std::vector<std::uint8_t> bytes{
      'R', 'I', 'F', 'F', 0, 0, 0,   0,   'W', 'A', 'V', 'E', 'f', 'm', 't',
      ' ', 16,  0,   0,   0, 1, 0,   1,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   1,   0,   8, 0, 'd', 'a', 't', 'a', 0,   0,   0,   0};
  const auto write32 = [&](int offset, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
      bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
    }
  };
  write32(4, 36 + rate);
  write32(24, rate);
  write32(28, rate);
  write32(40, rate);
  bytes.resize(44 + rate, 160);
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

  {
    AudioTrack song44(device, device.decode(tone(44100)));
    near(song44.duration(), 1, .001, "duration uses the 44.1 kHz source rate");
    song44.play();
    mix();
    near(song44.position(), .1, .01, "44.1 kHz playback advances");
    song44.stop();
  }
  {
    AudioTrack song(device, device.decode(tone(48000)));
    near(song.duration(), 1, .001, "duration uses the source rate");
    song.play();
    mix();
    song.play();
    near(song.position(), .1, .01, "repeated play preserves position");
    song.stop();
    song.seek(.85);
    song.play();
    mix();
    near(song.position(), .95, .01, "seek while stopped");
    mix();
    expect(!song.isPlaying(), "one-shot playback reaches EOF");
    song.stop();
    song.seek(.95);
    song.play(true);
    mix();
    expect(song.isLooping() && song.isPlaying() && song.position() < .2,
           "a looping track wraps without stopping");
    song.stop();
  }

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
  near(mix(), first * 2, .01, "simultaneous voices mix independently");
  voices.play();
  near(mix(), first * 2, .01, "third trigger reuses a voice");
  voices.setVolume(.5f);
  device.setVolume(.5f);
  near(mix(), first * .5f, .01, "independent mixer and pool gains");
  voices.stop();
  near(mix(), 0, .001, "stopping the pool silences all voices");
  voices.play();
  near(mix(), first * .25f, .01, "voices are reusable after stop");
  voices.setVolume(0);
  near(mix(), 0, .001, "zero pool gain silences active voices");
  return 0;
}

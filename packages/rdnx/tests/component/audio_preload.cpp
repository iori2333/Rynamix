#include <filesystem>
#include <format>
#include <fstream>
#include <numeric>
#include <print>
#include <stdexcept>
#include <vector>

#include <dnx/audio.h>
#include <dnx/hit_sound.h>
#include <dnx/platform.h>
#include <dnx/tests/fixtures.h>
#include <dnx/tests/wait.h>
#include <dnx/theme.h>
#include "test_assets.h"

int testMain() {
  dnx::platform::initialize();
  test::mountAssets();
  dnx::Audio audio;
  audio.init();
  audio.load(test::cue);
  audio.play(true);

  test::TempDirectory fixture;
  const auto &directory = fixture.path;
  const auto file = directory / "song.wav";
  const auto resultCue = test::cue;
  const auto bytes = dnx::resources().read(resultCue);
  {
    std::ofstream stream(file, std::ios::binary);
    expect(static_cast<bool>(
               stream.write(reinterpret_cast<const char *>(bytes.data()),
                            static_cast<std::streamsize>(bytes.size()))),
           "create the preload fixture");
  }
  const dnx::ResourceId songs("audio-preload-fixture");
  dnx::resources().mount(directory, songs);
  const auto song = songs / "song.wav";
  audio.prepareSong(song);
  test::waitUntil([&] { return audio.songReady(); }, std::chrono::seconds(5),
                  "background song preparation completes");
  expect(audio.songReady() && audio.isPlaying() && audio.isLooping(),
         "song decoding finishes in the background while the cue plays");
  const auto waitForPreview = [&] {
    test::waitUntil(
        [&] {
          audio.updatePreview();
          return audio.isPlaying();
        },
        std::chrono::seconds(2), "the most recent preview starts");
  };
  audio.playPreview(songs / "missing.wav", 0);
  audio.playPreview(song, 0);
  waitForPreview();
  expect(std::filesystem::remove(file), "remove the decoded source file");
  audio.playPreview(test::cue, 0);
  waitForPreview();
  audio.playPreview(song, 0);
  expect(audio.duration() > 0 && audio.isPlaying() && audio.isLooping(),
         "switching between two previews reuses the encoded audio");
  audio.loadEffects(dnx::loadThemes(directory).entries.front());
  expect(audio.isPlaying() && audio.isLooping(),
         "loading theme effects preserves preview playback");
  audio.loadSong(song, .35);
  expect(audio.isFading() && !audio.isPlaying() && audio.position() == 0,
         "preview fades independently of the stopped song clock");
  audio.seek(.01);
  expect(audio.isFading(), "positioning the song preserves the preview fade");
  audio.pause();
  expect(!audio.isFading(), "suspending playback also silences the preview");
  audio.playPreview(song, 0);
  audio.loadSong(song, .35);
  audio.play();
  expect(audio.isPlaying() && !audio.isLooping() && !audio.isFading(),
         "starting the song never overlaps a remaining preview");
  audio.load(resultCue);
  audio.play(true);
  audio.prepareSong(song);
  expect(audio.songReady(), "the game song stays ready during results");
  audio.loadSong(song);
  expect(!audio.isPlaying() && audio.position() == 0 && audio.duration() > 0,
         "retry reuses the same decoded data and resets playback");
  audio.unload();
  expect(!audio.isLoaded() && !audio.isPlaying(),
         "a silent chart unloads the previous audio");
  audio.playFailureSound();
  expect(audio.isFailureSoundPlaying(), "failure cue plays on a silent chart");
  audio.pause();
  expect(!audio.isFailureSoundPlaying(), "suspending pauses the failure cue");
  audio.play();
  expect(audio.isFailureSoundPlaying() && !audio.isPlaying(),
         "resume restores the failure cue independently of music");
  audio.stop();
  expect(!audio.isFailureSoundPlaying(), "stopping clears the failure cue");
  audio.prepareSong(songs / "missing.wav");
  test::waitUntil([&] { return audio.songReady(); }, std::chrono::seconds(5),
                  "failed background decode also stops waiting");
  bool failed = false;

  try {
    audio.loadSong(songs / "missing.wav");
  } catch (const std::exception &) {
    failed = true;
  }

  expect(failed && !audio.isLoaded(),
         "failed preload cannot reuse the old song");
  audio.prepareSong(test::cue);
  audio.shutdown();

  // HitSound routing (Tap/Hold vs Chain, Perfect vs Good, volume & stop).
  {
    using namespace dnx;
    auto device = render::AudioDevice::offline(48000, 1);
    const auto hitClip =
        device.decode(resources().read(ResourceId("test/hit.wav")));
    const auto chainClip =
        device.decode(resources().read(ResourceId("test/hit_chain.wav")));
    HitSound sound(device, {hitClip, chainClip}, {chainClip, hitClip});
    auto render = [&] {
      std::vector<float> pcm(4800);
      device.mix(pcm);
      return pcm;
    };
    auto energy = [](const auto &pcm) {
      return std::inner_product(pcm.begin(), pcm.end(), pcm.begin(), 0.0);
    };
    sound.setVolume(.25f);
    sound.play(NoteType::Tap, Judgment::Perfect);
    const auto tapPerfect = render();
    sound.play(NoteType::Tap, Judgment::Good);
    const auto tapGood = render();
    sound.play(NoteType::Hold, Judgment::Perfect);
    const auto holdPerfect = render();
    sound.play(NoteType::Chain, Judgment::Perfect);
    const auto chainPerfect = render();
    sound.play(NoteType::Chain, Judgment::Good);
    const auto chainGood = render();
    expect(energy(tapPerfect) > 0 && energy(tapGood) > 0 &&
               tapPerfect != tapGood && holdPerfect == tapPerfect &&
               chainPerfect == tapGood && chainGood == tapPerfect,
           "Tap/Hold and Chain route Perfect and Good to their respective "
           "samples");
    sound.setVolume(0);
    sound.play(NoteType::Tap, Judgment::Perfect);
    sound.play(NoteType::Tap, Judgment::Good);
    sound.play(NoteType::Chain, Judgment::Perfect);
    sound.play(NoteType::Chain, Judgment::Good);
    expect(energy(render()) == 0, "effects volume applies to all hit samples");
    sound.setVolume(.25f);
    sound.play(NoteType::Tap, Judgment::Good);
    sound.stop();
    expect(energy(render()) == 0, "stopping clears active hit voices");
  }
  std::println("background preparation, failure cue and hit routing passed");
  return 0;
}

#include <filesystem>
#include <format>
#include <fstream>
#include <print>
#include <stdexcept>

#include <dnx/audio.h>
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
  std::println("background preparation and retry reuse passed");
  return 0;
}

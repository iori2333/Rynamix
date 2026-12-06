#include "dnx/audio.h"
#include "fixtures.h"
#include "runtime.h"
#include "wait.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <format>
#include <fstream>
#include <print>
#include <stdexcept>

int testMain(int, char **) {
  test::SdlRuntime runtime(SDL_INIT_AUDIO);
  dnx::Audio audio;
  audio.init();
  audio.load(dnx::gameAssets / "audio" / "result.ogg");
  audio.play(true, .2);
  expect(audio.isPlaying() && audio.isLooping() && audio.isFading(),
         "result BGM starts with a native SDL_mixer fade-in");
  test::waitUntil([&] { return !audio.isFading(); }, std::chrono::seconds(1),
                  "native fade completes");
  expect(audio.isPlaying() && !audio.isFading(),
         "fade-in finishes without stopping the BGM");
  audio.fadeOut(.3);
  expect(audio.isFading() && audio.isPlaying(),
         "fade-out keeps the track playing initially");
  SDL_Delay(100);
  expect(audio.isPlaying() && audio.isFading(),
         "fade-out spans multiple mixer callbacks");
  test::waitUntil([&] { return !audio.isFading(); }, std::chrono::seconds(1),
                  "native fade completes");
  expect(!audio.isPlaying() && !audio.isFading(),
         "native fade-out stops at silence");
  audio.play(true);

  test::TempDirectory fixture;
  const auto &directory = fixture.path;
  const auto file = directory / "song.ogg";
  const auto resultCue = dnx::gameAssets / "audio/result.ogg";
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
  const auto song = songs / "song.ogg";
  audio.prepareSong(song);
  test::waitUntil([&] { return audio.songReady(); }, std::chrono::seconds(5),
                  "background song preparation completes");
  expect(audio.songReady() && audio.isPlaying() && audio.isLooping(),
         "song decoding finishes in the background while the cue plays");
  expect(std::filesystem::remove(file), "remove the decoded source file");
  audio.loadSong(song);
  audio.play();
  expect(audio.isPlaying() && !audio.isLooping(),
         "play the prepared song from its decoded data");
  audio.load(resultCue);
  audio.play(true);
  audio.prepareSong(song);
  expect(audio.songReady(), "the game song stays ready during results");
  audio.loadSong(song);
  expect(!audio.isPlaying() && audio.position() == 0 && audio.duration() > 0,
         "retry reuses the same decoded data and resets playback");
  audio.shutdown();
  std::println("audio fades, background preparation and retry reuse passed");
  return 0;
}

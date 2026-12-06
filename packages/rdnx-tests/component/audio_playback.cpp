#include "dnx/audio.h"
#include "dnx/resources.h"
#include "runtime.h"
#include <SDL3/SDL.h>
#include <print>

#include "wait.h"
void audio() {
  test::SdlRuntime runtime(SDL_INIT_AUDIO);
  (void)dnx::resources().read(dnx::gameAssets / "data/hud/layout.json");
  dnx::resources().mount(DNX_TEST_DIR, dnx::ResourceId("test"));
  {
    dnx::Audio audio;
    audio.init();
    for (int rate : {44100, 48000}) {
      audio.load(dnx::ResourceId("test") / (std::to_string(rate) + ".wav"));
      near(audio.duration(), 1, .001, "Duration must use source sample rate");
      audio.play();
      test::waitUntil([&] { return audio.position() > .06; },
                      std::chrono::seconds(1), "playback advances");
      audio.play();
      check(audio.position() > .06, "Repeated play must preserve position");
      audio.pause();
      const double paused = audio.position();
      // A frozen clock needs an observation interval, not a wait-for-change.
      SDL_Delay(60);
      near(audio.position(), paused, .001, "Pause must freeze position");
      audio.play();
      test::waitUntil([&] { return audio.position() > paused + .03; },
                      std::chrono::seconds(1), "resume advances");
      audio.pause();
      audio.seek(.5);
      audio.play();
      test::waitUntil([&] { return audio.position() > .53; },
                      std::chrono::seconds(1), "paused seek resumes");
      audio.stop();
      audio.seek(.85);
      audio.play();
      test::waitUntil([&] { return !audio.isPlaying(); },
                      std::chrono::seconds(1), "playback reaches EOF");
      audio.stop();
      audio.seek(.4);
      audio.play();
      test::waitUntil([&] { return audio.position() > .43; },
                      std::chrono::seconds(1), "stopped seek resumes");
      audio.unload();
      check(!audio.isLoaded(),
            "Changing to a silent chart must unload previous audio");
    }
  }
}
void previewAudio() {
  test::SdlRuntime runtime(SDL_INIT_AUDIO);
  (void)dnx::resources().read(dnx::gameAssets / "data/hud/layout.json");
  dnx::resources().mount(DNX_TEST_DIR, dnx::ResourceId("test"));
  {
    dnx::Audio audio;
    audio.init();
    audio.load(dnx::ResourceId("test") / "44100.wav");
    audio.seek(.88);
    audio.play(true);
    test::waitUntil([&] { return audio.position() < .5; },
                    std::chrono::seconds(1), "loop wraps at EOF");
    check(audio.isPlaying() && audio.isLooping(),
          "Preview keeps playing across the clip end");
    audio.load(dnx::ResourceId("test") / "48000.wav");
    audio.play();
    check(!audio.isLooping(), "Loading gameplay audio clears preview looping");
    check(audio.position() < .2, "Gameplay audio starts at its beginning");
    audio.seek(.9);
    test::waitUntil([&] { return !audio.isPlaying(); }, std::chrono::seconds(1),
                    "non-looping playback reaches EOF");
  }
  std::println("Preview loop and gameplay transition passed");
}

int testMain(int, char **) {
  audio();
  previewAudio();
  return 0;
}

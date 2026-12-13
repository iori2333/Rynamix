#include <print>

#include <dnx/audio.h>
#include <dnx/platform.h>
#include <dnx/resources.h>
#include <dnx/tests/fixtures.h>
#include <dnx/tests/test.h>
#include <dnx/theme.h>
#include "test_assets.h"

void previewAudio() {
  dnx::Audio audio;
  audio.init();
  audio.load(dnx::ResourceId("test") / "44100.wav");
  audio.play(true);
  check(audio.isPlaying() && audio.isLooping(), "Preview starts in loop mode");
  audio.load(dnx::ResourceId("test") / "48000.wav");
  audio.play();
  check(!audio.isLooping(), "Loading gameplay audio clears preview looping");
  check(audio.position() < .2, "Gameplay audio starts at its beginning");
  audio.unload();
  check(!audio.isLoaded() && !audio.isPlaying(),
        "a silent chart unloads the previous audio");
  std::println("Preview loop and gameplay transition passed");
}

void failureAudio() {
  dnx::Audio audio;
  audio.init();
  test::TempDirectory themes;
  const auto catalog = dnx::loadThemes(themes.path);
  audio.loadEffects(catalog.entries.front());
  audio.playFailureSound();
  check(audio.isFailureSoundPlaying(), "Failure cue plays on a silent chart");
  audio.pause();
  check(!audio.isFailureSoundPlaying(), "Suspending pauses the failure cue");
  audio.play();
  check(audio.isFailureSoundPlaying() && !audio.isPlaying(),
        "Resume restores the failure cue independently of music");
  audio.stop();
  check(!audio.isFailureSoundPlaying(), "Stopping clears the failure cue");
}

int testMain() {
  dnx::platform::initialize();
  test::mountAssets();
  previewAudio();
  failureAudio();
  return 0;
}

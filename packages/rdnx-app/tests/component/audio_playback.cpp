#include "dnx/audio.h"
#include "dnx/platform.h"
#include "dnx/resources.h"
#include "dnx/tests/wait.h"
#include "test_assets.h"
#include <print>
#include <thread>

void audio() {
  dnx::Audio audio;
  audio.init();
  for (int rate : {48000, 44100}) {
    audio.load(dnx::ResourceId("test") / (std::to_string(rate) + ".wav"));
    near(audio.duration(), 1, .001, "Duration must use source sample rate");
    if (rate == 48000)
      continue;
    audio.play();
    test::waitUntil([&] { return audio.position() > .06; },
                    std::chrono::seconds(1), "playback advances");
    audio.play();
    check(audio.position() > .06, "Repeated play must preserve position");
    audio.pause();
    const double paused = audio.position();
    // A frozen clock needs an observation interval, not a wait-for-change.
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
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
    test::waitUntil([&] { return !audio.isPlaying(); }, std::chrono::seconds(1),
                    "playback reaches EOF");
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
void previewAudio() {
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
  std::println("Preview loop and gameplay transition passed");
}

void failureAudio() {
  dnx::Audio audio;
  audio.init();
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
  audio();
  previewAudio();
  failureAudio();
  return 0;
}

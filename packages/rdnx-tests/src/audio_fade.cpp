#include "dnx/audio.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <print>
#include <stdexcept>

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
int main() try {
  expect(SDL_Init(SDL_INIT_AUDIO), "audio runtime initializes");
  dnx::Audio audio;
  audio.init();
  audio.load(std::filesystem::path(DNX_SONGS_DIR).parent_path() / "bgm" /
             "result.ogg");
  audio.play(true, .2);
  expect(audio.isPlaying() && audio.isLooping() && audio.isFading(),
         "result BGM starts with a native SDL_mixer fade-in");
  SDL_Delay(300);
  expect(audio.isPlaying() && !audio.isFading(),
         "fade-in finishes without stopping the BGM");
  audio.fadeOut(.3);
  expect(audio.isFading() && audio.isPlaying(),
         "fade-out keeps the track playing initially");
  SDL_Delay(100);
  expect(audio.isPlaying() && audio.isFading(),
         "fade-out spans multiple mixer callbacks");
  SDL_Delay(300);
  expect(!audio.isPlaying() && !audio.isFading(),
         "native fade-out stops at silence");
  audio.play(true, .15);
  SDL_Delay(250);
  expect(audio.isPlaying() && !audio.isFading(),
         "a new result track fades back in after the prior fade-out");
  audio.shutdown();
  SDL_Quit();
  std::println("audio fade-in / fade-out checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "audio fade check failed: {}", error.what());
  return 1;
}

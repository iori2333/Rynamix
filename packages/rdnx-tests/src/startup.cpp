#include "dnx/app.h"
#include <chrono>
#include <filesystem>
#include <format>
#include <print>
#include <stdexcept>

namespace {
void expect(bool value, const char *message) {
  if (!value) {
    throw std::runtime_error(message);
  }
}
} // namespace

int main() try {
  const auto settings =
      std::filesystem::temp_directory_path() /
      std::format("rdnx-startup-{}.json",
                  std::chrono::steady_clock::now().time_since_epoch().count());
  const auto packages = std::filesystem::path(DNX_MUSIC_FIXTURES) / "external";
  dnx::ViewerSettings preferences;
  preferences.librarySelection.filter = dnx::MusicFilter::BuiltIn;
  preferences.save(settings);
  for (bool earlyClick : {true, false}) {
    dnx::App app;
    expect(app.init(dnx::ResourceId("packages/index.json"), settings, packages,
                    dnx::StartupMode::Interactive),
           "startup initializes");
    expect(app.stage() == 4 && !app.state().libraryLoaded,
           "startup appears before content is published");
    expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
           "intro loops while loading");
    if (!earlyClick) {
      app.runFor(.8);
      expect(app.stage() == 4 && app.state().libraryLoaded &&
                 !app.transitioning(),
             "loaded content waits for user input");
      expect(app.state().audio.position() > .2 && app.state().audio.isLooping(),
             "intro keeps playing until the user activates the screen");
      expect(app.screenshot("startup-ready.png"), "startup image is captured");
    }
    SDL_Event input{};
    if (earlyClick) {
      input.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
      input.button.button = SDL_BUTTON_LEFT;
      input.button.down = true;
      input.button.windowID =
          SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
    } else {
      input.type = SDL_EVENT_FINGER_DOWN;
      input.tfinger.x = .5;
      input.tfinger.y = .5;
      input.tfinger.windowID =
          SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
    }
    SDL_PushEvent(&input);
    app.runFor(1.5);
    expect(
        app.state().libraryLoaded && app.stage() == 0 && !app.transitioning(),
        "mouse and touch both enter song selection after loading and fading");
    expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
           "song preview replaces intro and loops after entering the library");
    app.shutdown();
  }
  std::filesystem::remove(settings);
  std::println("startup loading, input gates, audio and transitions passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "startup: {}", error.what());
  return 1;
}

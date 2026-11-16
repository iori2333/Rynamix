#include "dnx/platform.h"
#include "dnx/pathutil.h"
#include "dnx/resources.h"
#include <array>
#include <format>
#include <print>
#include <stdexcept>

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
int main() try {
  using namespace dnx;
  expect(SDL_Init(SDL_INIT_VIDEO), "SDL initializes for platform services");
  platform::initialize();
  auto *window = platform::createWindow("platform checks", 1280, 720);
  expect(window != nullptr, "platform creates the game window");
  const auto file =
      std::filesystem::temp_directory_path() /
      pathFromUtf8(std::format("rdnx-资源-{}.bin", SDL_GetTicksNS()));
  const std::array<std::uint8_t, 6> expected{0, 1, 127, 128, 254, 255};
  platform::writeFile(file, expected);
  expect(platform::readFile(file) ==
             platform::FileBytes(expected.begin(), expected.end()),
         "shared IO round trips binary data through a Unicode path");
  std::filesystem::remove(file);
  expect(!platform::settingsFile().empty(),
         "platform provides a writable settings path");
  const auto image =
      resources().read(gameAssets / "images/hud" / "_mp_background_1.png");
  expect(image.size() > 8 && image[0] == 137 && image[1] == 80,
         "shared resources load through the platform interface");
  {
    platform::LifecycleMonitor monitor;
    for (const auto type :
         {SDL_EVENT_WINDOW_MINIMIZED, SDL_EVENT_WILL_ENTER_BACKGROUND,
          SDL_EVENT_WINDOW_RESTORED, SDL_EVENT_DID_ENTER_FOREGROUND}) {
      SDL_Event event{};
      event.type = type;
      expect(SDL_PushEvent(&event),
             "lifecycle notification enters the SDL event stream");
    }
    const auto changes = monitor.takeEvents();
    expect(changes == std::vector{platform::LifecycleEvent::Suspend,
                                  platform::LifecycleEvent::Resume},
           "native notifications map to ordered platform-neutral lifecycle "
           "events");
    expect(monitor.takeEvents().empty(), "lifecycle events are consumed once");
  }
  SDL_DestroyWindow(window);
  SDL_Quit();
  std::println("platform file IO, paths, window and lifecycle checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "platform check failed: {}", error.what());
  return 1;
}

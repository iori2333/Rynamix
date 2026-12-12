#include "dnx/platform.h"
#include "dnx/pathutil.h"
#include "dnx/tests/fixtures.h"
#include "dnx/tests/runtime.h"
#include <array>
#include <format>
#include <print>
#include <stdexcept>

int testMain() {
  dnx::platform::initialize();
  using namespace dnx;
  test::SdlRuntime runtime(SDL_INIT_VIDEO);
  platform::initialize();
  auto *window = platform::createWindow("platform checks", 1280, 720);
  expect(window != nullptr, "platform creates the game window");
  test::TempDirectory fixture;
  const auto file = fixture.path / pathFromUtf8("资源.bin");
  const std::array<std::uint8_t, 6> expected{0, 1, 127, 128, 254, 255};
  platform::writeFile(file, expected);
  expect(platform::readFile(file) ==
             platform::FileBytes(expected.begin(), expected.end()),
         "shared IO round trips binary data through a Unicode path");
  expect(!platform::settingsFile().empty(),
         "platform provides a writable settings path");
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
  std::println("platform file IO, paths, window and lifecycle checks passed");
  return 0;
}

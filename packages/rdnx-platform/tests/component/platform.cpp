#include <array>
#include <format>
#include <print>
#include <stdexcept>

#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/tests/fixtures.h>
#include <dnx/tests/runtime.h>
#include <dnx/window.h>

int testMain() {
  dnx::platform::initialize();
  using namespace dnx;
  test::SdlRuntime runtime(SDL_INIT_VIDEO);
  platform::initialize();
  auto *window = platform::createWindow("platform checks", 1280, 720);
  expect(window != nullptr, "platform creates the game window");
  expect(platform::windowMetrics(window).has_value(),
         "window has valid dimensions");
  const platform::WindowMetrics scaled{800, 600, 1200, 901};
  const auto touch = scaled.touchToWindow(.25f, .5f);
  const auto pixel = scaled.toPixels(touch.x, touch.y);
  near(pixel.x, 300, .001, "fractional horizontal pixel scale");
  near(pixel.y, 450.5, .001, "vertical scale uses its own pixel extent");
  const auto before = platform::ticks();
  const auto eventTime = SDL_GetTicksNS();
  expect(before.count() <= eventTime && eventTime <= platform::ticks().count(),
         "input events and simulation share a monotonic time base");
  expect(platform::localTime(std::chrono::milliseconds(1796500000000))
                 .has_value() &&
             !platform::localTime(std::chrono::milliseconds::max()),
         "replay dates reject out-of-range timestamps");
  constexpr std::array<std::uint8_t, 9> check{'1', '2', '3', '4', '5',
                                              '6', '7', '8', '9'};
  expect(platform::crc32(check) == 0xcbf43926u,
         "standard CRC32 for replay signatures");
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

#include <exception>

#include <SDL3/SDL_main.h>

#include <dnx/app.h>
#include <dnx/platform.h>
#include <dnx/print.h>

int SDLCALL SDL_main(int, char **) try {
  dnx::platform::initialize();
  dnx::App app;
  if (!app.init(dnx::StartupMode::Interactive)) {
    app.shutdown();
    return 1;
  }
  app.run();
  app.shutdown();
  return 0;
} catch (const std::exception &error) {
  dnx::println(stderr, "rdnx: {}", error.what());
  return 1;
}

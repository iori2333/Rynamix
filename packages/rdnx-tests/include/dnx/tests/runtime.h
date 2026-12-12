#pragma once
#include "dnx/tests/test.h"
#include <SDL3/SDL.h>
namespace test {
class SdlRuntime {
public:
  explicit SdlRuntime(SDL_InitFlags flags) {
    expect(SDL_Init(flags), SDL_GetError());
  }
  SdlRuntime(const SdlRuntime &) = delete;
  SdlRuntime &operator=(const SdlRuntime &) = delete;
  ~SdlRuntime() { SDL_Quit(); }
};
} // namespace test

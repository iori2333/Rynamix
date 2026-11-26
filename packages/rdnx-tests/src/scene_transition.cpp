#include "dnx/scene_transition.h"
#include "dnx/scene_presentation.h"
#include <cmath>
#include <memory>
#include <print>
#include <stdexcept>

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
int main() try {
  for (const double loadingTime : {.01, .8, 3.0}) {
    dnx::SceneTransition transition;
    transition.begin(169, 190);
    expect(transition.opacity() == 1, "outgoing page starts fully visible");
    expect(!transition.update(.175) &&
               std::abs(transition.opacity() - .5f) < .001f,
           "outgoing elements fade independently");
    expect(!transition.update(.175, false) && transition.fadingOut() &&
               transition.opacity() == 0,
           "the outgoing background stays visible while audio is loading");
    expect(!transition.update(loadingTime, false) && transition.fadingOut(),
           "slow audio preparation delays the page switch");
    expect(transition.update(0, true) && transition.opacity() == 0,
           "page switches as soon as audio is ready");
    transition.update(loadingTime);
    expect(transition.active() && transition.opacity() == 0 &&
               transition.shade(169) == 190,
           "loading cannot consume incoming animation time or hide the "
           "background");
    transition.framePrepared();
    transition.update(loadingTime);
    expect(
        transition.opacity() == 0,
        "first prepared frame starts the incoming animation at zero opacity");
    transition.update(.225);
    expect(std::abs(transition.opacity() - .5f) < .001f,
           "new page remains partially transparent halfway through its full "
           "fade-in");
    transition.update(.226);
    expect(!transition.active() && transition.opacity() == 1,
           "new page becomes fully visible after the full fade-in duration");
  }
  {
    using dnx::SceneTransition;
    SceneTransition menu;
    menu.begin(190, 190, SceneTransition::Mode::Menu);
    const double halfFade = SceneTransition::menuFadeDuration / 2;
    expect(!menu.update(halfFade) && std::abs(menu.opacity() - .5f) < .001f &&
               menu.backgroundBlend() == 1,
           "the menu fades its outgoing controls over the same cover");
    expect(menu.update(halfFade, false) && menu.opacity() == 0 &&
               menu.backgroundBlend() == 1,
           "the menu switches without waiting to prepare a different song");
    menu.framePrepared();
    menu.update(0);
    expect(!menu.update(halfFade) && std::abs(menu.opacity() - .5f) < .001f &&
               menu.backgroundBlend() == 1,
           "the menu fades its incoming controls over the same cover");
    expect(!menu.update(halfFade) && !menu.active(),
           "the menu accepts input again after fading in");
  }
  expect(SDL_Init(SDL_INIT_VIDEO), "video runtime initializes");
  dnx::Renderer renderer;
  expect(renderer.init(
             SDL_CreateWindow("transition test", 1280, 720, SDL_WINDOW_HIDDEN),
             1280, 720),
         "renderer initializes");
  dnx::ScenePresentation presentation;
  for (float alpha : {0.f, .25f, .5f, .75f, 1.f}) {
    renderer.beginFrame({35, 65, 95, 255});
    presentation.beginForeground(renderer);
    renderer.fillRect(0, 0, 1280, 720, {255, 255, 255, 255});
    presentation.composeForeground(renderer, alpha);
    const SDL_Rect area{640, 360, 1, 1};
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_RenderReadPixels(renderer.handle(), &area), SDL_DestroySurface);
    SDL_Color pixel;
    SDL_ReadSurfacePixel(surface.get(), 0, 0, &pixel.r, &pixel.g, &pixel.b,
                         &pixel.a);
    expect(std::abs(pixel.r - std::lerp(35.f, 255.f, alpha)) < 2 &&
               std::abs(pixel.g - std::lerp(65.f, 255.f, alpha)) < 2 &&
               std::abs(pixel.b - std::lerp(95.f, 255.f, alpha)) < 2,
           "native foreground compositor fades elements progressively over a "
           "persistent background");
  }
  presentation.clear();
  renderer.shutdown();
  SDL_Quit();
  std::println("scene preparation, native opacity and fade-in checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "scene transition check failed: {}", error.what());
  return 1;
}

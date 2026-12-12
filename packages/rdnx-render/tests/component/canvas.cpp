#include "dnx/render/image.h"
#include "dnx/render/sdl3.h"
#include "dnx/tests/test.h"
#include <array>
#include <cmath>
#include <stdexcept>
#include <string_view>

int testMain() {
  using namespace dnx::render;
  auto device = Device::offscreen({64, 64}, {64, 64});
  expect(device != nullptr, "memory device");
  auto &canvas = device->canvas();
  const auto letterbox = Device::offscreen({1366, 768}, {1920, 1080});
  expect(letterbox != nullptr, "letterboxed device");
  const auto viewport = letterbox->canvas().viewport();
  expect(viewport.valid() && !viewport.contains({0, 0}) &&
             std::abs(viewport.toLogical({683, 384}).x - 960) < .001f,
         "The actual backend viewport includes fractional letterbox offsets");
  const Color red{1, 0, 0, 1}, green{0, 1, 0, 1}, black{0, 0, 0, 1};
  // With an odd number of spare rows SDL places the image at floor(45.5).
  // A full-screen shade and its clip must start on that very same row.
  const auto checkEdge = [&](Size output, int x, int y) {
    auto target = Device::offscreen(output, {1920, 1080});
    auto &c = target->canvas();
    const auto bg =
        target->upload({1, 1}, std::array<std::uint8_t, 4>{255, 255, 255, 255});
    const Rect full{0, 0, 1920, 1080};
    for (bool clipped : {false, true}) {
      c.clear(black);
      c.image(bg.view(), {0, 0, 1, 1}, full);
      expect(target->readPixel(x, y).r > .99f,
             "image reaches the first viewport pixel");
      if (clipped) {
        auto clip = c.clip(full);
        c.fillRect(full, {0, 0, 0, .5f});
      } else
        c.fillRect(full, {0, 0, 0, .5f});
      near(target->readPixel(x, y).r, .5, .015,
           "shade covers the first image pixel");
      near(target->readPixel(x + 1, y + 1).r, .5, .015,
           "shade matches the next row");
    }
  };
  checkEdge({3200, 1891}, 0, 45);
  checkEdge({1366, 768}, 0, 0);
  const Rect all{0, 0, 64, 64};
  constexpr std::string_view svg =
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="8" height="8"><rect width="8" height="8" fill="#00ff00"/></svg>)";
  const auto bytes =
      std::span(reinterpret_cast<const std::uint8_t *>(svg.data()), svg.size());
  auto icon = Image::svg(bytes, {32, 32});
  expect(icon.width() == 32 && icon.height() == 32, "SVG raster size");
  auto thumbnail = icon.scaled({8, 8});
  auto strip = Image::blank({16, 8});
  strip.blit(thumbnail, 0, 0, 16);
  auto texture = device->upload(strip);
  canvas.image(texture.view(), {0, 0, 16, 8}, all);
  expect(device->readPixel(32, 32).g > .9f,
         "Rasterize, scale and upload in memory");
  const auto layer = [](std::string_view source) {
    return Image::svg(
        std::span(reinterpret_cast<const std::uint8_t *>(source.data()),
                  source.size()),
        {8, 8});
  };
  auto background = layer(
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="8" height="8"><rect width="8" height="8" fill="#00ff00" opacity=".5"/></svg>)");
  background.overlay(layer(
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="8" height="8"><rect width="8" height="8" fill="#ff0000" opacity=".5"/></svg>)"));
  auto composite = device->upload(background);
  canvas.clear(black);
  canvas.image(composite.view(), {0, 0, 8, 8}, all);
  const auto blended = device->readPixel(32, 32);
  near(blended.r, .5, .015, "straight-alpha foreground");
  near(blended.g, .25, .015, "half the translucent background remains");
  bool rejected = false;
  try {
    (void)Image::png(bytes, 4096);
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  expect(rejected, "PNG-only inputs reject other image types");
  device->beginFrame(black);
  {
    auto left = canvas.clip({0, 0, 32, 64});
    canvas.fillRect(all, red);
    {
      auto bottom = canvas.clip({0, 32, 64, 32});
      canvas.fillRect(all, green);
    }
    auto target = device->createTarget({64, 64});
    {
      Device::Target pass(*device, target);
      canvas.clear(black);
      canvas.gradient(all, red, green);
      expect(device->readPixel(4, 4).r > .8f &&
                 device->readPixel(4, 60).g > .8f,
             "Gradient order");
    }
    canvas.fillRect({0, 0, 64, 8}, green);
  }
  expect(device->readPixel(2, 2).g > .9f && device->readPixel(2, 10).r > .9f &&
             device->readPixel(2, 35).g > .9f &&
             device->readPixel(40, 3).g < .01f &&
             device->readPixel(40, 35).g < .01f,
         "Targets and nested clips restore the outer clip");
  auto white =
      device->upload({1, 1}, std::array<std::uint8_t, 4>{255, 255, 255, 255});
  const auto view = white.view();
  auto *native = sdl3::texture(white);
  SDL_SetTextureColorMod(native, 12, 34, 56);
  SDL_SetTextureAlphaMod(native, 80);
  SDL_SetTextureBlendMode(native, SDL_BLENDMODE_ADD);
  canvas.clear(black);
  canvas.image(view, {0, 0, 1, 1}, all, red);
  Uint8 r, g, b, a;
  SDL_GetTextureColorMod(native, &r, &g, &b);
  SDL_GetTextureAlphaMod(native, &a);
  expect(r == 12 && g == 34 && b == 56 && a == 80,
         "Image restores the borrowed modulation");
  const std::array<Sprite, 2> batch{
      {{{32, 32}, {64, 64}, {.5f, .5f}, 0, red},
       {{32, 32}, {-32, 32}, {.5f, .5f}, 0, green}}};
  canvas.sprites(view, batch);
  SDL_BlendMode blend{};
  expect(SDL_GetTextureBlendMode(native, &blend) && blend == SDL_BLENDMODE_ADD,
         "Batch restores blend mode");
  expect(device->readPixel(56, 56).r > .9f &&
             device->readPixel(28, 28).g > .9f &&
             device->readPixel(28, 28).r < .01f,
         "Signed sprite size and painter order");
  auto foreign = Device::offscreen({64, 64}, {64, 64});
  foreign->beginFrame(black);
  foreign->canvas().image(view, {0, 0, 1, 1}, all);
  expect(foreign->readPixel(2, 2).r == 0, "Foreign resource rejected");
  auto cached = white;
  white = {};
  expect(view.valid(), "Cached texture retains its view");
  auto middle = device->createTarget({16, 16});
  auto retained = device->createTarget({64, 64});
  auto last = device->createTarget({32, 32});
  const auto stale = retained.view();
  middle = {};
  cached = {};
  last = {};
  expect(!view.valid() && stale.valid(), "Out-of-order texture release");
  device.reset();
  expect(!retained.valid() && !stale.valid() && !sdl3::texture(retained),
         "Device teardown invalidates remaining textures");
  auto replacement = Device::offscreen({64, 64}, {64, 64});
  replacement->beginFrame(black);
  replacement->canvas().image(stale, all, all);
  expect(replacement->readPixel(2, 2).r == 0 && !stale.valid(),
         "Recreating the device never reactivates stale views");
  return 0;
}

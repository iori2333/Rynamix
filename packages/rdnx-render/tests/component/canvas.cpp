#include <array>
#include <cmath>
#include <stdexcept>
#include <string_view>

#include <dnx/render/device.h>
#include <dnx/render/image.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx::render;
  auto device = Device::offscreen({64, 64}, {64, 64});
  expect(device != nullptr, "memory device");
  auto &canvas = device->canvas();
  const auto letterbox = Device::offscreen({137, 77}, {1920, 1080});
  expect(letterbox != nullptr, "letterboxed device");
  const auto viewport = letterbox->canvas().viewport();
  expect(viewport.valid() && !viewport.contains({0, 0}) &&
             std::abs(viewport.toLogical({68.5f, 38.5f}).x - 960) < .001f,
         "The actual backend viewport includes fractional letterbox offsets");
  letterbox->canvas().clear({0, 1, 0, 1});
  const auto fullFrame = letterbox->readPixels(0, 0, letterbox->outputSize());
  expect(fullFrame.size() == 137 * 77 * 4 && fullFrame[1] == 255 &&
             letterbox->canvas().viewport().bounds.x == viewport.bounds.x,
         "Readback includes letterbox pixels and restores the viewport");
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
      } else {
        c.fillRect(full, {0, 0, 0, .5f});
      }
      near(target->readPixel(x, y).r, .5, .015,
           "shade covers the first image pixel");
      near(target->readPixel(x + 1, y + 1).r, .5, .015,
           "shade matches the next row");
    }
  };
  checkEdge({64, 39}, 0, 1);
  checkEdge({137, 77}, 0, 0);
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
  const auto opaqueBand = layer(
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="8" height="8"><rect width="8" height="8" fill="#ffffff" opacity=".2"/><rect y="2" width="8" height="3" fill="#ffffff"/></svg>)");
  const auto bandMargins = opaqueBand.translucentVerticalMargins();
  expect(bandMargins.top == 2 && bandMargins.bottom == 3,
         "translucentVerticalMargins reports top and bottom non-opaque rows");
  const auto allTranslucent = background.translucentVerticalMargins();
  expect(allTranslucent.top == 0 && allTranslucent.bottom == 0,
         "fully translucent images report zero opaque insets");
  const auto allOpaque = icon.translucentVerticalMargins();
  expect(allOpaque.top == 0 && allOpaque.bottom == 0,
         "fully opaque images report zero translucent margins");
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
  canvas.clear(black);
  canvas.image(view, {0, 0, 1, 1}, all, red);
  canvas.image(view, {0, 0, 1, 1}, {2, 3, 1, 1});
  const auto pixels = device->readPixels(1, 3, {2, 1});
  expect(pixels ==
             std::vector<std::uint8_t>{255, 0, 0, 255, 255, 255, 255, 255},
         "Untinted image after a tinted one, read back as RGBA");
  const std::array<Sprite, 2> batch{
      {{{32, 32}, {64, 64}, {.5f, .5f}, 0, red},
       {{32, 32}, {-32, 32}, {.5f, .5f}, 0, green}}};
  canvas.sprites(view, batch);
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
  expect(!retained.valid() && !stale.valid(),
         "Device teardown invalidates remaining textures");
  auto replacement = Device::offscreen({64, 64}, {64, 64});
  replacement->beginFrame(black);
  replacement->canvas().image(stale, all, all);
  expect(replacement->readPixel(2, 2).r == 0 && !stale.valid(),
         "Recreating the device never reactivates stale views");
  return 0;
}

#include <array>
#include <cmath>
#include <memory>
#include <utility>

#include <dnx/render/device.h>
#include <dnx/tests/test.h>
#include <dnx/ui/background.h>

int testMain() {
  auto device = dnx::render::Device::offscreen({1920, 1080}, {1920, 1080});
  expect(device != nullptr, "offscreen device");
  auto &canvas = device->canvas();
  std::array<std::uint8_t, 64> pixels;

  for (unsigned i = 0; i < pixels.size(); i += 4) {
    pixels[i] = 230;
    pixels[i + 1] = 50;
    pixels[i + 2] = 100;
    pixels[i + 3] = 255;
  }

  auto texture = device->upload({4, 4}, pixels);
  dnx::ui::Background background;
  background.setCover(*device, texture, false);
  background.draw(canvas, {}, false, 1, 0, 0);

  for (int x : {0, 960, 1919}) {
    const auto color = device->readPixel(x, 1079);
    expect(std::abs(color.r * 255 - 230) < 1 &&
               std::abs(color.g * 255 - 50) < 1 &&
               std::abs(color.b * 255 - 100) < 1,
           "Background covers the canvas");
  }

  pixels.fill(255);
  auto video = device->upload({4, 4}, pixels);
  background.draw(canvas, video.view(), false, 1, .25f, 0);
  near(device->readPixel(960, 540).g, .75, .01,
       "video takes priority and receives shade");
  background.capture(video);
  background.draw(canvas, {}, false, .5f, 0, 0);
  near(device->readPixel(960, 540).g, .5 + 25. / 255, .015,
       "transition keeps previous frame under the cover");
  canvas.clear({0, 0, 0, 1});
  background.capture(video);
  background.setCover(*device, {}, false);
  background.draw(canvas, {}, false, .75f, 0, 0);
  near(device->readPixel(960, 540).g, .25, .01,
       "without a cover the old frame fades to the clear color");
  const auto frozen = video.view();
  video = {};
  expect(frozen.valid(), "outgoing video stays frozen until the blend ends");
  background.draw(canvas, {}, false, 1, 0, 0);
  expect(!frozen.valid(), "the completed blend releases its frozen frame");
  background.setCover(*device, texture, false);
  background.capture({});
  background.draw(canvas, {}, true, 0, 0, 0);
  near(device->readPixel(960, 540).r, 230. / 255, .01,
       "the same source stays visible even at zero foreground opacity");
  return 0;
}

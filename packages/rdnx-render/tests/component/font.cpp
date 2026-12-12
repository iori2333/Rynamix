#include "dnx/render/font.h"
#include "dnx/render/device.h"
#include "dnx/tests/test.h"
#include <fstream>
#include <iterator>
#include <stdexcept>

int testMain() {
  using namespace dnx;
  std::ifstream input(RDNX_TEST_FONT, std::ios::binary);
  expect(input.good(), "open isolated test font");
  auto data = std::make_shared<std::vector<std::uint8_t>>(
      std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  auto device = render::Device::offscreen({320, 128}, {320, 128});
  expect(device != nullptr, "offscreen text device");
  auto base = render::Font::load(data, 32);
  auto font = render::Font::load(data, 32, base.view());
  const auto fallback = base.view();
  base = {};
  expect(fallback.valid(), "title keeps its fallback alive");
  auto &canvas = device->canvas();
  canvas.clear({0, 0, 0, 1});
  const render::TextRun run{"12345678", font.view()};
  const auto size = canvas.measure(run);
  const auto drawn = canvas.text({0, 0}, run);
  expect(size.width > 0 && size.height > 0 && size.width == drawn.width &&
             size.height == drawn.height && size.baseline > 0,
         "SDL_ttf metrics agree with drawing");
  bool ink = false;
  for (int y = 0; y < size.height && !ink; ++y)
    for (int x = 0; x < size.width && !ink; ++x)
      ink = device->readPixel(x, y).r > 0;
  expect(ink, "SDL_ttf draws visible text within the measured bounds");
  font = {};
  expect(!run.font.valid() && !fallback.valid(), "released font views expire");
  auto larger = render::Font::load(data, 64);
  expect(canvas.measure({run.text, larger.view()}).width > size.width,
         "new size has independent metrics");
  bool rejected = false;
  try {
    (void)render::Font::load(std::make_shared<std::vector<std::uint8_t>>(32, 0),
                             32);
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  expect(rejected, "invalid fonts are rejected by SDL_ttf");
  return 0;
}

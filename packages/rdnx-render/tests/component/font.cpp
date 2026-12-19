#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include <dnx/render/device.h>
#include <dnx/render/font.h>
#include <dnx/tests/test.h>

namespace {
using namespace dnx::render;

void checkBaseline(const Font &font, int scale) {
  // In the fixture font the stacked accents extend above the font ascent.
  // SDL_ttf shifts the entire run to accommodate them, including the H.
  auto target = Device::offscreen({128 * scale, 64 * scale}, {128, 64});
  auto &canvas = target->canvas();
  const auto face = font.view();
  const auto plain = face.inkBounds("H");
  const auto tall = face.inkBounds("HẪ");
  expect(tall.y < 0 && tall.y + tall.h == plain.y + plain.h,
         "overhanging accents keep ink bounds relative to the line origin");
  const auto draw = [&](std::string_view text) {
    canvas.clear({0, 0, 0, 1});
    canvas.text({4, 8}, {text, face});
    const auto rgba = target->readPixels(14 * scale, 0, {1, 56 * scale});
    std::vector<std::uint8_t> column;
    column.reserve(static_cast<std::size_t>(56 * scale));
    for (std::size_t i = 0; i < rgba.size(); i += 4) {
      column.push_back(rgba[i]);
    }
    return column;
  };
  const auto reference = draw("H");
  expect(std::ranges::max(reference) > 127 && reference == draw("HẪ"),
         "adding a tall glyph preserves the first glyph at native density");
}

void checkDensity(const Font &logical, const Font &native, int width,
                  int height) {
  auto scaled = Device::offscreen({width, height}, {128, 64});
  auto reference = Device::offscreen({width, height}, {width, height});
  auto &canvas = scaled->canvas();
  const TextRun run{"Ag", logical.view()};
  const auto metrics = canvas.measure(run);
  const float factor = width / 128.f;
  const Color black{0, 0, 0, 1};
  const auto draw = [&](Canvas &target, FontView font, float scale) {
    target.clear(black);
    auto clip = target.clip({12 * scale, 6 * scale, 34 * scale, 30 * scale});
    const auto drawn = target.text({6 * scale, 4 * scale}, {"Ag", font});
    // This also tests that text draws restore scaling and clipping.
    target.fillRect({0, 31 * scale, 128 * scale, 5 * scale}, {1, 0, 0, 1});
    return drawn;
  };
  const auto drawn = draw(canvas, logical.view(), 1);
  draw(reference->canvas(), native.view(), factor);
  expect(drawn.width == metrics.width && drawn.height == metrics.height &&
             drawn.baseline == metrics.baseline &&
             drawn.lineHeight == metrics.lineHeight &&
             drawn.lineAdvance == metrics.lineAdvance,
         "output density preserves logical text metrics");
  const int w = int(50 * factor);
  const int h = int(38 * factor);
  const auto actual = scaled->readPixels(0, 0, {w, h});
  const auto expected = reference->readPixels(0, 0, {w, h});
  int ink = 0;
  for (std::size_t i = 0; i < actual.size(); i += 4) {
    if (expected[i + 1] > 0) {
      ++ink;
    }
    expect(actual[i] == expected[i] && actual[i + 1] == expected[i + 1],
           "scaled canvas text matches native-size rasterization including "
           "clip edges");
  }
  expect(ink > 0, "reference text has visible glyphs");
}
} // namespace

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
  const auto descenders = canvas.measure({"Hgy", run.font});
  const auto blank = canvas.measure({"", run.font});
  expect(size.lineHeight > 0 && size.lineAdvance >= size.lineHeight &&
             descenders.lineHeight == size.lineHeight &&
             descenders.lineAdvance == size.lineAdvance &&
             descenders.baseline == size.baseline &&
             blank.lineHeight == size.lineHeight &&
             blank.lineAdvance == size.lineAdvance,
         "line advance and baseline also hold for descenders and blank lines");
  const auto bounds = run.font.inkBounds(run.text);
  expect(bounds.h > 0 && bounds.h <= size.height && bounds.w <= size.width &&
             run.font.inkBounds(" ").h == 0,
         "glyph bounds exclude transparent spaces and line padding");
  const auto drawnPixels =
      device->readPixels(0, 0, {int(size.width), int(size.height)});
  bool ink = false;
  for (std::size_t i = 0; i < drawnPixels.size(); i += 4) {
    if (drawnPixels[i] > 0) {
      ink = true;
      break;
    }
  }
  expect(ink, "SDL_ttf draws visible text within the measured bounds");
  checkBaseline(font, 1);
  checkBaseline(font, 2);
  checkDensity(font, render::Font::load(data, 64), 256, 128);
  checkDensity(font, render::Font::load(data, 48), 192, 96);
  checkDensity(font, render::Font::load(data, 16), 64, 32);
  expect(canvas.measure(run).width == size.width,
         "changing density leaves the base face unchanged");
  font = {};
  expect(!run.font.valid() && !fallback.valid(), "released font views expire");
  auto larger = render::Font::load(data, 64);
  expect(canvas.measure({run.text, larger.view()}).width > size.width,
         "new size has independent metrics");
  return 0;
}

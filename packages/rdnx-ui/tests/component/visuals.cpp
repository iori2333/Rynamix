#include <dnx/tests/test.h>
#include <dnx/ui/decoration_view.h>
#include <dnx/ui/icon.h>

namespace {
using namespace dnx::ui;
using namespace dnx::render;

constexpr std::string_view svg =
    R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><rect width="16" height="16" fill="white"/></svg>)";

void icons() {
  auto device = Device::offscreen({192, 192}, {128, 128});
  auto cache = std::make_shared<IconCache>(*device);
  cache->set(IconId::Back, {svg.begin(), svg.end()});
  auto &canvas = device->canvas();
  const auto viewport = canvas.viewport();
  const auto &small = cache->get(IconId::Back, 20, viewport);
  expect(small.w == 32 && small.h == 32,
         "fractional display scale selects the next power of two");
  expect(&small == &cache->get(IconId::Back, 21, viewport),
         "neighboring sizes reuse their raster");
  expect(cache->get(IconId::Back, 21.5f, viewport).w == 64,
         "a fractional pixel above the bucket changes the raster");

  auto high = viewport;
  high.bounds.w = high.bounds.h = 512;
  expect(cache->get(IconId::Back, 24, high).w == 128,
         "high density requests a sharper raster");

  Style style;
  style.icons = cache;
  Icon icon{IconId::Back, 20};
  Context context;
  context.mount(icon);
  context.setStyle(style);
  context.layout(canvas);
  canvas.clear({0, 0, 0, 1});
  icon.setTint({1, 0, 0, 1});
  context.draw(canvas);
  expect(device->readPixel(96, 96).r > .99f &&
             device->readPixel(78, 96).r < .01f,
         "logical icon size is centered in a larger slot");

  icon.setTint({0, 1, 0, 1});
  context.draw(canvas);
  expect(device->readPixel(96, 96).g > .99f &&
             &small == &cache->get(IconId::Back, 20, viewport),
         "tinting reuses the same raster");

  auto old = small.view();
  cache->set(IconId::Back, {svg.begin(), svg.end()});
  expect(!old.valid(), "replacing the theme source drops old size buckets");
  auto current = cache->get(IconId::Back, 20, viewport).view();
  cache->invalidate();
  expect(!current.valid(), "device reset discards uploaded textures");
  current = cache->get(IconId::Back, 20, viewport).view();
  expect(current.valid(), "device reset retains SVG bytes for re-upload");

  cache.reset();
  expect(style.icons.expired() && !current.valid(),
         "old page styles cannot retain a retired device cache");

  auto replacement = Device::offscreen({256, 256}, {128, 128});
  IconCache next(*replacement);
  next.set(IconId::Back, {svg.begin(), svg.end()});
  expect(next.get(IconId::Back, 20, replacement->canvas().viewport()).w == 64,
         "new device uses its own scale");
}

void motion() {
  DecorationMotion motion({0, 0, 480, 480});
  expect(!motion.process(Drag::Begin, {0, 0}, 0),
         "a miss does not capture dragging");
  expect(motion.process(Drag::Begin, {240, 240}, 0), "grab the avatar");
  motion.process(Drag::Move, {320, 240}, 40'000'000);
  motion.process(Drag::End, {320, 240}, 40'000'000);
  expect(motion.moving(), "fast release starts inertial movement");
  motion.update(.05);
  expect(motion.takeCollision() && !motion.takeCollision(),
         "collision is consumed once");
  const auto reflected = motion.origin().x;
  motion.update(.01);
  expect(motion.origin().x < reflected,
         "the avatar bounces back inside the preview");
  const auto point = motion.origin();
  motion.process(Drag::Begin, point, 150'000'000);
  motion.process(Drag::Cancel, point, 160'000'000);
  motion.update(.5);
  expect(!motion.moving() && motion.origin().x == point.x &&
             !motion.process(Drag::End, point, 180'000'000),
         "cancellation releases capture and clears inertia");
}

void layers() {
  auto device = Device::offscreen({64, 64}, {64, 64});
  const auto red =
      device->upload({1, 1}, std::array<std::uint8_t, 4>{255, 0, 0, 255});
  const auto green =
      device->upload({1, 1}, std::array<std::uint8_t, 4>{0, 255, 0, 255});
  DecorationView view;
  view.origin = {32, 32};
  const DecorationQuad quad{-10, -10, 20, 0, 0, 20};
  view.character.sprites.push_back({red.view(), quad, 1, BlendMode::Alpha});
  view.background.sprites.push_back({green.view(), quad, 1, BlendMode::Alpha});
  auto &canvas = device->canvas();
  canvas.clear({0, 0, 0, 1});
  view.draw(canvas, 1);
  expect(device->readPixel(32, 32).r > .99f, "character covers its background");
  view.anchors.background = {5, 0, -1};
  view.draw(canvas, 1);
  expect(device->readPixel(32, 32).g > .99f &&
             device->readPixel(25, 32).r > .99f,
         "anchor depth and offset control placement");
}
} // namespace

int testMain() {
  icons();
  motion();
  layers();
  return 0;
}

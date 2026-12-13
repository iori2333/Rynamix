#include <array>
#include <cmath>
#include <optional>

#include <dnx/render/device.h>
#include <dnx/tests/test.h>
#include <dnx/ui/card.h>
#include <dnx/ui/image.h>
#include <dnx/ui/layout.h>

namespace {
using namespace dnx::ui;
using namespace dnx::render;
constexpr Viewport view{{320, 200}, {0, 0, 320, 200}};

void lifetime() {
  Context context;
  int clicks = 0;
  Button outside;
  outside.onClick = [&] { ++clicks; };
  {
    Column root;
    root.add(outside);
    context.mount(root);
    context.layout(view, {});
    expect(context.press({10, 20}), "child captures while mounted");
    bool rejected = false;

    try {
      Column other;
      other.add(outside);
    } catch (const std::logic_error &) {
      rejected = true;
    }

    expect(rejected, "reject a second parent");
    context.unmount();
    expect(!context.captured() && !outside.id() && !context.release({10, 20}) &&
               clicks == 0,
           "unmount cancels pending activation");
    context.mount(root);
    context.layout(view, {});
    context.press({10, 20});
  }
  expect(!context.root() && !context.captured(),
         "root destruction detaches a surviving member");
  Column root;
  root.add(outside);
  context.mount(root);
  {
    Button transient;
    root.add(transient);
    context.layout(view, {});
    expect(context.press({10, 100}) && transient.pressed(),
           "late child joins mounted tree");
  }
  expect(!context.captured() && context.needsLayout(),
         "child destruction invalidates references");
  context.layout(view, {});
  expect(context.press({10, 10}) && context.release({10, 150}) && !clicks,
         "release outside never activates");
  context.press({10, 10});
  context.release({10, 10});
  expect(clicks == 1, "remount keeps one callback");
  context.unmount();
  {
    Context temporary;
    temporary.mount(root);
  }
  expect(!root.id() && !outside.id(), "context can be destroyed first");
  Column nested;
  root.add(nested);
  bool rejected = false;

  try {
    nested.add(root);
  } catch (const std::logic_error &) {
    rejected = true;
  }

  expect(rejected, "prevent indirect cycles");
}

void scrolledRemoval() {
  Context context;
  Column list{Scroll::Enabled};
  std::optional<Button> first{std::in_place};
  std::array<Button, 5> rest;
  list.setGap(0);
  list.add(*first);
  for (auto &button : rest) {
    list.add(button);
  }
  context.mount(list);
  context.layout(view, {});
  list.scrollBy(144);
  context.layout(view, {});
  expect(context.press({10, 10}) && rest[1].pressed(),
         "second full scroll step");
  context.cancel();
  first.reset();
  context.layout(view, {});
  expect(!rest[1].visibleBounds().h && context.press({10, 10}) &&
             rest[2].pressed(),
         "erasing a hidden row moves the visible slice");
}

class Tile final : public Component {
public:
  explicit Tile(Color color) : color_(color) {}
  mutable int draws = 0;
  bool overdraw = true;

  void tint(Color color) {
    color_ = color;
    invalidatePaint();
  }

private:
  SizeHint onMeasure(const Layout &, Extent size) override {
    return {{size.width, 80}, {0, 80}};
  }

  void onDraw(Canvas &canvas, const Style &) const override {
    ++draws;
    // Deliberately overdraw. Only the node's clipped area may change.
    canvas.fillRect(overdraw ? Rect{0, 0, 320, 200} : bounds(), color_);
  }

  Color color_;
};

void scaledEdges() {
  Row cells(Justify::Equal);
  cells.setGap(0);
  Tile a({1, 0, 0, 1}), b({0, 1, 0, 1}), c({0, 0, 1, 1});
  cells.add(a);
  cells.add(b);
  cells.add(c);
  Context context;
  context.mount(cells);

  for (const auto output : {Size{257, 173}, Size{427, 267}, Size{500, 300},
                            Size{501, 300}, Size{1366, 768}}) {
    a.overdraw = b.overdraw = c.overdraw = true;
    auto device = Device::offscreen(output, view.logical);
    expect(device != nullptr, "scaled device");
    auto &canvas = device->canvas();
    context.layout(canvas);
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
    const auto v = canvas.viewport();
    const int edge =
        static_cast<int>(std::round(v.toPixels({b.bounds().x, 0}).x));
    expect(device->readPixel(edge - 1, output.height / 2).r == 1 &&
               device->readPixel(edge, output.height / 2).g == 1,
           "fractional scale keeps adjacent clips on the same pixel edge");
    a.overdraw = b.overdraw = c.overdraw = false;
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
    expect(device->readPixel(edge - 1, output.height / 2).r == 1 &&
               device->readPixel(edge, output.height / 2).g == 1,
           std::format("paint and hit areas agree on {} pixel output",
                       output.width));
  }
}

void iconFit() {
  auto device = Device::offscreen(view.logical, view.logical);
  auto &canvas = device->canvas();
  auto texture =
      device->upload({2, 1}, std::array<std::uint8_t, 8>{255, 255, 255, 255,
                                                         255, 255, 255, 255});
  canvas.clear({0, 0, 0, 1});
  dnx::ui::Image{texture.view(), {1, 0, 0, 1}}.draw(
      canvas, {40, 20, 80, 80}, dnx::ui::Image::Fit::Contain);
  expect(
      device->readPixel(40, 40).r == 1 && device->readPixel(119, 79).r == 1 &&
          device->readPixel(80, 60).g == 0 &&
          device->readPixel(80, 39).r == 0 && device->readPixel(80, 80).r == 0,
      "contained icon keeps its aspect, center and tint");
}

void squareCards() {
  auto device = Device::offscreen(view.logical, view.logical);
  auto &canvas = device->canvas();
  const Rect card{20, 30, 80, 40};
  for (float thickness : {0.f, 2.25f}) {
    canvas.clear({0, 0, 0, 1});
    Card{{0, 1, 0, 1}, {1, 0, 0, .5f}, thickness}.draw(canvas, card);
    const auto edge = device->readPixel(60, 30);
    for (int x : {20, 99}) {
      for (int y : {30, 69}) {
        expect(device->readPixel(x, y) == edge, "card corners match the edge");
      }
    }
    expect(device->readPixel(22, 32).g == 1, "fill meets the inner corner");
    if (thickness > 0) {
      near(edge.r, .5f, .01f, "translucent border drawn once");
    }
  }
}

void clipAndPaint() {
  auto device = Device::offscreen(view.logical, view.logical);
  expect(device != nullptr, "offscreen device");

  auto &canvas = device->canvas();
  Column root;
  Button footer;
  Column list{Scroll::Enabled};
  Tile a({1, 0, 0, 1}), b({0, 1, 0, 1}), c({0, 0, 1, 1});
  list.add(a);
  list.add(b);
  list.add(c);
  list.setGap(0);
  root.add(list, 1);
  root.add(footer);
  Context context;
  context.mount(root);
  Style style;
  style.button = {1, 1, 1, 1};
  style.pressed = {0, 0, 1, 1};
  context.setStyle(style);

  context.layout(canvas);
  canvas.clear({0, 0, 0, 1});
  context.draw(canvas);
  expect(device->readPixel(20, 79).r == 1 && device->readPixel(20, 80).g == 1 &&
             device->readPixel(20, 104).g == 0 &&
             device->readPixel(20, 129).r == 1,
         "scroll contents respect viewport, gap and footer");
  expect(c.draws == 0, "invisible nodes skip drawing");
  expect(!context.needsRedraw() && !context.needsLayout(),
         "a retained target is current after paint");
  expect(context.scroll({80, 50}, -1) == false && !context.needsRedraw(),
         "clamped scrolling keeps retained pixels valid");

  context.scroll({80, 50}, 500);
  context.layout(canvas);
  expect(context.needsRedraw() && !context.needsLayout(),
         "placement changes require fresh pixels after layout");
  expect(context.press({40, 150}), "footer hit inside bounds");
  context.draw(canvas);
  expect(a.draws == 1 && c.draws == 1 && device->readPixel(30, 103).b == 1 &&
             device->readPixel(30, 104).b == 0 &&
             device->readPixel(20, 129).r == 0,
         "scrolled contents and button style follow state");
  expect(!context.needsRedraw(), "drawing consumes pending changes");

  context.cancel();
  expect(context.needsRedraw() && !context.needsLayout(),
         "cancel changes only the button appearance");
  context.draw(canvas);
  context.hover({40, 150});
  expect(context.press({40, 150}) && context.needsRedraw() &&
             !context.needsLayout(),
         "press needs only paint");
  context.draw(canvas);
  expect(context.release({40, 150}) && context.needsRedraw() &&
             !context.needsLayout(),
         "release needs only paint");
  context.draw(canvas);
  expect(!footer.pressed() && !footer.hovered() &&
             device->readPixel(40, 199).r == 1,
         "release removes the pointer highlight");

  c.tint({1, 0, 0, 1});
  expect(context.needsRedraw() && !context.needsLayout(),
         "custom paint invalidation preserves layout");
  context.draw(canvas);
  canvas.clear({0, 0, 0, 1});
  context.draw(canvas);
  expect(device->readPixel(30, 103).r == 1,
         "explicit draw restores the UI on a cleared target");

  context.unmount();
  expect(context.needsRedraw(), "unmount invalidates retained content");
  canvas.fillRect({0, 0, 320, 200}, {1, 0, 0, 1});
  expect(device->readPixel(30, 104).r == 1, "drawing restores caller clipping");
}
} // namespace
int testMain() {
  lifetime();
  scrolledRemoval();
  clipAndPaint();
  scaledEdges();
  squareCards();
  iconFit();
  return 0;
}

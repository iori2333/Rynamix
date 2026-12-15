#include <array>
#include <fstream>
#include <iterator>

#include <dnx/tests/test.h>
#include <dnx/ui/controls.h>
#include <dnx/ui/layout.h>
#include <dnx/ui/screen_host.h>
#include <dnx/ui/screens/startup.h>

namespace {
using namespace dnx::ui;

struct Menu final : Component {
  mutable int paints = 0;
  SizeHint onMeasure(const Layout &, Extent) override { return {{24, 20}, {}}; }

  void onDraw(dnx::render::Canvas &canvas, const Style &) const override {
    ++paints;
    canvas.fillRect(bounds(), {0, 1, 0, 1});
  }
};

struct Screen final : Component {
  mutable int underlays = 0, overlays = 0;

  void onDrawUnderlay(dnx::render::Canvas &, float) const override {
    ++underlays;
  }

  void onDrawOverlay(dnx::render::Canvas &, float) const override {
    ++overlays;
  }

  mutable int paints = 0;
  Button control;
  Screen() { attach(control); }

  SizeHint onMeasure(const Layout &layout, Extent size) override {
    control.measure(layout, size);
    return {size, {}};
  }

  void onArrange(const Layout &layout, Rect box) override {
    control.arrange(layout, {0, 0, box.w / 2, 28});
  }

  void onDraw(dnx::render::Canvas &canvas, const Style &) const override {
    ++paints;
    canvas.fillRect(bounds(), {1, 0, 0, 1});
  }
};

struct Block final : Component {
  explicit Block(dnx::render::Color color) : color_(color) {}
  mutable int paints = 0;

  void setColor(dnx::render::Color color) {
    if (color_ != color) {
      color_ = color;
      invalidatePaint();
    }
  }

private:
  SizeHint onMeasure(const Layout &, Extent) override { return {{1, 1}, {}}; }
  void onDraw(dnx::render::Canvas &canvas, const Style &) const override {
    ++paints;
    canvas.fillRect(bounds(), color_);
  }
  dnx::render::Color color_;
};

struct MarqueeScreen final : Component {
  Block marker{{0, 1, 0, 1}};
  MarqueeLabel label{TextSize::Body};
  MarqueeScreen() {
    attach(marker);
    attach(label);
  }

  bool hasContent() const override { return false; }

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    label.measure(layout, available);
    marker.measure(layout, available);
    return {available, {}};
  }
  void onArrange(const Layout &layout, Rect box) override {
    label.arrange(layout, {10, 10, 80, 40});
    marker.arrange(layout, {box.w - 100, box.h - 60, 80, 40});
  }
};

struct PopupMarquee final : Component {
  Block marker{{0, 0, 1, 1}};
  MarqueeLabel label{TextSize::Body};
  PopupMarquee() {
    attach(marker);
    attach(label);
  }

  bool hasContent() const override { return false; }

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    label.measure(layout, available);
    marker.measure(layout, available);
    return {available, {}};
  }
  void onArrange(const Layout &layout, Rect box) override {
    label.arrange(layout, {box.x + 10, box.y + 10, 80, 30});
    marker.arrange(layout, box);
  }
};

void startupPaint() {
  std::ifstream input(RDNX_TEST_FONT, std::ios::binary);
  auto bytes = std::make_shared<std::vector<std::uint8_t>>(
      std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  Style style;
  dnx::render::Font font = dnx::render::Font::load(bytes, 30);
  style.fonts[std::size_t(TextSize::Body)] = font.view();
  style.onLight = {1, 1, 1, 1};
  auto device = dnx::render::Device::offscreen({640, 360}, {1920, 1080});
  ScreenHost host;
  auto &context = host.context();
  context.setStyle(style);
  StartupPage page;
  page.setContent({}, "Loading", "Tap to start");
  context.mount(page);
  const auto frame = [&] {
    device->canvas().clear({0, 0, 0, 1});
    host.draw(*device);
  };
  frame();
  page.update(false, false, .1f);
  frame();
  expect(!context.needsRedraw(), "loading prompt stays cached");
  page.update(true, false, .1f);
  frame();
  expect(!context.needsRedraw(), "pulsing ready prompt is drawn as an overlay");
  const auto pixels = device->readPixels(0, 0, {640, 360});
  bool ink = false;

  for (int y = 240; y < 320 && !ink; ++y) {
    for (int x = 160; x < 480; ++x) {
      if (pixels[(std::size_t(y) * 640 + x) * 4] > 64) {
        ink = true;
        break;
      }
    }
  }

  expect(ink, "ready prompt remains visible");
  page.update(true, false, .1f);
  expect(!context.needsRedraw(),
         "prompt pulse does not invalidate the foreground");
  page.update(true, true, .1f);
  expect(context.needsRedraw(), "activation invalidates the prompt");
}

void marqueePaint() {
  std::ifstream input(RDNX_TEST_FONT, std::ios::binary);
  auto bytes = std::make_shared<std::vector<std::uint8_t>>(
      std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  Style style;
  dnx::render::Font font = dnx::render::Font::load(bytes, 30);
  style.fonts[std::size_t(TextSize::Body)] = font.view();
  style.primary = {1, 1, 1, 1};

  for (auto [output, logical] :
       {std::pair{dnx::render::Size{320, 200}, dnx::render::Size{320, 200}},
        std::pair{dnx::render::Size{641, 361}, dnx::render::Size{320, 180}}}) {
    auto device = dnx::render::Device::offscreen(output, logical);
    ScreenHost host;
    auto &context = host.context();
    context.setStyle(style);
    MarqueeScreen page;
    page.label.setText("ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789");
    page.label.setActive(true);
    context.mount(page);
    const auto frame = [&] {
      device->canvas().clear({0, 0, 0, 1});
      host.draw(*device);
    };
    frame();
    expect(page.marker.paints == 1, "marker paints once");

    for (int i = 0; i < 12; ++i) {
      host.advance(.08f);
      frame();
    }

    expect(page.label.offset() > 0 && page.marker.paints == 1,
           "marquee scrolling starts without repainting other components");
    const auto earlier = device->readPixels(0, 0, output);
    host.advance(.08f);
    frame();
    const auto partial = device->readPixels(0, 0, output);
    const bool ink = std::ranges::any_of(
        partial, [](std::uint8_t value) { return value > 128; });
    expect(partial != earlier && ink && !context.needsRedraw() &&
               page.marker.paints == 1,
           "scrolling text moves through the overlay without repainting the "
           "retained page");
    host.invalidate();
    frame();
    expect(page.marker.paints == 2 &&
               partial == device->readPixels(0, 0, output),
           "scrolled marquee matches a full redraw");
  }

  {
    auto device = dnx::render::Device::offscreen({320, 200}, {320, 200});
    ScreenHost host;
    auto &context = host.context();
    context.setStyle(style);
    Screen page;
    context.mount(page);
    const auto frame = [&] {
      device->canvas().clear({0, 0, 0, 1});
      host.draw(*device);
    };
    frame();
    PopupMarquee popup;
    popup.label.setText("ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789");
    popup.label.setActive(true);
    context.openPopup(page.control, popup);
    host.advance(Fade::overlay);
    frame();
    const int pagePaints = page.paints;

    for (int i = 0; i < 12; ++i) {
      host.advance(.08f);
      frame();
    }

    const int popupPaints = popup.marker.paints;
    const auto earlier = device->readPixels(0, 0, {320, 200});
    host.advance(.08f);
    frame();
    const auto later = device->readPixels(0, 0, {320, 200});
    const bool ink = std::ranges::any_of(
        later, [](std::uint8_t value) { return value > 128; });
    expect(popup.label.offset() > 0 && page.paints == pagePaints &&
               popupPaints <= 2 && popup.marker.paints == popupPaints &&
               earlier != later && ink && !context.needsRedraw(),
           "popup marquee scrolls in an overlay without repainting layers");
  }
}

struct PartialScreen final : Component {
  Block left{{1, 0, 0, 1}}, right{{0, 0, 1, 1}};
  mutable int paints = 0;
  PartialScreen() {
    attach(left);
    attach(right);
  }

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    left.measure(layout, available);
    right.measure(layout, available);
    return {available, {}};
  }
  void onArrange(const Layout &layout, Rect box) override {
    const float half = box.w / 2;
    left.arrange(layout, {box.x, box.y, half, box.h});
    right.arrange(layout, {box.x + half, box.y, box.w - half, box.h});
  }
  void onDraw(dnx::render::Canvas &canvas, const Style &) const override {
    ++paints;
    canvas.fillRect(bounds(), {1, 1, 1, 1});
  }
};

struct RowBlock final : Component {
  dnx::render::Color color{1, 0, 0, 1};
  mutable int paints = 0;

private:
  SizeHint onMeasure(const Layout &, Extent available) override {
    return {{available.width, 40}, {}};
  }
  void onDraw(dnx::render::Canvas &canvas, const Style &) const override {
    ++paints;
    canvas.fillRect(bounds(), color);
  }
};

struct ScrollScreen final : Component {
  Column list{Scroll::Enabled};
  std::array<RowBlock, 6> rows;
  Block marker{{0, 1, 0, 1}};
  ScrollScreen() {
    list.setGap(0);

    for (std::size_t i = 0; i < rows.size(); ++i) {
      rows[i].color = {float(i % 2), .5f, float(i % 3) / 2.f, 1};
      list.add(rows[i]);
    }
    attach(list);
    attach(marker);
  }

  bool hasContent() const override { return false; }

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    list.measure(layout, {80, 120});
    marker.measure(layout, available);
    return {available, {}};
  }
  void onArrange(const Layout &layout, Rect box) override {
    list.arrange(layout, {0, 0, 80, 120});
    marker.arrange(layout, {box.w - 120, 20, 40, 40});
  }
};

void scrollPaint() {
  for (auto [output, logical] :
       {std::pair{dnx::render::Size{320, 200}, dnx::render::Size{320, 200}},
        std::pair{dnx::render::Size{641, 361}, dnx::render::Size{320, 180}}}) {
    auto device = dnx::render::Device::offscreen(output, logical);
    ScreenHost host;
    auto &context = host.context();
    ScrollScreen page;
    context.mount(page);
    const auto frame = [&] {
      device->canvas().clear({0, 0, 0, 1});
      host.draw(*device);
    };
    frame();
    const int markerPaints = page.marker.paints;
    expect(markerPaints == 1, "scroll marker paints once");
    expect(page.list.scrollController().scrollTo(60),
           "virtual viewport scrolls");
    frame();
    expect(page.marker.paints == markerPaints && !context.needsRedraw(),
           "scrolling repaints only the scroll viewport");
    const auto partial = device->readPixels(0, 0, output);
    host.invalidate();
    frame();
    expect(partial == device->readPixels(0, 0, output),
           "scrolled viewport matches a full redraw");
  }
}

void partialPaint() {
  for (auto [output, logical] :
       {std::pair{dnx::render::Size{320, 200}, dnx::render::Size{320, 200}},
        std::pair{dnx::render::Size{641, 361}, dnx::render::Size{320, 180}}}) {
    auto device = dnx::render::Device::offscreen(output, logical);
    ScreenHost host;
    auto &context = host.context();
    PartialScreen page;
    context.mount(page);
    const auto frame = [&] {
      device->canvas().clear({0, 0, 0, 1});
      host.draw(*device);
    };
    frame();
    frame();
    expect(page.paints == 1 && page.left.paints == 1 && page.right.paints == 1,
           "retained foreground reuses every component");
    page.left.setColor({0, 1, 0, 1});
    expect(context.needsRedraw() && !context.needsLayout(),
           "changed component marks part of the page dirty");
    frame();
    expect(page.paints == 2 && page.left.paints == 2 && page.right.paints == 1,
           "partial repaint redraws only the affected subtree");
    const auto partial = device->readPixels(0, 0, output);
    host.invalidate();
    frame();
    expect(page.paints == 3 && page.left.paints == 3 &&
               page.right.paints == 2 &&
               partial == device->readPixels(0, 0, output),
           "partial repaint matches a full redraw");
  }
}
} // namespace

int testMain() {
  partialPaint();
  scrollPaint();
  startupPaint();
  marqueePaint();
  ContentSwitch<int> details;
  constexpr float quarter = Fade::selection / 4;
  expect(details.update(1, 0) == 1 && details.opacity() == 1,
         "first selection is immediate");
  expect(details.update(2, quarter) == 1, "keep old details until invisible");
  near(details.opacity(), .5, .001, "detail fade-out");
  expect(details.update(3, quarter) == 3 && details.opacity() == 0,
         "skip superseded selections");
  details.update(3, quarter);
  near(details.opacity(), .5, .001, "detail fade-in");
  details.update(4, quarter / 2);
  details.update(3, quarter / 2);
  near(details.opacity(), .5, .001, "reversal preserves the progress");
  expect(details.update(5, 1) == 5 && details.opacity() == 1,
         "carry time past swap");
  ContentSwitch<std::optional<int>> rank;
  expect(!rank.update({}, 0) && !rank.update(1, quarter),
         "rank summary is a valid outgoing selection");
  expect(rank.update(1, quarter) == 1, "show selected stage");
  auto device = dnx::render::Device::offscreen({128, 72}, {128, 72});
  Screen outgoing, incoming;
  ScreenHost host;
  auto &context = host.context();
  context.mount(outgoing);
  auto frame = [&](bool ready = true) {
    device->canvas().clear({0, 0, 1, 1});
    host.draw(*device, ready);
    return device->readPixel(98, 12);
  };
  frame();
  frame();
  expect(outgoing.paints == 1 && outgoing.underlays == 2 &&
             outgoing.overlays == 2,
         "animated layers draw each frame without repainting static content");
  int sampleY;
  {
    Menu menu;
    context.openPopup(outgoing.control, menu);
    host.advance(Fade::overlay / 2);
    frame();
    const auto b = menu.bounds();
    sampleY = int(b.y + 8);
    auto sample = [&] {
      return device->readPixel(int(b.x + 8), int(b.y + 8)).g;
    };
    near(sample(), .5, .02, "popup fades over the screen");
    host.advance(Fade::overlay / 2);
    frame();
    expect(menu.paints == 1 && sample() > .99f,
           "fade-in reuses the popup layer");
    expect(context.press({98, 12}) && !context.popupOpen() &&
               !context.captured(),
           "dismissal detaches immediately without clicking through");
  }
  host.advance(Fade::overlay / 2);
  frame();
  near(device->readPixel(8, sampleY).g, .5, .02,
       "fade-out outlives the menu component");
  host.advance(Fade::overlay / 2);
  frame();
  expect(context.press({20, 20}), "old screen accepts input");
  expect(host.begin(Transition::scene) && !host.begin(Transition::menu) &&
             !context.captured() && !context.press({20, 20}),
         "transition cancels capture and refuses repeated requests");
  expect(!host.advance(10) && frame().r > .99f,
         "time before the transition request cannot skip fade-out");
  const int paints = outgoing.paints;
  host.advance(Transition::scene.fadeOut / 2);
  const auto halfway = frame();
  near(halfway.r, .5, .01, "fade outgoing foreground");
  near(halfway.b, .5, .01, "background remains visible under the foreground");
  expect(paints == outgoing.paints, "opacity alone reuses the retained layer");
  expect(!host.advance(10, false) && context.root() == &outgoing &&
             frame().b > .99f,
         "outgoing content waits for permission to switch");
  expect(host.advance(0, true) && !context.root(),
         "replace the page exactly once");
  context.mount(incoming);
  frame(false);
  expect(!host.advance(10) && host.active() && frame(false).b > .99f &&
             !context.press({20, 20}),
         "missing first frame holds input and fade-in");
  frame();
  expect(!host.advance(10) && frame().b > .99f && host.active(),
         "loading and painting the first ready frame cannot skip fade-in");
  host.advance(Transition::scene.fadeIn / 2);
  near(frame().r, .5, .01, "fade begins only after the new frame is ready");
  device->canvas().clear({0, 0, 0, 1});
  host.transition().drawReveal(device->canvas(), {1, 1, 1, 1});
  near(device->readPixel(127, 71).g, .5, .01,
       "startup reveal covers the logical viewport at transition opacity");
  host.advance(Transition::scene.fadeIn / 2);
  expect(!host.active() && frame().r > .99f && incoming.paints == 1 &&
             context.press({20, 20}),
         "incoming screen accepts input after the fade");
  context.cancel();
  host.invalidate();
  frame();
  expect(incoming.paints == 2, "target loss repaints the current screen");

  host.begin(Transition::menu);
  frame();
  expect(host.advance(Transition::menu.fadeOut),
         "menu timing uses the same swap point");
  auto immediate = [&] {
    device->canvas().clear({0, 0, 0, 1});
    host.drawImmediate(*device, true, [&] {
      device->canvas().fillRect({0, 0, 128, 72}, {0, 1, 0, 1});
    });
    return device->readPixel(98, 12).g;
  };
  near(immediate(), 0, .01, "dynamic foreground starts hidden");
  host.advance(10);
  near(immediate(), 0, .01, "first immediate paint is outside fade-in");
  host.advance(Transition::menu.fadeIn / 2);
  near(immediate(), .5, .01, "dynamic foreground uses the same opacity");
  host.advance(Transition::menu.fadeIn / 2);
  near(immediate(), 1, .01, "opaque gameplay draws directly");
  expect(!host.active() && !context.root(), "no menu remains mounted");
  host.begin(Transition::scene);
  immediate();
  expect(host.advance(Transition::scene.fadeOut), "leave gameplay");
  context.mount(outgoing);
  frame();
  host.advance(0);
  frame();
  host.advance(Transition::scene.fadeIn);
  expect(frame().r > .99f && context.press({20, 20}),
         "the restored menu repaints its own layer and accepts input");
  host.reset();
  near(immediate(), 1, .01, "direct entry bypasses the transition");
  return 0;
}

#include <dnx/tests/test.h>
#include <dnx/ui/controls.h>
#include <dnx/ui/screen_host.h>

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
} // namespace

int testMain() {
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

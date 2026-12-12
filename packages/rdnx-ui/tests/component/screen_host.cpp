#include "dnx/ui/screen_host.h"
#include "dnx/tests/test.h"
#include "dnx/ui/controls.h"

namespace {
using namespace dnx::ui;
struct Screen final : Component {
  mutable int paints = 0;
  Button control;
  Screen() { attach(control); }
  SizeHint onMeasure(const Layout &layout, Extent size) override {
    control.measure(layout, size);
    return {size, {}};
  }
  void onArrange(const Layout &layout, Rect box) override {
    control.arrange(layout, {0, 0, box.w / 2, box.h});
  }
  void onDraw(dnx::render::Canvas &canvas, const Style &) const override {
    ++paints;
    canvas.fillRect(bounds(), {1, 0, 0, 1});
  }
};
} // namespace

int testMain() {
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
  expect(context.press({20, 20}), "old screen accepts input");
  expect(host.begin(Transition::scene) && !host.begin(Transition::menu) &&
             !context.captured() && !context.press({20, 20}),
         "transition cancels capture and refuses repeated requests");
  frame();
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
  host.advance(Transition::scene.fadeIn / 2);
  near(frame().r, .5, .01, "fade begins only after the new frame is ready");
  host.advance(Transition::scene.fadeIn / 2);
  expect(!host.active() && frame().r > .99f && incoming.paints == 1 &&
             context.press({20, 20}),
         "incoming screen accepts input after the fade");
  context.cancel();
  host.invalidate();
  frame();
  expect(incoming.paints == 2, "target loss repaints the current screen");

  host.begin(Transition::menu);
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
  host.advance(Transition::menu.fadeIn / 2);
  near(immediate(), .5, .01, "dynamic foreground uses the same opacity");
  host.reset();
  near(immediate(), 1, .01, "direct entry bypasses the transition");
  return 0;
}

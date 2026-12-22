#include <fstream>
#include <iterator>

#include <dnx/render/device.h>
#include <dnx/tests/test.h>
#include <dnx/ui/screens/gameplay.h>

namespace {
using namespace dnx::ui;
using namespace dnx::render;

void exercise(Size size,
              const std::shared_ptr<std::vector<std::uint8_t>> &bytes) {
  auto device = Device::offscreen(size, {1920, 1080});
  auto &canvas = device->canvas();
  const auto pixel = [&](Point point) {
    auto p = canvas.viewport().toPixels(point);
    return device->readPixel(int(p.x), int(p.y));
  };
  std::vector<std::uint8_t> strip(16 * 16 * 4, 255);
  auto body = device->upload({16, 16}, strip);

  for (std::size_t i = 0; i < strip.size(); i += 4) {
    strip[i] = strip[i + 2] = 0;
  }

  auto head = device->upload({16, 16}, strip);
  Style style;
  const auto caption = Font::load(bytes, HudStyle::captionSize),
             title = Font::load(bytes, 48),
             digits = Font::load(bytes, HudStyle::digitSize);
  style.fonts[std::size_t(TextSize::Caption)] = caption.view();
  style.fonts[std::size_t(TextSize::Title)] = title.view();
  auto icons = std::make_shared<IconCache>(*device);
  constexpr std::string_view svg =
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><rect width="16" height="16" fill="white"/></svg>)";

  for (auto id : {IconId::Pause, IconId::Play, IconId::Back, IconId::Retry}) {
    icons->set(id, {svg.begin(), svg.end()});
  }

  style.icons = icons;

  HudStyle skin{.digits = digits.view(),
                .body = body.view(),
                .head = head.view(),
                .score = {},
                .combo = {},
                .subtitle = {},
                .icon = {1, 0, 0, 1},
                .topGradient = {0, 0, 1, 1},
                .healthGradient = {1, 0, 0, 1},
                .pauseOverlay = {0, 0, 0, .8f}};
  GameplayHud hud;
  Context context;
  context.mount(hud);
  context.setStyle(style);
  hud.setStyle(skin);
  HudInfo info{std::string(120, 'W'),
               "Author",
               {"Normal 5", style.accent},
               {"Auto", style.gold},
               {},
               {},
               1810,
               940};
  info.lowerModes[0] = {"Mirror", style.muted};
  info.upperModes[0] = {"Bleed", style.warning};
  hud.setInfo(info);
  HudView view{.score = 12345,
               .combo = 222,
               .progress = .25f,
               .health = .5f,
               .hint = {},
               .debugHud = {},
               .mode = HudMode::Playing};
  int measures = 0;
  auto draw = [&](float seconds = 0) {
    hud.update(view, seconds);
    context.layout(canvas.viewport(), [&](const TextRun &run, float) {
      ++measures;
      return canvas.measure(run);
    });
    canvas.clear({1, 1, 1, 1});
    context.draw(canvas);
  };
  draw();
  const auto first = measures;
  expect(first > 0 && pixel({480, 6}).r < .1f && pixel({480, 6}).g > .9f &&
             pixel({700, 6}).g < .2f,
         "progress head follows time above the health gradient");
  expect(pixel({400, 40}).b > .9f && pixel({700, 40}).g < .4f &&
             pixel({700, 40}).r > .6f,
         "health stays centered inside the full-width gradient");
  expect(context.hitTest({960, 72}) && !context.hitTest({822, 72}) &&
             !context.hitTest({300, 50}) && !context.hitTest({80, 1000}),
         "only pause accepts taps while playing");
  view.progress = .75f;
  view.score = 1000000;
  view.combo = 0;
  view.hint = "Hold";
  view.debugHud = "Version dev | FPS 120 | P99 118";
  view.health.reset();
  draw();
  const auto rightOfPause = pixel({1040, 56});
  expect(first == measures && pixel({1440, 6}).r < .1f &&
             pixel({480, 6}).r > .9f && rightOfPause.r < .55f &&
             !context.hitTest({1100, 72}),
         "counters, hint, debug HUD and progress reuse the layout without "
         "intercepting touches");
  view.debugHud.reset();
  const Point toggle{960, 72}, exit{822, 72}, retry{1098, 72};
  auto tap = [&](Point p) {
    expect(context.press(p), "HUD control captures");
    context.release(p);
    return hud.takeAction();
  };
  context.press(toggle);
  context.move({900, 500});
  context.release(toggle);
  expect(hud.takeAction() == HudAction::None && tap(toggle) == HudAction::Pause,
         "drag cancels a click");
  view.mode = HudMode::Paused;
  draw(.11f);
  const auto shade = pixel({200, 400});
  expect(shade.r > .57f && shade.r < .63f && pixel({480, 6}).r > .9f &&
             pixel(toggle).r > .9f && pixel(exit).r > .62f &&
             pixel(exit).r < .68f,
         "half fade shades the field below progress and controls");
  draw(.11f);
  expect(tap(exit) == HudAction::Exit && tap(retry) == HudAction::Retry,
         "pause actions are distinct");
  expect(tap(toggle) == HudAction::None,
         "resume waits for the pause overlay fade-out");
  draw(.11f);
  expect(hud.takeAction() == HudAction::None && !context.hitTest(exit) &&
             !context.hitTest(retry),
         "side controls are disabled while resume fades out");
  expect(tap(toggle) == HudAction::None,
         "tapping pause during resume fade-out cancels resume");
  draw(.11f);
  expect(hud.takeAction() == HudAction::None && context.hitTest(retry),
         "cancelling resume restores pause controls");
  expect(tap(toggle) == HudAction::None, "resume starts fade-out again");
  draw(.22f);
  expect(hud.takeAction() == HudAction::Resume,
         "resume emits after the pause overlay finishes fading out");
  draw();
  context.press(retry);
  view.mode = HudMode::ReadOnly;
  draw();
  context.release(retry);
  expect(!context.hitTest(toggle) && !context.hitTest(retry) &&
             hud.takeAction() == HudAction::None && pixel(toggle).g < .1f &&
             pixel({200, 400}).r > .9f && first == measures,
         "ending keeps the HUD visible and cancels the previous capture");
  {
    info.title = "H";
    info.author = "H";
    info.difficulty.text = "H H";
    view.hint.reset();
    view.score = 8888888;
    skin.score = {0, 1, 0, 1};
    style.primary = {1, 0, 0, 1};
    style.muted = {1, 0, 1, 1};
    info.difficulty.color = {0, 0, 1, 1};
    info.status = {"H", {0, 1, 0, 1}};
    info.upperModes = {HudLabel{"H", {1, 0, 0, 1}},
                       HudLabel{"H", {1, 1, 0, 1}}};
    info.lowerModes = {HudLabel{"H", {0, 0, 1, 1}}, HudLabel{"H", {0, 1, 0, 1}},
                       HudLabel{}};
    hud.setInfo(info);
    context.setStyle(style);
    hud.setStyle(skin);
    draw();
    struct Box {
      int minX = 1920, maxX = -1, minY = 1080, maxY = -1;
      bool any() const { return maxX >= 0; }
      float centerX() const { return (minX + maxX) / 2.f; }
    };
    struct Shot {
      std::vector<std::uint8_t> pixels;
      Size size;
    };
    const auto capture = [&]() {
      const auto shotSize = device->outputSize();
      return Shot{device->readPixels(0, 0, shotSize), shotSize};
    };
    const auto scan = [&](const Shot &shot, int left, int top, int right,
                          int bottom, auto match) {
      Box box;

      for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
          const auto p = canvas.viewport().toPixels({float(x), float(y)});
          const auto offset =
              (std::size_t(int(p.y)) * shot.size.width + int(p.x)) * 4;
          const Color color{shot.pixels.at(offset) / 255.f,
                            shot.pixels.at(offset + 1) / 255.f,
                            shot.pixels.at(offset + 2) / 255.f,
                            shot.pixels.at(offset + 3) / 255.f};

          if (match(color)) {
            box = {std::min(box.minX, x), std::max(box.maxX, x),
                   std::min(box.minY, y), std::max(box.maxY, y)};
          }
        }
      }
      return box;
    };
    const auto red = [](Color c) {
      return c.r > .8f && c.g < .2f && c.b < .2f;
    };
    const auto green = [](Color c) {
      return c.g > .8f && c.r < .2f && c.b < .2f;
    };
    const auto blue = [](Color c) {
      return c.b > .8f && c.r < .2f && c.g < .2f;
    };
    const auto yellow = [](Color c) {
      return c.r > .8f && c.g > .8f && c.b < .2f;
    };
    const auto magenta = [](Color c) {
      return c.r > .8f && c.b > .8f && c.g < .2f;
    };
    const auto footer = [&](const Shot &shot, int left, int right) {
      return std::array{scan(shot, left, 945, right, 1079, red),
                        scan(shot, left, 945, right, 1079, green),
                        scan(shot, left, 945, right, 1079, blue),
                        scan(shot, left, 945, right, 1079, yellow),
                        scan(shot, left, 945, right, 1079, magenta)};
    };

    const auto initial = capture();
    const auto left = footer(initial, 30, 220);
    expect(left[2].any() && left[1].any() &&
               std::abs(left[2].minY - left[1].minY - 36) <= 2,
           "left HUD mode and difficulty stack in a column");
    const auto right = footer(initial, 1700, 1890);
    expect(right[0].any() && right[3].any() && right[2].any() &&
               right[1].any() && right[0].maxX < right[3].minX &&
               right[2].maxX < right[1].minX &&
               std::abs(right[3].minY - right[0].minY) <= 2 &&
               std::abs(right[1].minY - right[2].minY) <= 2 &&
               std::abs(right[2].minY - right[0].minY - 36) <= 2 &&
               right[3].maxX > 1850 && right[1].maxX > 1850,
           "right HUD columns group Bleed/Strict above right-aligned "
           "Mirror/Narrow");
    const auto center = footer(initial, 880, 1040);
    expect(center[0].any() && center[4].any() &&
               std::abs(center[0].centerX() - 960) <= 4 &&
               std::abs(center[4].minY - center[0].maxY - 1 - 16) <= 2,
           "title and author stay centered with the footer line spacing");

    info.title = "Hgy";
    hud.setInfo(info);
    draw();
    const auto extended = footer(capture(), 880, 1040);
    expect(extended[0].minY == center[0].minY &&
               extended[4].minY == center[4].minY &&
               extended[0].maxY > center[0].maxY,
           "descenders extend into the gap without moving either line");

    info.title = std::string(95, 'H');
    hud.setInfo(info);
    draw();
    const auto fitted = footer(capture(), 300, 1620);
    expect(fitted[0].any() && std::abs(fitted[0].centerX() - 960) <= 6,
           "long titles fit inside the centered footer block");

    info.title = "H";
    info.author.clear();
    info.upperModes = {};
    info.lowerModes = {};
    info.lowerModes[2] = {"Accel", style.muted};
    hud.setInfo(info);
    draw();
    const auto accel = footer(capture(), 1500, 1890);
    expect(accel[4].any(), "Accel stays visible in the lower-right row");
  }

  if (size.width == 1920) {
    // The trailing gap of each cell must stay clear of the next digit.
    const auto digits = device->readPixels(231, 40, {6 * 61, 59});
    for (int i = 0; i < 6; ++i) {
      for (int y = 0; y <= 58; y += 2) {
        const std::size_t idx =
            (static_cast<std::size_t>(y) * (6 * 61) + i * 61) * 4 + 1;
        expect(digits[idx] < 204, "digit cells have distinct edges");
      }
    }
  }

  style.minTouch = 168;
  context.setStyle(style);
  view.mode = HudMode::Paused;
  draw(.22f);
  expect(tap({1146, 166}) == HudAction::Retry &&
             tap({960, 166}) == HudAction::None,
         "larger touch targets remain disjoint");
  draw(.22f);
  expect(hud.takeAction() == HudAction::Resume,
         "larger resume target completes after fade-out");
}
} // namespace

int testMain() {
  std::ifstream input(RDNX_TEST_FONT, std::ios::binary);
  auto bytes = std::make_shared<std::vector<std::uint8_t>>(
      std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  for (auto size : {Size{1920, 1080}, Size{1366, 768}}) {
    exercise(size, bytes);
  }
  return 0;
}

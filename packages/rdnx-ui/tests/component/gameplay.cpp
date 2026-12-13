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
  HudInfo info{
      std::string(120, 'W'), {"Normal 5", style.accent}, {}, 1810, 940};
  info.modes.status = {"Auto", style.gold};
  info.modes.options[1] = {"Mirror", style.muted};
  info.modes.options[2] = {"Bleed", style.warning};
  hud.setInfo(info);
  HudView view{.score = 12345,
               .combo = 222,
               .progress = .25f,
               .health = .5f,
               .hint = {},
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
  view.health.reset();
  draw();
  expect(first == measures && pixel({1440, 6}).r < .1f &&
             pixel({480, 6}).r > .9f,
         "counters, hint and progress reuse the layout");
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
  expect(tap(exit) == HudAction::Exit && tap(retry) == HudAction::Retry &&
             tap(toggle) == HudAction::Resume,
         "pause actions are distinct");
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
    info.difficulty.text = "H H";
    view.hint.reset();
    view.score = 8888888;
    skin.score = {0, 1, 0, 1};
    style.primary = {1, 0, 0, 1};
    info.difficulty.color = {0, 0, 1, 1};
    info.modes = {};
    info.modes.status = {"H", style.primary};
    info.modes.options[0] = {"H", info.difficulty.color};
    hud.setInfo(info);
    context.setStyle(style);
    hud.setStyle(skin);
    draw();
    // Probe the same initial H in both titles to locate its baseline.
    auto footer = [&](int left, int right) {
      int lastH = 0, firstCaption = 1080, lastLetter = 0;
      for (int y = 945; y < 1079; ++y) {
        for (int x = left; x < right; x += 3) {
          const auto color = pixel({float(x), float(y)});
          if (color.r > .8f && color.g < .2f) {
            if (x < left + 30) {
              lastH = y;
            }
            lastLetter = y;
          }
          if (color.b > .8f && color.g < .2f) {
            firstCaption = std::min(firstCaption, y);
          }
        }
      }
      expect(lastH > 945 && firstCaption < 1079 &&
                 std::abs(firstCaption - lastH - 1 - 16) <= 2,
             "lower HUD line starts 16 units below the upper baseline");
      return std::array{lastH, firstCaption, lastLetter};
    };
    const auto plain = footer(36, 140);
    footer(1860, 1884);
    info.title = "Hgy";
    hud.setInfo(info);
    draw();
    const auto extended = footer(36, 140);
    expect(plain[0] == extended[0] && plain[1] == extended[1] &&
               extended[2] > extended[0],
           "descenders extend into the gap without moving either line");
    info.title = std::string(95, 'H');
    hud.setInfo(info);
    draw();
    footer(36, 140);
  }

  if (size.width == 1920) {
    // The trailing gap of each cell must stay clear of the next digit.
    for (int i = 0; i < 6; ++i) {
      for (int y = 40; y <= 98; y += 2) {
        expect(device->readPixel(231 + i * 61, y).g < .8f,
               "digit cells have distinct edges");
      }
    }
  }

  style.minTouch = 168;
  context.setStyle(style);
  view.mode = HudMode::Paused;
  draw(.22f);
  expect(tap({960, 166}) == HudAction::Resume &&
             tap({1146, 166}) == HudAction::Retry,
         "larger touch targets remain disjoint");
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

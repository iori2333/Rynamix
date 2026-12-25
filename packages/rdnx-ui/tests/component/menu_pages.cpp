#include <algorithm>
#include <atomic>
#include <fstream>
#include <iterator>

#include <dnx/tests/test.h>
#include <dnx/tests/wait.h>
#include <dnx/ui/fonts.h>
#include <dnx/ui/screen_host.h>
#include <dnx/ui/screens/decorations.h>
#include <dnx/ui/screens/packages.h>
#include <dnx/ui/screens/results.h>
#include <dnx/ui/screens/startup.h>

namespace {
using namespace dnx::ui;
using namespace dnx::render;

void click(Context &context, Point point) {
  context.press(point);
  context.release(point);
}

void imageCache(Device &device) {
  std::atomic<int> reads = 0;
  ScreenHost host;
  auto &cache = host.context().images();
  cache.setLoader([&](const std::string &id) {
    ++reads;
    if (id == "missing") {
      throw std::runtime_error("missing fixture");
    }
    return dnx::render::Image::blank({64, 32});
  });

  expect(!cache.request("cover") && !cache.request("cover"),
         "duplicate requests wait for the same upload");

  auto load = [&](const std::string &id, int size = 0) {
    std::optional<Texture> result;
    test::waitUntil(
        [&] {
          host.draw(device);
          result = cache.request(id, size);
          return result.has_value();
        },
        std::chrono::seconds(2), "image upload completes");
    return *result;
  };

  const auto full = load("cover");
  expect(full.w == 64 && reads == 1, "one decode for a shared cover");

  host.reset();
  expect(cache.request("cover")->valid(),
         "screen changes retain shared textures");
  expect(cache.preview("cover", 16).w == 64 && reads == 1,
         "a visible cover reuses its loaded background");

  const auto small = load("cover", 16);
  expect(small.w == 16 && small.h == 8 && reads == 2,
         "thumbnails preserve aspect ratio and do not replace the original");
  expect(!load("missing").valid() && !load("missing").valid() && reads == 3,
         "broken images do not retry every frame");

  cache.clear();
  expect(load("cover").valid() && reads == 4,
         "clearing invalidates cache entries");
}

void catalog(Device &device, Style style) {
  DecorationsPage page;
  ScreenHost host;
  auto &context = host.context();
  context.mount(page);
  context.setStyle(style);
  DecorationLabels labels;
  labels.title = "Decorations";
  labels.preview = "Preview";
  labels.empty = "None";
  labels.groups.resize(4);
  auto &group = labels.groups.front();
  group.title = "Characters";
  group.items.resize(500, {"A very long character name", {}});
  group.selected = 100;
  page.setContent(std::move(labels));

  const auto frame = [&] {
    context.layout(device.canvas());
    host.draw(device);
    return page.visibleItems();
  };

  auto visible = frame();
  expect(visible.size() == 5 && visible.back().item == 100,
         "collapsed group includes the selection in the final cell");
  const auto preview = page.previewBounds();
  expect(preview.w > 800 && preview.h > 600 && preview.x + preview.w < 960,
         "preview stays inside the left column");

  const Point header{1100, preview.y + 25};
  click(context, header);
  host.advance(.2);
  visible = frame();
  expect(visible.size() > 6 && visible.size() < 48,
         "expansion only binds visible rows");

  expect(context.scroll({1100, 460}, 3500), "catalog scrolls");
  visible = frame();
  expect(!visible.empty() && visible.front().item > 100,
         "offscreen rows recycled");

  click(context, header);
  host.advance(.2);
  visible = frame();
  expect(visible.size() == 5 && visible.back().item == 100,
         "pinned header collapses back to the first row");

  click(context, {1170, preview.y + 130});
  const auto events = page.takeEvents();
  expect(events.size() == 1 && events.front().choice == DecorationItem{0, 1},
         "a recycled cell reports its current entry");

  frame();
  host.begin(Transition::menu);
  click(context, {1800, 89});
  expect(page.takeEvents().empty(), "transition blocks catalog actions");
}

void results(Device &device, Style style) {
  ResultsPage page;
  Context context;
  context.mount(page);
  context.setStyle(style);
  ResultsLabels labels;
  labels.title = "Result";
  labels.combo = "HHH";
  labels.name = std::string(60, 'W') + " 長い曲名";
  labels.difficulty = {"Normal 5", style.accent};
  labels.stages = {"Summary", "First", "Second"};
  labels.retry = "Retry";
  labels.next = "Continue";
  page.setLabels(labels);
  ResultDetail detail;
  detail.score = "10000000";
  detail.combo = "888";
  detail.total = "88888";
  detail.subtitle = "Young";
  detail.counts = {"842", "14", "2"};
  detail.timing = std::array{TimingBreakdown{12, 8}, TimingBreakdown{9, 5}};
  page.setDetail(detail);
  const auto draw = [&] {
    device.canvas().clear({0, 0, 0, 1});
    context.layout(device.canvas());
    context.draw(device.canvas());
  };
  draw();
  expect(!page.timingVisible(), "fast/slow timing starts hidden by default");
  const auto grade = page.gradeBounds();
  near(grade.x + grade.w / 2, 495, 1, "grade anchor is stable");
  const Point statsPoint{1200, grade.y + 75 + 270};
  click(context, statsPoint);
  expect(page.timingVisible(),
         "clicking the judgment statistics area reveals fast/slow counts");
  click(context, statsPoint);
  expect(!page.timingVisible(),
         "clicking the judgment statistics area again hides fast/slow counts");
  click(context, statsPoint);
  expect(page.timingVisible(), "re-enables fast/slow before stage switch");
  page.setDetail(detail);
  expect(page.timingVisible(), "switching detail preserves toggle state");
  page.setLabels(labels);
  expect(!page.timingVisible(), "entering a new results page resets toggle");
  page.setDetail(detail);
  draw();

  if (device.outputSize().width == 1920) {
    const auto headerGap = device.readPixels(1395, 167, {1, 68});
    for (int y = 0; y < 68; ++y) {
      expect(headerGap[static_cast<std::size_t>(y) * 4 + 1] < 5,
             "long result title stays clear of the difficulty column");
    }

    const auto rightBand = device.readPixels(1790, 100, {34, 200});
    int rightInk = -1;

    for (int y = 0; y < 200; ++y) {
      for (int x = 0; x < 34; ++x) {
        if (rightBand[(static_cast<std::size_t>(y) * 34 + x) * 4 + 1] > 76) {
          rightInk = std::max(rightInk, 1790 + x);
        }
      }
    }

    expect(rightInk >= 1790 && rightInk <= 1821,
           "difficulty label leaves margin at the right edge");

    const auto sampleScore = [&] {
      const auto row = device.readPixels(980, 469, {770, 1});
      std::uint8_t bright = 0;
      for (int x = 0; x < 770; x += 4) {
        bright = std::max(bright, row[static_cast<std::size_t>(x) * 4 + 1]);
      }
      return bright / 255.f;
    };
    expect(sampleScore() > .7f, "eight-digit rank score is visible");
    detail.score = "8888888";
    page.setDetail(detail);
    draw();
    expect(sampleScore() > .7f,
           "new score is fully visible on the first frame");
    const auto comboBand = device.readPixels(975, 730, {505, 90});
    const auto inkCenter = [&](int left, int right) {
      int top = 820, bottom = 730;
      for (int y = 730; y < 820; ++y) {
        for (int x = left; x < right; x += 2) {
          const std::size_t idx =
              (static_cast<std::size_t>(y - 730) * 505 + (x - 975)) * 4 + 1;
          if (comboBand[idx] > 102) {
            top = std::min(top, y);
            bottom = std::max(bottom, y);
            break;
          }
        }
      }
      expect(bottom >= top, "combo text is visible");
      return (top + bottom) * .5f;
    };
    const auto center = inkCenter(1200, 1284);
    const float panelTop = grade.y + 75;
    near(center, panelTop + (369 + 495) / 2.f, 1.5,
         "combo row centered between divider and bottom of card");
    near(inkCenter(975, 1100), center, 1.5,
         "combo label aligns with the achieved combo");
    near(inkCenter(1310, 1480), center, 1.5,
         "total shares the achieved combo center");

    const auto checkContinue = [&](Color color) {
      draw();
      const auto pixel = device.readPixel(1540, 970);
      near(pixel.r, color.r, .01, "continue button red channel");
      near(pixel.g, color.g, .01, "continue button green channel");
      near(pixel.b, color.b, .01, "continue button blue channel");
    };
    const Point next{1650, 960};
    checkContinue(style.accent);
    expect(device.readPixel(1250, 970).g < .1f, "retry stays secondary");
    context.hover(next);
    checkContinue(style.primary);
    context.press(next);
    checkContinue(style.muted);
    context.release({100, 100});
    context.hover({100, 100});
    checkContinue(style.accent);

    // Compare the same glyphs so descenders in "Retry" don't skew the result.
    labels.retry = labels.next = "HHH";
    page.setLabels(labels);
    draw();
    const auto buttonsBand = device.readPixels(1354, 938, {382, 72});
    const auto labelHeight = [&](int center, bool lightText) {
      int height = 0;
      for (int y = 938; y < 1010; ++y) {
        for (int x = center - 35; x < center + 35; ++x) {
          const std::size_t idx =
              (static_cast<std::size_t>(y - 938) * 382 + (x - 1354)) * 4 + 1;
          const auto green = buttonsBand[idx];
          if (lightText ? green > 127 : green < 127) {
            ++height;
            break;
          }
        }
      }
      return height;
    };
    const auto retryHeight = labelHeight(1389, true);
    const auto nextHeight = labelHeight(1701, false);
    expect(retryHeight > 0 && retryHeight == nextHeight,
           "retry and continue use the same text size");
  }

  click(context, {1755, grade.y + 110});
  draw();
  expect(context.popupOpen(), "stage selector opens the shared menu");
  click(context, {1510, grade.y + 89 + std::max(57.f, style.minTouch) + 121});
  auto events = page.takeEvents();
  expect(!context.popupOpen() && events.size() == 1 &&
             events[0].action == ResultAction::Stage && events[0].index == 1,
         "first song selected separately from the summary");
  click(context, {1400, 960});
  click(context, {1650, 960});
  events = page.takeEvents();
  expect(events.size() == 2 && events[0].action == ResultAction::Retry &&
             events[1].action == ResultAction::Continue,
         "result actions");
}

void startup(Device &device, Style style) {
  StartupPage page;
  Context context;
  context.mount(page);
  context.setStyle(style);
  page.setContent({}, "Loading", "Tap to start", "v0.1.0");
  context.layout(device.canvas());
  device.canvas().clear({1, 1, 1, 1});
  context.draw(device.canvas());
  bool drewVersion = false;
  for (int y = 64; y < 96 && !drewVersion; ++y) {
    for (int x = 96; x < 180; ++x) {
      if (device.readPixel(x, y).r < .95f) {
        drewVersion = true;
        break;
      }
    }
  }
  expect(drewVersion, "startup page renders version at top-left");
  page.update(false, false, .1f);
  expect(!context.needsRedraw(), "loading prompt remains cached");
  page.update(true, false, .1f);
  expect(context.needsRedraw(), "ready prompt pulses");
  page.update(true, true, .1f);
  context.draw(device.canvas());
  page.update(true, true, .1f);
  expect(!context.needsRedraw(), "activation stops prompt redraws");

  std::string errors;

  for (int i = 0; i < 40; ++i) {
    errors += "package-" + std::to_string(i) + ".zip\nInvalid BGA\n";
  }

  auto &dialog = page.dialog();
  dialog.show("Loading failed", errors, "Skip", "Retry", false);
  context.layout(device.canvas());
  expect(context.scroll({800, 480}, 900), "long error details can scroll");
  context.layout(device.canvas());
  context.draw(device.canvas());
  click(context, {1200, 900});
  expect(dialog.open() && !dialog.takeChoice(),
         "skip is disabled when no playable songs remain");
  click(context, {700, 900});
  expect(dialog.takeChoice() == Dialog::Choice::Secondary && !dialog.open(),
         "retry stays accessible while the error list scrolls");
}

void packages(Device &device, Style style) {
  PackagesPage page;
  Context context;
  context.mount(page);
  context.setStyle(style);
  page.setLabels({
      .title = "Packs & themes",
      .packagesTab = "Packs",
      .singlesTab = "Singles",
      .themesTab = "Themes",
      .packagesSection = "Music packs",
      .standaloneSection = "Singles",
      .themesSection = "Themes",
      .emptyPackages = "None",
      .emptyStandalone = "None",
      .emptyThemes = "None",
      .importMusic = "Import music",
      .importTheme = "Import theme",
      .importing = "Importing",
      .resetOrder = "Reset order",
      .hint = "Drag handle to reorder",
      .themesHint = "Higher themes override lower ones",
  });
  PackagesView view;
  view.tab = PackagesTab::Packages;
  view.canResetOrder = true;
  view.packages = {
      {.id = "builtin",
       .title = "Built-in",
       .subtitle = "Author",
       .badge = "Built-in",
       .deletable = false},
      {.id = "ext.one",
       .title = "External One",
       .subtitle = "Author",
       .badge = "",
       .deletable = true},
      {.id = "ext.two",
       .title = "External Two",
       .subtitle = "Author",
       .badge = "",
       .deletable = true},
  };
  view.standaloneSongs = {
      {.id = "single.a",
       .title = "Single A",
       .subtitle = "Artist",
       .badge = "",
       .deletable = true},
      {.id = "single.b",
       .title = "Single B",
       .subtitle = "Artist",
       .badge = "",
       .deletable = true},
  };
  view.themes = {
      {.id = "custom.a",
       .title = "Custom A",
       .subtitle = "Author · v1.0",
       .badge = "",
       .active = false,
       .deletable = true,
       .toggleable = true,
       .lockedToggle = false,
       .pinned = false},
      {.id = "custom.b",
       .title = "Custom B",
       .subtitle = "Author · v2.0",
       .badge = "",
       .active = true,
       .deletable = true,
       .toggleable = true,
       .lockedToggle = false,
       .pinned = false},
      {.id = "default",
       .title = "Default",
       .subtitle = "Rynamix · v1.0",
       .badge = "Built-in",
       .active = true,
       .deletable = false,
       .toggleable = false,
       .lockedToggle = true,
       .pinned = true},
  };
  page.update(view);
  const auto render = [&] {
    context.layout(device.canvas());
    context.draw(device.canvas());
  };
  render();

  // Drag package 0 down past the standalone section; must clamp to package 2.
  const Point handle0{126, 344};
  context.press(handle0, 0);
  context.move({126, 360}, .01);
  context.move({126, 820}, .02);
  render();
  context.release({126, 820}, .03);
  render();
  auto actions = page.takeActions();
  expect(actions.size() == 1, "dragging handle emits one MovePackage");
  const auto movePkg = std::get<MovePackage>(actions.front());
  expect(movePkg.section == PackageSection::Packages && movePkg.from == 0 &&
             movePkg.to == 2,
         "package drag clamps strictly inside the packages section");

  // Click delete on external package row 1 (built-in row 0 has no delete).
  click(context, {1788, 344});
  expect(page.takeActions().empty(),
         "built-in package row has no delete action");
  click(context, {1788, 452});
  actions = page.takeActions();
  expect(actions.size() == 1 &&
             std::get<RemovePackage>(actions.front()).section ==
                 PackageSection::Packages &&
             std::get<RemovePackage>(actions.front()).id == "ext.one",
         "delete button removes the corresponding external package");

  // Switch to Singles tab and drag standalone song 1 above standalone song 0.
  view.tab = PackagesTab::Singles;
  page.update(view);
  render();
  context.press({126, 452}, .04);
  context.move({126, 430}, .05);
  context.move({126, 330}, .06);
  render();
  context.release({126, 330}, .07);
  render();
  actions = page.takeActions();
  expect(actions.size() == 1 &&
             std::get<MovePackage>(actions.front()).section ==
                 PackageSection::StandaloneSongs &&
             std::get<MovePackage>(actions.front()).from == 1 &&
             std::get<MovePackage>(actions.front()).to == 0,
         "standalone songs reorder in their own dedicated tab");

  // Footer commands (ResetOrder on left, Import on right).
  click(context, {180, 978});
  click(context, {1740, 978});
  actions = page.takeActions();
  expect(actions.size() == 2 &&
             std::get<PackagesCommand>(actions[0]) ==
                 PackagesCommand::ResetOrder &&
             std::get<PackagesCommand>(actions[1]) == PackagesCommand::Import,
         "footer emits ResetOrder and Import commands");

  // Switch to Themes tab: toggle external theme, verify locked default cannot
  // be toggled, and verify external drag clamps above pinned default.
  view.tab = PackagesTab::Themes;
  page.update(view);
  render();
  click(context, {500, 344});
  actions = page.takeActions();
  expect(actions.size() == 1 &&
             std::get<TogglePackage>(actions.front()).section ==
                 PackageSection::Themes &&
             std::get<TogglePackage>(actions.front()).id == "custom.a" &&
             std::get<TogglePackage>(actions.front()).enabled,
         "clicking an external theme row toggles it on");

  click(context, {500, 560});
  expect(page.takeActions().empty(),
         "pinned built-in default theme cannot be toggled off");

  // Drag external theme 0 past pinned default at slot 2 -> clamps to slot 1.
  context.press({126, 344}, .1);
  context.move({126, 360}, .11);
  context.move({126, 700}, .12);
  render();
  context.release({126, 700}, .13);
  render();
  actions = page.takeActions();
  expect(actions.size() == 1 &&
             std::get<MovePackage>(actions.front()).section ==
                 PackageSection::Themes &&
             std::get<MovePackage>(actions.front()).from == 0 &&
             std::get<MovePackage>(actions.front()).to == 1,
         "dragging an external theme clamps above pinned default theme");

  // Attempting to drag pinned default theme does nothing.
  context.press({126, 560}, .2);
  context.move({126, 540}, .21);
  context.move({126, 330}, .22);
  render();
  context.release({126, 330}, .23);
  expect(page.takeActions().empty(), "pinned default theme cannot be dragged");
}
} // namespace

int testMain() {
  std::ifstream input(RDNX_TEST_FONT, std::ios::binary);
  auto bytes = std::make_shared<std::vector<std::uint8_t>>(
      std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  Fonts uiFonts;
  uiFonts.setText(bytes);
  uiFonts.setTitle(bytes);
  const auto resultsStyle = uiFonts.results();
  expect(resultsStyle.titleFonts[static_cast<std::size_t>(TextSize::Small)]
             .valid(),
         "results style provides the dedicated title font for small fast/slow "
         "counts");
  Style style;
  std::array<Font, Style::sizes.size()> fonts;
  for (std::size_t i = 0; i < fonts.size(); ++i) {
    fonts[i] = Font::load(bytes, Style::sizes[i]);
    style.fonts[i] = fonts[i].view();
  }
  {
    auto tiny = Device::offscreen({64, 64}, {64, 64});
    imageCache(*tiny);
  }
  for (Size size : {Size{1920, 1080}, Size{1366, 768}}) {
    auto device = Device::offscreen(size, {1920, 1080});
    style.minTouch = size.width == 1920 ? 0 : 96;
    if (size.width == 1920) {
      startup(*device, style);
      packages(*device, style);
    }
    catalog(*device, style);
    results(*device, style);
  }
  return 0;
}

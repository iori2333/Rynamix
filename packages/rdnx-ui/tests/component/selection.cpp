#include <algorithm>
#include <fstream>
#include <iterator>

#include <dnx/tests/test.h>
#include <dnx/tests/wait.h>
#include <dnx/ui/dialog.h>
#include <dnx/ui/screen_host.h>
#include <dnx/ui/screens/selection.h>

namespace {
using namespace dnx::ui;
using namespace dnx::render;

SelectionList library() {
  SelectionList list;
  list.rows.resize(10000, {"Song", "Author"});
  list.filter = "All";
  list.count = "10000";
  list.filters = {{"All"}, {"Pack"}};
  list.sorting = {{"Default"}, {"Name"}};
  return list;
}

void click(Context &context, Point point) {
  context.press(point);
  context.release(point);
}

void scrollAndSelect() {
  SelectionPage page(SelectionMode::Songs);
  Context context;
  context.mount(page);
  const Viewport screen{{1920, 1080}, {0, 0, 1920, 1080}};
  const auto measure = [](const TextRun &run, float size) {
    return TextMetrics{size * run.text.size() / 2, size, size * .8f};
  };
  const auto layout = [&] { context.layout(screen, measure); };
  page.setList(library());
  layout();
  const auto [begin, end] = page.visibleRows();
  expect(begin == 0 && end <= 8, "only visible songs are mounted");

  context.press({300, 780}, 1);
  context.move({300, 702}, 1.02);
  context.move({300, 618}, 1.04);
  context.release({300, 618}, 1.05);
  const auto release = page.scrollOffset();
  context.advance(.06f);
  layout();
  expect(page.scrollOffset() > release, "song list keeps moving after a fling");
  const auto caught = page.scrollOffset();
  context.press({300, 780}, 1.12);
  context.move({300, 540}, 1.17);
  layout();
  near(page.scrollOffset(), caught + 240, .01,
       "a second swipe takes over the moving list without dropping distance");
  context.release({300, 540}, 1.18);
  context.advance(.03f);
  layout();
  expect(page.scrollOffset() > caught + 240 && page.takeEvents().empty(),
         "the second swipe starts its own fling without selecting a row");
  click(context, {300, 618});
  const auto stopped = page.scrollOffset();
  context.advance(.06f);
  layout();
  expect(page.scrollOffset() == stopped && page.takeEvents().empty(),
         "stopping inertia does not select a song");

  page.select(8000, true);
  layout();
  const auto [first, last] = page.visibleRows();
  expect(first <= 8000 && last > 8000 && last - first <= 8,
         "jumping to a distant selection keeps a bounded list");
  click(context, {300, 617});
  const auto events = page.takeEvents();
  expect(events.size() == 1 && events[0].action == SelectionAction::Select &&
             events[0].index == 8000,
         "a recycled row delivers its current index");

  click(context, {650, 95});
  layout();
  expect(context.popupOpen(), "sort button opens a popup");
  click(context, {900, 180});
  expect(!context.popupOpen() && page.takeEvents().empty(),
         "dismissal cannot activate a row");
  click(context, {300, 170});
  layout();
  expect(context.popupOpen(), "filter uses the same popup host");
  click(context, {320, 310});
  const auto filter = page.takeEvents();
  expect(filter.size() == 1 && filter[0].action == SelectionAction::Filter &&
             filter[0].index == 1 && !context.popupOpen(),
         "choosing a package closes the popup");

  click(context, {300, 92});
  auto &search = page.search();
  search.insert("a曲");
  search.compose("目");
  search.eraseBackward();
  expect(search.text() == "a曲", "IME composition owns backspace");
  search.compose({});
  search.eraseBackward();
  expect(search.text() == "a", "erase an entire UTF-8 character");
  page.takeEvents();
  page.setList({});
  layout();
  click(context, {300, 320});
  click(context, {1640, 970});
  expect(page.takeEvents().empty() && page.visibleRows().second == 0,
         "empty search leaves no hidden row or play action");
}

// Record a narrow vertical strip. The same leading glyph must stay at the
// same pixels while every other character and the optional fields change.
std::vector<std::uint8_t> strip(Device &device, int x, int y, int width,
                                int height) {
  const auto rgba = device.readPixels(x, y, {width, height});
  std::vector<std::uint8_t> pixels;
  pixels.reserve(static_cast<std::size_t>(width) * height);
  for (std::size_t i = 1; i < rgba.size(); i += 4) {
    pixels.push_back(rgba[i]);
  }
  return pixels;
}

void checkInformation(Device &device, SelectionPage &page, Context &context,
                      SelectionDetail detail) {
  auto &canvas = device.canvas();
  const auto draw = [&] {
    page.setDetail(detail);
    page.prepare(device, .25f);
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
  };
  detail.title = "H";
  detail.author = "H";
  detail.metadata = "H";
  draw();
  const auto anchor = strip(device, 732, 190, 12, 595);
  ++detail.key;
  detail.title = "H " + std::string(100, 'g');
  detail.author = "H yyyy";
  detail.metadata = "H " + std::string(200, 'p');
  detail.error = "Replay unavailable";
  draw();
  expect(anchor == strip(device, 732, 190, 12, 595),
         "title, author, metadata and cards stay aligned across songs");
  const auto cards = strip(device, 732, 405, 12, 380);
  detail.author.clear();
  detail.metadata.clear();
  detail.error.clear();
  draw();
  expect(cards == strip(device, 732, 405, 12, 380),
         "missing fields preserve the card and option positions");

  // Compare the entire metadata run to the same font drawn without a clip.
  // Find the first occupied row instead of assuming a specific font ascent.
  detail.title.clear();
  detail.metadata = "gy";
  draw();
  const auto actual = strip(device, 732, 300, 56, 100);
  canvas.clear({0, 0, 0, 1});
  const auto &style = context.style();
  canvas.text({732, 330}, {"gy", style.font(TextSize::Caption), style.primary});
  const auto reference = strip(device, 732, 300, 56, 100);
  const auto glyph = [](const std::vector<std::uint8_t> &pixels) {
    const auto start = std::ranges::find_if(
        pixels, [](std::uint8_t value) { return value > 0; });
    const auto end = std::find_if(pixels.rbegin(), pixels.rend(),
                                  [](std::uint8_t value) { return value > 0; });
    expect(start != pixels.end(), "visible metadata");
    return std::vector<std::uint8_t>(start, end.base());
  };
  expect(glyph(actual) == glyph(reference),
         "metadata keeps every pixel below the baseline");
}

void checkImmediateDetails(Device &device, const Style &style,
                           SelectionMode mode) {
  SelectionPage page(mode);
  Context context;
  context.mount(page);
  context.setStyle(style);
  SelectionList list;
  list.rows = {{"First"}, {"Second"}};
  page.setList(std::move(list));

  const auto frame = [&](float seconds) {
    page.prepare(device, seconds);
    auto &canvas = device.canvas();
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
    return strip(device, 732, 190, 32, 400);
  };

  SelectionDetail detail;
  detail.title = "A";
  detail.author = "Author";
  detail.metadata = "120 BPM";
  page.setDetail(detail);
  const auto before = frame(0);

  page.select(1);
  detail.key = 1;
  detail.title = "B";
  detail.author = "Composer";
  detail.metadata = "160 BPM";
  page.setDetail(detail);
  const auto first = frame(0);
  expect(first != before, "the next selection appears on its first frame");
  expect(first == frame(.045f) && first == frame(.25f),
         "selection details stay fully visible during the background blend");
}

void checkRankRows(Device &device, Style style) {
  SelectionPage page(SelectionMode::Ranks);
  ScreenHost host;
  auto &context = host.context();
  context.images().setLoader([](const std::string &) {
    constexpr std::string_view svg =
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="64" height="32"><rect width="64" height="32" fill="white"/></svg>)";
    return dnx::render::Image::svg(
        {reinterpret_cast<const std::uint8_t *>(svg.data()), svg.size()},
        {64, 32});
  });
  context.mount(page);
  SelectionList list;
  list.rows = {{"First", "Lv. 1"}, {"Second", "Lv. 2"}};
  list.rows.front().cover = "fixture";
  page.setList(std::move(list));
  SelectionDetail detail;
  detail.charts = {{"01   Song", {}, "Hard 8"}};
  page.setDetail(std::move(detail));

  auto draw = [&] {
    context.setStyle(style);
    page.prepare(device, 0);
    auto &canvas = device.canvas();
    canvas.clear({0, 0, 0, 1});
    host.draw(device);
  };
  draw();
  expect(
      device.readPixel(660, 151).g > .6f && device.readPixel(98, 315).g < .01f,
      "rank list shares the song selection marker and transparent idle rows");
  test::waitUntil(
      [&] {
        device.canvas().clear({0, 0, 0, 1});
        host.draw(device);
        return device.readPixel(140, 201).g > .9f;
      },
      std::chrono::seconds(2),
      "a delayed cover appears on the retained rank list");
  const auto before = strip(device, 1690, 420, 115, 240);
  // Use a differently sized fixture face to make the font choice observable.
  style.titleFonts[static_cast<std::size_t>(TextSize::Body)] =
      style.font(TextSize::Heading);
  draw();
  expect(before != strip(device, 1690, 420, 115, 240),
         "stage difficulty uses the title face");
}

void checkScore(Device &device, Style style, SelectionMode mode) {
  SelectionPage page(mode);
  Context context;
  context.mount(page);
  SelectionList small;
  small.rows = {{"Song", "Author"}};
  page.setList(std::move(small));
  SelectionDetail detail;
  detail.score = "0934123";
  detail.scoreColor = style.gold;
  detail.statistics = {{"Perfect", "1200", style.gold},
                       {"Good", "23", style.success},
                       {"Miss", "4", style.warning}};
  page.setDetail(detail);
  const auto draw = [&] {
    page.prepare(device, 0);
    auto &canvas = device.canvas();
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
  };
  context.setStyle(style);
  draw();
  expect(device.readPixel(740, 961).g < .01f, "score has no tile background");
  context.hover({900, 965});
  draw();
  expect(device.readPixel(740, 961).g < .01f,
         "score stays transparent on hover");
  const auto normal = strip(device, 816, 930, 210, 80);
  style.titleFonts[static_cast<std::size_t>(TextSize::Title)] =
      style.font(TextSize::Heading);
  context.setStyle(style);
  draw();
  expect(normal != strip(device, 816, 930, 210, 80),
         "the high score uses the dedicated title font");
  click(context, {900, 965});
  draw();
  expect(context.popupOpen() && device.readPixel(731, 700).g < .01f &&
             device.readPixel(732, 700).g > .04f &&
             device.readPixel(1055, 700).g > .04f &&
             device.readPixel(1056, 700).g < .01f,
         "score details align to both edges of the score tile");
  const auto popupPixels = device.readPixels(750, 700, {290, 240});
  int y = 722;

  for (const auto &stat : detail.statistics) {
    const auto hasInk = [&](int left, int right) {
      for (int row = y - 20; row < y + 20; ++row) {
        for (int x = left; x < right; ++x) {
          const std::size_t i =
              (static_cast<std::size_t>(row - 700) * 290 + (x - 750)) * 4;
          const float r = popupPixels[i] / 255.f;
          const float g = popupPixels[i + 1] / 255.f;
          const float b = popupPixels[i + 2] / 255.f;
          if (std::abs(r - stat.color.r) < .04f &&
              std::abs(g - stat.color.g) < .04f &&
              std::abs(b - stat.color.b) < .04f) {
            return true;
          }
        }
      }
      return false;
    };
    expect(hasInk(750, 910) && hasInk(925, 1035),
           "each judgment and count share its judgment color");
    y += 78;
  }

  const auto labels = strip(device, 754, 700, 140, 42);
  const auto counts = strip(device, 930, 700, 106, 42);
  style.titleFonts[static_cast<std::size_t>(TextSize::Body)] =
      style.font(TextSize::Small);
  context.setStyle(style);
  draw();
  expect(labels != strip(device, 754, 700, 140, 42) &&
             counts != strip(device, 930, 700, 106, 42),
         "both columns use the same body-sized title face");
}

void checkReplays(Device &device, Style style, SelectionMode mode) {
  auto badge =
      device.upload({1, 1}, std::array<std::uint8_t, 4>{255, 0, 0, 255});
  SelectionPage page(mode);
  Context context;
  context.mount(page);
  context.setStyle(style);
  SelectionList small;
  small.rows = {{"Song", "Author"}};
  page.setList(std::move(small));
  SelectionDetail detail;
  detail.replayTitle = "Replays";
  detail.replays = {
      {badge.view(), style.gold, "0954321", "2026-12-12 10:03:43", "Strict",
       style.warning},
      {badge.view(), style.success, "0843210", "2026-12-10 09:08:49", {}, {}}};
  const auto draw = [&] {
    page.prepare(device, 0);
    auto &canvas = device.canvas();
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
  };
  const auto open = [&] {
    page.setDetail(detail);
    draw();
    click(context, {1400, 965});
    draw();
  };
  open();
  expect(context.popupOpen() && device.readPixel(990, 770).r > .95f &&
             device.readPixel(990, 870).r > .95f,
         "each replay draws its grade icon to the left");
  const auto hasInk = [&](int x, int y, int width, Color ink) {
    const auto rgba = device.readPixels(x, y, {width, 30});
    for (std::size_t i = 0; i < rgba.size(); i += 4) {
      if (std::abs(rgba[i] / 255.f - ink.r) < .04f &&
          std::abs(rgba[i + 1] / 255.f - ink.g) < .04f &&
          std::abs(rgba[i + 2] / 255.f - ink.b) < .04f) {
        return true;
      }
    }
    return false;
  };
  expect(device.readPixel(940, 650).g < .01f &&
             hasInk(960, 672, 130, style.muted),
         "the compact replay heading uses the disabled package section color");

  for (int x : {940, 1440}) {
    near(device.readPixel(x, 662).g, style.track.g, .01,
         "package section background spans the replay heading");
    near(device.readPixel(x, 712).g, style.track.g, .01,
         "section background fills the heading height");
    near(device.readPixel(x, 770).g, style.panel.g, .01,
         "replay records keep the popup background");
  }

  click(context, {1100, 685});
  expect(context.popupOpen() && page.takeEvents().empty(),
         "the replay heading cannot be selected");
  expect(hasInk(1050, 735, 160, style.gold) &&
             hasInk(1050, 835, 160, style.success),
         "each score uses its own grade color");
  expect(hasInk(1050, 775, 170, style.muted) &&
             hasInk(1320, 754, 105, style.warning),
         "time sits below the score and the judge mode keeps its own color");
  const auto score = strip(device, 1050, 734, 160, 38);
  style.titleFonts[static_cast<std::size_t>(TextSize::Body)] =
      style.font(TextSize::Small);
  context.setStyle(style);
  draw();
  expect(score != strip(device, 1050, 734, 160, 38),
         "replay score uses the title face");
  click(context, {1100, 870});
  const auto events = page.takeEvents();
  expect(events.size() == 1 && events[0].action == SelectionAction::Replay &&
             events[0].index == 1,
         "replay selection excludes the heading from the record index");

  detail.replays.resize(1);
  open();
  expect(hasInk(960, 772, 130, style.muted) &&
             device.readPixel(990, 870).r > .95f,
         "a single replay keeps its full row below the compact heading");
  click(context, {1100, 870});
  const auto single = page.takeEvents();
  expect(single.size() == 1 && single[0].index == 0,
         "the only replay selects record zero");

  const auto record = detail.replays.front();
  detail.replays.assign(10, record);
  open();
  expect(context.scroll({1100, 600}, 1000), "long replay list scrolls");
  draw();
  click(context, {1100, 870});
  const auto last = page.takeEvents();
  expect(last.size() == 1 && last[0].index == 9,
         "the last replay is reachable after scrolling past the heading");

  detail.replays.clear();
  detail.replayEmpty = "No replays";
  open();
  expect(hasInk(960, 772, 130, style.muted) &&
             hasInk(960, 854, 150, style.muted),
         "the empty message stays separate from the compact heading");
  click(context, {1100, 870});
  expect(page.takeEvents().empty(), "empty replay message is inactive");
}

void renderSelection() {
  auto device = Device::offscreen({1920, 1080}, {1920, 1080});
  expect(device != nullptr, "standalone selection canvas");
  std::ifstream input(RDNX_TEST_FONT, std::ios::binary);
  auto bytes = std::make_shared<std::vector<std::uint8_t>>(
      std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  Style style;
  std::array<Font, Style::sizes.size()> fonts;

  for (std::size_t i = 0; i < fonts.size(); ++i) {
    fonts[i] = Font::load(bytes, Style::sizes[i]);
    style.fonts[i] = fonts[i].view();
  }

  SelectionPage page(SelectionMode::Songs);
  Context context;
  context.mount(page);
  context.setStyle(style);
  page.setList(library());
  SelectionDetail detail;
  detail.title = "Song";
  detail.author = "Young";
  detail.metadata = "120 BPM";
  detail.chart = 0;
  detail.charts = {{"Casual", "02", {}, true, Color{0, 1, 0, 1}},
                   {"Normal", "05"},
                   {"Hard", "-", {}, false}};
  detail.optionsTitle = "Options";
  detail.options.resize(8, {"Mirror", "Off"});
  const auto draw = [&] {
    page.setDetail(detail);
    page.prepare(*device, .25f);
    auto &canvas = device->canvas();
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
  };
  draw();
  const auto optionValue = [&] {
    return std::ranges::max(strip(*device, 795, 666, 60, 24)) / 255.f;
  };
  const auto off = device->readPixel(750, 660);
  expect(optionValue() <= style.muted.g + .01f,
         "inactive option values use the muted text color");
  auto &option = detail.options.front();
  option.subtitle = "On";
  option.color = style.accent;
  draw();
  const auto active = device->readPixel(750, 660);
  expect(active.g > off.g + .1f && active.g > active.r,
         "active option background uses its accent");
  expect(optionValue() > style.muted.g + .1f,
         "active option values use the primary text color");
  option.color = style.warning;
  draw();
  const auto warning = device->readPixel(750, 660);
  const auto warningValue = optionValue();
  expect(warning.r > warning.g, "warning options have a distinct tint");
  const auto optionPixel = [&] {
    auto &canvas = device->canvas();
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
    return device->readPixel(750, 660);
  };
  context.hover({750, 660});
  const auto hover = optionPixel();
  expect(hover.r > warning.r && hover.r - hover.b > warning.r - warning.b,
         "hover strengthens the warning tint without mixing in cyan");
  context.press({750, 660});
  const auto pressed = optionPixel();
  expect(pressed.r > hover.r && pressed.r - pressed.b > hover.r - hover.b,
         "press keeps the warning hue and increases its intensity");
  context.cancel();
  near(optionPixel().r, warning.r, .01, "cancel restores the warning surface");

  option.enabled = false;
  draw();
  context.hover({750, 660});
  expect(optionPixel() == warning,
         "forced Bleed keeps the idle warning tint while hovered");
  near(optionValue(), warningValue, .01,
       "forced Bleed keeps the active value color");
  click(context, {750, 660});
  expect(page.takeEvents().empty(), "forced Bleed cannot be toggled");

  option.enabled = true;
  option.color.reset();
  option.subtitle = "Off";
  draw();
  near(device->readPixel(750, 660).g, off.g, .01,
       "turning an option off restores the original surface");
  expect(device->readPixel(96, 275).g > .6f &&
             device->readPixel(98, 400).g < .01f,
         "only the selected song has a framed surface");
  expect(device->readPixel(732, 500).g > .6f,
         "selected difficulty uses its own colored left border");
  click(context, {1260, 500});
  expect(page.takeEvents().empty(), "unavailable difficulty ignores presses");
  click(context, {1040, 500});
  const auto events = page.takeEvents();
  expect(events.size() == 1 &&
             events[0].action == SelectionAction::Difficulty &&
             events[0].index == 1,
         "difficulty card selects the chart");
  detail.chart = 1;
  detail.metadata = "180 BPM";
  draw();
  expect(device->readPixel(732, 500).g < .6f, "old chart border cleared");
  ++detail.key;
  detail.title = "Another song";
  draw();
  checkInformation(*device, page, context, detail);
  checkImmediateDetails(*device, style, SelectionMode::Songs);
  checkRankRows(*device, style);
  checkScore(*device, style, SelectionMode::Songs);
  checkReplays(*device, style, SelectionMode::Songs);
}
} // namespace

void importAndDelete() {
  SelectionPage page(SelectionMode::Songs);
  Context context;
  context.mount(page);
  const Viewport screen{{1920, 1080}, {0, 0, 1920, 1080}};
  const auto measure = [](const TextRun &run, float size) {
    return TextMetrics{size * run.text.size() / 2, size, size * .8f};
  };
  const auto layout = [&] { context.layout(screen, measure); };

  SelectionList list;
  list.filter = "All";
  list.count = "2";
  list.importLabel = "Import...";
  list.filters = {{"All"}, {.title = "External Pack", .deletable = true}};
  list.rows = {{.title = "Built-in", .subtitle = "Author"},
               {.title = "Single", .subtitle = "Author", .deletable = true}};
  page.setList(list);
  layout();

  // Click the import entry at the top of the filter menu.
  click(context, {300, 170});
  layout();
  expect(context.popupOpen(), "filter menu opens with import entry");
  click(context, {320, 240});
  auto events = page.takeEvents();
  expect(events.size() == 1 && events[0].action == SelectionAction::Import &&
             !context.popupOpen(),
         "top filter entry emits Import action");

  // Long-press a deletable package in the filter menu.
  click(context, {300, 170});
  layout();
  context.press({320, 380});
  context.advance(.6f);
  context.release({320, 380});
  events = page.takeEvents();
  expect(events.size() == 1 && events[0].action == SelectionAction::Remove &&
             events[0].index == 1 && !context.popupOpen(),
         "long-pressing an external package emits Remove without selecting it");

  // Long-press a deletable standalone song in the main list.
  context.press({300, 395});
  context.advance(.6f);
  context.release({300, 395});
  events = page.takeEvents();
  expect(events.size() == 1 &&
             events[0].action == SelectionAction::RemoveItem &&
             events[0].index == 1,
         "long-pressing a standalone song emits RemoveItem without selecting");

  // Modal status and notice dialogs block background clicks and resolve
  // cleanly.
  page.dialog().showStatus("Importing...", "Please wait");
  layout();
  expect(page.dialog().open(), "status dialog opens");
  click(context, {300, 395});
  expect(page.takeEvents().empty() && !page.dialog().takeChoice(),
         "status dialog blocks underlying rows and cannot be dismissed");
  page.dialog().close();
  layout();
  expect(!page.dialog().open(), "close hides status dialog");

  page.dialog().showNotice("Done", "Imported 1 archive", "OK");
  layout();
  expect(page.dialog().open(), "notice dialog opens");
  click(context, {960, 620});
  expect(page.dialog().takeChoice() == Dialog::Choice::Primary &&
             !page.dialog().open(),
         "notice dialog resolves on primary button");
}

int testMain() {
  scrollAndSelect();
  importAndDelete();
  renderSelection();
  return 0;
}

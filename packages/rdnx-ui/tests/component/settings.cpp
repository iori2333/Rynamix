#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <tuple>

#include <dnx/render/device.h>
#include <dnx/tests/test.h>
#include <dnx/ui/screens/settings.h>

namespace {
using namespace dnx::ui;
constexpr Viewport view{{400, 200}, {0, 0, 400, 200}};

struct Metrics {
  int calls = 0;

  dnx::render::TextMetrics operator()(const dnx::render::TextRun &run,
                                      float size) {
    ++calls;
    const auto count = std::ranges::count_if(
        run.text, [](unsigned char c) { return (c & 0xc0) != 0x80; });
    return {float(count) * size / 2, size, size * .8f};
  }
};

void gestures() {
  Context context;
  ScrollView form;
  auto &column = form.content();
  auto &scroll = column.scrollController();
  Slider slider;
  slider.setValue(.4f);
  std::vector<Edit> edits;
  slider.onEdit = [&](Edit edit) { edits.push_back(edit); };
  column.add(slider);
  std::array<Button, 8> rows;

  for (auto &row : rows) {
    column.add(row);
  }

  context.mount(form);
  context.layout(view, {});
  expect(column.bounds().w == form.bounds().w &&
             slider.bounds().w == form.bounds().w,
         "overflow leaves the entire form width available to controls");
  context.press({35, 60}, 1);
  context.move({38, 10}, 1.02);
  context.release({38, 10}, 1.03);
  context.advance(.04f);
  expect(scroll.offset() > 50 && edits.empty() && slider.value() == .4f,
         "swipe from a slider scrolls and coasts without editing");
  const auto caught = scroll.offset();
  context.layout(view, {});
  context.press({35, 60}, 1.08);
  context.move({35, 90}, 1.1);
  near(scroll.offset(), caught - 30, .01,
       "a reverse swipe takes over inertia on a scroll view");
  context.release({35, 90}, 1.11);
  context.advance(.01f);
  const auto stopped = scroll.offset();
  expect(stopped < caught - 30, "inertia follows the second swipe");
  context.layout(view, {});
  context.press({35, 60});
  context.release({35, 60});
  context.advance(.04f);
  expect(scroll.offset() == stopped && !context.captured(),
         "first tap stops inertia");
  scroll.scrollTo(0);
  context.layout(view, {});
  context.press({20, 20});
  context.move({200, 24});
  slider.setValue(.4f);
  expect(slider.value() > .4f && !context.needsLayout() &&
             scroll.offset() == 0 && edits.back().phase == EditPhase::Preview,
         "horizontal editing ignores bound value and avoids layout");
  context.cancel();
  expect(edits.back().phase == EditPhase::Cancel && slider.value() == .4f,
         "cancel rolls back a preview");
  edits.clear();
  context.press({20, 20});
  context.move({300, 22});
  context.release({300, 22});
  expect(edits.size() >= 2 &&
             std::ranges::count(edits, EditPhase::Commit, &Edit::phase) == 1 &&
             edits.back().phase == EditPhase::Commit,
         "one final commit even without a last delta");
  context.hover({392, 10});
  context.press({392, 10});
  auto *bar = context.captured();
  expect(bar && bar->pressed(), "scroll thumb activates on press");
  context.move({392, 191});
  context.release({392, 191});
  expect(!bar->pressed() && !bar->hovered(),
         "drag release restores the inactive scroll thumb");
  near(scroll.offset(), scroll.maximum(), .01,
       "independent scrollbar drags to the end");
  context.layout(view, {});
  expect(context.scroll({393, 160}, -50),
         "wheel over scrollbar controls the same viewport");
  context.layout(view, {});
  expect(slider.visibleBounds().h == 0, "slider offscreen");
  context.unmount();
  Row strip(Justify::Start, Align::Stretch, Scroll::Enabled);
  std::array<Button, 10> items;

  for (auto &item : items) {
    strip.add(item);
  }

  context.mount(strip);
  context.layout(view, {});
  context.press({130, 20});
  context.move({30, 22});
  context.release({30, 22});
  near(strip.scrollController().offset(), 100, .01,
       "horizontal strip scrolls along its main axis");
}

void popup() {
  Metrics metrics;
  Context context;
  Column column;
  Button first;
  struct CustomRow final : OptionRow {
    Label title, detail;
    CustomRow() {
      row_.add(title, 1);
      row_.add(detail);
    }
    void update(const Option &option) override {
      title.setText(option.label);
      detail.setText(option.key);
    }
  };
  std::vector<CustomRow *> rows;
  Select select([&] {
    auto row = std::make_unique<CustomRow>();
    rows.push_back(row.get());
    return row;
  });
  std::vector<Option> options;

  for (int i = 0; i < 12; ++i) {
    options.push_back({std::to_string(i), "Duplicate label"});
  }

  select.setOptions(options);
  select.setSelectedKey("10");
  int calls = 0;
  std::string choice;
  first.onClick = [&] { ++calls; };
  select.onChange = [&](std::string value) { choice = value; };
  column.add(first);
  column.add(select);
  context.mount(column);
  constexpr Viewport v{{600, 400}, {0, 0, 430, 287}};
  auto layout = [&] { context.layout(v, std::ref(metrics)); };
  const auto selectedRow = [&]() -> CustomRow * {
    for (auto *row : rows) {
      if (row->visibleBounds().h > 0 && row->detail.text() == "10") {
        return row;
      }
    }
    return nullptr;
  };
  auto open = [&] {
    context.press({40, 120});
    context.release({40, 120});
    layout();
    expect(context.popupOpen() && selectedRow() != nullptr,
           "popup reveals selected row by key");
  };
  layout();
  open();
  auto *original = selectedRow();
  context.press({20, 12});
  context.release({20, 12});
  expect(!context.popupOpen() && !calls,
         "outside click does not click through");
  options[10].label = "Updated";
  select.setOptions(options);
  layout();
  open();
  auto &row = *selectedRow();
  expect(rows.size() < options.size() && original == &row &&
             row.title.text() == "Updated" && row.detail.text() == "10" &&
             row.title.bounds().x < row.detail.bounds().x,
         "custom rows update both columns in place");
  const auto box = row.detail.visibleBounds();
  const Point point{box.x + box.w / 2, box.y + box.h / 2};
  context.press(point);
  expect(context.captured() == &row, "row handles taps on its contents");
  context.release(point);
  expect(choice == "10" && !context.popupOpen(),
         "selection reports stable key");
  open();
  context.unmount();
  expect(!context.captured() && !context.popupOpen(), "unmount forgets popup");
}

void recycledOptions() {
  Context context;
  Column form;
  Select select(Align::Start);
  form.add(select);
  context.mount(form);
  Metrics metrics;
  constexpr Viewport screen{{600, 480}, {0, 0, 600, 480}};
  auto layout = [&] { context.layout(screen, std::ref(metrics)); };
  auto tap = [&](float y) {
    context.press({40, y});
    context.release({40, y});
    layout();
  };
  std::vector<Option> options;

  for (int i = 0; i < 10000; ++i) {
    options.push_back({std::to_string(i), "Duplicate", i != 0});
  }

  std::string chosen;
  select.onChange = [&](std::string key) { chosen = key; };
  select.setOptions(options);
  select.setSelectedKey("1");
  layout();
  tap(32);
  expect(context.popupOpen() && metrics.calls < 50,
         "long menu only measures a viewport of options");
  tap(100);
  expect(context.popupOpen() && chosen.empty(),
         "a disabled row neither chooses nor dismisses");
  expect(context.scroll({40, 120}, 7600), "long menu scrolls");
  layout();
  tap(100);
  expect(!context.popupOpen() && chosen == "100",
         "recycled row reports its new key and enabled state");
  select.setSelectedKey("9999");
  layout();
  tap(32);
  tap(460);
  expect(chosen == "9999", "reopening reveals the last selected option");
}

void marquee() {
  Context context;
  MarqueeLabel label;
  label.setText("中文かなABCDEF");
  context.mount(label);
  Metrics metrics;
  Viewport narrow{{90, 50}, {0, 0, 90, 50}};
  context.layout(narrow, std::ref(metrics));
  expect(label.preview() == "中文かなA…",
         "single line preview ends with an ellipsis");
  const int calls = metrics.calls;
  context.advance(2);
  expect(label.offset() == 0, "inactive text stays still");
  label.setActive(true);
  context.advance(.5f);
  expect(label.offset() == 0, "hold before scrolling");
  context.advance(.7f);
  expect(label.offset() > 0, "active overflowing text advances");
  label.setActive(true);
  context.advance(.8f);
  near(label.offset(), 60, .01, "end of text is visible before repeating");
  expect(!context.needsLayout() && metrics.calls == calls,
         "animation only changes paint");
  label.setActive(false);
  expect(label.offset() == 0, "inactive text resets");
  label.setText("123456");
  label.setActive(true);
  context.layout(narrow, std::ref(metrics));
  context.advance(2);
  expect(label.offset() == 0 && label.preview() == "123456",
         "exact fit never scrolls");

  context.unmount();
  Row row;
  row.add(label);
  context.mount(row);
  context.layout({{320, 200}, {0, 0, 257, 160.625f}}, std::ref(metrics));
  expect(label.bounds().w < 90 && label.preview() == "123456",
         "a rounded pixel edge does not truncate an exact logical fit");
}

void checkDescenders(dnx::render::Device &device, Style style) {
  auto &canvas = device.canvas();
  ChoiceGroup choices;
  choices.options.setOptions(std::array{Option{"en", "English"}});
  Button button;
  button.setText("English");
  Column rows;
  rows.add(choices);
  rows.add(button);
  Context context;
  context.mount(rows);
  style.button = {0, 0, 0, 1};
  style.primary = {1, 1, 1, 1};
  context.setStyle(style);
  context.layout(
      canvas.viewport(), [&](const dnx::render::TextRun &run, float size) {
        auto m = canvas.measure(run);
        m.lineHeight = size; // The fixture's g extends below this nominal line.
        return m;
      });
  const dnx::render::TextRun run{"English", style.font(TextSize::Body),
                                 style.primary};
  const float width = canvas.measure(run).width;
  auto pixels = [&] {
    std::vector<std::uint8_t> result;
    for (auto box : {choices.bounds(), button.bounds()}) {
      const auto center =
          canvas.viewport().toPixels({box.w / 2, box.y + box.h / 2});
      const auto rgba =
          device.readPixels(int(center.x) - 86, int(center.y) - 25, {172, 55});
      for (int y = 0; y < 55; ++y) {
        for (int x = 0; x < 172; x += 2) {
          result.push_back(rgba[(static_cast<std::size_t>(y) * 172 + x) * 4]);
        }
      }
    }
    return result;
  };
  canvas.clear({0, 0, 0, 1});
  context.draw(canvas);
  auto actual = pixels();
  canvas.clear({0, 0, 0, 1});

  for (auto box : {choices.bounds(), button.bounds()}) {
    canvas.text({(box.w - width) / 2,
                 box.y + (box.h - Style::size(TextSize::Body)) / 2},
                run);
  }

  expect(actual == pixels(),
         "buttons preserve the full descender at the same baseline");
}

void checkControlText(dnx::render::Device &device, Style style) {
  auto &canvas = device.canvas();
  Column rows;
  ChoiceGroup choices;
  choices.options.setOptions(std::array{Option{"a", "A"}, Option{"b", "B"}});
  choices.options.select("a");
  Slider slider;
  rows.add(choices);
  rows.add(slider);
  Context context;
  context.mount(rows);
  style.accent = {1, 0, 0, 1};
  style.primary = {1, 1, 1, 1};
  context.setStyle(style);
  // Model a font with generous multiline leading even on the small fixture.
  context.layout(canvas.viewport(),
                 [&](const dnx::render::TextRun &run, float) {
                   auto metrics = canvas.measure(run);
                   metrics.lineAdvance = metrics.lineHeight + 16;
                   return metrics;
                 });
  canvas.clear({0, 0, 0, 1});
  context.draw(canvas);
  const auto view = canvas.viewport();
  auto thickness = [&](Rect box) {
    const auto bottom = view.toPixels({box.x + 12, box.y + box.h});
    int h = 0;
    while (
        h < 20 &&
        device.readPixel(int(bottom.x), int(std::round(bottom.y)) - 1 - h).r >
            .95f) {
      ++h;
    }
    return h;
  };
  const int expected = int(std::round(3 * view.bounds.h / view.logical.height));
  expect(thickness(choices.options.selected()->bounds()) == expected &&
             thickness(slider.bounds()) == expected,
         "selected option and slider share one physical underline thickness");

  for (const auto box :
       {choices.options.selected()->bounds(), slider.bounds()}) {
    const float center = box.x + box.w / 2;
    const auto topLeft = view.toPixels({center - 36, box.y});
    const auto bottomRight = view.toPixels({center + 36, box.y + box.h});
    const int x0 = int(topLeft.x);
    const int y0 = int(topLeft.y);
    const int w = std::max(1, int(bottomRight.x) - x0 + 1);
    const int h = std::max(1, int(bottomRight.y) - y0 + 1);
    const auto rgba = device.readPixels(x0, y0, {w, h});
    int top = int(box.h), bottom = -1;
    for (int y = 0; y < box.h; ++y) {
      for (int x = -36; x <= 36; x += 2) {
        auto p = view.toPixels({center + x, box.y + y});
        const int rx = std::clamp(int(p.x) - x0, 0, w - 1);
        const int ry = std::clamp(int(p.y) - y0, 0, h - 1);
        if (rgba[(static_cast<std::size_t>(ry) * w + rx) * 4 + 1] > 204) {
          top = std::min(top, y);
          bottom = y;
          break;
        }
      }
    }
    expect(bottom > top && std::abs((top + bottom + 1 - box.h) / 2) <= 2.5f,
           "button and slider text stays vertically centered");
  }
}

void checkMenuEdges(dnx::render::Device &device, Style style) {
  auto &canvas = device.canvas();
  Column column;
  Select select(Align::Start);
  column.add(select);
  Context context;
  context.mount(column);
  style.selected = {0, 1, 0, 1};
  style.accent = {1, 0, 0, 1};
  style.thumb = {0, 0, 1, .5f};
  context.setStyle(style);
  std::string chosen;
  select.onChange = [&](std::string key) { chosen = key; };

  for (int count : {2, 20}) {
    std::vector<Option> options;
    for (int i = 0; i < count; ++i) {
      options.push_back({std::to_string(i), "Entry"});
    }
    select.setOptions(options);
    select.setSelectedKey("0");
    context.layout(canvas);
    context.press({40, 30});
    context.release({40, 30});
    context.layout(canvas);
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
    context.press({40, select.bounds().h + style.gap / 3 + 20});
    auto *selected = context.captured();
    context.cancel();
    expect(context.popupOpen() && selected,
           "menu opens on the selected option");
    const auto row = selected->bounds();
    const float right = select.bounds().x + select.bounds().w;
    near(row.x + row.w, right, .01, "selection spans the full popup width");
    const auto pixel = [&](float x, float y) {
      const auto p = canvas.viewport().toPixels({x, y});
      return device.readPixel(int(p.x), int(p.y));
    };
    const auto tl =
        canvas.viewport().toPixels({row.x + style.buttonPadding, row.y + 15});
    const auto br = canvas.viewport().toPixels(
        {row.x + style.buttonPadding + 60, row.y + row.h - 15});
    const auto textRgba =
        device.readPixels(int(tl.x), int(tl.y),
                          {std::max(1, int(br.x) - int(tl.x)),
                           std::max(1, int(br.y) - int(tl.y))});
    bool leftText = false;
    for (std::size_t i = 2; i < textRgba.size(); i += 4) {
      if (textRgba[i] > 191) {
        leftText = true;
        break;
      }
    }
    expect(leftText, "menu label starts in the left padding area");
    const auto background = pixel(right - 3, row.y + 20);
    const auto underline = pixel(right - 3, row.y + row.h - 1.5f);
    const float overlay = count == 2 ? 0.f : .5f;
    near(background.g, 1 - overlay, .015,
         "selected background extends beneath the thumb");
    near(underline.r, 1 - overlay, .015,
         "underline reaches the last column of the menu");
    near(background.b, overlay, .015, "thumb overlays only overflowing menus");
    chosen.clear();
    const int index = count == 2 ? 1 : 4;
    const Point point{right - 3, row.y + index * (row.h + 4) + 20};
    context.press(point);
    context.release(point);
    expect(chosen == std::to_string(index) && !context.popupOpen(),
           "empty track passes right-edge taps to the row");
  }
}

void checkToggleAndSliderStyle(dnx::render::Device &device, Style style) {
  auto &canvas = device.canvas();
  Column rows;
  Select select(Align::Start);
  select.setOptions(std::array{Option{"a", "A"}});
  select.setSelectedKey("a");
  Slider slider;
  slider.setValue(.2f);
  Toggle toggle;
  toggle.setText("Indicator");
  toggle.setChecked(false);
  rows.add(select);
  rows.add(slider);
  rows.add(toggle);
  Context context;
  context.mount(rows);
  style.button = {.1f, .2f, .4f, 1.f};
  style.track = {.05f, .05f, .05f, 1.f};
  style.selected = {0.f, .8f, .6f, 1.f};
  style.accent = {1.f, 0.f, 0.f, 1.f};
  style.primary = {1.f, 1.f, 1.f, 1.f};
  style.muted = {.4f, .4f, .4f, 1.f};
  context.setStyle(style);
  context.layout(canvas);
  canvas.clear({0, 0, 0, 1});
  context.draw(canvas);
  const auto pixel = [&](float x, float y) {
    const auto p = canvas.viewport().toPixels({x, y});
    return device.readPixel(int(p.x), int(p.y));
  };
  const auto sb = select.bounds();
  const auto lb = slider.bounds();
  const auto tb = toggle.bounds();
  // Sample uncluttered right-side background on both Select and Slider.
  const auto selectBg = pixel(sb.x + sb.w - 160, sb.y + sb.h / 2);
  const auto sliderBg = pixel(lb.x + lb.w - 160, lb.y + lb.h / 2);
  near(sliderBg.r, selectBg.r, .02f, "slider background R matches dropdown");
  near(sliderBg.g, selectBg.g, .02f, "slider background G matches dropdown");
  near(sliderBg.b, selectBg.b, .02f, "slider background B matches dropdown");
  near(tb.h, style.controlHeight, .01f,
       "toggle title and switch fit on a single control row");

  const float trackRight = tb.x + tb.w - style.buttonPadding;
  const float trackLeft = trackRight - 84.f;
  const float trackMidY = tb.y + tb.h / 2;
  const auto offLeft = pixel(trackLeft + 16, trackMidY);
  const auto offRight = pixel(trackRight - 16, trackMidY);
  expect(offLeft.r > offRight.r + .2f, "off toggle keeps thumb on the left");

  bool changed = false;
  toggle.onChange = [&](bool value) { changed = value; };
  context.press({tb.x + 120, trackMidY});
  context.release({tb.x + 120, trackMidY});
  expect(toggle.checked() && changed, "tapping toggle row activates switch");
  context.advance(.07f);
  expect(context.needsRedraw() && !context.needsLayout(),
         "toggle slide animates without relayout");
  context.advance(.2f);
  canvas.clear({0, 0, 0, 1});
  context.draw(canvas);
  const auto onLeft = pixel(trackLeft + 16, trackMidY);
  const auto onRight = pixel(trackRight - 16, trackMidY);
  const auto onBorder = pixel(trackLeft + 42, trackMidY - 18);
  expect(onRight.r > .9f && onLeft.g > .6f && onBorder.r > .9f,
         "on toggle shifts thumb right with selected track and accent border");
}

void renderPage(SettingsPage &page, Context &context, SettingsView data) {
  using namespace dnx::render;
  std::ifstream input(RDNX_TEST_FONT, std::ios::binary);
  expect(input.good(), "open synthetic page fixture font");
  auto bytes = std::make_shared<std::vector<std::uint8_t>>(
      std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  Style style;
  std::array<Font, Style::sizes.size()> fonts;

  for (std::size_t i = 0; i < fonts.size(); ++i) {
    fonts[i] = Font::load(bytes, Style::sizes[i]);
    style.fonts[i] = fonts[i].view();
  }

  for (auto size : {Size{1920, 1080}, Size{1366, 768}}) {
    auto device = Device::offscreen(size, {1920, 1080});
    expect(device != nullptr, "standalone settings device");
    if (size.width == 1920) {
      checkDescenders(*device, style);
      checkMenuEdges(*device, style);
      checkToggleAndSliderStyle(*device, style);
    }
    checkControlText(*device, style);
    auto &canvas = device->canvas();
    auto icons = std::make_shared<IconCache>(*device);
    constexpr std::string_view svg =
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><rect width="16" height="16" fill="white"/></svg>)";
    for (auto id : {IconId::Close, IconId::ChevronDown}) {
      icons->set(id, {svg.begin(), svg.end()});
    }
    style.icons = icons;
    // Restore the model after editing the slider.
    page.update(data);
    context.setStyle(style);
    context.layout(canvas);
    canvas.clear({0, 0, 0, 1});
    context.draw(canvas);
    auto point = canvas.viewport().toPixels({1800, 89});
    expect(device->readPixel(int(point.x), int(point.y)).r > .8f,
           "close icon is rendered in its navigation slot");
    if (size.width == 1920) {
      bool drewVersion = false;
      for (int y = 955; y < 1005 && !drewVersion; ++y) {
        for (int x = 920; x < 1000; ++x) {
          if (device->readPixel(x, y).b > .2f) {
            drewVersion = true;
            break;
          }
        }
      }
      expect(drewVersion, "settings page renders version at bottom center");
    }
    page.update(data);
    context.layout(canvas);
    expect(!context.needsRedraw(),
           "unchanged settings reuse the foreground layer");
    context.press({1800, 89});
    expect(context.needsRedraw() && !context.needsLayout(),
           "navigation state invalidates retained pixels");
    context.cancel();
  }
}

void page() {
  Context context;
  SettingsPage page;
  context.mount(page);
  SettingsLabels labels;
  SettingsView viewData{};
  labels.title = "Settings";
  labels.audio = "Sound";
  labels.display = "General";
  labels.debug = "Debug";
  labels.tutorial = "Tutorial";
  labels.advancedTutorial = "Advanced Tutorial";
  labels.reset = "Reset";
  labels.exit = "Quit";
  labels.version = "v0.1.0";
  viewData.fps = "60 FPS";

  for (auto &c : labels.choices.values) {
    c = {"Title", {{"a", "First"}, {"b", "Second"}}};
  }
  labels.choices[Setting::Theme].options[1].deletable = true;

  for (auto &label : labels.toggles.values) {
    label = "Switch";
  }

  for (auto &label : labels.levels.values) {
    label = "Volume";
  }

  viewData.choices.values.fill("a");
  viewData.toggles.values.fill(false);
  viewData.levels.values.fill(.4f);
  page.setLabels(labels);
  page.update(viewData);
  Style style;
  style.minTouch = 112;
  context.setStyle(style);
  Metrics metrics;
  const Viewport scaled{{1920, 1080}, {0, 0, 1366, 768}};
  auto layout = [&] { context.layout(scaled, std::ref(metrics)); };
  layout();
  const auto calls = metrics.calls;
  page.update(viewData);
  layout();
  expect(metrics.calls == calls && page.takeActions().empty(),
         "synchronization is silent");
  auto tap = [&](Point p) {
    expect(context.press(p) && context.release(p),
           "settings control receives tap");
    layout();
  };
  tap({1500, 252});
  auto actions = page.takeActions();
  expect(actions.size() == 1 &&
             std::get<ChooseSetting>(actions.front()).field ==
                 Setting::Language &&
             std::get<ChooseSetting>(actions.front()).key == "b",
         "language change carries an owned key");
  tap({300, 696});
  actions = page.takeActions();
  expect(actions.size() == 1 &&
             std::get<SetToggle>(actions.front()).field ==
                 ToggleSetting::Indicator &&
             std::get<SetToggle>(actions.front()).value,
         "tapping a toggle row emits SetToggle");
  expect(context.scroll({300, 400}, 1000), "scroll to the menu controls");
  layout();

  for (auto [field, y] : {std::pair{Setting::Theme, 360.f},
                          std::pair{Setting::Renderer, 495.f}}) {
    tap({1000, y});
    expect(context.popupOpen(), "settings menu opens");
    tap({1000, y + 235});
    actions = page.takeActions();
    expect(actions.size() == 1 &&
               std::get<ChooseSetting>(actions.front()).field == field &&
               std::get<ChooseSetting>(actions.front()).key == "b",
           "menu key reaches settings action");
  }

  tap({1000, 360});
  expect(context.popupOpen(), "theme menu opens for long press");
  context.press({1000, 595});
  context.advance(.6f);
  context.release({1000, 595});
  layout();
  actions = page.takeActions();
  expect(!context.popupOpen() && actions.size() == 1 &&
             std::get<RemoveTheme>(actions.front()).id == "b",
         "long-pressing an external theme requests deletion without selecting");

  tap({1271, 700});
  actions = page.takeActions();
  expect(actions.size() == 2 &&
             std::get<EditLevel>(actions.front()).field == Level::Master &&
             std::get<EditLevel>(actions.front()).edit.phase ==
                 EditPhase::Preview &&
             std::get<EditLevel>(actions.back()).edit.phase ==
                 EditPhase::Commit,
         "audio slider previews and commits on tap");

  for (auto [x, y, action] :
       {std::tuple{120, 965, SettingsCommand::Tutorial},
        std::tuple{400, 965, SettingsCommand::AdvancedTutorial},
        std::tuple{1626, 965, SettingsCommand::Reset},
        std::tuple{1768, 965, SettingsCommand::Exit},
        std::tuple{1800, 89, SettingsCommand::Close}}) {
    context.press({float(x), float(y)});
    context.release({float(x), float(y)});
    actions = page.takeActions();
    expect(actions.size() == 1 &&
               std::get<SettingsCommand>(actions.front()) == action,
           "fixed actions remain accessible above scrolling content");
  }

  auto noTutorials = viewData;
  noTutorials.tutorialAvailable = false;
  noTutorials.advancedTutorialAvailable = false;
  page.update(noTutorials);
  for (auto [x, y] : {std::pair{120, 965}, std::pair{400, 965}}) {
    context.press({float(x), float(y)});
    context.release({float(x), float(y)});
    expect(page.takeActions().empty(),
           "unavailable tutorial buttons cannot be activated");
  }
  page.update(viewData);

  renderPage(page, context, viewData);
}
} // namespace
int testMain() {
  gestures();
  popup();
  recycledOptions();
  marquee();
  page();
  return 0;
}

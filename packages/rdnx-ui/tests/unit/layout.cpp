#include <cmath>
#include <limits>
#include <type_traits>

#include <dnx/tests/test.h>
#include <dnx/ui/layout.h>
#include <dnx/ui/typography.h>

namespace {
using namespace dnx::ui;
constexpr Viewport design{{1920, 1080}, {0, 0, 1920, 1080}};

struct FixedMetrics {
  int calls = 0;

  dnx::render::TextMetrics operator()(const dnx::render::TextRun &run,
                                      float size) {
    ++calls;
    int glyphs = 0;
    for (unsigned char byte : run.text) {
      if ((byte & 0xc0) != 0x80) {
        ++glyphs;
      }
    }
    return {glyphs * size / 2, size, size * .8f};
  }
};

struct SamplePage final : Page {
  Column form{Scroll::Enabled};
  Row footer{Justify::Between};
  Button left, right;
  std::array<Button, 12> options;
  ActionQueue<int> actions;

  SamplePage() {
    setBody(form);
    setFooter(footer);
    footer.add(left);
    footer.add(right);
    for (auto &option : options) {
      form.add(option);
    }
    left.onClick = [this] { actions.push(1); };
    right.onClick = [this] { actions.push(2); };
  }

  void update(std::string_view title) {
    setTitle(title);
    left.setText("Back");
    right.setText("Next");
    for (auto &option : options) {
      option.setText("Option");
    }
  }
};

void pageAndScroll() {
  Context context;
  SamplePage page;
  context.mount(page);
  FixedMetrics metrics;
  page.update("Settings");
  context.layout(design, std::ref(metrics));
  const auto id = page.left.id();
  expect(id != 0 && id != page.right.id(), "mount assigns distinct identities");
  near(page.divider().x, 96, .01, "5% horizontal page inset");
  near(page.divider().y, 143, .01, "6% vertical inset, 48 title and 30 gap");
  near(page.form.bounds().y, 167, .01, "24 units below divider");
  near(page.form.bounds().h, 752, .01, "body reserves footer and gap");
  near(page.footer.bounds().y, 943, .01, "footer pinned to bottom");
  near(page.right.bounds().x + page.right.bounds().w, 1824, .01,
       "footer uses both ends");
  near(page.form.scrollController().maximum(), 12 * 72 + 11 * 24 - 752.4, .01,
       "scroll range has no trailing gap");
  const auto count = metrics.calls;

  for (int i = 0; i < 30; ++i) {
    page.update("Settings");
    context.layout(design, std::ref(metrics));
  }

  expect(page.left.id() == id && metrics.calls == count &&
             page.actions.take().empty(),
         "synchronizing identical data leaves the measured tree and events "
         "untouched");
  expect(!context.press({110, 150}) && !context.press({110, 932}),
         "header and footer gaps are not clickable");
  expect(context.press({110, 960}) && page.left.pressed() &&
             context.captured() == &page.left,
         "footer action captures on press");
  expect(context.release({110, 960}) && !page.left.pressed(),
         "release clears capture");
  context.press({1800, 960});
  context.release({1800, 960});
  expect(page.actions.take() == std::vector{1, 2} &&
             page.actions.take().empty(),
         "one callback per action in order");

  expect(context.press({110, 180}) &&
             context.captured() == &page.options.front(),
         "first row captures");
  expect(context.scroll({110, 180}, 2000) && !context.captured(),
         "vertical scroll cancels click");
  context.layout(design, std::ref(metrics));
  expect(metrics.calls == count, "scrolling reuses measured text");
  near(page.form.scrollController().offset(),
       page.form.scrollController().maximum(), .01, "scroll clamps at end");
  near(page.options.back().bounds().y + page.options.back().bounds().h, 919,
       .01, "last row meets body edge");
  expect(page.options.front().visibleBounds().h == 0 &&
             !context.press({110, 120}),
         "offscreen rows cannot intercept input");
  expect(context.press({110, 908}) &&
             context.captured() == &page.options.back(),
         "last visible row receives input");
  context.cancel();
  const float saved = page.form.scrollController().offset();
  page.update("设置");
  context.layout(design, std::ref(metrics));
  near(page.form.scrollController().offset(), saved, .01,
       "text updates preserve scroll");
  expect(metrics.calls == count + 1, "only the changed title is measured");
  page.left.setText("Prev");
  context.layout(design, std::ref(metrics));
  expect(metrics.calls == count + 3,
         "a footer edit measures only that button at natural and final widths");
  context.layout({design.logical, {0, 0, 1366, 768}}, std::ref(metrics));
  expect(metrics.calls == count + 3,
         "output scaling updates pixel bounds without remeasuring text");
  context.layout({{1920, 1800}, {0, 0, 1920, 1800}}, std::ref(metrics));
  expect(page.form.scrollController().offset() == 0 &&
             page.form.scrollController().maximum() == 0,
         "larger viewport clamps old scroll offset");
  context.layout({{1920, 1080}, {0, 0, 856, 482}}, std::ref(metrics));
  expect(page.divider().h > 0,
         "thin rules remain visible below design resolution");
  Style style;
  style.controlHeight = 94;
  context.setStyle(style);
  context.layout(design, std::ref(metrics));
  near(page.footer.bounds().h, 94, .01,
       "style change remeasures without rebuilding");
}

struct Probe final : Component {
  int measures = 0, placements = 0;
  float height = 20;

  void grow() {
    height += 20;
    invalidate();
  }

  bool interactive() const override { return true; }

  SizeHint onMeasure(const Layout &, Extent available) override {
    ++measures;
    return {{available.width, height}, {0, height}};
  }

  void onArrange(const Layout &, Rect) override { ++placements; }
};

void visibleRows() {
  Context context;
  Column list{Scroll::Enabled};
  std::array<Probe, 64> rows;

  for (auto &row : rows) {
    list.add(row);
  }

  list.setGap(0);
  context.mount(list);
  constexpr Viewport small{{100, 80}, {0, 0, 100, 80}};
  context.layout(small, {});

  for (std::size_t i = 0; i < rows.size(); ++i) {
    expect(rows[i].measures == 1 && rows[i].placements == (i < 4),
           "only visible rows are placed on mount");
  }

  expect(context.scroll({10, 10}, 1000), "jump to distant rows");
  context.layout(small, {});

  for (std::size_t i = 0; i < rows.size(); ++i) {
    expect(rows[i].measures == 1 &&
               rows[i].placements == (i < 4 || (i >= 50 && i < 54)),
           "scroll skips measurement and intermediate rows");
  }

  expect(context.press({10, 10}) && rows[50].pressed(),
         "jump updates hit testing");
  context.cancel();

  rows[1].grow();
  rows[1].grow();
  context.layout(small, {});
  expect(rows[1].measures == 2 && rows[1].placements == 1 &&
             rows[48].placements == 1 && rows[52].visibleBounds().h == 0 &&
             context.press({10, 10}) && rows[48].pressed(),
         "batched changes above the viewport update the visible interval");
  context.cancel();
  rows.back().grow();
  context.layout(small, {});
  expect(rows[48].placements == 1 && rows[48].measures == 1,
         "editing a later row preserves the visible layout");
  list.scrollBy(-1000);
  context.layout(small, {});
  expect(rows.front().visibleBounds().h == 20 &&
             rows[1].visibleBounds().h == 60 && rows[2].visibleBounds().h == 0,
         "returning rows restore their clipped bounds");
}

void rowReflow() {
  Context context;
  Row row;
  Label first, second;
  row.setGap(0);
  row.add(first);
  row.add(second);
  first.setText("A");
  second.setText("BBBBBB");
  context.mount(row);
  constexpr Viewport narrow{{120, 100}, {0, 0, 120, 100}};
  FixedMetrics metrics;
  context.layout(narrow, std::ref(metrics));
  expect(second.lineCount() == 1, "unchanged label fits at natural width");
  first.setText("AAAAAA");
  context.layout(narrow, std::ref(metrics));
  expect(second.lineCount() == 2 && second.bounds().w == 60,
         "a new width reflows a sibling with unchanged text");
  first.setText("A");
  context.layout(narrow, std::ref(metrics));
  expect(second.lineCount() == 1 && second.bounds().w == 90,
         "reflow restores the natural width and original line count");
}

void typography() {
  constexpr TextLine title{8, 42}, caption{4, 19};

  for (auto [spacing, gap] : {std::pair{TextSpacing::Regular, 16.f},
                              std::pair{TextSpacing::Compact, 12.f}}) {
    const auto [a, b] = textPairY(title, caption, 100, spacing);
    near(b + caption.top - a - title.baseline, gap, .01,
         "gap starts at baseline");
    near((a + title.top + b + caption.baseline) / 2, 100, .01,
         "center excludes both descenders");
  }

  near(textPairY(title, {}, 100)[0], title.centeredY(100), .01,
       "absent caption adds no gap");
  Style style;
  MeasureText measure = [](const dnx::render::TextRun &run, float) {
    return dnx::render::TextMetrics{16, run.text == "g" ? 36.f : 28.f, 25, 36,
                                    48};
  };
  Layout layout{style, measure, design};
  Label label;
  MarqueeLabel marquee;

  for (auto text : {"H", "g"}) {
    label.setText(std::string(text) + "\n\nH");
    marquee.setText(text);
    near(label.measure(layout, {100, 200}).preferred.height, 132, .01,
         "three lines use two advances and one final line box");
    near(marquee.measure(layout, {100, 200}).preferred.height, 36, .01,
         "single-line controls exclude multiline leading");
  }
}

void columnsAndWidths() {
  Context context;
  Row row;
  Button first, second;
  row.add(first, 1);
  row.add(second, 2);
  context.mount(row);
  FixedMetrics metrics;
  context.layout({{468, 100}, {0, 0, 468, 100}}, std::ref(metrics));
  near(first.bounds().w, 172, .01, "one share of spare width");
  near(second.bounds().w, 272, .01, "two shares of spare width");
  context.layout({{150, 80}, {0, 0, 150, 80}}, std::ref(metrics));
  near(second.bounds().x, 78, .01, "compress gap before controls");
  context.layout({{80, 50}, {0, 0, 80, 50}}, std::ref(metrics));
  near(first.bounds().w, 40, .01,
       "impossible minimum splits the remaining width");
  near(second.bounds().x, 40, .01, "no overlap at small sizes");

  Column stack;
  Label text;
  Button next;
  text.setText(std::string("中文测试\nA B"));
  stack.add(text);
  stack.add(next);
  context.mount(stack);
  context.layout({{30, 400}, {0, 0, 30, 400}}, std::ref(metrics));
  expect(text.lineCount() == 4 && text.text() == "中文测试\nA B",
         "word wrapping preserves owned UTF-8 and explicit breaks");
  near(next.bounds().y, 144, .01, "column follows measured lines");
  Row equal{Justify::Equal};
  std::array<Button, 3> buttons;

  for (auto &button : buttons) {
    equal.add(button);
  }

  equal.setGap(0);
  context.mount(equal);

  for (auto output : {Rect{0, 0, 1920, 1080}, Rect{0, 0, 1366, 768},
                      Rect{10.25f, 24.5f, 1001.5f, 563.25f}}) {
    const Viewport view{design.logical, output};
    context.layout(view, std::ref(metrics));
    for (int i = 1; i < 3; ++i) {
      auto a = buttons[i - 1].bounds(), b = buttons[i].bounds();
      near(a.x + a.w, b.x, .001,
           "adjacent columns share the same rounded edge");
      const auto pixel = view.toPixels({b.x, b.y});
      near(pixel.x, std::round(pixel.x), .001,
           "edges snap after transforming to output pixels");
      expect(context.press({b.x, 10}) && context.captured() == &buttons[i],
             "shared edge belongs to the next item");
      context.cancel();
    }
  }

  Column scroller{Scroll::Enabled};
  MeasureText fixed = metrics;
  bool rejected = false;

  try {
    scroller.measure({context.style(), fixed, design},
                     {100, std::numeric_limits<float>::infinity()});
  } catch (const std::invalid_argument &) {
    rejected = true;
  }

  expect(rejected, "scroll axis requires a finite constraint");
}
} // namespace

int testMain() {
  static_assert(!std::is_move_constructible_v<SamplePage> &&
                !std::is_copy_constructible_v<SamplePage>);
  const auto [left, right] = Split{.35f, 40}.columns({20, 10, 1040, 400});
  near(left.w, 350, .01, "split distributes the width after the gap");
  near(right.x, 410, .01, "split preserves the parent's origin");
  near(right.x + right.w, 1060, .01, "split fills the available width");
  const auto small = Split{.5f, 40, -12}.columns({0, 0, 24, 60});
  expect(small.first.w == 0 && small.second.w == 0 && small.second.x == 24,
         "narrow splits shrink the gap and avoid negative sizes");
  pageAndScroll();
  visibleRows();
  rowReflow();
  typography();
  columnsAndWidths();
  return 0;
}

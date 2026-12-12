#include "dnx/gameplay_hud.h"
#include "dnx/app_state.h"
#include "dnx/chart_modifiers.h"
#include "dnx/game/geometry.h"
#include "dnx/ui_assets.h"
#include <format>

namespace dnx {
namespace {
render::Color tint(Color c) {
  return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
}
} // namespace
render::Color difficultyTint(std::string_view name) {
  if (name == "BASIC") {
    return tint(Color::rgb(102, 222, 156));
  }
  if (name == "NORMAL") {
    return tint(Color::rgb(99, 184, 255));
  }
  if (name == "HARD") {
    return tint(Color::rgb(255, 111, 125));
  }
  if (name == "MEGA") {
    return tint(Color::rgb(196, 143, 255));
  }
  return tint(Color::rgb(184, 194, 207));
}
ui::ModeSummary gameModeSummary(const AppState &state) {
  const ui::Style palette;
  const auto &options = state.gameOptions();
  const auto tr = state.settings.texts();
  const char *status = "";
  if (state.tutorial) {
    status = tr(TextId::ModeTutorial);
  } else if (state.replay) {
    status = tr(TextId::ModeReplay);
  } else {
    switch (options.autoplay.mode) {
    case AutoMode::Off:
      break;
    case AutoMode::LeftAuto:
      status = tr(TextId::ModeLeftAuto);
      break;
    case AutoMode::RightAuto:
      status = tr(TextId::ModeRightAuto);
      break;
    case AutoMode::LeftRightAuto:
      status = tr(TextId::ModeLeftRightAuto);
      break;
    case AutoMode::FullAuto:
      status = tr(TextId::ModeFullAuto);
      break;
    }
  }
  ui::ModeSummary result;
  result.status = {status, state.tutorial ? palette.muted : palette.gold};
  if (state.tutorial)
    return result;
  if (options.mirror)
    result.options[0] = {tr(TextId::OptionMirror), palette.muted};
  if (options.narrow != NarrowMode::Off)
    result.options[1] = {
        tr.format(TextId::ModeNarrow, tr(narrowText(options.narrow))),
        palette.muted};
  if (options.bleed)
    result.options[2] = {tr(TextId::OptionBleed), palette.warning};
  if (options.judgeMode != JudgeMode::Default)
    result.options[3] = {tr(judgeModeText(options.judgeMode)),
                         options.judgeMode == JudgeMode::Fixed
                             ? palette.accent
                             : palette.warning};
  return result;
}
ui::HudView hudView(const AppState &st) {
  const auto &session = st.session;
  const auto &chart = session.chart();
  const auto &judgments = session.judgments();
  ui::HudView view;
  view.score = judgments.score().value();
  view.combo = judgments.combo();
  if (st.tutorial)
    view.hint = st.tutorial->at(session.nowBars());
  else if (st.gameOptions().bleed)
    view.health = judgments.health().fraction();
  const double duration = st.audio.isLoaded()
                              ? st.audio.duration()
                              : audioSeconds(chart.lastNoteTime(), chart);
  if (duration > 0)
    view.progress =
        static_cast<float>(audioSeconds(session.nowBars(), chart) / duration);
  if (!session.preparing() && !session.ending().active())
    view.mode = session.playing() ? ui::HudMode::Playing : ui::HudMode::Paused;
  return view;
}

HudPresenter::HudPresenter() { context_.mount(hud_); }
void HudPresenter::load(Renderer &renderer, const Theme &theme,
                        UiAssets &assets) {
  if (theme_ == theme.id && pause_.valid())
    return;
  progress_ = loadProgressStrip(renderer, theme);
  ui::Style style;
  title_ = render::Font::load(assets.text(), style.size(ui::TextSize::Title));
  const auto captionSize = style.size(ui::TextSize::Caption);
  const auto fallback = render::Font::load(assets.text(), captionSize);
  caption_ = render::Font::load(assets.title(), ui::HudStyle::captionSize,
                                fallback.view());
  digits_ = render::Font::load(assets.title(), ui::HudStyle::digitSize);
  style.fonts[static_cast<std::size_t>(ui::TextSize::Title)] = title_.view();
  style.fonts[static_cast<std::size_t>(ui::TextSize::Caption)] =
      caption_.view();
  style.minTouch = UiAssets::minimumTouch(renderer.window());
  const auto &colors = theme.hudColors;
  style.primary = tint(colors.title);
  context_.setStyle(std::move(style));
  auto &icons = assets.icons();
  pause_ = icons.get(ui::Icon::Pause, 69).view();
  hud_.setStyle({digits_.view(), progress_.body.view(), progress_.head.view(),
                 pause_, icons.get(ui::Icon::Play, 69).view(),
                 icons.get(ui::Icon::Back, 60).view(),
                 icons.get(ui::Icon::Retry, 60).view(), tint(colors.score),
                 tint(colors.combo), tint(colors.subtitle), tint(colors.icon),
                 tint(colors.topGradient), tint(colors.healthGradient),
                 tint(colors.pauseOverlay)});
  theme_ = theme.id;
}
void HudPresenter::enter(const AppState &st) {
  const auto &chart = st.session.chart();
  hud_.setInfo({chart.songName,
                {std::format("{} {}",
                             difficultyDisplayName(chart.difficulty,
                                                   st.settings.texts()),
                             chart.level),
                 difficultyTint(chart.difficulty)},
                gameModeSummary(st),
                game::field::sideX,
                game::field::pianoY});
}
void HudPresenter::reset() {
  cancel();
  hud_.reset();
}
void HudPresenter::cancel() {
  owner_.reset();
  context_.cancel();
  hud_.takeAction();
}
bool HudPresenter::consume(AppState &st, const PointerFrame::Event &event) {
  const bool paused = !st.session.playing();
  using Phase = PointerFrame::Phase;
  const render::Point p{event.x, event.y};
  if (event.phase == Phase::Down) {
    prepare(st.render, hudView(st), 0);
    if (!context_.hitTest(p))
      return paused;
    if (!owner_ && context_.press(p))
      owner_ = event.id;
    return true;
  }
  // A pointer excluded on Down cannot enter the field on Move or Up.
  if (owner_ != event.id)
    return paused;
  if (event.phase == Phase::Move)
    context_.move(p);
  else {
    if (event.phase == Phase::Up)
      context_.release(p);
    else
      context_.cancel();
    owner_.reset();
  }
  return true;
}
void HudPresenter::prepare(Renderer &r, const ui::HudView &view,
                           float seconds) {
  const float minimum = UiAssets::minimumTouch(r.window());
  if (context_.style().minTouch != minimum) {
    auto style = context_.style();
    style.minTouch = minimum;
    context_.setStyle(std::move(style));
  }
  hud_.update(view, seconds);
  context_.layout(r.canvas());
}
void HudPresenter::draw(Renderer &r, const ui::HudView &view, float seconds) {
  prepare(r, view, seconds);
  context_.draw(r.canvas());
}
} // namespace dnx

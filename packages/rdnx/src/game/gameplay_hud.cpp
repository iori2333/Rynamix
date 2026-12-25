#include <cmath>
#include <format>

#include <dnx/app_state.h>
#include <dnx/chart_modifiers.h>
#include <dnx/game/geometry.h>
#include <dnx/gameplay_hud.h>
#include <dnx/ui_assets.h>

namespace dnx {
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

namespace {
struct GameModes {
  ui::HudLabel status, mirror, narrow, bleed, accel, judge;
};

GameModes gameModes(const AppState &state) {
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

  GameModes modes;
  modes.status = {status, state.tutorial ? palette.muted : palette.gold};

  if (state.tutorial) {
    return modes;
  }

  if (options.mirror) {
    modes.mirror = {tr(TextId::OptionMirror), palette.muted};
  }

  if (options.narrow != NarrowMode::Off) {
    modes.narrow = {
        tr.format(TextId::ModeNarrow, tr(narrowText(options.narrow))),
        palette.muted};
  }

  if (options.accel) {
    modes.accel = {tr(TextId::OptionAccel), palette.muted};
  }

  if (options.bleed) {
    modes.bleed = {tr(TextId::OptionBleed), palette.warning};
  }

  if (options.judgeMode != JudgeMode::Default) {
    modes.judge = {tr(judgeModeText(options.judgeMode)),
                   options.judgeMode == JudgeMode::Fixed ? palette.accent
                                                         : palette.warning};
  }

  return modes;
}
} // namespace

ui::ModeSummary gameModeSummary(const AppState &state) {
  const auto modes = gameModes(state);
  ui::ModeSummary result;
  result.status = modes.status;
  result.options = {modes.mirror, modes.narrow, modes.bleed, modes.judge};
  return result;
}

ui::HudView hudView(const AppState &st) {
  const auto &session = st.session;
  const auto &chart = session.chart();
  const auto &judgments = session.judgments();
  ui::HudView view;
  view.score = judgments.score().value();
  view.combo = judgments.combo();
  if (st.tutorial) {
    view.hint = st.tutorial->at(session.nowBars());
  } else if (st.gameOptions().bleed) {
    view.health = judgments.health().fraction();
  }
  const double duration = st.audio.isLoaded()
                              ? st.audio.duration()
                              : audioSeconds(chart.lastNoteTime(), chart);
  if (duration > 0) {
    view.progress =
        static_cast<float>(audioSeconds(session.nowBars(), chart) / duration);
  }
  if (!session.preparing() && !session.ending().active()) {
    view.mode = session.playing() ? ui::HudMode::Playing : ui::HudMode::Paused;
  }
  return view;
}

HudPresenter::HudPresenter() { context_.mount(hud_); }

void HudPresenter::load(Renderer &renderer, const Theme &theme,
                        UiAssets &assets) {
  const auto &progress = assets.progress(renderer, theme);
  auto style = assets.gameplayStyle();
  const auto &colors = theme.hudColors;
  style.primary = tint(colors.title);
  if (const auto caption = style.titleFont(ui::TextSize::Caption);
      caption.valid()) {
    renderer.canvas().prepareText(
        {std::format("Version {} 0123456789 | FPS P99", RDNX_VERSION), caption,
         style.accent});
  }
  context_.setStyle(std::move(style));
  hud_.setStyle({assets.digits(), progress.body.view(), progress.head.view(),
                 tint(colors.score), tint(colors.combo), tint(colors.subtitle),
                 tint(colors.icon), tint(colors.topGradient),
                 tint(colors.healthGradient), tint(colors.pauseOverlay)});
}

void HudPresenter::enter(const AppState &st) {
  const auto &chart = st.session.chart();
  const auto modes = gameModes(st);
  ui::HudInfo info;
  info.title = chart.songName;
  info.author = chart.author;
  info.difficulty = {
      std::format("{} {}",
                  difficultyDisplayName(chart.difficulty, st.settings.texts()),
                  chart.level),
      difficultyTint(chart.difficulty)};
  info.status = modes.status;
  info.upperModes = {modes.bleed, modes.judge};
  info.lowerModes = {modes.mirror, modes.narrow, modes.accel};
  info.rightLine = game::field::sideX;
  info.bottomLine = game::field::pianoY;
  hud_.setInfo(std::move(info));
}

void HudPresenter::reset() {
  cancel();
  hud_.reset();
  debugFps_ = -1;
  debugP99_ = -1;
  debugText_.clear();
}

ui::HudView HudPresenter::view(const AppState &st) {
  auto result = hudView(st);
  if (st.settings.debugHud) {
    const auto &device = st.render.device();
    const int fps = static_cast<int>(std::round(device.fps()));
    const int p99 = static_cast<int>(std::round(device.p99Fps()));
    if (fps != debugFps_ || p99 != debugP99_ || debugText_.empty()) {
      debugFps_ = fps;
      debugP99_ = p99;
      debugText_ =
          std::format("Version {} | FPS {} | P99 {}", RDNX_VERSION, fps, p99);
    }
    result.debugHud = debugText_;
  }
  return result;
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
    prepare(st.render, view(st), 0);
    if (!context_.hitTest(p)) {
      return paused;
    }
    if (!owner_ && context_.press(p)) {
      owner_ = event.id;
    }
    return true;
  }

  // A pointer excluded on Down cannot enter the field on Move or Up.
  if (owner_ != event.id) {
    return paused;
  }

  if (event.phase == Phase::Move) {
    context_.move(p);
  } else {
    if (event.phase == Phase::Up) {
      context_.release(p);
    } else {
      context_.cancel();
    }
    owner_.reset();
  }

  return true;
}

void HudPresenter::setMinimumTouch(float minimum) {
  context_.setMinimumTouch(minimum);
}

void HudPresenter::prepare(Renderer &r, const ui::HudView &view,
                           float seconds) {
  hud_.update(view, seconds);
  context_.layout(r.canvas());
}

void HudPresenter::draw(Renderer &r, const ui::HudView &view, float seconds) {
  prepare(r, view, seconds);
  context_.draw(r.canvas());
}
} // namespace dnx

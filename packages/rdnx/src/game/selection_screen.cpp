#include "dnx/selection_screen.h"
#include "dnx/app_state.h"
#include "dnx/platform.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace dnx {
namespace {
constexpr std::array autoModes{AutoMode::Off, AutoMode::FullAuto,
                               AutoMode::LeftAuto, AutoMode::RightAuto,
                               AutoMode::LeftRightAuto};
constexpr std::array autoLabels{TextId::OptionOff, TextId::ModeFullAuto,
                                TextId::ModeLeftAuto, TextId::ModeRightAuto,
                                TextId::ModeLeftRightAuto};

template <class T, std::size_t N>
void next(T &value, const std::array<T, N> &choices) {
  const auto current = std::ranges::find(choices, value);
  if (current == choices.end() || current + 1 == choices.end())
    value = choices.front();
  else
    value = *(current + 1);
}

BackgroundDisplay displayed(BackgroundDisplay value, bool hasBga) {
  if (!hasBga && value == BackgroundDisplay::Bga)
    return BackgroundDisplay::Image;
  return value;
}

std::optional<render::Color> judgeColor(JudgeMode mode) {
  const ui::Style palette;
  if (mode == JudgeMode::Strict)
    return palette.warning;
  if (mode == JudgeMode::Fixed)
    return palette.accent;
  return {};
}

std::string timestamp(const ReplaySummary &replay, Texts tr) {
  const auto date =
      platform::localTime(std::chrono::milliseconds(replay.playedAt));
  if (!date)
    return tr(TextId::UnknownTime);
  return std::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}", date->year,
                     date->month, date->day, date->hour, date->minute,
                     date->second);
}
} // namespace

SelectionScreen::SelectionScreen(ui::SelectionMode mode,
                                 ui::DecorationMotion &motion)
    : page(mode), mode_(mode), motion_(motion) {}

bool SelectionScreen::processDecorationInput(const PointerFrame::Event &event,
                                             bool popupOpen) {
  return decoration_.process(motion_, event,
                             !popupOpen &&
                                 !page.navigationContains({event.x, event.y}));
}

void SelectionScreen::prepare(AppState &state, float seconds,
                              float characterRate) {
  page.prepare(state.render.device(), seconds);
  motion_.update(seconds);
  decoration_.prepare(state.render, state.library.decorations,
                      state.settings.decorations, motion_, seconds,
                      characterRate, page.decoration());
}

void SelectionScreen::options(ui::SelectionDetail &detail,
                              const GameOptions &value, bool hasBga, Texts tr) {
  using Icon = ui::IconId;
  const ui::Style palette;
  const bool rank = mode_ == ui::SelectionMode::Ranks;
  detail.optionsTitle = tr(TextId::GameOptions);
  options_.clear();
  hasBga_ = hasBga;
  auto add = [&](Option key, Icon icon, TextId name, TextId label, bool active,
                 std::optional<render::Color> color = {}) {
    const bool enabled = !rank || key == Option::Background;
    if (active && !color)
      color = palette.accent;
    options_.push_back(key);
    detail.options.push_back(
        {tr(name), tr(label), {}, enabled, color, {}, icon});
  };
  auto toggle = [](bool on) {
    return on ? TextId::OptionOn : TextId::OptionOff;
  };

  const auto background = displayed(value.backgroundDisplay, hasBga);
  auto label = TextId::OptionOff;
  if (background == BackgroundDisplay::Image)
    label = TextId::OptionImage;
  if (background == BackgroundDisplay::Bga)
    label = TextId::OptionBga;
  add(Option::Background, Icon::Background, TextId::OptionBackground, label,
      background != BackgroundDisplay::Off);
  if (!rank) {
    add(Option::Mirror, Icon::Mirror, TextId::OptionMirror,
        toggle(value.mirror), value.mirror);
    add(Option::Narrow, Icon::Narrow, TextId::OptionNarrow,
        narrowText(value.narrow), value.narrow != NarrowMode::Off);
    add(Option::Accel, Icon::Accel, TextId::OptionAccel, toggle(value.accel),
        value.accel);
  }
  auto bleed = [&] {
    add(Option::Bleed, Icon::Bleed, TextId::OptionBleed, toggle(value.bleed),
        value.bleed,
        value.bleed ? std::optional{palette.warning} : std::nullopt);
  };
  if (rank)
    bleed();
  add(Option::Character, Icon::Character, TextId::OptionCharacter,
      toggle(value.characterHealth), value.characterHealth);
  if (!rank)
    bleed();
  add(Option::Judge, Icon::Settings, TextId::OptionJudge,
      judgeModeText(value.judgeMode), value.judgeMode != JudgeMode::Default,
      judgeColor(value.judgeMode));
  if (!rank) {
    const auto current = std::ranges::find(autoModes, value.autoplay.mode);
    add(Option::Auto, Icon::Auto, TextId::OptionAuto,
        autoLabels.at(current - autoModes.begin()),
        value.autoplay.mode != AutoMode::Off);
  }
}

void SelectionScreen::cycle(GameOptions &value, std::size_t index) const {
  const auto key = options_.at(index);
  if (mode_ == ui::SelectionMode::Ranks && key != Option::Background)
    return;

  switch (key) {
  case Option::Background:
    if (hasBga_) {
      next(value.backgroundDisplay,
           std::array{BackgroundDisplay::Off, BackgroundDisplay::Bga,
                      BackgroundDisplay::Image});
    } else {
      value.backgroundDisplay =
          value.backgroundDisplay == BackgroundDisplay::Off
              ? BackgroundDisplay::Image
              : BackgroundDisplay::Off;
    }
    break;
  case Option::Mirror:
    value.mirror = !value.mirror;
    break;
  case Option::Narrow:
    value.narrow = nextNarrow(value.narrow);
    break;
  case Option::Accel:
    value.accel = !value.accel;
    break;
  case Option::Character:
    value.characterHealth = !value.characterHealth;
    break;
  case Option::Bleed:
    value.bleed = !value.bleed;
    break;
  case Option::Judge:
    next(value.judgeMode,
         std::array{JudgeMode::Default, JudgeMode::Fixed, JudgeMode::Strict});
    break;
  case Option::Auto:
    next(value.autoplay.mode, autoModes);
    break;
  }
}

void SelectionScreen::score(ui::SelectionDetail &detail, AppState &state,
                            const ReplayScore *score, JudgeMode mode) {
  if (!score)
    return;
  grade_.load(state.render, state.theme(), score->grade);
  detail.grade = &grade_.badge();
  detail.scoreColor = detail.grade->textColor();
  detail.score = std::format("{:07d}", score->score);
  const auto tr = state.settings.texts();
  const ui::Style style;
  auto statistic = [&](TextId label, int count, render::Color ink) {
    detail.statistics.push_back(
        {tr(label), {}, std::to_string(count), false, ink});
  };
  statistic(TextId::JudgmentPerfect, score->perfect, style.gold);
  statistic(TextId::JudgmentGood, score->good, style.success);
  statistic(TextId::JudgmentMiss, score->miss, style.warning);
  if (const auto color = judgeColor(mode))
    detail.statistics.push_back(
        {tr(judgeModeText(mode)), {}, {}, false, color});
}

void SelectionScreen::replays(ui::SelectionDetail &detail, Texts tr,
                              std::span<const ReplaySummary> entries) {
  auto header = [&](std::string text) {
    detail.replays.push_back({std::move(text), {}, {}, false});
  };
  header(tr(TextId::Replays));
  if (entries.empty()) {
    const auto empty = mode_ == ui::SelectionMode::Songs
                           ? TextId::NoReplays
                           : TextId::RankNoReplays;
    header(detail.error.empty() ? tr(empty) : detail.error);
    return;
  }
  header(tr.format(TextId::ReplayHighScore, entries.front().result.score));
  replayStart_ = detail.replays.size();
  for (const auto &entry : entries) {
    const auto title =
        std::format("{}   {:07d}", std::to_underlying(entry.result.grade),
                    entry.result.score);
    const auto accent = judgeColor(entry.judgeMode);
    const char *judge = accent ? tr(judgeModeText(entry.judgeMode)) : "";
    detail.replays.push_back(
        {title, timestamp(entry, tr), judge, detail.available, accent});
  }
}

std::size_t SelectionScreen::replayIndex(std::size_t row) const {
  return row - replayStart_;
}

} // namespace dnx

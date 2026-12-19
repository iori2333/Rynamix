#include <algorithm>

#include <dnx/ui/screens/settings.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
SettingsPage::SettingsPage() {
  setNavigation(close_);
  theme_.setIcon(IconId::ChevronDown);
  theme_.onLongPress = [this](std::string id) {
    actions_.push(RemoveTheme{std::move(id)});
  };
  renderer_.setIcon(IconId::ChevronDown);
  setBody(form_);
  setFooter(footer_);
  setOverlay(dialog_);
  tutorials_.add(tutorial_);
  tutorials_.add(advancedTutorial_);
  footer_.add(tutorials_);
  footer_.add(reset_);
  close_.onClick = [this] { actions_.push(SettingsCommand::Close); };
  tutorial_.onClick = [this] { actions_.push(SettingsCommand::Tutorial); };
  advancedTutorial_.onClick = [this] {
    actions_.push(SettingsCommand::AdvancedTutorial);
  };
  reset_.onClick = [this] { actions_.push(SettingsCommand::Reset); };

  for (auto *label : {&display_, &audio_, &debug_, &fps_, &hint_}) {
    label->setMuted(true);
  }

  auto &form = form_.content();
  form.setGap(21);
  form.add(display_);
  addChoice(Setting::Language);
  addChoice(Setting::FrameRate);
  form.add(fps_);
  addLevel(Level::Background, background_);
  addChoice(Setting::Indicator);
  addChoice(Setting::Effects);
  addChoice(Setting::Chord);
  addChoice(Setting::Chain);
  addChoice(Setting::Guides);
  addMenu(Setting::Theme, theme_);
  addMenu(Setting::Renderer, renderer_);
  form.add(hint_);
  form.add(audio_);
  addLevel(Level::Master, master_);
  addLevel(Level::Music, music_);
  addLevel(Level::Sound, sound_);
  addLevel(Level::Speed, speed_);
  form.add(debug_);
  addChoice(Setting::DebugHud);
}

void SettingsPage::addChoice(Setting key) {
  auto &group = groups_[static_cast<std::size_t>(key)];
  form_.content().add(choiceLabels_[key]);
  form_.content().add(group);
  group.options.onChange = [this, key](std::string id) {
    actions_.push(ChooseSetting{key, std::move(id)});
  };
}

void SettingsPage::addMenu(Setting key, Select &menu) {
  form_.content().add(choiceLabels_[key]);
  form_.content().add(menu);
  menu.onChange = [this, key](std::string id) {
    actions_.push(ChooseSetting{key, std::move(id)});
  };
}

void SettingsPage::addLevel(Level key, Slider &control) {
  sliders_[key] = &control;
  form_.content().add(levelLabels_[key]);
  form_.content().add(control);
  control.onEdit = [this, key](Edit edit) {
    actions_.push(EditLevel{key, edit});
  };
}

void SettingsPage::setLabels(const SettingsLabels &labels) {
  setTitle(labels.title);
  display_.setText(labels.display);
  audio_.setText(labels.audio);
  debug_.setText(labels.debug);
  tutorial_.setText(labels.tutorial);
  advancedTutorial_.setText(labels.advancedTutorial);
  reset_.setText(labels.reset);
  hint_.setText(labels.backendHint);
  automatic_ = labels.automatic;
  if (version_ != labels.version) {
    version_ = labels.version;
    invalidatePaint();
  }
  for (std::size_t i = 0; i < choiceLabels_.values.size(); ++i) {
    const auto &field = labels.choices.values[i];
    choiceLabels_.values[i].setText(field.label);
    if (i < groups_.size()) {
      groups_[i].options.setOptions(field.options);
    }
  }
  theme_.setOptions(labels.choices[Setting::Theme].options);
  renderer_.setOptions(labels.choices[Setting::Renderer].options);
  for (std::size_t i = 0; i < levelLabels_.values.size(); ++i) {
    levelLabels_.values[i].setText(labels.levels.values[i]);
  }
}

void SettingsPage::update(const SettingsView &view) {
  for (std::size_t i = 0; i < groups_.size(); ++i) {
    groups_[i].options.select(view.choices.values[i]);
  }
  theme_.setSelectedKey(view.choices[Setting::Theme]);
  const auto backend = view.choices[Setting::Renderer];
  renderer_.setSelectedKey(backend, view.automaticRenderer
                                        ? std::string_view(automatic_)
                                        : std::string_view{});
  for (std::size_t i = 0; i < sliders_.values.size(); ++i) {
    sliders_.values[i]->setValue(view.levels.values[i]);
  }
  fps_.setText(view.fps);
  tutorial_.setEnabled(view.tutorialAvailable);
  advancedTutorial_.setEnabled(view.advancedTutorialAvailable);
}

void SettingsPage::onDraw(render::Canvas &canvas, const Style &style) const {
  Page::onDraw(canvas, style);
  if (version_.empty()) {
    return;
  }
  const auto face = style.font(TextSize::Caption);
  if (!face.valid()) {
    return;
  }
  const auto footer = footer_.bounds();
  const auto left = tutorials_.bounds();
  const auto right = reset_.bounds();
  const float minX = left.x + left.w + style.gap;
  const float maxX = right.x - style.gap;
  const float textWidth = canvas.measure({version_, face, style.muted}).width;
  if (maxX - minX < textWidth) {
    return;
  }
  const float x = std::clamp(footer.x + footer.w / 2, minX + textWidth / 2,
                             maxX - textWidth / 2);
  drawLine(canvas, {x, footer.y + footer.h / 2}, version_, face, style.muted,
           Align::Center);
}
} // namespace dnx::ui

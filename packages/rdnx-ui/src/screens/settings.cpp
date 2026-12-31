#include <algorithm>
#include <cmath>
#include <format>

#include <dnx/ui/screens/settings.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
SettingsPage::SettingRow::SettingRow() { attach(label_); }

void SettingsPage::SettingRow::setControl(Component &control) {
  control_ = &control;
  attach(control);
}

SizeHint SettingsPage::SettingRow::onMeasure(const Layout &layout,
                                             Extent available) {
  const auto &style = layout.style;
  const float size = std::max(style.controlHeight, style.minTouch);
  const float split = std::floor(available.width * .36f);
  const float padding = std::min(style.buttonPadding, split / 4);
  const auto labelHint = label_.measure(
      layout, {std::max(0.f, split - 2 * padding), available.height});
  float controlHeight = size;
  if (control_) {
    controlHeight =
        control_
            ->measure(layout, {std::max(0.f, available.width - split),
                               available.height})
            .preferred.height;
  }
  const float height =
      std::max({size, labelHint.preferred.height, controlHeight});
  return {{available.width, height}, {size, height}};
}

void SettingsPage::SettingRow::onArrange(const Layout &layout, Rect area) {
  const auto &style = layout.style;
  split_ = std::floor(area.w * .36f);
  const float padding = std::min(style.buttonPadding, split_ / 4);
  label_.arrange(layout, {area.x + padding, area.y,
                          std::max(0.f, split_ - 2 * padding), area.h});
  if (control_) {
    control_->arrange(layout, {area.x + split_, area.y,
                               std::max(0.f, area.w - split_), area.h});
  }
}

void SettingsPage::SettingRow::onDraw(render::Canvas &canvas,
                                      const Style &style) const {
  const auto b = bounds();
  const float splitX = control_ ? control_->bounds().x : b.x + split_;
  const float leftWidth = std::max(0.f, splitX - b.x);
  if (leftWidth <= 0) {
    return;
  }
  if (style.button.a > 0) {
    canvas.fillRect({b.x, b.y, leftWidth, b.h}, style.button);
  }
  const auto view = canvas.viewport();
  const float scale = view.bounds.h / view.logical.height;
  const float dividerWidth = std::max(1.f, std::round(scale)) / scale;
  canvas.fillRect({b.x + leftWidth - dividerWidth, b.y, dividerWidth, b.h},
                  style.divider);
}

SettingsPage::SettingsPage() {
  setNavigation(close_);
  manageContent_.setIcon(IconId::Forward);
  contentRow_.setControl(manageContent_);
  calibrateAudio_.setIcon(IconId::Forward);
  calibrationRow_.setControl(calibrateAudio_);
  offset_.setFormat([](float value) {
    const int ms = static_cast<int>(std::lround(value));
    return ms > 0 ? std::format("+{} ms", ms) : std::format("{} ms", ms);
  });
  renderer_.setIcon(IconId::ChevronDown);
  setBody(form_);
  setFooter(footer_);
  setOverlay(dialog_);
  tutorials_.add(tutorial_);
  tutorials_.add(advancedTutorial_);
  footerActions_.add(reset_);
  footerActions_.add(exit_);
  footer_.add(tutorials_);
  footer_.add(footerActions_);
  close_.onClick = [this] { actions_.push(SettingsCommand::Close); };
  manageContent_.onClick = [this] {
    actions_.push(SettingsCommand::ManageContent);
  };
  calibrateAudio_.onClick = [this] {
    actions_.push(SettingsCommand::CalibrateAudio);
  };
  tutorial_.onClick = [this] { actions_.push(SettingsCommand::Tutorial); };
  advancedTutorial_.onClick = [this] {
    actions_.push(SettingsCommand::AdvancedTutorial);
  };
  reset_.onClick = [this] { actions_.push(SettingsCommand::Reset); };
  exit_.onClick = [this] { actions_.push(SettingsCommand::Exit); };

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
  addToggle(ToggleSetting::Indicator);
  addChoice(Setting::Effects);
  addToggle(ToggleSetting::Chord);
  addToggle(ToggleSetting::Chain);
  addToggle(ToggleSetting::Guides);
  form.add(contentRow_);
  addMenu(Setting::Renderer, renderer_);
  form.add(hint_);
  form.add(audio_);
  addLevel(Level::Master, master_);
  addLevel(Level::Music, music_);
  addLevel(Level::Sound, sound_);
  addLevel(Level::Speed, speed_);
  addLevel(Level::Offset, offset_);
  form.add(calibrationRow_);
  form.add(debug_);
  addToggle(ToggleSetting::DebugHud);
}

void SettingsPage::addChoice(Setting key) {
  auto &group = groups_[static_cast<std::size_t>(key)];
  auto &row = choiceRows_[key];
  row.setControl(group);
  form_.content().add(row);
  group.options.onChange = [this, key](std::string id) {
    actions_.push(ChooseSetting{key, std::move(id)});
  };
}

void SettingsPage::addToggle(ToggleSetting key) {
  auto &control = toggles_[key];
  form_.content().add(control);
  control.onChange = [this, key](bool value) {
    actions_.push(SetToggle{key, value});
  };
}

void SettingsPage::addMenu(Setting key, Select &menu) {
  auto &row = choiceRows_[key];
  row.setControl(menu);
  form_.content().add(row);
  menu.onChange = [this, key](std::string id) {
    actions_.push(ChooseSetting{key, std::move(id)});
  };
}

void SettingsPage::addLevel(Level key, Slider &control) {
  sliders_[key] = &control;
  auto &row = levelRows_[key];
  row.setControl(control);
  form_.content().add(row);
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
  exit_.setText(labels.exit);
  contentRow_.setLabel(labels.contentLabel);
  manageContent_.setText(labels.manageContent);
  calibrationRow_.setLabel(labels.calibrationLabel);
  calibrateAudio_.setText(labels.calibrateAudio);
  hint_.setText(labels.backendHint);
  automatic_ = labels.automatic;
  if (version_ != labels.version) {
    version_ = labels.version;
    invalidatePaint();
  }
  for (std::size_t i = 0; i < choiceRows_.values.size(); ++i) {
    const auto &field = labels.choices.values[i];
    choiceRows_.values[i].setLabel(field.label);
    if (i < groups_.size()) {
      groups_[i].options.setOptions(field.options);
    }
  }
  for (std::size_t i = 0; i < toggles_.values.size(); ++i) {
    toggles_.values[i].setText(labels.toggles.values[i]);
  }
  renderer_.setOptions(labels.choices[Setting::Renderer].options);
  for (std::size_t i = 0; i < levelRows_.values.size(); ++i) {
    levelRows_.values[i].setLabel(labels.levels.values[i]);
  }
}

void SettingsPage::update(const SettingsView &view) {
  for (std::size_t i = 0; i < groups_.size(); ++i) {
    groups_[i].options.select(view.choices.values[i]);
  }
  for (std::size_t i = 0; i < toggles_.values.size(); ++i) {
    toggles_.values[i].setChecked(view.toggles.values[i]);
  }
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
  const auto right = footerActions_.bounds();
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

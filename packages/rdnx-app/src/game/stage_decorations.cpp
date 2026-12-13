#include "dnx/stage_decorations.h"
#include "dnx/app.h"
#include <utility>

namespace dnx {
namespace {
constexpr std::array sectionNames{
    TextId::DecorationCharacter, TextId::DecorationBackground,
    TextId::DecorationForeground, TextId::DecorationTitle};

} // namespace

void DecorationStage::enter(AppState &state, ui::Context &context,
                            UiAssets &assets) {
  frameTime_ = 0;
  context.mount(page_);
  context.setStyle(assets.resultsStyle());
  const auto tr = state.settings.texts();
  ui::DecorationLabels labels;
  labels.title = tr(TextId::Decorations);
  labels.preview = tr(TextId::DecorationPreview);
  labels.effects = tr(TextId::CharacterEffects);
  labels.empty = tr(TextId::NoDecoration);
  labels.attributes = {tr(TextId::EffectHealth), tr(TextId::JudgmentPerfect),
                       tr(TextId::JudgmentGood), tr(TextId::JudgmentMiss)};
  for (auto slot : decorationSlots) {
    const auto index = slotIndex(slot);
    const auto &entries = state.library.decorations[index];
    const auto &path = state.settings.decorations.paths[index];
    ui::DecorationGroup group;
    group.title = tr(sectionNames[index]);
    const auto *selected = selectedDecoration(entries, path);
    for (const auto &entry : entries) {
      group.names.push_back(entry.name);
      if (&entry == selected)
        group.selected = group.names.size();
    }
    labels.groups.push_back(std::move(group));
  }
  page_.setContent(std::move(labels));
  updateEffects(state);
}

void DecorationStage::updateEffects(const AppState &state) {
  const auto slot = slotIndex(DecorationSlot::Character);
  const auto *character = selectedDecoration(
      state.library.decorations[slot], state.settings.decorations.paths[slot]);
  const auto health = character ? character->health : HealthModifiers{};
  page_.setEffects({health.max, health.perfect, health.good, health.miss});
}

void DecorationStage::apply(App &app, AppState &state) {
  for (const auto &event : page_.takeEvents()) {
    if (event.action == ui::DecorationEvent::Action::Close) {
      app.closeDecorations();
      return;
    }
    const auto [group, item] = event.choice;
    const auto &entries = state.library.decorations.at(group);
    state.settings.decorations.paths.at(group) =
        item ? entries.at(item - 1).descriptor.path() : std::string{};
    if (group == slotIndex(DecorationSlot::Character))
      updateEffects(state);
    app.saveSettings();
  }
}

void DecorationStage::leave() {
  preview_.clear();
  thumbnails_.clear();
}

void DecorationStage::update(double dt) {
  frameTime_ = dt;
  page_.motion().update(dt);
}

bool DecorationStage::processInput(const PointerFrame::Event &event) {
  return preview_.process(page_.motion(), event);
}

void DecorationStage::prepare(AppState &state, ui::Context &context,
                              float characterRate) {
  auto &canvas = state.render.canvas();
  context.layout(canvas);
  thumbnails_.beginFrame();
  for (auto key : page_.visibleItems()) {
    const auto &image =
        state.library.decorations[key.group][key.item - 1].thumbnail;
    if (image.empty())
      continue;
    if (auto texture = thumbnails_.request(image); texture.valid())
      page_.setThumbnail(key, texture);
  }
  thumbnails_.upload(state.render.device());

  preview_.prepare(state.render, state.library.decorations,
                   state.settings.decorations, page_.motion(), frameTime_,
                   characterRate, page_.preview());
}
} // namespace dnx

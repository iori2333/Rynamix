#include "dnx/stage_decorations.h"
#include "dnx/app.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <cfloat>
#include <format>

namespace dnx {
namespace {
constexpr ImU32 white = IM_COL32(237, 247, 251, 255);
constexpr ImU32 muted = IM_COL32(156, 178, 193, 255);
constexpr ImU32 accent = IM_COL32(146, 236, 235, 255);
constexpr std::array sectionNames{
    TextId::DecorationCharacter, TextId::DecorationBackground,
    TextId::DecorationForeground, TextId::DecorationTitle};

void picture(ImDrawList &draw, const Texture &texture, ImVec2 anchor,
             float scale, float alignY, ImU32 tint = white) {
  const float x = anchor.x - texture.w * scale / 2;
  const float y = anchor.y - texture.h * scale * alignY;
  draw.AddImage(ImTextureRef{reinterpret_cast<ImTextureID>(texture.tex)},
                {x, y}, {x + texture.w * scale, y + texture.h * scale}, {0, 0},
                {1, 1}, tint);
}
} // namespace

void DecorationStage::enter() {
  expanded_.fill(false);
  resetScroll_ = true;
  motion_ = DecorationMotion(previewCenter, previewTop, previewBottom);
  frameTime_ = 0;
  frame_ = 0;
}
void DecorationStage::leave() {
  stopMotion();
  preview_.clear();
  thumbnails_.clear();
}

void DecorationStage::update(double dt) {
  frameTime_ = dt;
  motion_.update(dt);
}

bool DecorationStage::processInput(const PointerInput::Event &event) {
  return motion_.process(event, !preview_.empty());
}

void DecorationStage::draw(App &app, float characterRate) {
  const auto tr = app.state().settings.texts();
  ++frame_;
  if (thumbnails_.size() > 80) {
    std::erase_if(thumbnails_, [&](const auto &entry) {
      return frame_ - entry.second.frame > 1;
    });
  }

  ImGui::SetNextWindowPos(ui::canvasOrigin);
  ImGui::SetNextWindowSize(ui::canvasSize);
  ImGui::Begin("##decorationPage", nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::SetCursorPos(ui::size(36, 27));
  ImGui::PushFont(nullptr, 32);
  ImGui::TextUnformatted(tr(TextId::Decorations));
  ImGui::PopFont();
  auto &draw = *ImGui::GetWindowDrawList();
  draw.AddLine(ui::position(36, 83), ui::position(1244, 83),
               IM_COL32(204, 235, 247, 45));

  ImGui::SetCursorPos(ui::size(644, 104));
  if (resetScroll_) {
    ImGui::SetNextWindowScroll({0, 0});
    resetScroll_ = false;
  }
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(6, 6));
  ImGui::BeginChild("##decorationCatalog", ui::size(600, 580));
  for (const auto slot : decorationSlots) {
    drawSection(app, slot, tr(sectionNames[slotIndex(slot)]));
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
  drawPreview(app, characterRate);
  drawHealth(app);
  ImGui::End();
}

void DecorationStage::drawPreview(App &app, float characterRate) {
  auto &state = app.state();
  auto &draw = *ImGui::GetWindowDrawList();
  const auto origin = ui::position(previewTop.x, previewTop.y);
  const auto bottom = ui::position(previewBottom.x, previewBottom.y);
  draw.AddRectFilledMultiColor(
      origin, bottom, IM_COL32(16, 31, 44, 247), IM_COL32(13, 23, 34, 247),
      IM_COL32(8, 15, 26, 247), IM_COL32(9, 18, 28, 247));
  draw.PushClipRect(origin, bottom, true);
  const auto center = motion_.origin();
  preview_.select(state.library.decorations, state.settings.decorations);
  preview_.draw(draw, state.render, ui::position(center.x, center.y),
                ui::unit(DecorationMotion::worldScale), frameTime_,
                characterRate, motion_.moving(), motion_.takeCollision());
  draw.PopClipRect();
}

void DecorationStage::drawHealth(App &app) {
  const auto &state = app.state();
  const auto tr = state.settings.texts();
  const auto slot = slotIndex(DecorationSlot::Character);
  const auto *character = selectedDecoration(
      state.library.decorations[slot], state.settings.decorations.paths[slot]);
  const auto health = character ? character->health : HealthModifiers{};
  const auto origin = ui::position(previewTop.x, previewBottom.y + 10);
  const auto bottom = ui::position(previewBottom.x, 684);
  auto &draw = *ImGui::GetWindowDrawList();
  draw.AddRectFilled(origin, bottom, IM_COL32(13, 23, 34, 128));
  draw.AddText(ImGui::GetFont(), ui::unit(18),
               {origin.x + ui::unit(14), origin.y + ui::unit(10)}, white,
               tr(TextId::CharacterEffects));
  struct Effect {
    const char *label;
    int percent;
    ImU32 labelColor = muted;
    bool increaseIsBeneficial = true;
  };
  const auto &[perfect, good, miss] = ui::judgmentStyles;
  const std::array effects{
      Effect{tr(TextId::EffectHealth), health.max},
      Effect{tr(perfect.label), health.perfect, perfect.color},
      Effect{tr(good.label), health.good, good.color},
      Effect{tr(miss.label), health.miss, miss.color, false}};
  constexpr ImU32 red = IM_COL32(255, 111, 125, 255);
  const float columnWidth =
      (bottom.x - origin.x - ui::unit(28)) / effects.size();
  for (std::size_t i = 0; i < effects.size(); ++i) {
    const auto &[label, percent, labelColor, increaseIsBeneficial] = effects[i];
    const float x = origin.x + ui::unit(14) + i * columnWidth;
    draw.AddText(ui::titleFont, ui::unit(15), {x, origin.y + ui::unit(40)},
                 labelColor, label);
    const auto change = percent == 0 ? "-" : std::format("{:+d}%", percent);
    const bool beneficial = (percent > 0) == increaseIsBeneficial;
    const ImU32 color = percent == 0 ? IM_COL32_WHITE
                        : beneficial ? accent
                                     : red;
    draw.AddText(ui::titleFont, ui::unit(22), {x, origin.y + ui::unit(61)},
                 color, change.c_str());
  }
}

void DecorationStage::drawSection(App &app, DecorationSlot slot,
                                  const char *title) {
  const auto index = slotIndex(slot);
  auto &st = app.state();
  const auto &entries = st.library.decorations[index];
  auto &path = st.settings.decorations.paths[index];
  const auto emptyLabel = st.settings.texts()(TextId::NoDecoration);
  const auto *selected = selectedDecoration(entries, path);
  auto &expanded = expanded_[index];
  constexpr int columns = 6;
  const int itemCount = static_cast<int>(entries.size()) + 1;
  const bool canExpand = itemCount > columns;
  ImGui::PushID(static_cast<int>(index));
  const float width = ImGui::GetContentRegionAvail().x;
  const float headerHeight = ui::target(36);
  const auto origin = ImGui::GetCursorScreenPos();
  ImGui::BeginDisabled(!canExpand);
  if (ImGui::InvisibleButton("##expand", {width, headerHeight})) {
    expanded = !expanded;
  }
  auto &draw = *ImGui::GetWindowDrawList();
  ui::selectionSurface(draw, origin,
                       {origin.x + width, origin.y + headerHeight}, accent,
                       false, ImGui::IsItemHovered());
  const float center = origin.y + headerHeight / 2;
  draw.AddText(ImGui::GetFont(), ui::unit(20),
               {origin.x + ui::unit(12), center - ui::unit(11)}, white, title);
  if (canExpand) {
    ui::icon(draw, expanded ? ui::Icon::ChevronUp : ui::Icon::ChevronDown,
             {origin.x + width - ui::unit(24), center}, ui::unit(9), muted);
  }
  ImGui::EndDisabled();

  const int visible = expanded ? itemCount : std::min(columns, itemCount);
  const int rows = (visible + columns - 1) / columns;
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const ImVec2 tileSize{(width - gap * (columns - 1)) / columns,
                        ui::target(86)};
  ImGuiListClipper clipper;
  clipper.Begin(rows, tileSize.y + ImGui::GetStyle().ItemSpacing.y);
  while (clipper.Step()) {
    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
      for (int col = 0; col < columns && row * columns + col < visible; ++col) {
        const int item = row * columns + col;
        const DecorationEntry *entry = item == 0 ? nullptr : &entries[item - 1];
        if (!expanded && item == columns - 1 && selected &&
            selected - entries.data() >= columns - 1) {
          entry = selected;
        }
        if (col) {
          ImGui::SameLine(0, gap);
        }
        ImGui::PushID(item);
        if (drawTile(st.render, entry, entry == selected, tileSize,
                     emptyLabel)) {
          path = entry ? entry->descriptor.path() : std::string{};
          app.saveSettings();
        }
        ImGui::PopID();
      }
    }
  }
  ImGui::Dummy({0, ui::unit(4)});
  ImGui::PopID();
}

bool DecorationStage::drawTile(Renderer &renderer, const DecorationEntry *entry,
                               bool selected, ImVec2 size,
                               const char *emptyLabel) {
  const auto origin = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton("##tile", size);
  const ImVec2 end{origin.x + size.x, origin.y + size.y};
  auto &draw = *ImGui::GetWindowDrawList();
  draw.PushClipRect(origin, end, true);
  const float x = (origin.x + end.x) / 2;
  const float artTop = origin.y + ui::unit(2);
  const float labelTop = end.y - ui::unit(18);
  const float square =
      std::min(size.x - ui::unit(8), labelTop - artTop - ui::unit(6));
  const ImVec2 artCenter{x, artTop + square / 2};
  if (entry) {
    auto [it, inserted] = thumbnails_.try_emplace(entry->thumbnail.path());
    auto &thumbnail = it->second;
    thumbnail.frame = frame_;
    if (inserted) {
      thumbnail.texture = loadDecorationTexture(renderer, entry->thumbnail);
    }
    if (thumbnail.texture.valid()) {
      const float scale =
          square / std::max(thumbnail.texture.w, thumbnail.texture.h);
      picture(draw, thumbnail.texture, artCenter, scale, .5f, IM_COL32_WHITE);
    }
  }
  if (entry && (selected || ImGui::IsItemHovered())) {
    const float radius = square / 2;
    draw.AddRect({artCenter.x - radius, artCenter.y - radius},
                 {artCenter.x + radius, artCenter.y + radius},
                 selected ? accent : muted, 0, ui::unit(2));
  }
  const char *name = entry ? entry->name.c_str() : emptyLabel;
  const float textSize = ui::unit(14);
  const float textWidth =
      ImGui::GetFont()->CalcTextSizeA(textSize, FLT_MAX, 0, name).x;
  const float textX = std::max(origin.x + ui::unit(6), x - textWidth / 2);
  draw.AddText(ImGui::GetFont(), textSize,
               {textX, entry ? labelTop : origin.y + (size.y - textSize) / 2},
               selected ? accent : muted, name);
  draw.PopClipRect();
  return pressed;
}
} // namespace dnx

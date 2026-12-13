#include "dnx/stage_decorations.h"
#include "dnx/app.h"
#include "dnx/print.h"
#include "dnx/render/sdl3.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <cfloat>
#include <chrono>
#include <format>
#include <stdexcept>

namespace dnx {
namespace {
using ui::ink::accent;
using ui::ink::muted;
using ui::ink::primary;
constexpr int columns = 6;
constexpr std::array sectionNames{
    TextId::DecorationCharacter, TextId::DecorationBackground,
    TextId::DecorationForeground, TextId::DecorationTitle};

void picture(ImDrawList &draw, const Texture &texture, ImVec2 anchor,
             float scale, float alignY, ImU32 tint = primary) {
  const float x = anchor.x - texture.w * scale / 2;
  const float y = anchor.y - texture.h * scale * alignY;
  draw.AddImage(ImTextureRef{reinterpret_cast<ImTextureID>(
                    render::sdl3::texture(texture))},
                {x, y}, {x + texture.w * scale, y + texture.h * scale}, {0, 0},
                {1, 1}, tint);
}
} // namespace

void DecorationStage::enter() {
  expanded_.fill(false);
  expansion_ = {};
  resetScroll_ = true;
  motion_ = DecorationMotion(previewCenter, previewTop, previewBottom);
  frameTime_ = 0;
  frame_ = 0;
}
void DecorationStage::leave() {
  stopMotion();
  preview_.clear();
  thumbnails_.clear();
  thumbnailRequests_.clear();
  decodedThumbnails_.clear();
}

void DecorationStage::update(double dt) {
  frameTime_ = dt;
  motion_.update(dt);
}

bool DecorationStage::processInput(const PointerFrame::Event &event) {
  return motion_.process(event, !preview_.empty());
}

void DecorationStage::draw(App &app, float characterRate) {
  const auto tr = app.state().settings.texts();
  ++frame_;
  thumbnailRequests_.clear();

  ui::beginTitledPage("##decorationPage", tr(TextId::Decorations));
  drawCatalog(app);
  updateThumbnails(app.state().render);
  drawPreview(app, characterRate);
  drawHealth(app);
  ImGui::End();

  const float target = ui::target(108);
  const float overhang = (target / ui::unit(1) - ui::type::title) / 2;
  const auto edge =
      ui::position(ui::page::right + overhang, ui::page::top - overhang);
  ImGui::SetNextWindowPos({edge.x - target, edge.y});
  ImGui::SetNextWindowSize({target, target});
  ImGui::Begin("##navigation", nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoScrollbar);
  ImGui::SetCursorPos({0, 0});
  if (ui::iconButton("##close", ui::Icon::Close, {target, target}))
    app.closeDecorations();
  ImGui::End();
}

void DecorationStage::drawPreview(App &app, float characterRate) {
  auto &state = app.state();
  auto &draw = *ImGui::GetWindowDrawList();
  const auto origin = ui::position(previewTop.x, previewTop.y);
  const auto bottom = ui::position(previewBottom.x, previewBottom.y);
  draw.AddRectFilled(origin, bottom, ui::surface::previewPanel);
  draw.PushClipRect(origin, bottom, true);
  const auto center = motion_.origin();
  preview_.select(state.library.decorations, state.settings.decorations,
                  frameTime_);
  preview_.draw(draw, state.render, ui::position(center.x, center.y),
                ui::unit(DecorationMotion::displayScale), frameTime_,
                characterRate, motion_.moving(), motion_.takeCollision());
  draw.PopClipRect();
  draw.AddText(ImGui::GetFont(), ui::unit(ui::type::body),
               {origin.x + ui::unit(21), origin.y + ui::unit(15)}, primary,
               state.settings.texts()(TextId::DecorationPreview));
}

void DecorationStage::drawHealth(App &app) {
  const auto &state = app.state();
  const auto tr = state.settings.texts();
  const auto slot = slotIndex(DecorationSlot::Character);
  const auto *character = selectedDecoration(
      state.library.decorations[slot], state.settings.decorations.paths[slot]);
  const auto health = character ? character->health : HealthModifiers{};
  const auto origin = ui::position(previewTop.x, previewBottom.y + 15);
  const auto bottom = ui::position(previewBottom.x, ui::page::bottom);
  auto &draw = *ImGui::GetWindowDrawList();
  draw.AddRectFilled(origin, bottom, ui::surface::previewPanel);
  draw.AddText(ImGui::GetFont(), ui::unit(ui::type::body),
               {origin.x + ui::unit(21), origin.y + ui::unit(15)}, primary,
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
  const float columnWidth =
      (bottom.x - origin.x - ui::unit(42)) / effects.size();
  for (std::size_t i = 0; i < effects.size(); ++i) {
    const auto &[label, percent, labelColor, increaseIsBeneficial] = effects[i];
    const float x = origin.x + ui::unit(21) + i * columnWidth;
    draw.AddText(ui::titleFont, ui::unit(ui::type::caption),
                 {x, origin.y + ui::unit(60)}, labelColor, label);
    const auto change = percent == 0 ? "-" : std::format("{:+d}%", percent);
    const bool beneficial = (percent > 0) == increaseIsBeneficial;
    const ImU32 color = percent == 0 ? primary
                        : beneficial ? accent
                                     : ui::ink::warning;
    draw.AddText(ui::titleFont, ui::unit(ui::type::body),
                 {x, origin.y + ui::unit(91.5f)}, color, change.c_str());
  }
}

void DecorationStage::drawCatalog(App &app) {
  const auto &state = app.state();
  const auto tr = state.settings.texts();
  const auto spacing = ui::size(9, 9);
  const float headerHeight = ui::target(54);
  const float tileHeight = ui::target(129);
  const float rowHeight = tileHeight + spacing.y;
  const float gridOffset = headerHeight + spacing.y;
  struct Section {
    float offset;
    int visible;
    float height;
    bool canExpand;
  };
  std::array<Section, decorationSlots.size()> sections{};
  float contentHeight = 0;
  for (const auto slot : decorationSlots) {
    const auto index = slotIndex(slot);
    const int count =
        static_cast<int>(state.library.decorations[index].size()) + 1;
    const float amount = expansion_[index].advance(expanded_[index], frameTime_,
                                                   ui::Fade::selection);
    const int visible = amount > 0 ? count : std::min(columns, count);
    const int rows = (count + columns - 1) / columns;
    const float height = rowHeight * (1 + (rows - 1) * amount);
    if (slot != decorationSlots.front()) {
      contentHeight += ui::unit(24);
    }
    sections[index] = {contentHeight, visible, height, count > columns};
    contentHeight += headerHeight + height;
  }

  ImGui::SetCursorPosX(ui::unit(previewBottom.x - previewTop.x + 36));
  if (resetScroll_) {
    ImGui::SetNextWindowScroll({0, 0});
    resetScroll_ = false;
  }
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, spacing);
  ImGui::SetNextWindowContentSize({0, contentHeight});
  if (ImGui::BeginChild("##decorationCatalog", {0, 0})) {
    const auto origin = ImGui::GetCursorScreenPos();
    const float scroll = ImGui::GetScrollY();
    const float viewportTop = origin.y + scroll;
    const auto viewportEnd = ImGui::GetWindowDrawList()->GetClipRectMax();
    const float width = ImGui::GetContentRegionAvail().x;
    const ImVec2 tileSize{(width - spacing.x * (columns - 1)) / columns,
                          tileHeight};
    std::size_t active = 0;
    while (active + 1 < sections.size() &&
           sections[active + 1].offset <= scroll) {
      ++active;
    }
    // The next section pushes the active header out as it reaches the top.
    const float pinnedY =
        active + 1 < sections.size()
            ? std::min(viewportTop,
                       origin.y + sections[active + 1].offset - headerHeight)
            : viewportTop;
    for (std::size_t index = active; index < sections.size(); ++index) {
      const auto &section = sections[index];
      const float y = index == active ? pinnedY : origin.y + section.offset;
      if (y >= viewportEnd.y) {
        break;
      }
      ImGui::PushID(static_cast<int>(index));
      ImGui::SetCursorScreenPos({origin.x, y});
      if (drawSectionHeader(tr(sectionNames[index]), width, headerHeight,
                            section.canExpand, expanded_[index])) {
        if (expanded_[index] && index == active) {
          ImGui::SetScrollY(section.offset);
        }
        expanded_[index] = !expanded_[index];
      }
      ImGui::PopID();
    }
    const float tilesTop = pinnedY + headerHeight;
    for (std::size_t index = active; index < sections.size(); ++index) {
      const auto &section = sections[index];
      const float y = origin.y + section.offset + gridOffset;
      if (y >= viewportEnd.y) {
        break;
      }
      const float bottom = y + section.height - spacing.y;
      if (bottom > tilesTop) {
        ImGui::PushClipRect({origin.x, tilesTop}, {viewportEnd.x, bottom},
                            true);
        ImGui::SetCursorScreenPos({origin.x, y});
        drawSectionTiles(app, decorationSlots[index], section.visible,
                         tileSize);
        ImGui::PopClipRect();
      }
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
}

bool DecorationStage::drawSectionHeader(const char *title, float width,
                                        float height, bool canExpand,
                                        bool expanded) {
  const auto origin = ImGui::GetCursorScreenPos();
  ImGui::BeginDisabled(!canExpand);
  const bool pressed = ImGui::InvisibleButton("##expand", {width, height});
  auto &draw = *ImGui::GetWindowDrawList();
  ui::selectionSurface(draw, origin, {origin.x + width, origin.y + height},
                       accent, false, ImGui::IsItemHovered());
  const float center = origin.y + height / 2;
  draw.AddText(ImGui::GetFont(), ui::unit(ui::type::body),
               {origin.x + ui::unit(18), center - ui::unit(16.5f)}, primary,
               title);
  if (canExpand) {
    ui::icon(draw, expanded ? ui::Icon::ChevronUp : ui::Icon::ChevronDown,
             {origin.x + width - ui::unit(36), center}, ui::unit(13.5f), muted);
  }
  ImGui::EndDisabled();
  return pressed;
}

void DecorationStage::drawSectionTiles(App &app, DecorationSlot slot,
                                       int visible, ImVec2 tileSize) {
  const auto index = slotIndex(slot);
  auto &state = app.state();
  const auto &entries = state.library.decorations[index];
  auto &path = state.settings.decorations.paths[index];
  const auto emptyLabel = state.settings.texts()(TextId::NoDecoration);
  const auto *selected = selectedDecoration(entries, path);
  const int rows = (visible + columns - 1) / columns;
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  ImGui::PushID(static_cast<int>(index));
  ImGuiListClipper clipper;
  clipper.Begin(rows, tileSize.y + ImGui::GetStyle().ItemSpacing.y);
  while (clipper.Step()) {
    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
      for (int col = 0; col < columns && row * columns + col < visible; ++col) {
        const int item = row * columns + col;
        const DecorationEntry *entry = item == 0 ? nullptr : &entries[item - 1];
        if (visible <= columns && item == columns - 1 && selected &&
            selected - entries.data() >= columns - 1) {
          entry = selected;
        }
        if (col) {
          ImGui::SameLine(0, gap);
        }
        ImGui::PushID(item);
        if (drawTile(entry, entry == selected, tileSize, emptyLabel)) {
          path = entry ? entry->descriptor.path() : std::string{};
          app.saveSettings();
        }
        ImGui::PopID();
      }
    }
  }
  ImGui::PopID();
}

bool DecorationStage::drawTile(const DecorationEntry *entry, bool selected,
                               ImVec2 size, const char *emptyLabel) {
  const auto origin = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton("##tile", size);
  if (!ImGui::IsItemVisible()) {
    return pressed;
  }
  const ImVec2 end{origin.x + size.x, origin.y + size.y};
  auto &draw = *ImGui::GetWindowDrawList();
  draw.PushClipRect(origin, end, true);
  const float x = (origin.x + end.x) / 2;
  const float artTop = origin.y + ui::unit(3);
  const float labelTop = end.y - ui::unit(ui::type::caption + 3);
  const float square =
      std::min(size.x - ui::unit(12), labelTop - artTop - ui::unit(9));
  const ImVec2 artCenter{x, artTop + square / 2};
  if (entry && !entry->thumbnail.empty()) {
    if (const auto it = thumbnails_.find(entry->thumbnail.path());
        it != thumbnails_.end()) {
      auto &thumbnail = it->second;
      thumbnail.frame = frame_;
      if (thumbnail.texture.valid()) {
        const float scale =
            square / std::max(thumbnail.texture.w, thumbnail.texture.h);
        picture(draw, thumbnail.texture, artCenter, scale, .5f, IM_COL32_WHITE);
      }
    } else if (std::ranges::find(thumbnailRequests_, entry->thumbnail) ==
               thumbnailRequests_.end()) {
      thumbnailRequests_.push_back(entry->thumbnail);
    }
  }
  if (entry && (selected || ImGui::IsItemHovered())) {
    const float radius = square / 2;
    draw.AddRect({artCenter.x - radius, artCenter.y - radius},
                 {artCenter.x + radius, artCenter.y + radius},
                 selected ? accent : muted, 0, ui::unit(3));
  }
  const char *name = entry ? entry->name.c_str() : emptyLabel;
  const float textSize = ui::unit(ui::type::caption);
  const float textWidth =
      ImGui::GetFont()->CalcTextSizeA(textSize, FLT_MAX, 0, name).x;
  const float textX = std::max(origin.x + ui::unit(9), x - textWidth / 2);
  draw.AddText(ImGui::GetFont(), textSize,
               {textX, entry ? labelTop : origin.y + (size.y - textSize) / 2},
               selected ? accent : muted, name);
  draw.PopClipRect();
  return pressed;
}

void DecorationStage::updateThumbnails(Renderer &renderer) {
  if (thumbnailDecode_.valid() &&
      thumbnailDecode_.wait_for(std::chrono::seconds(0)) ==
          std::future_status::ready) {
    decodedThumbnails_ = thumbnailDecode_.get();
  }

  constexpr int uploadsPerFrame = 4;
  for (int uploaded = 0;
       uploaded < uploadsPerFrame && !decodedThumbnails_.empty();) {
    auto decoded = std::move(decodedThumbnails_.back());
    decodedThumbnails_.pop_back();
    const auto request = std::ranges::find(thumbnailRequests_, decoded.image);
    if (request == thumbnailRequests_.end()) {
      continue;
    }
    thumbnailRequests_.erase(request);
    auto &thumbnail = thumbnails_[decoded.image.path()];
    thumbnail.frame = frame_;
    if (decoded.surface) {
      try {
        thumbnail.texture = renderer.device().upload(decoded.surface);
      } catch (const std::exception &error) {
        dnx::println(stderr, "decoration thumbnail {}: {}", decoded.image.uri(),
                     error.what());
      }
    }
    ++uploaded;
  }

  constexpr std::size_t cacheSize = 96;
  while (thumbnails_.size() > cacheSize) {
    const auto oldest = std::ranges::min_element(
        thumbnails_, {}, [](const auto &entry) { return entry.second.frame; });
    if (oldest->second.frame == frame_) {
      break;
    }
    thumbnails_.erase(oldest);
  }

  if (thumbnailDecode_.valid() || !decodedThumbnails_.empty() ||
      thumbnailRequests_.empty()) {
    return;
  }
  constexpr std::size_t batchSize = 8;
  const auto count = std::min(batchSize, thumbnailRequests_.size());
  std::vector<ResourceId> batch(thumbnailRequests_.begin(),
                                thumbnailRequests_.begin() + count);
  thumbnailDecode_ = std::async(std::launch::async, [batch = std::move(batch)] {
    std::vector<DecodedThumbnail> decoded;
    decoded.reserve(batch.size());
    for (const auto &image : batch) {
      render::Image surface;
      try {
        surface = render::Image::decode(resources().read(image));
        constexpr int maxSide = 256;
        const int longest = std::max(surface.width(), surface.height());
        if (longest > maxSide) {
          const float scale = static_cast<float>(maxSide) / longest;
          surface = surface.scaled(
              {std::max(1, static_cast<int>(surface.width() * scale)),
               std::max(1, static_cast<int>(surface.height() * scale))});
        }
      } catch (const std::exception &error) {
        dnx::println(stderr, "decoration thumbnail {}: {}", image.uri(),
                     error.what());
      }
      decoded.push_back({image, std::move(surface)});
    }
    std::ranges::reverse(decoded);
    return decoded;
  });
}
} // namespace dnx

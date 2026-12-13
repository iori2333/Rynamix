#include "dnx/stage_decorations.h"
#include "dnx/app.h"
#include "dnx/print.h"
#include <algorithm>
#include <chrono>

namespace dnx {
namespace {
constexpr std::array sectionNames{
    TextId::DecorationCharacter, TextId::DecorationBackground,
    TextId::DecorationForeground, TextId::DecorationTitle};

} // namespace

void DecorationStage::enter(AppState &state, ui::Context &context,
                            Interface &interface) {
  frame_ = 0;
  frameTime_ = 0;
  motion_.reset();
  context.mount(page_);
  context.setStyle(interface.resultsStyle());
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
  page_.setIcons(interface.menuIcon(ui::Icon::Close, 96),
                 interface.menuIcon(ui::Icon::ChevronUp, 54),
                 interface.menuIcon(ui::Icon::ChevronDown, 54));
  updateEffects(state);
}

void DecorationStage::updateEffects(const AppState &state) {
  const auto slot = slotIndex(DecorationSlot::Character);
  const auto *character = selectedDecoration(
      state.library.decorations[slot], state.settings.decorations.paths[slot]);
  const auto health = character ? character->health : HealthModifiers{};
  page_.setEffects({health.max, health.perfect, health.good, health.miss});
}

void DecorationStage::apply(App &app) {
  for (const auto &event : page_.takeEvents()) {
    if (event.action == ui::DecorationEvent::Action::Close) {
      app.closeDecorations();
      return;
    }
    auto &state = app.state();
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
  motion_.reset();
  preview_.clear();
  thumbnails_.clear();
  thumbnailRequests_.clear();
  decodedThumbnails_.clear();
}

void DecorationStage::update(double dt) {
  frameTime_ = dt;
  if (motion_)
    motion_->update(dt);
}

bool DecorationStage::processInput(const PointerFrame::Event &event) {
  return motion_ && motion_->process(event, !preview_.empty());
}

void DecorationStage::prepare(AppState &state, ui::Context &context,
                              float characterRate, float opacity) {
  auto &canvas = state.render.canvas();
  context.layout(canvas);
  ++frame_;
  thumbnailRequests_.clear();
  for (auto key : page_.visibleItems()) {
    const auto &image =
        state.library.decorations[key.group][key.item - 1].thumbnail;
    if (image.empty())
      continue;
    if (auto it = thumbnails_.find(image.path()); it != thumbnails_.end()) {
      it->second.frame = frame_;
      page_.setThumbnail(key, it->second.texture.view());
    } else if (std::ranges::find(thumbnailRequests_, image) ==
               thumbnailRequests_.end()) {
      thumbnailRequests_.push_back(image);
    }
  }
  updateThumbnails(state.render);

  const auto b = page_.previewBounds();
  if (!motion_ || b.x != previewBounds_.x || b.y != previewBounds_.y ||
      b.w != previewBounds_.w || b.h != previewBounds_.h) {
    previewBounds_ = b;
    motion_.emplace(Point{b.x + b.w / 2, b.y + b.h / 2}, Point{b.x, b.y},
                    Point{b.x + b.w, b.y + b.h});
  }
  preview_.select(state.library.decorations, state.settings.decorations,
                  frameTime_);
  page_.drawPreview(canvas, opacity, [&] {
    const auto center = motion_->origin();
    preview_.draw(state.render, {center.x, center.y},
                  DecorationMotion::displayScale, frameTime_, characterRate,
                  motion_->moving(), motion_->takeCollision(), opacity);
  });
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

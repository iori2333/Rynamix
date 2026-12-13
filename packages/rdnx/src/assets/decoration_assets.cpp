#include "dnx/decoration_assets.h"
#include "dnx/image_assets.h"
#include "dnx/print.h"
#include <algorithm>
namespace dnx {
namespace {
Texture loadDecorationTexture(Renderer &renderer, const ResourceId &image) {
  if (!image.empty()) {
    try {
      return renderer.device().upload(readImage(image));
    } catch (const std::exception &error) {
      dnx::println(stderr, "装扮图片 {}: {}", image.uri(), error.what());
    }
  }
  return {};
}

} // namespace

bool DecorationAssets::process(ui::DecorationMotion &motion,
                               const PointerFrame::Event &event,
                               bool allowGrab) {
  using Phase = PointerFrame::Phase;
  if (event.phase == Phase::Down) {
    if (!allowGrab ||
        std::ranges::none_of(parts_, [](const Part &p) { return p.entry; }))
      return false;
    if (!motion.process(ui::Drag::Begin, {event.x, event.y}, event.timestamp))
      return false;
    owner_ = event.id;
    return true;
  }
  if (owner_ != event.id)
    return false;
  const auto phase = event.phase == Phase::Move ? ui::Drag::Move
                     : event.phase == Phase::Up ? ui::Drag::End
                                                : ui::Drag::Cancel;
  if (phase != ui::Drag::Move)
    owner_.reset();
  return motion.process(phase, {event.x, event.y}, event.timestamp);
}

void DecorationAssets::Part::select(const DecorationEntry *next) {
  if (entry == next)
    return;
  *this = {};
  entry = next;
  if (!entry)
    return;
  try {
    clip = readDecoration(*entry);
  } catch (const std::exception &error) {
    dnx::println(stderr, "装扮 {}: {}", entry->descriptor.uri(), error.what());
    clip.images.push_back(entry->thumbnail);
  }
}

void DecorationAssets::Part::prepare(Renderer &renderer,
                                     ui::DecorationView::Part &out,
                                     double seconds, bool moving, bool edge) {
  out.sprites.clear();
  if (!entry)
    return;
  const auto append = [&](const ui::decoration::Sprite &sprite) {
    if (sprite.opacity <= 0 || out.opacity <= 0)
      return;
    auto [it, inserted] = textures.try_emplace(sprite.image);
    if (inserted)
      it->second =
          loadDecorationTexture(renderer, clip.images.at(sprite.image));
    const auto quad = clip.quads.find(sprite.image);
    out.sprites.push_back(
        {it->second.view(),
         quad == clip.quads.end() ? std::nullopt : std::optional(quad->second),
         sprite.opacity, sprite.additive});
  };
  if (clip.animation) {
    clip.animation->update(seconds, moving, edge);
    for (const auto &sprite : clip.animation->sprites())
      append(sprite);
  } else {
    append({0, 1, false});
  }
}

void DecorationAssets::prepare(Renderer &renderer,
                               const DecorationCatalog &catalog,
                               const DecorationSelection &selection,
                               ui::DecorationMotion &motion, double seconds,
                               float characterRate, ui::DecorationView &view) {
  view.origin = motion.origin();
  const bool edge = motion.takeCollision();
  auto preparePart = [&](DecorationSlot slot, ui::DecorationView::Part &out) {
    const auto index = slotIndex(slot);
    auto &change = switches_[index];
    auto &part = parts_[index];
    part.select(change.update(
        selectedDecoration(catalog[index], selection.paths[index]), seconds));
    out.opacity = change.opacity();
    const bool body = slot == DecorationSlot::Character;
    part.prepare(renderer, out, seconds * (body ? characterRate : 1),
                 body && motion.moving(), body && edge);
  };
  preparePart(DecorationSlot::Character, view.character);
  preparePart(DecorationSlot::Background, view.background);
  preparePart(DecorationSlot::Foreground, view.foreground);
  preparePart(DecorationSlot::Title, view.title);
  view.anchors = parts_[slotIndex(DecorationSlot::Character)].clip.anchors;
}
} // namespace dnx

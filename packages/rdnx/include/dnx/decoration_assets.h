#pragma once

#include <dnx/decoration.h>
#include <dnx/game/input.h>
#include <dnx/render.h>
#include <dnx/ui/decoration_animation.h>
#include <dnx/ui/decoration_view.h>
#include <dnx/ui/fade.h>

namespace dnx {
struct DecorationClip {
  std::vector<ResourceId> images;
  std::unordered_map<std::size_t, ui::DecorationQuad> quads;
  ui::DecorationAnchors anchors;
  std::unique_ptr<ui::decoration::Animation> animation;
};

DecorationClip readDecoration(const DecorationEntry &);

class DecorationAssets {
public:
  bool process(ui::DecorationMotion &, const PointerFrame::Event &,
               bool allowGrab = true);

  void stop(ui::DecorationMotion &motion) {
    owner_.reset();
    motion.stop();
  }

  void prepare(ui::ImageCache &, const DecorationCatalog &,
               const DecorationSelection &, ui::DecorationMotion &,
               double seconds, float characterRate, ui::DecorationView &view);
  void clear() { *this = {}; }

private:
  struct Part {
    const DecorationEntry *entry = nullptr;
    DecorationClip clip;
    std::vector<ui::DecorationView::Sprite> pendingSprites;
    void select(const DecorationEntry *);
    void prepare(ui::ImageCache &, ui::DecorationView::Part &, double seconds,
                 bool moving, bool edge);
  };

  std::array<Part, decorationSlots.size()> parts_;
  std::array<ui::ContentSwitch<const DecorationEntry *>, decorationSlots.size()>
      switches_;
  std::optional<PointerFrame::Id> owner_;
};
} // namespace dnx

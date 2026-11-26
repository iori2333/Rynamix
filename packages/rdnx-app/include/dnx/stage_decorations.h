#pragma once

#include "dnx/decoration_motion.h"
#include "dnx/decoration_view.h"
#include <imgui.h>

namespace dnx {
class App;

class DecorationStage {
public:
  void enter();
  void leave();
  void update(double dt);
  bool processInput(const PointerInput::Event &event);
  void stopMotion() { motion_.stop(); }
  void draw(App &app, float characterRate);

private:
  struct Thumbnail {
    Texture texture;
    unsigned frame = 0;
  };

  void drawPreview(App &app, float characterRate);
  void drawHealth(App &app);
  void drawSection(App &app, DecorationSlot slot, const char *title);
  bool drawTile(Renderer &renderer, const DecorationEntry *entry, bool selected,
                ImVec2 size, const char *emptyLabel);

  static constexpr Point previewTop{36, 104};
  static constexpr Point previewBottom{620, 570};
  static constexpr Point previewCenter{(previewTop.x + previewBottom.x) / 2,
                                       (previewTop.y + previewBottom.y) / 2};
  std::array<bool, decorationSlots.size()> expanded_{};
  DecorationView preview_;
  DecorationMotion motion_{previewCenter, previewTop, previewBottom};
  std::unordered_map<std::string, Thumbnail> thumbnails_;
  double frameTime_ = 0;
  unsigned frame_ = 0;
  bool resetScroll_ = true;
};
} // namespace dnx

#pragma once

#include "dnx/decoration_motion.h"
#include "dnx/decoration_view.h"
#include "dnx/ui.h"
#include <future>
#include <imgui.h>
#include <vector>

namespace dnx {
class App;

class DecorationStage {
public:
  void enter();
  void leave();
  void update(double dt);
  bool processInput(const PointerFrame::Event &event);
  void stopMotion() { motion_.stop(); }
  void draw(App &app, float characterRate);

private:
  struct Thumbnail {
    Texture texture;
    unsigned frame = 0;
  };
  struct DecodedThumbnail {
    ResourceId image;
    render::Image surface;
  };

  void drawPreview(App &app, float characterRate);
  void drawHealth(App &app);
  void drawCatalog(App &app);
  bool drawSectionHeader(const char *title, float width, float height,
                         bool canExpand, bool expanded);
  void drawSectionTiles(App &app, DecorationSlot slot, int visible,
                        ImVec2 tileSize);
  bool drawTile(const DecorationEntry *entry, bool selected, ImVec2 size,
                const char *emptyLabel);
  void updateThumbnails(Renderer &renderer);

  static constexpr Point previewTop{ui::page::left, ui::page::bodyY};
  static constexpr Point previewBottom{930, ui::page::bottom - 171};
  static constexpr Point previewCenter{(previewTop.x + previewBottom.x) / 2,
                                       (previewTop.y + previewBottom.y) / 2};
  std::array<bool, decorationSlots.size()> expanded_{};
  std::array<ui::Fade, decorationSlots.size()> expansion_{};
  DecorationView preview_;
  DecorationMotion motion_{previewCenter, previewTop, previewBottom};
  std::unordered_map<std::string, Thumbnail> thumbnails_;
  std::vector<ResourceId> thumbnailRequests_;
  std::vector<DecodedThumbnail> decodedThumbnails_;
  std::future<std::vector<DecodedThumbnail>> thumbnailDecode_;
  double frameTime_ = 0;
  unsigned frame_ = 0;
  bool resetScroll_ = true;
};
} // namespace dnx

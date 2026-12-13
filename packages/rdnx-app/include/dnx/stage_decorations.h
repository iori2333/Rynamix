#pragma once

#include "dnx/decoration_motion.h"
#include "dnx/decoration_view.h"
#include "dnx/ui/screens/decorations.h"
#include <future>
#include <optional>
#include <vector>

namespace dnx {
class App;
class Interface;
struct AppState;

class DecorationStage {
public:
  void enter(AppState &state, ui::Context &context, Interface &interface);
  void apply(App &app, AppState &state);
  void leave();
  void update(double dt);
  bool processInput(const PointerFrame::Event &event);
  void stopMotion() {
    if (motion_)
      motion_->stop();
  }
  void prepare(AppState &state, ui::Context &context, float characterRate,
               float opacity);

private:
  struct Thumbnail {
    Texture texture;
    unsigned frame = 0;
  };
  struct DecodedThumbnail {
    ResourceId image;
    render::Image surface;
  };

  void updateEffects(const AppState &state);
  void updateThumbnails(Renderer &renderer);
  ui::DecorationsPage page_;
  DecorationView preview_;
  std::optional<DecorationMotion> motion_;
  render::Rect previewBounds_{};
  std::unordered_map<std::string, Thumbnail> thumbnails_;
  std::vector<ResourceId> thumbnailRequests_;
  std::vector<DecodedThumbnail> decodedThumbnails_;
  std::future<std::vector<DecodedThumbnail>> thumbnailDecode_;
  double frameTime_ = 0;
  unsigned frame_ = 0;
};
} // namespace dnx

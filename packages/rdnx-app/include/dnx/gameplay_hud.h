#pragma once
#include "dnx/model.h"
#include "dnx/render.h"
#include <array>
#include <string_view>
struct ImDrawList;
namespace dnx {
struct AppState;
class Layout;
enum class GameplayAction { None, TogglePlayback, Library, Restart };
class GameplayHud {
public:
  void load(Renderer &renderer);
  void reset() { pauseProgress_ = 0; }
  void update(bool paused, double dt);
  GameplayAction draw(const AppState &state, const Score &score,
                      const Health &health, int combo,
                      bool interactive = true) const;

private:
  enum class Alignment { Left, Right };
  void number(ImDrawList &draw, const Layout &layout, std::string_view root,
              const std::string &value, float edgeX, Alignment alignment) const;
  std::array<Texture, 10> digits_;
  Texture pause_;
  float pauseProgress_ = 0;
};
} // namespace dnx

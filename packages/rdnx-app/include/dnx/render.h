// Renderer: a small immediate-mode 2D sprite/text batcher on SDL3's renderer.
// Everything the game UI draws is a textured quad, so that is all we need.
#pragma once

#include "dnx/resources.h"
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "dnx/note_geometry.h"

namespace dnx {

struct Color {
  uint8_t r = 255, g = 255, b = 255, a = 255;
  static constexpr Color white() { return {255, 255, 255, 255}; }
  static constexpr Color rgb(int r_, int g_, int b_) {
    return {static_cast<uint8_t>(r_), static_cast<uint8_t>(g_),
            static_cast<uint8_t>(b_), 255};
  }
  Color withAlpha(uint8_t a_) const { return {r, g, b, a_}; }
};

// A GPU texture we own.
struct Texture {
  SDL_Texture *tex = nullptr;
  int w = 0, h = 0;
  bool owns = true; // false for handles that alias the renderer's cache
  ~Texture();
  Texture() = default;
  Texture(Texture &&) noexcept;
  Texture &operator=(Texture &&) noexcept;
  Texture(const Texture &) = delete;
  Texture &operator=(const Texture &) = delete;
  bool valid() const { return tex != nullptr; }
};

struct DestroyImageSurface {
  void operator()(SDL_Surface *surface) const { SDL_DestroySurface(surface); }
};
using ImageSurface = std::unique_ptr<SDL_Surface, DestroyImageSurface>;
ImageSurface decodeImage(const ResourceId &file);

class Renderer {
public:
  static std::vector<std::string> availableDrivers();

  bool init(SDL_Window *win, int w, int h,
            const std::string &requestedDriver = "auto");
  void shutdown();

  void beginFrame(Color clear);
  void endFrame();

  // Draw a whole texture in device pixels.
  void drawTexture(const Texture &t, float x, float y, float w, float h,
                   Color tint = Color::white());

  void drawWorldTexture(const Texture &texture, Point origin, Point size,
                        Point pivot = {.5f, .5f}, float rotation = 0,
                        SDL_FColor color = {1, 1, 1, 1},
                        SDL_FRect uv = {0, 0, 1, 1});
  // Strip-local X runs along the track, Y points into the playfield.
  void drawStripPart(const Texture &texture, NoteSide side, Point origin,
                     Point topLeft, Point bottomRight, SDL_FColor color,
                     SDL_FRect uv = {0, 0, 1, 1});
  void drawWorldGeometry(const Texture &texture,
                         std::span<const Point> positions,
                         std::span<const Point> uv,
                         std::span<const int> indices, SDL_FColor color);

  // Axis-aligned solid rect.
  void fillRect(float x, float y, float w, float h, Color c);

  // Load an image into a texture. Repeated calls for the same path share the
  // underlying GPU texture. Takes a filesystem path so non-ASCII song names
  // resolve; image bytes come from the shared platform resource interface.
  Texture loadImage(const ResourceId &file);
  Texture createImage(const ResourceId &file);
  Texture createTexture(SDL_Surface &surface);

  // Logical size used for layout (set by the app; the renderer handles scaling)
  int logicalW() const { return lw_; }
  int logicalH() const { return lh_; }

  SDL_Renderer *handle() const { return ren_; }
  std::string driverName() const;

private:
  struct CachedTex {
    SDL_Texture *tex = nullptr;
    int w = 0, h = 0;
  };

  SDL_Renderer *ren_ = nullptr;
  bool software_ = false;
  SDL_Window *win_ = nullptr;
  int lw_ = 0, lh_ = 0;
  int pw_ = 0, ph_ = 0;
  std::unordered_map<std::string, CachedTex> cache_;
};

} // namespace dnx

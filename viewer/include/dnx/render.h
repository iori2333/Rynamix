// Renderer: a small immediate-mode 2D sprite/text batcher on SDL3's renderer.
// Everything the game UI draws is a textured quad, so that is all we need.
#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <unordered_map>

#include <SDL3/SDL.h>

#include "dnx/model.h"

namespace dnx {

struct Color {
    uint8_t r = 255, g = 255, b = 255, a = 255;
    static constexpr Color white() { return {255, 255, 255, 255}; }
    static constexpr Color rgb(int r_, int g_, int b_) {
        return {(uint8_t)r_, (uint8_t)g_, (uint8_t)b_, 255};
    }
    Color withAlpha(uint8_t a_) const { return {r, g, b, a_}; }
};

// A GPU texture we own.
struct Texture {
    SDL_Texture* tex = nullptr;
    int w = 0, h = 0;
    bool owns = true;   // false for handles that alias the renderer's cache
    ~Texture();
    Texture() = default;
    Texture(Texture&&) noexcept;
    Texture& operator=(Texture&&) noexcept;
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    bool valid() const { return tex != nullptr; }
};

// A left / middle / right sprite triple, the layout the game itself uses for
// notes: the caps keep their aspect, the middle is a 1-px strip stretched to
// fill. Any missing piece falls back to the others.
struct NineSlice {
    Texture l, m, r;
    bool valid() const { return l.valid() || m.valid() || r.valid(); }
};

class Renderer {
public:
    bool init(SDL_Window* win, int w, int h);
    void shutdown();

    void beginFrame(Color clear);
    void endFrame();

    // Draw a whole texture in device pixels.
    void drawTexture(const Texture& t, float x, float y, float w, float h,
                     Color tint = Color::white());

    // Draw a sub-rect of a texture (src in texture pixels).
    void drawSub(const Texture& t, float sx, float sy, float sw, float sh,
                 float dx, float dy, float dw, float dh, Color tint = Color::white());

    // Axis-aligned solid rect.
    void fillRect(float x, float y, float w, float h, Color c);

    // Horizontal left/middle/right stretch of a NineSlice. The caps are drawn
    // at their natural aspect, clamped so a narrow note does not invert them.
    void drawNineSliceH(const NineSlice& ns, float x, float y, float w, float h,
                        Color tint = Color::white());

    // Vertical gradient rect (top -> bottom), built from strips.
    void fillVGradient(float x, float y, float w, float h, Color top, Color bottom);

    // Load a PNG into a texture. Repeated calls for the same path share the
    // underlying GPU texture. Takes a filesystem path so non-ASCII song names
    // resolve; the bytes are read through std::ifstream, not stb's fopen.
    Texture loadImage(const std::filesystem::path& file);

    // Reads the current backbuffer and writes it as a PNG.
    // Must be called after drawing and before endFrame().
    bool saveScreenshot(const std::string& path);

    // Logical size used for layout (set by the app; the renderer handles scaling)
    int logicalW() const { return lw_; }
    int logicalH() const { return lh_; }

    SDL_Renderer* handle() const { return ren_; }

private:
    struct CachedTex { SDL_Texture* tex = nullptr; int w = 0, h = 0; };

    SDL_Renderer* ren_ = nullptr;
    SDL_Window* win_ = nullptr;
    int lw_ = 0, lh_ = 0;
    int pw_ = 0, ph_ = 0;
    std::unordered_map<std::string, CachedTex> cache_;
};

}  // namespace dnx

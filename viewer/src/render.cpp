#include "dnx/render.h"

#include "dnx/pathutil.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <print>
#include <string>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace dnx {

namespace fs = std::filesystem;

Texture::~Texture() {
    if (tex && owns) SDL_DestroyTexture(tex);
}
Texture::Texture(Texture&& o) noexcept : tex(o.tex), w(o.w), h(o.h), owns(o.owns) {
    o.tex = nullptr; o.w = 0; o.h = 0; o.owns = false;
}
Texture& Texture::operator=(Texture&& o) noexcept {
    if (this != &o) {
        if (tex && owns) SDL_DestroyTexture(tex);
        tex = o.tex; w = o.w; h = o.h; owns = o.owns;
        o.tex = nullptr; o.w = 0; o.h = 0; o.owns = false;
    }
    return *this;
}

bool Renderer::init(SDL_Window* win, int w, int h) {
    win_ = win;
    lw_ = w; lh_ = h;
    ren_ = SDL_CreateRenderer(win, nullptr);
    if (!ren_) {
        std::println(stderr, "SDL_CreateRenderer: {}", SDL_GetError());
        return false;
    }
    SDL_GetRenderOutputSize(ren_, &pw_, &ph_);
    SDL_SetRenderLogicalPresentation(ren_, lw_, lh_, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
    return true;
}

void Renderer::shutdown() {
    for (auto& kv : cache_) if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
    cache_.clear();
    if (ren_) { SDL_DestroyRenderer(ren_); ren_ = nullptr; }
    if (win_) { SDL_DestroyWindow(win_); win_ = nullptr; }
}

void Renderer::beginFrame(Color c) {
    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, c.a);
    SDL_RenderClear(ren_);
}

void Renderer::endFrame() { SDL_RenderPresent(ren_); }

void Renderer::drawTexture(const Texture& t, float x, float y, float w, float h, Color tint) {
    if (!t.valid()) return;
    SDL_FRect src{0, 0, (float)t.w, (float)t.h};
    SDL_FRect dst{x, y, w, h};
    SDL_SetTextureColorMod(t.tex, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(t.tex, tint.a);
    SDL_RenderTexture(ren_, t.tex, &src, &dst);
}

void Renderer::drawWorldTexture(const Texture& texture, Point origin, Point size,
                                Point pivot, float rotation, SDL_FColor color, SDL_FRect uv) {
    const float angle = rotation * std::numbers::pi_v<float> / 180.f;
    const float cosine = std::cos(angle), sine = std::sin(angle);
    const float scale = static_cast<float>(lh_) / 1080.f;
    auto screen = [&](float x, float y) {
        x = (x - pivot.x) * size.x;
        y = (y - pivot.y) * size.y;
        return SDL_FPoint{(origin.x + x * cosine - y * sine + 960.f) * scale,
                          (540.f - origin.y - x * sine - y * cosine) * scale};
    };
    const std::array<SDL_Vertex, 4> vertices{{
        {screen(0, 1), color, {uv.x, uv.y}},
        {screen(1, 1), color, {uv.x + uv.w, uv.y}},
        {screen(1, 0), color, {uv.x + uv.w, uv.y + uv.h}},
        {screen(0, 0), color, {uv.x, uv.y + uv.h}}
    }};
    constexpr std::array indices{0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(ren_, texture.tex, vertices.data(), vertices.size(), indices.data(), indices.size());
}

void Renderer::drawSub(const Texture& t, float sx, float sy, float sw, float sh,
                       float dx, float dy, float dw, float dh, Color tint) {
    if (!t.valid()) return;
    SDL_FRect src{sx, sy, sw, sh};
    SDL_FRect dst{dx, dy, dw, dh};
    SDL_SetTextureColorMod(t.tex, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(t.tex, tint.a);
    SDL_RenderTexture(ren_, t.tex, &src, &dst);
}

void Renderer::fillRect(float x, float y, float w, float h, Color c) {
    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, c.a);
    SDL_FRect r{x, y, w, h};
    SDL_RenderFillRect(ren_, &r);
}

void Renderer::fillVGradient(float x, float y, float w, float h, Color top, Color bottom) {
    constexpr int strips = 32;
    const float sh = h / strips;
    for (int i = 0; i < strips; ++i) {
        const float t = (float)i / (strips - 1);
        Color c{(uint8_t)(top.r + (bottom.r - top.r) * t),
                (uint8_t)(top.g + (bottom.g - top.g) * t),
                (uint8_t)(top.b + (bottom.b - top.b) * t),
                (uint8_t)(top.a + (bottom.a - top.a) * t)};
        fillRect(x, y + i * sh, w, sh + 1, c);
    }
}

bool Renderer::saveScreenshot(const std::string& path) {
    int w = 0, h = 0;
    if (!SDL_GetRenderOutputSize(ren_, &w, &h) || w <= 0 || h <= 0) return false;

    // The renderer's backbuffer is the real pixel grid, which may differ from the
    // logical 1280x720 when the window has been resized or letterboxed.
    SDL_SetRenderLogicalPresentation(ren_,0,0,SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_Surface* surf = SDL_RenderReadPixels(ren_, nullptr);
    SDL_SetRenderLogicalPresentation(ren_,lw_,lh_,SDL_LOGICAL_PRESENTATION_LETTERBOX);
    if (!surf) {
        std::println(stderr, "SDL_RenderReadPixels: {}", SDL_GetError());
        return false;
    }

    SDL_Surface* rgba = SDL_ConvertSurface(surf, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(surf);
    if (!rgba) return false;

    // stb writes top-down; SDL surfaces are top-down too, so the pitch is enough.
    int ok = stbi_write_png(path.c_str(), rgba->w, rgba->h, 4,
                            rgba->pixels, rgba->pitch);
    SDL_DestroySurface(rgba);
    if (!ok) std::println(stderr, "stbi_write_png failed: {}", path);
    return ok != 0;
}

Texture Renderer::loadImage(const fs::path& file) {
    // Key on the native path so a UTF-8 string and a wide path to the same file
    // share one cache entry.
    const std::string key = pathToUtf8(file);
    auto it = cache_.find(key);
    if (it != cache_.end()) {
        // Non-owning alias into the cache; the renderer destroys it at shutdown.
        Texture out;
        out.tex = it->second.tex;
        out.w = it->second.w;
        out.h = it->second.h;
        out.owns = false;
        return out;
    }

    // stb_image only takes a narrow path and opens it with the ANSI CRT, which
    // cannot reach names like "Anökumene". Read the bytes ourselves through
    // std::ifstream, whose path overload is wide on Windows, and hand stb a
    // memory buffer instead.
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        std::println(stderr, "loadImage: cannot open {}", pathToUtf8(file));
        return {};
    }
    std::string bytes{std::istreambuf_iterator<char>(in),
                      std::istreambuf_iterator<char>()};
    if (bytes.empty()) {
        std::println(stderr, "loadImage: empty file {}", pathToUtf8(file));
        return {};
    }

    int w = 0, h = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory(
        reinterpret_cast<const stbi_uc*>(bytes.data()), (int)bytes.size(),
        &w, &h, &channels, 4);
    if (!pixels) {
        std::println(stderr, "loadImage: {}: {}", pathToUtf8(file),
                     stbi_failure_reason());
        return {};
    }
    SDL_Texture* t = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGBA32,
                                       SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) {
        stbi_image_free(pixels);
        return {};
    }
    SDL_UpdateTexture(t, nullptr, pixels, w * 4);
    stbi_image_free(pixels);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);

    cache_[key] = {t, w, h};

    Texture out;
    out.tex = t;
    out.w = w;
    out.h = h;
    out.owns = false;   // the cache owns it
    return out;
}

}  // namespace dnx

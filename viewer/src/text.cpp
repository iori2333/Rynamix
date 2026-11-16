#include "dnx/text.h"

#include "dnx/pathutil.h"

#include <filesystem>
#include <print>

namespace dnx {

namespace fs = std::filesystem;

bool ttfInit() {
    if (!TTF_Init()) {
        std::println(stderr, "TTF_Init: {}", SDL_GetError());
        return false;
    }
    return true;
}

void ttfQuit() { TTF_Quit(); }

Font::~Font() { shutdown(); }

void Font::shutdown() {
    clearCache();
    if (font_) TTF_CloseFont(font_);
    if (fallback_ && fallback_ != font_) TTF_CloseFont(fallback_);
    font_ = nullptr;
    fallback_ = nullptr;
}

void Font::clearCache() {
    for (auto& kv : cache_) if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
    cache_.clear();
}

bool Font::loadFile(const std::string& ttfPath, float ptSize) {
    if (font_) {
        TTF_CloseFont(font_);
        font_ = nullptr;
    }
    font_ = TTF_OpenFont(ttfPath.c_str(), ptSize);
    if (!font_) {
        std::println(stderr, "TTF_OpenFont({}): {}", ttfPath, SDL_GetError());
        return false;
    }
    lineHeight_ = (float)TTF_GetFontHeight(font_);
    ascent_ = (float)TTF_GetFontAscent(font_);
    clearCache();
    return true;
}

bool Font::loadSystemFont(float ptSize) {
    static const char* candidates[] = {
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/calibri.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
    };
    for (auto* p : candidates) {
        if (loadFile(p, ptSize)) {
            usingGame_ = false;
            return true;
        }
    }
    return false;
}

bool Font::loadGameFonts(float ptSize, const std::string& fontDir) {
    const fs::path dir(fontDir);
    const fs::path primary = dir / "DynamixFeatureStandard_Dynamic.ttf";
    const fs::path cjk = dir / "NotoSansCJKtc-Medium.ttf";

    std::error_code ec;
    if (!fs::is_regular_file(primary, ec)) {
        std::println(stderr, "game font missing ({}); using a system font",
                     pathToUtf8(primary));
        return loadSystemFont(ptSize);
    }

    if (!loadFile(pathToUtf8(primary), ptSize)) return loadSystemFont(ptSize);

    if (fallback_ && fallback_ != font_) {
        TTF_CloseFont(fallback_);
        fallback_ = nullptr;
    }
    if (fs::is_regular_file(cjk, ec)) {
        // The fallback face is sized independently; SDL3_ttf scales it to match.
        fallback_ = TTF_OpenFont(pathToUtf8(cjk).c_str(), ptSize);
        if (fallback_) {
            // Consult the primary font's cmap first and fall through to Noto for
            // codepoints it lacks (CJK titles, full-width punctuation).
            TTF_AddFallbackFont(font_, fallback_);
        } else {
            std::println(stderr, "TTF_OpenFont({}): {}", pathToUtf8(cjk), SDL_GetError());
        }
    }

    usingGame_ = true;
    return true;
}

float Font::measure(const std::string& text) const {
    if (!font_ || text.empty()) return 0;
    int w = 0, h = 0;
    if (!TTF_GetStringSize(font_, text.c_str(), text.size(), &w, &h)) return 0;
    return (float)w;
}

void Font::draw(Renderer& r, const std::string& text, float x, float y, Color c,
                float scale) const {
    if (!font_ || text.empty()) return;

    // Colour is baked into the rendered surface, so the key must include it.
    uint32_t rgba = ((uint32_t)c.r << 24) | ((uint32_t)c.g << 16) |
                    ((uint32_t)c.b << 8) | (uint32_t)c.a;
    std::string key = text;
    key.append(1, '\x01');
    key.append(reinterpret_cast<const char*>(&rgba), sizeof rgba);

    Entry* e = nullptr;
    auto it = cache_.find(key);
    if (it != cache_.end()) {
        e = &it->second;
    } else if (cache_.size() < 4096) {
        SDL_Surface* surf = TTF_RenderText_Blended(font_, text.c_str(), text.size(),
                                                   SDL_Color{c.r, c.g, c.b, c.a});
        if (!surf) return;
        SDL_Texture* tex = SDL_CreateTextureFromSurface(r.handle(), surf);
        Entry ne;
        ne.tex = tex;
        ne.w = surf->w;
        ne.h = surf->h;
        ne.rgba = rgba;
        SDL_DestroySurface(surf);
        if (!tex) return;
        e = &(cache_[key] = ne);
    } else {
        return;   // cache saturated; drop rather than thrash
    }
    if (!e || !e->tex) return;

    Texture view;
    view.tex = e->tex;
    view.w = e->w;
    view.h = e->h;
    view.owns = false;
    r.drawTexture(view, x, y, (float)e->w * scale, (float)e->h * scale);
}

void Font::drawCentered(Renderer& r, const std::string& text, float cx, float y,
                        Color c, float scale) const {
    float w = measure(text) * scale;
    draw(r, text, cx - w * 0.5f, y, c, scale);
}

}  // namespace dnx

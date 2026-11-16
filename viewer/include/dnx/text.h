// Text rendering on SDL3_ttf.
//
// Uses the game's own fonts, extracted from the APK datapack:
//   viewer/assets/fonts/DynamixFeatureStandard_Dynamic.ttf  (ASCII face)
//   viewer/assets/fonts/NotoSansCJKtc-Medium.ttf            (CJK fallback)
//
// TTF_SetFontFallback is what makes the chain work: SDL3_ttf asks the primary
// face for a codepoint and falls through to Noto when the game font has no
// glyph for it (CJK titles, punctuation). If either file is missing we fall
// back to a system font so the viewer still runs.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include <SDL3_ttf/SDL_ttf.h>

#include "dnx/render.h"

namespace dnx {

class Font {
public:
    Font() = default;
    ~Font();
    void shutdown();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    // Loads the game font with Noto as fallback; `ptSize` is the pixel size.
    // Falls back to a system font when the game fonts are unavailable.
    bool loadGameFonts(float ptSize, const std::string& fontDir = "viewer/assets/fonts");

    bool  valid() const { return font_ != nullptr; }
    bool  usingGameFont() const { return usingGame_; }
    float height() const { return lineHeight_; }
    float ascent() const { return ascent_; }

    float measure(const std::string& text) const;

    void draw(Renderer& r, const std::string& text, float x, float y,
              Color c = Color::white(), float scale = 1.0f) const;
    void drawCentered(Renderer& r, const std::string& text, float cx, float y,
                      Color c = Color::white(), float scale = 1.0f) const;

private:
    bool loadFile(const std::string& ttfPath, float ptSize);
    bool loadSystemFont(float ptSize);

    struct Entry {
        SDL_Texture* tex = nullptr;
        int w = 0, h = 0;
        uint32_t rgba = 0;
    };
    mutable std::unordered_map<std::string, Entry> cache_;

    void clearCache();

    TTF_Font* font_ = nullptr;
    TTF_Font* fallback_ = nullptr;   // Noto, owned
    float lineHeight_ = 0;
    float ascent_ = 0;
    bool  usingGame_ = false;
};

bool ttfInit();
void ttfQuit();

}  // namespace dnx

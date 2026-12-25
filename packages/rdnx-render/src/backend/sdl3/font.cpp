#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include <SDL3_ttf/SDL_textengine.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "backend.h"

namespace dnx::render {
namespace detail {
struct TypoMetrics {
  float ascentRatio = 0;
  float descentRatio = 0;
  float lineGapRatio = 0;
  float capRatio = 0;
  bool valid = false;
};

// FreeType/SDL_ttf populate font ascent and height from the SFNT hhea table,
// whose values vary wildly across fonts (e.g. OTF CJK fonts often bake win
// headroom into hhea while TTF conversions put leading in hhea.lineGap).
// Normalize vertical metrics against the OS/2 typographic em-box when present
// so single-line height and baseline stay consistent across font formats.
TypoMetrics parseTypoMetrics(std::span<const std::uint8_t> data) {
  const auto u16 = [&](std::size_t at) -> std::uint16_t {
    return static_cast<std::uint16_t>((std::uint16_t(data[at]) << 8) |
                                      data[at + 1]);
  };
  const auto i16 = [&](std::size_t at) -> std::int16_t {
    return static_cast<std::int16_t>(u16(at));
  };
  const auto u32 = [&](std::size_t at) -> std::uint32_t {
    return (std::uint32_t(data[at]) << 24) |
           (std::uint32_t(data[at + 1]) << 16) |
           (std::uint32_t(data[at + 2]) << 8) | data[at + 3];
  };
  const auto tagIs = [&](std::size_t at, const char (&tag)[5]) {
    return data[at] == static_cast<std::uint8_t>(tag[0]) &&
           data[at + 1] == static_cast<std::uint8_t>(tag[1]) &&
           data[at + 2] == static_cast<std::uint8_t>(tag[2]) &&
           data[at + 3] == static_cast<std::uint8_t>(tag[3]);
  };

  if (data.size() < 12) {
    return {};
  }

  std::size_t sfntOffset = 0;
  if (tagIs(0, "ttcf")) {
    if (data.size() < 16 || u32(8) == 0) {
      return {};
    }
    sfntOffset = u32(12);
    if (sfntOffset > data.size() || data.size() - sfntOffset < 12) {
      return {};
    }
  }

  const std::uint16_t numTables = u16(sfntOffset + 4);
  if (numTables == 0 ||
      sfntOffset + 12 + std::size_t(numTables) * 16 > data.size()) {
    return {};
  }

  std::optional<std::size_t> headOffset, os2Offset;
  std::size_t os2Length = 0;
  for (std::uint16_t i = 0; i < numTables; ++i) {
    const std::size_t rec = sfntOffset + 12 + std::size_t(i) * 16;
    const std::size_t offset = u32(rec + 8);
    const std::size_t length = u32(rec + 12);
    if (offset > data.size() || length > data.size() - offset) {
      continue;
    }
    if (tagIs(rec, "head") && length >= 20) {
      headOffset = offset;
    } else if (tagIs(rec, "OS/2") && length >= 74) {
      os2Offset = offset;
      os2Length = length;
    }
  }

  if (!headOffset || !os2Offset) {
    return {};
  }

  const std::uint16_t upem = u16(*headOffset + 18);
  const std::int16_t asc = i16(*os2Offset + 68);
  const std::int16_t desc = i16(*os2Offset + 70);
  const std::int16_t gap = i16(*os2Offset + 72);
  if (upem == 0 || asc <= 0 || asc <= desc) {
    return {};
  }

  float capRatio = 0;
  if (u16(*os2Offset) >= 2 && os2Length >= 90) {
    const std::int16_t cap = i16(*os2Offset + 88);
    if (cap > 0 && cap <= asc - desc) {
      capRatio = float(cap) / float(upem);
    }
  }

  const float inv = 1.f / float(upem);
  return {
      .ascentRatio = float(asc) * inv,
      .descentRatio = float(-desc) * inv,
      .lineGapRatio = std::max(0.f, float(gap) * inv),
      .capRatio = capRatio,
      .valid = true,
  };
}

struct StringHash {
  using is_transparent = void;
  std::size_t operator()(std::string_view text) const noexcept {
    return std::hash<std::string_view>{}(text);
  }
};

struct StringEqual {
  using is_transparent = void;
  bool operator()(std::string_view left,
                  std::string_view right) const noexcept {
    return left == right;
  }
};

// SDL_ttf reference-counts initialization. Fonts and devices can outlive each
// other.
struct TtfRuntime {
  TtfRuntime() {
    if (!TTF_Init()) {
      throw std::runtime_error(SDL_GetError());
    }
  }

  ~TtfRuntime() { TTF_Quit(); }
};

struct FontFace {
  TtfRuntime runtime;
  std::shared_ptr<const std::vector<std::uint8_t>> data;
  std::shared_ptr<FontFace> fallback;
  using Face = std::unique_ptr<TTF_Font, decltype(&TTF_CloseFont)>;
  Face font{nullptr, TTF_CloseFont};
  TypoMetrics typo;
  float logicalSize = 0;
  float rawHeight = 0;
  float baseline = 0, lineHeight = 0, lineAdvance = 0;
  float ascentOffset = 0;

  float normalizedLineHeight(float pixelSize) const {
    return std::max(
        1.f, std::round((typo.ascentRatio + typo.descentRatio) * pixelSize));
  }

  float normalizedBaseline(float pixelSize) const {
    if (typo.capRatio > 0) {
      return std::round(
          (normalizedLineHeight(pixelSize) + typo.capRatio * pixelSize) / 2.f);
    }
    return std::round(typo.ascentRatio * pixelSize);
  }

  void initMetrics(float size) {
    logicalSize = size;
    auto *f = font.get();
    const float rawAscent = float(TTF_GetFontAscent(f));
    rawHeight = float(TTF_GetFontHeight(f));
    const float rawLineSkip = float(TTF_GetFontLineSkip(f));
    if (typo.valid) {
      lineHeight = normalizedLineHeight(size);
      baseline = normalizedBaseline(size);
      const float gap = std::round(typo.lineGapRatio * size);
      lineAdvance = std::max({lineHeight, lineHeight + gap, rawLineSkip});
      ascentOffset = rawAscent - baseline;
    } else {
      baseline = rawAscent;
      lineHeight = rawHeight;
      lineAdvance = std::max(rawHeight, rawLineSkip);
      ascentOffset = 0;
    }
  }

  float ascentOffsetFor(TTF_Font *active, float scale) const {
    if (!typo.valid) {
      return 0;
    }
    if (scale == 1) {
      return ascentOffset;
    }
    return float(TTF_GetFontAscent(active)) -
           normalizedBaseline(logicalSize * scale);
  }

  TextMetrics metrics(int w, int h) const {
    const float normalizedH =
        h > 0 ? std::max(1.f, float(h) + (lineHeight - rawHeight)) : 0.f;
    return {float(w), normalizedH, baseline, lineHeight, lineAdvance};
  }

  struct Measured {
    int width = 0, height = 0;
    std::uint64_t stamp = 0;
  };

  struct InkEntry {
    Rect bounds{};
    std::uint64_t stamp = 0;
  };

  static constexpr std::size_t measuredLimit = 512;

  // Keep logical metrics stable. Only the drawing face follows the target
  // density, with one reusable copy per face even during continuous resizing.
  Face raster{nullptr, TTF_CloseFont};
  float rasterScale = 0;
  std::uint64_t rasterVersion = 0;
  mutable std::unordered_map<std::string, Measured, StringHash, StringEqual>
      measured;
  mutable std::uint64_t measuredClock = 0;
  mutable std::unordered_map<std::string, InkEntry, StringHash, StringEqual>
      inkCache;
  mutable std::uint64_t inkClock = 0;

  std::pair<TTF_Font *, std::uint64_t> atScale(float scale) {
    if (scale == 1) {
      return {font.get(), 0};
    }
    if (raster && rasterScale == scale) {
      return {raster.get(), rasterVersion};
    }
    auto *substitute = fallback ? fallback->atScale(scale).first : nullptr;
    if (!raster) {
      Face copy{TTF_CopyFont(font.get()), TTF_CloseFont};
      if (!copy ||
          (substitute && !TTF_AddFallbackFont(copy.get(), substitute))) {
        throw std::runtime_error(SDL_GetError());
      }
      raster = std::move(copy);
    }
    const float pixels = TTF_GetFontSize(font.get()) * scale;
    if (TTF_GetFontSize(raster.get()) != pixels &&
        !TTF_SetFontSize(raster.get(), pixels)) {
      throw std::runtime_error(SDL_GetError());
    }
    rasterScale = scale;
    ++rasterVersion;
    return {raster.get(), rasterVersion};
  }
};

struct TextEngine {
  struct CachedText {
    std::weak_ptr<FontFace> face;
    std::unique_ptr<TTF_Text, decltype(&TTF_DestroyText)> text{nullptr,
                                                               TTF_DestroyText};
    std::uint64_t version = 0;
    int lineOffsetY = 0;
    bool hasLineOffset = false;
    bool hasColor = false;
    Color lastColor{};
    std::uint64_t stamp = 0;
  };

  static constexpr std::size_t cacheLimit = 256;
  TtfRuntime runtime;
  std::unique_ptr<TTF_TextEngine, decltype(&TTF_DestroyRendererTextEngine)>
      engine;
  std::unordered_map<
      const TTF_Font *,
      std::unordered_map<std::string, CachedText, StringHash, StringEqual>>
      cache;
  std::size_t entries = 0;
  std::uint64_t clock = 0;

  explicit TextEngine(SDL_Renderer *renderer)
      : engine(TTF_CreateRendererTextEngine(renderer),
               TTF_DestroyRendererTextEngine) {
    if (!engine) {
      throw std::runtime_error(SDL_GetError());
    }
  }

  CachedText &get(const std::shared_ptr<FontFace> &face, TTF_Font *font,
                  std::uint64_t version, std::string_view value) {
    auto fontIt = cache.find(font);

    if (fontIt != cache.end()) {
      auto textIt = fontIt->second.find(value);

      if (textIt != fontIt->second.end()) {
        if (!textIt->second.face.expired() &&
            textIt->second.version == version) {
          textIt->second.stamp = ++clock;
          return textIt->second;
        }

        fontIt->second.erase(textIt);
        --entries;

        if (fontIt->second.empty()) {
          cache.erase(fontIt);
        }
      }
    }

    if (entries >= cacheLimit) {
      evict();
    }

    std::unique_ptr<TTF_Text, decltype(&TTF_DestroyText)> created(
        TTF_CreateText(engine.get(), font, value.data(), value.size()),
        TTF_DestroyText);

    if (!created) {
      throw std::runtime_error(SDL_GetError());
    }

    auto &entry = cache[font][std::string(value)];
    entry.face = face;
    entry.text = std::move(created);
    entry.version = version;
    entry.lineOffsetY = 0;
    entry.hasLineOffset = false;
    entry.hasColor = false;
    entry.stamp = ++clock;
    ++entries;
    return entry;
  }

  void evict() {
    const TTF_Font *oldFont = nullptr;
    std::string oldText;
    std::uint64_t oldest = ~std::uint64_t{0};

    for (const auto &[font, bucket] : cache) {
      for (const auto &[text, entry] : bucket) {
        if (entry.stamp < oldest) {
          oldest = entry.stamp;
          oldFont = font;
          oldText = text;
        }
      }
    }

    if (!oldFont) {
      return;
    }

    auto fontIt = cache.find(oldFont);
    fontIt->second.erase(oldText);
    --entries;

    if (fontIt->second.empty()) {
      cache.erase(fontIt);
    }
  }
};
} // namespace detail

namespace {
// SDL_ttf pads a run at the top when a glyph extends above the ascent.
// The first cluster's line box records that padding even for blank glyphs.
// Keep both ink and drawing relative to the same unpadded line origin.
int lineOffset(TTF_Text *text) {
  TTF_SubString first{};
  if (!TTF_GetTextSubString(text, 0, &first)) {
    throw std::runtime_error(SDL_GetError());
  }
  return first.rect.y;
}
} // namespace

Rect FontView::inkBounds(std::string_view value) const {
  if (value.empty()) {
    return {};
  }

  const auto face = face_.lock();

  if (!face) {
    throw std::invalid_argument("Expired font");
  }

  if (const auto cached = face->inkCache.find(value);
      cached != face->inkCache.end()) {
    cached->second.stamp = ++face->inkClock;
    return cached->second.bounds;
  }

  // Ask SDL_ttf for its positioned glyph rectangles, including fallback faces.
  // A layout-only text needs neither a renderer nor a glyph atlas.
  std::unique_ptr<TTF_Text, decltype(&TTF_DestroyText)> text(
      TTF_CreateText(nullptr, face->font.get(), value.data(), value.size()),
      TTF_DestroyText);

  if (!text) {
    throw std::runtime_error(SDL_GetError());
  }

  const int offsetY = lineOffset(text.get());
  SDL_Rect bounds{};
  const auto &layout = *text->internal;

  for (int i = 0; i < layout.num_ops; ++i) {
    const auto &op = layout.ops[i];
    if (op.cmd != TTF_DRAW_COMMAND_COPY) {
      continue;
    }
    // SDL_ttf can emit a transparent 1x1 placeholder for a space.
    const auto offset = static_cast<std::size_t>(op.copy.text_offset);
    if (offset < value.size() &&
        SDL_isspace(static_cast<unsigned char>(value[offset]))) {
      continue;
    }
    SDL_GetRectUnion(&bounds, &op.copy.dst, &bounds);
  }

  const Rect result = bounds.h == 0
                          ? Rect{}
                          : Rect{float(bounds.x),
                                 float(bounds.y - offsetY) - face->ascentOffset,
                                 float(bounds.w), float(bounds.h)};

  if (face->inkCache.size() >= detail::FontFace::measuredLimit) {
    auto oldest = face->inkCache.begin();
    for (auto it = std::next(oldest); it != face->inkCache.end(); ++it) {
      if (it->second.stamp < oldest->second.stamp) {
        oldest = it;
      }
    }
    face->inkCache.erase(oldest);
  }
  face->inkCache.emplace(std::string(value),
                         detail::FontFace::InkEntry{result, ++face->inkClock});
  return result;
}

Font FontView::resized(float size) const {
  const auto face = face_.lock();
  if (!face) {
    throw std::invalid_argument("Expired font");
  }
  if (!std::isfinite(size) || size <= 0) {
    throw std::invalid_argument("Invalid font size");
  }
  Font fallback;
  if (face->fallback) {
    FontView view;
    view.face_ = face->fallback;
    fallback = view.resized(size);
  }
  Font result;
  result.face_ = std::make_shared<detail::FontFace>();
  auto &copied = *result.face_;
  copied.data = face->data;
  copied.typo = face->typo;
  copied.font.reset(TTF_CopyFont(face->font.get()));
  if (!copied.font || !TTF_SetFontSize(copied.font.get(), size)) {
    throw std::runtime_error(SDL_GetError());
  }
  copied.fallback = fallback.face_;
  if (copied.fallback &&
      !TTF_AddFallbackFont(copied.font.get(), copied.fallback->font.get())) {
    throw std::runtime_error(SDL_GetError());
  }
  copied.initMetrics(size);
  return result;
}

Font Font::load(std::shared_ptr<const std::vector<std::uint8_t>> data,
                float size, FontView fallback) {
  if (!data || data->empty() || !std::isfinite(size) || size <= 0) {
    throw std::invalid_argument("Invalid font data or size");
  }

  Font result;
  result.face_ = std::make_shared<detail::FontFace>();
  auto &face = *result.face_;
  face.data = std::move(data);
  face.typo = detail::parseTypoMetrics(*face.data);
  auto *stream = SDL_IOFromConstMem(face.data->data(), face.data->size());

  if (!stream) {
    throw std::runtime_error(SDL_GetError());
  }

  face.font.reset(TTF_OpenFontIO(stream, true, size));

  if (!face.font) {
    throw std::invalid_argument(SDL_GetError());
  }

  face.fallback = fallback.face_.lock();

  if (face.fallback &&
      !TTF_AddFallbackFont(face.font.get(), face.fallback->font.get())) {
    throw std::runtime_error(SDL_GetError());
  }

  face.initMetrics(size);
  return result;
}

namespace {
// Draw native glyphs 1:1 inside the existing logical presentation. SDL
// rescales the current clip when the renderer scale changes, so carry the
// same clip into pixel coordinates for the duration of the draw.
bool drawPixels(SDL_Renderer *renderer, TTF_Text *text, int offsetY,
                float ascentOffset, Point origin, float sx, float sy) {
  const float y = std::round(origin.y * sy) - offsetY - ascentOffset;
  SDL_FRect clip{};
  const bool clipped = SDL_RenderClipEnabled(renderer);
  if (clipped && !SDL_GetRenderClipRectFloat(renderer, &clip)) {
    return false;
  }
  float oldX, oldY;
  if (!SDL_GetRenderScale(renderer, &oldX, &oldY)) {
    return false;
  }
  const SDL_FRect pixels{clip.x * sx, clip.y * sy, clip.w * sx, clip.h * sy};
  const bool drawn =
      SDL_SetRenderScale(renderer, oldX / sx, oldY / sy) &&
      (!clipped || SDL_SetRenderClipRectFloat(renderer, &pixels)) &&
      TTF_DrawRendererText(text, std::round(origin.x * sx), y);
  const bool restored = SDL_SetRenderScale(renderer, oldX, oldY);
  const bool restoredClip =
      !clipped || SDL_SetRenderClipRectFloat(renderer, &clip);
  return drawn && restored && restoredClip;
}
} // namespace

Canvas::Canvas(detail::Backend &backend) : backend_(backend) {}
Canvas::~Canvas() = default;

TextMetrics Canvas::measure(const TextRun &run) const {
  auto face = run.font.face_.lock();
  if (!face) {
    throw std::invalid_argument("Expired font");
  }
  int w = 0, h = 0;
  const auto cached = face->measured.find(run.text);

  if (cached != face->measured.end()) {
    cached->second.stamp = ++face->measuredClock;
    w = cached->second.width;
    h = cached->second.height;
  } else {
    if (!run.text.empty() &&
        !TTF_GetStringSize(face->font.get(), run.text.data(), run.text.size(),
                           &w, &h)) {
      throw std::runtime_error(SDL_GetError());
    }

    if (face->measured.size() >= detail::FontFace::measuredLimit) {
      auto oldest = face->measured.begin();

      for (auto it = std::next(oldest); it != face->measured.end(); ++it) {
        if (it->second.stamp < oldest->second.stamp) {
          oldest = it;
        }
      }
      face->measured.erase(oldest);
    }

    face->measured.emplace(
        std::string(run.text),
        detail::FontFace::Measured{w, h, ++face->measuredClock});
  }
  return face->metrics(w, h);
}

void Canvas::prepareText(const TextRun &run) {
  const auto view = viewport();
  if (run.text.empty() || !view.valid()) {
    return;
  }
  const auto face = run.font.face_.lock();
  if (!face) {
    throw std::invalid_argument("Expired font");
  }
  if (!text_) {
    text_ = std::make_unique<detail::TextEngine>(backend_.renderer);
  }
  const auto [font, version] =
      face->atScale(view.bounds.h / view.logical.height);
  auto &cached = text_->get(face, font, version, run.text);
  if (!TTF_UpdateText(cached.text.get())) {
    throw std::runtime_error(SDL_GetError());
  }
}

TextMetrics Canvas::text(Point topLeft, const TextRun &run) {
  if (run.text.empty()) {
    return measure(run);
  }

  auto face = run.font.face_.lock();

  if (!face) {
    throw std::invalid_argument("Expired font");
  }

  if (!text_) {
    text_ = std::make_unique<detail::TextEngine>(backend_.renderer);
  }

  const auto view = viewport();

  if (!view.valid()) {
    return measure(run);
  }

  const float sx = view.bounds.w / view.logical.width,
              sy = view.bounds.h / view.logical.height;
  const auto [font, version] = face->atScale(sy);
  auto &cached = text_->get(face, font, version, run.text);
  auto *text = cached.text.get();
  const auto c = run.color;

  if (!cached.hasColor || cached.lastColor.r != c.r ||
      cached.lastColor.g != c.g || cached.lastColor.b != c.b ||
      cached.lastColor.a != c.a) {
    if (!TTF_SetTextColorFloat(text, c.r, c.g, c.b, c.a)) {
      throw std::runtime_error(SDL_GetError());
    }
    cached.lastColor = c;
    cached.hasColor = true;
  }

  if (!cached.hasLineOffset) {
    cached.lineOffsetY = lineOffset(text);
    cached.hasLineOffset = true;
  }

  const float ascentOffset = face->ascentOffsetFor(font, sy);

  if (sx != 1 || sy != 1) {
    if (!drawPixels(backend_.renderer, text, cached.lineOffsetY, ascentOffset,
                    topLeft, sx, sy)) {
      throw std::runtime_error(SDL_GetError());
    }
    return measure(run);
  }

  int w, h;
  const float y = topLeft.y - cached.lineOffsetY - ascentOffset;

  if (!TTF_GetTextSize(text, &w, &h) ||
      !TTF_DrawRendererText(text, topLeft.x, y)) {
    throw std::runtime_error(SDL_GetError());
  }

  return face->metrics(w, h);
}
} // namespace dnx::render

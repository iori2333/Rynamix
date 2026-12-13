#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <SDL3_ttf/SDL_textengine.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "backend.h"

namespace dnx::render {
namespace detail {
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
  float baseline = 0, lineHeight = 0, lineAdvance = 0;

  TextMetrics metrics(int w, int h) const {
    return {float(w), float(h), baseline, lineHeight, lineAdvance};
  }

  // Keep logical metrics stable. Only the drawing face follows the target
  // density, with one reusable copy per face even during continuous resizing.
  Face raster{nullptr, TTF_CloseFont};

  TTF_Font *atScale(float scale) {
    if (scale == 1) {
      return font.get();
    }
    auto *substitute = fallback ? fallback->atScale(scale) : nullptr;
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
    return raster.get();
  }
};

struct TextEngine {
  TtfRuntime runtime;
  std::unique_ptr<TTF_TextEngine, decltype(&TTF_DestroyRendererTextEngine)>
      engine;

  explicit TextEngine(SDL_Renderer *renderer)
      : engine(TTF_CreateRendererTextEngine(renderer),
               TTF_DestroyRendererTextEngine) {
    if (!engine) {
      throw std::runtime_error(SDL_GetError());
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

  if (bounds.h == 0) {
    return {};
  }

  return {float(bounds.x), float(bounds.y - offsetY), float(bounds.w),
          float(bounds.h)};
}

Font FontView::resized(float size) const {
  const auto face = face_.lock();
  if (!face) {
    throw std::invalid_argument("Expired font");
  }
  Font fallback;
  if (face->fallback) {
    FontView view;
    view.face_ = face->fallback;
    fallback = view.resized(size);
  }
  return Font::load(face->data, size, fallback.view());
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

  auto *font = face.font.get();
  face.baseline = float(TTF_GetFontAscent(font));
  face.lineHeight = float(TTF_GetFontHeight(font));
  face.lineAdvance =
      std::max(face.lineHeight, float(TTF_GetFontLineSkip(font)));
  return result;
}

namespace {
// Draw native glyphs 1:1 inside the existing logical presentation. SDL
// rescales the current clip when the renderer scale changes, so carry the
// same clip into pixel coordinates for the duration of the draw.
bool drawPixels(SDL_Renderer *renderer, TTF_Text *text, Point origin, float sx,
                float sy) {
  const float y = std::round(origin.y * sy) - lineOffset(text);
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
  if (!run.text.empty() && !TTF_GetStringSize(face->font.get(), run.text.data(),
                                              run.text.size(), &w, &h)) {
    throw std::runtime_error(SDL_GetError());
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
  auto *font = face->atScale(view.bounds.h / view.logical.height);
  std::unique_ptr<TTF_Text, decltype(&TTF_DestroyText)> text(
      TTF_CreateText(text_->engine.get(), font, run.text.data(),
                     run.text.size()),
      TTF_DestroyText);
  if (!text || !TTF_UpdateText(text.get())) {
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
  auto *font = face->atScale(sy);
  std::unique_ptr<TTF_Text, decltype(&TTF_DestroyText)> text(
      TTF_CreateText(text_->engine.get(), font, run.text.data(),
                     run.text.size()),
      TTF_DestroyText);
  const auto c = run.color;

  if (!text || !TTF_SetTextColorFloat(text.get(), c.r, c.g, c.b, c.a)) {
    throw std::runtime_error(SDL_GetError());
  }

  if (sx != 1 || sy != 1) {
    if (!drawPixels(backend_.renderer, text.get(), topLeft, sx, sy)) {
      throw std::runtime_error(SDL_GetError());
    }
    return measure(run);
  }

  int w, h;
  const float y = topLeft.y - lineOffset(text.get());

  if (!TTF_GetTextSize(text.get(), &w, &h) ||
      !TTF_DrawRendererText(text.get(), topLeft.x, y)) {
    throw std::runtime_error(SDL_GetError());
  }

  return face->metrics(w, h);
}
} // namespace dnx::render

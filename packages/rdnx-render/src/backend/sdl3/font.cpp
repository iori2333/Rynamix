#include "backend.h"
#include <SDL3_ttf/SDL_ttf.h>
#include <cmath>
#include <stdexcept>

namespace dnx::render {
namespace detail {
// SDL_ttf reference-counts initialization. Fonts and devices can outlive each
// other.
struct TtfRuntime {
  TtfRuntime() {
    if (!TTF_Init())
      throw std::runtime_error(SDL_GetError());
  }
  ~TtfRuntime() { TTF_Quit(); }
};

struct FontFace {
  TtfRuntime runtime;
  std::shared_ptr<const std::vector<std::uint8_t>> data;
  std::shared_ptr<FontFace> fallback;
  std::unique_ptr<TTF_Font, decltype(&TTF_CloseFont)> font{nullptr,
                                                           TTF_CloseFont};
};

struct TextEngine {
  TtfRuntime runtime;
  std::unique_ptr<TTF_TextEngine, decltype(&TTF_DestroyRendererTextEngine)>
      engine;
  explicit TextEngine(SDL_Renderer *renderer)
      : engine(TTF_CreateRendererTextEngine(renderer),
               TTF_DestroyRendererTextEngine) {
    if (!engine)
      throw std::runtime_error(SDL_GetError());
  }
};
} // namespace detail

Font Font::load(std::shared_ptr<const std::vector<std::uint8_t>> data,
                float size, FontView fallback) {
  if (!data || data->empty() || !std::isfinite(size) || size <= 0)
    throw std::invalid_argument("Invalid font data or size");
  Font result;
  result.face_ = std::make_shared<detail::FontFace>();
  auto &face = *result.face_;
  face.data = std::move(data);
  auto *stream = SDL_IOFromConstMem(face.data->data(), face.data->size());
  if (!stream)
    throw std::runtime_error(SDL_GetError());
  face.font.reset(TTF_OpenFontIO(stream, true, size));
  if (!face.font)
    throw std::invalid_argument(SDL_GetError());
  face.fallback = fallback.face_.lock();
  if (face.fallback &&
      !TTF_AddFallbackFont(face.font.get(), face.fallback->font.get()))
    throw std::runtime_error(SDL_GetError());
  return result;
}

Canvas::Canvas(detail::Backend &backend) : backend_(backend) {}
Canvas::~Canvas() = default;

TextMetrics Canvas::measure(const TextRun &run) const {
  auto face = run.font.face_.lock();
  if (!face)
    throw std::invalid_argument("Expired font");
  int w = 0, h = 0;
  if (!run.text.empty() && !TTF_GetStringSize(face->font.get(), run.text.data(),
                                              run.text.size(), &w, &h))
    throw std::runtime_error(SDL_GetError());
  return {float(w), float(h), float(TTF_GetFontAscent(face->font.get()))};
}

TextMetrics Canvas::text(Point topLeft, const TextRun &run) {
  if (run.text.empty())
    return measure(run);
  auto face = run.font.face_.lock();
  if (!face)
    throw std::invalid_argument("Expired font");
  if (!text_)
    text_ = std::make_unique<detail::TextEngine>(backend_.renderer);
  std::unique_ptr<TTF_Text, decltype(&TTF_DestroyText)> text(
      TTF_CreateText(text_->engine.get(), face->font.get(), run.text.data(),
                     run.text.size()),
      TTF_DestroyText);
  const auto c = run.color;
  int w, h;
  if (!text || !TTF_SetTextColorFloat(text.get(), c.r, c.g, c.b, c.a) ||
      !TTF_GetTextSize(text.get(), &w, &h) ||
      !TTF_DrawRendererText(text.get(), topLeft.x, topLeft.y))
    throw std::runtime_error(SDL_GetError());
  return {float(w), float(h), float(TTF_GetFontAscent(face->font.get()))};
}
} // namespace dnx::render

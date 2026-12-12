#include "dnx/hud_strips.h"
#include "dnx/gameplay_theme.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace dnx {
namespace {
Texture compose(Renderer &renderer, render::Image glow,
                const render::Image &core) {
  glow.overlay(core);
  return renderer.device().upload(glow);
}
} // namespace

JudgmentLine loadJudgmentLine(Renderer &renderer, const GameplayTheme &theme,
                              bool vertical, float length) {
  using Paths = std::array<std::string_view, 6>;
  constexpr Paths piano{"core.left", "core.body", "core.right",
                        "glow.left", "glow.body", "glow.right"};
  constexpr Paths side{"core.bottom", "core.body", "core.top",
                       "glow.bottom", "glow.body", "glow.top"};
  const int width = std::max(1, static_cast<int>(std::round(length)));
  return theme.buildGroup(
      vertical ? "layout.side" : "layout.piano", vertical ? side : piano,
      [&](const auto &images) {
        const auto &[start, body, end, glowStart, glowBody, glowEnd] = images;
        const int height = std::max(body.height(), glowBody.height());
        const auto layer = [&](const render::Image &first,
                               const render::Image &middle,
                               const render::Image &last) {
          auto surface = render::Image::blank({width, height});
          const int y = (height - middle.height()) / 2;
          const int left = std::min(first.width(), width / 2);
          const int right = std::min(last.width(), width / 2);
          surface.blit(first, 0, y, left);
          surface.blit(middle, left, y, width - left - right);
          surface.blit(last, width - right, y, right);
          return surface;
        };
        return JudgmentLine{compose(renderer,
                                    layer(glowStart, glowBody, glowEnd),
                                    layer(start, body, end)),
                            body.height() * .5f};
      });
}

ProgressStrip loadProgressStrip(Renderer &renderer,
                                const GameplayTheme &theme) {
  return theme.buildGroup<4>(
      "layout.progress", {"core.body", "core.head", "glow.body", "glow.head"},
      [&](const auto &images) {
        const auto &[body, head, glowBody, glowHead] = images;
        const int height = std::max(body.height(), glowBody.height());
        const int bodyWidth = std::max(body.width(), glowBody.width());
        const int headWidth = std::max(head.width(), glowHead.width());
        const auto stretch = [&](const render::Image &strip) {
          auto surface = render::Image::blank({bodyWidth, height});
          surface.blit(strip, 0, 0, bodyWidth);
          return surface;
        };
        const auto tip = [&](const render::Image &strip,
                             const render::Image &cap) {
          auto surface = render::Image::blank({headWidth, height});
          // Keep the two heads centered. The shorter head starts later,
          // so carry its body's last column up to that join.
          const int left = (headWidth - cap.width()) / 2;
          surface.blit(strip, 0, 0, left, strip.width() - 1, 1);
          surface.blit(cap, left, 0, cap.width());
          return surface;
        };
        return ProgressStrip{
            compose(renderer, stretch(glowBody), stretch(body)),
            compose(renderer, tip(glowBody, glowHead), tip(body, head))};
      });
}
} // namespace dnx

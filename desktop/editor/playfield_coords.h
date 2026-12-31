#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

#include <dnx/editor/document.h>
#include <dnx/game/canvas.h>
#include <dnx/game/geometry.h>

namespace dnx::editor {

struct RectF {
  float x0 = 0.f;
  float y0 = 0.f;
  float x1 = 0.f;
  float y1 = 0.f;

  float width() const { return x1 - x0; }
  float height() const { return y1 - y0; }
  bool valid() const { return x1 > x0 && y1 > y0; }

  bool contains(float x, float y, float pad = 0.f) const {
    return x >= x0 - pad && x <= x1 + pad && y >= y0 - pad && y <= y1 + pad;
  }

  bool intersects(const RectF &o) const {
    return x1 >= o.x0 && x0 <= o.x1 && y1 >= o.y0 && y0 <= o.y1;
  }
};

struct LaneCoord {
  float bar = 0.f;
  float pos = 0.f;
};

enum class NoteHitZone {
  Move,
  ResizePosStart, // Decreasing `position` edge (Left on Center, Bottom on Side)
  ResizePosEnd,   // Increasing `position + width` edge (Right on Center, Top on
                  // Side)
  ResizeHoldTail, // Sub tail time edge
};

struct PlayfieldViewport {
  RectF screen{}; // Letterboxed 16:9 rect in window/ImGui screen pixels.

  static PlayfieldViewport fit16x9(float originX, float originY, float availW,
                                   float availH) {
    PlayfieldViewport vp;
    if (availW <= 1.f || availH <= 1.f) {
      return vp;
    }
    float w = availW;
    float h = w * (9.f / 16.f);
    if (h > availH) {
      h = availH;
      w = h * (16.f / 9.f);
    }
    const float x0 = originX + (availW - w) * 0.5f;
    const float y0 = originY + (availH - h) * 0.5f;
    vp.screen = {x0, y0, x0 + w, y0 + h};
    return vp;
  }

  float scaleX() const {
    return screen.width() / static_cast<float>(canvas::width);
  }
  float scaleY() const {
    return screen.height() / static_cast<float>(canvas::height);
  }

  Point toScreen(Point canvasPt) const {
    return {screen.x0 + canvasPt.x * scaleX(),
            screen.y0 + canvasPt.y * scaleY()};
  }

  RectF toScreen(const RectF &canvasRect) const {
    const auto p0 = toScreen(Point{canvasRect.x0, canvasRect.y0});
    const auto p1 = toScreen(Point{canvasRect.x1, canvasRect.y1});
    return {std::min(p0.x, p1.x), std::min(p0.y, p1.y), std::max(p0.x, p1.x),
            std::max(p0.y, p1.y)};
  }

  Point toCanvas(Point screenPt) const {
    const float sx = std::max(1e-6f, scaleX());
    const float sy = std::max(1e-6f, scaleY());
    return {(screenPt.x - screen.x0) / sx, (screenPt.y - screen.y0) / sy};
  }
};

namespace playfield_geo {

inline constexpr float pianoLeft =
    (static_cast<float>(canvas::width) - game::field::pianoWidth) * 0.5f;
inline constexpr float pianoRight = pianoLeft + game::field::pianoWidth;
inline constexpr float pianoUnit = game::field::pianoWidth / 5.f; // 300
inline constexpr float pianoTravel =
    game::field::pianoY + game::field::pianoOverscan; // 950

inline constexpr float rightJudgeX = game::field::sideX;                 // 1810
inline constexpr float leftJudgeX = canvas::mirrorX(game::field::sideX); // 110
inline constexpr float sideTravel = game::field::sideX - canvas::centerX; // 850
inline constexpr float sideBottomY = 900.f;
inline constexpr float sideUnit = 144.f;
inline constexpr float sideTopY = sideBottomY - 5.f * sideUnit; // 180

inline float timeToAxisCanvas(NoteSide side, double bar, double nowBar,
                              ScrollTiming timing) {
  const double dt = bar - nowBar;
  const double travel = dt * static_cast<double>(timing.rate);
  if (side == NoteSide::Center) {
    return static_cast<float>(game::field::pianoY - travel * pianoTravel);
  }
  if (side == NoteSide::Right) {
    return static_cast<float>(rightJudgeX - travel * sideTravel);
  }
  return static_cast<float>(leftJudgeX + travel * sideTravel);
}

inline double axisCanvasToBar(NoteSide side, float axisCanvas, double nowBar,
                              ScrollTiming timing) {
  const double rate = std::max(1e-6, static_cast<double>(timing.rate));
  if (side == NoteSide::Center) {
    return nowBar + static_cast<double>(game::field::pianoY - axisCanvas) /
                        (pianoTravel * rate);
  }
  if (side == NoteSide::Right) {
    return nowBar +
           static_cast<double>(rightJudgeX - axisCanvas) / (sideTravel * rate);
  }
  return nowBar +
         static_cast<double>(axisCanvas - leftJudgeX) / (sideTravel * rate);
}

inline Point laneToCanvas(NoteSide side, double bar, float pos, double nowBar,
                          ScrollTiming timing) {
  if (side == NoteSide::Center) {
    return {pianoLeft + pos * pianoUnit,
            timeToAxisCanvas(side, bar, nowBar, timing)};
  }
  return {timeToAxisCanvas(side, bar, nowBar, timing),
          sideBottomY - pos * sideUnit};
}

inline LaneCoord canvasToLane(NoteSide side, Point canvasPt, double nowBar,
                              ScrollTiming timing) {
  if (side == NoteSide::Center) {
    return {
        static_cast<float>(axisCanvasToBar(side, canvasPt.y, nowBar, timing)),
        (canvasPt.x - pianoLeft) / pianoUnit};
  }
  return {static_cast<float>(axisCanvasToBar(side, canvasPt.x, nowBar, timing)),
          (sideBottomY - canvasPt.y) / sideUnit};
}

inline RectF noteCapCanvasRect(NoteSide side, float time, float pos,
                               float width, double nowBar, ScrollTiming timing,
                               float halfThickCanvas = 22.f) {
  if (side == NoteSide::Center) {
    const float y = timeToAxisCanvas(side, time, nowBar, timing);
    const float x0 = pianoLeft + pos * pianoUnit;
    const float x1 = pianoLeft + (pos + width) * pianoUnit;
    return {x0, y - halfThickCanvas, std::max(x0 + 8.f, x1),
            y + halfThickCanvas};
  }
  const float x = timeToAxisCanvas(side, time, nowBar, timing);
  const float yBottom = sideBottomY - pos * sideUnit;
  const float yTop = sideBottomY - (pos + width) * sideUnit;
  return {x - halfThickCanvas, std::min(yTop, yBottom - 8.f),
          x + halfThickCanvas, yBottom};
}

inline RectF holdShaftCanvasRect(NoteSide side, float headTime, float tailTime,
                                 float pos, float width, double nowBar,
                                 ScrollTiming timing) {
  const double clampedHead =
      headTime < nowBar && tailTime > nowBar ? nowBar : headTime;
  if (side == NoteSide::Center) {
    const float yHead = timeToAxisCanvas(side, clampedHead, nowBar, timing);
    const float yTail = timeToAxisCanvas(side, tailTime, nowBar, timing);
    const float x0 = pianoLeft + pos * pianoUnit;
    const float x1 = pianoLeft + (pos + width) * pianoUnit;
    return {x0, std::min(yHead, yTail), std::max(x0 + 8.f, x1),
            std::max(yHead, yTail)};
  }
  const float xHead = timeToAxisCanvas(side, clampedHead, nowBar, timing);
  const float xTail = timeToAxisCanvas(side, tailTime, nowBar, timing);
  const float yBottom = sideBottomY - pos * sideUnit;
  const float yTop = sideBottomY - (pos + width) * sideUnit;
  return {std::min(xHead, xTail), std::min(yTop, yBottom - 8.f),
          std::max(xHead, xTail), yBottom};
}

inline NoteSide inferAutoSide(Point canvasPt, const Chart &chart) {
  const bool hasLeft = chart.leftRegion != RegionType::None;
  const bool hasRight = chart.rightRegion != RegionType::None;
  if (canvasPt.y <= sideBottomY + 24.f && canvasPt.y >= sideTopY - 40.f) {
    if (hasLeft && canvasPt.x <= 460.f) {
      return NoteSide::Left;
    }
    if (hasRight && canvasPt.x >= canvas::width - 460.f) {
      return NoteSide::Right;
    }
  }
  return NoteSide::Center;
}

inline NoteHitZone classifyHitZone(NoteSide side, NoteType type,
                                   const RectF &screenRect, Point screenPt,
                                   float edgeGrabPx) {
  if (type == NoteType::Sub) {
    return NoteHitZone::ResizeHoldTail;
  }
  if (side == NoteSide::Center) {
    const float span = screenRect.width();
    if (span >= 12.f) {
      const float grab = std::min(edgeGrabPx, span * 0.28f);
      if (screenPt.x <= screenRect.x0 + grab) {
        return NoteHitZone::ResizePosStart;
      }
      if (screenPt.x >= screenRect.x1 - grab) {
        return NoteHitZone::ResizePosEnd;
      }
    }
    return NoteHitZone::Move;
  }
  // Left / Right side lanes: pos=0 is at screenRect.y1 (bottom),
  // pos+width is at screenRect.y0 (top).
  const float span = screenRect.height();
  if (span >= 12.f) {
    const float grab = std::min(edgeGrabPx, span * 0.28f);
    if (screenPt.y >= screenRect.y1 - grab) {
      return NoteHitZone::ResizePosStart;
    }
    if (screenPt.y <= screenRect.y0 + grab) {
      return NoteHitZone::ResizePosEnd;
    }
  }
  return NoteHitZone::Move;
}

inline float snapValue(float value, float step, bool freeSnap) {
  if (freeSnap || step <= 0.f) {
    return value;
  }
  return std::round(value / step) * step;
}

} // namespace playfield_geo
} // namespace dnx::editor

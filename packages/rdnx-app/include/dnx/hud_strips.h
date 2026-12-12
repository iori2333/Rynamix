#pragma once
#include "dnx/render.h"

namespace dnx {
struct Theme;

struct JudgmentLine {
  Texture image;
  float halfThickness;
};

struct ProgressStrip {
  Texture body, head;
};

JudgmentLine loadJudgmentLine(Renderer &renderer, const Theme &theme,
                              bool vertical, float length);
ProgressStrip loadProgressStrip(Renderer &renderer, const Theme &theme);
} // namespace dnx

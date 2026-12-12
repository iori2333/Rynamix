#pragma once
#include "dnx/render.h"

namespace dnx {
struct GameplayTheme;

struct JudgmentLine {
  Texture image;
  float halfThickness;
};

struct ProgressStrip {
  Texture body, head;
};

JudgmentLine loadJudgmentLine(Renderer &renderer, const GameplayTheme &theme,
                              bool vertical, float length);
ProgressStrip loadProgressStrip(Renderer &renderer, const GameplayTheme &theme);
} // namespace dnx

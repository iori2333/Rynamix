// Gameplay stage: reproduces the in-game play field and HUD.
//
// Every coordinate here comes from the shipped build (docs/layout.md):
//   - logical canvas is 1920x1080, 1 world unit == 1 pixel, origin at centre
//   - lateral note placement: x = m_position * 144 - 360   (set_m_noteAsset)
//   - vertical motion: CNoteMovement.noteSetTime endpoints and speeds
//   - note sprites are three-slice: 40 px caps + stretched middle
//   - HUD anchors come from the level3 scene hierarchy
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "dnx/app.h"
#include "dnx/model.h"
#include "dnx/render.h"

namespace dnx {

class GameplayStage {
public:
    void enter(AppState& st);
    void update(AppState& st, double dt);
    void draw(AppState& st);

    void toggleAutoplay() { autoplay_ = !autoplay_; }
    void restart(AppState& st);

private:
    void judge(AppState& st, const Note& n, float deltaBars);

    // HUD textures (loaded from viewer/assets/hud on enter).
    Texture texBg_;
    Texture digits_[11];      // 0-9 plus a decimal point
    Texture grade_[12];
    Texture hpBase_, hpGlow_, hpOutline_, hpBar_;
    NineSlice tapNote_;       // _mp_noteN_l/m/r
    NineSlice chainNote_;     // _mp_noteC_l/lm + _mp_noteC_r
    Texture holdTop_;         // _mp_noteH_1 (head)
    Texture holdBody_;        // _mp_noteH_2 (1-px vertical body)
    Texture fxP_, fxG_, fxM_;
    Texture lineTex_;         // _mp_region_line
    bool    hudLoaded_ = false;

    std::size_t cursor_ = 0;

    Score   score_;
    int     combo_ = 0;
    int     lastGradeShown_ = -1;
    float   gradeTimer_ = 0;

    // docs/layout.md: hp starts at hp_max = 10000, +20 per Perfect, +10 per
    // Good, -1000 per Miss. Normal mode clamps to [0, hp_max].
    int     hp_ = 10000;
    int     hpMax_ = 10000;
    float   hpFraction() const { return hpMax_ > 0 ? (float)hp_ / (float)hpMax_ : 0.f; }

    bool    autoplay_ = false;

    void loadHud(AppState& st);
    void drawNote(Renderer& r, const Note& n, const AppState& st,
                  const TrackGeometry& geo, double barTime, float now,
                  float sx, float sy,
                  const std::function<float(float)>& toScreenX,
                  const std::function<float(float)>& toScreenY,
                  float judgeWY);
};

}  // namespace dnx

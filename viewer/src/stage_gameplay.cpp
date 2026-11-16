#include "dnx/stage_gameplay.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>

namespace dnx {

namespace fs = std::filesystem;

namespace {

// The game's logical canvas (docs/layout.md). The level3 camera has
// orthographic size 540, so 1080 world units map onto 1080 pixels with the
// origin at the centre. Everything below is expressed in these units and only
// scaled once, at draw time.
constexpr float kCanvasW = 1920.f;
constexpr float kCanvasH = 1080.f;

// Scene anchors, taken from viewer/assets/layout.json (level3).
constexpr float kJudgeLineY      = -400.f;   // Region_Piano/_mp_region_line
constexpr float kScoreRightX     = -225.8945f;  // GradeLeft/ScoreMeter/.../0
constexpr float kScoreY          = -51.2382f;
constexpr float kScoreDigitStep  = 60.9989f;
constexpr float kScoreDigitScaleY = 0.481825f;
constexpr float kScoreDigitH     = 179.0f;   // numbers_* sprite height

constexpr float kComboRightX     = 612.29f;  // GradeRight/ComboMeter/.../0
constexpr float kComboY          = -51.2382f;

constexpr float kGradeLeftX      = -416.4245f; // GradeLeft/GradeMeter gradeWrap
constexpr float kGradeLeftY      = -149.6586f;

constexpr float kHpX             = 0.f;
constexpr float kHpY             = -129.2588f;
constexpr float kHpBaseScaleX    = 0.8f;

constexpr float kTimeLineX       = -960.f;

constexpr Color kBgTop    = {18, 20, 34, 255};
constexpr Color kBgBottom = {8, 9, 16, 255};
constexpr Color kLineCol  = {190, 220, 255, 255};

Color colorForGrade(int g) {
    switch (g) {
        case 0: return {120, 220, 255, 255};   // Perfect
        case 1: return {140, 255, 170, 255};   // Good
        default: return {255, 110, 120, 255};  // Miss
    }
}

}  // namespace

void GameplayStage::loadHud(AppState& st) {
    if (hudLoaded_) return;
    const fs::path hud = "viewer/assets/hud";
    std::error_code ec;

    // The exported HUD is a sparse set: hold segments cover only the widths the
    // shipped charts use, so a missing sprite is expected, not an error.
    auto L = [&](std::string_view name) -> Texture {
        const fs::path p = hud / name;
        if (!fs::is_regular_file(p, ec)) return {};
        return st.render.loadImage(p);
    };

    texBg_     = L("_mp_background_1.png");
    hpBase_    = L("_mp_hp_base.png");
    hpGlow_    = L("_mp_hp_glow.png");
    hpOutline_ = L("_mp_hp_outline.png");
    hpBar_     = L("_mp_hpBar.png");

    for (int i = 0; i < 10; ++i) digits_[i] = L(std::format("numbers_{}.png", i));
    digits_[10] = L("numbers_dot.png");

    tapNote_.l   = L("_mp_noteN_l.png");
    tapNote_.m   = L("_mp_noteN_m.png");
    tapNote_.r   = L("_mp_noteN_r.png");
    chainNote_.l = L("_mp_noteC_l.png");
    chainNote_.m = L("_mp_noteC_lm.png");
    chainNote_.r = L("_mp_noteC_r.png");
    holdTop_     = L("_mp_noteH_1.png");   // rounded head
    holdBody_    = L("_mp_noteH_2.png");   // 1-px vertical strip

    fxP_ = L("_mp_noteEffect_P.png");
    fxG_ = L("_mp_noteEffect_G.png");
    fxM_ = L("_mp_noteEffect_M.png");

    static const char* kGradeNames[12] = {
        "grade_U.png", "grade_F.png", "grade_E.png", "grade_D.png",
        "grade_C.png", "grade_B.png", "grade_A.png", "grade_S.png",
        "grade_X.png", "grade_Y.png", "grade_O.png", "grade_U.png",
    };
    for (int i = 0; i < 12; ++i) grade_[i] = L(kGradeNames[i]);

    hudLoaded_ = true;
}

void GameplayStage::enter(AppState& st) {
    loadHud(st);
    restart(st);

    if (st.chartLoaded) {
        const auto title = std::format("Dynamix Viewer - {} [{} {}]  {:.1f} BPM",
                                       st.chart.songName, st.chart.difficulty,
                                       st.chart.level, st.chart.bpm);
        if (SDL_Window* win = SDL_GetKeyboardFocus()) SDL_SetWindowTitle(win, title.c_str());
    }
}

void GameplayStage::restart(AppState& st) {
    cursor_ = 0;
    score_ = Score{};
    score_.total = (int)(st.chart.notes.size() + st.chart.notesLeft.size() +
                         st.chart.notesRight.size());
    combo_ = 0;
    lastGradeShown_ = -1;
    gradeTimer_ = 0;
    hp_ = hpMax_;
    st.nowBars = -2.0;   // brief lead-in
    st.audio.stop();
    st.audio.seek(0);
}

void GameplayStage::judge(AppState& st, const Note& n, float deltaBars) {
    (void)n;
    JudgeWindows w = st.windows;
    float ad = std::fabs(deltaBars);
    if (ad <= w.perfect) {
        score_.perfect++;
        combo_++;
        score_.comboPeak = std::max(score_.comboPeak, combo_);
        lastGradeShown_ = 0;
        hp_ = std::min(hpMax_, hp_ + 20);
    } else if (ad <= w.good) {
        score_.good++;
        combo_++;
        score_.comboPeak = std::max(score_.comboPeak, combo_);
        lastGradeShown_ = 1;
        hp_ = std::min(hpMax_, hp_ + 10);
    } else {
        score_.miss++;
        combo_ = 0;
        lastGradeShown_ = 2;
        hp_ = std::max(0, hp_ - 1000);
    }
    gradeTimer_ = 0.35f;
}

void GameplayStage::update(AppState& st, double dt) {
    if (!st.chartLoaded) return;

    // The song audio is the master clock while it is playing: CMapPlayer drives
    // its note times from the AudioSource position, not from a free-running
    // timer, so the chart cannot drift away from the music. The chart's
    // timeOffset is in seconds and converts to bars through barPerMin.
    if (st.playing) {
        if (st.audio.isPlaying() || st.audio.position() > 0.0) {
            const double seconds = st.audio.position() - st.chart.timeOffset;
            st.nowBars = seconds * st.chart.barPerMin / 60.0;
            st.audio.play();   // no-op if already running
            st.playing = st.audio.isPlaying();
        } else {
            st.nowBars += dt * st.chart.barPerMin / 60.0 * st.playbackRate;
        }
    }
    if (gradeTimer_ > 0) gradeTimer_ -= (float)dt;

    // Advance past notes whose hit time has gone by beyond the miss window.
    const float missBars = st.windows.miss;

    // The chart splits its notes across `notes` (pad), `notesLeft` and
    // `notesRight`, exactly as CMapNoteListAsset does; each list is sorted by
    // time, so a single cursor per list is enough.
    auto consider = [&](const std::vector<Note>& arr) {
        while (cursor_ < arr.size() && arr[cursor_].time < st.nowBars - missBars) {
            const Note& n = arr[cursor_];
            if (autoplay_ && n.time <= st.nowBars) {
                judge(st, n, (float)(st.nowBars - n.time));
            } else if (n.type == NoteType::Tap || n.type == NoteType::Hold) {
                if (!autoplay_) {
                    score_.miss++;
                    combo_ = 0;
                    lastGradeShown_ = 2;
                    hp_ = std::max(0, hp_ - 1000);
                    gradeTimer_ = 0.35f;
                }
            }
            ++cursor_;
        }
    };
    consider(st.chart.notes);
    consider(st.chart.notesLeft);
    consider(st.chart.notesRight);

    if (st.nowBars > st.chart.lastNoteTime() + 4.0 && st.playing) {
        st.playing = false;
    }
}

void GameplayStage::drawNote(Renderer& r, const Note& n, const AppState& st,
                             const TrackGeometry& geo, double barTime, float now,
                             float sx, float sy,
                             const std::function<float(float)>& toScreenX,
                             const std::function<float(float)>& toScreenY,
                             float judgeWY) {
    (void)st;
    float tx = 0, ty = 0;
    geo.at(n.time, now, barTime, tx, ty);

    const RegionType region = geo.region;
    const float length = noteLength(n, region);
    const float lateral = noteLateral(n, region);

    // Pad/Mixer notes fly in horizontally (their track value is X and the
    // lateral value is Y); Piano notes fall (the reverse).
    const bool horizontal = geo.horizontal();
    const float centerX = horizontal ? tx : lateral;
    const float centerY = horizontal ? lateral : ty;

    if (std::abs(centerX) > kCanvasW * 0.5f + 400.f) return;
    if (std::abs(centerY) > kCanvasH * 0.5f + 400.f) return;

    // Note height is the sprite's own height at 1:1 -- the prefab leaves the
    // note transforms at scale 1 (only the middle slice is stretched).
    const NineSlice& ns =
        (n.type == NoteType::Chain || n.type == NoteType::ChainSeg) ? chainNote_ : tapNote_;
    const float spriteH = ns.l.valid() ? (float)ns.l.h
                       : holdTop_.valid() ? (float)holdTop_.h
                       : 48.f;
    Color tint = Color::white();
    if (n.type == NoteType::Hold) tint = Color::rgb(150, 200, 255);
    if (n.type == NoteType::Chain || n.type == NoteType::ChainSeg)
        tint = Color::rgb(220, 170, 255);

    // Convert the world-space box to screen pixels; lengths scale by sx.
    const float screenCx = toScreenX(centerX);
    const float screenCy = toScreenY(centerY);
    const float screenLen = length * sx;
    const float screenHead = spriteH * sy;
    const float screenLeft = screenCx - screenLen * 0.5f;
    const float screenTop = screenCy - screenHead * 0.5f;

    if (n.type == NoteType::Hold && !horizontal) {
        // Hold body runs from the head down to the judgement line, stretched
        // from the 1-px vertical strip.
        const float bodyTopW = centerY;
        const float bodyBottomW = std::min(judgeWY, centerY + 1.f);
        if (bodyBottomW > bodyTopW && holdBody_.valid()) {
            const float t0 = toScreenY(bodyTopW);
            const float t1 = toScreenY(bodyBottomW);
            const float capPx = kPadCapW * sx;
            r.drawTexture(holdBody_, screenCx - capPx * 0.5f, t0, capPx, t1 - t0,
                          tint.withAlpha(150));
        }
    }

    if (ns.valid()) {
        r.drawNineSliceH(ns, screenLeft, screenTop, screenLen, screenHead, tint);
    } else if (holdTop_.valid()) {
        r.drawTexture(holdTop_, screenLeft, screenTop, screenLen, screenHead, tint);
    } else {
        r.fillRect(screenLeft, screenTop, screenLen, screenHead, tint);
    }
}

void GameplayStage::draw(AppState& st) {
    Renderer& r = st.render;
    const int W = r.logicalW();
    const int H = r.logicalH();

    r.fillVGradient(0, 0, (float)W, (float)H, kBgTop, kBgBottom);

    if (!st.chartLoaded) {
        st.font.draw(r, "No chart loaded. Press O to pick a file.", 40, 40);
        return;
    }

    // World -> screen: 1:1 in logical units, then fit the 1920x1080 canvas.
    const float sx = (float)W / kCanvasW;
    const float sy = (float)H / kCanvasH;
    auto toScreenX = [&](float wx) { return (wx + kCanvasW * 0.5f) * sx; };
    auto toScreenY = [&](float wy) { return (kCanvasH * 0.5f - wy) * sy; };

    // Anchors come from the shipped scene when layout.json is present.
    const float judgeWY = st.layout.world("MapPlayer/Center/Region_Piano/_mp_region_line",
                                          kJudgeLineY, kJudgeLineY).second;

    const double barTime = st.chart.barPerMin > 0.f ? 60.0 / st.chart.barPerMin : 0.5;
    const float now = (float)st.nowBars;

    RegionType region = st.chart.leftRegion;
    if (region == RegionType::Pad) region = st.chart.rightRegion;

    TrackGeometry geo = TrackGeometry::forRegion(region);
    TrackGeometry holdGeo = TrackGeometry::forHold(region);

    // ---- field chrome ------------------------------------------------------
    // Judge line spans the canvas at the region's line anchor.
    const float lineY = toScreenY(judgeWY);
    r.fillRect(0, lineY - 1, (float)W, 2, kLineCol.withAlpha(200));

    // ---- notes -------------------------------------------------------------
    // drawNote works in world units; convert to screen once here.
    auto drawList = [&](const std::vector<Note>& notes) {
        for (const Note& n : notes) {
            const bool hold = n.type == NoteType::Hold;
            drawNote(r, n, st, hold ? holdGeo : geo, barTime, now,
                     sx, sy, toScreenX, toScreenY, judgeWY);
        }
    };
    drawList(st.chart.notes);
    drawList(st.chart.notesLeft);
    drawList(st.chart.notesRight);

    // ---- HUD ---------------------------------------------------------------
    // Score and combo use the game's own digit sprites. The scene places seven
    // digit slots 130 px apart; the meter fills them right-to-left as the value
    // grows, so a short value sits against slot 0 and does not shift.
    const float scoreDigitH = kScoreDigitH * kScoreDigitScaleY * sy;
    const float scoreDigitW = scoreDigitH * 157.f / 180.f;   // numbers_* aspect
    const float scoreSlot = kScoreDigitStep * sx;
    auto drawMeter = [&](int value, float rightX, float y) {
        std::string glyphs = std::to_string(value);
        if (glyphs.size() > 7) glyphs = glyphs.substr(glyphs.size() - 7);

        float x = rightX;
        for (int i = (int)glyphs.size() - 1; i >= 0; --i) {
            const char c = glyphs[i];
            const int idx = (c == '.') ? 10 : (c - '0');
            const Texture& t = digits_[idx];
            if (t.valid()) r.drawTexture(t, x - scoreDigitW, y, scoreDigitW, scoreDigitH);
            x -= scoreSlot;
        }
    };

    const float scoreY = toScreenY(kScoreY) - scoreDigitH * 0.5f;
    drawMeter(score_.value(), toScreenX(kScoreRightX) + scoreDigitW * 0.5f, scoreY);
    drawMeter(combo_, toScreenX(kComboRightX) + scoreDigitW * 0.5f,
              toScreenY(kComboY) - scoreDigitH * 0.5f);

    st.fontSmall.draw(r, std::format("PERFECT {}   GOOD {}   MISS {}",
                                     score_.perfect, score_.good, score_.miss),
                      24, 20, Color::rgb(170, 190, 220));

    // Grade pop, anchored at the left GradeMeter.
    if (gradeTimer_ > 0 && lastGradeShown_ >= 0) {
        const Texture& g = lastGradeShown_ == 0 ? fxP_
                          : lastGradeShown_ == 1 ? fxG_ : fxM_;
        if (g.valid()) {
            const float h = 150.f * sy;
            const float w = h * (float)g.w / (float)g.h;
            r.drawTexture(g, toScreenX(kGradeLeftX) - w * 0.5f,
                          toScreenY(kGradeLeftY) - h * 0.5f, w, h,
                          colorForGrade(lastGradeShown_));
        }
    }

    // HP bar. CMP_HPBar.Update scales `bar` about its centre:
    //     fill = clamp(hp, 0, 1)
    //     localScale = (fill*0.976 + 0, fill*0.976 * 1 + 0.7, 1)
    // with the outline at 0.66 and the glow trailing at -0.66. So the bar
    // shrinks toward the middle rather than being clipped from the left.
    if (hpBase_.valid()) {
        // The scene transform is HPBar scale (0.8, 1) applied to the sprites.
        const float bh = (float)hpBase_.h * kHpBaseScaleX * sy;
        const float bw = (float)hpBase_.w * kHpBaseScaleX * sx;
        const float bx = toScreenX(kHpX) - bw * 0.5f;
        const float by = toScreenY(kHpY) - bh * 0.5f;

        if (hpOutline_.valid()) {
            const float ow = bw * (float)hpOutline_.w / (float)hpBase_.w * 0.66f;
            const float oh = bh * (float)hpOutline_.h / (float)hpBase_.h;
            r.drawTexture(hpOutline_, toScreenX(kHpX) - ow * 0.5f,
                          toScreenY(kHpY) - oh * 0.5f, ow, oh);
        }
        r.drawTexture(hpBase_, bx, by, bw, bh);

        if (hpBar_.valid() && hpBar_.w > 0) {
            const float fill = std::clamp(hpFraction(), 0.f, 1.f);
            const float fw = bw * (float)hpBar_.w / (float)hpBase_.w * (fill * 0.976f);
            const float fh = bh * (float)hpBar_.h / (float)hpBase_.h;
            if (fw > 0.f) {
                r.drawTexture(hpBar_, toScreenX(kHpX) - fw * 0.5f,
                              toScreenY(kHpY) - fh * 0.5f, fw, fh);
            }
        }
    }

    // Timeline: base strip across the top, filled body proportional to progress.
    const float last = std::max(0.5f, st.chart.lastNoteTime());
    const float progress = (float)std::clamp(st.nowBars / last, 0.0, 1.0);
    r.fillRect(toScreenX(kTimeLineX), 0, kCanvasW * sx * progress, 4,
               Color::rgb(120, 200, 255));
    r.fillRect(toScreenX(kTimeLineX), 4, kCanvasW * sx, 1,
               Color::rgb(70, 90, 130));

    if (st.showDebug) {
        st.fontSmall.draw(r,
                          std::format("DEBUG bar {:.3f}  barTime {:.3f}s  notes {}",
                                      st.nowBars, barTime,
                                      st.chart.notes.size() + st.chart.notesLeft.size() +
                                          st.chart.notesRight.size()),
                          24, (float)H - 40, Color::rgb(255, 220, 120));
    }
}

}  // namespace dnx

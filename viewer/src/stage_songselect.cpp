#include "dnx/stage_songselect.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

namespace dnx {

namespace {
constexpr int   kRowH     = 46;
constexpr float kListTop  = 92.f;
constexpr Color kPanel    = {20, 24, 40, 235};
constexpr Color kPanelSel = {46, 70, 120, 245};
constexpr Color kText     = {226, 234, 255, 255};
constexpr Color kTextDim  = {140, 152, 180, 255};

Color difficultyColor(const std::string& d) {
    if (d == "BASIC")  return {110, 220, 140, 255};
    if (d == "NORMAL") return {235, 205, 100, 255};
    if (d == "HARD")   return {240, 120, 120, 255};
    if (d == "MEGA")   return {190, 130, 245, 255};
    if (d == "GIGA")   return {200, 205, 225, 255};
    return kTextDim;
}
}

void SongSelectStage::enter(AppState& st) {
    rebuildFilter(st);
    song_ = 0;
    chart_ = 0;
    scroll_ = 0;
    if (!visible_.empty()) loadCover(st);
}

void SongSelectStage::rebuildFilter(AppState& st) {
    visible_.clear();
    std::string needle = filter_;
    std::ranges::transform(needle, needle.begin(),
                           [](unsigned char c) { return (char)std::tolower(c); });

    for (int i = 0; i < (int)st.library.songs.size(); ++i) {
        if (needle.empty()) { visible_.push_back(i); continue; }
        std::string hay = st.library.songs[i].name + " " + st.library.songs[i].author;
        std::ranges::transform(hay, hay.begin(),
                               [](unsigned char c) { return (char)std::tolower(c); });
        if (hay.find(needle) != std::string::npos) visible_.push_back(i);
    }
    if (song_ >= (int)visible_.size()) song_ = std::max(0, (int)visible_.size() - 1);
    chart_ = 0;
}

void SongSelectStage::loadCover(AppState& st) {
    cover_ = Texture{};
    coverPath_.clear();
    if (visible_.empty()) return;
    const SongEntry& s = st.library.songs[visible_[song_]];
    if (s.cover.empty()) return;

    auto path = st.library.resolve(s, s.cover);
    if (path == coverPath_) return;
    cover_ = st.render.loadImage(path);
    coverPath_ = path;
}

void SongSelectStage::moveSong(int delta, AppState& st) {
    if (visible_.empty()) return;
    int next = std::clamp(song_ + delta, 0, (int)visible_.size() - 1);
    if (next == song_) return;
    song_ = next;
    chart_ = 0;
    loadCover(st);
}

void SongSelectStage::moveChart(int delta, AppState& st) {
    if (visible_.empty()) return;
    const SongEntry& s = st.library.songs[visible_[song_]];
    if (s.charts.empty()) return;
    chart_ = std::clamp(chart_ + delta, 0, (int)s.charts.size() - 1);
}

void SongSelectStage::update(AppState& st, double dt) {
    anim_ += (float)dt;
    int rows = (st.render.logicalH() - (int)kListTop - 80) / kRowH;
    if (rows < 1) rows = 1;
    if (song_ < scroll_) scroll_ = song_;
    if (song_ >= scroll_ + rows) scroll_ = song_ - rows + 1;
}

void SongSelectStage::draw(AppState& st) {
    Renderer& r = st.render;
    int W = r.logicalW(), H = r.logicalH();

    r.fillVGradient(0, 0, (float)W, (float)H, {16, 18, 30, 255}, {6, 7, 12, 255});

    // ---- cover preview, right column --------------------------------------
    float cw = W * 0.30f;
    float ch = cw * 9.f / 16.f;
    float cx = W - cw - 32, cy = kListTop;
    if (cover_.valid()) {
        r.drawTexture(cover_, cx, cy, cw, ch);
        r.fillRect(cx, cy + ch, cw, 3, Color::rgb(80, 150, 255));
    } else {
        r.fillRect(cx, cy, cw, ch, Color::rgb(30, 36, 56));
        st.fontSmall.draw(r, "(no cover)", cx + 12, cy + 12, kTextDim);
    }

    if (!visible_.empty()) {
        const SongEntry& s = st.library.songs[visible_[song_]];
        float ty = cy + ch + 16;
        st.font.draw(r, s.name, cx, ty, kText);
        st.fontSmall.draw(r, s.author, cx, ty + 32, kTextDim);
        if (s.bpm > 0) {
            st.fontSmall.draw(r, std::format("BPM {:.1f}", s.bpm), cx, ty + 56, kTextDim);
        }

        // Difficulty chips.
        float chipY = ty + 92;
        float chipX = cx;
        for (int i = 0; i < (int)s.charts.size(); ++i) {
            const ChartRef& c = s.charts[i];
            const std::string label = std::format("{} {}", c.difficulty, c.level);
            float tw = st.fontSmall.measure(label) + 20;
            bool sel = (i == chart_);
            r.fillRect(chipX, chipY, tw, 30,
                       sel ? difficultyColor(c.difficulty).withAlpha(220)
                           : Color::rgb(28, 34, 52));
            st.fontSmall.draw(r, label, chipX + 10, chipY + 7,
                              sel ? Color::rgb(12, 14, 20) : kTextDim);
            chipX += tw + 8;
            if (chipX > cx + cw) break;
        }
    }

    // ---- header ------------------------------------------------------------
    st.font.draw(r, "DYNAMIX  CHART VIEWER", 32, 24, Color::rgb(180, 215, 255));
    st.fontSmall.draw(r,
        filter_.empty()
            ? "up/down song   left/right difficulty   enter play   esc quit"
            : "filter: " + filter_,
        32, 58, filter_.empty() ? kTextDim : Color::rgb(255, 210, 120));

    // ---- song list ---------------------------------------------------------
    float listW = W * 0.56f;
    float y = kListTop;
    int rows = (H - (int)kListTop - 80) / kRowH;
    for (int i = 0; i < rows; ++i) {
        int idx = scroll_ + i;
        if (idx >= (int)visible_.size()) break;
        const SongEntry& s = st.library.songs[visible_[idx]];
        bool sel = (idx == song_);
        r.fillRect(24, y - 3, listW, kRowH - 3, sel ? kPanelSel : kPanel);
        if (sel) r.fillRect(24, y - 3, 4, kRowH - 3, Color::rgb(110, 190, 255));

        st.font.draw(r, s.name, 40, y + 1, kText, 0.72f);

        // Difficulty summary on the right of the row.
        std::string badges;
        for (auto& c : s.charts) {
            if (!badges.empty()) badges += "  ";
            badges += c.difficulty.substr(0, 1);
            badges += std::to_string(c.level);
        }
        float bw = st.fontSmall.measure(badges);
        st.fontSmall.draw(r, badges, 24 + listW - bw - 14, y + 8,
                          sel ? Color::rgb(190, 225, 255) : kTextDim);
        y += kRowH;
    }

    if (visible_.empty()) {
        st.font.draw(r, "no songs in the library index", 40, kListTop, kTextDim);
    }
}

}  // namespace dnx

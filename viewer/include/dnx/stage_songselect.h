// Song select: pick a song, then a difficulty, using the library index.
#pragma once

#include <filesystem>
#include <array>
#include <string>
#include <vector>

#include "dnx/app.h"
#include "dnx/render.h"
#include "dnx/song_order.h"

namespace dnx {

class SongSelectStage {
public:
    void enter(AppState& st);
    void update(AppState& st, double dt);
    bool draw(App& app);

    void moveSong(int delta, AppState& st);
    void moveChart(int delta, AppState& st);

    int selectedSongIndex() const { return song_; }
    int selectedChartIndex() const { return chart_; }

    // Index into AppState::library.songs (the cursor is over visible_, which is
    // a filtered view of that list).
    int selectedLibraryIndex() const {
        if (visible_.empty()) return -1;
        if (song_ < 0 || song_ >= (int)visible_.size()) return -1;
        return visible_[song_];
    }

private:
    void rebuildFilter(AppState& st);
    void reorder(AppState& st);
    void loadSelection(AppState& st,double fadeIn=0);

    int song_ = 0;      // index into visible_
    int chart_ = 0;     // index into the song's charts
    float anim_ = 0;

    SongOrder order_=SongOrder::Dynamix;
    bool ascending_=true;
    std::string filter_;
    std::vector<int> visible_;   // indices into AppState::library.songs

    std::array<char,256> search_{};
    bool scrollToSelection_=false;
    bool touchListActive_=false, touchScrolling_=false;
    std::filesystem::path previewPath_;
};

}  // namespace dnx

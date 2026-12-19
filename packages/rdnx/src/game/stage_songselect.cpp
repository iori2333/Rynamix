#include <algorithm>
#include <array>
#include <cctype>
#include <format>

#include <dnx/app.h>
#include <dnx/gameplay_hud.h>
#include <dnx/library_selection.h>
#include <dnx/print.h>
#include <dnx/selection_screen.h>
#include <dnx/stage_songselect.h>

namespace dnx {
namespace {
constexpr std::array difficultyNames{"BASIC", "NORMAL", "HARD", "MEGA", "GIGA"};

int chartForDifficulty(const SongEntry &song, std::string_view difficulty) {
  const auto matching =
      std::ranges::find(song.charts, difficulty, &ChartRef::difficulty);
  if (matching != song.charts.end()) {
    return static_cast<int>(matching - song.charts.begin());
  }
  for (const auto name : difficultyNames) {
    const auto chart =
        std::ranges::find(song.charts, name, &ChartRef::difficulty);
    if (chart != song.charts.end()) {
      return static_cast<int>(chart - song.charts.begin());
    }
  }
  return 0;
}
} // namespace

void SongSelectStage::restoreSelection(AppState &st) {
  const auto saved = st.settings.librarySelection;
  filterScope_ = saved.filter;
  packageFilter_ = saved.packageId;
  const auto song =
      std::ranges::find_if(st.library.songs, [&](const auto &entry) {
        return st.library.songKey(entry) == saved.songKey &&
               matchesMusicFilter(entry, st.library, filterScope_,
                                  packageFilter_);
      });
  if (song != st.library.songs.end()) {
    st.currentSong = static_cast<int>(song - st.library.songs.begin());
    const auto chart =
        std::ranges::find(song->charts, saved.chartId, &ChartRef::mapId);
    st.currentChart = chart == song->charts.end()
                          ? 0
                          : static_cast<int>(chart - song->charts.begin());
  }
  enter(st);
}

void SongSelectStage::enter(AppState &st) {
  bestReplaySong_ = -1;
  rebuildFilter(st);
  if (st.currentSong >= 0) {
    const auto current = std::ranges::find(visible_, st.currentSong);
    if (current != visible_.end()) {
      song_ = static_cast<int>(current - visible_.begin());
      chart_ = st.currentChart;
    }
  }
  previewPath_.clear();
  loadSelection(st, ui::Transition::scene.fadeIn);
}

void SongSelectStage::refreshLibrary(AppState &st) {
  bestReplaySong_ = -1;
  rebuildFilter(st);
  loadSelection(st);
}

void SongSelectStage::reload(AppState &st) {
  if (filterScope_ == MusicFilter::Package &&
      std::ranges::none_of(st.library.packages, [&](const auto &package) {
        return package.id == packageFilter_;
      })) {
    filterScope_ = MusicFilter::All;
    packageFilter_.clear();
  }
  visible_.clear();
  song_ = 0;
  chart_ = 0;
  bestReplaySong_ = -1;
  bestReplayChart_ = -1;
  replays_.clear();
  st.currentSong = -1;
  st.currentChart = 0;
  enter(st);
}

void SongSelectStage::rebuildFilter(AppState &st) {
  const int selected = selectedLibraryIndex();
  visible_.clear();
  std::string needle = filter_;
  std::ranges::transform(needle, needle.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });

  for (int i = 0; i < static_cast<int>(st.library.songs.size()); ++i) {
    if (!matchesMusicFilter(st.library.songs[i], st.library, filterScope_,
                            packageFilter_)) {
      continue;
    }
    if (needle.empty()) {
      visible_.push_back(i);
      continue;
    }
    std::string hay =
        st.library.songs[i].name + " " + st.library.songs[i].author;
    std::ranges::transform(hay, hay.begin(), [](unsigned char c) {
      return static_cast<char>(std::tolower(c));
    });
    if (hay.find(needle) != std::string::npos) {
      visible_.push_back(i);
    }
  }

  sortSongs(visible_, st.library, order_, ascending_);
  const auto current = std::ranges::find(visible_, selected);

  if (current != visible_.end()) {
    song_ = static_cast<int>(current - visible_.begin());
  } else {
    song_ = 0;
    chart_ = visible_.empty() || selectedDifficulty_.empty()
                 ? 0
                 : chartForDifficulty(st.library.songs[visible_.front()],
                                      selectedDifficulty_);
  }
}

void SongSelectStage::reorder(AppState &st) {
  const int selected = selectedLibraryIndex();
  sortSongs(visible_, st.library, order_, ascending_);
  const auto current = std::ranges::find(visible_, selected);
  song_ = static_cast<int>(current - visible_.begin());
}

void SongSelectStage::loadSelection(AppState &st, double fadeIn) {
  auto &saved = st.settings.librarySelection;
  saved.filter = filterScope_;
  saved.packageId = packageFilter_;
  constexpr std::string_view emptyMusic = "audio.music.empty";
  ResourceId preview;

  if (visible_.empty()) {
    preview = st.theme().file(emptyMusic);
  } else {
    const auto &song = st.library.songs[visible_[song_]];
    const auto &chart = song.charts[chart_];
    saved.songKey = st.library.songKey(song);
    saved.chartId = chart.mapId;
    selectedDifficulty_ = chart.difficulty;
    const auto &media = chart.media;
    preview = media.preview.empty() ? ResourceId{}
                                    : st.library.resolve(song, media.preview);
  }

  if (preview != previewPath_) {
    if (preview.empty()) {
      st.audio.unload();
    } else if (visible_.empty()) {
      st.audio.loadMusic(st.theme(), emptyMusic);
      st.audio.setRate(1);
      st.audio.play(true, fadeIn);
    } else {
      st.audio.playPreview(preview, fadeIn);
    }
    previewPath_ = preview;
  }
}

namespace {
constexpr std::array orders{SongOrder::Dynamix, SongOrder::Title,
                            SongOrder::Author, SongOrder::Duration};
}

std::string SongSelectStage::subtitle(const AppState &state, int index) const {
  const auto &song = state.library.songs[visible_[index]];
  const auto &chart = song.charts[index == song_ ? chart_ : 0];
  return state.settings.texts().format(TextId::SongArtistAndBpm, song.author,
                                       chart.media.bpm);
}

void SongSelectStage::updateList(AppState &state, SelectionScreen &screen) {
  const auto tr = state.settings.texts();
  ui::SelectionList list;
  list.selected = song_;
  list.count = tr.format(TextId::SongCount, visible_.size());
  list.empty = tr(TextId::NoMatchingSongs);
  list.rows.reserve(visible_.size());

  for (int i = 0; i < static_cast<int>(visible_.size()); ++i) {
    const auto &song = state.library.songs[visible_[i]];
    list.rows.push_back({.title = song.name,
                         .subtitle = subtitle(state, i),
                         .deletable = !song.packageIndex.has_value()});
  }

  for (auto order : orders) {
    std::string direction;
    if (order == order_) {
      list.sortIndex = list.sorting.size();
      direction = ascending_ ? "↑" : "↓";
    }
    list.sorting.push_back({tr(songOrderText(order)), {}, direction});
  }

  filters_.clear();
  auto add = [&](MusicFilter scope, const std::string &name,
                 std::string id = {}, bool deletable = false) {
    if (scope == filterScope_ && id == packageFilter_) {
      list.filterIndex = filters_.size();
    }
    filters_.push_back({scope, std::move(id)});
    list.filters.push_back({name});
    list.filters.back().deletable = deletable;
  };
  add(MusicFilter::All, tr(TextId::AllSongs));
  add(MusicFilter::BuiltIn, tr(TextId::BuiltInSongs));
  add(MusicFilter::External, tr(TextId::ExternalSongs));
  add(MusicFilter::Singles, tr(TextId::StandaloneSongs));
  add(MusicFilter::Bga, tr(TextId::OptionBga));
  list.importLabel = tr(TextId::ImportMusic);

  for (bool builtIn : {true, false}) {
    bool first = true;
    for (const auto &package : state.library.packages) {
      if (package.builtIn != builtIn) {
        continue;
      }
      if (first) {
        const auto label =
            builtIn ? TextId::BuiltInPackages : TextId::ExternalPackages;
        list.filters.push_back({tr(label), {}, {}, false});
        filters_.push_back({});
        first = false;
      }
      add(MusicFilter::Package,
          package.name.empty() ? package.id : package.name, package.id,
          !package.builtIn);
    }
  }

  list.filter = list.filters[list.filterIndex].title;
  screen.page.setList(std::move(list));
}

void SongSelectStage::readReplays(App &app, AppState &state) {
  if (bestReplaySong_ == selectedLibraryIndex() && bestReplayChart_ == chart_) {
    return;
  }
  bestReplaySong_ = selectedLibraryIndex();
  bestReplayChart_ = chart_;
  replays_.clear();
  const auto &song = state.library.songs[bestReplaySong_];
  try {
    const auto chart = app.replayChartFor(song, song.charts[chart_]);
    replays_ = app.replaysFor(chart);
  } catch (const std::exception &error) {
    dnx::println(stderr, "load replay list: {}", error.what());
    state.replayError = TextId::ReplayReadError;
  }
}

void SongSelectStage::updateDetail(App &app, AppState &state,
                                   SelectionScreen &screen) {
  const auto tr = state.settings.texts();
  if (visible_.empty()) {
    ui::SelectionDetail detail;
    detail.available = false;
    detail.start = tr(TextId::Start);
    screen.page.setDetail(std::move(detail));
    return;
  }

  readReplays(app, state);
  const auto &song = state.library.songs[selectedLibraryIndex()];
  const auto &media = song.charts[chart_].media;
  ui::SelectionDetail detail;
  detail.key = selectedLibraryIndex();
  detail.title = song.name;
  detail.author = song.author;
  const auto seconds = static_cast<int>(media.duration);
  detail.metadata = tr.format(TextId::SongDurationAndBpm, seconds / 60,
                              seconds % 60, media.bpm);

  if (!song.genre.empty()) {
    detail.metadata += "  /  " + song.genre;
  }

  if (song.packageIndex) {
    const auto &package = state.library.packages[*song.packageIndex];
    detail.metadata +=
        "  /  " + (package.name.empty() ? package.id : package.name);
  } else {
    detail.metadata += "  /  ";
    detail.metadata += tr(TextId::StandaloneSong);
  }

  for (const auto name : difficultyNames) {
    const auto chart =
        std::ranges::find(song.charts, name, &ChartRef::difficulty);
    const bool available = chart != song.charts.end() && chart->level >= 0;
    if (available && chart - song.charts.begin() == chart_) {
      detail.chart = detail.charts.size();
    }
    const auto level = available ? std::format("{:02}", chart->level) : "—";
    detail.charts.push_back({difficultyDisplayName(name, tr),
                             level,
                             {},
                             available,
                             difficultyTint(name)});
  }

  detail.start = tr(TextId::Start);
  screen.options(detail, state.settings.gameOptions, media.bga.has_value(), tr);

  if (state.replayError) {
    detail.error = tr(*state.replayError);
  }

  ThemeLoader loader(state.render, state.theme());

  if (!replays_.empty()) {
    const auto &best = replays_.front();
    screen.score(detail, loader, tr, best.result, best.judgeMode);
  }

  screen.replays(detail, loader, tr, replays_);
  screen.page.setDetail(std::move(detail));
}

void SongSelectStage::refresh(App &app, AppState &state,
                              SelectionScreen &screen) {
  screen.page.setSearch(state.settings.texts()(TextId::SearchSongs), filter_);
  updateList(state, screen);
  updateDetail(app, state, screen);
}

void SongSelectStage::handle(App &app, AppState &state, SelectionScreen &screen,
                             ui::SelectionEvent event) {
  using Action = ui::SelectionAction;
  const auto index = event.index;
  const auto previousSong = selectedLibraryIndex();
  const auto previousChart = chart_;

  switch (event.action) {
  case Action::Search:
  case Action::Filter:
    if (event.action == Action::Search) {
      filter_ = screen.page.search().text();
    } else {
      const auto &filter = filters_.at(index);
      filterScope_ = filter.scope;
      packageFilter_ = filter.package;
    }
    rebuildFilter(state);
    loadSelection(state);
    updateList(state, screen);
    break;
  case Action::Import:
    app.openMusicImport();
    return;
  case Action::Remove: {
    if (index < filters_.size()) {
      const auto &filter = filters_.at(index);
      if (filter.scope == MusicFilter::Package && !filter.package.empty()) {
        app.requestDeleteMusic(filter.package);
      }
    }
    return;
  }
  case Action::RemoveItem: {
    if (index < visible_.size()) {
      const auto &song = state.library.songs[visible_[index]];
      if (!song.packageIndex) {
        app.requestDeleteSong(song.resourceRoot.path());
      }
    }
    return;
  }
  case Action::Sort: {
    const auto order = orders.at(index);
    ascending_ = order == order_ ? !ascending_ : order != SongOrder::Dynamix;
    order_ = order;
    reorder(state);
    updateList(state, screen);
    return;
  }
  case Action::Select: {
    if (index >= visible_.size() || int(index) == song_) {
      return;
    }
    const auto old = song_;
    song_ = static_cast<int>(index);
    chart_ = chartForDifficulty(state.library.songs[visible_[song_]],
                                selectedDifficulty_);
    loadSelection(state);
    screen.page.select(index);
    screen.page.setSubtitle(old, subtitle(state, old));
    screen.page.setSubtitle(index, subtitle(state, song_));
    break;
  }
  case Action::Difficulty: {
    const auto &song = state.library.songs.at(selectedLibraryIndex());
    const auto chart = std::ranges::find(song.charts, difficultyNames.at(index),
                                         &ChartRef::difficulty);
    if (chart == song.charts.end() || chart - song.charts.begin() == chart_) {
      return;
    }
    chart_ = static_cast<int>(chart - song.charts.begin());
    loadSelection(state);
    screen.page.setSubtitle(song_, subtitle(state, song_));
    break;
  }
  case Action::Option:
    screen.cycle(state.settings.gameOptions, index);
    app.saveSettings();
    break;
  case Action::Replay:
    try {
      if (app.startReplay(replays_.at(index).id)) {
        return;
      }
      state.replayError = TextId::ReplayUnavailable;
    } catch (const std::exception &error) {
      dnx::println(stderr, "load replay: {}", error.what());
      state.replayError = TextId::ReplayReadError;
    }
    break;
  case Action::Play:
    app.startSelected();
    return;
  default:
    return;
  }

  if (previousSong != selectedLibraryIndex() || previousChart != chart_) {
    state.replayError.reset();
  }

  updateDetail(app, state, screen);
}

} // namespace dnx

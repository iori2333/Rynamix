#include "dnx/stage_songselect.h"
#include "dnx/app.h"
#include "dnx/music_package.h"
#include "dnx/print.h"
#include "dnx/scene_transition.h"
#include "dnx/ui_text.h"
#include "dnx/ui_widgets.h"
#include <array>
#include <cstdint>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace dnx {
namespace {
constexpr std::array difficultyNames{"BASIC", "NORMAL", "HARD", "MEGA", "GIGA"};
constexpr float informationGap = 6;
constexpr float difficultyHeight = 86;
constexpr float difficultyGap = 18;
constexpr float optionHeight = 54;
constexpr float optionRowGap = 8;
constexpr int optionsPerRow = 4;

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
  scrollToSelection_ = true;
  previewPath_.clear();
  loadSelection(st, SceneTransition::inDuration);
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
  scrollToSelection_ = true;
}

void SongSelectStage::loadSelection(AppState &st, double fadeIn) {
  auto &saved = st.settings.librarySelection;
  saved.filter = filterScope_;
  saved.packageId = packageFilter_;
  ResourceId preview = gameAssets / "audio" / "no_event.ogg";
  if (!visible_.empty()) {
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
    } else {
      st.audio.load(preview);
      st.audio.setRate(1);
      st.audio.play(true, fadeIn);
    }
    previewPath_ = preview;
  }
}

void SongSelectStage::update(AppState &st, double dt) {
  elapsed_ += dt;
  decorationFrameTime_ = dt;
  decorationMotion_.update(dt);
}

void SongSelectStage::drawDecoration(AppState &st, float characterRate) {
  decoration_.select(st.library.decorations, st.settings.decorations);
  const auto origin = decorationMotion_.origin();
  auto &draw = *ImGui::GetForegroundDrawList();
  draw.PushClipRect(ui::canvasOrigin, ui::position(1280, 720));
  decoration_.draw(draw, st.render, ui::position(origin.x, origin.y),
                   ui::unit(DecorationMotion::worldScale), decorationFrameTime_,
                   characterRate, decorationMotion_.moving(),
                   decorationMotion_.takeCollision());
  draw.PopClipRect();
}

bool SongSelectStage::processDecorationInput(const PointerInput::Event &event,
                                             bool canGrab) {
  return decorationMotion_.process(event, canGrab && !decoration_.empty());
}

void SongSelectStage::releaseDecoration() {
  stopDecoration();
  decoration_.clear();
}

bool selectUi::beginPage(const char *id, const char *columns, Texts tr) {
  const auto screen = ui::canvasSize;
  ImGui::SetNextWindowPos(ui::position(32, 24));
  ImGui::SetNextWindowSize({screen.x - ui::unit(64), screen.y - ui::unit(48)});
  ImGui::Begin(id, nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse);
  if (!ImGui::BeginTable(columns, 2, ImGuiTableFlags_SizingStretchProp)) {
    ImGui::End();
    return false;
  }
  ImGui::TableSetupColumn(tr(TextId::SongTableSongs),
                          ImGuiTableColumnFlags_WidthStretch, .35f);
  ImGui::TableSetupColumn(tr(TextId::SongTablePreview),
                          ImGuiTableColumnFlags_WidthStretch, .65f);
  ImGui::TableNextColumn();
  return true;
}

void selectUi::endPage() {
  ImGui::EndTable();
  ImGui::End();
}

bool SongSelectStage::draw(App &app) {
  auto &st = app.state();
  const auto tr = st.settings.texts();
  if (!selectUi::beginPage("##library", "##libraryColumns", tr)) {
    return false;
  }
  drawCollection(st);
  ImGui::TableNextColumn();
  bool play = false;
  if (!visible_.empty()) {
    play = drawPreview(app);
  } else {
    ImGui::TextUnformatted(tr(TextId::NoMatchingSongs));
  }
  selectUi::endPage();
  return play;
}

void SongSelectStage::drawCollection(AppState &st) {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, {0, 0, 0, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::size(18, 18));
  ImGui::BeginChild("##collection", {0, ImGui::GetContentRegionAvail().y},
                    ImGuiChildFlags_AlwaysUseWindowPadding,
                    ImGuiWindowFlags_NoScrollbar |
                        ImGuiWindowFlags_NoScrollWithMouse);
  drawSearch(st);
  drawSongList(st);
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

void SongSelectStage::drawSearch(AppState &st) {
  const auto tr = st.settings.texts();
  auto padding = ImGui::GetStyle().FramePadding;
  padding.y +=
      (ui::target(0) - std::min(ui::target(0), ImGui::GetFrameHeight())) / 2;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, padding);
  const float searchHeight = ImGui::GetFrameHeight();
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - searchHeight -
                          ui::unit(8));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, ui::unit(4));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, ui::unit(1));
  ImGui::PushStyleColor(ImGuiCol_FrameBg,
                        {7 / 255.f, 14 / 255.f, 24 / 255.f, 155 / 255.f});
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, {.08f, .18f, .21f, .75f});
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, {.10f, .24f, .27f, .85f});
  ImGui::PushStyleColor(ImGuiCol_Border, {.57f, .93f, .92f, .25f});
  if (ImGui::InputTextWithHint("##search", tr(TextId::SearchSongs),
                               search_.data(), search_.size(),
                               ImGuiInputTextFlags_EscapeClearsAll)) {
    filter_ = search_.data();
    rebuildFilter(st);
    scrollToSelection_ = true;
    loadSelection(st);
  }
  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(3);
  ImGui::SameLine(0, ui::unit(8));
  const auto sortPos = ImGui::GetCursorScreenPos();
  const bool sortPressed =
      ImGui::InvisibleButton("##sort", {searchHeight, searchHeight});
  auto &sortDraw = *ImGui::GetWindowDrawList();
  ui::selectionSurface(
      sortDraw, sortPos, {sortPos.x + searchHeight, sortPos.y + searchHeight},
      IM_COL32(146, 236, 235, 255), ImGui::IsPopupOpen("##songSort"),
      ImGui::IsItemHovered());
  ui::icon(sortDraw, ui::Icon::Sort,
           {sortPos.x + searchHeight / 2, sortPos.y + searchHeight / 2},
           ui::unit(12), IM_COL32(219, 242, 245, 255));
  if (sortPressed) {
    ImGui::OpenPopup("##songSort");
  }
  drawSortMenu(st, sortPos, searchHeight);
}

void SongSelectStage::drawSortMenu(AppState &st, ImVec2 sortPos,
                                   float searchHeight) {
  const auto tr = st.settings.texts();
  ImGui::PushStyleColor(ImGuiCol_PopupBg, {.025f, .055f, .085f, .98f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::size(14, 10));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(8, 8));
  ImGui::SetNextWindowPos({sortPos.x, sortPos.y + searchHeight + ui::unit(6)},
                          ImGuiCond_Appearing);
  if (ImGui::BeginPopup("##songSort")) {
    ImGui::PushFont(nullptr, 16);
    for (auto order : {SongOrder::Dynamix, SongOrder::Title, SongOrder::Author,
                       SongOrder::Duration}) {
      ImGui::PushID(static_cast<int>(order));
      const auto row = ImGui::GetCursorScreenPos();
      const float rowHeight = ui::target(38);
      const float centerY = row.y + rowHeight / 2;
      if (ImGui::Selectable("##entry", order_ == order, 0,
                            {ui::unit(144), rowHeight})) {
        if (order_ == order) {
          ascending_ = !ascending_;
        } else {
          order_ = order;
          ascending_ = order != SongOrder::Dynamix;
        }
        reorder(st);
      }
      const auto bounds = ui::textBounds(tr(songOrderText(order)), 16);
      ImGui::GetWindowDrawList()->AddText(
          ImGui::GetFont(), ui::unit(16),
          {row.x, centerY + ui::unit(bounds.centeredY(0))},
          IM_COL32(225, 241, 247, 255), tr(songOrderText(order)));
      if (order_ == order) {
        const ImVec2 center{row.x + ui::unit(128), centerY};
        ui::icon(*ImGui::GetWindowDrawList(),
                 ascending_ ? ui::Icon::ChevronUp : ui::Icon::ChevronDown,
                 center, ui::unit(6), IM_COL32(146, 236, 235, 255));
      }
      ImGui::PopID();
    }
    ImGui::PopFont();
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
}

void SongSelectStage::drawSongList(AppState &st) {
  drawPackageFilter(st);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, {0, 0, 0, 0});
  ImGui::BeginChild("##songs", {0, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(0, 8));
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(visible_.size()),
                ui::target(74) + ui::unit(8));
  if (scrollToSelection_ && !visible_.empty()) {
    clipper.IncludeItemByIndex(song_);
  }
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
      drawSongRow(st, i);
    }
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

void SongSelectStage::drawPackageFilter(AppState &st) {
  const auto tr = st.settings.texts();
  const auto package =
      std::ranges::find(st.library.packages, packageFilter_, &MusicPackage::id);
  std::string label;
  switch (filterScope_) {
  case MusicFilter::All:
    label = tr(TextId::AllSongs);
    break;
  case MusicFilter::BuiltIn:
    label = tr(TextId::BuiltInSongs);
    break;
  case MusicFilter::External:
    label = tr(TextId::ExternalSongs);
    break;
  case MusicFilter::Singles:
    label = tr(TextId::StandaloneSongs);
    break;
  case MusicFilter::Bga:
    label = tr(TextId::OptionBga);
    break;
  case MusicFilter::Package:
    label =
        package == st.library.packages.end() ? packageFilter_ : package->name;
    break;
  }
  if (selectUi::beginFilter("##musicPackages", label.c_str(),
                            tr.format(TextId::SongCount, visible_.size()),
                            filterScope_ != MusicFilter::All)) {
    auto entry = [&](MusicFilter scope, const std::string &id,
                     const std::string &name) {
      ImGui::PushID(static_cast<int>(scope));
      ImGui::PushID(id.c_str());
      if (selectUi::filterChoice(name.c_str(), filterScope_ == scope &&
                                                   packageFilter_ == id)) {
        filterScope_ = scope;
        packageFilter_ = id;
        rebuildFilter(st);
        scrollToSelection_ = true;
        loadSelection(st);
      }
      ImGui::PopID();
      ImGui::PopID();
    };
    entry(MusicFilter::All, {}, tr(TextId::AllSongs));
    entry(MusicFilter::BuiltIn, {}, tr(TextId::BuiltInSongs));
    entry(MusicFilter::External, {}, tr(TextId::ExternalSongs));
    entry(MusicFilter::Singles, {}, tr(TextId::StandaloneSongs));
    entry(MusicFilter::Bga, {}, tr(TextId::OptionBga));
    ImGui::Dummy(ui::size(0, 8));
    ImGui::SeparatorText(tr(TextId::BuiltInPackages));
    for (const auto &item : st.library.packages) {
      if (item.builtIn) {
        entry(MusicFilter::Package, item.id, item.name);
      }
    }
    ImGui::Dummy(ui::size(0, 8));
    ImGui::SeparatorText(tr(TextId::ExternalPackages));
    for (const auto &item : st.library.packages) {
      if (!item.builtIn) {
        entry(MusicFilter::Package, item.id, item.name);
      }
    }
    selectUi::endFilter();
  }
}

bool selectUi::beginFilter(const char *popup, const char *label,
                           const std::string &count, bool active) {
  const auto p = ImGui::GetCursorScreenPos();
  const ImVec2 dimensions{ImGui::GetContentRegionAvail().x, ui::target(34)};
  const bool pressed = ImGui::InvisibleButton("##packageFilter", dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  ui::selectionSurface(draw, p, {p.x + dimensions.x, p.y + dimensions.y},
                       IM_COL32(146, 236, 235, 255), active,
                       ImGui::IsItemHovered());
  const auto countBounds = ui::textBounds(count, 12);
  const float countX =
      p.x + dimensions.x - ui::unit(32) - ui::unit(countBounds.width());
  draw.PushClipRect(p, {countX - ui::unit(10), p.y + dimensions.y}, true);
  ui::buttonContent(draw, p, {countX - p.x - ui::unit(10), dimensions.y}, label,
                    16, IM_COL32(219, 242, 245, 255));
  draw.PopClipRect();
  ui::buttonContent(draw, {countX, p.y},
                    {ui::unit(countBounds.width()), dimensions.y},
                    count.c_str(), 12, IM_COL32(164, 192, 204, 255));
  const auto center =
      ImVec2{p.x + dimensions.x - ui::unit(16), p.y + dimensions.y / 2};
  ui::icon(draw, ui::Icon::ChevronDown, center, ui::unit(6),
           IM_COL32(219, 242, 245, 255));
  if (pressed) {
    ImGui::OpenPopup(popup);
  }
  ImGui::SetNextWindowPos({p.x, p.y + dimensions.y + ui::unit(6)},
                          ImGuiCond_Appearing);
  ImGui::SetNextWindowSizeConstraints({dimensions.x, 0},
                                      {dimensions.x, ui::unit(400)});
  ImGui::PushStyleColor(ImGuiCol_PopupBg, {.025f, .055f, .085f, .98f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::size(12, 10));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(0, 6));
  const bool opened = ImGui::BeginPopup(popup);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
  if (opened) {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(0, 6));
    ImGui::PushFont(nullptr, 16);
  }
  return opened;
}

void selectUi::endFilter() {
  ImGui::PopFont();
  ImGui::PopStyleVar();
  ImGui::EndPopup();
}

bool selectUi::filterChoice(const char *label, bool selected) {
  const auto row = ImGui::GetCursorScreenPos();
  const ImVec2 size{ImGui::GetContentRegionAvail().x, ui::target(38)};
  const bool pressed = ImGui::Selectable("##package", selected, 0, size);
  ui::buttonContent(*ImGui::GetWindowDrawList(), row, size, label, 16,
                    selected ? IM_COL32(146, 236, 235, 255)
                             : IM_COL32(219, 242, 245, 255));
  if (selected) {
    ImGui::SetItemDefaultFocus();
  }
  return pressed;
}

void SongSelectStage::drawSongRow(AppState &st, int i) {
  const auto tr = st.settings.texts();
  const auto &song = st.library.songs[visible_[i]];
  ImGui::PushID(i);
  const auto pos = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float height = ui::target(74);
  if (ImGui::InvisibleButton("##song", {width, height}) && song_ != i) {
    song_ = i;
    chart_ = chartForDifficulty(song, selectedDifficulty_);
    loadSelection(st);
  }
  if (scrollToSelection_ && i == song_) {
    ImGui::SetScrollHereY(.5f);
    scrollToSelection_ = false;
  }
  const bool hovered = ImGui::IsItemHovered();
  auto &draw = *ImGui::GetWindowDrawList();
  draw.PushClipRect(pos, {pos.x + width - ui::unit(6), pos.y + height}, true);
  const ImVec2 edge{pos.x + width - ui::unit(6), pos.y + height};
  if (i == song_ || hovered) {
    ui::selectionSurface(draw, pos, edge, IM_COL32(146, 236, 235, 255),
                         i == song_, hovered);
  }
  if (i == song_) {
    draw.AddTriangleFilled({edge.x - ui::unit(15), pos.y + ui::unit(8)},
                           {edge.x - ui::unit(8), pos.y + ui::unit(8)},
                           {edge.x - ui::unit(8), pos.y + ui::unit(15)},
                           IM_COL32(146, 236, 235, 255));
  }
  const auto detail = tr.format(TextId::SongArtistAndBpm, song.author,
                                song.charts[i == song_ ? chart_ : 0].media.bpm);
  const auto y =
      ui::textPairY(song.name, 20, detail, 14, height / (2 * ui::unit(1)), 8);
  draw.AddText(ImGui::GetFont(), ui::unit(20),
               {pos.x + ui::unit(16), pos.y + ui::unit(y[0])},
               IM_COL32(238, 244, 249, 255), song.name.c_str());
  draw.AddText(ImGui::GetFont(), ui::unit(14),
               {pos.x + ui::unit(16), pos.y + ui::unit(y[1])},
               IM_COL32(162, 180, 195, 255), detail.c_str());
  draw.PopClipRect();
  ImGui::PopID();
}

void SongSelectStage::drawSongInformation(const AppState &st,
                                          const SongEntry &song, float width,
                                          float height) {
  const auto tr = st.settings.texts();
  const auto &media = song.charts[chart_].media;
  const int seconds = static_cast<int>(media.duration);
  auto metadata = tr.format(TextId::SongDurationAndBpm, seconds / 60,
                            seconds % 60, media.bpm);
  if (!song.genre.empty()) {
    metadata += "  /  ";
    metadata += song.genre;
  }
  std::string_view packageName = tr(TextId::StandaloneSong);
  if (song.packageIndex) {
    const auto &package = st.library.packages.at(*song.packageIndex);
    packageName = package.name.empty() ? package.id : package.name;
  }
  metadata += "  /  ";
  metadata += packageName;
  selectUi::drawInformation(song.name, song.author, metadata, width, height,
                            ui::unit(difficultyGap + optionRowGap) +
                                ui::target(difficultyHeight) +
                                2 * ui::target(optionHeight));
}

void selectUi::drawInformation(const std::string &name,
                               const std::string &subtitle,
                               const std::string &metadata, float width,
                               float height, float remainingHeight) {
  auto textSize = [&](ImFont *font, float size, const std::string &text,
                      float wrapWidth = 0.f) {
    ImGui::PushFont(font, size);
    const auto measured =
        ImGui::CalcTextSize(text.c_str(), nullptr, false, wrapWidth);
    ImGui::PopFont();
    return measured;
  };
  const auto titleSize = textSize(nullptr, 42, name, width);
  const auto authorSize = textSize(nullptr, 20, subtitle, width);
  const auto metadataSize = textSize(nullptr, 16, metadata, width);
  const float infoHeight = titleSize.y + authorSize.y + metadataSize.y +
                           ui::unit(14) + ImGui::GetStyle().ItemSpacing.y * 5 +
                           ui::unit(informationGap) + remainingHeight;
  const float top = std::max(ui::unit(12), (height - infoHeight) / 2);
  ImGui::SetCursorPos({ui::unit(32), ImGui::GetCursorPosY() + top});
  ImGui::PushTextWrapPos(ui::unit(32) + width);
  ImGui::PushFont(nullptr, 42);
  ImGui::TextUnformatted(name.c_str());
  ImGui::PopFont();
  ImGui::SetCursorPosX(ui::unit(32));
  ImGui::PushFont(nullptr, 20);
  ImGui::PushStyleColor(ImGuiCol_Text, {.83f, .88f, .92f, 1});
  ImGui::TextUnformatted(subtitle.c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::PopTextWrapPos();
  ImGui::SetCursorPosX(ui::unit(32));
  ImGui::PushFont(nullptr, 16);
  ImGui::PushTextWrapPos(ui::unit(32) + width);
  ImGui::TextColored({.82f, .89f, .93f, 1}, "%s", metadata.c_str());
  ImGui::PopTextWrapPos();
  ImGui::PopFont();
  ImGui::Dummy(ui::size(0, informationGap));
}

bool SongSelectStage::drawDifficulties(const SongEntry &song, float width,
                                       Texts tr) {
  bool changed = false;
  const float difficultyY = ImGui::GetCursorPosY();
  const float cardWidth = (width - ui::unit(40)) / 5;
  const float cardHeight = ui::target(difficultyHeight);
  for (std::size_t i = 0; i < difficultyNames.size(); ++i) {
    const auto name = difficultyNames[i];
    ImGui::SetCursorPos(
        {ui::unit(32) + i * (cardWidth + ui::unit(10)), difficultyY});
    const auto chart =
        std::ranges::find(song.charts, name, &ChartRef::difficulty);
    const int index = static_cast<int>(chart - song.charts.begin());
    const int level = chart != song.charts.end() ? chart->level : -1;
    if (ui::difficulty(name, name, level, index == chart_,
                       {cardWidth, cardHeight}, tr)) {
      changed = chart_ != index;
      chart_ = index;
    }
  }
  ImGui::SetCursorPos(
      {ui::unit(32), difficultyY + cardHeight + ui::unit(difficultyGap)});
  return changed;
}

bool selectUi::drawGameOptions(GameOptions &options, float width, bool hasBga,
                               Texts tr, bool rank) {
  ImGui::PushFont(nullptr, 14);
  ImGui::TextColored({.75f, .83f, .88f, 1}, "%s", tr(TextId::GameOptions));
  ImGui::PopFont();
  const float modeWidth = (width - ui::unit(30)) / optionsPerRow;
  const float modeHeight = ui::target(optionHeight);
  const float modeY = ImGui::GetCursorPosY();
  const auto option = [&](int index, const char *id, TextId title,
                          ui::Icon icon, auto &value, const auto &choices) {
    const int row = index / optionsPerRow;
    const int column = index % optionsPerRow;
    ImGui::SetCursorPos({ui::unit(32) + column * (modeWidth + ui::unit(10)),
                         modeY + row * (modeHeight + ui::unit(optionRowGap))});
    return ui::cycleOption(id, tr(title), icon, {modeWidth, modeHeight}, value,
                           choices);
  };
  const std::array toggles{ui::CycleOption{false, tr(TextId::OptionOff)},
                           ui::CycleOption{true, tr(TextId::OptionOn)}};
  const std::array bleedOptions{
      toggles.front(),
      ui::CycleOption{true, tr(TextId::OptionOn), ui::optionWarningAccent}};
  const std::array judgeOptions{
      ui::CycleOption{JudgeMode::Default,
                      tr(judgeModeText(JudgeMode::Default))},
      ui::CycleOption{JudgeMode::Fixed, tr(judgeModeText(JudgeMode::Fixed)),
                      ui::judgeModeAccent(JudgeMode::Fixed)},
      ui::CycleOption{JudgeMode::Strict, tr(judgeModeText(JudgeMode::Strict)),
                      ui::judgeModeAccent(JudgeMode::Strict)},
  };
  const std::array narrowOptions{
      ui::CycleOption{NarrowMode::Off, tr(narrowText(NarrowMode::Off))},
      ui::CycleOption{NarrowMode::Percent75,
                      tr(narrowText(NarrowMode::Percent75))},
      ui::CycleOption{NarrowMode::Percent50,
                      tr(narrowText(NarrowMode::Percent50))},
  };
  const std::array autoOptions{
      ui::CycleOption{AutoMode::Off, tr(TextId::OptionOff)},
      ui::CycleOption{AutoMode::FullAuto, tr(TextId::ModeFullAuto)},
      ui::CycleOption{AutoMode::LeftAuto, tr(TextId::ModeLeftAuto)},
      ui::CycleOption{AutoMode::RightAuto, tr(TextId::ModeRightAuto)},
      ui::CycleOption{AutoMode::LeftRightAuto, tr(TextId::ModeLeftRightAuto)},
  };
  const auto off =
      ui::CycleOption{BackgroundDisplay::Off, tr(TextId::OptionOff)};
  const auto image =
      ui::CycleOption{BackgroundDisplay::Image, tr(TextId::OptionImage)};
  const std::array backgrounds{
      off, ui::CycleOption{BackgroundDisplay::Bga, tr(TextId::OptionBga)},
      image};
  const std::array stillBackgrounds{off, image};
  auto background =
      !hasBga && options.backgroundDisplay == BackgroundDisplay::Bga
          ? BackgroundDisplay::Image
          : options.backgroundDisplay;
  bool optionsChanged =
      hasBga ? option(0, "##backgroundDisplay", TextId::OptionBackground,
                      ui::Icon::Background, background, backgrounds)
             : option(0, "##backgroundDisplay", TextId::OptionBackground,
                      ui::Icon::Background, background, stillBackgrounds);
  if (optionsChanged) {
    options.backgroundDisplay = background;
  }
  if (rank) {
    ImGui::BeginDisabled();
    option(1, "##bleed", TextId::OptionBleed, ui::Icon::Bleed, options.bleed,
           bleedOptions);
    option(2, "##character", TextId::OptionCharacter, ui::Icon::Character,
           options.characterHealth, toggles);
    option(3, "##judge", TextId::OptionJudge, ui::Icon::Settings,
           options.judgeMode, judgeOptions);
    ImGui::EndDisabled();
    return optionsChanged;
  }
  optionsChanged |= option(1, "##mirror", TextId::OptionMirror,
                           ui::Icon::Mirror, options.mirror, toggles);
  optionsChanged |= option(2, "##narrow", TextId::OptionNarrow,
                           ui::Icon::Narrow, options.narrow, narrowOptions);
  optionsChanged |= option(3, "##accel", TextId::OptionAccel, ui::Icon::Accel,
                           options.accel, toggles);
  optionsChanged |=
      option(4, "##character", TextId::OptionCharacter, ui::Icon::Character,
             options.characterHealth, toggles);
  optionsChanged |= option(5, "##bleed", TextId::OptionBleed, ui::Icon::Bleed,
                           options.bleed, bleedOptions);
  optionsChanged |= option(6, "##judge", TextId::OptionJudge,
                           ui::Icon::Settings, options.judgeMode, judgeOptions);
  optionsChanged |= option(7, "##auto", TextId::OptionAuto, ui::Icon::Auto,
                           options.autoplay.mode, autoOptions);
  return optionsChanged;
}

bool SongSelectStage::drawPreview(App &app) {
  auto &st = app.state();
  const auto tr = st.settings.texts();
  bool play = false;
  const auto &song = st.library.songs[visible_[song_]];
  ImGui::BeginChild("##preview", {0, ImGui::GetContentRegionAvail().y});
  const float height = ImGui::GetContentRegionAvail().y;
  const float playHeight = ui::target(60);
  const bool mobile = ui::touchScale > 0;
  const float footerY = height - playHeight - ui::unit(22);
  const float controlsHeight =
      std::max(1.f, footerY - ImGui::GetCursorPosY() - ui::unit(8));
  if (mobile) {
    ImGui::BeginChild("##chartOptions", {0, controlsHeight});
  }
  const float width = ImGui::GetContentRegionAvail().x - ui::unit(64);
  drawSongInformation(st, song, width, controlsHeight);
  if (drawDifficulties(song, width, tr)) {
    loadSelection(st);
  }
  const auto &selectedChart = song.charts[chart_];
  if (bestReplaySong_ != selectedLibraryIndex() || bestReplayChart_ != chart_) {
    bestReplaySong_ = selectedLibraryIndex();
    bestReplayChart_ = chart_;
    replays_.clear();
    try {
      replayChart_ = app.replayChartFor(song, selectedChart);
      replays_ = app.replaysFor(replayChart_);
    } catch (const std::exception &error) {
      dnx::println(stderr, "load replay list: {}", error.what());
      st.replayError = TextId::ReplayReadError;
    }
  }
  if (selectUi::drawGameOptions(st.settings.gameOptions, width,
                                !selectedChart.media.bga.empty(), tr)) {
    app.saveSettings();
  }
  if (mobile) {
    ImGui::EndChild();
  }
  const auto footer = selectUi::previewFooter(footerY, playHeight);
  drawBestReplay(st.render, footerY, playHeight, footer.replayX - ui::unit(44),
                 tr);
  play = selectUi::drawFooter(footer, tr(TextId::Start), true);
  drawReplayMenu(app, footer.popupAnchor);
  if (!ImGui::IsPopupOpen("##replayMenu") && st.replayError) {
    ImGui::SetCursorPos({ui::unit(32), footerY - ui::unit(25)});
    ImGui::TextWrapped("%s", tr(*st.replayError));
  }
  ImGui::EndChild();
  return play;
}

selectUi::PreviewFooter selectUi::previewFooter(float y, float height) {
  const float width = ui::unit(240);
  const float playX = ImGui::GetWindowWidth() - ui::unit(32) - width;
  const auto window = ImGui::GetWindowPos();
  return {y,
          height,
          width,
          playX,
          playX - height - ui::unit(12),
          {window.x + playX + width, window.y + y - ui::unit(8)}};
}

bool selectUi::drawFooter(const PreviewFooter &footer, const char *label,
                          bool available) {
  ImGui::SetCursorPos({footer.replayX, footer.y});
  if (ui::iconButton("##replays", ui::Icon::Replay,
                     {footer.height, footer.height})) {
    ImGui::OpenPopup("##replayMenu");
  }
  ImGui::SetCursorPos({footer.playX, footer.y});
  return ui::playButton({footer.width, footer.height}, label, available);
}

void SongSelectStage::drawBestReplay(Renderer &renderer, float footerY,
                                     float playHeight, float availableWidth,
                                     Texts tr) {
  if (replays_.empty() || availableWidth <= 0) {
    return;
  }
  const auto &summary = replays_.front();
  const auto &best = summary.result;
  selectUi::drawScoreCard(renderer, footerY, playHeight, availableWidth, best.score,
                          std::array{best.perfect, best.good, best.miss},
                          tr, summary.judgeMode, replayGrade_, best.grade, elapsed_);
}

void selectUi::drawScoreCard(Renderer &renderer, float footerY, float playHeight,
                            float availableWidth, int total,
                            const std::optional<std::array<int, 3>> &judgments,
                            Texts tr, JudgeMode judgeMode, GradeBadge &badge,
                            Grade grade, double elapsed) {
  if (availableWidth <= 0) {
    return;
  }

  ImGui::SetCursorPos({ui::unit(32), footerY});
  const auto position = ImGui::GetCursorScreenPos();
  const ImVec2 size{std::min(availableWidth, ui::unit(216)), playHeight};
  if (ImGui::InvisibleButton("##bestReplay", size)) {
    ImGui::OpenPopup("##replayScore");
  }
  const float scale = std::min(1.f, size.x / ui::unit(192));
  const float badgeSize = ui::unit(44 * scale);
  const float centerY = position.y + size.y / 2;
  badge.load(renderer, grade);
  Point center;
  float right;
  if (SDL_RenderCoordinatesFromWindow(renderer.handle(),
                                      position.x + badgeSize / 2, centerY,
                                      &center.x, &center.y) &&
      SDL_RenderCoordinatesFromWindow(renderer.handle(), position.x + badgeSize,
                                      centerY, &right, nullptr)) {
    badge.draw(renderer, center, 2 * (right - center.x), elapsed);
  }
  const auto color = badge.textColor();
  const auto score = std::format("{:07d}", total);
  const float fontSize = 30 * scale;
  const auto bounds = ui::textBounds(score, fontSize, ui::titleFont);
  ImGui::GetWindowDrawList()->AddText(
      ui::titleFont, ui::unit(fontSize),
      {position.x + ui::unit(52 * scale - bounds.left),
       centerY - ui::unit((bounds.top + bounds.bottom) / 2)},
      IM_COL32(color.r, color.g, color.b, color.a), score.c_str());

  ImGui::SetNextWindowPos({position.x, position.y - ui::unit(8)},
                          ImGuiCond_Appearing, {0, 1});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::size(16, 12));
  ImGui::PushStyleColor(ImGuiCol_PopupBg, {.025f, .055f, .085f, .98f});
  if (ImGui::BeginPopup("##replayScore")) {
    ImGui::PushFont(ui::titleFont, 22);
    std::array<std::string, 3> values{"—", "—", "—"};
    if (judgments) {
      std::ranges::transform(*judgments, values.begin(), [](int count) {
        return std::to_string(count);
      });
    }
    float valueWidth = ui::unit(36);
    for (const auto &value : values) {
      valueWidth = std::max(valueWidth, ImGui::CalcTextSize(value.c_str()).x);
    }
    float labelWidth = 0;
    for (const auto &judgment : ui::judgmentStyles) {
      labelWidth =
          std::max(labelWidth, ImGui::CalcTextSize(tr(judgment.label)).x);
    }
    const float right =
        ImGui::GetCursorPosX() + labelWidth + ui::unit(32) + valueWidth;
    for (std::size_t i = 0; i < values.size(); ++i) {
      const auto &judgment = ui::judgmentStyles[i];
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(judgment.color), "%s",
                         tr(judgment.label));
      ImGui::SameLine(right - ImGui::CalcTextSize(values[i].c_str()).x);
      ImGui::TextUnformatted(values[i].c_str());
    }
    if (const auto accent = ui::judgeModeAccent(judgeMode)) {
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(accent), "%s",
                         tr(judgeModeText(judgeMode)));
    }
    ImGui::PopFont();
    ImGui::EndPopup();
  }
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
}

bool selectUi::beginReplayMenu(ImVec2 anchor) {
  const float width = ui::unit(400);
  ImGui::SetNextWindowPos(anchor, ImGuiCond_Appearing, {1, 1});
  ImGui::SetNextWindowSizeConstraints({width, 0},
                                      {width, anchor.y - ui::canvasOrigin.y});
  // ImGui truncates the constrained size before comparing it with the padding.
  const auto padding = ui::size(14, 12);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      {std::round(padding.x), std::round(padding.y)});
  ImGui::PushStyleColor(ImGuiCol_PopupBg, {.025f, .055f, .085f, .98f});
  const bool opened = ImGui::BeginPopup("##replayMenu");
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  return opened;
}

void SongSelectStage::drawReplayMenu(App &app, ImVec2 anchor) {
  const auto tr = app.state().settings.texts();
  if (selectUi::beginReplayMenu(anchor)) {
    ImGui::TextUnformatted(tr(TextId::Replays));
    const auto &error = app.state().replayError;
    if (replays_.empty() && error) {
      ImGui::TextWrapped("%s", tr(*error));
    } else if (replays_.empty()) {
      ImGui::PushStyleColor(ImGuiCol_Text,
                            ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
      ImGui::TextWrapped("%s", tr(TextId::NoReplays));
      ImGui::PopStyleColor();
    } else {
      const auto highScore =
          tr.format(TextId::ReplayHighScore, replays_.front().result.score);
      ImGui::TextDisabled("%s", highScore.c_str());
      for (std::size_t i = 0; i < replays_.size(); ++i) {
        const auto &replay = replays_[i];
        SDL_DateTime date{};
        const auto when =
            SDL_TimeToDateTime(replay.playedAt *
                                   static_cast<SDL_Time>(SDL_NS_PER_MS),
                               &date, true)
                ? std::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}", date.year,
                              date.month, date.day, date.hour, date.minute,
                              date.second)
                : std::string(tr(TextId::UnknownTime));
        const auto label = std::format("{}   {:07d}\n{}",
                                       std::to_underlying(replay.result.grade),
                                       replay.result.score, when);
        ImGui::PushID(static_cast<int>(i));
        const auto position = ImGui::GetCursorScreenPos();
        const bool pressed =
            ImGui::Selectable(label.c_str(), false, 0, {0, ui::target(58)});
        if (const auto accent = ui::judgeModeAccent(replay.judgeMode)) {
          const auto *name = tr(judgeModeText(replay.judgeMode));
          const float x = ImGui::GetItemRectMax().x - ui::unit(12) -
                          ImGui::CalcTextSize(name).x;
          ImGui::GetWindowDrawList()->AddText(
              {x, position.y + ImGui::GetTextLineHeight()}, accent, name);
        }
        ImGui::PopID();
        if (pressed) {
          try {
            if (!app.startReplay(replay.id)) {
              app.state().replayError = TextId::ReplayUnavailable;
            }
          } catch (const std::exception &error) {
            dnx::println(stderr, "load replay: {}", error.what());
            app.state().replayError = TextId::ReplayReadError;
          }
          break;
        }
      }
    }
    ImGui::EndPopup();
  }
}

} // namespace dnx

#include <algorithm>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <dnx/app.h>
#include <dnx/content_order.h>
#include <dnx/platform.h>
#include <dnx/stage_packages.h>

namespace dnx {
namespace {
ui::PackagesLabels labelsFor(Texts tr) {
  ui::PackagesLabels labels;
  labels.title = tr(TextId::ContentManagement);
  labels.packagesTab = tr(TextId::MusicPackagesSection);
  labels.singlesTab = tr(TextId::StandaloneSongs);
  labels.themesTab = tr(TextId::ThemesTab);
  labels.packagesSection = tr(TextId::MusicPackagesSection);
  labels.standaloneSection = tr(TextId::StandaloneSongsSection);
  labels.themesSection = tr(TextId::ThemesSection);
  labels.emptyPackages = tr(TextId::NoPackagesInstalled);
  labels.emptyStandalone = tr(TextId::NoStandaloneSongs);
  labels.emptyThemes = tr(TextId::NoThemesInstalled);
  labels.importMusic = tr(TextId::ImportMusic);
  labels.importTheme = tr(TextId::ImportTheme);
  labels.importing = tr(TextId::Importing);
  labels.resetOrder = tr(TextId::ResetOrder);
  labels.hint = tr(TextId::DragToReorderHint);
  labels.themesHint = tr(TextId::ThemePriorityHint);
  return labels;
}

std::vector<std::size_t> orderedStandaloneSongIndices(const Library &library,
                                                      const ViewerSettings &s) {
  std::vector<std::size_t> indices;
  for (std::size_t i = 0; i < library.songs.size(); ++i) {
    if (!library.songs[i].packageIndex) {
      indices.push_back(i);
    }
  }
  std::unordered_map<std::string_view, std::size_t> rank;
  rank.reserve(s.standaloneSongOrder.size());
  for (std::size_t i = 0; i < s.standaloneSongOrder.size(); ++i) {
    rank.try_emplace(s.standaloneSongOrder[i], i);
  }
  const auto pos = [&](const SongEntry &entry) {
    const auto it = rank.find(entry.resourceRoot.path());
    return it == rank.end() ? s.standaloneSongOrder.size() : it->second;
  };
  std::ranges::stable_sort(indices, [&](std::size_t a, std::size_t b) {
    const auto &sa = library.songs[a];
    const auto &sb = library.songs[b];
    const auto pa = pos(sa);
    const auto pb = pos(sb);
    if (pa != pb) {
      return pa < pb;
    }
    const int names = platform::compareUtf8IgnoreCase(sa.name, sb.name);
    if (names != 0) {
      return names < 0;
    }
    if (sa.id != sb.id) {
      return sa.id < sb.id;
    }
    return sa.resourceRoot.path() < sb.resourceRoot.path();
  });
  return indices;
}

std::string packageSubtitle(const MusicPackage &pkg, std::size_t songCount,
                            std::size_t rankCount, Texts tr) {
  std::string text;
  const auto append = [&](std::string_view part) {
    if (part.empty()) {
      return;
    }
    if (!text.empty()) {
      text += "  ·  ";
    }
    text += part;
  };
  append(pkg.author);
  if (pkg.version > 0) {
    append("v" + std::to_string(pkg.version));
  }
  if (songCount > 0 || rankCount == 0) {
    append(tr.format(TextId::SongCount, songCount));
  }
  if (rankCount > 0) {
    append(tr.format(TextId::RankCount, rankCount));
  }
  return text;
}

std::string themeSubtitle(const Theme &entry) {
  std::string text;
  const auto append = [&](std::string_view part) {
    if (part.empty()) {
      return;
    }
    if (!text.empty()) {
      text += "  ·  ";
    }
    text += part;
  };
  append(entry.author);
  if (entry.version > 0) {
    append("v" + std::to_string(entry.version));
  }
  return text.empty() ? entry.id : text;
}

void syncEnabledThemesOrder(std::vector<std::string> &enabled,
                            const std::vector<std::string> &priorityOrder) {
  std::vector<std::string> next;
  next.reserve(enabled.size());
  for (const auto &id : priorityOrder) {
    if (std::ranges::find(enabled, id) != enabled.end()) {
      next.push_back(id);
    }
  }
  enabled = std::move(next);
}
} // namespace

void PackagesStage::enter(App &app, UiAssets &assets, ui::PackagesTab tab) {
  tab_ = tab;
  context_.mount(page_);
  theme_.clear();
  language_.reset();
  dirty_ = true;
  prepare(app, assets);
}

void PackagesStage::prepare(App &app, UiAssets &assets) {
  const auto &state = app.state();
  const auto &s = state.settings;
  const auto &currentThemeId = state.theme().id;
  if (theme_ != currentThemeId ||
      !context_.style().font(ui::TextSize::Body).valid()) {
    context_.setStyle(assets.menuStyle());
    theme_ = currentThemeId;
    dirty_ = true;
  }
  const auto tr = s.texts();
  if (language_ != s.language) {
    page_.setLabels(labelsFor(tr));
    language_ = s.language;
    dirty_ = true;
  }
  const bool importing = app.contentPending();
  if (!dirty_ && importing_ == importing) {
    return;
  }
  importing_ = importing;
  dirty_ = false;

  ui::PackagesView view;
  view.tab = tab_;
  view.importing = importing;
  view.canResetOrder = tab_ == ui::PackagesTab::Themes ? !s.themeOrder.empty()
                       : tab_ == ui::PackagesTab::Singles
                           ? !s.standaloneSongOrder.empty()
                           : !s.packageOrder.empty();

  const auto pkgCount = state.library.packages.size();
  std::vector<std::size_t> songsPerPkg(pkgCount, 0);
  std::vector<std::size_t> ranksPerPkg(pkgCount, 0);
  for (const auto &song : state.library.songs) {
    if (song.packageIndex && *song.packageIndex < pkgCount) {
      ++songsPerPkg[*song.packageIndex];
    }
  }
  for (const auto &rank : state.library.ranks) {
    if (rank.packageIndex < pkgCount) {
      ++ranksPerPkg[rank.packageIndex];
    }
  }

  packageIds_.clear();
  const auto pkgOrder = orderedIndices(
      std::span<const MusicPackage>(state.library.packages), s.packageOrder,
      [](const MusicPackage &pkg) -> std::string_view { return pkg.id; });
  view.packages.reserve(pkgOrder.size());
  packageIds_.reserve(pkgOrder.size());
  for (const auto index : pkgOrder) {
    const auto &pkg = state.library.packages[index];
    packageIds_.push_back(pkg.id);
    view.packages.push_back({
        .id = pkg.id,
        .title = pkg.name.empty() ? pkg.id : pkg.name,
        .subtitle =
            packageSubtitle(pkg, songsPerPkg[index], ranksPerPkg[index], tr),
        .badge = pkg.builtIn ? tr(TextId::BuiltInSongs) : "",
        .active = false,
        .deletable = !pkg.builtIn,
        .toggleable = false,
        .lockedToggle = false,
        .pinned = false,
    });
  }

  standaloneIds_.clear();
  const auto singleOrder = orderedStandaloneSongIndices(state.library, s);
  view.standaloneSongs.reserve(singleOrder.size());
  standaloneIds_.reserve(singleOrder.size());
  for (const auto index : singleOrder) {
    const auto &song = state.library.songs[index];
    const auto key = song.resourceRoot.path();
    standaloneIds_.push_back(key);
    view.standaloneSongs.push_back({
        .id = key,
        .title = song.name.empty() ? song.id : song.name,
        .subtitle = song.author,
        .badge = "",
        .active = false,
        .deletable = true,
        .toggleable = false,
        .lockedToggle = false,
        .pinned = false,
    });
  }

  // External themes ordered by priority (top overrides bottom); built-in
  // default theme is always pinned at the bottom and cannot be disabled.
  themeIds_.clear();
  std::vector<const Theme *> externals;
  const Theme *builtInTheme = nullptr;
  for (const auto &entry : state.themes.entries) {
    if (entry.id == defaultThemeId) {
      builtInTheme = &entry;
    } else {
      externals.push_back(&entry);
    }
  }
  const auto extOrder = orderedIndices(
      std::span<const Theme *const>(externals), s.themeOrder,
      [](const Theme *entry) -> std::string_view { return entry->id; });
  view.themes.reserve(externals.size() + (builtInTheme ? 1u : 0u));
  themeIds_.reserve(externals.size());
  for (const auto index : extOrder) {
    const auto &entry = *externals[index];
    const bool enabled =
        std::ranges::find(s.enabledThemes, entry.id) != s.enabledThemes.end();
    themeIds_.push_back(entry.id);
    view.themes.push_back({
        .id = entry.id,
        .title = entry.name.empty() ? entry.id : entry.name,
        .subtitle = themeSubtitle(entry),
        .badge = "",
        .active = enabled,
        .deletable = true,
        .toggleable = true,
        .lockedToggle = false,
        .pinned = false,
    });
  }
  if (builtInTheme) {
    view.themes.push_back({
        .id = builtInTheme->id,
        .title = tr(TextId::DefaultTheme),
        .subtitle = themeSubtitle(*builtInTheme),
        .badge = tr(TextId::BuiltInSongs),
        .active = true,
        .deletable = false,
        .toggleable = false,
        .lockedToggle = true,
        .pinned = true,
    });
  }

  page_.update(view);
}

void PackagesStage::apply(App &app, AppState &state) {
  for (const auto &action : page_.takeActions()) {
    if (const auto *sw = std::get_if<ui::SwitchPackagesTab>(&action)) {
      if (tab_ != sw->tab) {
        tab_ = sw->tab;
        dirty_ = true;
      }
    } else if (const auto *mv = std::get_if<ui::MovePackage>(&action)) {
      std::vector<std::string> *target = nullptr;
      std::vector<std::string> ids;
      switch (mv->section) {
      case ui::PackageSection::Packages:
        target = &state.settings.packageOrder;
        ids = packageIds_;
        break;
      case ui::PackageSection::StandaloneSongs:
        target = &state.settings.standaloneSongOrder;
        ids = standaloneIds_;
        break;
      case ui::PackageSection::Themes:
        target = &state.settings.themeOrder;
        ids = themeIds_;
        break;
      }
      if (target && moveOrder(ids, mv->from, mv->to)) {
        *target = std::move(ids);
        if (mv->section == ui::PackageSection::Themes) {
          syncEnabledThemesOrder(state.settings.enabledThemes,
                                 state.settings.themeOrder);
          app.saveSettings();
          app.onThemeStackChanged();
        } else {
          app.saveSettings();
          app.onContentOrderChanged();
        }
        dirty_ = true;
      }
    } else if (const auto *tog = std::get_if<ui::TogglePackage>(&action)) {
      if (tog->section == ui::PackageSection::Themes &&
          tog->id != defaultThemeId) {
        auto &enabled = state.settings.enabledThemes;
        if (tog->enabled) {
          if (std::ranges::find(enabled, tog->id) == enabled.end()) {
            enabled.push_back(tog->id);
          }
          syncEnabledThemesOrder(enabled, themeIds_);
        } else {
          std::erase(enabled, tog->id);
        }
        app.saveSettings();
        app.onThemeStackChanged();
        dirty_ = true;
      }
    } else if (const auto *rm = std::get_if<ui::RemovePackage>(&action)) {
      switch (rm->section) {
      case ui::PackageSection::Packages:
        app.requestDeleteMusic(rm->id);
        break;
      case ui::PackageSection::StandaloneSongs:
        app.requestDeleteSong(rm->id);
        break;
      case ui::PackageSection::Themes:
        app.requestDeleteTheme(rm->id);
        break;
      }
    } else {
      switch (std::get<ui::PackagesCommand>(action)) {
      case ui::PackagesCommand::Close:
        app.closePackages();
        return;
      case ui::PackagesCommand::Import:
        if (tab_ == ui::PackagesTab::Themes) {
          app.openThemeImport();
        } else {
          app.openMusicImport();
        }
        dirty_ = true;
        break;
      case ui::PackagesCommand::ResetOrder:
        if (tab_ == ui::PackagesTab::Themes) {
          state.settings.themeOrder.clear();
          std::vector<std::string> defaultExt;
          for (const auto &entry : state.themes.entries) {
            if (entry.id != defaultThemeId) {
              defaultExt.push_back(entry.id);
            }
          }
          syncEnabledThemesOrder(state.settings.enabledThemes, defaultExt);
          app.saveSettings();
          app.onThemeStackChanged();
        } else if (tab_ == ui::PackagesTab::Singles) {
          state.settings.standaloneSongOrder.clear();
          app.saveSettings();
          app.onContentOrderChanged();
        } else {
          state.settings.packageOrder.clear();
          app.saveSettings();
          app.onContentOrderChanged();
        }
        dirty_ = true;
        break;
      }
    }
  }
}

void PackagesStage::cancel(App &app, AppState &state) {
  context_.cancel();
  context_.closePopup();
  context_.hover({-1, -1});
  apply(app, state);
}
} // namespace dnx

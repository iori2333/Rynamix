#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include <dnx/ui/dialog.h>
#include <dnx/ui/layout.h>

namespace dnx::ui {
enum class PackagesTab { Packages, Singles, Themes };

enum class PackageSection { Packages, StandaloneSongs, Themes };

struct PackageEntry {
  std::string id;
  std::string title;
  std::string subtitle;
  std::string badge;
  bool active = false;
  bool deletable = false;
  bool toggleable = false;
  bool lockedToggle = false;
  bool pinned = false;
};

struct PackagesLabels {
  std::string title;
  std::string packagesTab;
  std::string singlesTab;
  std::string themesTab;
  std::string packagesSection;
  std::string standaloneSection;
  std::string themesSection;
  std::string emptyPackages;
  std::string emptyStandalone;
  std::string emptyThemes;
  std::string importMusic;
  std::string importTheme;
  std::string importing;
  std::string resetOrder;
  std::string hint;
  std::string themesHint;
};

struct PackagesView {
  PackagesTab tab = PackagesTab::Packages;
  std::vector<PackageEntry> packages;
  std::vector<PackageEntry> standaloneSongs;
  std::vector<PackageEntry> themes;
  bool importing = false;
  bool canResetOrder = false;
};

struct SwitchPackagesTab {
  PackagesTab tab;
};

struct MovePackage {
  PackageSection section;
  std::size_t from;
  std::size_t to;
};

struct TogglePackage {
  PackageSection section;
  std::string id;
  bool enabled;
};

struct RemovePackage {
  PackageSection section;
  std::string id;
};

enum class PackagesCommand { Close, Import, ResetOrder };

using PackagesAction =
    std::variant<SwitchPackagesTab, MovePackage, TogglePackage, RemovePackage,
                 PackagesCommand>;

class PackagesPage final : public Page {
public:
  PackagesPage();
  ~PackagesPage() override;
  void setLabels(const PackagesLabels &labels);
  void update(const PackagesView &view);
  auto takeActions() { return actions_.take(); }
  Dialog &dialog();

private:
  struct Impl;
  void tick(float seconds) override;
  ActionQueue<PackagesAction> actions_;
  std::unique_ptr<Impl> data_;
};
} // namespace dnx::ui

#include <utility>

#include <dnx/music_package.h>
#include <dnx/platform.h>
#include <dnx/print.h>
#include <dnx/stage_startup.h>

namespace dnx {

StartupContent loadStartupContent(const ResourceId &index,
                                  const std::filesystem::path &packages) {
  StartupContent content;
  content.library = loadLibrary(index, &content.errors);
  try {
    loadMusicPackages(content.library,
                      platform::discoverMusicPackages(packages),
                      &content.errors);
  } catch (const std::filesystem::filesystem_error &error) {
    content.errors.push_back({"music-packages", error.what()});
  }
  for (const auto &error : content.errors) {
    dnx::println(stderr, "load {}: {}", error.source, error.reason);
  }
  return content;
}

void StartupStage::begin(Texture logo, std::optional<AnimationAsset> scene,
                         Color background, Texts tr, const ResourceId &index,
                         const std::filesystem::path &packages) {
  logo_ = std::move(logo);
  scene_ = std::move(scene);
  page_.setContent(logo_.view(), tr(TextId::Loading), tr(TextId::TapToStart),
                   tr.format(TextId::Version, RDNX_VERSION),
                   scene_ ? &scene_->composition() : nullptr, tint(background));
  index_ = index;
  packages_ = packages;
  tr_ = tr;
  activated_ = false;
  load();
}

void StartupStage::load() {
  pending_.reset();
  loading_.start([index = index_, packages = packages_] {
    return loadStartupContent(index, packages);
  });
}

std::optional<StartupContent> StartupStage::poll() {
  auto &dialog = page_.dialog();

  if (const auto choice = dialog.takeChoice()) {
    if (*choice == ui::Dialog::Choice::Secondary) {
      load();
      return {};
    }
    activated_ = true;
    return std::exchange(pending_, std::nullopt);
  }

  if (!loading_.valid() || !loading_.ready()) {
    return {};
  }

  try {
    pending_ = loading_.get();
  } catch (const std::exception &error) {
    pending_.emplace();
    pending_->errors.push_back({index_.path(), error.what()});
  }

  if (pending_->errors.empty()) {
    return std::exchange(pending_, std::nullopt);
  }

  std::string message;

  if (pending_->library.songs.empty()) {
    message = tr_(TextId::NoSongsAvailable);
  }

  for (const auto &error : pending_->errors) {
    if (!message.empty()) {
      message += "\n\n";
    }
    message += error.source + "\n" + error.reason;
  }

  dialog.show(tr_(TextId::PackageLoadError), message,
              tr_(TextId::SkipFailedPackages), tr_(TextId::Retry), true);
  return {};
}

} // namespace dnx

#include "dnx/stage_startup.h"
#include "dnx/music_package.h"
#include "dnx/platform.h"
#include "dnx/print.h"
#include <chrono>
#include <utility>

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
  for (const auto &error : content.errors)
    dnx::println(stderr, "load {}: {}", error.source, error.reason);
  return content;
}

void StartupStage::begin(Texture logo, Texts tr, const ResourceId &index,
                         const std::filesystem::path &packages) {
  logo_ = std::move(logo);
  page_.setContent(logo_.view(), tr(TextId::Loading), tr(TextId::TapToStart));
  index_ = index;
  packages_ = packages;
  tr_ = tr;
  load();
}

void StartupStage::load() {
  pending_.reset();
  loading_ =
      std::async(std::launch::async, loadStartupContent, index_, packages_);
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
  if (!loading_.valid() ||
      loading_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return {};

  try {
    pending_ = loading_.get();
  } catch (const std::exception &error) {
    pending_.emplace();
    pending_->errors.push_back({index_.path(), error.what()});
  }
  const bool playable = !pending_->library.songs.empty();
  if (playable && pending_->errors.empty())
    return std::exchange(pending_, std::nullopt);

  std::string message;
  if (!playable)
    message = tr_(TextId::NoSongsAvailable);
  for (const auto &error : pending_->errors) {
    if (!message.empty())
      message += "\n\n";
    message += error.source + "\n" + error.reason;
  }
  dialog.show(tr_(TextId::PackageLoadError), message,
              tr_(TextId::SkipFailedPackages), tr_(TextId::Retry), playable);
  return {};
}

} // namespace dnx

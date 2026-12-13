#include "dnx/stage_startup.h"
#include "dnx/music_package.h"
#include "dnx/platform.h"
#include <chrono>
#include <utility>

namespace dnx {

StartupContent loadStartupContent(const ResourceId &index,
                                  const std::filesystem::path &packages) {
  StartupContent content;
  content.library = loadLibrary(index);
  loadMusicPackages(content.library, platform::discoverMusicPackages(packages));
  return content;
}

void StartupStage::begin(Texture logo, Texts tr, const ResourceId &index,
                         const std::filesystem::path &packages) {
  logo_ = std::move(logo);
  page_.setContent(logo_.view(), tr(TextId::Loading), tr(TextId::TapToStart));
  loading_ =
      std::async(std::launch::async, loadStartupContent, index, packages);
}

bool StartupStage::ready() const {
  return loading_.valid() && loading_.wait_for(std::chrono::seconds(0)) ==
                                 std::future_status::ready;
}

StartupContent StartupStage::takeContent() { return loading_.get(); }

} // namespace dnx

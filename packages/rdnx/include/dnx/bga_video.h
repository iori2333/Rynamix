#pragma once

#include <memory>
#include <optional>

#include <dnx/render/device.h>
#include <dnx/render/video_player.h>
#include <dnx/resources.h>
#include <dnx/video_decoder.h>

namespace dnx {
struct BgaSource {
  ResourceId path;
  std::optional<render::VideoLoop> loop;
  bool operator==(const BgaSource &) const = default;
};

class BgaVideo {
public:
  using OpenDecoder = decltype(&platform::openHardwareVideo);

  explicit BgaVideo(OpenDecoder open = platform::openHardwareVideo)
      : open_(open) {}

  void setSource(const BgaSource &source, render::Device *device = nullptr);
  void freeze() { player_.freeze(); }
  render::Texture takeFrame() { return player_.takeFrame(); }
  void clear();
  const render::Texture &frame(std::optional<double> seconds);
  bool awaitingFirstFrame() const { return player_.awaitingFirstFrame(); }

private:
  OpenDecoder open_;
  BgaSource source_;
  render::VideoPlayer player_;
};
} // namespace dnx

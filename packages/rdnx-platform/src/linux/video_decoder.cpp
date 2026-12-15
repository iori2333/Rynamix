#include <stdexcept>

#include <dnx/video_decoder.h>

namespace dnx::platform {
std::unique_ptr<VideoDecoder> openHardwareVideo(const std::filesystem::path &,
                                                VideoFormat) {
  throw std::runtime_error(
      "System BGA decoding is unavailable on this platform");
}
} // namespace dnx::platform

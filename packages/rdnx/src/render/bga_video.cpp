#include <array>
#include <format>
#include <fstream>
#include <stdexcept>
#include <utility>

#include <dnx/bga_video.h>
#include <dnx/platform.h>
#include <dnx/print.h>

namespace dnx {
namespace {
std::string_view videoSuffix(std::string_view path) {
  const auto name = path.substr(path.rfind('/') + 1);
  const auto dot = name.rfind('.');
  return dot != std::string_view::npos && dot != 0 && dot + 1 < name.size()
             ? name.substr(dot)
             : std::string_view{};
}

class VideoFile {
public:
  ~VideoFile() { clear(); }

  void clear() {
    if (!path.empty()) {
      std::error_code error;
      std::filesystem::remove(path, error);
      path.clear();
    }
  }

  bool copy(const ResourceId &id, const std::atomic_bool &stopping) {
    static std::atomic_uint64_t serial = 0;
    auto input = resources().open(id);
    path = platform::settingsFile().parent_path() /
           std::format("video-{}-{}{}", platform::ticks().count(),
                       serial.fetch_add(1, std::memory_order_relaxed),
                       videoSuffix(id.path()));
    std::ofstream output(path, std::ios::binary);
    std::array<char, 64 * 1024> buffer;
    while (!stopping.load()) {
      const auto count = input.read(std::as_writable_bytes(std::span(buffer)));
      output.write(buffer.data(), static_cast<std::streamsize>(count));
      if (!output) {
        throw std::runtime_error("Could not write the BGA cache file");
      }
      if (count < buffer.size()) {
        output.close();
        if (!output) {
          throw std::runtime_error("Could not close the BGA cache file");
        }
        return true;
      }
    }
    return false;
  }

  std::filesystem::path path;
};

struct DecodedFrame final : platform::VideoFrame {
  explicit DecodedFrame(render::VideoFrame &output) : buffer(output) {}
  render::VideoFrame &buffer;

  std::uint8_t *mapPixels(int width, int height, int stride,
                          platform::VideoFormat format) override {
    if (format != platform::VideoFormat::NV12 &&
        format != platform::VideoFormat::P010) {
      throw std::invalid_argument("Unsupported video frame format");
    }
    const auto planes = buffer.map(width, height, stride,
                                   format == platform::VideoFormat::P010
                                       ? render::VideoFormat::P010
                                       : render::VideoFormat::NV12);
    pitch = stride;
    uvOffset = planes.uvOffset;
    return planes.pixels;
  }

  void unmapPixels() override { buffer.unmap(); }

  bool attachExternalBuffer(void *handle, int width, int height,
                            std::shared_ptr<void> owner) override {
    buffer.attachExternal({handle, width, height, std::move(owner)});
    return true;
  }
};

class BgaDecoder final : public render::VideoDecoder {
public:
  BgaDecoder(const ResourceId &path, BgaVideo::OpenDecoder open,
             const std::atomic_bool &stopping,
             platform::VideoFormat preferred) {
    if (!file_.copy(path, stopping) ||
        !(decoder_ = open(file_.path, preferred))) {
      throw std::runtime_error("Could not open BGA decoder");
    }
  }

  double duration() const override { return decoder_->duration(); }
  void seek(double seconds) override { decoder_->seek(seconds); }

  render::VideoRead read(render::VideoFrame &buffer, double &seconds,
                         render::VideoRange range) override {
    DecodedFrame frame(buffer);
    const auto result = decoder_->read(frame, {range.first, range.end});
    seconds = frame.seconds;
    switch (result) {
    case platform::VideoRead::Frame:
      return render::VideoRead::Frame;
    case platform::VideoRead::Discarded:
      return render::VideoRead::Discarded;
    case platform::VideoRead::End:
      return render::VideoRead::End;
    }
    std::unreachable();
  }

private:
  VideoFile file_;
  std::unique_ptr<platform::VideoDecoder> decoder_;
};
} // namespace

void BgaVideo::clear() {
  player_.close();
  source_ = {};
}

void BgaVideo::setSource(const BgaSource &source, render::Device *device) {
  if (source == source_) {
    return;
  }
  if (source.path.empty()) {
    clear();
    return;
  }
  if (!device) {
    throw std::invalid_argument("BGA playback requires a render device");
  }
  const auto preferred =
      device->supportsVideoFormat(render::VideoFormat::External)
          ? platform::VideoFormat::External
      : device->supportsVideoFormat(render::VideoFormat::P010)
          ? platform::VideoFormat::P010
          : platform::VideoFormat::NV12;
  player_.open(*device, {[path = source.path, open = open_,
                          preferred](const std::atomic_bool &stopping) {
                           return std::make_unique<BgaDecoder>(
                               path, open, stopping, preferred);
                         },
                         source.loop});
  source_ = source;
}

const render::Texture &BgaVideo::frame(std::optional<double> seconds) {
  const auto &frame = player_.frame(seconds);
  if (const auto error = player_.takeError(); !error.empty()) {
    dnx::println(stderr, "BGA {}: {}", source_.path.path(), error);
  }
  return frame;
}
} // namespace dnx

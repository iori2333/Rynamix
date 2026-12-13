#pragma once

#include <atomic>
#include <functional>
#include <limits>
#include <optional>
#include <string>

#include <dnx/render/texture.h>
#include <dnx/render/video.h>

namespace dnx::render {
class Device;

struct VideoRange {
  double first = -std::numeric_limits<double>::infinity();
  double end = std::numeric_limits<double>::infinity();
};

enum class VideoRead { End, Discarded, Frame };

// All decoder operations, including opening and destruction, run on the worker.
class VideoDecoder {
public:
  virtual ~VideoDecoder() = default;
  virtual double duration() const = 0;
  virtual void seek(double seconds) = 0;
  virtual VideoRead read(VideoFrame &frame, double &seconds,
                         VideoRange range) = 0;
};

struct VideoSource {
  std::function<std::unique_ptr<VideoDecoder>(const std::atomic_bool &stopping)>
      open;
  std::optional<VideoLoop> loop;
};

class VideoPlayer {
public:
  VideoPlayer();
  ~VideoPlayer();
  void open(Device &device, VideoSource source);
  void close();
  void freeze();
  Texture takeFrame();
  const Texture &frame(std::optional<double> seconds);
  bool awaitingFirstFrame() const;
  std::string takeError();

private:
  struct Worker;
  std::unique_ptr<Worker> worker_;
  std::shared_ptr<const VideoSource> source_;
  Device *device_ = nullptr;
  Texture texture_;
};
} // namespace dnx::render

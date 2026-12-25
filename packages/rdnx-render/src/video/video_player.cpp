#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

#include <dnx/render/device.h>
#include <dnx/render/video_player.h>

namespace dnx::render {
namespace {
constexpr std::size_t bufferedFrames = 5;
constexpr double timestampTolerance = .00001;

struct DecodedFrame {
  VideoFrame buffer;
  double seconds = 0;
};

class VideoStream {
public:
  VideoStream(const VideoSource &source, const std::atomic_bool &stopping)
      : decoder_(source.open(stopping)), loop_(source.loop) {
    if (!decoder_) {
      throw std::runtime_error("Could not open video decoder");
    }
    if (loop_ && decoder_->duration() > 0 &&
        loop_->end > decoder_->duration() + .002) {
      throw std::invalid_argument("Video loop exceeds duration");
    }
  }

  void seek(double seconds) {
    offset_ = 0;
    first_ = 0;
    if (loop_ && seconds >= loop_->end) {
      const double length = loop_->end - loop_->start;
      const double phase = std::fmod(seconds - loop_->end, length);
      first_ = loop_->start;
      offset_ = seconds - (first_ + phase);
    }
    double target = seconds - offset_;
    if (const double duration = decoder_->duration(); duration > 0) {
      target = std::min(target, std::max(0.0, duration - timestampTolerance));
    }
    decoder_->seek(target);
  }

  bool read(DecodedFrame &frame, double target, bool canDrop,
            const std::atomic_bool &stopping) {
    bool rewound = false;

    while (!stopping.load()) {
      VideoRange range;
      range.first = first_ - timestampTolerance;

      if (loop_) {
        range.end = loop_->end - timestampTolerance;
      }

      const double end = loop_ ? loop_->end : decoder_->duration();

      // The gap from the final sample to EOF can exceed the catch-up window.
      // After a seek past the end, decode through EOF and keep the last frame.
      if (canDrop && target - offset_ < end) {
        range.first = std::max(range.first, target - offset_ - .12);
      }

      const auto result = decoder_->read(frame.buffer, frame.seconds, range);

      if (result == VideoRead::Frame) {
        frame.seconds = std::max(first_, frame.seconds) + offset_;
        return true;
      }

      const bool eos = result == VideoRead::End;

      if (loop_ && (eos || frame.seconds >= range.end)) {
        if (rewound) {
          break;
        }
        rewound = true;
        first_ = loop_->start;
        offset_ += loop_->end - first_;
        // Platform seeks can round to milliseconds. Land on the loop keyframe.
        decoder_->seek(std::min(first_ + .001, (first_ + loop_->end) / 2));
      } else if (eos) {
        break;
      }
    }

    return false;
  }

private:
  std::unique_ptr<VideoDecoder> decoder_;
  std::optional<VideoLoop> loop_;
  double offset_ = 0, first_ = 0;
};

} // namespace

struct VideoPlayer::Worker {
  struct Request {
    std::shared_ptr<const VideoSource> media;
    double seconds = 0;
    std::uint64_t source = 0, seek = 0;
  } request;

  std::mutex mutex;
  std::condition_variable changed;
  std::deque<DecodedFrame> ready;
  std::array<DecodedFrame, bufferedFrames + 2> spare;
  std::size_t spareCount = 0;
  std::size_t maxBufferedFrames = bufferedFrames;
  bool failed = false;
  std::string errorMessage;
  std::atomic_bool stopping{false};
  std::thread thread{[this] { run(); }};

  ~Worker() {
    {
      std::lock_guard lock(mutex);
      stopping = true;
    }
    changed.notify_one();
    thread.join();
  }

  void recycle(DecodedFrame frame) {
    frame.buffer.recycle();
    if (spareCount < spare.size()) {
      spare[spareCount++] = std::move(frame);
    }
  }

  void recycleReady() {
    while (!ready.empty()) {
      recycle(std::move(ready.front()));
      ready.pop_front();
    }
  }

  void clearFrames() {
    ready.clear();
    while (spareCount) {
      spare[--spareCount] = {};
    }
  }

  // One slot for each queued frame plus decoding and uploading in flight.
  void prepareFrames(render::Device &device) {
    // External hardware buffer pools are smaller than staging rings and upload
    // in place, so bound decode-ahead to avoid exhausting the surface queue.
    maxBufferedFrames =
        device.supportsVideoFormat(VideoFormat::External) ? 2 : bufferedFrames;
    for (auto &frame : spare) {
      frame.buffer = device.createVideoFrame();
    }
    spareCount = spare.size();
  }

  void run() {
    std::optional<VideoStream> stream;
    Request previous;
    bool exhausted = false, readable = false;

    while (!stopping.load()) {
      Request current;
      DecodedFrame frame;
      {
        std::unique_lock lock(mutex);
        changed.wait(lock, [&] {
          return stopping.load() || request.source != previous.source ||
                 request.seek != previous.seek ||
                 (stream && !exhausted && ready.size() < maxBufferedFrames);
        });
        if (stopping.load()) {
          break;
        }
        current = request;
        if (spareCount) {
          frame = std::move(spare[--spareCount]);
        }
      }
      const bool sourceChanged = previous.source != current.source;
      const bool seeked = previous.seek != current.seek;
      previous = current;

      try {
        if (sourceChanged) {
          stream.reset();
          exhausted = readable = false;
          if (current.media) {
            stream.emplace(*current.media, stopping);
          }
        }

        if (!stream) {
          continue;
        }

        if (seeked || (sourceChanged && current.seconds > 0)) {
          stream->seek(current.seconds);
          exhausted = false;
        }

        // Decode ahead on the audio timeline, including across a loop boundary.
        const bool decoded =
            stream->read(frame, current.seconds, readable, stopping);

        if (!decoded && !readable && !stopping.load()) {
          throw std::runtime_error("Video contains no readable frames");
        }

        exhausted = !decoded;
        readable |= decoded;
        std::lock_guard lock(mutex);

        if (request.source == current.source && request.seek == current.seek) {
          // When catching up after a seek, keep only the latest overdue frame.
          if (!decoded) {
            recycle(std::move(frame));
          } else if (!ready.empty() && frame.seconds <= request.seconds &&
                     ready.back().seconds <= request.seconds) {
            std::swap(ready.back(), frame);
            recycle(std::move(frame));
          } else {
            ready.push_back(std::move(frame));
          }
        } else if (request.source == current.source) {
          recycle(std::move(frame));
        }
      } catch (const std::exception &error) {
        stream.reset();
        std::lock_guard lock(mutex);
        if (request.source == current.source) {
          clearFrames();
          failed = true;
          errorMessage = error.what();
        }
      }
    }
  }
};

VideoPlayer::VideoPlayer() = default;
VideoPlayer::~VideoPlayer() = default;
Texture VideoPlayer::takeFrame() { return std::exchange(texture_, {}); }

void VideoPlayer::close() {
  worker_.reset();
  source_.reset();
  texture_ = {};
  device_ = nullptr;
}

void VideoPlayer::open(Device &device, VideoSource source) {
  if (!source.open || (source.loop && !(source.loop->start >= 0 &&
                                        source.loop->start < source.loop->end &&
                                        std::isfinite(source.loop->end)))) {
    throw std::invalid_argument("Invalid video source");
  }

  if (device_ && device_ != &device) {
    close();
  }

  device_ = &device;
  source_ = std::make_shared<VideoSource>(std::move(source));
  texture_ = {};

  if (!worker_) {
    worker_ = std::make_unique<Worker>();
  }

  {
    std::lock_guard lock(worker_->mutex);
    worker_->request.media = source_;
    worker_->request.seconds = 0;
    ++worker_->request.source;
    worker_->clearFrames();
    worker_->prepareFrames(device);
    worker_->failed = false;
    worker_->errorMessage.clear();
  }
  worker_->changed.notify_one();
}

std::string VideoPlayer::takeError() {
  if (!worker_) {
    return {};
  }
  std::lock_guard lock(worker_->mutex);
  return std::exchange(worker_->errorMessage, {});
}

void VideoPlayer::freeze() {
  if (!source_) {
    return;
  }
  {
    std::lock_guard lock(worker_->mutex);
    if (!worker_->request.media) {
      return;
    }
    // Keep the displayed texture for the ending and the transition. The worker
    // can release the decoder and queued frames while the texture stays
    // visible.
    worker_->request.media.reset();
    ++worker_->request.source;
    worker_->clearFrames();
  }
  worker_->changed.notify_one();
}

bool VideoPlayer::awaitingFirstFrame() const {
  if (!source_ || texture_.valid()) {
    return false;
  }
  std::lock_guard lock(worker_->mutex);
  return !worker_->failed && bool(worker_->request.media);
}

const Texture &VideoPlayer::frame(std::optional<double> seconds) {
  if (seconds && !std::isfinite(*seconds)) {
    throw std::invalid_argument("Invalid playback time");
  }

  if (!source_ || (!seconds && texture_.valid())) {
    return texture_;
  }

  std::optional<DecodedFrame> frame;
  bool refill = false;
  {
    std::lock_guard lock(worker_->mutex);

    if (seconds && !worker_->request.media) {
      worker_->prepareFrames(*device_);
      worker_->request.media = source_;
      worker_->request.seconds = std::max(0.0, *seconds);
      ++worker_->request.source;
      worker_->failed = false;
      refill = true;
    }

    if (worker_->failed) {
      texture_ = {};
      return texture_;
    }

    const double target =
        seconds ? std::max(0.0, *seconds) : worker_->request.seconds;

    if (target + .001 < worker_->request.seconds ||
        target > worker_->request.seconds + .5) {
      ++worker_->request.seek;
      worker_->recycleReady();
      refill = true;
    }

    worker_->request.seconds = target;

    while (!worker_->ready.empty() &&
           (worker_->ready.front().seconds <= target + .001 ||
            (!texture_.valid() && !frame))) {
      if (frame) {
        worker_->recycle(std::move(*frame));
      }
      frame = std::move(worker_->ready.front());
      worker_->ready.pop_front();
      refill = true;
    }
  }

  if (refill) {
    worker_->changed.notify_one();
  }

  if (frame) {
    const bool uploaded = device_->uploadVideo(texture_, frame->buffer);
    std::lock_guard lock(worker_->mutex);
    if (!uploaded) {
      texture_ = {};
      worker_->failed = true;
      worker_->errorMessage = "Video upload failed";
    }
    worker_->recycle(std::move(*frame));
  }

  return texture_;
}
} // namespace dnx::render

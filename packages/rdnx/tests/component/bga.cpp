#include <algorithm>
#include <atomic>

#include <dnx/bga_video.h>
#include <dnx/platform.h>
#include <dnx/tests/wait.h>
#include "test_assets.h"

namespace {
using namespace dnx;
std::atomic_int liveDecoders{0};

class Decoder final : public platform::VideoDecoder {
public:
  Decoder() { ++liveDecoders; }
  ~Decoder() override { --liveDecoders; }
  double duration() const override { return 2; }
  void seek(double seconds) override { index_ = seconds >= 1 ? 1 : 0; }

  platform::VideoRead read(platform::VideoFrame &frame,
                           platform::VideoFrameRange) override {
    if (index_ > 1) {
      return platform::VideoRead::End;
    }
    frame.seconds = index_;
    auto *pixels = frame.mapPixels(8, 8, 8, platform::VideoFormat::NV12);
    std::fill_n(pixels, 64, index_++ ? 16 : 235);
    std::fill_n(pixels + frame.uvOffset, 32, 128);
    frame.unmapPixels();
    return platform::VideoRead::Frame;
  }

private:
  int index_ = 0;
};
} // namespace

int testMain() {
  platform::initialize();
  test::mountAssets();
  auto device = render::Device::offscreen({8, 8}, {8, 8});
  expect(device != nullptr, "offscreen BGA device");
  BgaVideo video(
      [](const std::filesystem::path &,
         platform::VideoFormat) -> std::unique_ptr<platform::VideoDecoder> {
        return std::make_unique<Decoder>();
      });

  expect(!video.awaitingFirstFrame(), "no BGA never blocks");
  // Only the application's resource copy is exercised. The decoder synthesizes
  // both frames.
  video.setSource({test::cue, {}}, device.get());
  expect(video.awaitingFirstFrame(),
         "wait until the first frame reaches the render thread");
  auto sample = [&](std::optional<double> seconds) {
    const auto &texture = video.frame(seconds);
    if (!texture.valid()) {
      return -1.f;
    }
    device->canvas().image(texture.view(), {0, 0, 8, 8}, {0, 0, 8, 8});
    return device->readPixel(4, 4).r;
  };

  test::waitUntil([&] { return sample(0) > .9f; }, std::chrono::seconds(3),
                  "first NV12 frame");
  expect(!video.awaitingFirstFrame(), "uploaded video is ready");

  test::waitUntil(
      [&] {
        const auto r = sample(1);
        return r >= 0 && r < .1f;
      },
      std::chrono::seconds(3), "advance to dark frame");

  auto held = video.takeFrame();
  video.freeze();
  video.setSource({test::cue, {}}, device.get());
  test::waitUntil([&] { return sample(0) > .9f; }, std::chrono::seconds(3),
                  "retry the same video from the beginning");
  expect(held.valid() && !video.awaitingFirstFrame(),
         "retry waits for its own first frame");
  device->canvas().image(held.view(), {0, 0, 8, 8}, {0, 0, 8, 8});
  expect(device->readPixel(4, 4).r < .1f,
         "retry preserves the last frame of the previous playback");

  video.setSource({test::cue, render::VideoLoop{1, 2}}, device.get());
  expect(video.awaitingFirstFrame(), "loop changes reopen the same video");
  test::waitUntil(
      [&] {
        const float value = sample(6.1);
        return value >= 0 && value < .1f;
      },
      std::chrono::seconds(3), "jump into a later cycle");
  auto previous = video.takeFrame();

  video.setSource({});
  expect(previous.valid() && !video.awaitingFirstFrame() && sample(0) < 0,
         "transition owns the last uploaded frame");
  expect(liveDecoders == 0, "leaving gameplay joins the decoder worker");
  const auto fading = previous.view();
  previous = {};
  expect(!fading.valid(),
         "dropping the transition releases the last video frame");

  video.setSource({ResourceId("test/missing.mp4"), {}}, device.get());
  test::waitUntil([&] { return !video.awaitingFirstFrame(); },
                  std::chrono::seconds(3),
                  "a missing video releases the first-frame wait");
  expect(sample(0) < 0,
         "failed video leaves cover selection to the compositor");
  video.clear();
  return 0;
}

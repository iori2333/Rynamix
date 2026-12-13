#include <algorithm>
#include <cmath>
#include <optional>

#include <dnx/render/device.h>
#include <dnx/render/video_player.h>
#include <dnx/tests/wait.h>

namespace {
using namespace dnx::render;

// Five gray frames at 4 fps. The last one falls outside the loop.
class Decoder final : public VideoDecoder {
public:
  double duration() const override { return 1.25; }
  void seek(double seconds) override { index_ = static_cast<int>(seconds * 4); }

  VideoRead read(VideoFrame &frame, double &seconds,
                 VideoRange range) override {
    if (index_ >= 5) {
      return VideoRead::End;
    }
    const int index = index_++;
    seconds = index * .25;
    if (seconds < range.first || seconds >= range.end) {
      return VideoRead::Discarded;
    }
    auto pixels = frame.map(8, 8, 8, VideoFormat::NV12);
    std::fill_n(pixels.pixels, 64, 16 + index * 54);
    std::fill_n(pixels.pixels + pixels.uvOffset, 32, 128);
    frame.unmap();
    return VideoRead::Frame;
  }

private:
  int index_ = 0;
};
} // namespace
int testMain() {
  using namespace std::chrono_literals;
  auto device = Device::offscreen({8, 8}, {8, 8});
  expect(device != nullptr, "video device");
  VideoPlayer player;
  auto open = [](const std::atomic_bool &) {
    return std::make_unique<Decoder>();
  };

  const auto checkFrame = [&](std::optional<double> time, int expected,
                              std::string_view message) {
    test::waitUntil(
        [&] {
          const auto &t = player.frame(time);
          if (!t.valid()) {
            return false;
          }
          device->canvas().image(t.view(), {0, 0, 8, 8}, {0, 0, 8, 8});
          return std::abs(device->readPixel(4, 4).r - expected * .25f) < .05f;
        },
        2s, message);
  };

  player.open(*device, {open, VideoLoop{.25, 1}});
  expect(player.awaitingFirstFrame(), "opening waits for upload");
  checkFrame(0, 0, "intro starts at zero");
  expect(!player.awaitingFirstFrame(), "upload releases the first-frame wait");

  checkFrame(.25, 1, "loop first frame");
  checkFrame(.75, 3, "last frame before end");
  checkFrame(1, 1, "loop excludes the end frame");
  checkFrame(1.25, 2, "second cycle");
  checkFrame(7, 1, "seek across many cycles");
  checkFrame(0, 0, "seek back to intro");

  player.open(*device, {open, {}});
  checkFrame(0, 0, "reopen without a loop");
  checkFrame(4, 4, "hold final frame when the video ends");

  player.freeze();
  checkFrame(std::nullopt, 4, "frozen pixels survive decoder release");
  expect(!player.awaitingFirstFrame(), "freeze does not wait for an upload");
  checkFrame(0, 0, "resume after freeze reopens the source");

  auto previous = player.takeFrame();
  player.close();
  expect(previous.valid() && !player.frame(0).valid(),
         "detached frame survives player shutdown");

  player.open(*device, {open, VideoLoop{1, 2}});
  test::waitUntil([&] { return !player.awaitingFirstFrame(); }, 2s,
                  "invalid loop unblocks first-frame wait");
  expect(!player.takeError().empty() && !player.frame(0).valid(),
         "report invalid duration");
  return 0;
}

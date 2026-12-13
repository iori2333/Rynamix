#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include <dnx/task.h>

namespace dnx {
struct AppState;
class PointerFrame;

namespace diagnostics {
// All checkpoints run on the game thread. A skipped phase costs zero.
class GameplayTiming {
  struct Frame {
    double input{}, setup{}, session{}, effects{};
    double background{}, target{}, field{}, hud{}, compose{}, present{};
    bool backgroundReady{};
    double song{}, total{}, interval{}, eventAge{-1};
    int perfect{}, good{}, miss{};
    bool down{}, playing{};
  } frame_;

public:
  void enableCapture(const std::filesystem::path &directory);
  void reset();
  void begin(bool active);
  void background(bool ready);
  void finish(const AppState &state, const PointerFrame &input,
              bool playingFrame);

  void input() { frame_.input = checkpoint(); }
  void setup() { frame_.setup += checkpoint(); }
  void session() { frame_.session = checkpoint(); }
  void effects() { frame_.effects = checkpoint(); }
  void target() { frame_.target = checkpoint(); }
  void field() { frame_.field = checkpoint(); }
  void hud() { frame_.hud = checkpoint(); }
  void compose() { frame_.compose = checkpoint(); }

private:
  double checkpoint();
  bool active_ = false;
  void capture(const char *mode, bool judged);
  std::filesystem::path directory_;
  std::vector<Frame> samples_;
  Task<void> writer_;
  unsigned captureEnd_{};
  std::uint64_t previousEnd_{};
  std::uint64_t start_{}, last_{}, lastSlowLog_{};
  unsigned index_{}, followup_{};
  bool ready_{}, playing_{}, pressed_{}, judged_{}, hit_{};
  double previousMs_{};
};
} // namespace diagnostics
} // namespace dnx

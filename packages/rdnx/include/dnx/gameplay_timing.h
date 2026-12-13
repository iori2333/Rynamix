#pragma once
#include "dnx/task.h"
#include <cstdint>
#include <filesystem>
#include <vector>

namespace dnx {
struct AppState;
class PointerFrame;

// All checkpoints run on the game thread. A skipped phase costs zero.
class GameplayTiming {
public:
  struct Frame {
    double input{}, setup{}, session{}, effects{};
    double background{}, target{}, field{}, hud{}, compose{}, present{};
    bool backgroundReady{};
    double song{}, total{}, interval{}, eventAge{-1};
    int perfect{}, good{}, miss{};
    bool down{}, playing{};
  } frame;

  void enableCapture(const std::filesystem::path &directory);
  void reset();
  void begin();
  double checkpoint();
  void finish(const AppState &state, const PointerFrame &input);

private:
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
} // namespace dnx

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <dnx/game/canvas.h>
#include <dnx/game/chart_rules.h>
#include <dnx/game/input.h>

namespace dnx {
namespace game {
struct MixerState {
  std::array<float, 2> positions{canvas::centerY, canvas::centerY};
  std::array<std::optional<PointerFrame::Id>, 2> captured;
  void advance(const Chart &chart, double bars, double dt,
               AutoPlayOptions autoplay);
  void seek(const Chart &chart, double bars, AutoPlayOptions autoplay);
};
} // namespace game

struct JudgmentEvent {
  NoteSide side;
  std::size_t index;
  Judgment result;
  double time;
  NoteType type;
  double offsetSeconds = 0;
};

// Borrowed for one interactive frame of live or recorded input.
struct JudgmentInput {
  const Chart &chart; // The same chart passed to reset().
  game::MixerState &mixer;
  const PointerFrame &pointers;
  double dt;
  std::uint64_t timestampNs;
  double rate;
};

class JudgmentRun {
public:
  void reset(const Chart &chart, const JudgeWindows &windows,
             const AutoPlayOptions &options, bool bleed = false,
             HealthModifiers health = {});
  void seek(double bars);
  // Reports all new judgments in application order, valid until the next
  // advance.
  std::span<const JudgmentEvent> advance(double bars,
                                         const JudgmentInput *input = nullptr);

  std::span<const NoteJudgment> track(NoteSide side) const {
    return tracks_[static_cast<std::size_t>(side)];
  }

  bool manual(NoteSide side) const { return !autoplay_.automatic(side); }
  const Score &score() const { return score_; }
  const Health &health() const { return health_; }
  void carryHealth(int value) { health_.current = value; }
  int combo() const { return combo_; }
  bool failed() const { return bleed_ && health_.current == 0; }

private:
  struct InputFrame;

  struct TouchSample {
    PointerFrame::Id id;
    Point point;
    bool began;
    std::uint64_t timestamp;
  };

  void collectTouches(const PointerFrame &, std::uint64_t frameTime);
  std::vector<TouchSample> touches_;

  struct HoldState {
    NoteSide side;
    std::size_t headIndex;
    std::size_t tailIndex;
    int unheldFrames = 0;
  };

  void judge(const JudgmentInput &input, double bars);
  void beginHold(const Chart &chart, NoteSide side, std::size_t index);
  void sustainHolds(const JudgmentInput &input, double bars);
  bool apply(const JudgmentEvent &event);

  std::array<std::vector<NoteJudgment>, 3> tracks_;
  std::vector<HoldState> holds_;
  AutoPlayOptions autoplay_;
  std::vector<JudgmentEvent> scheduled_;
  std::vector<JudgmentEvent> frameEvents_;
  std::size_t cursor_ = 0;
  double barDurationSeconds_ = 0;
  JudgeWindows windows_;
  Score score_;
  Health health_;
  int combo_ = 0;
  bool bleed_ = false;
};
} // namespace dnx

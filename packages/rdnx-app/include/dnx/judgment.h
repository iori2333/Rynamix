#pragma once
#include "dnx/note_geometry.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace dnx {
enum class DevelopmentResult { AllPerfect, FullCombo, Cleared, Failed };
DevelopmentResult parseDevelopmentResult(std::string_view name);
enum class AutoMode { Off, LeftAuto, RightAuto, LeftRightAuto, FullAuto };
const char *autoModeName(AutoMode mode);
AutoMode parseAutoMode(std::string_view name);
struct AutoPlayOptions {
  AutoMode mode = AutoMode::FullAuto;
};
struct NoteJudgment {
  std::optional<Judgment> result;
  double time = 0;
};
struct JudgmentEvent {
  std::size_t side, index;
  Judgment result;
  double time;
  NoteType type;
};
struct PendingNote {
  double time = 0;
  NoteType type = NoteType::Tap;
};
class JudgmentRun {
public:
  void reset(const Chart &chart, const JudgeWindows &windows,
             const AutoPlayOptions &options, bool bleed = false);
  void seek(double bars);
  std::span<const JudgmentEvent> advance(double bars);
  std::optional<JudgmentEvent> judge(std::size_t side, std::size_t index,
                                     double bars);
  std::optional<JudgmentEvent> judge(std::size_t side, std::size_t index,
                                     double bars, Judgment result);
  void preview(DevelopmentResult result);
  std::span<const NoteJudgment> track(NoteSide side) const {
    return tracks_[static_cast<std::size_t>(side)];
  }
  bool manual(NoteSide side) const {
    return manual_[static_cast<std::size_t>(side)];
  }
  const Score &score() const { return score_; }
  const Health &health() const { return health_; }
  int combo() const { return combo_; }
  std::span<const JudgmentEvent> events() const {
    return std::span<const JudgmentEvent>(events_).first(cursor_);
  }
  bool failed() const { return bleed_ && health_.current == 0; }

private:
  void apply(const JudgmentEvent &event);
  void rebuildAutoEvents();
  Judgment classify(double noteTime, double bars) const;
  std::optional<JudgmentEvent> judge(std::size_t side, std::size_t index,
                                     double bars,
                                     const std::optional<Judgment> &result);

  std::array<std::vector<NoteJudgment>, 3> tracks_;
  std::array<std::vector<PendingNote>, 3> notes_;
  std::array<bool, 3> active_{};
  std::vector<JudgmentEvent> events_;
  std::vector<JudgmentEvent> frameEvents_;
  std::size_t cursor_ = 0;
  JudgeWindows windows_;
  Score score_;
  Health health_;
  int combo_ = 0;
  bool bleed_ = false;
  std::array<bool, 3> manual_{};
};
} // namespace dnx

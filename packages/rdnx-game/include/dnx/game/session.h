#pragma once

#include <dnx/game/geometry.h>
#include <dnx/game/judgment.h>

namespace dnx {
enum class EndingKind { None, AllPerfect, FullCombo, Cleared, Failed };

namespace game {
struct EndingDurations {
  double allPerfect = 0;
  double fullCombo = 0;
  double failed = 0;
};

struct EndingState {
  EndingKind kind = EndingKind::None;
  double elapsed = 0;
  bool active() const { return kind != EndingKind::None; }
  bool failed() const { return kind == EndingKind::Failed; }
  bool advance(double dt, bool musicFinished, EndingDurations durations);
};

struct StartInfo {
  AutoPlayOptions autoplay;
  bool bleed = false;
  HealthModifiers health;
  std::optional<int> initialHealth;
  double rate = 1;
  double audioOffsetSeconds = 0;
  bool tutorial = false;
  bool record = false;
  EndingDurations durations;
};

struct AudioSnapshot {
  double position;
  double duration;
  bool playing;
};

struct FrameInput {
  const PointerFrame &pointers;
  double dt;                 // Seconds since the previous frame.
  std::uint64_t timestampNs; // Same monotonic origin as pointer events.
  bool interactive = true;
  std::optional<AudioSnapshot> audio;
  // Borrowed for this step only. Missing playback means live input.
  std::optional<std::span<const ReplayFrame>> playback;
};

struct HitEvent {
  NoteType type;
  Judgment result;
  bool operator==(const HitEvent &) const = default;
};

struct StepOutput {
  std::vector<HitEvent> hits;
  std::optional<double> fadeOut;
  bool playFailure = false;
  bool finished = false;
};

struct RunResult {
  Score score;
  int health;
  bool failed;
  std::vector<ReplayFrame> recording;
};

class Session {
public:
  Session() = default;
  explicit Session(PreparedChart prepared);
  void start(StartInfo info);
  void restart();
  void seek(double bars);
  void beginLeadIn();
  void cancelLeadIn() { leadIn_ = 0; }
  bool advanceLeadIn(double dt);
  void setPlaying(bool playing);
  StepOutput step(const FrameInput &input);
  std::optional<RunResult> takeResult();

  const Chart &chart() const { return prepared_.chart; }
  const JudgeWindows &windows() const { return prepared_.windows; }
  const JudgmentRun &judgments() const { return judgments_; }
  const MixerState &mixer() const { return mixer_; }
  const EndingState &ending() const { return ending_; }
  double nowBars() const { return nowBars_; }
  double lastNoteBars() const { return lastNoteBars_; }
  bool recording() const { return recording_.has_value(); }
  double rate() const { return options_.rate; }
  bool playing() const { return playing_; }
  bool preparing() const { return leadIn_ > 0; }
  double visualBars(ScrollTiming timing) const;
  // No timestamp means keep the last video frame throughout the ending.
  std::optional<double> backgroundTime() const;

private:
  void judgeFrame(const PointerFrame &pointers, bool interactive, double dt,
                  std::uint64_t timestampNs, double bars, bool playing,
                  StepOutput &out);
  void processInput(const FrameInput &input, StepOutput &out);
  void beginEnding(EndingKind kind, StepOutput &out, bool musicPlaying);

  PreparedChart prepared_;
  StartInfo options_{};
  JudgmentRun judgments_;
  MixerState mixer_;
  EndingState ending_;
  double lastNoteBars_ = 0;
  double nowBars_ = 0;
  double leadIn_ = 0;
  bool playing_ = false;
  bool fading_ = false;
  bool resultTaken_ = false;
  std::optional<std::vector<ReplayFrame>> recording_;
  std::size_t replayFrame_ = 0;
  PointerFrame playbackInput_;
};

} // namespace game
} // namespace dnx

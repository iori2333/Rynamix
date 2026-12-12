#include "dnx/game/session.h"
#include <limits>

namespace dnx::game {

void Session::judgeFrame(const PointerFrame &pointers, bool interactive,
                         double dt, std::uint64_t timestampNs, double bars,
                         bool playing, StepOutput &out) {
  if (interactive && playing) {
    manual_.process(
        {chart(), windows(), bars, options_.rate, options_.pianoWidth},
        judgments_, mixer_, pointers, dt, timestampNs, out.hits);
  }
  // Manual Hold releases have their own sound. Automatic releases are silent.
  for (const auto &event : judgments_.advance(bars)) {
    if (event.result != Judgment::Miss && event.type != NoteType::Sub)
      out.hits.push_back(event.type);
  }
  if (!playing)
    judgments_.advance(lastNoteBars_ + windows().miss + 1);
}

void Session::processInput(const FrameInput &input, StepOutput &out) {
  if (input.playback) {
    const auto frames = *input.playback;
    // Only ages within each frame matter. The recording can predate this
    // process.
    constexpr auto origin = std::numeric_limits<std::uint64_t>::max();
    while (replayFrame_ < frames.size() &&
           (!playing_ || frames[replayFrame_].bars <= nowBars_)) {
      const auto &frame = frames[replayFrame_++];
      playbackInput_.restoreFrame(frame.events, frame.active, origin);
      judgeFrame(playbackInput_, frame.interactive, frame.dt, origin,
                 frame.bars, frame.playing, out);
    }
    playing_ = playing_ && replayFrame_ < frames.size();
    return;
  }

  const auto &pointers = input.pointers;
  if (recording_ && recording_->size() == maxReplayFrames)
    recording_.reset();
  if (recording_) {
    auto &frame = recording_->emplace_back();
    frame.bars = nowBars_;
    frame.dt = input.dt;
    frame.interactive = input.interactive;
    frame.playing = playing_;
    frame.events.assign(pointers.events().begin(), pointers.events().end());
    frame.active.assign(pointers.active().begin(), pointers.active().end());
    for (auto &event : frame.events) {
      event.timestamp = event.timestamp && event.timestamp < input.timestampNs
                            ? input.timestampNs - event.timestamp
                            : 0;
    }
  }
  judgeFrame(pointers, input.interactive, input.dt, input.timestampNs, nowBars_,
             playing_, out);
}
} // namespace dnx::game

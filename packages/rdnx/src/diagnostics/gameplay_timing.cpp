#include <algorithm>
#include <fstream>
#include <iomanip>

#include <SDL3/SDL.h>

#include <dnx/app_state.h>
#include <dnx/diagnostics/gameplay_timing.h>

namespace dnx::diagnostics {
namespace {
constexpr unsigned maxFrames = 2048;
}

void GameplayTiming::enableCapture(const std::filesystem::path &directory) {
  std::error_code error;
  if (std::filesystem::is_directory(directory, error)) {
    directory_ = directory;
  }
}

void GameplayTiming::capture(const char *mode, bool judged) {
  if (directory_.empty() || index_ >= captureEnd_) {
    return;
  }

  samples_.push_back(frame_);

  if (judged) {
    captureEnd_ = std::min(maxFrames, index_ + 13);
  }

  if (samples_.size() != captureEnd_) {
    return;
  }

  auto path = directory_ / (std::string(mode) + ".csv");
  writer_.start([path, samples = std::move(samples_)] {
    std::ofstream out(path);
    out.imbue(std::locale::classic());
    out << "frame,song,interval,total,input,setup,session,effects,bg,target,"
           "field,hud,compose,present,ready,playing,down,age,perfect,good,"
           "miss\n";
    out << std::fixed << std::setprecision(5);
    unsigned index = 0;
    for (const auto &f : samples) {
      out << index++ << ',' << f.song << ',' << f.interval << ',' << f.total
          << ',' << f.input << ',' << f.setup << ',' << f.session << ','
          << f.effects << ',' << f.background << ',' << f.target << ','
          << f.field << ',' << f.hud << ',' << f.compose << ',' << f.present
          << ',' << f.backgroundReady << ',' << f.playing << ',' << f.down
          << ',' << f.eventAge << ',' << f.perfect << ',' << f.good << ','
          << f.miss << '\n';
    }
    out.close();
    SDL_Log("GameFrame capture %s (%zu frames)", out ? "saved" : "failed",
            samples.size());
  });
}

void GameplayTiming::reset() {
  // Entry can happen inside step(). Keep this frame's input and start time.
  index_ = followup_ = 0;
  ready_ = playing_ = pressed_ = judged_ = hit_ = false;
  lastSlowLog_ = 0;
  previousMs_ = 0;
  previousEnd_ = 0;
  if (!directory_.empty()) {
    samples_.clear();
    samples_.reserve(maxFrames);
    captureEnd_ = maxFrames;
  }
}

void GameplayTiming::begin(bool active) {
  active_ = active;
  if (!active_) {
    return;
  }
  frame_ = {};
  start_ = last_ = SDL_GetTicksNS();
}

void GameplayTiming::background(bool ready) {
  frame_.background = checkpoint();
  frame_.backgroundReady = ready;
}

double GameplayTiming::checkpoint() {
  if (!active_) {
    return 0;
  }
  const auto now = SDL_GetTicksNS();
  const auto elapsed = now - last_;
  last_ = now;
  return elapsed / 1.e6;
}

void GameplayTiming::finish(const AppState &state, const PointerFrame &input,
                            bool playingFrame) {
  if (!active_ || !playingFrame) {
    return;
  }

  auto &frame = frame_;
  frame.present = checkpoint();
  active_ = false;
  frame.total = (last_ - start_) / 1.e6;
  frame.interval = previousEnd_ ? (last_ - previousEnd_) / 1.e6 : frame.total;
  previousEnd_ = last_;
  const auto &session = state.session;
  const auto &score = session.judgments().score();
  frame.song = audioSeconds(session.nowBars(), session.chart());
  frame.playing = session.playing();
  frame.perfect = score.perfect;
  frame.good = score.good;
  frame.miss = score.miss;
  const bool ready = frame.backgroundReady && !ready_;
  const bool started = session.playing() && !playing_;
  const bool hit = !hit_ && (score.perfect || score.good);
  const bool judged = !judged_ && (hit || score.miss);

  for (const auto &event : input.events()) {
    if (event.phase == PointerFrame::Phase::Down) {
      frame.down = true;
      if (event.timestamp && event.timestamp <= last_) {
        frame.eventAge = (last_ - event.timestamp) / 1.e6;
      }
      break;
    }
  }

  // Include deferred work queued by the first hit, even at normal frame times.
  const bool firstDown = frame.down && !pressed_;

  if (firstDown || judged || hit) {
    followup_ = 4;
  }

  const bool milestone = !index_ || ready || started || followup_;
  const double fps = state.render.device().fps();
  const double threshold = fps >= 90 ? 12.5 : 25.0;
  const bool slow = frame.interval >= threshold;
  const auto mode = state.replay ? "replay"
                    : state.effectiveAutoplayOptions().mode == AutoMode::Off
                        ? "manual"
                        : "auto";
  capture(mode, judged);

  if (milestone || (slow && last_ - lastSlowLog_ >= 250000000)) {
    if (slow) {
      lastSlowLog_ = last_;
    }
    SDL_Log("GameFrame %s #%u song=%.3f ready=%d start=%d down=%d age=%.2f "
            "firstJudge=%d firstHit=%d P/G/M=%d/%d/%d prev=%.2f total=%.2f "
            "input=%.2f setup=%.2f session=%.2f effects=%.2f bg=%.2f "
            "target=%.2f field=%.2f hud=%.2f compose=%.2f present=%.2f",
            mode, index_, frame.song, ready, started, frame.down,
            frame.eventAge, judged, hit, score.perfect, score.good, score.miss,
            previousMs_, frame.total, frame.input, frame.setup, frame.session,
            frame.effects, frame.background, frame.target, frame.field,
            frame.hud, frame.compose, frame.present);
  }

  ++index_;

  if (followup_) {
    --followup_;
  }

  ready_ |= ready;
  playing_ |= started;
  pressed_ |= frame.down;
  judged_ |= judged;
  hit_ |= hit;
  previousMs_ = frame.total;
}
} // namespace dnx::diagnostics

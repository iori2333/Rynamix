#pragma once

#include <algorithm>
#include <optional>

#include <dnx/render/animation.h>

namespace dnx::ui {
// Reversing a fade preserves the current opacity. Owners supply frame time.
class Fade {
public:
  static constexpr float overlay = .12f, selection = .18f, pause = .22f;
  void reset(bool visible = false) { progress_ = visible ? 1.f : 0.f; }
  float opacity() const { return render::smoothStep(progress_); }
  bool hidden() const { return progress_ == 0; }
  bool visible() const { return progress_ == 1; }
  float timeToHide(float duration) const { return progress_ * duration; }

  float advance(bool show, float seconds, float duration) {
    const float step = std::max(0.f, seconds) / duration;
    progress_ = std::clamp(progress_ + (show ? step : -step), 0.f, 1.f);
    return opacity();
  }

private:
  float progress_ = 0;
};

// Keep just the displayed key. Input and data requests follow the live
// selection immediately, while a rapid sequence skips superseded content.
template <class Key> class ContentSwitch {
public:
  void reset() { shown_.reset(); }
  float opacity() const { return fade_.opacity(); }

  const Key &update(const Key &selected, float seconds) {
    constexpr float half = Fade::selection / 2;
    if (!shown_) {
      shown_ = selected;
      fade_.reset(true);
    } else if (*shown_ != selected) {
      const auto remaining = fade_.timeToHide(half);
      if (seconds < remaining) {
        fade_.advance(false, seconds, half);
        return *shown_;
      }
      seconds -= remaining;
      fade_.reset();
      shown_ = selected;
    }
    fade_.advance(true, seconds, half);
    return *shown_;
  }

private:
  std::optional<Key> shown_;
  Fade fade_;
};
} // namespace dnx::ui

#include "dnx/side_cue.h"
#include "dnx/json.h"
#include <algorithm>

namespace dnx {
void SideCueAnimation::load(const ResourceId &file) {
  keys_.clear();
  const auto data = readJson(file);
  for (const auto &key : data.at("keys")) {
    keys_.push_back({key.at("time"), {key.at("line"), key.at("black")}});
  }
  if (keys_.empty() || keys_.front().time > 0 ||
      !std::ranges::is_sorted(keys_, {}, &Key::time))
    throw std::invalid_argument("invalid side cue keyframes");
}
SideCueFrame SideCueAnimation::frame(double age) const {
  const auto next = std::ranges::upper_bound(keys_, age, {}, &Key::time);
  return std::prev(next)->value;
}
void SideCue::reset(std::span<const Note> notes, double now, double lead) {
  cursor_ = 0;
  lastSpawn_ = -10;
  age_.reset();
  while (cursor_ < notes.size() && notes[cursor_].time - now <= lead) {
    if (notes[cursor_].type != NoteType::Bar && notes[cursor_].time > now) {
      lastSpawn_ = now;
    }
    ++cursor_;
  }
}
void SideCue::update(std::span<const Note> notes, double now, double dt,
                     double lead) {
  if (age_) {
    *age_ += dt;
  }
  while (cursor_ < notes.size()) {
    const auto &note = notes[cursor_];
    if (note.type == NoteType::Bar) {
      ++cursor_;
      continue;
    }
    // CMP_RegionPad.updateNoteTime @ 0x14627F4; Mixer @ 0x14606B4.
    if (note.type != NoteType::Sub && note.time - now < lead + 1 &&
        now - lastSpawn_ > lead + 1) {
      lastSpawn_ = now;
      age_ = 0;
    }
    if (note.time - now > lead) {
      break;
    }
    if (note.time > now) {
      lastSpawn_ = now;
    }
    ++cursor_;
  }
}
SideCueFrame SideCue::frame(const SideCueAnimation &animation) const {
  return age_ ? animation.frame(*age_) : SideCueFrame{};
}
} // namespace dnx

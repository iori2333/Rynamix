#include "dnx/game/side_cue.h"

namespace dnx::game {
void SideCue::reset(std::span<const Note> notes, double now, double lead) {
  cursor_ = 0;
  lastSpawn_ = -10;
  player_.reset();
  while (cursor_ < notes.size() && notes[cursor_].time - now <= lead) {
    if (notes[cursor_].type != NoteType::Bar && notes[cursor_].time > now) {
      lastSpawn_ = now;
    }
    ++cursor_;
  }
}
void SideCue::update(std::span<const Note> notes, double now, double dt,
                     double lead) {
  if (player_) {
    player_->advance(dt);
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
      player_.emplace();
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
SideCueFrame SideCue::frame(const render::AnimationClip &animation) const {
  if (!player_)
    return {};
  return {player_->sample(animation, "line"),
          player_->sample(animation, "black") >= .5f};
}
} // namespace dnx::game

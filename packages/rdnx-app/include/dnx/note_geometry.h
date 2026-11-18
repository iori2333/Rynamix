#pragma once
#include "dnx/model.h"
#include <span>

namespace dnx {
enum class NoteSide { Center, Left, Right };
struct Point {
  float x, y;
};
struct NoteMovement {
  Point start, end, exit;
  float enterSpeed, exitSpeed;
  Point at(double noteTime, double now, double perfectWindow) const;
};
std::span<const Note>::iterator findNoteById(std::span<const Note> notes,
                                             int id);
float normalizedDropSpeed(float scrollSpeed, float barPerMin);
float noteStart(const Note &note, NoteSide side, float pianoWidth);
float noteWidth(const Note &note, NoteSide side, float pianoWidth);
Point projectNote(Point local, NoteSide side, bool hold);
float mixerNoteCenter(const Note &note);
float mixerSliderStep(float current, std::span<const Note> notes, double now,
                      double dt);
double chartBars(double audioSeconds, const Chart &chart);
double audioSeconds(double bars, const Chart &chart);
} // namespace dnx

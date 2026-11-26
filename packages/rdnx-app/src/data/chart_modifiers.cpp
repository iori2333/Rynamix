#include "dnx/chart_modifiers.h"
#include <stdexcept>
#include <utility>

namespace dnx {
NarrowMode nextNarrow(NarrowMode mode) {
  switch (mode) {
  case NarrowMode::Off:
    return NarrowMode::Percent75;
  case NarrowMode::Percent75:
    return NarrowMode::Percent50;
  case NarrowMode::Percent50:
    return NarrowMode::Off;
  }
  std::unreachable();
}
NarrowMode parseNarrow(std::string_view value) {
  if (value == "off") {
    return NarrowMode::Off;
  }
  if (value == "75") {
    return NarrowMode::Percent75;
  }
  if (value == "50") {
    return NarrowMode::Percent50;
  }
  throw std::invalid_argument("Narrow mode must be off, 75 or 50");
}
TextId narrowText(NarrowMode mode) {
  switch (mode) {
  case NarrowMode::Off:
    return TextId::OptionOff;
  case NarrowMode::Percent75:
    return TextId::Narrow75;
  case NarrowMode::Percent50:
    return TextId::Narrow50;
  }
  std::unreachable();
}
void applyNarrow(Chart &chart, NarrowMode mode) {
  const float ratio = static_cast<int>(mode) / 100.f;
  for (auto *track : {&chart.notes, &chart.notesLeft, &chart.notesRight}) {
    for (auto &note : *track) {
      note.position += note.width * (1 - ratio) * .5f;
      note.width *= ratio;
    }
  }
}
} // namespace dnx

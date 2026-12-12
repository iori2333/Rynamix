#pragma once
#include "dnx/game/field_layout.h"
#include "dnx/resources.h"

namespace dnx {
struct Layout : game::FieldLayout {
  void load(const ResourceId &file);
  Point digitSize{};
  float digitSpacing = 0;
};
} // namespace dnx

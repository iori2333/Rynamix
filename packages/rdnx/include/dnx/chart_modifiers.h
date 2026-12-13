#pragma once
#include "dnx/game/chart_rules.h"
#include "dnx/text.h"
#include <string_view>

namespace dnx {
NarrowMode nextNarrow(NarrowMode mode);
NarrowMode parseNarrow(std::string_view value);
TextId narrowText(NarrowMode mode);
} // namespace dnx

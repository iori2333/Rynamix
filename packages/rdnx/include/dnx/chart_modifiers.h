#pragma once

#include <string_view>

#include <dnx/game/chart_rules.h>
#include <dnx/text.h>

namespace dnx {
NarrowMode nextNarrow(NarrowMode mode);
NarrowMode parseNarrow(std::string_view value);
TextId narrowText(NarrowMode mode);
} // namespace dnx

#pragma once
#include "dnx/model.h"
#include "dnx/text.h"
#include <string_view>

namespace dnx {
enum class NarrowMode { Off = 100, Percent75 = 75, Percent50 = 50 };
NarrowMode nextNarrow(NarrowMode mode);
NarrowMode parseNarrow(std::string_view value);
TextId narrowText(NarrowMode mode);
void applyNarrow(Chart &chart, NarrowMode mode);
} // namespace dnx

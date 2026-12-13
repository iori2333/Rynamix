#pragma once
#include "dnx/render/frame_mode.h"
#include <array>
#include <string_view>

namespace dnx {
inline constexpr std::array frameModes{FrameMode::Unlimited, FrameMode::Fps120,
                                       FrameMode::Fps60, FrameMode::VSync};
std::string_view frameModeName(FrameMode mode);
FrameMode parseFrameMode(std::string_view name);
} // namespace dnx

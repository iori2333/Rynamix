#pragma once

#include <cmath>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include <dnx/render.h>

namespace dnx::animation {
inline float number(const nlohmann::json &value, float low = -65536,
                    float high = 65536) {
  if (!value.is_number()) {
    throw std::invalid_argument("expected animation number");
  }
  const auto n = value.get<float>();
  if (!std::isfinite(n) || n < low || n > high) {
    throw std::invalid_argument("animation value out of range");
  }
  return n;
}

inline render::Point point(const nlohmann::json &value, float low = -65536,
                           float high = 65536) {
  if (!value.is_array() || value.size() != 2) {
    throw std::invalid_argument("expected animation point");
  }
  return {number(value[0], low, high), number(value[1], low, high)};
}

inline render::BlendMode blend(const nlohmann::json &data) {
  const auto mode = data.value("blend", "alpha");
  if (mode == "alpha") {
    return render::BlendMode::Alpha;
  }
  if (mode == "add") {
    return render::BlendMode::Add;
  }
  throw std::invalid_argument("invalid animation blend mode");
}
} // namespace dnx::animation

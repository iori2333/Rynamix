#include <algorithm>
#include <cmath>
#include <numbers>

#include <dnx/render/layered_clip.h>

namespace dnx::render {
void LayeredRenderer::draw(Canvas &r, const LayeredClip &clip, double elapsed,
                           float fade) {
  const auto &timeline = clip.timeline;

  if (!timeline.loops() && elapsed >= timeline.duration()) {
    return;
  }

  const double time = timeline.localTime(elapsed);
  const float opacity =
      std::clamp(fade, 0.f, 1.f) *
      std::clamp(timeline.track("opacity").sample(time), 0.f, 1.f);
  const float shade =
      std::clamp(timeline.track("shade").sample(time), 0.f, 1.f);

  if (shade > 0) {
    const auto size = r.viewport().logical;
    r.fillRect({0, 0, float(size.width), float(size.height)},
               {0, 0, 0, shade * opacity});
  }

  for (const auto &node : clip.layers) {
    auto color = node.color;
    color.a = opacity * std::clamp(node.opacity.sample(time), 0.f, 1.f);

    if (!(color.a > 0)) {
      continue;
    }

    const auto &texture = node.texture;

    if (!texture.valid()) {
      continue;
    }

    const Point origin{node.x.sample(time), node.y.sample(time)};
    const Point scale{node.scaleX.sample(time), node.scaleY.sample(time)};
    const float rotation = node.rotation.sample(time);

    if (!node.geometry) {
      r.sprite(texture,
               {origin,
                {scale.x * node.size.x, scale.y * node.size.y},
                node.pivot,
                rotation,
                color},
               node.blend);
      continue;
    }

    const auto &mesh = clip.meshes.at(*node.geometry);

    if (!mesh.frames || mesh.uv.empty() ||
        mesh.frames > mesh.vertices.size() / mesh.uv.size()) {
      continue;
    }

    const float sample = timeline.track("frame").sample(time);

    if (!std::isfinite(sample)) {
      continue;
    }

    const float frame =
        std::clamp(sample, 0.f, static_cast<float>(mesh.frames - 1));
    const auto first = static_cast<std::size_t>(frame);
    const auto second = std::min(first + 1, mesh.frames - 1);
    const auto fraction = frame - static_cast<float>(first);
    const float angle = rotation * std::numbers::pi_v<float> / 180.f;
    const float cs = std::cos(angle), sn = std::sin(angle);
    scratch_.resize(mesh.uv.size());

    for (std::size_t i = 0; i < scratch_.size(); ++i) {
      const auto a = mesh.vertices[first * scratch_.size() + i];
      const auto b = mesh.vertices[second * scratch_.size() + i];
      const float x = std::lerp(a.x, b.x, fraction) * scale.x;
      const float y = std::lerp(a.y, b.y, fraction) * scale.y;
      scratch_[i] = {{origin.x + x * cs - y * sn, origin.y + x * sn + y * cs},
                     color,
                     {mesh.uv[i].x, mesh.uv[i].y}};
    }

    r.mesh(texture, scratch_, mesh.indices, node.blend);
  }
}
} // namespace dnx::render

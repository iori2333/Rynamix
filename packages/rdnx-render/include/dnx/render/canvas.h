#pragma once

#include <span>

#include <dnx/render/font.h>
#include <dnx/render/geometry.h>
#include <dnx/render/texture.h>

namespace dnx::render {
enum class AddressMode { Clamp, Repeat };

struct Sprite {
  Point origin, size;
  Point pivot{.5f, .5f};
  float rotation = 0; // clockwise degrees
  Color tint;
  Rect uv{0, 0, 1, 1};
};

class Canvas {
public:
  ~Canvas();
  Canvas(const Canvas &) = delete;
  Canvas &operator=(const Canvas &) = delete;
  Viewport viewport() const;
  void clear(Color color);
  void clear(Rect rect, Color color);
  void fillRect(Rect rect, Color color);
  void gradient(Rect rect, Color top, Color bottom);
  void gradient(Rect rect, Color topLeft, Color topRight, Color bottomRight,
                Color bottomLeft);
  TextMetrics measure(const TextRun &run) const;
  // Populate the native glyph atlas without drawing or changing layout.
  void prepareText(const TextRun &run);
  TextMetrics text(Point topLeft, const TextRun &run);
  void image(const TextureView &texture, Rect source, Rect target,
             Color tint = {});
  void sprite(const TextureView &texture, const Sprite &sprite,
              BlendMode blend = BlendMode::Alpha);
  void sprites(const TextureView &texture, std::span<const Sprite> batch,
               BlendMode blend = BlendMode::Alpha);
  void triangles(std::span<const Vertex> vertices,
                 std::span<const int> indices);
  void mesh(const TextureView &texture, std::span<const Vertex> vertices,
            std::span<const int> indices, BlendMode blend = BlendMode::Alpha);
  // Split shared edges when a backend would round adjacent quads differently.
  void quad(const TextureView &texture, std::span<const Vertex, 4> vertices,
            BlendMode blend = BlendMode::Alpha,
            AddressMode address = AddressMode::Clamp);
  // Batched quad rendering: vertices.size() must be a multiple of 4.
  void quads(const TextureView &texture, std::span<const Vertex> vertices,
             BlendMode blend = BlendMode::Alpha,
             AddressMode address = AddressMode::Clamp);

  class Clip {
  public:
    Clip(const Clip &) = delete;
    ~Clip();

  private:
    friend class Canvas;
    Clip(detail::Backend &backend, Rect bounds);
    detail::Backend &backend_;
    bool enabled_;
    Rect previous_;
  };

  [[nodiscard]] Clip clip(Rect bounds) { return Clip(backend_, bounds); }

private:
  friend class Device;
  explicit Canvas(detail::Backend &backend);
  detail::Backend &backend_;
  std::unique_ptr<detail::TextEngine> text_;
};
} // namespace dnx::render

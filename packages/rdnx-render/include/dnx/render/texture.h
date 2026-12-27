#pragma once

#include <memory>

namespace dnx::render {
namespace detail {
struct Image;
struct Backend;
} // namespace detail

// Views neither own the image nor expose a native texture.
class TextureView {
public:
  TextureView() = default;
  bool valid() const;
  bool operator==(const TextureView &other) const {
    return w == other.w && h == other.h && !image_.owner_before(other.image_) &&
           !other.image_.owner_before(image_);
  }
  int w = 0, h = 0;

private:
  friend class Texture;
  friend struct detail::Backend;
  std::weak_ptr<detail::Image> image_;
};

// Shared by the scene and the application cache. Release on the render thread.
class Texture {
public:
  Texture() = default;

  TextureView view() const {
    TextureView result;
    result.image_ = image_;
    result.w = w;
    result.h = h;
    return result;
  }

  bool valid() const { return view().valid(); }
  int w = 0, h = 0;

private:
  friend struct detail::Backend;
  std::shared_ptr<detail::Image> image_;
};
} // namespace dnx::render

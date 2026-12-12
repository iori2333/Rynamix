#pragma once
#include <memory>

namespace dnx::render {
namespace detail {
struct FontFace;
}
// A borrowed face, independent of the backing glyph atlas.
class FontView {
public:
  bool valid() const { return !face_.expired(); }

private:
  friend class Font;
  std::weak_ptr<detail::FontFace> face_;
};
class Font {
public:
  FontView view() const {
    FontView result;
    result.face_ = face_;
    return result;
  }

private:
  friend class Device;
  std::shared_ptr<detail::FontFace> face_;
};
} // namespace dnx::render

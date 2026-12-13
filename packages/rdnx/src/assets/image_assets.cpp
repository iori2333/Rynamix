#include <stdexcept>

#include <dnx/image_assets.h>

namespace dnx {
render::Image readImage(const ResourceId &file) {
  try {
    return render::Image::decode(resources().read(file));
  } catch (const std::exception &error) {
    throw std::runtime_error(file.uri() + ": " + error.what());
  }
}

render::Image readPng(const ResourceId &file) {
  try {
    return render::Image::png(resources().read(file), 4096);
  } catch (const std::exception &error) {
    throw std::runtime_error(file.uri() + ": " + error.what());
  }
}
} // namespace dnx

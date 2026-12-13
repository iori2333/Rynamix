#include "dnx/image_assets.h"
#include "dnx/print.h"
#include <algorithm>
#include <chrono>
#include <stdexcept>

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

render::Texture CoverCache::load(render::Device &device,
                                 const ResourceId &file) {
  if (auto it = textures_.find(file.path()); it != textures_.end())
    return it->second;
  return textures_.emplace(file.path(), device.upload(readImage(file)))
      .first->second;
}

void ThumbnailCache::clear() {
  frame_ = 0;
  thumbnails_.clear();
  requests_.clear();
  decoded_.clear();
}
void ThumbnailCache::beginFrame() {
  ++frame_;
  requests_.clear();
}
render::TextureView ThumbnailCache::request(const ResourceId &image) {
  if (auto it = thumbnails_.find(image.path()); it != thumbnails_.end()) {
    it->second.frame = frame_;
    return it->second.texture.view();
  }
  if (std::ranges::find(requests_, image) == requests_.end())
    requests_.push_back(image);
  return {};
}

void ThumbnailCache::upload(render::Device &device) {
  if (decode_.valid() &&
      decode_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    decoded_ = decode_.get();
  }

  constexpr int uploadsPerFrame = 4;
  for (int uploaded = 0; uploaded < uploadsPerFrame && !decoded_.empty();) {
    auto decoded = std::move(decoded_.back());
    decoded_.pop_back();
    const auto request = std::ranges::find(requests_, decoded.image);
    if (request == requests_.end()) {
      continue;
    }
    requests_.erase(request);
    auto &thumbnail = thumbnails_[decoded.image.path()];
    thumbnail.frame = frame_;
    if (decoded.surface) {
      try {
        thumbnail.texture = device.upload(decoded.surface);
      } catch (const std::exception &error) {
        dnx::println(stderr, "decoration thumbnail {}: {}", decoded.image.uri(),
                     error.what());
      }
    }
    ++uploaded;
  }

  constexpr std::size_t cacheSize = 96;
  while (thumbnails_.size() > cacheSize) {
    const auto oldest = std::ranges::min_element(
        thumbnails_, {}, [](const auto &entry) { return entry.second.frame; });
    if (oldest->second.frame == frame_) {
      break;
    }
    thumbnails_.erase(oldest);
  }

  if (decode_.valid() || !decoded_.empty() || requests_.empty()) {
    return;
  }
  constexpr std::size_t batchSize = 8;
  const auto count = std::min(batchSize, requests_.size());
  std::vector<ResourceId> batch(requests_.begin(), requests_.begin() + count);
  decode_ = std::async(std::launch::async, [batch = std::move(batch)] {
    std::vector<DecodedThumbnail> decoded;
    decoded.reserve(batch.size());
    for (const auto &image : batch) {
      render::Image surface;
      try {
        surface = readImage(image);
        constexpr int maxSide = 256;
        const int longest = std::max(surface.width(), surface.height());
        if (longest > maxSide) {
          const float scale = static_cast<float>(maxSide) / longest;
          surface = surface.scaled(
              {std::max(1, static_cast<int>(surface.width() * scale)),
               std::max(1, static_cast<int>(surface.height() * scale))});
        }
      } catch (const std::exception &error) {
        dnx::println(stderr, "decoration thumbnail {}: {}", image.uri(),
                     error.what());
      }
      decoded.push_back({image, std::move(surface)});
    }
    std::ranges::reverse(decoded);
    return decoded;
  });
}
} // namespace dnx

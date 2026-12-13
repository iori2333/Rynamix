#pragma once
#include "dnx/render/device.h"
#include "dnx/render/image.h"
#include "dnx/resources.h"
#include <future>
#include <unordered_map>

namespace dnx {
render::Image readImage(const ResourceId &file);
render::Image readPng(const ResourceId &file);

class CoverCache {
public:
  render::Texture load(render::Device &, const ResourceId &);

private:
  std::unordered_map<std::string, render::Texture> textures_;
};

class ThumbnailCache {
public:
  void beginFrame();
  render::TextureView request(const ResourceId &);
  void upload(render::Device &);
  void clear();

private:
  struct Thumbnail {
    render::Texture texture;
    unsigned frame = 0;
  };
  struct DecodedThumbnail {
    ResourceId image;
    render::Image surface;
  };

  std::unordered_map<std::string, Thumbnail> thumbnails_;
  std::vector<ResourceId> requests_;
  std::vector<DecodedThumbnail> decoded_;
  std::future<std::vector<DecodedThumbnail>> decode_;
  unsigned frame_ = 0;
};
} // namespace dnx

#pragma once

#include "dnx/vulkan_video_upload.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace dnx::platform {
struct VideoUploadTarget {
  SDL_GPUDevice *gpu = nullptr;
  SDL_Renderer *renderer = nullptr;
  const RdnxVulkanVideoUpload *vulkan = nullptr;
  bool nv12 = false;
  bool p010 = false;
};

struct VideoFrame {
  double seconds = 0;
  int width = 0, height = 0, pitch = 0;
  SDL_PixelFormat format = SDL_PIXELFORMAT_UNKNOWN;
  std::vector<Uint8> pixels;
  std::size_t uvOffset = 0;

  void setUploadTarget(VideoUploadTarget target) {
    target_ = target;
    auto *device = target.gpu;
    if (transfer_.get_deleter().device != device) {
      transfer_ = Transfer(nullptr, {device});
      transferCapacity_ = 0;
      useTransfer_ = false;
    }
  }

  Uint8 *mapPixels(int w, int h, int stride, SDL_PixelFormat pixelFormat) {
    releaseVulkanUpload();
    width = w;
    height = h;
    pitch = stride;
    format = pixelFormat;
    uvOffset = (std::size_t(pitch) * height + 3) & ~std::size_t{3};
    const auto size = uvOffset + std::size_t(pitch) * ((height + 1) / 2);
    useTransfer_ = false;
    if (target_.vulkan && size <= std::numeric_limits<Uint32>::max() &&
        ((format == SDL_PIXELFORMAT_NV12 && target_.nv12) ||
         (format == SDL_PIXELFORMAT_P010 && target_.p010))) {
      Uint64 token = 0;
      if (auto *mapped = target_.vulkan->acquire(
              target_.renderer, static_cast<Uint32>(size), &token)) {
        vulkan_ = VulkanUpload(target_.renderer, target_.vulkan, token);
        return mapped;
      }
    }
    auto *device = transfer_.get_deleter().device;
    if (device && size <= std::numeric_limits<Uint32>::max()) {
      if (transferCapacity_ < size) {
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = static_cast<Uint32>(size);
        if (auto *transfer = SDL_CreateGPUTransferBuffer(device, &info)) {
          transfer_.reset(transfer);
          transferCapacity_ = size;
        }
      }
      if (transferCapacity_ >= size) {
        // SDL selects an idle backing buffer if a prior upload is in flight.
        if (auto *mapped =
                SDL_MapGPUTransferBuffer(device, transfer_.get(), true)) {
          useTransfer_ = true;
          return static_cast<Uint8 *>(mapped);
        }
      }
    }
    pixels.resize(size);
    return pixels.data();
  }

  void unmapPixels() {
    if (hasVulkanUpload()) {
      vulkan_.api->finish(vulkan_.renderer, vulkan_.token);
    } else if (useTransfer_) {
      SDL_UnmapGPUTransferBuffer(transfer_.get_deleter().device, transfer_.get());
    }
  }

  bool hasVulkanUpload() const { return vulkan_.token != 0; }
  void releaseVulkanUpload() { vulkan_.reset(); }
  RdnxVulkanUploadResult uploadVulkan(SDL_Texture *texture) const {
    return vulkan_.api->submit(vulkan_.renderer, texture, vulkan_.token,
                               static_cast<Uint32>(pitch),
                               static_cast<Uint32>(uvOffset));
  }

  SDL_GPUTransferBuffer *uploadBuffer() const {
    return useTransfer_ ? transfer_.get() : nullptr;
  }

private:
  struct VulkanUpload {
    SDL_Renderer *renderer = nullptr;
    const RdnxVulkanVideoUpload *api = nullptr;
    Uint64 token = 0;

    VulkanUpload() = default;
    VulkanUpload(SDL_Renderer *renderer, const RdnxVulkanVideoUpload *api,
                 Uint64 token)
        : renderer(renderer), api(api), token(token) {}
    VulkanUpload(VulkanUpload &&other) noexcept
        : VulkanUpload(other.renderer, other.api, std::exchange(other.token, 0)) {}
    VulkanUpload &operator=(VulkanUpload &&other) noexcept {
      if (this != &other) {
        reset();
        renderer = other.renderer;
        api = other.api;
        token = std::exchange(other.token, 0);
      }
      return *this;
    }
    ~VulkanUpload() { reset(); }
    void reset() {
      if (token)
        api->release(renderer, std::exchange(token, 0));
    }
  };
  VideoUploadTarget target_;
  VulkanUpload vulkan_;

  struct ReleaseTransfer {
    SDL_GPUDevice *device = nullptr;
    void operator()(SDL_GPUTransferBuffer *transfer) const {
      SDL_ReleaseGPUTransferBuffer(device, transfer);
    }
  };
  using Transfer = std::unique_ptr<SDL_GPUTransferBuffer, ReleaseTransfer>;
  Transfer transfer_{nullptr, {}};
  std::size_t transferCapacity_ = 0;
  bool useTransfer_ = false;
};

struct VideoFrameRange {
  double first = -std::numeric_limits<double>::infinity();
  double end = std::numeric_limits<double>::infinity();
  bool has(double seconds) const { return first <= seconds && seconds < end; }
};

enum class VideoRead { End, Discarded, Frame };

class VideoDecoder {
public:
  virtual ~VideoDecoder() = default;
  virtual double duration() const = 0;
  virtual void seek(double seconds) = 0;
  virtual VideoRead read(VideoFrame &frame, VideoFrameRange range) = 0;
};

std::unique_ptr<VideoDecoder>
openHardwareVideo(const std::filesystem::path &path);
} // namespace dnx::platform

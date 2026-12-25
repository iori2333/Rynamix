#include <limits>
#include <stdexcept>
#include <utility>

#include <dnx/vulkan_video_upload.h>
#include "backend.h"

namespace dnx::render {
namespace {
struct VideoUploadTarget {
  SDL_GPUDevice *gpu = nullptr;
  SDL_Renderer *renderer = nullptr;
  const RdnxVulkanVideoUpload *vulkan = nullptr;
  bool nv12 = false;
  bool p010 = false;
};

Texture createVideoTexture(Device &device, Size size, SDL_PixelFormat format) {
  const auto props = SDL_CreateProperties();
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER,
                        size.width);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER,
                        size.height);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, format);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER,
                        SDL_TEXTUREACCESS_STATIC);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_COLORSPACE_NUMBER,
                        SDL_COLORSPACE_BT709_LIMITED);

  auto *texture = SDL_CreateTextureWithProperties(
      detail::Backend::get(device).renderer, props);
  SDL_DestroyProperties(props);
  if (texture) {
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
  }
  return detail::Backend::adopt(device, texture);
}

bool uploadPlanes(SDL_Renderer *renderer, SDL_Texture *native,
                  SDL_GPUTransferBuffer *transfer, const Uint8 *pixels,
                  int pitch, Uint32 uvOffset, SDL_PixelFormat format) {
  if (!transfer) {
    return pixels && SDL_UpdateNVTexture(native, nullptr, pixels, pitch,
                                         pixels + uvOffset, pitch);
  }

  const auto rendererProps = SDL_GetRendererProperties(renderer);
  auto *const *frameCommands =
      static_cast<SDL_GPUCommandBuffer *const *>(SDL_GetPointerProperty(
          rendererProps, "rdnx.renderer.gpu.frame_commands", nullptr));
  const auto props = SDL_GetTextureProperties(native);
  auto *y = static_cast<SDL_GPUTexture *>(SDL_GetPointerProperty(
      props, SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
  auto *uv = static_cast<SDL_GPUTexture *>(SDL_GetPointerProperty(
      props, SDL_PROP_TEXTURE_GPU_TEXTURE_UV_POINTER, nullptr));

  if (!frameCommands || !*frameCommands || !y || !uv) {
    return false;
  }

  // This runs before the frame queues any draw using the video texture.
  auto *pass = SDL_BeginGPUCopyPass(*frameCommands);

  if (!pass) {
    return false;
  }

  const auto uploadPlane = [&](SDL_GPUTexture *plane, Uint32 offset,
                               Uint32 width, Uint32 height,
                               Uint32 bytesPerPixel) {
    const SDL_GPUTextureTransferInfo source{
        transfer, offset, static_cast<Uint32>(pitch) / bytesPerPixel, height};
    SDL_GPUTextureRegion destination{};
    destination.texture = plane;
    destination.w = width;
    destination.h = height;
    destination.d = 1;
    // Both planes are fully replaced, so prior reads can keep their backing
    // image while this frame writes to a different one.
    SDL_UploadToGPUTexture(pass, &source, &destination, true);
  };
  const Uint32 bytes = format == SDL_PIXELFORMAT_P010 ? 2 : 1;
  uploadPlane(y, 0, native->w, native->h, bytes);
  uploadPlane(uv, static_cast<Uint32>(uvOffset), (native->w + 1) / 2,
              (native->h + 1) / 2, 2 * bytes);
  SDL_EndGPUCopyPass(pass);

  return true;
}

void SDLCALL releaseExternalOwner(void *userdata) {
  delete static_cast<std::shared_ptr<void> *>(userdata);
}

} // namespace

struct VideoFrame::Impl {
  bool ready = false, mapped = false;
  int width = 0, height = 0, pitch = 0;
  SDL_PixelFormat format = SDL_PIXELFORMAT_UNKNOWN;
  std::vector<Uint8> pixels;
  std::size_t uvOffset = 0;
  void *externalHandle = nullptr;
  std::shared_ptr<void> externalOwner;

  explicit Impl(VideoUploadTarget target)
      : target_(target), transfer_(nullptr, {target.gpu}) {}

  SDL_Renderer *owner() const { return target_.renderer; }

  Uint8 *mapPixels(int w, int h, int stride, SDL_PixelFormat pixelFormat) {
    releaseVulkanUpload();
    releaseExternal();
    width = w;
    height = h;
    pitch = stride;
    format = pixelFormat;
    uvOffset = (std::size_t(pitch) * height + 3) & ~std::size_t{3};
    const auto size =
        uvOffset + std::size_t(pitch) * ((std::size_t(height) + 1) / 2);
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
      SDL_UnmapGPUTransferBuffer(transfer_.get_deleter().device,
                                 transfer_.get());
    }
  }

  bool hasVulkanUpload() const { return vulkan_.token != 0; }
  void releaseVulkanUpload() { vulkan_.reset(); }

  bool isExternal() const { return externalHandle != nullptr; }

  void releaseExternal() {
    externalHandle = nullptr;
    externalOwner.reset();
  }

  RdnxVulkanUploadResult uploadVulkan(SDL_Texture *texture) const {
    return vulkan_.api->submit(vulkan_.renderer, texture, vulkan_.token,
                               static_cast<Uint32>(pitch),
                               static_cast<Uint32>(uvOffset));
  }

  RdnxVulkanUploadResult presentExternal(SDL_Texture *texture,
                                         RdnxVulkanExternalReleaseFn releaseFn,
                                         void *releaseUserdata) const {
    if (!target_.vulkan || !target_.vulkan->presentExternal) {
      return RDNX_VULKAN_UPLOAD_ERROR;
    }
    return target_.vulkan->presentExternal(
        target_.renderer, texture, externalHandle, static_cast<Uint32>(width),
        static_cast<Uint32>(height), releaseFn, releaseUserdata);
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
        : VulkanUpload(other.renderer, other.api,
                       std::exchange(other.token, 0)) {}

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
      if (token) {
        api->release(renderer, std::exchange(token, 0));
      }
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

VideoFrame::VideoFrame() = default;
VideoFrame::~VideoFrame() = default;
VideoFrame::VideoFrame(VideoFrame &&) noexcept = default;
VideoFrame &VideoFrame::operator=(VideoFrame &&) noexcept = default;

bool Device::supportsVideoFormat(VideoFormat format) const {
  const auto props = SDL_GetRendererProperties(backend_->renderer);
  if (format == VideoFormat::External) {
    const auto *vulkan = static_cast<const RdnxVulkanVideoUpload *>(
        SDL_GetPointerProperty(props, RDNX_PROP_VULKAN_VIDEO_UPLOAD, nullptr));
    return vulkan && vulkan->supportsExternal &&
           vulkan->supportsExternal(backend_->renderer);
  }
  const auto pixelFormat =
      format == VideoFormat::P010 ? SDL_PIXELFORMAT_P010 : SDL_PIXELFORMAT_NV12;
  const auto *formats =
      static_cast<const SDL_PixelFormat *>(SDL_GetPointerProperty(
          props, SDL_PROP_RENDERER_TEXTURE_FORMATS_POINTER, nullptr));
  for (; formats && *formats != SDL_PIXELFORMAT_UNKNOWN; ++formats) {
    if (*formats == pixelFormat) {
      return true;
    }
  }
  return false;
}

VideoFrame Device::createVideoFrame() {
  auto *renderer = backend_->renderer;
  VideoUploadTarget upload;
  if (renderer) {
    upload.gpu = SDL_GetGPURendererDevice(renderer);
    upload.renderer = renderer;
    const auto props = SDL_GetRendererProperties(renderer);
    upload.vulkan = static_cast<const RdnxVulkanVideoUpload *>(
        SDL_GetPointerProperty(props, RDNX_PROP_VULKAN_VIDEO_UPLOAD, nullptr));

    if (upload.vulkan) {
      const auto *formats =
          static_cast<const SDL_PixelFormat *>(SDL_GetPointerProperty(
              props, SDL_PROP_RENDERER_TEXTURE_FORMATS_POINTER, nullptr));
      for (; formats && *formats != SDL_PIXELFORMAT_UNKNOWN; ++formats) {
        upload.nv12 |= *formats == SDL_PIXELFORMAT_NV12;
        upload.p010 |= *formats == SDL_PIXELFORMAT_P010;
      }
    }
  }
  VideoFrame frame;
  frame.impl_ = std::make_unique<VideoFrame::Impl>(upload);
  return frame;
}

VideoPlanes VideoFrame::map(int width, int height, int pitch,
                            VideoFormat format) {
  if (!impl_ || impl_->mapped) {
    throw std::logic_error("Invalid video frame mapping");
  }
  const auto bytes = format == VideoFormat::P010 ? 2 : 1;
  if (width <= 0 || height <= 0 ||
      pitch < ((std::int64_t(width) + 1) / 2) * 2 * bytes || pitch % bytes ||
      std::int64_t(pitch) * height > std::numeric_limits<Uint32>::max() - 3) {
    throw std::invalid_argument("Invalid video frame dimensions");
  }
  impl_->ready = false;
  auto *pixels =
      impl_->mapPixels(width, height, pitch,
                       format == VideoFormat::P010 ? SDL_PIXELFORMAT_P010
                                                   : SDL_PIXELFORMAT_NV12);
  impl_->mapped = true;
  return {pixels, impl_->uvOffset};
}

void VideoFrame::unmap() {
  if (!impl_ || !impl_->mapped) {
    throw std::logic_error("Video frame is not mapped");
  }
  impl_->unmapPixels();
  impl_->mapped = false;
  impl_->ready = true;
}

void VideoFrame::attachExternal(ExternalVideoBuffer buffer) {
  if (!impl_ || impl_->mapped) {
    throw std::logic_error("Invalid external video frame attachment");
  }
  if (!buffer.handle || buffer.width <= 0 || buffer.height <= 0) {
    throw std::invalid_argument("Invalid external video frame dimensions");
  }
  impl_->releaseVulkanUpload();
  impl_->releaseExternal();
  impl_->width = buffer.width;
  impl_->height = buffer.height;
  impl_->pitch = 0;
  impl_->uvOffset = 0;
  impl_->format = SDL_PIXELFORMAT_EXTERNAL_OES;
  impl_->externalHandle = buffer.handle;
  impl_->externalOwner = std::move(buffer.owner);
  impl_->ready = true;
}

bool VideoFrame::isExternal() const { return impl_ && impl_->isExternal(); }

void VideoFrame::recycle() {
  if (!impl_) {
    return;
  }
  if (impl_->mapped) {
    unmap();
  }
  impl_->releaseVulkanUpload();
  impl_->releaseExternal();
  impl_->ready = false;
}

bool Device::uploadVideo(Texture &current, const VideoFrame &frame) {
  if (!frame.impl_ || !frame.impl_->ready ||
      frame.impl_->owner() != backend_->renderer) {
    return false;
  }

  const auto &data = *frame.impl_;
  auto *native = detail::Backend::native(current.view(), backend_.get());
  const bool replace =
      !native || data.width != current.w || data.height != current.h ||
      SDL_GetNumberProperty(SDL_GetTextureProperties(native),
                            SDL_PROP_TEXTURE_FORMAT_NUMBER, 0) != data.format;
  Texture next;

  if (replace) {
    next = createVideoTexture(*this, {data.width, data.height}, data.format);
    native = detail::Backend::native(next.view(), backend_.get());
    if (!native) {
      return false;
    }
  }

  if (data.isExternal()) {
    auto owner = std::make_unique<std::shared_ptr<void>>(data.externalOwner);
    const auto result =
        data.presentExternal(native, releaseExternalOwner, owner.get());
    if (result == RDNX_VULKAN_UPLOAD_DISCARDED) {
      return true;
    }
    if (result != RDNX_VULKAN_UPLOAD_OK) {
      return false;
    }
    owner.release();
  } else if (data.hasVulkanUpload()) {
    const auto result = data.uploadVulkan(native);
    if (result == RDNX_VULKAN_UPLOAD_DISCARDED) {
      return true;
    }
    if (result != RDNX_VULKAN_UPLOAD_OK) {
      return false;
    }
  } else if (!uploadPlanes(backend_->renderer, native, data.uploadBuffer(),
                           data.pixels.data(), data.pitch,
                           static_cast<Uint32>(data.uvOffset), data.format)) {
    return false;
  }

  if (replace) {
    current = std::move(next);
  }

  return true;
}
} // namespace dnx::render

#include "backend.h"

namespace dnx::render::sdl3 {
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

  auto *texture = SDL_CreateTextureWithProperties(renderer(device), props);
  SDL_DestroyProperties(props);
  if (texture)
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
  return detail::Backend::adopt(device, texture);
}

bool uploadVideo(Device &device, const Texture &image,
                 SDL_GPUTransferBuffer *transfer, const Uint8 *pixels,
                 int pitch, Uint32 uvOffset, SDL_PixelFormat format) {
  auto *native =
      detail::Backend::native(image.view(), &detail::Backend::get(device));
  if (!native)
    return false;
  if (!transfer)
    return pixels && SDL_UpdateNVTexture(native, nullptr, pixels, pitch,
                                         pixels + uvOffset, pitch);
  const auto rendererProps = SDL_GetRendererProperties(renderer(device));
  auto *const *frameCommands =
      static_cast<SDL_GPUCommandBuffer *const *>(SDL_GetPointerProperty(
          rendererProps, "rdnx.renderer.gpu.frame_commands", nullptr));
  const auto props = SDL_GetTextureProperties(native);
  auto *y = static_cast<SDL_GPUTexture *>(SDL_GetPointerProperty(
      props, SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
  auto *uv = static_cast<SDL_GPUTexture *>(SDL_GetPointerProperty(
      props, SDL_PROP_TEXTURE_GPU_TEXTURE_UV_POINTER, nullptr));
  if (!frameCommands || !*frameCommands || !y || !uv)
    return false;
  // This runs before the frame queues any draw using the video texture.
  auto *pass = SDL_BeginGPUCopyPass(*frameCommands);
  if (!pass)
    return false;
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
  uploadPlane(y, 0, image.w, image.h, bytes);
  uploadPlane(uv, static_cast<Uint32>(uvOffset), (image.w + 1) / 2,
              (image.h + 1) / 2, 2 * bytes);
  SDL_EndGPUCopyPass(pass);

  return true;
}
} // namespace dnx::render::sdl3

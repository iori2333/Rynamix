#pragma once

#include <cstring>
#include <span>
#include <stdexcept>

#include <dnx/video_decoder.h>

namespace dnx::platform {
inline void copyVideoPlanes(VideoFrame &frame,
                            std::span<const std::uint8_t> buffer,
                            VideoFormat format, int width, int height, int left,
                            int top, int stride, int rows) {
  if (width <= 0 || height <= 0 || left < 0 || top < 0 || stride <= 0 ||
      rows <= 0 || int64_t{top} + height > rows) {
    throw std::runtime_error("Invalid BGA output layout");
  }

  const int bytesPerSample = format == VideoFormat::P010 ? 2 : 1;
  const auto lumaBytes = int64_t{width} * bytesPerSample;
  const auto chromaPitch = ((int64_t{width} + 1) / 2) * 2 * bytesPerSample;
  const auto chromaRows = (int64_t{height} + 1) / 2;
  const auto lumaLeft = int64_t{left} * bytesPerSample;
  const auto chromaLeft = (int64_t{left} / 2) * 2 * bytesPerSample;
  const auto yOffset = int64_t{top} * stride + lumaLeft;
  const auto uvOffset = (int64_t{rows} + top / 2) * stride + chromaLeft;
  const auto lastY = yOffset + int64_t{height - 1} * stride + lumaBytes;
  const auto lastUV = uvOffset + (chromaRows - 1) * stride + chromaPitch;

  if (lumaLeft + lumaBytes > stride || chromaLeft + chromaPitch > stride ||
      static_cast<std::size_t>(lastY) > buffer.size() ||
      static_cast<std::size_t>(lastUV) > buffer.size()) {
    throw std::runtime_error("Invalid BGA output buffer");
  }

  auto *pixels =
      frame.mapPixels(width, height, static_cast<int>(chromaPitch), format);
  const auto copy = [&](std::uint8_t *target, int64_t source, int64_t length,
                        int64_t bytes) {
    if (stride == frame.pitch && bytes == stride) {
      std::memcpy(target, buffer.data() + source, length * bytes);
      return;
    }
    for (int64_t row = 0; row < length; ++row) {
      std::memcpy(target + row * frame.pitch,
                  buffer.data() + source + row * stride, bytes);
    }
  };
  copy(pixels, yOffset, height, lumaBytes);
  copy(pixels + frame.uvOffset, uvOffset, chromaRows, chromaPitch);
  frame.unmapPixels();
}
} // namespace dnx::platform

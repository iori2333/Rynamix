#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>
#include <utility>

#include <d3d11_4.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <dnx/video_decoder.h>

namespace dnx::platform {
namespace {
using Microsoft::WRL::ComPtr;

void check(HRESULT result, const char *operation) {
  if (FAILED(result)) {
    throw std::runtime_error(std::format("{} failed (0x{:08x})", operation,
                                         static_cast<unsigned long>(result)));
  }
}

struct MediaFoundation {
  MediaFoundation() {
    check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "CoInitializeEx");
    const auto status = MFStartup(MF_VERSION);
    if (FAILED(status)) {
      CoUninitialize();
      check(status, "MFStartup");
    }
  }

  ~MediaFoundation() {
    MFShutdown();
    CoUninitialize();
  }
};

class WindowsVideo final : public VideoDecoder {
public:
  WindowsVideo(const std::filesystem::path &path, VideoFormat preferred) {
    check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                            D3D11_CREATE_DEVICE_VIDEO_SUPPORT, nullptr, 0,
                            D3D11_SDK_VERSION, &device_, nullptr, &context_),
          "Create a D3D11 video device");
    ComPtr<ID3D11Multithread> threadProtection;
    check(context_.As(&threadProtection), "Get D3D11 multithread protection");
    threadProtection->SetMultithreadProtected(TRUE);
    UINT token = 0;
    check(MFCreateDXGIDeviceManager(&token, &manager_),
          "Create a DXGI video manager");
    check(manager_->ResetDevice(device_.Get(), token),
          "Bind the D3D11 video device");
    ComPtr<IMFAttributes> options;
    check(MFCreateAttributes(&options, 3), "Create video options");
    check(options->SetUnknown(MF_SOURCE_READER_D3D_MANAGER, manager_.Get()),
          "Set the video decode device");
    check(options->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE),
          "Enable hardware video transforms");
    check(options->SetUINT32(MF_READWRITE_D3D_OPTIONAL, FALSE),
          "Require a D3D video surface");
    check(MFCreateSourceReaderFromURL(path.c_str(), options.Get(), &reader_),
          "Open BGA video");
    check(reader_->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE),
          "Deselect media streams");
    check(reader_->SetStreamSelection(stream, TRUE), "Select the video stream");
    ComPtr<IMFMediaType> media;
    check(reader_->GetNativeMediaType(stream, 0, &media),
          "Read the video track format");
    check(MFGetAttributeSize(media.Get(), MF_MT_FRAME_SIZE, &width_, &height_),
          "Read the video size");
    ComPtr<IMFMediaType> output;
    check(MFCreateMediaType(&output), "Create decoded video format");
    check(output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video),
          "Set video as the decoded media type");
    if (preferred == VideoFormat::NV12) {
      check(output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12),
            "Set NV12 as the decoded pixel format");
      check(reader_->SetCurrentMediaType(stream, nullptr, output.Get()),
            "Start hardware video decoding");
    } else {
      check(output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_P010),
            "Set P010 as the decoded pixel format");
      if (FAILED(reader_->SetCurrentMediaType(stream, nullptr, output.Get()))) {
        check(output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12),
              "Set NV12 as the decoded pixel format");
        check(reader_->SetCurrentMediaType(stream, nullptr, output.Get()),
              "Start hardware video decoding");
      }
    }

    updateFormat();
    PROPVARIANT duration{};
    check(reader_->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,
                                            MF_PD_DURATION, &duration),
          "Read video duration");

    if (duration.vt == VT_UI8) {
      durationTicks_ = static_cast<LONGLONG>(duration.uhVal.QuadPart);
    }

    PropVariantClear(&duration);
    // Media Foundation can report the MP4 composition offset on the first
    // decoded frame even when the container presents that frame at time zero.
    // BGA time starts at the first displayed frame.
    firstSample_ = readSample(firstTimestamp_);
  }

  double duration() const override { return durationTicks_ / timeUnits; }

  void seek(double seconds) override {
    PROPVARIANT position{};
    position.vt = VT_I8;
    position.hVal.QuadPart = std::max<LONGLONG>(
        0, firstTimestamp_ + static_cast<LONGLONG>(seconds * timeUnits));
    if (durationTicks_ > 0) {
      position.hVal.QuadPart =
          std::min<LONGLONG>(position.hVal.QuadPart, durationTicks_ - 1);
    }
    firstSample_.Reset();
    check(reader_->SetCurrentPosition(GUID_NULL, position), "Seek BGA video");
  }

  VideoRead read(VideoFrame &frame, VideoFrameRange range) override {
    LONGLONG timestamp = firstTimestamp_;
    auto sample =
        firstSample_ ? std::move(firstSample_) : readSample(timestamp);

    if (!sample) {
      return VideoRead::End;
    }

    frame.seconds = (timestamp - firstTimestamp_) / timeUnits;

    if (!range.has(frame.seconds)) {
      return VideoRead::Discarded;
    }

    ComPtr<IMFMediaBuffer> buffer;
    check(sample->GetBufferByIndex(0, &buffer), "Get video sample buffer");
    ComPtr<IMFDXGIBuffer> dxgi;
    check(buffer.As(&dxgi), "Get hardware video surface");
    ComPtr<ID3D11Texture2D> surface;
    check(dxgi->GetResource(IID_PPV_ARGS(&surface)), "Get video texture");
    UINT subresource = 0;
    check(dxgi->GetSubresourceIndex(&subresource), "Get video texture slice");

    if (!staging_) {
      D3D11_TEXTURE2D_DESC desc{};
      surface->GetDesc(&desc);

      if (desc.Format != surfaceFormat_ || desc.Width < width_ ||
          desc.Height < height_) {
        throw std::runtime_error("Unexpected video decoder surface layout");
      }

      desc.ArraySize = 1;
      desc.MipLevels = 1;
      desc.Usage = D3D11_USAGE_STAGING;
      desc.BindFlags = 0;
      desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
      desc.MiscFlags = 0;
      surfaceHeight_ = desc.Height;
      check(device_->CreateTexture2D(&desc, nullptr, &staging_),
            "Create video readback texture");
    }

    const auto bytesPerSample = pixelFormat_ == VideoFormat::P010 ? 2 : 1;
    const auto lumaBytes = width_ * bytesPerSample;
    const auto pitch = ((width_ + 1) / 2) * 2 * bytesPerSample;
    auto *pixels = frame.mapPixels(width_, height_, pitch, pixelFormat_);
    context_->CopySubresourceRegion(staging_.Get(), 0, 0, 0, 0, surface.Get(),
                                    subresource, nullptr);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    const auto status =
        context_->Map(staging_.Get(), 0, D3D11_MAP_READ, 0, &mapped);

    if (FAILED(status)) {
      frame.unmapPixels();
      check(status, "Read decoded video frame");
    }

    const auto *data = static_cast<const std::uint8_t *>(mapped.pData);
    const auto copy = [&](std::uint8_t *destination, const std::uint8_t *source,
                          UINT rows, UINT bytes) {
      for (UINT row = 0; row < rows; ++row) {
        std::memcpy(destination + row * frame.pitch,
                    source + row * mapped.RowPitch, bytes);
      }
    };
    copy(pixels, data, height_, lumaBytes);
    copy(pixels + frame.uvOffset, data + surfaceHeight_ * mapped.RowPitch,
         (height_ + 1) / 2, pitch);
    context_->Unmap(staging_.Get(), 0);
    frame.unmapPixels();
    return VideoRead::Frame;
  }

private:
  ComPtr<IMFSample> readSample(LONGLONG &timestamp) {
    ComPtr<IMFSample> sample;
    while (!sample) {
      DWORD flags = 0;
      check(
          reader_->ReadSample(stream, 0, nullptr, &flags, &timestamp, &sample),
          "Decode BGA video frame");
      if (flags & MF_SOURCE_READERF_ERROR) {
        throw std::runtime_error("BGA hardware decoding failed");
      }
      if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
        updateFormat();
      }
      if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
        break;
      }
    }
    return sample;
  }

  void updateFormat() {
    ComPtr<IMFMediaType> actual;
    GUID type;
    check(reader_->GetCurrentMediaType(stream, &actual),
          "Read the decoded video format");
    check(actual->GetGUID(MF_MT_SUBTYPE, &type),
          "Read the decoded pixel format");
    if (type == MFVideoFormat_P010) {
      pixelFormat_ = VideoFormat::P010;
      surfaceFormat_ = DXGI_FORMAT_P010;
    } else if (type == MFVideoFormat_NV12) {
      pixelFormat_ = VideoFormat::NV12;
      surfaceFormat_ = DXGI_FORMAT_NV12;
    } else {
      throw std::runtime_error("Unsupported Windows BGA output pixel format");
    }
    MFGetAttributeSize(actual.Get(), MF_MT_FRAME_SIZE, &width_, &height_);
    staging_.Reset();
  }

  static constexpr double timeUnits = 10'000'000;
  static constexpr DWORD stream = MF_SOURCE_READER_FIRST_VIDEO_STREAM;
  MediaFoundation media_;
  ComPtr<ID3D11Device> device_;
  ComPtr<ID3D11DeviceContext> context_;
  ComPtr<IMFDXGIDeviceManager> manager_;
  ComPtr<IMFSourceReader> reader_;
  ComPtr<IMFSample> firstSample_;
  ComPtr<ID3D11Texture2D> staging_;
  LONGLONG firstTimestamp_ = 0, durationTicks_ = 0;
  UINT32 width_ = 0, height_ = 0, surfaceHeight_ = 0;
  VideoFormat pixelFormat_ = VideoFormat::Unknown;
  DXGI_FORMAT surfaceFormat_ = DXGI_FORMAT_UNKNOWN;
};
} // namespace

std::unique_ptr<VideoDecoder>
openHardwareVideo(const std::filesystem::path &path, VideoFormat preferred) {
  return std::make_unique<WindowsVideo>(path, preferred);
}
} // namespace dnx::platform

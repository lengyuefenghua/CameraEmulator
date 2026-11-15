#include "infra/win32/image_decoder.hpp"

#ifdef _WIN32

#include <wincodec.h>
#include <windows.h>

#include <algorithm>
#include <cstring>

namespace camera::infra::win32 {
namespace {

class ComScope final {
public:
    explicit ComScope(HRESULT result) : initialized_(result == S_OK) {}
    ~ComScope() {
        if (initialized_) CoUninitialize();
    }
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;

private:
    bool initialized_;
};

struct Factory {
    IWICImagingFactory* value{};
    ~Factory() {
        if (value) value->Release();
    }
};

bool open_decoder(IWICImagingFactory* factory, const std::filesystem::path& path, IWICBitmapDecoder** decoder,
                  std::string& error) {
    const auto result = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                           WICDecodeMetadataCacheOnDemand, decoder);
    if (FAILED(result) || !*decoder) {
        error = "无法解码图像：" + path.string();
        return false;
    }
    return true;
}

} // namespace

std::optional<ImageSize> image_dimensions(const std::filesystem::path& path, std::string& error) {
    const ComScope com(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    Factory factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory.value))) ||
        !factory.value) {
        error = "无法创建 WIC 工厂";
        return std::nullopt;
    }
    IWICBitmapDecoder* decoder = nullptr;
    if (!open_decoder(factory.value, path, &decoder, error)) return std::nullopt;
    IWICBitmapFrameDecode* frame = nullptr;
    auto result = decoder->GetFrame(0, &frame);
    if (FAILED(result) || !frame) {
        decoder->Release();
        error = "无法读取图像帧：" + path.string();
        return std::nullopt;
    }
    UINT width = 0;
    UINT height = 0;
    result = frame->GetSize(&width, &height);
    frame->Release();
    decoder->Release();
    if (FAILED(result) || width == 0 || height == 0) {
        error = "无法读取图像尺寸：" + path.string();
        return std::nullopt;
    }
    return ImageSize{width, height};
}

bool decode_image(const std::filesystem::path& path, core::PixelFormat format, std::vector<std::byte>& out,
                  std::string& error) {
    const ComScope com(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    Factory factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory.value))) ||
        !factory.value) {
        error = "无法创建 WIC 工厂";
        return false;
    }
    IWICBitmapDecoder* decoder = nullptr;
    if (!open_decoder(factory.value, path, &decoder, error)) return false;
    IWICBitmapFrameDecode* frame = nullptr;
    auto result = decoder->GetFrame(0, &frame);
    if (FAILED(result) || !frame) {
        decoder->Release();
        error = "无法读取图像帧：" + path.string();
        return false;
    }
    IWICFormatConverter* converter = nullptr;
    result = factory.value->CreateFormatConverter(&converter);
    if (SUCCEEDED(result) && converter) {
        result = converter->Initialize(frame, GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0.0,
                                       WICBitmapPaletteTypeCustom);
    }
    if (FAILED(result) || !converter) {
        frame->Release();
        decoder->Release();
        error = "无法转换图像像素格式：" + path.string();
        return false;
    }
    UINT width = 0;
    UINT height = 0;
    converter->GetSize(&width, &height);
    const auto bayer = format == core::PixelFormat::BayerGR8 || format == core::PixelFormat::BayerRG8 ||
                       format == core::PixelFormat::BayerGB8 || format == core::PixelFormat::BayerBG8;
    const auto channels = (format == core::PixelFormat::RGB8 || bayer) ? 3u : 1u;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
    result = converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data());
    converter->Release();
    frame->Release();
    decoder->Release();
    if (FAILED(result)) {
        error = "复制图像像素失败：" + path.string();
        return false;
    }
    if (bayer) {
        out.resize(static_cast<std::size_t>(width) * height);
        for (std::size_t y = 0; y < height; ++y) {
            for (std::size_t x = 0; x < width; ++x) {
                const auto index = y * width + x;
                const auto evenX = (x % 2) == 0;
                const auto evenY = (y % 2) == 0;
                std::size_t channel = 1;
                switch (format) {
                case core::PixelFormat::BayerRG8: channel = evenY ? (evenX ? 0 : 1) : (evenX ? 1 : 2); break;
                case core::PixelFormat::BayerGR8: channel = evenY ? (evenX ? 1 : 0) : (evenX ? 2 : 1); break;
                case core::PixelFormat::BayerGB8: channel = evenY ? (evenX ? 1 : 2) : (evenX ? 0 : 1); break;
                case core::PixelFormat::BayerBG8: channel = evenY ? (evenX ? 2 : 1) : (evenX ? 1 : 0); break;
                default: break;
                }
                const auto b = pixels[index * 4];
                const auto g = pixels[index * 4 + 1];
                const auto r = pixels[index * 4 + 2];
                out[index] = static_cast<std::byte>(channel == 0 ? r : channel == 1 ? g : b);
            }
        }
        return true;
    }
    out.resize(static_cast<std::size_t>(width) * height * channels);
    for (std::size_t index = 0; index < static_cast<std::size_t>(width) * height; ++index) {
        const auto b = pixels[index * 4];
        const auto g = pixels[index * 4 + 1];
        const auto r = pixels[index * 4 + 2];
        if (channels == 3) {
            out[index * 3] = static_cast<std::byte>(r);
            out[index * 3 + 1] = static_cast<std::byte>(g);
            out[index * 3 + 2] = static_cast<std::byte>(b);
        } else {
            // Mono8 使用亮度近似，保持与灰度源一致。
            out[index] = static_cast<std::byte>((static_cast<unsigned>(r) * 77 + static_cast<unsigned>(g) * 150 +
                                                 static_cast<unsigned>(b) * 29) >> 8);
        }
    }
    return true;
}

} // namespace camera::infra::win32

#endif

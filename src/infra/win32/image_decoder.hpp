#pragma once

#include "core/camera_model.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace camera::infra::win32 {

struct ImageSize {
    std::uint32_t width{};
    std::uint32_t height{};
};

// 用系统 WIC 解码 BMP/PNG/JPG，输出与配置几何一致的 Mono8 或 RGB8 像素缓冲。
[[nodiscard]] std::optional<ImageSize> image_dimensions(const std::filesystem::path& path, std::string& error);
[[nodiscard]] bool decode_image(const std::filesystem::path& path, core::PixelFormat format,
                                std::vector<std::byte>& out, std::string& error);

} // namespace camera::infra::win32

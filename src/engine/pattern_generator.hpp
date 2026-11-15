#pragma once

#include "core/camera_model.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace camera::engine {

// 生成内置测试图案（gradient / checkerboard / colorbars），并按输出像素格式映射。
[[nodiscard]] bool generate_pattern(std::uint32_t width, std::uint32_t height, std::string_view pattern, bool color,
                                    core::PixelFormat format, std::vector<std::byte>& output, std::string& error);

} // namespace camera::engine

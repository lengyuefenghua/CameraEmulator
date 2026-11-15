#include "engine/pattern_generator.hpp"

#include <algorithm>

namespace camera::engine {
namespace {
constexpr std::uint64_t kFrameMemoryLimit = 128ull * 1024 * 1024;

bool is_bayer(core::PixelFormat format) {
    return format == core::PixelFormat::BayerGR8 || format == core::PixelFormat::BayerRG8 ||
           format == core::PixelFormat::BayerGB8 || format == core::PixelFormat::BayerBG8;
}

std::uint32_t bytes_per_pixel(core::PixelFormat format) {
    return format == core::PixelFormat::RGB8 ? 3u : 1u;
}

std::uint32_t bayer_channel(core::PixelFormat format, std::uint32_t x, std::uint32_t y) {
    const bool evenX = (x % 2) == 0;
    const bool evenY = (y % 2) == 0;
    switch (format) {
    case core::PixelFormat::BayerRG8: return evenY ? (evenX ? 0 : 1) : (evenX ? 1 : 2);
    case core::PixelFormat::BayerGR8: return evenY ? (evenX ? 1 : 0) : (evenX ? 2 : 1);
    case core::PixelFormat::BayerGB8: return evenY ? (evenX ? 1 : 2) : (evenX ? 0 : 1);
    case core::PixelFormat::BayerBG8: return evenY ? (evenX ? 2 : 1) : (evenX ? 1 : 0);
    default: return 0;
    }
}
} // namespace

bool generate_pattern(std::uint32_t width, std::uint32_t height, std::string_view pattern, bool color,
                      core::PixelFormat format, std::vector<std::byte>& output, std::string& error) {
    const auto channels = bytes_per_pixel(format);
    const auto size = static_cast<std::uint64_t>(width) * height * channels;
    if (width == 0 || height == 0 || size > kFrameMemoryLimit) {
        error = "builtin image dimensions exceed supported frame memory limit";
        output.clear();
        return false;
    }
    if (pattern != "gradient" && pattern != "checkerboard" && pattern != "colorbars") {
        error = "unknown builtinPattern: " + std::string(pattern);
        return false;
    }
    output.resize(static_cast<std::size_t>(size));
    const auto maxX = std::max<std::uint32_t>(1, width - 1);
    const auto maxY = std::max<std::uint32_t>(1, height - 1);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            unsigned red = 0;
            unsigned green = 0;
            unsigned blue = 0;
            if (pattern == "colorbars") {
                const auto bars = std::min<std::uint32_t>(7, std::max<std::uint32_t>(1, width / 96));
                const auto index = std::min<std::uint32_t>(6, x * bars / width);
                static constexpr unsigned palette[7][3] = {
                    {235, 235, 235}, {235, 235, 16}, {16, 235, 235}, {16, 235, 16},
                    {235, 16, 235}, {235, 16, 16}, {16, 16, 235},
                };
                red = palette[index][0];
                green = palette[index][1];
                blue = palette[index][2];
                if (!color) red = green = blue = (red * 77 + green * 150 + blue * 29) >> 8;
            } else if (pattern == "checkerboard") {
                const auto light = ((x / 64) + (y / 64)) % 2 == 0;
                if (color) {
                    red = light ? 235 : 32;
                    green = 32;
                    blue = light ? 32 : 235;
                } else {
                    red = green = blue = light ? 235 : 16;
                }
            } else {
                red = static_cast<unsigned>((static_cast<std::uint64_t>(x) * 255) / maxX);
                green = static_cast<unsigned>((static_cast<std::uint64_t>(y) * 255) / maxY);
                blue = (x % 64 == 0 || y % 64 == 0) ? 255u : 0u;
                if (!color) red = green = blue = (red * 77 + green * 150 + blue * 29) >> 8;
            }
            const auto offset = (static_cast<std::size_t>(y) * width + x) * channels;
            if (channels == 3) {
                output[offset] = static_cast<std::byte>(red);
                output[offset + 1] = static_cast<std::byte>(green);
                output[offset + 2] = static_cast<std::byte>(blue);
            } else if (is_bayer(format)) {
                const auto channel = bayer_channel(format, x, y);
                output[offset] = static_cast<std::byte>(channel == 0 ? red : channel == 1 ? green : blue);
            } else {
                output[offset] = static_cast<std::byte>((red * 77 + green * 150 + blue * 29) >> 8);
            }
        }
    }
    return true;
}

} // namespace camera::engine

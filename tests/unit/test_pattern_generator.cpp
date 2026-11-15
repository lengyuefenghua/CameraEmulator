#include "core/camera_model.hpp"
#include "engine/pattern_generator.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace {

std::uint32_t gray(const std::vector<std::byte>& image, std::size_t index) {
    return std::to_integer<std::uint32_t>(image[index]);
}

std::vector<std::byte> render(const char* pattern, bool color,
                              camera::core::PixelFormat format = camera::core::PixelFormat::Mono8,
                              std::uint32_t width = 128, std::uint32_t height = 64) {
    std::vector<std::byte> image;
    std::string error;
    REQUIRE(camera::engine::generate_pattern(width, height, pattern, color, format, image, error));
    REQUIRE(error.empty());
    return image;
}

} // namespace

TEST_CASE("Checkerboard alternates light and dark cells", "[PatternGenerator]") {
    const auto image = render("checkerboard", false, camera::core::PixelFormat::Mono8, 128, 128);
    REQUIRE(image.size() == 128u * 128u);
    // 64 像素一个格子：左上亮，(64,0) 与 (0,64) 为暗格。
    REQUIRE(gray(image, 0) > 200);
    REQUIRE(gray(image, 64) < 64);
    REQUIRE(gray(image, 64 * 128) < 64);
}

TEST_CASE("Color bars expose distinct colors", "[PatternGenerator]") {
    const auto image = render("colorbars", true, camera::core::PixelFormat::RGB8, 640, 64);
    REQUIRE(image.size() == 640u * 64u * 3u);
    const auto pixel = [&image](std::size_t x) {
        const auto offset = x * 3;
        return std::array<unsigned, 3>{std::to_integer<unsigned>(image[offset]),
                                       std::to_integer<unsigned>(image[offset + 1]),
                                       std::to_integer<unsigned>(image[offset + 2])};
    };
    REQUIRE_FALSE(pixel(0) == pixel(639));
    REQUIRE_FALSE(pixel(0) == pixel(320));
}

TEST_CASE("Gradient brightens towards the right edge", "[PatternGenerator]") {
    const auto image = render("gradient", false);
    REQUIRE(gray(image, 0) < gray(image, 127));
}

TEST_CASE("Bayer output keeps one byte per pixel", "[PatternGenerator]") {
    const auto image = render("gradient", false, camera::core::PixelFormat::BayerRG8);
    REQUIRE(image.size() == 128u * 64u);
}

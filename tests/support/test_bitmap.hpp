#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace camera::test {

class TemporaryBitmap final {
public:
    TemporaryBitmap() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("camera-emulator-test-" + std::to_string(stamp) + ".bmp");

        constexpr unsigned width = 2;
        constexpr unsigned height = 2;
        constexpr std::size_t rowBytes = (width * 3 + 3) & ~std::size_t{3};
        constexpr std::size_t imageBytes = rowBytes * height;
        std::vector<unsigned char> bitmap(54 + imageBytes, 128);
        bitmap[0] = 'B';
        bitmap[1] = 'M';
        bitmap[2] = static_cast<unsigned char>(bitmap.size());
        bitmap[10] = 54;
        bitmap[14] = 40;
        bitmap[18] = width;
        bitmap[22] = height;
        bitmap[26] = 1;
        bitmap[28] = 24;
        bitmap[34] = static_cast<unsigned char>(imageBytes);

        std::ofstream file(path_, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bitmap.data()), static_cast<std::streamsize>(bitmap.size()));
        if (!file) throw std::runtime_error("failed to create temporary bitmap");
    }

    ~TemporaryBitmap() {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }

    TemporaryBitmap(const TemporaryBitmap&) = delete;
    TemporaryBitmap& operator=(const TemporaryBitmap&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

} // namespace camera::test

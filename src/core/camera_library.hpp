#pragma once

#include "core/camera_model.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace camera::core {

struct LibraryCamera {
    std::string key;
    std::filesystem::path filePath;
    CameraConfig config;
    bool usable{};
    std::string error;
};

struct ImportResult {
    std::size_t imported{};
    std::size_t skipped{};
    // 每条跳过记录形如 "source reason"，由界面层记录 WARN。
    std::vector<std::string> skippedDetails;
};

// 相机库：cameras/<稳定键>.json 的唯一读写入口。
class CameraLibrary final {
public:
    [[nodiscard]] static std::vector<LibraryCamera> scan(const std::filesystem::path& directory);
    [[nodiscard]] static std::string new_key(const std::filesystem::path& directory);
    [[nodiscard]] static bool save(const std::filesystem::path& directory, const CameraConfig& config,
                                   std::string& error);
    [[nodiscard]] static bool remove(const std::filesystem::path& directory, const std::string& key,
                                     std::string& error);
    // 旧 virtual-cameras 档案以旧文件名作稳定键一次性导入，重复执行不会产生重复条目。
    [[nodiscard]] static ImportResult import_legacy(const std::filesystem::path& directory,
                                                    const std::filesystem::path& legacyDirectory);
};

} // namespace camera::core

#include "core/camera_library.hpp"

#include "core/camera_profile_catalog.hpp"
#include "core/config_json.hpp"
#include "core/validation.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>

namespace camera::core {
namespace {

bool write_file(const std::filesystem::path& path, const std::string& content) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file << content;
    file.flush();
    return file.good();
}

} // namespace

std::vector<LibraryCamera> CameraLibrary::scan(const std::filesystem::path& directory) {
    std::error_code ignored;
    std::filesystem::create_directories(directory, ignored);
    // 上次替换中断会留下 .bak/.tmp：目标缺失时先用备份还原，临时文件直接清理。
    for (const auto& entry : std::filesystem::directory_iterator(directory, ignored)) {
        const auto path = entry.path();
        if (path.extension() == ".tmp") {
            std::error_code removeError;
            std::filesystem::remove(path, removeError);
            continue;
        }
        if (path.extension() != ".bak") continue;
        auto target = path;
        target.replace_extension();
        if (std::filesystem::exists(target, ignored)) continue;
        std::error_code restoreError;
        std::filesystem::rename(path, target, restoreError);
    }
    std::vector<LibraryCamera> cameras;
    const auto profiles = CameraProfileCatalog::scan(directory);
    for (const auto& profile : profiles) {
        LibraryCamera camera;
        camera.key = profile.filePath.stem().string();
        camera.filePath = profile.filePath;
        camera.config = profile.config;
        camera.config.id = camera.key;
        camera.usable = profile.startable;
        camera.error = profile.error;
        cameras.push_back(std::move(camera));
    }
    return cameras;
}

std::string CameraLibrary::new_key(const std::filesystem::path& directory) {
    std::error_code ignored;
    std::filesystem::create_directories(directory, ignored);
    int next = 1;
    for (const auto& entry : std::filesystem::directory_iterator(directory, ignored)) {
        const auto stem = entry.path().stem().string();
        if (stem.rfind("cam-", 0) != 0) continue;
        try {
            next = std::max(next, std::stoi(stem.substr(4)) + 1);
        } catch (...) {
            // 非 cam-N 命名的稳定键不参与编号推导。
        }
    }
    char key[16]{};
    std::snprintf(key, sizeof(key), "cam-%04d", next);
    return key;
}

bool CameraLibrary::save(const std::filesystem::path& directory, const CameraConfig& config, std::string& error) {
    const auto validation = validate(config);
    if (!validation.valid()) {
        error = validation.errors.front();
        return false;
    }
    std::error_code ignored;
    std::filesystem::create_directories(directory, ignored);
    const auto target = directory / (config.id + ".json");
    const auto temporary = directory / (config.id + ".json.tmp");
    const auto backup = directory / (config.id + ".json.bak");
    // 先写临时文件，再把旧文件移到 .bak，替换成功后才删除备份；
    // 任何一步失败都能用备份还原，避免 Windows 上 rename 不能覆盖导致的配置丢失。
    std::filesystem::remove(backup, ignored);
    if (!write_file(temporary, config_to_json(config))) {
        error = "无法写入临时配置文件";
        return false;
    }
    if (std::filesystem::exists(target, ignored)) {
        std::error_code backupError;
        std::filesystem::rename(target, backup, backupError);
        if (backupError) {
            error = "配置文件备份失败：" + backupError.message();
            return false;
        }
    }
    std::error_code renameError;
    std::filesystem::rename(temporary, target, renameError);
    if (renameError) {
        std::error_code restoreError;
        if (std::filesystem::exists(backup, ignored)) std::filesystem::rename(backup, target, restoreError);
        error = "配置文件替换失败：" + renameError.message();
        return false;
    }
    std::filesystem::remove(backup, ignored);
    return true;
}

bool CameraLibrary::remove(const std::filesystem::path& directory, const std::string& key, std::string& error) {
    std::error_code code;
    const auto path = directory / (key + ".json");
    std::error_code existsError;
    if (!std::filesystem::exists(path, existsError)) {
        error = "配置文件不存在";
        return false;
    }
    std::filesystem::remove(path, code);
    if (code) {
        error = "删除配置文件失败：" + code.message();
        return false;
    }
    return true;
}

ImportResult CameraLibrary::import_legacy(const std::filesystem::path& directory,
                                          const std::filesystem::path& legacyDirectory) {
    ImportResult result;
    std::error_code ignored;
    if (!std::filesystem::exists(legacyDirectory, ignored)) return result;
    std::filesystem::create_directories(directory, ignored);

    const auto profiles = CameraProfileCatalog::scan(legacyDirectory);
    for (const auto& profile : profiles) {
        const auto key = profile.filePath.stem().string();
        if (std::filesystem::exists(directory / (key + ".json"), ignored)) {
            ++result.skipped;
            continue;
        }
        if (!profile.startable) {
            ++result.skipped;
            result.skippedDetails.push_back(profile.filePath.string() + " " + profile.error);
            continue;
        }
        auto config = profile.config;
        config.id = key;
        std::string error;
        if (!save(directory, config, error)) {
            ++result.skipped;
            result.skippedDetails.push_back(profile.filePath.string() + " " + error);
            continue;
        }
        ++result.imported;
    }
    return result;
}

} // namespace camera::core

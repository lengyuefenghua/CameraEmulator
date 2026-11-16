#include "core/camera_profile_catalog.hpp"

#include "core/config_json.hpp"
#include "core/validation.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace camera::core {
namespace {
std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open JSON file");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

bool has_extension(const std::filesystem::path& path, std::string_view expected) {
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return extension == expected;
}

bool is_image_file(const std::filesystem::path& path) {
    return has_extension(path, ".bmp") || has_extension(path, ".png") || has_extension(path, ".jpg") ||
           has_extension(path, ".jpeg");
}

bool is_json(const std::filesystem::path& path) { return has_extension(path, ".json"); }

bool contains_image(const std::filesystem::path& directory) {
    std::error_code error;
    for (std::filesystem::directory_iterator iterator(directory, error), end; !error && iterator != end; iterator.increment(error)) {
        std::error_code fileError;
        if (iterator->is_regular_file(fileError) && !fileError && is_image_file(iterator->path())) return true;
    }
    return false;
}

void validate_image_source(const CameraConfig& config) {
    if (config.imageSource == "builtin" || config.imageSource == "builtin-gradient-grid") {
        if (config.builtinPattern != "gradient" && config.builtinPattern != "checkerboard" &&
            config.builtinPattern != "colorbars") {
            throw std::runtime_error("unknown builtinPattern: " + config.builtinPattern);
        }
        return;
    }
    if (!config.imageSource.empty() && config.imageSource != "file") {
        throw std::runtime_error("unknown imageSource: " + config.imageSource);
    }
    const std::filesystem::path imagePath = path_from_utf8(config.imagePath);
    if (!imagePath.is_absolute()) throw std::runtime_error("imagePath must be absolute");
    std::error_code error;
    if (std::filesystem::is_regular_file(imagePath, error) && !error) {
        if (!is_image_file(imagePath)) throw std::runtime_error("imagePath file must be BMP/PNG/JPG");
        return;
    }
    error.clear();
    if (std::filesystem::is_directory(imagePath, error) && !error) {
        if (!contains_image(imagePath)) throw std::runtime_error("imagePath directory contains no BMP/PNG/JPG files");
        return;
    }
    throw std::runtime_error("imagePath does not exist or is not a regular file or directory");
}
} // namespace

std::vector<CameraProfile> CameraProfileCatalog::scan(const std::filesystem::path& directory) {
    std::vector<CameraProfile> profiles;
    std::error_code error;
    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator iterator(directory, error), end; !error && iterator != end; iterator.increment(error)) {
        std::error_code fileError;
        const auto path = iterator->path();
        // 用户参数集与相机档案同为 .json，但不应出现在相机列表里。
        if (iterator->is_regular_file(fileError) && !fileError && is_json(path) &&
            !path.filename().string().ends_with(".userset.json")) {
            files.push_back(path);
        }
    }
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
        CameraProfile profile;
        profile.filePath = file;
        try {
            profile.config = config_from_json(read_file(file));
            validate_image_source(profile.config);
            const auto validation = validate(profile.config);
            if (!validation.valid()) throw std::runtime_error(validation.errors.front());
            profile.startable = true;
        } catch (const std::exception& exception) {
            profile.error = exception.what();
        }
        profiles.push_back(std::move(profile));
    }
    return profiles;
}

} // namespace camera::core

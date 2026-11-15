#include "core/camera_profile_catalog.hpp"

#include "core/validation.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <regex>
#include <stdexcept>
#include <string_view>

namespace camera::core {
namespace {
std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open JSON file");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::string unescape_json_string(const std::string& value);

std::string string_field(const std::string& json, const char* name) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:\\s*\\\"([^\\\"]*)\\\"");
    std::smatch match;
    if (!std::regex_search(json, match, field)) throw std::runtime_error(std::string("missing or invalid field: ") + name);
    return unescape_json_string(match[1].str());
}

bool optional_bool_field(const std::string& json, const char* name, bool fallback) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:\\s*(true|false)");
    std::smatch match;
    if (!std::regex_search(json, match, field)) return fallback;
    return match[1].str() == "true";
}

std::string unescape_json_string(const std::string& value) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (value[index] == '\\' && index + 1 < value.size()) {
            const auto next = value[++index];
            switch (next) {
            case 'n': result.push_back('\n'); break;
            case 't': result.push_back('\t'); break;
            case 'r': result.push_back('\r'); break;
            default:
                // 非 JSON 转义（如手写 JSON 里的 C:\Users）保留反斜杠，避免路径被破坏。
                result.push_back('\\');
                result.push_back(next);
                break;
            }
        } else {
            result.push_back(value[index]);
        }
    }
    return result;
}

std::string optional_string_field(const std::string& json, const char* name) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:\\s*\\\"([^\\\"]*)\\\"");
    std::smatch match;
    // GUI 用 QJsonDocument 保存时会把 Windows 路径的 \ 转义为 \\，这里需要反转义。
    return std::regex_search(json, match, field) ? unescape_json_string(match[1].str()) : std::string{};
}

std::uint32_t unsigned_field(const std::string& json, const char* name) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:\\s*([0-9]+)");
    std::smatch match;
    if (!std::regex_search(json, match, field)) throw std::runtime_error(std::string("missing or invalid field: ") + name);
    const auto value = std::stoull(match[1].str());
    if (value > 0xffffffffull) throw std::runtime_error(std::string("field exceeds range: ") + name);
    return static_cast<std::uint32_t>(value);
}

std::uint16_t port_field(const std::string& json, const char* name) {
    const auto value = unsigned_field(json, name);
    if (value > 65535u) throw std::runtime_error(std::string("field exceeds port range: ") + name);
    return static_cast<std::uint16_t>(value);
}

bool has_extension(const std::filesystem::path& path, std::string_view expected) {
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return extension == expected;
}

bool is_bmp(const std::filesystem::path& path) { return has_extension(path, ".bmp"); }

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

CameraConfig parse_config(const std::string& json) {
    if (unsigned_field(json, "schemaVersion") != 1) throw std::runtime_error("unsupported schemaVersion");
    CameraConfig config;
    config.id = string_field(json, "id");
    config.vendor = string_field(json, "vendor");
    config.model = string_field(json, "model");
    config.serial = string_field(json, "serial");
    config.version = string_field(json, "version");
    config.manufacturerInfo = string_field(json, "manufacturerInfo");
    config.ip = Ipv4Address::parse(string_field(json, "ip"));
    config.subnetMask = Ipv4Address::parse(string_field(json, "subnetMask"));
    config.gateway = Ipv4Address::parse(string_field(json, "gateway"));
    config.httpPort = port_field(json, "httpPort");
    config.gvspPort = port_field(json, "gvspPort");
    config.width = unsigned_field(json, "width");
    config.height = unsigned_field(json, "height");
    config.pixelFormat = static_cast<PixelFormat>(unsigned_field(json, "pixelFormat"));
    config.packetSize = unsigned_field(json, "packetSize");
    config.packetDelay = unsigned_field(json, "packetDelay");
    config.heartbeatTimeoutMs = unsigned_field(json, "heartbeatTimeoutMs");
    config.frameRate = unsigned_field(json, "frameRate");
    config.imageSource = optional_string_field(json, "imageSource");
    config.imagePath = optional_string_field(json, "imagePath");
    config.builtinPattern = optional_string_field(json, "builtinPattern");
    if (config.builtinPattern.empty()) config.builtinPattern = "gradient";
    config.builtinColor = optional_bool_field(json, "builtinColor", false);
    config.imageCache = optional_bool_field(json, "imageCache", true);
    return config;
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
            profile.config = parse_config(read_file(file));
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

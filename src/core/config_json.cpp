#include "core/config_json.hpp"

#include <cctype>
#include <cstdint>
#include <regex>
#include <stdexcept>
#include <string>
#include <string_view>

namespace camera::core {
namespace {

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
            case '"': result.push_back('"'); break;
            case '\\': result.push_back('\\'); break;
            default:
                // 非 JSON 转义（手写 JSON 里的 C:\Users）保留反斜杠，避免路径被破坏。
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

std::string escape_json_string(const std::string& value) {
    std::string result;
    result.reserve(value.size() + 8);
    for (const auto character : value) {
        switch (character) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default: result.push_back(character); break;
        }
    }
    return result;
}

std::string string_field(const std::string& json, const char* name) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:\\s*\\\"([^\\\"]*)\\\"");
    std::smatch match;
    if (!std::regex_search(json, match, field)) {
        throw std::runtime_error(std::string("missing or invalid field: ") + name);
    }
    return unescape_json_string(match[1].str());
}

std::string optional_string_field(const std::string& json, const char* name) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:\\s*\\\"([^\\\"]*)\\\"");
    std::smatch match;
    // GUI 写的 Windows 路径会把 \ 转义成 \\，这里需要反转义。
    return std::regex_search(json, match, field) ? unescape_json_string(match[1].str()) : std::string{};
}

bool optional_bool_field(const std::string& json, const char* name, bool fallback) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:\\s*(true|false)");
    std::smatch match;
    if (!std::regex_search(json, match, field)) return fallback;
    return match[1].str() == "true";
}

std::uint32_t unsigned_field(const std::string& json, const char* name) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:\\s*([0-9]+)");
    std::smatch match;
    if (!std::regex_search(json, match, field)) {
        throw std::runtime_error(std::string("missing or invalid field: ") + name);
    }
    const auto value = std::stoull(match[1].str());
    if (value > 0xffffffffull) throw std::runtime_error(std::string("field exceeds range: ") + name);
    return static_cast<std::uint32_t>(value);
}

std::uint32_t optional_unsigned_field(const std::string& json, const char* name, std::uint32_t fallback) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:\\s*([0-9]+)");
    std::smatch match;
    if (!std::regex_search(json, match, field)) return fallback;
    const auto value = std::stoull(match[1].str());
    if (value > 0xffffffffull) throw std::runtime_error(std::string("field exceeds range: ") + name);
    return static_cast<std::uint32_t>(value);
}

std::uint16_t port_field(const std::string& json, const char* name) {
    const auto value = unsigned_field(json, name);
    if (value > 65535u) throw std::runtime_error(std::string("field exceeds port range: ") + name);
    return static_cast<std::uint16_t>(value);
}

std::map<std::string, std::uint32_t> optional_uint_map_field(const std::string& json, const char* name) {
    const std::regex field("\\\"" + std::string(name) + "\\\"\\s*:");
    auto fieldMatch = std::sregex_iterator(json.begin(), json.end(), field);
    if (fieldMatch == std::sregex_iterator()) return {};
    const auto property = *fieldMatch++;
    if (fieldMatch != std::sregex_iterator()) {
        throw std::runtime_error(std::string("duplicate field: ") + name);
    }

    std::map<std::string, std::uint32_t> values;
    const std::string_view input(json);
    auto position = static_cast<std::size_t>(property.position() + property.length());
    const auto skip_space = [&input](std::size_t& index) {
        while (index < input.size() && std::isspace(static_cast<unsigned char>(input[index]))) ++index;
    };
    const auto invalid = [name] {
        throw std::runtime_error(std::string("invalid field: ") + name);
    };
    skip_space(position);
    if (position >= input.size() || input[position++] != '{') invalid();
    skip_space(position);
    if (position < input.size() && input[position] == '}') return values;

    while (position < input.size()) {
        if (input[position++] != '"') invalid();
        const auto keyBegin = position;
        const auto is_letter = [](char value) {
            return (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') || value == '_';
        };
        const auto is_key_character = [&is_letter](char value) {
            return is_letter(value) || (value >= '0' && value <= '9');
        };
        if (position >= input.size() || !is_letter(input[position])) invalid();
        while (position < input.size() && is_key_character(input[position])) ++position;
        if (position >= input.size() || input[position++] != '"') invalid();
        const auto key = std::string(input.substr(keyBegin, position - keyBegin - 1));
        skip_space(position);
        if (position >= input.size() || input[position++] != ':') invalid();
        skip_space(position);

        const auto valueBegin = position;
        while (position < input.size() && input[position] >= '0' && input[position] <= '9') ++position;
        if (valueBegin == position || (position - valueBegin > 1 && input[valueBegin] == '0')) invalid();
        const auto parsed = std::stoull(std::string(input.substr(valueBegin, position - valueBegin)));
        if (parsed > 0xffffffffull || !values.emplace(key, static_cast<std::uint32_t>(parsed)).second) invalid();

        skip_space(position);
        if (position < input.size() && input[position] == '}') return values;
        if (position >= input.size() || input[position++] != ',') invalid();
        skip_space(position);
    }
    invalid();
    return {};
}

void append_string(std::string& out, const char* key, const std::string& value) {
    out += "  \"";
    out += key;
    out += "\": \"";
    out += escape_json_string(value);
    out += "\",\n";
}

void append_uint(std::string& out, const char* key, std::uint64_t value) {
    out += "  \"";
    out += key;
    out += "\": ";
    out += std::to_string(value);
    out += ",\n";
}

} // namespace

std::string truncate_utf8(std::string value, std::size_t limit) {
    if (value.size() <= limit) return value;
    std::size_t cut = limit;
    // 退到 UTF-8 字符边界，避免把多字节字符切成半个。
    while (cut > 0 && (static_cast<unsigned char>(value[cut]) & 0xC0) == 0x80) --cut;
    value.resize(cut);
    return value;
}

std::string config_to_json(const CameraConfig& config) {
    std::string out = "{\n";
    append_uint(out, "schemaVersion", 1);
    append_string(out, "id", config.id);
    append_string(out, "name", config.name);
    append_string(out, "sensorType", config.sensorType == SensorType::Line ? "line" : "area");
    append_string(out, "vendor", config.vendor);
    append_string(out, "model", config.model);
    append_string(out, "serial", config.serial);
    append_string(out, "version", config.version);
    append_string(out, "manufacturerInfo", config.manufacturerInfo);
    append_string(out, "ip", config.ip.to_string());
    append_string(out, "subnetMask", config.subnetMask.to_string());
    append_string(out, "gateway", config.gateway.to_string());
    append_uint(out, "httpPort", config.httpPort);
    append_uint(out, "gvspPort", config.gvspPort);
    append_uint(out, "width", config.width);
    append_uint(out, "height", config.height);
    if (config.sensorWidth != 0) append_uint(out, "sensorWidth", config.sensorWidth);
    if (config.sensorHeight != 0) append_uint(out, "sensorHeight", config.sensorHeight);
    append_uint(out, "pixelFormat", static_cast<std::uint32_t>(config.pixelFormat));
    append_uint(out, "packetSize", config.packetSize);
    append_uint(out, "packetDelay", config.packetDelay);
    append_uint(out, "heartbeatTimeoutMs", config.heartbeatTimeoutMs);
    append_uint(out, "frameRate", config.frameRate);
    if (!config.imageSource.empty()) append_string(out, "imageSource", config.imageSource);
    append_string(out, "imagePath", config.imagePath);
    append_string(out, "builtinPattern", config.builtinPattern);
    out += config.builtinColor ? "  \"builtinColor\": true,\n" : "  \"builtinColor\": false,\n";
    if (!config.clientParameterDefaults.empty()) {
        out += "  \"clientParameterDefaults\": {\n";
        for (auto it = config.clientParameterDefaults.begin(); it != config.clientParameterDefaults.end(); ++it) {
            out += "    \"" + it->first + "\": " + std::to_string(it->second);
            if (std::next(it) != config.clientParameterDefaults.end()) out += ",";
            out += "\n";
        }
        out += "  },\n";
    }
    out += config.imageCache ? "  \"imageCache\": true\n" : "  \"imageCache\": false\n";
    out += "}\n";
    return out;
}

CameraConfig config_from_json(const std::string& json) {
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
    config.sensorWidth = optional_unsigned_field(json, "sensorWidth", 0);
    config.sensorHeight = optional_unsigned_field(json, "sensorHeight", 0);
    config.pixelFormat = static_cast<PixelFormat>(unsigned_field(json, "pixelFormat"));
    config.packetSize = unsigned_field(json, "packetSize");
    config.packetDelay = unsigned_field(json, "packetDelay");
    config.heartbeatTimeoutMs = unsigned_field(json, "heartbeatTimeoutMs");
    config.frameRate = unsigned_field(json, "frameRate");
    const auto sensorType = optional_string_field(json, "sensorType");
    config.sensorType = sensorType == "line" ? SensorType::Line : SensorType::Area;
    const auto name = optional_string_field(json, "name");
    config.name = name.empty() ? truncate_utf8(config.id, 16) : name;
    config.imageSource = optional_string_field(json, "imageSource");
    config.imagePath = optional_string_field(json, "imagePath");
    config.builtinPattern = optional_string_field(json, "builtinPattern");
    if (config.builtinPattern.empty()) config.builtinPattern = "gradient";
    config.builtinColor = optional_bool_field(json, "builtinColor", false);
    config.imageCache = optional_bool_field(json, "imageCache", true);
    config.clientParameterDefaults = optional_uint_map_field(json, "clientParameterDefaults");
    return config;
}

} // namespace camera::core

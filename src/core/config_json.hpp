#pragma once

#include "core/camera_model.hpp"

#include <string>

namespace camera::core {

// 相机配置 JSON 的唯一编解码入口：相机库、导出配置与旧档案导入共用。
[[nodiscard]] std::string config_to_json(const CameraConfig& config);
// 解析失败抛出 std::runtime_error；缺失 name/sensorType 时按旧档案兼容补齐。
[[nodiscard]] CameraConfig config_from_json(const std::string& json);
// 把 UTF-8 字符串截到不超过 limit 字节，且不切断多字节字符。
[[nodiscard]] std::string truncate_utf8(std::string value, std::size_t limit);

} // namespace camera::core

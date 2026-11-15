#pragma once

#include <spdlog/spdlog.h>

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace camera::infra {

class Logging final {
public:
    static void initialize(std::string_view logDirectory, spdlog::level::level_enum level);
    static void shutdown() noexcept;
    static void set_level(spdlog::level::level_enum level) noexcept;
    [[nodiscard]] static spdlog::level::level_enum level() noexcept;
    static void write(spdlog::level::level_enum level, std::string_view module,
                      std::string_view source, std::string_view message) noexcept;
    // Trace 全量诊断用：大写十六进制字节串，超过上限截断并标注。
    [[nodiscard]] static std::string hex(std::span<const std::byte> bytes, std::size_t limit = 512);

private:
    static std::shared_ptr<spdlog::logger> logger_;
};

} // namespace camera::infra

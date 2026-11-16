#pragma once

#include <spdlog/spdlog.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace camera::infra {

class Logging final {
public:
    // 界面日志面板订阅：回调在写盘之后按调用线程触发，界面需自行切到 UI 线程。
    using LogSink = std::function<void(spdlog::level::level_enum, const std::string&)>;
    static void initialize(std::string_view logDirectory, spdlog::level::level_enum level);
    static void shutdown() noexcept;
    static void set_level(spdlog::level::level_enum level) noexcept;
    [[nodiscard]] static spdlog::level::level_enum level() noexcept;
    static void write(spdlog::level::level_enum level, std::string_view module,
                      std::string_view source, std::string_view message) noexcept;
    [[nodiscard]] static std::uint64_t subscribe(LogSink sink);
    static void unsubscribe(std::uint64_t id) noexcept;
    // Trace 全量诊断用：大写十六进制字节串，超过上限截断并标注。
    [[nodiscard]] static std::string hex(std::span<const std::byte> bytes, std::size_t limit = 512);

private:
    static std::shared_ptr<spdlog::logger> logger_;
};

} // namespace camera::infra

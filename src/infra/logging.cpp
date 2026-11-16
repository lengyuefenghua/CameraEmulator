#include "infra/logging.hpp"

#include <spdlog/sinks/basic_file_sink.h>
#include <iostream>
#include <algorithm>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace camera::infra {
namespace {

std::mutex loggerMutex;
std::mutex sinkMutex;
std::vector<std::pair<std::uint64_t, Logging::LogSink>> sinks;
std::uint64_t nextSinkId = 1;
std::filesystem::path logDirectory;
std::string currentDay;
spdlog::level::level_enum currentLevel = spdlog::level::info;

std::string local_day() {
    const auto now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    char text[16]{};
    std::strftime(text, sizeof(text), "%Y-%m-%d", &local);
    return text;
}

// 按本地日期写 camera-emulator-YYYY-MM-DD.log；跨日自动切换到新文件，旧文件永久保留。
std::shared_ptr<spdlog::logger> make_daily_logger_locked(const std::string& day) {
    const auto fileSink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(
        (logDirectory / ("camera-emulator-" + day + ".log")).string(), false);
    auto logger = std::make_shared<spdlog::logger>("camera-emulator", fileSink);
    logger->set_pattern("%Y-%m-%dT%H:%M:%S.%e %^%l%$ %v");
    logger->set_level(currentLevel);
    logger->flush_on(spdlog::level::err);
    spdlog::drop("camera-emulator");
    spdlog::set_default_logger(logger);
    return logger;
}

} // namespace

std::shared_ptr<spdlog::logger> Logging::logger_;

void Logging::initialize(std::string_view directory, spdlog::level::level_enum level) {
    std::lock_guard lock(loggerMutex);
    if (logger_) return;

    if (directory.empty()) throw std::invalid_argument("log directory must not be empty");
    logDirectory = std::filesystem::path{std::string(directory)};
    std::filesystem::create_directories(logDirectory);
    currentLevel = level;
    try {
        currentDay = local_day();
        logger_ = make_daily_logger_locked(currentDay);
    } catch (...) {
        std::clog << "ERROR Logging initialize EXE 同级日志目录不可写：" << logDirectory.string() << '\n';
    }
}

void Logging::shutdown() noexcept {
    std::lock_guard lock(loggerMutex);
    if (!logger_) return;
    logger_->flush();
    spdlog::drop("camera-emulator");
    logger_.reset();
    currentDay.clear();
}

void Logging::write(spdlog::level::level_enum level, std::string_view module,
                    std::string_view source, std::string_view message) noexcept {
    try {
        {
            std::lock_guard lock(loggerMutex);
            if (logger_) {
                const auto today = local_day();
                if (today != currentDay) {
                    logger_ = make_daily_logger_locked(today);
                    currentDay = today;
                }
                logger_->log(level, "{} {} {}", module, source, message);
                if (level >= spdlog::level::err) logger_->flush();
            } else if (level >= spdlog::level::err) {
                std::clog << "ERROR " << module << ' ' << source << ' ' << message << '\n';
            }
        }
        // 订阅回调在锁外执行，避免界面回调里再次写日志时死锁。
        std::vector<LogSink> targets;
        {
            std::lock_guard lock(sinkMutex);
            targets.reserve(sinks.size());
            for (const auto& entry : sinks) targets.push_back(entry.second);
        }
        if (targets.empty()) return;
        std::string text;
        text.reserve(module.size() + source.size() + message.size() + 2);
        text.append(module).append(" ").append(source).append(" ").append(message);
        for (auto& sink : targets) {
            try {
                sink(level, text);
            } catch (...) {
            }
        }
    } catch (...) {
    }
}

std::uint64_t Logging::subscribe(LogSink sink) {
    std::lock_guard lock(sinkMutex);
    const auto id = nextSinkId++;
    sinks.emplace_back(id, std::move(sink));
    return id;
}

void Logging::unsubscribe(std::uint64_t id) noexcept {
    std::lock_guard lock(sinkMutex);
    sinks.erase(std::remove_if(sinks.begin(), sinks.end(),
                               [id](const auto& entry) { return entry.first == id; }),
                sinks.end());
}

void Logging::set_level(spdlog::level::level_enum level) noexcept {
    std::lock_guard lock(loggerMutex);
    currentLevel = level;
    if (logger_) logger_->set_level(level);
}

std::string Logging::hex(std::span<const std::byte> bytes, std::size_t limit) {
    static constexpr char digits[] = "0123456789ABCDEF";
    const auto count = std::min(bytes.size(), limit);
    std::string result;
    result.reserve(count * 3 + 16);
    for (std::size_t index = 0; index < count; ++index) {
        if (index != 0) result.push_back(' ');
        const auto value = std::to_integer<unsigned int>(bytes[index]);
        result.push_back(digits[(value >> 4) & 0x0f]);
        result.push_back(digits[value & 0x0f]);
    }
    if (bytes.size() > limit) result += " truncated=1";
    return result;
}

spdlog::level::level_enum Logging::level() noexcept {
    std::lock_guard lock(loggerMutex);
    return logger_ ? logger_->level() : spdlog::level::off;
}

} // namespace camera::infra

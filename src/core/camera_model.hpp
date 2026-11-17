#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string_view>
#include <string>

namespace camera::core {

enum class PixelFormat : std::uint32_t {
    Mono8 = 17301505,
    RGB8 = 35127316,
    BayerGR8 = 0x01080008,
    BayerRG8 = 0x01080009,
    BayerGB8 = 0x0108000A,
    BayerBG8 = 0x0108000B
};

// GUI 以 UTF-8 保存路径；Windows 下必须显式按 UTF-8 构造 path，避免中文路径被按 ANSI 解释。
inline std::filesystem::path path_from_utf8(std::string_view text) {
    const auto* begin = reinterpret_cast<const char8_t*>(text.data());
    return std::filesystem::path(std::u8string(begin, begin + text.size()));
}

struct Ipv4Address {
    std::uint8_t a{};
    std::uint8_t b{};
    std::uint8_t c{};
    std::uint8_t d{};

    [[nodiscard]] std::uint32_t host_value() const noexcept;
    [[nodiscard]] std::string to_string() const;
    [[nodiscard]] bool is_loopback() const noexcept;
    static Ipv4Address parse(const std::string& text);
};

enum class SensorType { Area, Line };

// 单帧内存上限：产品上限 8192×8192 RGB8 为 192 MiB，留出余量取 1024 MiB。
inline constexpr std::uint64_t kMaxFrameBytes = 1024ull * 1024 * 1024;
// 产品分辨率上限：8192 是 INOMV 在 1444 字节包下可靠接收的边界（9K 已开始整帧丢弃）。
inline constexpr std::uint32_t kMaxImageDimension = 8192;

struct CameraConfig {
    // id 是相机库的稳定键（文件名），不面向用户；name 是列表显示名。
    std::string id{"cam1"};
    std::string name{"面阵黑白-01"};
    SensorType sensorType{SensorType::Area};
    std::string vendor{"VirtualCamera"};
    std::string model{"vc-640"};
    std::string serial{"CE000001"};
    std::string version{"1.0.0"};
    std::string manufacturerInfo{"VirtualCamera"};
    Ipv4Address ip{127, 0, 0, 2};
    Ipv4Address subnetMask{255, 0, 0, 0};
    Ipv4Address gateway{0, 0, 0, 0};
    std::uint16_t httpPort{8000};
    std::uint16_t gvspPort{3957};
    std::uint32_t width{640};
    // 传感器物理尺寸；0 表示由图像源推导（BMP 头），否则作为 RoI 上限。
    std::uint32_t sensorWidth{};
    std::uint32_t sensorHeight{};
    std::uint32_t height{480};
    PixelFormat pixelFormat{PixelFormat::Mono8};
    std::uint32_t packetSize{1400};
    std::uint32_t packetDelay{0};
    std::uint32_t heartbeatTimeoutMs{3000};
    std::uint32_t frameRate{10};
    // 图像源：builtin（内置图案）| file（本地图，缺省）；旧值 builtin-gradient-grid 继续兼容。
    std::string imageSource;
    std::string imagePath;
    // 内置图案：gradient | checkerboard | colorbars；builtinColor 决定是否彩色。
    std::string builtinPattern{"gradient"};
    bool builtinColor{false};
    // 本地图是否在启动时一次性解码进内存（目录预载上限 512MB）。
    bool imageCache{true};
    // 仅存储未由上方强类型字段承载的客户端默认特征值。
    std::map<std::string, std::uint32_t> clientParameterDefaults;
};

enum class RuntimeState { Stopped, Initializing, Running, Error };

struct RuntimeStatus {
    RuntimeState state{RuntimeState::Stopped};
    std::uint64_t frameCount{};
    std::uint64_t droppedFrames{};
    std::uint32_t currentFrameRate{};
    std::string lastError;
};

} // namespace camera::core

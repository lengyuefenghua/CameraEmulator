#pragma once

#include "core/camera_model.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace camera::protocol {

struct GvspFrameInfo {
    std::uint16_t streamChannel{};
    std::uint16_t blockId{};
    std::uint32_t width{};
    std::uint32_t height{};
    core::PixelFormat pixelFormat{core::PixelFormat::Mono8};
};

class GvspCodec final {
public:
    [[nodiscard]] static std::vector<std::byte> leader(const GvspFrameInfo& info);
    [[nodiscard]] static std::vector<std::byte> payload(std::uint16_t streamChannel, std::uint16_t blockId,
                                                        std::uint32_t packetId, std::span<const std::byte> data,
                                                        bool last);
    [[nodiscard]] static std::vector<std::byte> trailer(std::uint16_t streamChannel, std::uint16_t blockId,
                                                        std::uint32_t packetId, std::uint32_t height = 0);
    // 原地写入：供发送缓冲直接组包，避免逐包堆分配与额外拷贝。返回写入字节数。
    static std::size_t leader_into(std::byte* out, const GvspFrameInfo& info);
    static std::size_t payload_into(std::byte* out, std::uint16_t blockId, std::uint32_t packetId,
                                    std::span<const std::byte> data);
    static std::size_t trailer_into(std::byte* out, std::uint16_t blockId, std::uint32_t packetId,
                                    std::uint32_t height);
};

} // namespace camera::protocol

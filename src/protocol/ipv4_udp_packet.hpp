#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace camera::protocol {

struct Ipv4UdpDatagram {
    std::uint32_t sourceAddress{};
    std::uint32_t destinationAddress{};
    std::uint16_t sourcePort{};
    std::uint16_t destinationPort{};
    std::vector<std::byte> payload;
};

class Ipv4UdpPacketCodec final {
public:
    [[nodiscard]] static std::optional<Ipv4UdpDatagram> decode(std::span<const std::byte> packet);
    [[nodiscard]] static std::vector<std::byte> encode(const Ipv4UdpDatagram& datagram);
    // 原地写 IP+UDP 头（负载由调用方放在 out+28），返回整包字节数；避免逐包堆分配。
    static std::size_t write_header(std::byte* out, std::uint32_t sourceAddress, std::uint32_t destinationAddress,
                                    std::uint16_t sourcePort, std::uint16_t destinationPort, std::size_t payloadSize);
};

} // namespace camera::protocol

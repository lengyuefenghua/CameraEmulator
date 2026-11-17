#include "protocol/gvsp_codec.hpp"

#include <algorithm>

namespace camera::protocol {
namespace {
constexpr std::uint32_t kContentLeader = 1;
constexpr std::uint32_t kContentTrailer = 2;
constexpr std::uint32_t kContentPayload = 3;
constexpr std::uint16_t kImagePayloadType = 1;

void put_be16(std::byte* out, std::uint16_t value) {
    out[0] = static_cast<std::byte>(value >> 8);
    out[1] = static_cast<std::byte>(value);
}
void put_be32(std::byte* out, std::uint32_t value) {
    out[0] = static_cast<std::byte>(value >> 24);
    out[1] = static_cast<std::byte>(value >> 16);
    out[2] = static_cast<std::byte>(value >> 8);
    out[3] = static_cast<std::byte>(value);
}
void put_header(std::byte* out, std::uint16_t block, std::uint32_t packetId, std::uint32_t content) {
    put_be16(out, 0); // GVSP status
    put_be16(out + 2, block);
    put_be32(out + 4, (content << 24) | (packetId & 0x00ffffff));
}
} // namespace

std::vector<std::byte> GvspCodec::leader(const GvspFrameInfo& info) {
    std::vector<std::byte> result(8 + 36);
    leader_into(result.data(), info);
    return result;
}

std::size_t GvspCodec::leader_into(std::byte* out, const GvspFrameInfo& info) {
    put_header(out, info.blockId, 0, kContentLeader);
    auto* data = out + 8;
    put_be16(data, 0);
    put_be16(data + 2, kImagePayloadType);
    put_be32(data + 4, 0);
    put_be32(data + 8, 0);
    put_be32(data + 12, static_cast<std::uint32_t>(info.pixelFormat));
    put_be32(data + 16, info.width);
    put_be32(data + 20, info.height);
    put_be32(data + 24, 0);
    put_be32(data + 28, 0);
    put_be16(data + 32, 0);
    put_be16(data + 34, 0);
    return 8 + 36;
}

std::vector<std::byte> GvspCodec::payload(std::uint16_t, std::uint16_t blockId, std::uint32_t packetId,
                                          std::span<const std::byte> data, bool last) {
    (void)last;
    std::vector<std::byte> result(8 + data.size());
    payload_into(result.data(), blockId, packetId, data);
    return result;
}

std::size_t GvspCodec::payload_into(std::byte* out, std::uint16_t blockId, std::uint32_t packetId,
                                    std::span<const std::byte> data) {
    put_header(out, blockId, packetId, kContentPayload);
    std::copy(data.begin(), data.end(), out + 8);
    return 8 + data.size();
}

std::vector<std::byte> GvspCodec::trailer(std::uint16_t, std::uint16_t blockId, std::uint32_t packetId,
                                          std::uint32_t height) {
    std::vector<std::byte> result(8 + 8);
    trailer_into(result.data(), blockId, packetId, height);
    return result;
}

std::size_t GvspCodec::trailer_into(std::byte* out, std::uint16_t blockId, std::uint32_t packetId,
                                    std::uint32_t height) {
    put_header(out, blockId, packetId, kContentTrailer);
    put_be32(out + 8, kImagePayloadType);
    // Dahua/INOVANCE 的 GenTL 从 trailer 的 data0 取帧高，标准镜像 trailer 该字段为保留。
    put_be32(out + 12, height);
    return 8 + 8;
}

} // namespace camera::protocol

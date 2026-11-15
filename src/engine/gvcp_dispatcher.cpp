#include "engine/gvcp_dispatcher.hpp"

#include "core/register_addresses.hpp"

#include "infra/logging.hpp"
#include "protocol/genicam_xml_generator.hpp"

using camera::infra::Logging;

#include <algorithm>
#include <cstring>
#include <span>
#include <sstream>
#include <string_view>

namespace camera::engine {
namespace {
constexpr std::uint16_t kReadRegister = 0x0080;
constexpr std::uint16_t kReadRegisterAck = 0x0081;
constexpr std::uint16_t kWriteRegister = 0x0082;
constexpr std::uint16_t kWriteRegisterAck = 0x0083;
constexpr std::uint16_t kReadMemory = 0x0084;
constexpr std::uint16_t kReadMemoryAck = 0x0085;
constexpr std::uint16_t kWriteMemory = 0x0086;
constexpr std::uint16_t kWriteMemoryAck = 0x0087;
constexpr std::uint16_t kDiscovery = 0x0002;
constexpr std::uint16_t kNotImplemented = 1;
constexpr std::uint16_t kInvalidParameter = 2;
constexpr std::uint16_t kInvalidAccess = 3;
constexpr std::uint16_t kAccessDenied = 6;
constexpr std::uint32_t kXmlUrl0 = 0x200;
constexpr std::uint32_t kXmlUrlSize = 512;
constexpr std::uint32_t kXmlUrl1 = 0x400;
constexpr std::uint32_t kXmlData = 0x2000;

void put_be32(std::byte* out, std::uint32_t value) {
    out[0] = static_cast<std::byte>(value >> 24);
    out[1] = static_cast<std::byte>(value >> 16);
    out[2] = static_cast<std::byte>(value >> 8);
    out[3] = static_cast<std::byte>(value);
}

void put_text(std::array<std::byte, 0xf8>& out, std::size_t offset, std::size_t length, std::string_view text) {
    const auto count = std::min(length, text.size());
    std::memcpy(out.data() + offset, text.data(), count);
}

void log_dispatch(const char* level, const std::string& source, const std::string& message) {
    const auto parsedLevel = std::string_view(level) == "ERROR" ? spdlog::level::err
        : std::string_view(level) == "WARN" ? spdlog::level::warn : spdlog::level::info;
    Logging::write(parsedLevel, "GvcpDispatcher", source, message);
}

} // namespace

GvcpDispatcher::GvcpDispatcher(core::RegisterMap& registers, SessionController& session,
                               AcquisitionHandler acquisitionHandler)
    : registers_(registers), session_(session), acquisitionHandler_(std::move(acquisitionHandler)),
      xmlBootstrap_(protocol::GenicamXmlGenerator::generate(registers)) {
    // 诊断用：先验证 Local:/// 内存方案（生产者若支持会直接读 0x2000）。
    std::ostringstream descriptor;
    descriptor << "Local:///" << registers_.config().id << ".xml;" << std::hex << kXmlData << ";"
               << xmlBootstrap_.size();
    xmlUrl_ = descriptor.str();
    (void)registers_.write_string(kXmlUrl0, xmlUrl_);
}

std::uint32_t GvcpDispatcher::read_be32(const std::vector<std::byte>& bytes, std::size_t offset) {
    return (std::to_integer<std::uint32_t>(bytes[offset]) << 24) |
           (std::to_integer<std::uint32_t>(bytes[offset + 1]) << 16) |
           (std::to_integer<std::uint32_t>(bytes[offset + 2]) << 8) |
           std::to_integer<std::uint32_t>(bytes[offset + 3]);
}

std::vector<std::byte> GvcpDispatcher::u32_payload(std::uint32_t value) {
    std::vector<std::byte> result(4);
    put_be32(result.data(), value);
    return result;
}

std::string command_summary(const protocol::GvcpCommand& command) {
    std::string result = "opcode=" + std::to_string(command.opcode) +
                          " request=" + std::to_string(command.requestId) +
                          " bytes=" + std::to_string(command.payload.size());
    const auto read_payload_u32 = [&command](std::size_t offset) {
        return (std::to_integer<std::uint32_t>(command.payload[offset]) << 24) |
               (std::to_integer<std::uint32_t>(command.payload[offset + 1]) << 16) |
               (std::to_integer<std::uint32_t>(command.payload[offset + 2]) << 8) |
               std::to_integer<std::uint32_t>(command.payload[offset + 3]);
    };
    if (command.payload.size() >= 4) result += " address=" + std::to_string(read_payload_u32(0));
    if (command.payload.size() >= 8) result += " value=" + std::to_string(read_payload_u32(4));
    return result;
}

std::array<std::byte, 0xf8> GvcpDispatcher::discovery_payload() {
    std::array<std::byte, 0xf8> payload{};
    const auto& config = registers_.config();
    (void)registers_.write_string(kXmlUrl0, xmlUrl_);
    // 声明 GigE Vision 1.2：我们未实现 2.x 的 Manifest，声明 2.x 会被严格的 GenTL 拒绝。
    put_be32(payload.data() + 0x00, 0x00010002);
    put_be32(payload.data() + 0x04, 0x80000000);
    put_be32(payload.data() + 0x08, 0x00000200);
    put_be32(payload.data() + 0x0c, 0x00000001);
    put_be32(payload.data() + 0x10, 0x00000007);
    put_be32(payload.data() + 0x14, 0x00000001);
    // XML URL 的 host 必须与 ACK 公布的相机 IP 一致，客户端据此校验设备描述来源。
    put_be32(payload.data() + 0x18, config.ip.host_value());
    put_be32(payload.data() + 0x24, config.ip.host_value());
    put_be32(payload.data() + 0x34, config.subnetMask.host_value());
    put_be32(payload.data() + 0x44, config.gateway.host_value());
    put_text(payload, 0x48, 32, config.vendor);
    put_text(payload, 0x68, 32, config.model);
    put_text(payload, 0x88, 32, config.version);
    put_text(payload, 0xa8, 48, config.manufacturerInfo);
    put_text(payload, 0xd8, 16, config.serial);
    put_text(payload, 0xe8, 16, config.id);
    return payload;
}

std::optional<std::vector<char>> GvcpDispatcher::dispatch(const infra::win32::Datagram& datagram) {
    const auto* data = reinterpret_cast<const std::byte*>(datagram.bytes.data());
    const auto decoded = protocol::GvcpCodec::decode(std::span<const std::byte>(data, datagram.bytes.size()));
    if (!decoded) {
        const auto now = std::chrono::steady_clock::now();
        if (now - lastMalformedLog_ >= std::chrono::seconds(1)) {
            log_dispatch("WARN", "malformed", "peer=" + datagram.sourceIp + " bytes=" + std::to_string(datagram.bytes.size()));
            lastMalformedLog_ = now;
        }
        return std::nullopt;
    }

    std::vector<std::byte> response;
    const auto& cmd = *decoded;
    if (cmd.opcode == kDiscovery && cmd.payload.empty()) {
        const auto payload = discovery_payload();
        response = protocol::GvcpCodec::discovery_ack(cmd.requestId, payload);
    } else if (cmd.opcode == kReadRegister && cmd.payload.size() >= 4 && cmd.payload.size() % 4 == 0) {
        const auto read_value = [&](std::uint32_t address) -> std::uint32_t {
            if (address == 0xa00) {
                const auto value = session_.owns(datagram.sourceIp)
                    ? registers_.read_u32(address).value_or(0) : 0;
                if (value != 0) (void)session_.heartbeat(datagram.sourceIp);
                return value;
            }
            if (address == 0x938) {
                (void)session_.heartbeat(datagram.sourceIp);
                return session_.read_register(address).value_or(0);
            }
            return session_.read_register(address).value_or(0);
        };
        if (cmd.payload.size() == 4) {
            const auto address = read_be32(cmd.payload, 0);
            if (address >= kXmlUrl0 && address < kXmlUrl1 + kXmlUrlSize) {
                response = protocol::GvcpCodec::error(kReadRegisterAck, cmd.requestId, kInvalidAccess);
            } else {
                if (address != 0xa00 && address != 0x938 && !session_.read_register(address)) {
                    const auto now = std::chrono::steady_clock::now();
                    if (now - lastUnknownLog_ >= std::chrono::seconds(1)) {
                        log_dispatch("WARN", "unknown-register", "peer=" + datagram.sourceIp + " opcode=READREG address=" + std::to_string(address));
                        lastUnknownLog_ = now;
                    }
                }
                response = protocol::GvcpCodec::ack(kReadRegisterAck, cmd.requestId, u32_payload(read_value(address)));
            }
        } else {
            // MVS/INOMV 的 GenTL 会用多寄存器读（载荷为 N 个地址）批量读取 Gev 通道数量等寄存器。
            std::vector<std::byte> values(cmd.payload.size());
            for (std::size_t offset = 0; offset < cmd.payload.size(); offset += 4) {
                put_be32(values.data() + offset, read_value(read_be32(cmd.payload, offset)));
            }
            response = protocol::GvcpCodec::ack(kReadRegisterAck, cmd.requestId, values);
        }
    } else if (cmd.opcode == kWriteRegister && cmd.payload.size() == 8) {
        const auto address = read_be32(cmd.payload, 0);
        const auto value = read_be32(cmd.payload, 4);
        // GenTL 协商包大小时会带高位标志写入；只按低 30 位判定，越界必须用 InvalidParameter 拒绝。
        const auto writeValue = address == core::addresses::kStreamPacketSize ? (value & 0x3fffffffu) : value;
        std::string error;
        if (address == core::addresses::kStreamPacketSize && (writeValue < 576u || writeValue > 9000u)) {
            response = protocol::GvcpCodec::error(kWriteRegisterAck, cmd.requestId, kInvalidParameter);
        } else if (!session_.write_register(datagram.sourceIp, address, writeValue, error)) {
            const bool denied = address == core::addresses::kControlChannelPrivilege || error.find("privilege") != std::string::npos || error.find("control") != std::string::npos;
            if (!denied && error.find("unsupported") != std::string::npos) {
                const auto now = std::chrono::steady_clock::now();
                if (now - lastUnknownLog_ >= std::chrono::seconds(1)) {
                    log_dispatch("WARN", "unknown-register", "peer=" + datagram.sourceIp + " opcode=WRITEREG address=" + std::to_string(address));
                    lastUnknownLog_ = now;
                }
            }
            response = protocol::GvcpCodec::error(kWriteRegisterAck, cmd.requestId, denied ? kAccessDenied : kInvalidAccess);
        } else {
            if (address == core::addresses::kAcquisitionCommand && acquisitionHandler_) {
                if (!acquisitionHandler_(value == 1, error)) {
                    log_dispatch("ERROR", "acquisition", "camera=" + registers_.config().id + " " + error);
                    response = protocol::GvcpCodec::error(kWriteRegisterAck, cmd.requestId, kInvalidAccess);
                } else {
                    // 回显写入值：GenTL 用写后回读/回显确认寄存器真正生效。
                    response = protocol::GvcpCodec::ack(kWriteRegisterAck, cmd.requestId, u32_payload(writeValue));
                }
            } else {
                response = protocol::GvcpCodec::ack(kWriteRegisterAck, cmd.requestId, u32_payload(writeValue));
            }
        }
    } else if (cmd.opcode == kReadMemory && cmd.payload.size() == 8) {
        const auto address = read_be32(cmd.payload, 0);
        const auto length = read_be32(cmd.payload, 4);
        if (length == 0 || length > 1024 || (length & 3u) != 0 || address > core::addresses::kAddressLimit || address + length > core::addresses::kAddressLimit) {
            response = protocol::GvcpCodec::error(kReadMemoryAck, cmd.requestId, kInvalidParameter);
        } else {
            std::vector<std::byte> payload(4 + length);
            put_be32(payload.data(), address);
            if (address >= kXmlUrl0 && address < kXmlUrl0 + kXmlUrlSize && address + length <= kXmlUrl0 + kXmlUrlSize) {
                for (std::uint32_t offset = 0; offset < length; ++offset) {
                    const auto index = address - kXmlUrl0 + offset;
                    payload[4 + offset] = index < xmlUrl_.size()
                        ? static_cast<std::byte>(xmlUrl_[index]) : std::byte{0};
                }
            } else if (address >= kXmlUrl1 && address < kXmlUrl1 + kXmlUrlSize && address + length <= kXmlUrl1 + kXmlUrlSize) {
                std::fill(payload.begin() + 4, payload.end(), std::byte{0});
            } else if (const auto xmlEnd = kXmlData + static_cast<std::uint32_t>(xmlBootstrap_.size());
                       address < xmlEnd && address + length > kXmlData) {
                const auto first = std::max(address, kXmlData);
                const auto last = std::min(address + length, xmlEnd);
                for (auto current = first; current < last; ++current) {
                    payload[4 + current - address] = static_cast<std::byte>(xmlBootstrap_[current - kXmlData]);
                }
            } else {
                const auto textRange = registers_.read_string_range(address, length);
                if (textRange) {
                    for (std::uint32_t offset = 0; offset < length; ++offset) {
                        payload[4 + offset] = offset < textRange->size()
                            ? static_cast<std::byte>((*textRange)[offset]) : std::byte{0};
                    }
                } else {
                    for (std::uint32_t offset = 0; offset + 4 <= length; offset += 4) {
                        put_be32(payload.data() + 4 + offset,
                                 session_.read_register(address + offset).value_or(0));
                    }
                }
            }
            response = protocol::GvcpCodec::ack(kReadMemoryAck, cmd.requestId, payload);
        }
    } else if (cmd.opcode == kWriteMemory && cmd.payload.size() < 8) {
        response = protocol::GvcpCodec::error(kWriteMemoryAck, cmd.requestId, kInvalidParameter);
    } else if (cmd.opcode == kWriteMemory && cmd.payload.size() >= 8) {
        const auto address = read_be32(cmd.payload, 0);
        const auto dataLength = cmd.payload.size() - 4;
        if (dataLength == 0 || dataLength > 512 || (dataLength % 4) != 0 ||
            address > core::addresses::kAddressLimit || address + dataLength > core::addresses::kAddressLimit) {
            response = protocol::GvcpCodec::error(kWriteMemoryAck, cmd.requestId, kInvalidParameter);
        } else {
            // GenTL 通过 WriteMem 写入特性值；按 4 字节字映射到寄存器，并保持与 WriteReg 相同的范围校验与采集语义。
            std::string error;
            bool written = true;
            bool invalidPacketSize = false;
            bool denied = false;
            bool triggeredStart = false;
            bool triggeredStop = false;
            for (std::uint32_t offset = 0; offset < dataLength; offset += 4) {
                const auto wordAddress = address + offset;
                auto word = read_be32(cmd.payload, 4 + offset);
                if (wordAddress == core::addresses::kStreamPacketSize) {
                    word &= 0x3fffffffu;
                    if (word < 576u || word > 9000u) {
                        invalidPacketSize = true;
                        written = false;
                        break;
                    }
                }
                if (!session_.write_register(datagram.sourceIp, wordAddress, word, error)) {
                    written = false;
                    denied = wordAddress == core::addresses::kControlChannelPrivilege ||
                             error.find("privilege") != std::string::npos ||
                             error.find("control") != std::string::npos;
                    break;
                }
                if (wordAddress == core::addresses::kAcquisitionCommand) {
                    (word == 1 ? triggeredStart : triggeredStop) = true;
                }
            }
            if (written && (triggeredStart || triggeredStop) && acquisitionHandler_ &&
                !acquisitionHandler_(triggeredStart, error)) {
                log_dispatch("ERROR", "acquisition", "camera=" + registers_.config().id + " " + error);
                written = false;
            }
            response = written
                ? protocol::GvcpCodec::ack(kWriteMemoryAck, cmd.requestId, u32_payload(1))
                : protocol::GvcpCodec::error(kWriteMemoryAck, cmd.requestId,
                                             invalidPacketSize ? kInvalidParameter
                                                               : (denied ? kAccessDenied : kInvalidAccess));
        }
    } else {
        response = protocol::GvcpCodec::error(cmd.opcode, cmd.requestId, kNotImplemented);
    }

    std::vector<char> bytes(response.size());
    std::transform(response.begin(), response.end(), bytes.begin(), [](std::byte value) {
        return static_cast<char>(std::to_integer<unsigned char>(value));
    });
    const auto summary = "camera=" + registers_.config().id + " peer=" + datagram.sourceIp + ":" +
                         std::to_string(datagram.sourcePort) + " " + command_summary(cmd) +
                         " result=" + (response.empty() || response.front() == std::byte{0x80} ? "error" : "ack");
    const auto level = Logging::level();
    if (level <= spdlog::level::trace) {
        // Trace 全量诊断：记录控制面请求与应答的完整报文，单条上限 512 字节；不涉及图像像素。
        const auto requestBytes = std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(datagram.bytes.data()), datagram.bytes.size());
        Logging::write(spdlog::level::trace, "GvcpDispatcher", "command",
                       summary + " request-hex=" + Logging::hex(requestBytes) +
                       " ack-hex=" + Logging::hex(response));
    } else if (level <= spdlog::level::debug) {
        const auto now = std::chrono::steady_clock::now();
        if (now - lastProtocolLog_ >= std::chrono::seconds(1)) {
            Logging::write(spdlog::level::debug, "GvcpDispatcher", "command", summary);
            lastProtocolLog_ = now;
        }
    }
    // 流程契约要求有效 GVCP 命令在 INFO 可诊断：发现与寄存器写入落 INFO，读与心跳保留 Debug/Trace 限流。
    if (cmd.opcode == kDiscovery || cmd.opcode == kWriteRegister) {
        Logging::write(spdlog::level::info, "GvcpDispatcher", "command", summary);
    }
    return bytes;
}

} // namespace camera::engine

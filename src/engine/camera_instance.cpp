#include "engine/camera_instance.hpp"

#include "core/register_addresses.hpp"
#include "infra/logging.hpp"
#include "infra/win32/firewall_rule.hpp"
#include "infra/win32/image_decoder.hpp"
#include "protocol/genicam_xml_generator.hpp"
#include "protocol/ipv4_tcp_packet.hpp"
#include "protocol/ipv4_udp_packet.hpp"

using camera::infra::Logging;

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif
#include <string_view>
#include <vector>

namespace camera::engine {
namespace {

void log(const char* level, const std::string& source, const std::string& message) {
    const auto parsedLevel = std::string_view(level) == "ERROR" ? spdlog::level::err
        : std::string_view(level) == "WARN" ? spdlog::level::warn : spdlog::level::info;
    Logging::write(parsedLevel, "CameraInstance", source, message);
}

std::string ipv4_to_string(std::uint32_t value) {
    return core::Ipv4Address{static_cast<std::uint8_t>(value >> 24), static_cast<std::uint8_t>(value >> 16),
                             static_cast<std::uint8_t>(value >> 8), static_cast<std::uint8_t>(value)}.to_string();
}

std::filesystem::path application_directory() {
#ifdef _WIN32
    std::wstring path(MAX_PATH, L'\0');
    const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    path.resize(length);
    return std::filesystem::path(path).parent_path();
#else
    return std::filesystem::current_path();
#endif
}

constexpr std::wstring_view kFirewallRuleName = L"CameraEmulator GVSP";

// 本地图像源：传感器尺寸和输出 RoI 都跟随图像本身，整幅送出而不是裁掉左上角一块。
core::CameraConfig adopt_image_geometry(core::CameraConfig config) {
    const bool localSource = config.imageSource == "file" ||
                             (config.imageSource.empty() && !config.imagePath.empty());
    if (!localSource || config.imagePath.empty()) return config;
    std::error_code ignored;
    const std::filesystem::path path = core::path_from_utf8(config.imagePath);
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::string error;
    const auto adopt = [&](const std::filesystem::path& candidate) {
        const auto size = infra::win32::image_dimensions(candidate, error);
        // 超过寄存器上限的图像保持档案设置，避免把 XML 的 Width/Height 撑爆。
        if (!size || size->width == 0 || size->height == 0 ||
            size->width > core::kMaxImageDimension || size->height > core::kMaxImageDimension) return false;
        width = size->width;
        height = size->height;
        return true;
    };
    if (std::filesystem::is_regular_file(path, ignored)) {
        if (!adopt(path)) return config;
    } else if (std::filesystem::is_directory(path, ignored)) {
        std::vector<std::filesystem::path> candidates;
        for (const auto& entry : std::filesystem::directory_iterator(path, ignored)) {
            std::error_code entryError;
            if (entry.is_regular_file(entryError) && !entryError) candidates.push_back(entry.path());
        }
        std::sort(candidates.begin(), candidates.end());
        if (!std::any_of(candidates.begin(), candidates.end(), adopt)) return config;
    } else {
        return config;
    }
    config.sensorWidth = width;
    config.sensorHeight = height;
    config.width = width;
    config.height = height;
    return config;
}

bool write_text_atomic(const std::filesystem::path& path, const std::string& content, std::string& error) {
    std::error_code ignored;
    std::filesystem::create_directories(path.parent_path(), ignored);
    auto temporary = path;
    temporary += ".tmp";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        if (!stream) {
            error = "无法创建参数集临时文件";
            return false;
        }
        stream << content;
        stream.flush();
        if (!stream) {
            error = "写入参数集临时文件失败";
            return false;
        }
    }
    std::filesystem::rename(temporary, path, ignored);
    if (ignored) {
        std::filesystem::remove(temporary, ignored);
        error = "替换参数集文件失败";
        return false;
    }
    return true;
}

} // namespace

CameraInstance::CameraInstance(core::CameraConfig config)
    : registers_(adopt_image_geometry(std::move(config))), session_(registers_),
      dispatcher_(registers_, session_, [this](bool start, std::string& error) {
          if (start) return stream_.start(error);
          stream_.stop();
          return true;
      }),
      xmlServer_(registers_.config().ip.host_value(), registers_.config().httpPort, protocol::GenicamXmlGenerator::generate(registers_)),
      stream_(registers_, peer_) {
    // 记录本地图像的整幅尺寸，启动时用它抵消参数集里遗留的旧 RoI。
    if (const auto& adopted = registers_.config(); !adopted.imagePath.empty()) {
        imageWidth_ = adopted.width;
        imageHeight_ = adopted.height;
    }
}

CameraInstance::~CameraInstance() { stop(); }

bool CameraInstance::start(std::string& error) {
    if (running_) return true;
    const auto& config = registers_.config();

    // 用户参数集：EXE 同级 virtual-cameras/<id>.userset.json，启动按文件恢复，UserSetSave 时原子落盘。
    const auto usersetPath = application_directory() / "virtual-cameras" / (config.id + ".userset.json");
    registers_.set_userset_handler([this, usersetPath](bool save, std::string& handlerError) {
        if (save) {
            if (!write_text_atomic(usersetPath, registers_.capture_userset(), handlerError)) {
                log("ERROR", "userset-save",
                    "参数集保存失败 camera=" + registers_.config().id + " reason=" + handlerError);
                return false;
            }
            log("INFO", "userset-save",
                "参数集已保存 camera=" + registers_.config().id + " path=" + usersetPath.string());
            return true;
        }
        std::ifstream stream(usersetPath, std::ios::binary);
        if (!stream) {
            handlerError = "参数集文件不存在：" + usersetPath.string();
            log("WARN", "userset-load",
                "参数集加载失败 camera=" + registers_.config().id + " reason=" + handlerError);
            return false;
        }
        const std::string content((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        if (!registers_.restore_userset(content, handlerError)) {
            log("WARN", "userset-load",
                "参数集加载失败 camera=" + registers_.config().id + " reason=" + handlerError);
            return false;
        }
        log("INFO", "userset-load",
            "参数集已应用 camera=" + registers_.config().id +
                " width=" + std::to_string(registers_.read_u32(core::addresses::kWidth).value_or(0)) +
                " height=" + std::to_string(registers_.read_u32(core::addresses::kHeight).value_or(0)) +
                " offsetX=" + std::to_string(registers_.read_u32(core::addresses::kOffsetX).value_or(0)) +
                " offsetY=" + std::to_string(registers_.read_u32(core::addresses::kOffsetY).value_or(0)));
        return true;
    });
    if (std::filesystem::exists(usersetPath)) {
        std::ifstream stream(usersetPath, std::ios::binary);
        const std::string content((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        std::string usersetError;
        if (registers_.restore_userset(content, usersetError)) {
            log("INFO", "userset-load",
                "参数集已加载 camera=" + config.id + " path=" + usersetPath.string() +
                    " width=" + std::to_string(registers_.read_u32(core::addresses::kWidth).value_or(0)) +
                    " height=" + std::to_string(registers_.read_u32(core::addresses::kHeight).value_or(0)) +
                    " offsetX=" + std::to_string(registers_.read_u32(core::addresses::kOffsetX).value_or(0)) +
                    " offsetY=" + std::to_string(registers_.read_u32(core::addresses::kOffsetY).value_or(0)));
        } else {
            log("WARN", "userset-load",
                "参数集加载失败 camera=" + config.id + " path=" + usersetPath.string() + " " + usersetError);
        }
    }

    // 本地图像源的尺寸由图像决定；参数集里遗留的旧 Width/Height 不能把它裁回去。
    if (imageWidth_ != 0 && imageHeight_ != 0) {
        // 先清偏移再写宽高：Offset 与 RoI 联动，顺序反了会被几何检查拒绝。
        const bool offsetXCleared = registers_.write_u32(core::addresses::kOffsetX, 0);
        const bool offsetYCleared = registers_.write_u32(core::addresses::kOffsetY, 0);
        const bool widthWritten = registers_.write_u32(core::addresses::kWidth, imageWidth_);
        const bool heightWritten = registers_.write_u32(core::addresses::kHeight, imageHeight_);
        if (!offsetXCleared || !offsetYCleared || !widthWritten || !heightWritten) {
            log("WARN", "image-geometry", "camera=" + config.id + " 图像几何回写被拒 width=" +
                std::to_string(imageWidth_) + " height=" + std::to_string(imageHeight_));
        }
    }

    if (!peer_.start(config, application_directory(), error)) {
        log("ERROR", "peer-start", "camera=" + config.id + " " + error);
        return false;
    }
    // GVSP 是我们主动发往主机的入站 UDP，没有出站流可回包放行；按相机端来源地址放行 UDP 入站。
    std::string firewallError;
    if (!infra::win32::ensure_inbound_udp_rule(kFirewallRuleName, config.ip.to_string(), firewallError)) {
        peer_.stop();
        log("ERROR", "firewall", "camera=" + config.id + " " + firewallError);
        return false;
    }
    running_ = true;
    receiveThread_ = std::thread([this] { receive_loop(); });
    log("INFO", "start", "camera=" + config.id + " adapter=" + peer_.info().adapterName +
        " host=" + peer_.info().hostAddress.to_string() + " camera=" + peer_.info().cameraAddress.to_string() +
        " http-port=" + std::to_string(config.httpPort) + " gvsp-port=" + std::to_string(config.gvspPort) +
        " geometry=" + std::to_string(config.width) + "x" + std::to_string(config.height) +
        " pixel-format=" + std::to_string(static_cast<std::uint32_t>(config.pixelFormat)) +
        " packet-size=" + std::to_string(config.packetSize) + " frame-rate=" + std::to_string(config.frameRate) +
        " image-source=" + (config.imageSource.empty() ? std::string{"bmp"} : config.imageSource) +
        " image-path=" + config.imagePath);
    return true;
}

void CameraInstance::receive_loop() {
    while (running_) {
        std::string error;
        const auto packet = peer_.receive(error);
        if (!packet) {
            if (running_ && !error.empty()) log("ERROR", "receive", "camera=" + registers_.config().id + " " + error);
            for (const auto& response : xmlServer_.send_due()) {
                const protocol::Ipv4TcpSegment responseSegment{response.sourceAddress, response.destinationAddress,
                    response.sourcePort, response.destinationPort, response.sequence, response.acknowledgement,
                    static_cast<std::uint8_t>(response.flags), response.payload};
                const auto responsePacket = protocol::Ipv4TcpPacketCodec::encode(responseSegment);
                if (Logging::level() <= spdlog::level::trace) {
                    Logging::write(spdlog::level::trace, "CameraInstance", "xml-retransmit-trace",
                        "camera=" + registers_.config().id + " peer=" + ipv4_to_string(response.destinationAddress) + ":" +
                        std::to_string(response.destinationPort) + " seq=" + std::to_string(response.sequence) +
                        " size=" + std::to_string(response.payload.size()));
                }
                if (responsePacket.empty() || !peer_.send(responsePacket, error)) {
                    log("ERROR", "xml-retransmit", "相机=" + registers_.config().id + " XML TCP 重传失败：" + error);
                }
            }
            continue;
        }
        const auto& config = registers_.config();
        if (const auto tcp = protocol::Ipv4TcpPacketCodec::decode(*packet); tcp && tcp->destinationPort == config.httpPort) {
            if (tcp->destinationAddress != config.ip.host_value()) {
                log("WARN", "xml-target", "camera=" + config.id + " destination=" + ipv4_to_string(tcp->destinationAddress));
                continue;
            }
            if (!tcp->payload.empty() && !std::string_view(reinterpret_cast<const char*>(tcp->payload.data()), tcp->payload.size()).starts_with("GET ")) {
                log("WARN", "xml-request", "相机=" + config.id + " 收到不支持的 XML HTTP 请求");
            }
            const infra::TcpSegment incoming{tcp->sourceAddress, tcp->destinationAddress, tcp->sourcePort, tcp->destinationPort,
                                              tcp->sequence, tcp->acknowledgement, static_cast<infra::TcpFlag>(tcp->flags), tcp->payload};
            if (Logging::level() <= spdlog::level::trace) {
                Logging::write(spdlog::level::trace, "CameraInstance", "xml-segment",
                    "camera=" + config.id + " peer=" + ipv4_to_string(tcp->sourceAddress) + ":" +
                    std::to_string(tcp->sourcePort) + " flags=" + std::to_string(static_cast<unsigned>(tcp->flags)) +
                    " seq=" + std::to_string(tcp->sequence) + " ack=" + std::to_string(tcp->acknowledgement) +
                    " size=" + std::to_string(tcp->payload.size()) + " payload=" + Logging::hex(tcp->payload, 256));
            }
            for (const auto& response : xmlServer_.receive(incoming)) {
                const protocol::Ipv4TcpSegment responseSegment{response.sourceAddress, response.destinationAddress,
                    response.sourcePort, response.destinationPort, response.sequence, response.acknowledgement,
                    static_cast<std::uint8_t>(response.flags), response.payload};
                const auto responsePacket = protocol::Ipv4TcpPacketCodec::encode(responseSegment);
                if (Logging::level() <= spdlog::level::trace) {
                    Logging::write(spdlog::level::trace, "CameraInstance", "xml-response",
                        "camera=" + config.id + " peer=" + ipv4_to_string(response.destinationAddress) + ":" +
                        std::to_string(response.destinationPort) + " seq=" + std::to_string(response.sequence) +
                        " ack=" + std::to_string(response.acknowledgement) +
                        " size=" + std::to_string(response.payload.size()) +
                        " payload=" + Logging::hex(response.payload, 256));
                }
                if (responsePacket.empty() || !peer_.send(responsePacket, error)) {
                    log("ERROR", "xml-send", "camera=" + config.id + " " + error);
                }
            }
            continue;
        }
        const auto udp = protocol::Ipv4UdpPacketCodec::decode(*packet);
        if (!udp || udp->destinationPort != 3956) {
            const auto protocolNumber = packet->size() > 9
                ? static_cast<unsigned>(std::to_integer<unsigned char>((*packet)[9])) : 0u;
            const auto headerLength = packet->size() > 0
                ? static_cast<std::size_t>(std::to_integer<unsigned char>((*packet)[0] & std::byte{0x0f})) * 4 : 0;
            std::string ports;
            if ((protocolNumber == 6 || protocolNumber == 17) && headerLength + 4 <= packet->size()) {
                const auto sourcePort = (static_cast<unsigned>(std::to_integer<unsigned char>((*packet)[headerLength])) << 8) |
                                        static_cast<unsigned>(std::to_integer<unsigned char>((*packet)[headerLength + 1]));
                const auto destinationPort = (static_cast<unsigned>(std::to_integer<unsigned char>((*packet)[headerLength + 2])) << 8) |
                                             static_cast<unsigned>(std::to_integer<unsigned char>((*packet)[headerLength + 3]));
                ports = " src-port=" + std::to_string(sourcePort) + " dst-port=" + std::to_string(destinationPort);
            }
            const auto message = "camera=" + config.id + " proto=" + std::to_string(protocolNumber) + ports +
                " bytes=" + std::to_string(packet->size());
            if (Logging::level() <= spdlog::level::trace) {
                Logging::write(spdlog::level::trace, "CameraInstance", "packet-drop", message);
            } else {
                const auto now = std::chrono::steady_clock::now();
                if (now - lastPacketDropLog_ >= std::chrono::seconds(1)) {
                    log("WARN", "packet-drop", message);
                    lastPacketDropLog_ = now;
                }
            }
            continue;
        }
        const auto destination = udp->destinationAddress;
        const auto broadcast = (config.ip.host_value() & config.subnetMask.host_value()) | ~config.subnetMask.host_value();
        if (destination != config.ip.host_value() && destination != 0xffffffffu && destination != broadcast) {
            const auto now = std::chrono::steady_clock::now();
            if (now - lastPacketDropLog_ >= std::chrono::seconds(1)) {
                log("WARN", "packet-target", "camera=" + config.id + " destination=" + ipv4_to_string(destination) +
                    " reason=not-camera-address");
                lastPacketDropLog_ = now;
            }
            continue;
        }

        infra::win32::Datagram datagram;
        datagram.bytes.assign(reinterpret_cast<const char*>(udp->payload.data()),
                              reinterpret_cast<const char*>(udp->payload.data() + udp->payload.size()));
        datagram.sourceIp = ipv4_to_string(udp->sourceAddress);
        datagram.sourcePort = udp->sourcePort;
        datagram.destinationIp = ipv4_to_string(destination);
        const auto response = dispatcher_.dispatch(datagram);
        if (!response) continue;
        const std::vector<std::byte> responsePayload(reinterpret_cast<const std::byte*>(response->data()),
                                                     reinterpret_cast<const std::byte*>(response->data() + response->size()));
        const protocol::Ipv4UdpDatagram responseDatagram{config.ip.host_value(), udp->sourceAddress, 3956,
                                                          udp->sourcePort, responsePayload};
        const auto responsePacket = protocol::Ipv4UdpPacketCodec::encode(responseDatagram);
        if (responsePacket.empty() || !peer_.send(responsePacket, error)) {
            log("ERROR", "send", "camera=" + config.id + " destination=" + datagram.sourceIp + " " + error);
        }
        session_.expire_if_idle();
    }
}

void CameraInstance::stop() noexcept {
    if (!running_ && !peer_.is_running()) return;
    running_ = false;
    stream_.stop();
    if (receiveThread_.joinable()) receiveThread_.join();
    const auto adapterName = peer_.info().adapterName;
    peer_.stop();
    if (!infra::win32::remove_inbound_rule(kFirewallRuleName)) {
        log("ERROR", "firewall-remove",
            "camera=" + registers_.config().id + " adapter=" + adapterName + " 入站放行规则移除失败");
    }
    log("INFO", "stop", "camera=" + registers_.config().id);
}

} // namespace camera::engine

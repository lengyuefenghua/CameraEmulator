#include "engine/stream_controller.hpp"

#include "engine/pattern_generator.hpp"

#include "core/register_addresses.hpp"
#include "infra/logging.hpp"
#include "infra/win32/image_decoder.hpp"
#include "protocol/gvsp_codec.hpp"
#include "protocol/ipv4_udp_packet.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <string_view>
#include <thread>

namespace camera::engine {
using camera::infra::Logging;

namespace {
constexpr std::uint16_t kCameraGvspPort = 3957;
constexpr std::uint32_t kStreamIpAddress = core::addresses::kStreamDestination;
constexpr std::uint32_t kStreamPortAddress = core::addresses::kStreamPort;
constexpr std::uint32_t kPacketSizeAddress = core::addresses::kStreamPacketSize;
constexpr std::uint32_t kPacketDelayAddress = core::addresses::kStreamPacketDelay;
constexpr std::uint32_t kAcquisitionModeAddress = core::addresses::kAcquisitionMode;
constexpr std::uint32_t kTriggerModeAddress = core::addresses::kTriggerMode;
constexpr std::uint32_t kTestPatternAddress = core::addresses::kTestPattern;
constexpr std::uint32_t kTestPatternColorAddress = core::addresses::kTestPatternColor;
constexpr std::uint64_t kFrameMemoryLimit = 128ull * 1024 * 1024;
constexpr std::uint64_t kCacheMemoryLimit = 512ull * 1024 * 1024;

std::string ipv4_from_value(std::uint32_t value) {
    const core::Ipv4Address ip{static_cast<std::uint8_t>(value >> 24), static_cast<std::uint8_t>(value >> 16),
                               static_cast<std::uint8_t>(value >> 8), static_cast<std::uint8_t>(value)};
    return ip.to_string();
}

void log_stream(const char* level, const std::string& source, const std::string& message) {
    const auto parsedLevel = std::string_view(level) == "ERROR" ? spdlog::level::err
        : std::string_view(level) == "WARN" ? spdlog::level::warn : spdlog::level::info;
    Logging::write(parsedLevel, "StreamController", source, message);
}

bool is_image(const std::filesystem::path& path) {
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return extension == ".bmp" || extension == ".png" || extension == ".jpg" || extension == ".jpeg";
}

std::uint32_t bytes_per_pixel(core::PixelFormat format) {
    return format == core::PixelFormat::RGB8 ? 3u : 1u;
}

// 统一解码入口：BMP/PNG/JPG 走 WIC，再校验尺寸与传感器一致。
bool load_image(const std::filesystem::path& path, std::uint32_t width, std::uint32_t height, core::PixelFormat format,
                std::vector<std::byte>& output, std::string& error) {
    if (!infra::win32::decode_image(path, format, output, error)) return false;
    if (output.size() != static_cast<std::size_t>(width) * height * bytes_per_pixel(format)) {
        error = "image dimensions do not match the sensor size";
        output.clear();
        return false;
    }
    return true;
}

bool is_builtin_source(const std::string& source) {
    return source == "builtin" || source == "builtin-gradient-grid";
}

} // namespace

StreamController::StreamController(core::RegisterMap& registers, infra::win32::WintunPeer& peer)
    : registers_(registers), peer_(peer) {}

StreamController::~StreamController() { stop(); }

bool StreamController::start(std::string& error) {
    if (running_) return true;
    if (thread_.joinable()) {
        if (thread_.get_id() == std::this_thread::get_id()) {
            error = "stream worker cannot restart itself";
            return false;
        }
        thread_.join();
    }
    image_.clear();
    imageFiles_.clear();
    cachedFrames_.clear();
    cachedIndex_ = 0;
    imageIndex_ = 0;
    patternKey_.clear();
    patternActive_ = false;

    const auto destination = registers_.read_u32(kStreamIpAddress).value_or(0);
    const auto port = registers_.read_u32(kStreamPortAddress).value_or(0);
    if (destination == 0 || port == 0 || !peer_.is_running()) {
        error = "stream destination or Wintun peer is not configured";
        log_stream("ERROR", "start", "camera=" + registers_.config().id + " " + error);
        return false;
    }
    const auto& config = registers_.config();
    if (!registers_.acquisition_running()) {
        error = "acquisition is not enabled";
        return false;
    }
    const auto sensorWidth = registers_.read_u32(core::addresses::kSensorWidth).value_or(config.width);
    const auto sensorHeight = registers_.read_u32(core::addresses::kSensorHeight).value_or(config.height);
    const auto expectedSize = static_cast<std::uint64_t>(config.width) * config.height * bytes_per_pixel(config.pixelFormat);
    if (expectedSize == 0 || expectedSize > kFrameMemoryLimit) {
        error = "configured image dimensions exceed supported frame memory limit";
        return false;
    }

    if (is_builtin_source(config.imageSource)) {
        const auto pattern = config.imageSource == "builtin-gradient-grid" ? std::string{"gradient"} : config.builtinPattern;
        if (!generate_pattern(sensorWidth, sensorHeight, pattern, config.builtinColor, config.pixelFormat,
                              image_, error)) {
            log_stream("ERROR", "builtin-image", "camera=" + config.id + " width=" + std::to_string(sensorWidth) +
                " height=" + std::to_string(sensorHeight) + " pattern=" + pattern +
                " format=" + std::to_string(static_cast<std::uint32_t>(config.pixelFormat)) + " " + error);
            return false;
        }
    } else if (config.imagePath.empty()) {
        error = "a fixed image source is required before acquisition";
        log_stream("ERROR", "image-load", "camera=" + config.id + " " + error);
        return false;
    } else {
        // 路径来自 JSON（UTF-8），必须按 UTF-8 构造，否则中文路径会被当成 ANSI 而判定不存在。
        const std::filesystem::path imagePath = core::path_from_utf8(config.imagePath);
        try {
            std::error_code sourceError;
            const bool isDirectory = std::filesystem::is_directory(imagePath, sourceError);
            if (sourceError) {
                error = "image source status could not be read";
                return false;
            }
            if (isDirectory) {
                std::error_code directoryError;
                std::filesystem::directory_iterator iterator(imagePath, directoryError);
                const std::filesystem::directory_iterator end;
                while (!directoryError && iterator != end) {
                    const auto candidate = iterator->path();
                    std::error_code candidateError;
                    if (iterator->is_regular_file(candidateError) && !candidateError && is_image(candidate)) {
                        imageFiles_.push_back(candidate);
                    }
                    iterator.increment(directoryError);
                }
                std::sort(imageFiles_.begin(), imageFiles_.end());
                if (directoryError || imageFiles_.empty()) {
                    error = directoryError ? "image directory could not be scanned" : "image directory contains no images";
                    log_stream("ERROR", "image-load", "camera=" + config.id + " path=" + config.imagePath + " " + error);
                    return false;
                }
                if (config.imageCache) {
                    // 缓存在启动时把目录图像全部解码进内存，后续发送不再读盘。
                    std::uint64_t cachedBytes = 0;
                    for (const auto& path : imageFiles_) {
                        std::vector<std::byte> frame;
                        if (!load_image(path, sensorWidth, sensorHeight, config.pixelFormat, frame, error)) {
                            log_stream("WARN", "image-skip", "camera=" + config.id + " path=" + path.string() + " " + error);
                            continue;
                        }
                        cachedBytes += frame.size();
                        if (cachedBytes > kCacheMemoryLimit) {
                            error = "image cache exceeds 512MB limit";
                            log_stream("ERROR", "image-cache", "camera=" + config.id + " " + error);
                            return false;
                        }
                        cachedFrames_.push_back(std::move(frame));
                    }
                    if (cachedFrames_.empty()) {
                        error = "image directory contains no decodable images";
                        return false;
                    }
                    image_ = cachedFrames_.front();
                }
            } else if (!load_image(core::path_from_utf8(config.imagePath), sensorWidth, sensorHeight, config.pixelFormat, image_, error)) {
                log_stream("ERROR", "image-load", "camera=" + config.id + " path=" + config.imagePath + " " + error);
                image_.clear();
                return false;
            }
        } catch (const std::exception& exception) {
            error = "image source scan failed: " + std::string(exception.what());
            log_stream("ERROR", "image-load", "camera=" + config.id + " path=" + config.imagePath + " " + error);
            image_.clear();
            imageFiles_.clear();
            return false;
        }
    }
    if (!imageFiles_.empty() && imageIndex_ >= imageFiles_.size()) {
        error = "image sequence index is invalid";
        return false;
    }
    frames_ = 0;
    dropped_ = 0;
    running_ = true;
    thread_ = std::thread([this] { loop(); });
    log_stream("INFO", "start", "camera=" + registers_.config().id + " destination=" + ipv4_from_value(destination) +
        ":" + std::to_string(port));
    return true;
}

void StreamController::stop() noexcept {
    const bool wasRunning = running_.exchange(false);
    if (thread_.joinable()) thread_.join();
    if (!wasRunning) return;
    log_stream("INFO", "stop", "camera=" + registers_.config().id + " frames=" + std::to_string(frames_.load()));
}

bool StreamController::load_next_image(std::string& error) {
    if (imageFiles_.empty()) return true;
    const auto& config = registers_.config();
    const auto sensorWidth = registers_.read_u32(core::addresses::kSensorWidth).value_or(config.width);
    const auto sensorHeight = registers_.read_u32(core::addresses::kSensorHeight).value_or(config.height);
    const auto initialIndex = imageIndex_;
    do {
        const auto& path = imageFiles_[imageIndex_];
        imageIndex_ = (imageIndex_ + 1) % imageFiles_.size();
        if (load_image(path, sensorWidth, sensorHeight, config.pixelFormat, image_, error)) return true;
        log_stream("WARN", "image-skip", "camera=" + config.id + " path=" + path.string() + " " + error);
    } while (imageIndex_ != initialIndex);
    error = "no readable image remains in image directory";
    image_.clear();
    return false;
}

bool StreamController::load_source_frame(std::string& error) {
    // 图案缓存只对 TestPattern 生效；回到档案图像源后必须失效，否则再切回同一图案不会重画。
    patternKey_.clear();
    const auto& config = registers_.config();
    const auto sensorWidth = registers_.read_u32(core::addresses::kSensorWidth).value_or(config.width);
    const auto sensorHeight = registers_.read_u32(core::addresses::kSensorHeight).value_or(config.height);
    if (is_builtin_source(config.imageSource)) {
        const auto pattern = config.imageSource == "builtin-gradient-grid" ? std::string{"gradient"} : config.builtinPattern;
        return generate_pattern(sensorWidth, sensorHeight, pattern, config.builtinColor, config.pixelFormat, image_, error);
    }
    if (!cachedFrames_.empty()) {
        image_ = cachedFrames_.front();
        return true;
    }
    if (!imageFiles_.empty()) return load_next_image(error);
    if (config.imagePath.empty()) {
        error = "a fixed image source is required before acquisition";
        return false;
    }
    return load_image(core::path_from_utf8(config.imagePath), sensorWidth, sensorHeight, config.pixelFormat, image_,
                      error);
}

core::RuntimeStatus StreamController::status() const {
    core::RuntimeStatus result;
    result.state = running_ ? core::RuntimeState::Running : core::RuntimeState::Stopped;
    result.frameCount = frames_;
    result.droppedFrames = dropped_;
    return result;
}

void StreamController::loop() {
    try {
        std::uint16_t blockId = 1;
        std::uint32_t lastTrigger = registers_.trigger_generation();
        while (running_) {
            const auto& config = registers_.config();
            const auto acquisitionMode = registers_.read_u32(kAcquisitionModeAddress).value_or(0);
            const bool triggerEnabled = registers_.read_u32(kTriggerModeAddress).value_or(0) == 1;
            // 触发模式：只在收到一次软触发后发送一帧。
            if (triggerEnabled) {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
                while (running_ && registers_.trigger_generation() == lastTrigger &&
                       std::chrono::steady_clock::now() < deadline) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                if (!running_) break;
                if (registers_.trigger_generation() == lastTrigger) continue;
                lastTrigger = registers_.trigger_generation();
            }

            // TestPattern 非 Off 时按运行时特性生成图案，优先级高于档案图像源。
            const auto testPattern = registers_.read_u32(kTestPatternAddress).value_or(0);
            if (testPattern != 0) {
                const auto patternName = testPattern == 1 ? std::string{"gradient"}
                    : testPattern == 2 ? std::string{"checkerboard"} : std::string{"colorbars"};
                const bool patternColor = registers_.read_u32(kTestPatternColorAddress).value_or(0) != 0;
                const auto patternWidth = registers_.read_u32(core::addresses::kSensorWidth).value_or(config.width);
                const auto patternHeight = registers_.read_u32(core::addresses::kSensorHeight).value_or(config.height);
                const auto key = patternName + "|" + std::to_string(patternColor ? 1 : 0) + "|" +
                    std::to_string(static_cast<std::uint32_t>(config.pixelFormat)) + "|" +
                    std::to_string(patternWidth) + "x" + std::to_string(patternHeight);
                // 图案只随图案/彩色/像素格式/几何变化重生成，整幅大图时避免每帧重算。
                if (key != patternKey_ || image_.empty()) {
                    std::string patternError;
                    if (!generate_pattern(patternWidth, patternHeight, patternName, patternColor, config.pixelFormat,
                                          image_, patternError)) {
                        log_stream("ERROR", "test-pattern", "camera=" + config.id + " pattern=" + patternName +
                            " format=" + std::to_string(static_cast<std::uint32_t>(config.pixelFormat)) + " " + patternError);
                        running_ = false;
                        break;
                    }
                    patternKey_ = key;
                }
                patternActive_ = true;
            } else if (patternActive_) {
                // 从图案切回 Off：重建档案图像源，否则会一直发上一个图案。
                patternActive_ = false;
                std::string restoreError;
                if (!load_source_frame(restoreError)) {
                    log_stream("ERROR", "image-load", "camera=" + config.id + " path=" + config.imagePath + " " + restoreError);
                    running_ = false;
                    break;
                }
            } else if (!cachedFrames_.empty()) {
                image_ = cachedFrames_[cachedIndex_ % cachedFrames_.size()];
                ++cachedIndex_;
            } else if (!config.imageCache && !config.imagePath.empty()) {
                std::string loadError;
                if (!load_source_frame(loadError)) {
                    log_stream("ERROR", "image-load", "camera=" + config.id + " path=" + config.imagePath + " " + loadError);
                    running_ = false;
                    break;
                }
            }

            auto frame = pool_.acquire();
            if (!frame) {
                ++dropped_;
                log_stream("WARN", "drop", "camera=" + registers_.config().id + " reason=frame-pool-exhausted");
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                continue;
            }

            const std::uint32_t bytesPerPixel = bytes_per_pixel(config.pixelFormat);
            const auto totalBytes64 = static_cast<std::uint64_t>(config.width) * config.height * bytesPerPixel;
            const auto sensorWidthNow = registers_.read_u32(core::addresses::kSensorWidth).value_or(config.width);
            const auto sensorHeightNow = registers_.read_u32(core::addresses::kSensorHeight).value_or(config.height);
            const auto offsetX = registers_.read_u32(core::addresses::kOffsetX).value_or(0);
            const auto offsetY = registers_.read_u32(core::addresses::kOffsetY).value_or(0);
            if (totalBytes64 == 0 || totalBytes64 > kFrameMemoryLimit ||
                config.width > sensorWidthNow || config.height > sensorHeightNow ||
                offsetX > sensorWidthNow - config.width || offsetY > sensorHeightNow - config.height ||
                image_.size() != static_cast<std::size_t>(sensorWidthNow) * sensorHeightNow * bytesPerPixel) {
                log_stream("ERROR", "frame", "camera=" + config.id + " RoI 超出传感器或预载图像尺寸不匹配");
                pool_.release(frame);
                running_ = false;
                break;
            }
            const auto totalBytes = static_cast<std::size_t>(totalBytes64);
            frame->bytes.resize(totalBytes);
            const auto rowBytes = static_cast<std::size_t>(config.width) * bytesPerPixel;
            for (std::uint32_t row = 0; row < config.height; ++row) {
                const auto sourceOffset = (static_cast<std::size_t>(row + offsetY) * sensorWidthNow + offsetX) * bytesPerPixel;
                std::copy_n(image_.begin() + static_cast<std::ptrdiff_t>(sourceOffset), rowBytes,
                            frame->bytes.begin() + static_cast<std::ptrdiff_t>(row * rowBytes));
            }

            const auto destinationAddress = registers_.read_u32(kStreamIpAddress).value_or(0);
            const auto destination = ipv4_from_value(destinationAddress);
            const auto port = static_cast<std::uint16_t>(registers_.read_u32(kStreamPortAddress).value_or(0));
            const auto configuredPacketSize = std::clamp(registers_.read_u32(kPacketSizeAddress).value_or(1400), 576u, 9000u);
            const auto packetDelay = registers_.read_u32(kPacketDelayAddress).value_or(0);
            const auto payloadCapacity = configuredPacketSize > 36 ? configuredPacketSize - 36 : 0;
            if (payloadCapacity == 0) {
                ++dropped_;
                log_stream("ERROR", "packet-size", "camera=" + config.id + " configured GVSP packet size is smaller than protocol headers");
                pool_.release(frame);
                running_ = false;
                break;
            }

            const protocol::GvspFrameInfo info{0, blockId, config.width, config.height, config.pixelFormat};
            bool sentAll = true;
            std::string sendError;
            const auto frameStart = std::chrono::steady_clock::now();
            const auto send_gvsp = [&](const std::vector<std::byte>& payload) {
                const protocol::Ipv4UdpDatagram datagram{config.ip.host_value(), destinationAddress, kCameraGvspPort, port, payload};
                const auto ipPacket = protocol::Ipv4UdpPacketCodec::encode(datagram);
                return !ipPacket.empty() && peer_.send(ipPacket, sendError);
            };
            auto packet = protocol::GvspCodec::leader(info);
            if (blockId == 1 && Logging::level() <= spdlog::level::trace) {
                Logging::write(spdlog::level::trace, "StreamController", "gvsp-leader",
                               "camera=" + config.id + " width=" + std::to_string(config.width) +
                               " height=" + std::to_string(config.height) + " hex=" + Logging::hex(packet, 64));
            }
            if (!send_gvsp(packet)) sentAll = false;
            std::uint32_t packetId = 1;
            for (std::size_t offset = 0; sentAll && offset < totalBytes; offset += payloadCapacity, ++packetId) {
                if (!running_) {
                    sentAll = false;
                    break;
                }
                const auto count = std::min<std::size_t>(payloadCapacity, totalBytes - offset);
                packet = protocol::GvspCodec::payload(0, blockId, packetId,
                    std::span<const std::byte>(frame->bytes.data() + offset, count), offset + count == totalBytes);
                if (!send_gvsp(packet)) {
                    sentAll = false;
                    break;
                }
                if (packetDelay) std::this_thread::sleep_for(std::chrono::microseconds(packetDelay));
            }
            if (sentAll) {
                packet = protocol::GvspCodec::trailer(0, blockId, packetId, config.height);
                sentAll = send_gvsp(packet);
            }
            if (sentAll) {
                ++frames_;
            } else {
                ++dropped_;
                if (!sendError.empty()) {
                    log_stream("ERROR", "send", "camera=" + config.id + " destination=" + destination + ":" +
                        std::to_string(port) + " " + sendError);
                }
            }

            const auto protocolLevel = Logging::level();
            const auto now = std::chrono::steady_clock::now();
            if (sentAll && (protocolLevel <= spdlog::level::trace ||
                            (protocolLevel <= spdlog::level::debug && now - lastProtocolLog_ >= std::chrono::seconds(1)))) {
                Logging::write(protocolLevel <= spdlog::level::trace ? spdlog::level::trace : spdlog::level::debug,
                               "StreamController", "gvsp-frame",
                               "camera=" + config.id + " block=" + std::to_string(blockId) +
                               " destination=" + destination + ":" + std::to_string(port) +
                               " bytes=" + std::to_string(totalBytes) + " packets=" + std::to_string(packetId) +
                               " packet-size=" + std::to_string(configuredPacketSize) +
                               " payload-capacity=" + std::to_string(payloadCapacity) +
                               " packet-delay-us=" + std::to_string(packetDelay) +
                               " elapsed-ms=" + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   now - frameStart).count()));
                lastProtocolLog_ = now;
            }
            pool_.release(frame);
            ++blockId;
            if (blockId == 0) blockId = 1;
            // 单帧采集：非触发模式下发完一帧即停止；触发模式下保持待触发，等待下一次软触发。
            if (acquisitionMode == 1 && !triggerEnabled) {
                log_stream("INFO", "single-frame", "camera=" + config.id + " block=" + std::to_string(blockId - 1));
                running_ = false;
                break;
            }
            // 线阵按「行数 ÷ 行频」得到整帧间隔，面阵仍按帧率。
            const auto rate = std::max<std::uint32_t>(1, config.frameRate);
            const auto interval = config.sensorType == core::SensorType::Line
                ? std::chrono::microseconds(static_cast<std::int64_t>(1000000ull * std::max(1u, config.height) / rate))
                : std::chrono::microseconds(static_cast<std::int64_t>(1000000ull / rate));
            std::this_thread::sleep_for(interval);
        }
    } catch (const std::exception& exception) {
        log_stream("ERROR", "worker", "camera=" + registers_.config().id + " exception=" + exception.what());
        running_ = false;
    }
}

} // namespace camera::engine

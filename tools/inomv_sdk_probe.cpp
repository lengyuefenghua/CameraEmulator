// INOMV SDK 自动化探针：同进程启动 Wintun 虚拟相机，再用 INOVISION SDK 做发现/打开/取帧，
// 只用于本机诊断，不参与发布。运行需要管理员权限（Wintun 创建适配器）。

#include "core/camera_model.hpp"
#include "core/register_addresses.hpp"
#include "engine/engine_facade.hpp"
#include "infra/logging.hpp"

#include "INOMVSDK/InovApi.h"

#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <cstring>
#include <string>

namespace {

std::string status_text(INOV_Status status) {
    char message[512]{};
    size_t size = sizeof(message);
    if (INOV_GetStatusMessage(status, message, &size) == INOV_STATUS_SUCCESS && message[0] != '\0') {
        return message;
    }
    char lastError[512]{};
    size_t lastSize = sizeof(lastError);
    if (INOV_GetLastError(lastError, &lastSize) == INOV_STATUS_SUCCESS && lastError[0] != '\0') {
        return lastError;
    }
    return {};
}

bool step(const char* name, INOV_Status status) {
    std::printf("%-28s status=0x%08X %s\n", name, static_cast<unsigned>(status), status_text(status).c_str());
    if (status != INOV_STATUS_SUCCESS) {
        char lastError[512]{};
        size_t lastSize = sizeof(lastError);
        if (INOV_GetLastError(lastError, &lastSize) == INOV_STATUS_SUCCESS && lastError[0] != '\0') {
            std::printf("  last-error: %s\n", lastError);
        }
    }
    std::fflush(stdout);
    return status == INOV_STATUS_SUCCESS;
}

} // namespace

int main() {
    // 计划任务把工作目录设为 .build，日志落到 probe-logs 下；手动运行同理。
    camera::infra::Logging::initialize("probe-logs", spdlog::level::trace);

    camera::core::CameraConfig config;
    config.id = "probe-area";
    config.vendor = "INOVANCE";
    config.model = "ProbeCamera";
    config.serial = "PROBE000001";
    config.manufacturerInfo = "INOVANCE";
    config.ip = {198, 18, 30, 2};
    config.subnetMask = {255, 255, 255, 0};
    config.httpPort = 80;
    config.gvspPort = 18101;
    config.width = 640;
    config.height = 480;
    config.pixelFormat = camera::core::PixelFormat::Mono8;
    config.packetSize = 1400;
    config.frameRate = 10;
    config.imageSource = "builtin-gradient-grid";
    // 诊断用：设置该环境变量即可让探针改用本地图像源（含中文路径/自动几何回归）。
    // 环境变量按宽字符读取再转 UTF-8，避免中文路径被 CRT 的 ANSI 代码页破坏。
    if (const wchar_t* imagePath = _wgetenv(L"CAMERA_EMULATOR_PROBE_IMAGE"); imagePath != nullptr && *imagePath != L'\0') {
        const auto utf8 = std::filesystem::path(imagePath).u8string();
        config.imageSource = "file";
        config.imagePath.assign(utf8.begin(), utf8.end());
    }
    // 诊断用：按环境变量选择像素格式，用于彩色/黑白分辨率扫描。
    if (const wchar_t* format = _wgetenv(L"CAMERA_EMULATOR_PROBE_FORMAT"); format != nullptr && *format != L'\0') {
        const std::wstring text(format);
        if (text == L"RGB8" || text == L"rgb8") config.pixelFormat = camera::core::PixelFormat::RGB8;
    }

    camera::engine::EngineFacade engine;
    std::string error;
    if (!engine.create_camera(config, error)) {
        std::printf("camera create failed: %s\n", error.c_str());
        return 2;
    }
    if (!engine.start(error)) {
        std::printf("camera start failed: %s\n", error.c_str());
        return 3;
    }
    const auto peer = engine.peer_status();
    std::printf("camera started adapter=%s host=%s camera=%s\n", peer.adapterName.c_str(),
                peer.hostAddress.to_string().c_str(), peer.cameraAddress.to_string().c_str());
    if (auto* registers = engine.registers()) {
        const bool selectorWritten = registers->write_u32(camera::core::addresses::kUserSetSelector, 1);
        const bool triggerWritten = registers->write_u32(camera::core::addresses::kTriggerMode, 1);
        const bool modeWritten = registers->write_u32(camera::core::addresses::kAcquisitionMode, 1);
        const bool saved = registers->write_u32(camera::core::addresses::kUserSetSave, 1);
        std::printf("userset selector=%d trigger=%d mode=%d save=%d\n", selectorWritten ? 1 : 0,
                    triggerWritten ? 1 : 0, modeWritten ? 1 : 0, saved ? 1 : 0);
        engine.stop();
        std::string restartError;
        const bool restarted = engine.start(restartError);
        const auto selector = registers->read_u32(camera::core::addresses::kUserSetSelector).value_or(0);
        const auto trigger = registers->read_u32(camera::core::addresses::kTriggerMode).value_or(0);
        const auto mode = registers->read_u32(camera::core::addresses::kAcquisitionMode).value_or(0);
        std::printf("userset restart=%d selector=%u trigger=%u mode=%u\n", restarted ? 1 : 0, selector, trigger,
                    mode);
        // 恢复为连续采集，供后续 SDK 取帧验证使用。
        (void)registers->write_u32(camera::core::addresses::kTriggerMode, 0);
        (void)registers->write_u32(camera::core::addresses::kAcquisitionMode, 0);
    }
    std::fflush(stdout);

    // 帧率覆盖必须在最终启动之后写入，否则会被用户参数集恢复覆盖；只用于诊断测量。
    if (const wchar_t* fpsText = _wgetenv(L"CAMERA_EMULATOR_PROBE_FPS"); fpsText != nullptr && *fpsText != L'\0') {
        if (auto* registers = engine.registers()) {
            const auto fps = static_cast<std::uint32_t>(_wtoi(fpsText));
            const bool fpsWritten = registers->write_u32(camera::core::addresses::kFramePeriod, fps);
            std::printf("fps-override=%u written=%d\n", fps, fpsWritten ? 1 : 0);
            std::fflush(stdout);
        }
    }
    // 包间延迟（GevSCPD，微秒）：用于把发送速率压到客户端能稳定接收的水平。
    if (const wchar_t* delayText = _wgetenv(L"CAMERA_EMULATOR_PROBE_PACKET_DELAY");
        delayText != nullptr && *delayText != L'\0') {
        if (auto* registers = engine.registers()) {
            const auto delay = static_cast<std::uint32_t>(_wtoi(delayText));
            const bool delayWritten = registers->write_u32(camera::core::addresses::kStreamPacketDelay, delay);
            std::printf("packet-delay=%u written=%d\n", delay, delayWritten ? 1 : 0);
            std::fflush(stdout);
        }
    }

    int exitCode = 0;
    INOV_Status status = INOV_Initialize(INOV_PRODUCT_SERIES_HC | INOV_PRODUCT_SERIES_FG_HC);
    if (!step("INOV_Initialize", status)) {
        engine.stop();
        return 4;
    }
    bool8_t changed = 0;
    status = INOV_UpdateInterfaceList(INOV_TL_TYPE_ALL, &changed, 3000);
    if (!step("INOV_UpdateInterfaceList", status)) {
        INOV_Finalize();
        engine.stop();
        return 5;
    }

    INOV_INTERFACE_INFO_LIST interfaces{};
    status = INOV_GetInterfaceInfoList(&interfaces);
    if (!step("INOV_GetInterfaceInfoList", status)) {
        INOV_Finalize();
        engine.stop();
        return 6;
    }
    std::printf("interfaces: %u\n", interfaces.nInterfaceNum);
    for (uint32_t index = 0; index < interfaces.nInterfaceNum; ++index) {
        const auto& info = interfaces.pstInterfaceInfo[index];
        std::printf("  [%u] type=0x%X status=%d display=%s id=%s\n", index,
                    static_cast<unsigned>(info.nInterfaceType), static_cast<int>(info.nAccessStatus),
                    info.szDisplayName, info.szID);
    }
    std::fflush(stdout);

    for (uint32_t index = 0; index < interfaces.nInterfaceNum && exitCode == 0; ++index) {
        const auto& info = interfaces.pstInterfaceInfo[index];
        if (info.nInterfaceType != INOV_TL_TYPE_GEV) continue;
        INOV_IF_HANDLE interfaceHandle = info.hIFHandle;
        if (!step("INOV_OpenInterface", INOV_OpenInterface(interfaceHandle))) {
            exitCode = 7;
            break;
        }
        bool8_t deviceChanged = 0;
        if (!step("INOV_UpdateDeviceList", INOV_UpdateDeviceList(interfaceHandle, &deviceChanged, 3000))) {
            INOV_CloseInterface(interfaceHandle);
            exitCode = 8;
            break;
        }
        INOV_DEVICE_INFO_LIST devices{};
        if (!step("INOV_GetDeviceInfoList", INOV_GetDeviceInfoList(interfaceHandle, &devices))) {
            INOV_CloseInterface(interfaceHandle);
            exitCode = 9;
            break;
        }
        std::printf("devices on interface %u: %u\n", index, devices.nDeviceNum);
        for (uint32_t deviceIndex = 0; deviceIndex < devices.nDeviceNum; ++deviceIndex) {
            const auto& device = devices.pstDeviceInfo[deviceIndex];
            std::printf("  [%u] vendor=%s model=%s serial=%s name=%s ip=%s id=%s\n", deviceIndex, device.szVendor,
                        device.szModel, device.szSerialNumber, device.szUserDefinedName,
                        device.devInfo.stGevDevInfo.szIP, device.szID);
        }
        std::fflush(stdout);

        for (uint32_t deviceIndex = 0; deviceIndex < devices.nDeviceNum && exitCode == 0; ++deviceIndex) {
            const auto& device = devices.pstDeviceInfo[deviceIndex];
            if (std::strcmp(device.devInfo.stGevDevInfo.szIP, "198.18.30.2") != 0) continue;
            INOV_DEV_HANDLE deviceHandle = device.hDevHandle;
            auto openStatus = INOV_OpenDevice(deviceHandle, INOV_DEVICE_ACCESS_MODE_CONTROL);
            if (!step("INOV_OpenDevice(control)", openStatus)) {
                char lastError[512]{};
                size_t lastSize = sizeof(lastError);
                if (INOV_GetLastError(lastError, &lastSize) == INOV_STATUS_SUCCESS) {
                    std::printf("  last-error: %s\n", lastError);
                }
                openStatus = INOV_OpenDevice(deviceHandle, INOV_DEVICE_ACCESS_MODE_EXCLUSIVE);
                if (!step("INOV_OpenDevice(exclusive)", openStatus)) {
                    INOV_DEV_HANDLE byId = nullptr;
                    openStatus = INOV_OpenDeviceByID(interfaceHandle, device.szID, &byId,
                                                     INOV_DEVICE_ACCESS_MODE_CONTROL);
                    if (!step("INOV_OpenDeviceByID", openStatus)) {
                        exitCode = 10;
                        break;
                    }
                    deviceHandle = byId;
                }
            }
            // 诊断用：客户端自己设置包长，验证 SDK 是否接受并使用更大的包。
            if (const wchar_t* setPacket = _wgetenv(L"CAMERA_EMULATOR_PROBE_SET_PACKET");
                setPacket != nullptr && *setPacket != L'\0') {
                const auto value = static_cast<int64_t>(_wtoi(setPacket));
                const auto setStatus = INOV_SetFeatureIntValue(deviceHandle, "GevSCPSPacketSize", value);
                std::printf("client-set-packet=%lld status=0x%08X\n", static_cast<long long>(value),
                            static_cast<unsigned>(setStatus));
                std::fflush(stdout);
            }
            INOV_DS_HANDLE stream = nullptr;
            if (!step("INOV_OpenStream", INOV_OpenStream(deviceHandle, 0, &stream))) {
                INOV_CloseDevice(deviceHandle);
                exitCode = 11;
                break;
            }
            {
                INOV_STREAM_INFO streamInfo{};
                if (INOV_GetStreamInfo(stream, &streamInfo) == INOV_STATUS_SUCCESS) {
                    std::printf("stream-info payload=%llu\n", static_cast<unsigned long long>(streamInfo.nPayloadSize));
                    std::fflush(stdout);
                }
            }
            if (const wchar_t* buffersText = _wgetenv(L"CAMERA_EMULATOR_PROBE_BUFFERS");
                buffersText != nullptr && *buffersText != L'\0') {
                const auto buffers = static_cast<std::uint32_t>(_wtoi(buffersText));
                const auto bufferStatus = INOV_SetBufferNum(stream, buffers);
                std::printf("set-buffers=%u status=0x%08X\n", buffers, static_cast<unsigned>(bufferStatus));
                std::fflush(stdout);
            }
            if (!step("INOV_StartAcquisition",
                      INOV_StartAcquisition(stream, INOV_ACQUISITION_STRATEGY_LATEST_ONLY))) {
                INOV_CloseStream(stream);
                INOV_CloseDevice(deviceHandle);
                exitCode = 12;
                break;
            }
            INOV_FRAME_INFO frame{};
            // 诊断用：客户端协商包长后，由相机侧强制改成指定值，验证客户端能否接收更大的包。
            if (const wchar_t* forced = _wgetenv(L"CAMERA_EMULATOR_PROBE_FORCE_PACKET_SIZE");
                forced != nullptr && *forced != L'\0') {
                if (auto* registers = engine.registers()) {
                    const auto size = static_cast<std::uint32_t>(_wtoi(forced));
                    const bool written = registers->write_u32(camera::core::addresses::kStreamPacketSize, size);
                    std::printf("packet-size-force=%u written=%d\n", size, written ? 1 : 0);
                    std::fflush(stdout);
                }
            }
            // 大图验收用：设 CAMERA_EMULATOR_PROBE_SECONDS>0 时持续取帧并统计，默认仍只取一帧。
            int seconds = 0;
            if (const wchar_t* secondsText = _wgetenv(L"CAMERA_EMULATOR_PROBE_SECONDS"); secondsText != nullptr) {
                seconds = _wtoi(secondsText);
            }
            std::uint64_t frames = 0;
            std::uint64_t incomplete = 0;
            // 预热：适配器刚创建时 SDK 需要几秒才稳定出帧，这段时间不计入统计。
            int warmupSeconds = 0;
            if (const wchar_t* warmupText = _wgetenv(L"CAMERA_EMULATOR_PROBE_WARMUP_SECONDS");
                warmupText != nullptr && *warmupText != L'\0') {
                warmupSeconds = _wtoi(warmupText);
            }
            if (warmupSeconds > 0) {
                std::this_thread::sleep_for(std::chrono::seconds(warmupSeconds));
                std::printf("warmup-done=%d\n", warmupSeconds);
                std::fflush(stdout);
            }
            // 超大帧装配可能超过默认 5 秒；超时会丢弃装配中的整帧，因此允许放宽单次取帧超时。
            std::uint64_t frameTimeoutMs = 5000;
            if (const wchar_t* timeoutText = _wgetenv(L"CAMERA_EMULATOR_PROBE_FRAME_TIMEOUT_MS");
                timeoutText != nullptr && *timeoutText != L'\0') {
                frameTimeoutMs = static_cast<std::uint64_t>(_wtoi(timeoutText));
            }
            const auto started = std::chrono::steady_clock::now();
            for (;;) {
                const auto frameStatus = INOV_GetOneFrameTimeout(stream, &frame, frameTimeoutMs);
                if (frameStatus != INOV_STATUS_SUCCESS) {
                    // 超大帧组装时间可能超过单次超时：只要还在时间预算内就继续等，不算失败。
                    const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
                    if (seconds > 0 && waited < seconds) {
                        std::printf("retry reason=0x%08X elapsed=%.1f\n", static_cast<unsigned>(frameStatus), waited);
                        std::fflush(stdout);
                        continue;
                    }
                    step("INOV_GetOneFrameTimeout", frameStatus);
                    exitCode = 13;
                    break;
                }
                ++frames;
                if (frame.nFrameStatus != 0) ++incomplete;
                std::printf("frame id=%llu status=%d size=%u geometry=%ux%u\n",
                            static_cast<unsigned long long>(frame.nFrameID), frame.nFrameStatus, frame.nBufSize,
                            frame.nWidth, frame.nHeight);
                std::fflush(stdout);
                INOV_ReleaseOneFrame(stream, frame.hBufHandle);
                const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
                if (seconds <= 0 || elapsed >= seconds) {
                    std::printf("probe-summary frames=%llu incomplete=%llu seconds=%.1f fps=%.2f\n",
                                static_cast<unsigned long long>(frames),
                                static_cast<unsigned long long>(incomplete), elapsed,
                                elapsed > 0 ? frames / elapsed : 0.0);
                    std::fflush(stdout);
                    camera::infra::Logging::write(spdlog::level::info, "InomvProbe", "summary",
                                                  "frames=" + std::to_string(frames) +
                                                  " incomplete=" + std::to_string(incomplete) + " elapsed-s=" +
                                                  std::to_string(static_cast<int>(elapsed)));
                    break;
                }
            }
            if (exitCode != 0) {
                INOV_StopAcquisition(stream);
                INOV_CloseStream(stream);
                INOV_CloseDevice(deviceHandle);
                break;
            }
            INOV_StopAcquisition(stream);
            INOV_CloseStream(stream);
            INOV_CloseDevice(deviceHandle);
        }
        INOV_CloseInterface(interfaceHandle);
    }

    INOV_Finalize();
    engine.stop();
    std::printf("probe exit=%d\n", exitCode);
    return exitCode;
}

// INOMV SDK 自动化探针：同进程启动 Wintun 虚拟相机，再用 INOVISION SDK 做发现/打开/取帧，
// 只用于本机诊断，不参与发布。运行需要管理员权限（Wintun 创建适配器）。

#include "core/camera_model.hpp"
#include "core/register_addresses.hpp"
#include "engine/engine_facade.hpp"
#include "infra/logging.hpp"

#include "INOMVSDK/InovApi.h"

#include <cstdio>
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
            INOV_DS_HANDLE stream = nullptr;
            if (!step("INOV_OpenStream", INOV_OpenStream(deviceHandle, 0, &stream))) {
                INOV_CloseDevice(deviceHandle);
                exitCode = 11;
                break;
            }
            if (!step("INOV_StartAcquisition",
                      INOV_StartAcquisition(stream, INOV_ACQUISITION_STRATEGY_LATEST_ONLY))) {
                INOV_CloseStream(stream);
                INOV_CloseDevice(deviceHandle);
                exitCode = 12;
                break;
            }
            INOV_FRAME_INFO frame{};
            if (!step("INOV_GetOneFrameTimeout", INOV_GetOneFrameTimeout(stream, &frame, 5000))) {
                INOV_StopAcquisition(stream);
                INOV_CloseStream(stream);
                INOV_CloseDevice(deviceHandle);
                exitCode = 13;
                break;
            }
            std::printf("frame id=%llu status=%d size=%u geometry=%ux%u\n",
                        static_cast<unsigned long long>(frame.nFrameID), frame.nFrameStatus, frame.nBufSize,
                        frame.nWidth, frame.nHeight);
            std::fflush(stdout);
            INOV_ReleaseOneFrame(stream, frame.hBufHandle);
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

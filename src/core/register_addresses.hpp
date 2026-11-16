#pragma once

#include <cstdint>

namespace camera::core::addresses {

// GigE Vision Bootstrap 寄存器区为 0x0000–0x0FFF：0x0200–0x03FF / 0x0400–0x05FF 是 XML URL 窗口，
// 因此所有厂商自定义特性寄存器统一放到 0x00010000 起，避免与标准区间和 XML 窗口重叠。
inline constexpr std::uint32_t kFeatureBase = 0x00010000;

inline constexpr std::uint32_t kWidth = kFeatureBase + 0x00;
inline constexpr std::uint32_t kHeight = kFeatureBase + 0x04;
inline constexpr std::uint32_t kPixelFormat = kFeatureBase + 0x08;
inline constexpr std::uint32_t kAcquisitionCommand = kFeatureBase + 0x0c;
inline constexpr std::uint32_t kAcquisitionMode = kFeatureBase + 0x10;
inline constexpr std::uint32_t kFramePeriod = kFeatureBase + 0x14;
inline constexpr std::uint32_t kTriggerMode = kFeatureBase + 0x18;
inline constexpr std::uint32_t kTriggerSelector = kFeatureBase + 0x1c;
inline constexpr std::uint32_t kTriggerSource = kFeatureBase + 0x20;
inline constexpr std::uint32_t kTriggerActivation = kFeatureBase + 0x24;
inline constexpr std::uint32_t kTriggerSoftware = kFeatureBase + 0x28;
inline constexpr std::uint32_t kSensorHeight = kFeatureBase + 0x2c;
inline constexpr std::uint32_t kSensorWidth = kFeatureBase + 0x30;
inline constexpr std::uint32_t kOffsetX = kFeatureBase + 0x34;
inline constexpr std::uint32_t kOffsetY = kFeatureBase + 0x38;
inline constexpr std::uint32_t kBinningHorizontal = kFeatureBase + 0x3c;
inline constexpr std::uint32_t kBinningVertical = kFeatureBase + 0x40;
inline constexpr std::uint32_t kPayloadSize = kFeatureBase + 0x44;

// 用户参数集：保存/加载相机参数（标准 SFNC UserSetControl）。
inline constexpr std::uint32_t kUserSetSelector = kFeatureBase + 0x48;
inline constexpr std::uint32_t kUserSetDefault = kFeatureBase + 0x4c;
inline constexpr std::uint32_t kUserSetSave = kFeatureBase + 0x50;
inline constexpr std::uint32_t kUserSetLoad = kFeatureBase + 0x54;
inline constexpr std::uint32_t kExposureTime = kFeatureBase + 0x58;
inline constexpr std::uint32_t kExposureAuto = kFeatureBase + 0x5c;
inline constexpr std::uint32_t kGain = kFeatureBase + 0x60;
inline constexpr std::uint32_t kGainAuto = kFeatureBase + 0x64;
inline constexpr std::uint32_t kBlackLevel = kFeatureBase + 0x68;
inline constexpr std::uint32_t kGamma = kFeatureBase + 0x6c;
inline constexpr std::uint32_t kBalanceWhiteAuto = kFeatureBase + 0x70;
inline constexpr std::uint32_t kBalanceRatioSelector = kFeatureBase + 0x74;
inline constexpr std::uint32_t kBalanceRatio = kFeatureBase + 0x78;
inline constexpr std::uint32_t kReverseX = kFeatureBase + 0x7c;
inline constexpr std::uint32_t kReverseY = kFeatureBase + 0x80;
inline constexpr std::uint32_t kTestPattern = kFeatureBase + 0x84;
inline constexpr std::uint32_t kTestPatternColor = kFeatureBase + 0x88;
// 线阵行频：与面阵帧率同地位，独立地址避免与帧率语义混用。
inline constexpr std::uint32_t kLineRate = kFeatureBase + 0x8c;

// 标准 Bootstrap：Gev 流通道与 CCP/心跳。
inline constexpr std::uint32_t kStreamPort = 0x00000d00;
inline constexpr std::uint32_t kStreamPacketSize = 0x00000d04;
inline constexpr std::uint32_t kStreamPacketDelay = 0x00000d08;
inline constexpr std::uint32_t kStreamDestination = 0x00000d18;
inline constexpr std::uint32_t kControlChannelPrivilege = 0x00000a00;
inline constexpr std::uint32_t kHeartbeatTimeout = 0x00000938;

// 特征寄存器地址上限（ReadMem/WriteMem 校验用）。
inline constexpr std::uint32_t kAddressLimit = 0x00020000;

// GigE Vision Bootstrap 区间边界。
inline constexpr std::uint32_t kBootstrapEnd = 0x00001000;

} // namespace camera::core::addresses

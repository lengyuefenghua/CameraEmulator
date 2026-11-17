#include "core/register_map.hpp"

#include "core/register_addresses.hpp"

#include <sstream>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace camera::core {
namespace {

constexpr std::uint32_t kVersion = 0x00000000;
constexpr std::uint32_t kDeviceMode = 0x00000004;
constexpr std::uint32_t kMacHigh = 0x00000008;
constexpr std::uint32_t kMacLow = 0x0000000c;
constexpr std::uint32_t kCurrentIp = 0x00000024;
constexpr std::uint32_t kSubnet = 0x00000034;
constexpr std::uint32_t kGateway = 0x00000044;
constexpr std::uint32_t kVendor = 0x00000048;
constexpr std::uint32_t kModel = 0x00000068;
constexpr std::uint32_t kVersionString = 0x00000088;
constexpr std::uint32_t kManufacturerInfo = 0x000000a8;
constexpr std::uint32_t kSerial = 0x000000d8;
constexpr std::uint32_t kUserName = 0x000000e8;
// 厂商特性寄存器统一在 0x00010000 起，避开 Bootstrap 与 XML URL 窗口。
constexpr std::uint32_t kWidth = addresses::kWidth;
constexpr std::uint32_t kHeight = addresses::kHeight;
constexpr std::uint32_t kPixelFormat = addresses::kPixelFormat;
constexpr std::uint32_t kAcquisitionCommand = addresses::kAcquisitionCommand;
constexpr std::uint32_t kAcquisitionMode = addresses::kAcquisitionMode;
constexpr std::uint32_t kFramePeriod = addresses::kFramePeriod;
constexpr std::uint32_t kTriggerMode = addresses::kTriggerMode;
constexpr std::uint32_t kTriggerSelector = addresses::kTriggerSelector;
constexpr std::uint32_t kTriggerSource = addresses::kTriggerSource;
constexpr std::uint32_t kTriggerActivation = addresses::kTriggerActivation;
constexpr std::uint32_t kTriggerSoftware = addresses::kTriggerSoftware;
constexpr std::uint32_t kSensorHeight = addresses::kSensorHeight;
constexpr std::uint32_t kSensorWidth = addresses::kSensorWidth;
constexpr std::uint32_t kPayloadSize = addresses::kPayloadSize;
constexpr std::uint32_t kUserSetSelector = addresses::kUserSetSelector;
constexpr std::uint32_t kUserSetDefault = addresses::kUserSetDefault;
constexpr std::uint32_t kUserSetSave = addresses::kUserSetSave;
constexpr std::uint32_t kUserSetLoad = addresses::kUserSetLoad;
constexpr std::uint32_t kExposureTime = addresses::kExposureTime;
constexpr std::uint32_t kExposureAuto = addresses::kExposureAuto;
constexpr std::uint32_t kGain = addresses::kGain;
constexpr std::uint32_t kGainAuto = addresses::kGainAuto;
constexpr std::uint32_t kBlackLevel = addresses::kBlackLevel;
constexpr std::uint32_t kGamma = addresses::kGamma;
constexpr std::uint32_t kBalanceWhiteAuto = addresses::kBalanceWhiteAuto;
constexpr std::uint32_t kBalanceRatioSelector = addresses::kBalanceRatioSelector;
constexpr std::uint32_t kBalanceRatio = addresses::kBalanceRatio;
constexpr std::uint32_t kReverseX = addresses::kReverseX;
constexpr std::uint32_t kReverseY = addresses::kReverseY;
constexpr std::uint32_t kTestPattern = addresses::kTestPattern;
constexpr std::uint32_t kTestPatternColor = addresses::kTestPatternColor;
constexpr std::uint32_t kChannelCount = 0x00000904;
constexpr std::uint32_t kHeartbeat = addresses::kHeartbeatTimeout;
constexpr std::uint32_t kTimestampFrequencyHigh = 0x0000093c;
constexpr std::uint32_t kTimestampFrequencyLow = 0x00000940;
constexpr std::uint32_t kTimestampControl = 0x00000944;
constexpr std::uint32_t kTimestampHigh = 0x00000948;
constexpr std::uint32_t kTimestampLow = 0x0000094c;
constexpr std::uint32_t kCcp = 0x00000a00;
constexpr std::uint32_t kStreamPort = addresses::kStreamPort;
constexpr std::uint32_t kPacketSize = addresses::kStreamPacketSize;
constexpr std::uint32_t kPacketDelay = addresses::kStreamPacketDelay;
constexpr std::uint32_t kStreamIp = addresses::kStreamDestination;

std::vector<EnumEntry> pixel_entries(bool color) {
    // 颜色模式创建时定型：黑白只提供 Mono8，彩色只提供 RGB8。
    if (color) return {{"RGB8", static_cast<std::uint32_t>(PixelFormat::RGB8)}};
    return {{"Mono8", static_cast<std::uint32_t>(PixelFormat::Mono8)}};
}

bool is_bayer(PixelFormat format) {
    return format == PixelFormat::BayerGR8 || format == PixelFormat::BayerRG8 ||
           format == PixelFormat::BayerGB8 || format == PixelFormat::BayerBG8;
}

std::vector<EnumEntry> acquisition_modes() {
    return {{"Continuous", 0}, {"SingleFrame", 1}, {"MultiFrame", 2}};
}

std::vector<EnumEntry> on_off() { return {{"Off", 0}, {"On", 1}}; }

std::vector<EnumEntry> auto_modes() { return {{"Off", 0}, {"Once", 1}, {"Continuous", 2}}; }

bool has_config_default(std::string_view name) {
    return name == "Width" || name == "Height" || name == "PixelFormat" ||
           name == "AcquisitionFrameRate" || name == "AcquisitionLineRate" ||
           name == "GevSCPHostPort" || name == "GevSCPSPacketSize" || name == "GevSCPD" ||
           name == "GevHeartbeatTimeout";
}

} // namespace

RegisterMap::RegisterMap(CameraConfig config) : config_(std::move(config)) {
    const bool lineScan = config_.sensorType == SensorType::Line;
    // 线阵：传感器宽度固定 1 条感光线，每行像素即宽度上限，行数上限放宽到通用上限。
    sensorWidth_ = lineScan ? 1u : (config_.sensorWidth != 0 ? config_.sensorWidth : config_.width);
    sensorHeight_ = lineScan ? config_.width
                             : (config_.sensorHeight != 0 ? config_.sensorHeight : config_.height);
    roiWidthMax_ = lineScan ? kMaxImageDimension : sensorWidth_;
    roiHeightMax_ = lineScan ? kMaxImageDimension : sensorHeight_;
    // XML 只能在构造时给一次快照：Offset 给满量程（RoI 上限减 1），真实可写范围由 write_u32 按当前 RoI 动态判定。
    const auto offsetXMax = roiWidthMax_ > 0 ? roiWidthMax_ - 1 : 0;
    const auto offsetYMax = roiHeightMax_ > 0 ? roiHeightMax_ - 1 : 0;
    add_scalar("GevVersion", kVersion, 0x00020002, RegisterAccess::ReadOnly);
    add_scalar("GevDeviceMode", kDeviceMode, 0x80000000, RegisterAccess::ReadOnly);
    add_scalar("GevDeviceMACAddressHigh", kMacHigh, 0x00000200, RegisterAccess::ReadOnly);
    add_scalar("GevDeviceMACAddressLow", kMacLow, 0x00000001, RegisterAccess::ReadOnly);
    add_scalar("GevCurrentIPAddress", kCurrentIp, config_.ip.host_value(), RegisterAccess::ReadOnly);
    add_scalar("GevCurrentSubnetMask", kSubnet, config_.subnetMask.host_value(), RegisterAccess::ReadOnly);
    add_scalar("GevCurrentDefaultGateway", kGateway, config_.gateway.host_value(), RegisterAccess::ReadOnly);
    add_string("DeviceVendorName", kVendor, 32, config_.vendor, "DeviceVendorName");
    add_string("DeviceModelName", kModel, 32, config_.model, "DeviceModelName");
    add_string("DeviceVersion", kVersionString, 32, config_.version, "DeviceVersion");
    add_string("DeviceManufacturerInfo", kManufacturerInfo, 48, config_.manufacturerInfo, "DeviceManufacturerInfo");
    add_string("DeviceID", kSerial, 16, config_.serial, "DeviceID");
    add_string("UserDefinedName", kUserName, 16, config_.name);
    add_scalar("SensorHeightRegister", kSensorHeight, sensorHeight_, RegisterAccess::ReadOnly,
               "SensorHeight", FeatureKind::Integer, 1, kMaxImageDimension);
    add_scalar("SensorWidthRegister", kSensorWidth, sensorWidth_, RegisterAccess::ReadOnly,
               "SensorWidth", FeatureKind::Integer, 1, kMaxImageDimension);
    add_scalar("OffsetXRegister", addresses::kOffsetX, 0, RegisterAccess::ReadWrite,
               "OffsetX", FeatureKind::Integer, 0, offsetXMax);
    add_scalar("OffsetYRegister", addresses::kOffsetY, 0, RegisterAccess::ReadWrite,
               "OffsetY", FeatureKind::Integer, 0, offsetYMax);
    add_scalar("WidthRegister", kWidth, config_.width, RegisterAccess::ReadWrite,
               "Width", FeatureKind::Integer, 1, roiWidthMax_);
    add_scalar("HeightRegister", kHeight, config_.height, RegisterAccess::ReadWrite,
               "Height", FeatureKind::Integer, 1, roiHeightMax_);
    add_scalar("BinningHorizontalRegister", addresses::kBinningHorizontal, 1, RegisterAccess::ReadWrite,
               "BinningHorizontal", FeatureKind::Integer, 1, 16);
    add_scalar("BinningVerticalRegister", addresses::kBinningVertical, 1, RegisterAccess::ReadWrite,
               "BinningVertical", FeatureKind::Integer, 1, 16);
    add_scalar("PixelFormatRegister", kPixelFormat, static_cast<std::uint32_t>(config_.pixelFormat),
               RegisterAccess::ReadWrite, "PixelFormat", FeatureKind::Enumeration, 0, 0xffffffff,
               pixel_entries(config_.pixelFormat != PixelFormat::Mono8));
    add_scalar("PayloadSizeRegister", kPayloadSize,
               static_cast<std::uint32_t>(config_.width) * config_.height *
                   (config_.pixelFormat == PixelFormat::RGB8 ? 3u : 1u),
               RegisterAccess::ReadOnly, "PayloadSize", FeatureKind::Integer, 0,
               static_cast<std::uint32_t>(kMaxFrameBytes));
    add_scalar("UserSetSelectorRegister", kUserSetSelector, 0, RegisterAccess::ReadWrite,
               "UserSetSelector", FeatureKind::Enumeration, 0, 1, {{"Default", 0}, {"UserSet1", 1}});
    add_scalar("UserSetDefaultRegister", kUserSetDefault, 0, RegisterAccess::ReadWrite,
               "UserSetDefault", FeatureKind::Enumeration, 0, 1, {{"Default", 0}, {"UserSet1", 1}});
    add_scalar("ExposureTimeRegister", kExposureTime, 10000, RegisterAccess::ReadWrite,
               "ExposureTime", FeatureKind::Integer, 10, 10000000);
    add_scalar("ExposureAutoRegister", kExposureAuto, 0, RegisterAccess::ReadWrite,
               "ExposureAuto", FeatureKind::Enumeration, 0, 2, auto_modes());
    add_scalar("GainRegister", kGain, 0, RegisterAccess::ReadWrite,
               "Gain", FeatureKind::Integer, 0, 48);
    add_scalar("GainAutoRegister", kGainAuto, 0, RegisterAccess::ReadWrite,
               "GainAuto", FeatureKind::Enumeration, 0, 2, auto_modes());
    add_scalar("BlackLevelRegister", kBlackLevel, 0, RegisterAccess::ReadWrite,
               "BlackLevel", FeatureKind::Integer, 0, 255);
    add_scalar("GammaRegister", kGamma, 100, RegisterAccess::ReadWrite,
               "Gamma", FeatureKind::Integer, 10, 400);
    add_scalar("BalanceWhiteAutoRegister", kBalanceWhiteAuto, 0, RegisterAccess::ReadWrite,
               "BalanceWhiteAuto", FeatureKind::Enumeration, 0, 2, auto_modes());
    add_scalar("BalanceRatioSelectorRegister", kBalanceRatioSelector, 0, RegisterAccess::ReadWrite,
               "BalanceRatioSelector", FeatureKind::Enumeration, 0, 2,
               {{"Red", 0}, {"Green", 1}, {"Blue", 2}});
    add_scalar("BalanceRatioRegister", kBalanceRatio, 1024, RegisterAccess::ReadWrite,
               "BalanceRatio", FeatureKind::Integer, 0, 4095);
    add_scalar("ReverseXRegister", kReverseX, 0, RegisterAccess::ReadWrite,
               "ReverseX", FeatureKind::Boolean, 0, 1);
    add_scalar("ReverseYRegister", kReverseY, 0, RegisterAccess::ReadWrite,
               "ReverseY", FeatureKind::Boolean, 0, 1);
    // 内置图案运行时可切换；档案的 builtinPattern 仅作为启动默认值。
    const auto builtinSource = config_.imageSource == "builtin" || config_.imageSource == "builtin-gradient-grid";
    const auto patternValue = !builtinSource ? 0u
        : config_.imageSource == "builtin-gradient-grid" || config_.builtinPattern == "gradient" ? 1u
        : config_.builtinPattern == "checkerboard" ? 2u
        : config_.builtinPattern == "colorbars" ? 3u : 0u;
    add_scalar("TestPatternRegister", kTestPattern, patternValue, RegisterAccess::ReadWrite,
               "TestPattern", FeatureKind::Enumeration, 0, 3,
               {{"Off", 0}, {"Gradient", 1}, {"Checkerboard", 2}, {"ColorBars", 3}});
    add_scalar("TestPatternColorModeRegister", kTestPatternColor, config_.builtinColor ? 1u : 0u,
               RegisterAccess::ReadWrite, "TestPatternColorMode", FeatureKind::Boolean, 0, 1);
    add_scalar("UserSetSaveRegister", kUserSetSave, 0, RegisterAccess::WriteOnly,
               "UserSetSave", FeatureKind::Command, 0, 1);
    add_scalar("UserSetLoadRegister", kUserSetLoad, 0, RegisterAccess::WriteOnly,
               "UserSetLoad", FeatureKind::Command, 0, 1);
    add_scalar("AcquisitionCommandRegister", kAcquisitionCommand, 0, RegisterAccess::WriteOnly,
               "AcquisitionStart", FeatureKind::Command, 0, 1);
    features_.push_back({"AcquisitionStop", "Acquisition Stop", "AcquisitionControl", {},
                         FeatureKind::Command, kAcquisitionCommand, 4, RegisterAccess::WriteOnly,
                         0, 0, 1, 0, 0, {}});
    add_scalar("AcquisitionModeRegister", kAcquisitionMode, 0, RegisterAccess::ReadWrite,
               "AcquisitionMode", FeatureKind::Enumeration, 0, 2, acquisition_modes());
    add_scalar("TriggerSelectorRegister", kTriggerSelector, 0, RegisterAccess::ReadWrite,
               "TriggerSelector", FeatureKind::Enumeration, 0, 0, {{"FrameStart", 0}});
    add_scalar("TriggerModeRegister", kTriggerMode, 0, RegisterAccess::ReadWrite,
               "TriggerMode", FeatureKind::Enumeration, 0, 1, on_off());
    add_scalar("TriggerSourceRegister", kTriggerSource, 1, RegisterAccess::ReadWrite,
               "TriggerSource", FeatureKind::Enumeration, 0, 1, {{"Line0", 0}, {"Software", 1}});
    add_scalar("TriggerActivationRegister", kTriggerActivation, 0, RegisterAccess::ReadWrite,
               "TriggerActivation", FeatureKind::Enumeration, 0, 2,
               {{"RisingEdge", 0}, {"FallingEdge", 1}, {"AnyEdge", 2}});
    add_scalar("TriggerSoftwareRegister", kTriggerSoftware, 0, RegisterAccess::WriteOnly,
               "TriggerSoftware", FeatureKind::Command, 0, 1);
    add_scalar("GevStreamChannelCountRegister", kChannelCount, 1, RegisterAccess::ReadOnly,
               "GevStreamChannelCount", FeatureKind::Integer, 1, 1);
    add_scalar("GevHeartbeatTimeoutRegister", kHeartbeat, config_.heartbeatTimeoutMs,
               RegisterAccess::ReadWrite, "GevHeartbeatTimeout", FeatureKind::Integer, 500, 60000);
    add_scalar("GevTimestampTickFrequencyHighRegister", kTimestampFrequencyHigh, 0,
               RegisterAccess::ReadOnly);
    add_scalar("GevTimestampTickFrequencyLowRegister", kTimestampFrequencyLow, 1000000,
               RegisterAccess::ReadOnly);
    add_scalar("GevTimestampControlRegister", kTimestampControl, 0, RegisterAccess::WriteOnly,
               "TimestampControlLatch", FeatureKind::Command, 0, 2);
    add_scalar("GevTimestampValueHighRegister", kTimestampHigh, 0, RegisterAccess::ReadOnly);
    add_scalar("GevTimestampValueLowRegister", kTimestampLow, 0, RegisterAccess::ReadOnly);
    add_scalar("GevCCPRegister", kCcp, 0, RegisterAccess::ReadWrite,
               "GevCCP", FeatureKind::Enumeration, 0, 3,
               {{"OpenAccess", 0}, {"ExclusiveAccess", 1}, {"ControlAccess", 2}, {"ExclusiveControlAccess", 3}});
    features_.push_back({"GevTimestampTickFrequency", "Timestamp Tick Frequency", "TransportLayerControl", {},
                         FeatureKind::Integer, kTimestampFrequencyLow, 4, RegisterAccess::ReadOnly,
                         1, 0xffffffff, 1, 0, 1000000, {}});
    features_.push_back({"GevTimestampValue", "Timestamp Value", "TransportLayerControl", {},
                         FeatureKind::Integer, kTimestampLow, 4, RegisterAccess::ReadOnly,
                         0, 0xffffffff, 1, 0, 0, {}});
    features_.push_back({"GevTimestampControlLatch", "Timestamp Control Latch", "TransportLayerControl", {},
                         FeatureKind::Command, kTimestampControl, 4, RegisterAccess::WriteOnly,
                         0, 2, 1, 2, 0, {}});
    add_scalar("GevStreamChannel0PortRegister", kStreamPort, config_.gvspPort, RegisterAccess::ReadWrite,
               "GevSCPHostPort", FeatureKind::Integer, 0, 65535);
    add_scalar("GevStreamChannel0PacketSizeRegister", kPacketSize, config_.packetSize,
               RegisterAccess::ReadWrite, "GevSCPSPacketSize", FeatureKind::Integer, 576, 9000);
    add_scalar("GevStreamChannel0PacketDelayRegister", kPacketDelay, config_.packetDelay,
               RegisterAccess::ReadWrite, "GevSCPD", FeatureKind::Integer, 0, 0xffffffff);
    add_scalar("GevStreamChannel0IPAddressRegister", kStreamIp, 0,
               RegisterAccess::ReadWrite, "GevSCDA", FeatureKind::Integer, 0, 0xffffffff);
    // 帧率特性按 fps 整数暴露（旧实现存周期微秒且写入不生效），写入直接驱动 GVSP 发送周期。
    // 线阵按行频驱动：帧率由行频÷行数派生且只读，避免两个节拍字段互相覆盖。
    if (config_.sensorType == SensorType::Line) {
        const auto framesPerSecond = config_.height == 0 ? 1u : std::max(1u, config_.frameRate / config_.height);
        add_scalar("AcquisitionFrameRateRegister", kFramePeriod, framesPerSecond, RegisterAccess::ReadOnly,
                   "AcquisitionFrameRate", FeatureKind::Integer, 1, 240);
        add_scalar("AcquisitionLineRateRegister", addresses::kLineRate, config_.frameRate,
                   RegisterAccess::ReadWrite, "AcquisitionLineRate", FeatureKind::Integer, 1, 100000);
    } else {
        add_scalar("AcquisitionFrameRateRegister", kFramePeriod, config_.frameRate,
                   RegisterAccess::ReadWrite, "AcquisitionFrameRate", FeatureKind::Integer, 1, 240);
    }

    // 偏移依赖当前 RoI，先应用其它默认值，再应用偏移。
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto& [name, value] : config_.clientParameterDefaults) {
            const bool isOffset = name == "OffsetX" || name == "OffsetY";
            if (isOffset != (pass == 1) || has_config_default(name)) continue;
            const auto feature = std::find_if(features_.begin(), features_.end(), [&name](const auto& item) {
                return item.name == name && item.access == RegisterAccess::ReadWrite &&
                       item.kind != FeatureKind::Command && item.length == 4;
            });
            if (feature != features_.end()) static_cast<void>(write_u32(feature->address, value));
        }
    }
    for (auto& feature : features_) {
        if (feature.access == RegisterAccess::ReadWrite && feature.kind != FeatureKind::Command) {
            if (const auto value = read_u32(feature.address)) feature.initialValue = *value;
        }
    }
}

RegisterMap::Cell* RegisterMap::find(std::uint32_t address) {
    const auto it = std::find_if(cells_.begin(), cells_.end(), [address](const auto& cell) {
        return cell.spec.address == address;
    });
    return it == cells_.end() ? nullptr : &*it;
}

const RegisterMap::Cell* RegisterMap::find(std::uint32_t address) const {
    const auto it = std::find_if(cells_.begin(), cells_.end(), [address](const auto& cell) {
        return cell.spec.address == address;
    });
    return it == cells_.end() ? nullptr : &*it;
}

void RegisterMap::add_scalar(std::string name, std::uint32_t address, std::uint32_t value,
                             RegisterAccess access, std::string feature, FeatureKind kind,
                             std::uint32_t minimum, std::uint32_t maximum,
                             std::vector<EnumEntry> entries) {
    RegisterSpec spec{name, address, 4, access};
    registers_.push_back(spec);
    cells_.push_back({spec, value, {}});
    if (feature.empty()) return;
    FeatureSpec featureSpec{feature, feature, {}, {}, kind, address, 4, access,
                            minimum, maximum, 1, 1, value, std::move(entries)};
    if (feature == "Width" || feature == "Height" || feature == "PixelFormat") {
        featureSpec.category = "ImageFormatControl";
    } else if (feature.starts_with("Acquisition") || feature.starts_with("Trigger")) {
        featureSpec.category = "AcquisitionControl";
    } else if (feature.starts_with("Gev")) {
        featureSpec.category = "TransportLayerControl";
    } else {
        featureSpec.category = "DeviceControl";
    }
    features_.push_back(std::move(featureSpec));
}

void RegisterMap::add_string(std::string name, std::uint32_t address, std::uint32_t length,
                             std::string value, std::string feature) {
    RegisterSpec spec{name, address, length, RegisterAccess::ReadOnly};
    registers_.push_back(spec);
    cells_.push_back({spec, 0, std::move(value)});
    if (!feature.empty()) {
        features_.push_back({feature, feature, "DeviceControl", feature,
                             FeatureKind::String, address, length, RegisterAccess::ReadOnly,
                             0, 0, 1, 0, 0, {}});
    }
}

std::optional<std::uint32_t> RegisterMap::read_u32(std::uint32_t address) const {
    const auto* cell = find(address);
    if (!cell || cell->spec.length != 4 || cell->spec.access == RegisterAccess::WriteOnly) return std::nullopt;
    return cell->value;
}

std::optional<std::string> RegisterMap::read_string(std::uint32_t address, std::uint32_t length) const {
    const auto* cell = find(address);
    if (!cell || cell->spec.length != length) return std::nullopt;
    return cell->text;
}

std::optional<std::string> RegisterMap::read_string_range(std::uint32_t address, std::uint32_t length) const {
    for (const auto& cell : cells_) {
        const auto begin = cell.spec.address;
        const auto end = begin + cell.spec.length;
        if (address >= begin && address <= end && length <= end - address && !cell.text.empty()) {
            if (address == begin && length == cell.spec.length) return cell.text;
            const auto offset = static_cast<std::size_t>(address - begin);
            return cell.text.substr(offset, length);
        }
    }
    return std::nullopt;
}

bool RegisterMap::write_string(std::uint32_t address, std::string value) {
    auto* cell = find(address);
    if (!cell || cell->spec.access == RegisterAccess::ReadOnly || value.size() > cell->spec.length) return false;
    cell->text = std::move(value);
    ++generation_;
    return true;
}

bool RegisterMap::write_u32(std::uint32_t address, std::uint32_t value) {
    auto* cell = find(address);
    if (!cell || cell->spec.length != 4 || cell->spec.access == RegisterAccess::ReadOnly) return false;
    if (address == kAcquisitionCommand) {
        if (value > 1) return false;
        acquisitionRunning_ = value == 1;
    } else if (address == kUserSetSave || address == kUserSetLoad) {
        if (!usersetHandler_) return false;
        std::string handlerError;
        return usersetHandler_(address == kUserSetSave, handlerError);
    } else if (address == kTriggerSoftware) {
        // 软触发是命令寄存器：接受写入并递增触发计数，由流发送器按次出图。
        triggerGeneration_.fetch_add(1);
    } else if (address == kTimestampControl) {
        if (value > 2) return false;
        auto* high = find(kTimestampHigh);
        auto* low = find(kTimestampLow);
        const auto ticks = static_cast<std::uint64_t>(generation_) * 100000;
        high->value = static_cast<std::uint32_t>(ticks >> 32);
        low->value = static_cast<std::uint32_t>(ticks);
    } else if (address == kPacketSize) {
        // GenTL 在协商时会带高位标志写包大小；寄存器只保留实际大小（低 30 位），内部发送再限幅。
        const auto actual = value & 0x3fffffffu;
        cell->value = actual;
        config_.packetSize = std::clamp(actual, 576u, 9000u);
    } else if (address == kPacketDelay) {
        cell->value = value;
        config_.packetDelay = value;
    } else {
        auto feature = std::find_if(features_.begin(), features_.end(), [address](const auto& item) {
            return item.address == address;
        });
        // Offset 的上限随当前 RoI 变化，由下面的几何检查负责，静态 Max 只用于 XML 展示。
        const bool dynamicOffset = address == addresses::kOffsetX || address == addresses::kOffsetY;
        if (!dynamicOffset && feature != features_.end() && (value < feature->minimum || value > feature->maximum)) return false;
        // 几何约束：RoI 必须落在传感器范围内（真实相机的 Width/Height/Offset 联动）。
        if (address == kWidth) {
            const auto offsetX = read_u32(addresses::kOffsetX).value_or(0);
            if (value == 0 || offsetX > roiWidthMax_ || value > roiWidthMax_ - offsetX) return false;
            config_.width = value;
        }
        if (address == kHeight) {
            const auto offsetY = read_u32(addresses::kOffsetY).value_or(0);
            if (value == 0 || offsetY > roiHeightMax_ || value > roiHeightMax_ - offsetY) return false;
            config_.height = value;
        }
        if (address == addresses::kOffsetX) {
            // 用减法判定，避免 value + width 的 uint32 回绕把越界写放进来。
            if (config_.width > roiWidthMax_ || value > roiWidthMax_ - config_.width) return false;
        }
        if (address == addresses::kOffsetY) {
            if (config_.height > roiHeightMax_ || value > roiHeightMax_ - config_.height) return false;
        }
        cell->value = value;
        if (address == kPixelFormat) {
            const auto format = static_cast<PixelFormat>(value);
            if (format == PixelFormat::Mono8 || format == PixelFormat::RGB8 || is_bayer(format)) {
                config_.pixelFormat = format;
            }
        }
        if (address == kWidth || address == kHeight || address == kPixelFormat) {
            if (auto* payload = find(kPayloadSize)) {
                payload->value = config_.width * config_.height *
                                 (config_.pixelFormat == PixelFormat::RGB8 ? 3u : 1u);
            }
        }
        if (address == kHeartbeat) config_.heartbeatTimeoutMs = value;
        // 帧率特性写入后要同步到发送周期，否则客户端改了没反应。
        if (address == kFramePeriod) config_.frameRate = value;
        // 线阵行频写入：同步配置并刷新派生的只读帧率节点。
        if (address == addresses::kLineRate) {
            config_.frameRate = value;
            if (auto* frames = find(kFramePeriod)) {
                frames->value = config_.height == 0 ? 1u : std::max(1u, value / config_.height);
            }
        }
        if (address == kStreamPort) config_.gvspPort = static_cast<std::uint16_t>(value);
    }
    ++generation_;
    return true;
}

bool RegisterMap::write_bytes(std::uint32_t address, std::span<const std::byte> bytes) {
    auto* cell = find(address);
    if (!cell || cell->spec.access == RegisterAccess::ReadOnly || bytes.size() > cell->spec.length) return false;
    if (cell->spec.length == 4 && bytes.size() == 4) {
        const auto value = (std::to_integer<std::uint32_t>(bytes[0]) << 24) |
                           (std::to_integer<std::uint32_t>(bytes[1]) << 16) |
                           (std::to_integer<std::uint32_t>(bytes[2]) << 8) |
                           std::to_integer<std::uint32_t>(bytes[3]);
        return write_u32(address, value);
    }
    return false;
}

void RegisterMap::set_stream_port(std::uint16_t port) noexcept {
    if (auto* cell = find(kStreamPort)) cell->value = port;
}

void RegisterMap::set_userset_handler(UserSetHandler handler) { usersetHandler_ = std::move(handler); }

bool RegisterMap::save_userset(std::string& error) {
    if (!usersetHandler_) {
        error = "user set handler is not configured";
        return false;
    }
    return usersetHandler_(true, error);
}

namespace {
// 用户参数集覆盖所有可写特性；命令寄存器与会话级参数（CCP/流目的）不持久化。
bool is_persistable(const FeatureSpec& feature) {
    if (feature.kind == FeatureKind::Command) return false;
    if (feature.access != RegisterAccess::ReadWrite || feature.length != 4) return false;
    return feature.address != addresses::kControlChannelPrivilege &&
           feature.address != addresses::kStreamPort &&
           feature.address != addresses::kStreamDestination;
}
} // namespace

std::string RegisterMap::capture_userset() const {
    std::ostringstream out;
    out << "{\"schemaVersion\":1";
    for (const auto& feature : features_) {
        if (!is_persistable(feature)) continue;
        if (const auto value = read_u32(feature.address)) out << ",\"" << feature.name << "\":" << *value;
    }
    out << "}";
    return out.str();
}

bool RegisterMap::restore_userset(std::string_view json, std::string& error) {
    error.clear();
    if (json.empty()) {
        error = "user set content is empty";
        return false;
    }
    struct PendingValue {
        std::string name;
        std::uint32_t address;
        std::uint32_t value;
    };
    // 先整体解析：解析失败时一个寄存器都不改，避免半份参数集污染当前状态。
    std::vector<PendingValue> pending;
    for (const auto& feature : features_) {
        if (!is_persistable(feature)) continue;
        const auto key = std::string("\"") + feature.name + "\"";
        const auto keyPosition = json.find(key);
        if (keyPosition == std::string_view::npos) continue;
        const auto colon = json.find(':', keyPosition + key.size());
        if (colon == std::string_view::npos) {
            error = std::string("user set is missing value for ") + feature.name;
            return false;
        }
        std::size_t begin = colon + 1;
        while (begin < json.size() && (json[begin] == ' ' || json[begin] == '\t')) ++begin;
        std::uint64_t parsed = 0;
        std::size_t digits = 0;
        while (begin + digits < json.size() && json[begin + digits] >= '0' && json[begin + digits] <= '9') {
            parsed = parsed * 10 + static_cast<std::uint64_t>(json[begin + digits] - '0');
            ++digits;
        }
        if (digits == 0 || parsed > 0xffffffffull) {
            error = std::string("user set has an invalid value for ") + feature.name;
            return false;
        }
        pending.push_back({feature.name, feature.address, static_cast<std::uint32_t>(parsed)});
    }
    if (pending.empty()) {
        error = "user set contains no known features";
        return false;
    }
    const auto pending_value = [&pending](std::uint32_t address, std::uint32_t fallback) {
        const auto it = std::find_if(pending.begin(), pending.end(), [address](const auto& value) {
            return value.address == address;
        });
        return it == pending.end() ? fallback : it->value;
    };
    const auto width = std::clamp(pending_value(addresses::kWidth, config_.width), 1u, roiWidthMax_);
    const auto height = std::clamp(pending_value(addresses::kHeight, config_.height), 1u, roiHeightMax_);
    const auto offsetX = std::min(pending_value(addresses::kOffsetX, read_u32(addresses::kOffsetX).value_or(0)),
                                  roiWidthMax_ - width);
    const auto offsetY = std::min(pending_value(addresses::kOffsetY, read_u32(addresses::kOffsetY).value_or(0)),
                                  roiHeightMax_ - height);
    for (const auto& entry : pending) {
        if (entry.address == addresses::kWidth || entry.address == addresses::kHeight ||
            entry.address == addresses::kOffsetX || entry.address == addresses::kOffsetY) continue;
        const auto feature = std::find_if(features_.begin(), features_.end(), [&entry](const auto& value) {
            return value.address == entry.address;
        });
        if (feature == features_.end() || entry.value < feature->minimum || entry.value > feature->maximum) {
            error = "user set value rejected for " + entry.name;
            return false;
        }
    }

    // 几何恢复先清偏移，再写入钳制后的尺寸与偏移，避免顺序触发越界拒绝。
    (void)write_u32(addresses::kOffsetX, 0);
    (void)write_u32(addresses::kOffsetY, 0);
    for (const auto& entry : pending) {
        if (entry.address == addresses::kWidth || entry.address == addresses::kHeight ||
            entry.address == addresses::kOffsetX || entry.address == addresses::kOffsetY) continue;
        if (!write_u32(entry.address, entry.value)) {
            error = "user set value rejected for " + entry.name;
            return false;
        }
    }
    if (!write_u32(addresses::kWidth, width) || !write_u32(addresses::kHeight, height) ||
        !write_u32(addresses::kOffsetX, offsetX) || !write_u32(addresses::kOffsetY, offsetY)) {
        error = "user set geometry rejected";
        return false;
    }
    return true;
}
} // namespace camera::core

#include "core/camera_model.hpp"
#include "core/config_json.hpp"
#include "core/register_addresses.hpp"
#include "core/register_map.hpp"
#include "protocol/genicam_xml_generator.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <sstream>
#include <string>

namespace {

std::string attribute_value(const std::string& line, const std::string& name) {
    const auto key = " " + name + "=\"";
    const auto begin = line.find(key);
    if (begin == std::string::npos) return {};
    const auto valueBegin = begin + key.size();
    const auto end = line.find('"', valueBegin);
    if (end == std::string::npos) return {};
    return line.substr(valueBegin, end - valueBegin);
}

std::string element_text(const std::string& line, const std::string& element) {
    const auto beginTag = "<" + element + ">";
    const auto begin = line.find(beginTag);
    if (begin == std::string::npos) return {};
    const auto valueBegin = begin + beginTag.size();
    const auto end = line.find("</" + element + ">", valueBegin);
    if (end == std::string::npos) return {};
    return line.substr(valueBegin, end - valueBegin);
}

} // namespace

TEST_CASE("RegisterMap initializes client defaults from camera config", "[RegisterMapContract]") {
    camera::core::CameraConfig config;
    config.imageSource = "builtin";
    config.builtinPattern = "checkerboard";
    config.builtinColor = false;
    config.clientParameterDefaults["ExposureTime"] = 18000;
    config.clientParameterDefaults["TestPattern"] = 3;
    config.clientParameterDefaults["TestPatternColorMode"] = 1;
    camera::core::RegisterMap configured(config);
    REQUIRE(configured.read_u32(camera::core::addresses::kExposureTime) == 18000);
    REQUIRE(configured.read_u32(camera::core::addresses::kTestPattern) == 3);
    REQUIRE(configured.read_u32(camera::core::addresses::kTestPatternColor) == 1);
    REQUIRE(configured.config().builtinPattern == "checkerboard");
    REQUIRE_FALSE(configured.config().builtinColor);

    config.clientParameterDefaults.clear();
    const auto legacyConfig = camera::core::config_from_json(camera::core::config_to_json(config));
    camera::core::RegisterMap legacy(legacyConfig);
    REQUIRE(legacy.read_u32(camera::core::addresses::kExposureTime) == 10000);
    REQUIRE(legacy.read_u32(camera::core::addresses::kTestPattern) == 2);
    REQUIRE(legacy.read_u32(camera::core::addresses::kTestPatternColor) == 0);
}

// 契约：每个寄存器地址只出现一次；每个 pValue 都指向已声明的节点。
TEST_CASE("Generated XML keeps one register node per address and valid pValue links", "[RegisterMapContract]") {
    camera::core::CameraConfig config;
    config.id = "register-contract";
    config.width = 640;
    config.height = 480;
    camera::core::RegisterMap map(config);
    const auto xml = camera::protocol::GenicamXmlGenerator::generate(map);

    std::istringstream stream(xml);
    std::string line;
    std::map<std::string, std::string> addressOwner;
    std::set<std::string> nodeNames;
    std::set<std::string> pValues;
    std::string pendingRegisterName;

    while (std::getline(stream, line)) {
        const auto isRegisterNode = line.find("<IntReg Name=\"") != std::string::npos ||
                                    line.find("<StringReg Name=\"") != std::string::npos;
        if (isRegisterNode) {
            pendingRegisterName = attribute_value(line, "Name");
        } else if (!pendingRegisterName.empty() && line.find("<Address>") != std::string::npos) {
            const auto address = element_text(line, "Address");
            const auto inserted = addressOwner.emplace(address, pendingRegisterName);
            REQUIRE(inserted.second);
            // 0x200–0x5FF 是 GigE Vision 的 XML URL 窗口，任何特性寄存器都不得落在这里。
            const auto value = std::stoul(address, nullptr, 0);
            const bool inXmlUrlWindow = value >= 0x200ul && value < 0x600ul;
            REQUIRE_FALSE(inXmlUrlWindow);
            nodeNames.insert(pendingRegisterName);
            pendingRegisterName.clear();
        }
        const auto pValue = element_text(line, "pValue");
        if (!pValue.empty()) pValues.insert(pValue);
    }

    REQUIRE_FALSE(addressOwner.empty());
    REQUIRE_FALSE(pValues.empty());
    for (const auto& pValue : pValues) {
        // 每个 pValue 必须引用已声明的寄存器节点。
        INFO("pValue = " << pValue);
        REQUIRE(nodeNames.count(pValue) == 1);
    }
}

TEST_CASE("User set snapshot restores persisted features", "[RegisterMapContract]") {
    camera::core::CameraConfig config;
    config.id = "userset";
    config.width = 640;
    config.height = 480;
    camera::core::RegisterMap source(config);
    REQUIRE(source.write_u32(camera::core::addresses::kUserSetSelector, 1));
    REQUIRE(source.write_u32(camera::core::addresses::kTriggerMode, 1));
    REQUIRE(source.write_u32(camera::core::addresses::kAcquisitionMode, 1));
    REQUIRE(source.write_u32(camera::core::addresses::kWidth, 320));
    REQUIRE(source.write_u32(camera::core::addresses::kPixelFormat,
                             static_cast<std::uint32_t>(camera::core::PixelFormat::RGB8)));
    const auto snapshot = source.capture_userset();

    camera::core::RegisterMap restored(config);
    std::string error;
    REQUIRE(restored.restore_userset(snapshot, error));
    REQUIRE(restored.read_u32(camera::core::addresses::kUserSetSelector).value_or(0) == 1);
    REQUIRE(restored.read_u32(camera::core::addresses::kTriggerMode).value_or(0) == 1);
    REQUIRE(restored.read_u32(camera::core::addresses::kAcquisitionMode).value_or(0) == 1);
    REQUIRE(restored.read_u32(camera::core::addresses::kWidth).value_or(0) == 320);
    REQUIRE(restored.read_u32(camera::core::addresses::kPayloadSize).value_or(0) == 320u * 480u * 3u);

    camera::core::RegisterMap broken(config);
    REQUIRE(broken.write_u32(camera::core::addresses::kWidth, 639));
    REQUIRE_FALSE(broken.restore_userset("{\"Width\":\"bad\",\"OffsetX\":1}", error));
    // 解析失败必须一个寄存器都不改（包括先归零偏移这类副作用）。
    REQUIRE(broken.read_u32(camera::core::addresses::kWidth).value_or(0) == 639u);
    REQUIRE(broken.read_u32(camera::core::addresses::kOffsetX).value_or(1) == 0u);
}

TEST_CASE("User set overrides defaults and clamps geometry", "[RegisterMapContract]") {
    camera::core::CameraConfig config;
    config.width = 80;
    config.height = 70;
    config.sensorWidth = 100;
    config.sensorHeight = 100;
    config.clientParameterDefaults["OffsetX"] = 10;
    config.clientParameterDefaults["OffsetY"] = 10;
    camera::core::RegisterMap registers(config);

    std::string error;
    REQUIRE(registers.restore_userset(
        R"({"ExposureTime":20000,"Width":120,"Height":110,"OffsetX":20,"OffsetY":25})", error));
    REQUIRE(registers.read_u32(camera::core::addresses::kExposureTime) == 20000);
    REQUIRE(registers.read_u32(camera::core::addresses::kWidth) == 100);
    REQUIRE(registers.read_u32(camera::core::addresses::kHeight) == 100);
    REQUIRE(registers.read_u32(camera::core::addresses::kOffsetX) == 0);
    REQUIRE(registers.read_u32(camera::core::addresses::kOffsetY) == 0);
    REQUIRE(registers.config().width == 100);
    REQUIRE(registers.config().clientParameterDefaults.at("OffsetX") == 10);
}

TEST_CASE("Width and Height cannot exceed the sensor area", "[RegisterMapContract]") {
    camera::core::CameraConfig config;
    config.id = "roi-guard";
    config.width = 640;
    config.height = 480;
    camera::core::RegisterMap map(config);
    REQUIRE_FALSE(map.write_u32(camera::core::addresses::kWidth, 641));
    REQUIRE_FALSE(map.write_u32(camera::core::addresses::kHeight, 481));
    REQUIRE(map.write_u32(camera::core::addresses::kWidth, 639));
    REQUIRE(map.write_u32(camera::core::addresses::kOffsetX, 1));
    REQUIRE_FALSE(map.write_u32(camera::core::addresses::kWidth, 640));
}

TEST_CASE("AcquisitionFrameRate drives the stream frame rate", "[RegisterMapContract]") {
    camera::core::CameraConfig config;
    config.frameRate = 10;
    camera::core::RegisterMap registers(config);

    REQUIRE(registers.read_u32(camera::core::addresses::kFramePeriod).value_or(0) == 10);
    REQUIRE(registers.write_u32(camera::core::addresses::kFramePeriod, 30));
    REQUIRE(registers.config().frameRate == 30);
    // 超出 1..240 的写入必须拒绝，否则发送周期会被算成 0。
    REQUIRE_FALSE(registers.write_u32(camera::core::addresses::kFramePeriod, 0));
    REQUIRE(registers.config().frameRate == 30);
}

TEST_CASE("User set restores a RoI offset together with its width", "[RegisterMapContract]") {
    camera::core::CameraConfig config;
    config.width = 640;
    config.height = 480;
    camera::core::RegisterMap source(config);
    REQUIRE(source.write_u32(camera::core::addresses::kWidth, 639));
    REQUIRE(source.write_u32(camera::core::addresses::kOffsetX, 1));
    const auto userset = source.capture_userset();

    // 整幅 640 的相机恢复「宽 639 + 偏移 1」：先写 Offset 再写 Width 会被几何检查拒绝。
    camera::core::RegisterMap target(config);
    std::string error;
    REQUIRE(target.restore_userset(userset, error));
    REQUIRE(target.read_u32(camera::core::addresses::kWidth).value_or(0) == 639u);
    REQUIRE(target.read_u32(camera::core::addresses::kOffsetX).value_or(1) == 1u);
}

TEST_CASE("RoI offsets reject values that would wrap the sensor bound", "[RegisterMapContract]") {
    camera::core::CameraConfig config;
    config.width = 640;
    config.height = 480;
    camera::core::RegisterMap map(config);
    // 0xFFFFFFFF + 640 在 uint32 里回绕成 639，减法式判定必须拒绝。
    REQUIRE_FALSE(map.write_u32(camera::core::addresses::kOffsetX, 0xFFFFFFFFu));
    REQUIRE_FALSE(map.write_u32(camera::core::addresses::kOffsetY, 0xFFFFFFFFu));
}

TEST_CASE("Line scan keeps sensor width one but allows per-line pixel width", "[RegisterMapContract]") {
    camera::core::CameraConfig config;
    config.sensorType = camera::core::SensorType::Line;
    config.sensorWidth = 1;
    config.sensorHeight = 2048;
    config.width = 2048;
    config.height = 256;
    config.frameRate = 20000;
    camera::core::RegisterMap map(config);

    REQUIRE(map.read_u32(camera::core::addresses::kSensorWidth).value_or(0) == 1);
    // 传感器宽度 1 不能把可写宽度上限压成 1，且每行像素可以调大。
    REQUIRE(map.write_u32(camera::core::addresses::kWidth, 2048));
    REQUIRE(map.write_u32(camera::core::addresses::kHeight, 256));
    REQUIRE(map.write_u32(camera::core::addresses::kWidth, 4096));
    REQUIRE_FALSE(map.write_u32(camera::core::addresses::kWidth, 16385));

    const auto lineRate = std::find_if(map.features().begin(), map.features().end(),
                                       [](const auto& feature) { return feature.name == "AcquisitionLineRate"; });
    REQUIRE(lineRate != map.features().end());
    REQUIRE(lineRate->maximum == 100000);
    REQUIRE(map.write_u32(camera::core::addresses::kLineRate, 20000));
    REQUIRE(map.config().frameRate == 20000);
    // 帧率由行频÷行数派生且只读，避免两个节拍字段互相覆盖。
    REQUIRE(map.read_u32(camera::core::addresses::kFramePeriod).value_or(0) == 78);
    REQUIRE_FALSE(map.write_u32(camera::core::addresses::kFramePeriod, 30));
}

#include "core/camera_model.hpp"
#include "core/config_json.hpp"
#include "core/register_addresses.hpp"
#include "core/validation.hpp"
#include "engine/engine_facade.hpp"
#include "support/test_bitmap.hpp"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("IPv4 address parsing preserves the numeric address", "[Core]") {
    const auto address = camera::core::Ipv4Address::parse("192.168.163.183");
    REQUIRE(address.host_value() == 0xc0a8a3b7u);
    REQUIRE(address.to_string() == "192.168.163.183");
}

TEST_CASE("Camera validation reports loopback deployment warning", "[Core]") {
    const camera::test::TemporaryBitmap bitmap;
    camera::core::CameraConfig config;
    config.imagePath = bitmap.path().string();
    const auto result = camera::core::validate(config);
    REQUIRE(result.valid());
    REQUIRE_FALSE(result.warnings.empty());
}

TEST_CASE("Camera config round-trips client parameter defaults", "[Core]") {
    auto json = camera::core::config_to_json(camera::core::CameraConfig{});
    json.insert(json.rfind('}'), ",\n  \"clientParameterDefaults\": {\"ExposureTime\": 12345, \"Gain\": 6}\n");

    const auto roundTrip = camera::core::config_to_json(camera::core::config_from_json(json));
    REQUIRE(roundTrip.find("\"ExposureTime\": 12345") != std::string::npos);
    REQUIRE(roundTrip.find("\"Gain\": 6") != std::string::npos);
}

TEST_CASE("Camera config rejects malformed client parameter defaults", "[Core]") {
    auto json = camera::core::config_to_json(camera::core::CameraConfig{});
    json.insert(json.rfind('}'), ",\n  \"clientParameterDefaults\": {\"ExposureTime\":\"not-a-number\"}\n");
    REQUIRE_THROWS(camera::core::config_from_json(json));
}

TEST_CASE("Camera config rejects duplicate client parameter defaults fields", "[Core]") {
    auto json = camera::core::config_to_json(camera::core::CameraConfig{});
    json.insert(json.rfind('}'),
                ",\n  \"clientParameterDefaults\": {\"ExposureTime\":12345},"
                "\n  \"clientParameterDefaults\": {\"Gain\":6}\n");
    REQUIRE_THROWS(camera::core::config_from_json(json));
}

TEST_CASE("Local image geometry overrides explicit sensor dimensions", "[Core]") {
    const camera::test::TemporaryBitmap bitmap;
    camera::core::CameraConfig config;
    config.imageSource = "file";
    config.imagePath = bitmap.path().string();
    config.sensorWidth = 1;
    config.sensorHeight = 1;
    config.width = 1;
    config.height = 1;

    camera::engine::EngineFacade engine;
    std::string error;
    REQUIRE(engine.create_camera(config, error));
    const auto* registers = engine.registers();
    REQUIRE(registers != nullptr);
    REQUIRE(registers->read_u32(camera::core::addresses::kSensorWidth) == 2);
    REQUIRE(registers->read_u32(camera::core::addresses::kSensorHeight) == 2);
    REQUIRE(registers->read_u32(camera::core::addresses::kWidth) == 2);
    REQUIRE(registers->read_u32(camera::core::addresses::kHeight) == 2);
    REQUIRE(config.sensorWidth == 1);
    REQUIRE(config.width == 1);
}

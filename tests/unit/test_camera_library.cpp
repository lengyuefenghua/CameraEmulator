#include "core/camera_library.hpp"
#include "core/config_json.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>

namespace {
class TemporaryDirectory final {
public:
    explicit TemporaryDirectory(const std::string& name)
        : path_(std::filesystem::temp_directory_path() / name) {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
        std::filesystem::create_directories(path_);
    }

    ~TemporaryDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

void write_text(const std::filesystem::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    REQUIRE(out.good());
    out << content;
}

camera::core::CameraConfig line_camera() {
    camera::core::CameraConfig config;
    config.id = "cam-0001";
    config.name = "线阵黑白-01";
    config.sensorType = camera::core::SensorType::Line;
    config.sensorWidth = 1;
    config.sensorHeight = 2048;
    config.width = 2048;
    config.height = 256;
    config.frameRate = 20000;
    config.imageSource = "builtin";
    config.builtinPattern = "gradient";
    return config;
}
} // namespace

TEST_CASE("Camera library round-trips display name, sensor type and geometry", "[CameraLibrary]") {
    TemporaryDirectory directory("camera-emulator-library-roundtrip");

    std::string error;
    REQUIRE(camera::core::CameraLibrary::save(directory.path(), line_camera(), error));

    const auto cameras = camera::core::CameraLibrary::scan(directory.path());
    REQUIRE(cameras.size() == 1);
    REQUIRE(cameras.front().key == "cam-0001");
    REQUIRE(cameras.front().config.name == "线阵黑白-01");
    REQUIRE(cameras.front().config.sensorType == camera::core::SensorType::Line);
    REQUIRE(cameras.front().config.sensorWidth == 1);
    REQUIRE(cameras.front().config.sensorHeight == 2048);
    REQUIRE(cameras.front().config.frameRate == 20000);
    REQUIRE(cameras.front().usable);
}

TEST_CASE("Camera library keeps corrupt entries with a reason", "[CameraLibrary]") {
    TemporaryDirectory directory("camera-emulator-library-corrupt");
    write_text(directory.path() / "cam-0009.json", "{ not valid json");

    const auto cameras = camera::core::CameraLibrary::scan(directory.path());
    REQUIRE(cameras.size() == 1);
    REQUIRE(cameras.front().key == "cam-0009");
    REQUIRE_FALSE(cameras.front().usable);
    REQUIRE_FALSE(cameras.front().error.empty());
}

TEST_CASE("Legacy import is idempotent and keeps the old file name as stable key", "[CameraLibrary]") {
    TemporaryDirectory directory("camera-emulator-library-import");
    const auto camerasDirectory = directory.path() / "cameras";
    const auto legacyDirectory = directory.path() / "virtual-cameras";
    std::filesystem::create_directories(legacyDirectory);

    auto legacy = line_camera();
    legacy.id = "default-line-camera";
    legacy.name = "";
    legacy.sensorType = camera::core::SensorType::Area;
    legacy.sensorWidth = 0;
    legacy.sensorHeight = 0;
    legacy.width = 640;
    legacy.height = 480;
    legacy.frameRate = 10;
    write_text(legacyDirectory / "default-line-camera.json", camera::core::config_to_json(legacy));

    const auto first = camera::core::CameraLibrary::import_legacy(camerasDirectory, legacyDirectory);
    REQUIRE(first.imported == 1);
    const auto second = camera::core::CameraLibrary::import_legacy(camerasDirectory, legacyDirectory);
    REQUIRE(second.imported == 0);

    const auto cameras = camera::core::CameraLibrary::scan(camerasDirectory);
    REQUIRE(cameras.size() == 1);
    REQUIRE(cameras.front().key == "default-line-camera");
    REQUIRE(cameras.front().config.name == "default-line-cam");
    REQUIRE(cameras.front().usable);
}

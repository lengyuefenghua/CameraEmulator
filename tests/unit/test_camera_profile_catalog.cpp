#include "core/camera_profile_catalog.hpp"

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
} // namespace

TEST_CASE("Profile catalog retains invalid JSON profiles with a reason", "[CameraProfileCatalog]") {
    TemporaryDirectory directory("camera-emulator-profile-catalog-invalid");
    write_text(directory.path() / "invalid.json", "{ not valid json");

    const auto profiles = camera::core::CameraProfileCatalog::scan(directory.path());

    REQUIRE(profiles.size() == 1);
    REQUIRE_FALSE(profiles.front().startable);
    REQUIRE_FALSE(profiles.front().error.empty());
}

TEST_CASE("Profile catalog rejects relative image paths", "[CameraProfileCatalog]") {
    TemporaryDirectory directory("camera-emulator-profile-catalog-relative");
    write_text(directory.path() / "relative.json", R"({
        "schemaVersion": 1,
        "id": "relative",
        "vendor": "CameraEmulator",
        "model": "VirtualGigE",
        "serial": "CE000101",
        "version": "1.0.0",
        "manufacturerInfo": "test",
        "ip": "127.0.0.2",
        "subnetMask": "255.0.0.0",
        "gateway": "0.0.0.0",
        "httpPort": 18001,
        "gvspPort": 3957,
        "width": 640,
        "height": 480,
        "pixelFormat": 17301505,
        "packetSize": 1400,
        "packetDelay": 0,
        "heartbeatTimeoutMs": 3000,
        "frameRate": 10,
        "imagePath": "image.bmp"
    })");

    const auto profiles = camera::core::CameraProfileCatalog::scan(directory.path());

    REQUIRE(profiles.size() == 1);
    REQUIRE_FALSE(profiles.front().startable);
}

TEST_CASE("Profile catalog accepts the builtin gradient grid without an image path", "[CameraProfileCatalog]") {
    TemporaryDirectory directory("camera-emulator-profile-catalog-builtin");
    write_text(directory.path() / "builtin.json", R"({
        "schemaVersion": 1,
        "id": "builtin",
        "vendor": "CameraEmulator",
        "model": "VirtualGigE",
        "serial": "CE000102",
        "version": "1.0.0",
        "manufacturerInfo": "test",
        "ip": "198.18.30.2",
        "subnetMask": "255.255.255.0",
        "gateway": "0.0.0.0",
        "httpPort": 18100,
        "gvspPort": 18101,
        "width": 640,
        "height": 480,
        "pixelFormat": 17301505,
        "packetSize": 1400,
        "packetDelay": 0,
        "heartbeatTimeoutMs": 3000,
        "frameRate": 10,
        "imageSource": "builtin-gradient-grid"
    })");

    const auto profiles = camera::core::CameraProfileCatalog::scan(directory.path());

    REQUIRE(profiles.size() == 1);
    REQUIRE(profiles.front().startable);
}

TEST_CASE("Profile catalog rejects an unknown image source", "[CameraProfileCatalog]") {
    TemporaryDirectory directory("camera-emulator-profile-catalog-unknown-source");
    write_text(directory.path() / "unknown-source.json", R"({
        "schemaVersion": 1,
        "id": "unknown-source",
        "vendor": "CameraEmulator",
        "model": "VirtualGigE",
        "serial": "CE000103",
        "version": "1.0.0",
        "manufacturerInfo": "test",
        "ip": "198.18.31.2",
        "subnetMask": "255.255.255.0",
        "gateway": "0.0.0.0",
        "httpPort": 18200,
        "gvspPort": 18201,
        "width": 2048,
        "height": 256,
        "pixelFormat": 17301505,
        "packetSize": 1400,
        "packetDelay": 0,
        "heartbeatTimeoutMs": 3000,
        "frameRate": 10,
        "imageSource": "unsupported"
    })");

    const auto profiles = camera::core::CameraProfileCatalog::scan(directory.path());

    REQUIRE(profiles.size() == 1);
    REQUIRE_FALSE(profiles.front().startable);
}

TEST_CASE("Profile catalog parses builtin pattern and cache options", "[CameraProfileCatalog]") {
    TemporaryDirectory directory("camera-emulator-profile-catalog-builtin-options");
    write_text(directory.path() / "pattern.json", R"({
        "schemaVersion": 1,
        "id": "pattern",
        "vendor": "INOVANCE",
        "model": "Pattern",
        "serial": "PAT000001",
        "version": "1.0.0",
        "manufacturerInfo": "INOVANCE",
        "ip": "198.19.10.2",
        "subnetMask": "255.255.255.0",
        "gateway": "0.0.0.0",
        "httpPort": 80,
        "gvspPort": 18101,
        "width": 640,
        "height": 480,
        "pixelFormat": 17301505,
        "packetSize": 1400,
        "packetDelay": 0,
        "heartbeatTimeoutMs": 3000,
        "frameRate": 10,
        "imageSource": "builtin",
        "builtinPattern": "checkerboard",
        "builtinColor": true,
        "imageCache": false
    })");

    const auto profiles = camera::core::CameraProfileCatalog::scan(directory.path());

    REQUIRE(profiles.size() == 1);
    REQUIRE(profiles.front().startable);
    REQUIRE(profiles.front().config.builtinPattern == "checkerboard");
    REQUIRE(profiles.front().config.builtinColor);
    REQUIRE_FALSE(profiles.front().config.imageCache);
}

TEST_CASE("Profile catalog rejects unknown builtin patterns", "[CameraProfileCatalog]") {
    TemporaryDirectory directory("camera-emulator-profile-catalog-bad-pattern");
    write_text(directory.path() / "bad.json", R"({
        "schemaVersion": 1,
        "id": "bad-pattern",
        "vendor": "INOVANCE",
        "model": "Pattern",
        "serial": "PAT000002",
        "version": "1.0.0",
        "manufacturerInfo": "INOVANCE",
        "ip": "198.19.11.2",
        "subnetMask": "255.255.255.0",
        "gateway": "0.0.0.0",
        "httpPort": 80,
        "gvspPort": 18101,
        "width": 640,
        "height": 480,
        "pixelFormat": 17301505,
        "packetSize": 1400,
        "packetDelay": 0,
        "heartbeatTimeoutMs": 3000,
        "frameRate": 10,
        "imageSource": "builtin",
        "builtinPattern": "spiral"
    })");

    const auto profiles = camera::core::CameraProfileCatalog::scan(directory.path());

    REQUIRE(profiles.size() == 1);
    REQUIRE_FALSE(profiles.front().startable);
    REQUIRE_FALSE(profiles.front().error.empty());
}

TEST_CASE("Profile catalog unescapes Windows paths saved by the GUI", "[CameraProfileCatalog]") {
    TemporaryDirectory directory("camera-emulator-profile-catalog-escaped-path");
    const auto imageDirectory = directory.path() / "images";
    std::filesystem::create_directories(imageDirectory);
    write_text(imageDirectory / "shot.bmp", "BM");

    // 模拟 QJsonDocument 输出：Windows 路径中的反斜杠被转义为两个字符。
    std::string jsonPath;
    for (const auto character : (imageDirectory / "shot.bmp").string()) {
        if (character == '\\') {
            jsonPath += "\\\\";
        } else {
            jsonPath.push_back(character);
        }
    }

    write_text(directory.path() / "gui.json", std::string(R"({
        "schemaVersion": 1,
        "id": "gui-path",
        "vendor": "INOVANCE",
        "model": "GuiPath",
        "serial": "GUI000001",
        "version": "1.0.0",
        "manufacturerInfo": "INOVANCE",
        "ip": "198.19.12.2",
        "subnetMask": "255.255.255.0",
        "gateway": "0.0.0.0",
        "httpPort": 80,
        "gvspPort": 18101,
        "width": 640,
        "height": 480,
        "pixelFormat": 17301505,
        "packetSize": 1400,
        "packetDelay": 0,
        "heartbeatTimeoutMs": 3000,
        "frameRate": 10,
        "imageSource": "file",
        "imagePath": ")") + jsonPath + R"("
    })");

    const auto profiles = camera::core::CameraProfileCatalog::scan(directory.path());

    REQUIRE(profiles.size() == 1);
    REQUIRE(profiles.front().startable);
}

TEST_CASE("Profile catalog accepts UTF-8 Chinese image paths", "[CameraProfileCatalog]") {
    TemporaryDirectory directory("camera-emulator-profile-catalog-utf8");
    const auto imageDirectory = directory.path() / camera::core::path_from_utf8("图库");
    std::filesystem::create_directories(imageDirectory);
    const auto imagePath = imageDirectory / camera::core::path_from_utf8("原图.png");
    write_text(imagePath, "PNG");

    const auto utf8Path = imagePath.u8string();
    std::string pathText;
    for (const auto character : utf8Path) pathText.push_back(static_cast<char>(character));
    write_text(directory.path() / "unicode.json", std::string(R"({
        "schemaVersion": 1,
        "id": "unicode-path",
        "vendor": "INOVANCE",
        "model": "UnicodePath",
        "serial": "UNI000001",
        "version": "1.0.0",
        "manufacturerInfo": "INOVANCE",
        "ip": "198.19.13.2",
        "subnetMask": "255.255.255.0",
        "gateway": "0.0.0.0",
        "httpPort": 80,
        "gvspPort": 18101,
        "width": 640,
        "height": 480,
        "pixelFormat": 17301505,
        "packetSize": 1400,
        "packetDelay": 0,
        "heartbeatTimeoutMs": 3000,
        "frameRate": 10,
        "imageSource": "file",
        "imagePath": ")") + pathText + R"("
    })");

    const auto profiles = camera::core::CameraProfileCatalog::scan(directory.path());

    REQUIRE(profiles.size() == 1);
    INFO(profiles.front().error);
    INFO(profiles.front().config.imagePath);
    INFO(pathText);
    REQUIRE(profiles.front().startable);
}

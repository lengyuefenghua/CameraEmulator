#include "engine/engine_facade.hpp"
#include "core/register_addresses.hpp"
#include "infra/win32/udp_pktinfo_transport.hpp"
#include "support/test_bitmap.hpp"
#include "wintun_test_support.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#endif

namespace {
void write_solid_bitmap(const std::filesystem::path& path, unsigned char value, unsigned width = 2,
                        unsigned height = 2) {
    const std::size_t rowBytes = (static_cast<std::size_t>(width) * 3 + 3) & ~static_cast<std::size_t>(3);
    const std::size_t pixels = rowBytes * height;
    std::vector<unsigned char> bitmap(54 + pixels, value);
    bitmap[0] = 'B';
    bitmap[1] = 'M';
    bitmap[2] = static_cast<unsigned char>(bitmap.size());
    bitmap[10] = 54;
    bitmap[14] = 40;
    bitmap[18] = static_cast<unsigned char>(width);
    bitmap[22] = static_cast<unsigned char>(height);
    bitmap[26] = 1;
    bitmap[28] = 24;
    bitmap[34] = static_cast<unsigned char>(pixels);
    std::ofstream file(path, std::ios::binary);
    REQUIRE(file.good());
    file.write(reinterpret_cast<const char*>(bitmap.data()), static_cast<std::streamsize>(bitmap.size()));
    REQUIRE(file.good());
}

std::vector<unsigned char> receive_first_payload_pixel(camera::infra::win32::UdpPktinfoTransport& receiver,
                                                       std::string& error) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline) {
        const auto packet = receiver.receive(error);
        if (!packet || packet->bytes.size() < 9 || static_cast<unsigned char>(packet->bytes[4]) != 3) continue;
        return {static_cast<unsigned char>(packet->bytes[8])};
    }
    return {};
}

void require_wintun_test_prerequisites() {
    if (!camera::test::is_elevated()) SKIP("Wintun stream integration test requires an elevated Windows test process");
    if (!camera::test::wintun_is_loadable()) SKIP("Wintun stream integration test requires a loadable wintun.dll beside the test executable");
}
}

TEST_CASE("Started camera streams complete GVSP packets to its configured host", "[StreamLoopback]") {
#ifdef _WIN32
    require_wintun_test_prerequisites();
    camera::core::CameraConfig config;
    config.id = "stream-fixed";
    config.ip = {198, 18, 10, 2};
    config.subnetMask = {255, 255, 255, 0};
    config.httpPort = 18010;
    config.gvspPort = 18011;
    config.width = 2;
    config.height = 2;
    config.frameRate = 30;
    config.packetSize = 576;
    const camera::test::TemporaryBitmap bitmap;
    config.imagePath = bitmap.path().string();

    camera::engine::EngineFacade engine;
    std::string error;
    REQUIRE(engine.create_camera(config, error));
    REQUIRE(engine.start(error));
    const auto peer = engine.peer_status();
    REQUIRE(peer.running);
    const auto hostIp = peer.hostAddress.to_string();
    const auto cameraIp = peer.cameraAddress.to_string();

    WSADATA winsock{};
    REQUIRE(WSAStartup(MAKEWORD(2, 2), &winsock) == 0);
    camera::infra::win32::UdpPktinfoTransport receiver;
    const auto receiverPort = static_cast<std::uint16_t>(config.gvspPort + 10);
    REQUIRE(receiver.open(hostIp, receiverPort, error));
    std::string acquireError;
    REQUIRE(engine.acquire_control(hostIp, 2, acquireError));
    REQUIRE(engine.write_register(hostIp, 0x0d18, peer.hostAddress.host_value(), acquireError));
    REQUIRE(engine.write_register(hostIp, 0x0d00, receiverPort, acquireError));
    REQUIRE(engine.write_register(hostIp, 0x0124, 1, acquireError));
    REQUIRE(engine.start_acquisition(error));

    bool sawLeader = false;
    bool sawPayload = false;
    bool sawTrailer = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline && !sawTrailer) {
        auto packet = receiver.receive(error);
        if (!packet || packet->bytes.size() < 8) continue;
        const auto content = static_cast<unsigned char>(packet->bytes[4]);
        if (content == 1) sawLeader = true;
        else if (content == 3) sawPayload = true;
        else if (content == 2) sawTrailer = true;
    }
    engine.stop_acquisition();
    engine.stop();
    receiver.close();
    WSACleanup();
    REQUIRE(sawLeader);
    REQUIRE(sawPayload);
    REQUIRE(sawTrailer);
#else
    SUCCEED("Windows-only integration test");
#endif
}

TEST_CASE("Directory image source advances sorted BMP frames", "[StreamLoopback]") {
#ifdef _WIN32
    require_wintun_test_prerequisites();
    const auto sequenceDirectory = std::filesystem::temp_directory_path() / "camera-emulator-sequence-loopback";
    std::error_code ignored;
    std::filesystem::remove_all(sequenceDirectory, ignored);
    std::filesystem::create_directories(sequenceDirectory);
    write_solid_bitmap(sequenceDirectory / "01-black.bmp", 0);
    write_solid_bitmap(sequenceDirectory / "02-white.bmp", 255);

    camera::core::CameraConfig config;
    config.id = "stream-sequence";
    config.ip = {198, 18, 11, 2};
    config.subnetMask = {255, 255, 255, 0};
    config.httpPort = 18020;
    config.gvspPort = 18021;
    config.width = 2;
    config.height = 2;
    config.frameRate = 5;
    config.packetSize = 576;
    config.imagePath = sequenceDirectory.string();

    camera::engine::EngineFacade engine;
    std::string error;
    REQUIRE(engine.create_camera(config, error));
    REQUIRE(engine.start(error));
    const auto peer = engine.peer_status();
    REQUIRE(peer.running);
    const auto hostIp = peer.hostAddress.to_string();
    WSADATA winsock{};
    REQUIRE(WSAStartup(MAKEWORD(2, 2), &winsock) == 0);
    camera::infra::win32::UdpPktinfoTransport receiver;
    const auto receiverPort = static_cast<std::uint16_t>(config.gvspPort + 10);
    REQUIRE(receiver.open(hostIp, receiverPort, error));
    REQUIRE(engine.acquire_control(hostIp, 2, error));
    REQUIRE(engine.write_register(hostIp, 0x0d18, peer.hostAddress.host_value(), error));
    REQUIRE(engine.write_register(hostIp, 0x0d00, receiverPort, error));
    const bool started = engine.write_register(hostIp, 0x0124, 1, error);
    const auto first = started ? receive_first_payload_pixel(receiver, error) : std::vector<unsigned char>{};
    std::this_thread::sleep_for(std::chrono::milliseconds(240));
    const auto second = started ? receive_first_payload_pixel(receiver, error) : std::vector<unsigned char>{};

    engine.stop_acquisition();
    engine.stop();
    receiver.close();
    WSACleanup();
    std::filesystem::remove_all(sequenceDirectory, ignored);
    REQUIRE(started);
    REQUIRE(first == std::vector<unsigned char>{0});
    REQUIRE(second == std::vector<unsigned char>{255});
#else
    SUCCEED("Windows-only integration test");
#endif
}

TEST_CASE("Unicode image path adopts the full sensor geometry", "[StreamLoopback]") {
#ifdef _WIN32
    require_wintun_test_prerequisites();
    const auto root = std::filesystem::temp_directory_path() / "camera-emulator-unicode-loopback";
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    const auto imageDirectory = root / camera::core::path_from_utf8("图库");
    std::filesystem::create_directories(imageDirectory);
    const auto imagePath = imageDirectory / camera::core::path_from_utf8("原图.bmp");
    write_solid_bitmap(imagePath, 128, 4, 3);

    camera::core::CameraConfig config;
    config.id = "stream-unicode";
    config.ip = {198, 18, 12, 2};
    config.subnetMask = {255, 255, 255, 0};
    config.httpPort = 18030;
    config.gvspPort = 18031;
    config.width = 2;
    config.height = 2;
    config.frameRate = 5;
    config.packetSize = 576;
    config.imageSource = "file";
    const auto utf8Path = imagePath.u8string();
    config.imagePath.assign(utf8Path.begin(), utf8Path.end());

    camera::engine::EngineFacade engine;
    std::string error;
    REQUIRE(engine.create_camera(config, error));
    REQUIRE(engine.start(error));
    auto* registers = engine.registers();
    REQUIRE(registers != nullptr);
    // 图像 4×3、档案写 2×2：传感器与输出 RoI 都要跟随图像，否则只送出左上角一块。
    REQUIRE(registers->read_u32(camera::core::addresses::kSensorWidth).value_or(0) == 4);
    REQUIRE(registers->read_u32(camera::core::addresses::kSensorHeight).value_or(0) == 3);
    REQUIRE(registers->read_u32(camera::core::addresses::kWidth).value_or(0) == 4);
    REQUIRE(registers->read_u32(camera::core::addresses::kHeight).value_or(0) == 3);

    const auto peer = engine.peer_status();
    const auto hostIp = peer.hostAddress.to_string();
    WSADATA winsock{};
    REQUIRE(WSAStartup(MAKEWORD(2, 2), &winsock) == 0);
    REQUIRE(engine.acquire_control(hostIp, 2, error));
    REQUIRE(engine.write_register(hostIp, 0x0d18, peer.hostAddress.host_value(), error));
    REQUIRE(engine.write_register(hostIp, 0x0d00, static_cast<std::uint32_t>(config.gvspPort + 10), error));
    REQUIRE(engine.write_register(hostIp, 0x0124, 1, error));
    // 中文路径若被按 ANSI 解释，这里会以 "image source status could not be read" 失败。
    REQUIRE(engine.start_acquisition(error));
    engine.stop_acquisition();
    engine.stop();
    WSACleanup();
    std::filesystem::remove_all(root, ignored);
#else
    SUCCEED("Windows-only integration test");
#endif
}

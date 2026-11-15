#include "core/register_addresses.hpp"
#include "core/register_map.hpp"
#include "engine/gvcp_dispatcher.hpp"
#include "engine/session_controller.hpp"
#include "protocol/genicam_xml_generator.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>

namespace {

void append_be16(std::vector<std::byte>& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<std::byte>(value >> 8));
    bytes.push_back(static_cast<std::byte>(value));
}

void append_be32(std::vector<std::byte>& bytes, std::uint32_t value) {
    bytes.push_back(static_cast<std::byte>(value >> 24));
    bytes.push_back(static_cast<std::byte>(value >> 16));
    bytes.push_back(static_cast<std::byte>(value >> 8));
    bytes.push_back(static_cast<std::byte>(value));
}

std::uint32_t read_be32(const std::vector<char>& bytes, std::size_t offset) {
    return (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset])) << 24) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + 1])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + 2])) << 8) |
           static_cast<unsigned char>(bytes[offset + 3]);
}

camera::infra::win32::Datagram read_memory(std::uint32_t address, std::uint32_t length) {
    std::vector<std::byte> command{std::byte{0x42}, std::byte{0x01}};
    append_be16(command, 0x0084);
    append_be16(command, 8);
    append_be16(command, 1);
    append_be32(command, address);
    append_be32(command, length);
    camera::infra::win32::Datagram result;
    result.bytes.assign(reinterpret_cast<const char*>(command.data()),
                        reinterpret_cast<const char*>(command.data() + command.size()));
    result.sourceIp = "198.18.30.1";
    result.sourcePort = 3956;
    return result;
}

} // namespace

TEST_CASE("GVCP memory read preserves XML bytes through the final partial block", "[GvcpDispatcher]") {
    camera::core::CameraConfig config;
    config.id = "xml-boundary";
    config.ip = {198, 18, 30, 2};
    config.subnetMask = {255, 255, 255, 0};
    config.imageSource = "builtin-gradient-grid";
    camera::core::RegisterMap registers(config);
    camera::engine::SessionController session(registers);
    camera::engine::GvcpDispatcher dispatcher(registers, session, {});

    // 客户端改用隧道 HTTP 取 XML；内存副本仍在 0x2000，按块读取时尾部必须零填充。
    const auto xml = camera::protocol::GenicamXmlGenerator::generate(registers);
    REQUIRE_FALSE(xml.empty());
    constexpr std::uint32_t xmlAddress = 0x2000;
    const auto xmlSize = static_cast<std::uint32_t>(xml.size());
    constexpr std::uint32_t blockSize = 1024;
    const auto finalBlockAddress = xmlAddress + ((xmlSize - 1) / blockSize) * blockSize;
    const auto finalBlock = dispatcher.dispatch(read_memory(finalBlockAddress, blockSize));

    REQUIRE(finalBlock);
    REQUIRE(static_cast<unsigned char>((*finalBlock)[3]) == 0x85);
    REQUIRE(read_be32(*finalBlock, 8) == finalBlockAddress);
    REQUIRE(finalBlock->size() == 12 + blockSize);
    REQUIRE((*finalBlock)[12] != '\0');
    REQUIRE((*finalBlock)[12 + xmlSize - finalBlockAddress + xmlAddress - 1] != '\0');
    REQUIRE((*finalBlock).back() == '\0');
}

TEST_CASE("GVCP multi-register read returns one value per requested address", "[GvcpDispatcher]") {
    camera::core::CameraConfig config;
    config.id = "multi-reg";
    config.ip = {198, 18, 30, 2};
    config.subnetMask = {255, 255, 255, 0};
    config.imageSource = "builtin-gradient-grid";
    camera::core::RegisterMap registers(config);
    camera::engine::SessionController session(registers);
    camera::engine::GvcpDispatcher dispatcher(registers, session, {});

    std::vector<std::byte> command{std::byte{0x42}, std::byte{0x01}};
    append_be16(command, 0x0080);
    append_be16(command, 12);
    append_be16(command, 7);
    append_be32(command, 0x938);
    append_be32(command, 0x900);
    append_be32(command, 0x904);
    camera::infra::win32::Datagram datagram;
    datagram.bytes.assign(reinterpret_cast<const char*>(command.data()),
                          reinterpret_cast<const char*>(command.data() + command.size()));
    datagram.sourceIp = "198.18.30.1";
    datagram.sourcePort = 3956;

    const auto response = dispatcher.dispatch(datagram);
    REQUIRE(response);
    REQUIRE(static_cast<unsigned char>((*response)[3]) == 0x81);
    REQUIRE(response->size() == 8 + 12);
    REQUIRE(read_be32(*response, 8) == 3000);
    REQUIRE(read_be32(*response, 12) == 0);
    REQUIRE(read_be32(*response, 16) == 1);
}

TEST_CASE("GVCP WriteMem updates a feature register and reads back the same value", "[GvcpDispatcher]") {
    camera::core::CameraConfig config;
    config.id = "write-memory";
    config.ip = {198, 18, 30, 2};
    config.subnetMask = {255, 255, 255, 0};
    config.imageSource = "builtin-gradient-grid";
    camera::core::RegisterMap registers(config);
    camera::engine::SessionController session(registers);
    camera::engine::GvcpDispatcher dispatcher(registers, session, {});
    std::string error;
    REQUIRE(session.acquire("198.18.30.1", 2, error));

    std::vector<std::byte> command{std::byte{0x42}, std::byte{0x01}};
    append_be16(command, 0x0086);
    append_be16(command, 8);
    append_be16(command, 9);
    append_be32(command, camera::core::addresses::kTriggerMode);
    append_be32(command, 1);
    camera::infra::win32::Datagram datagram;
    datagram.bytes.assign(reinterpret_cast<const char*>(command.data()),
                          reinterpret_cast<const char*>(command.data() + command.size()));
    datagram.sourceIp = "198.18.30.1";
    datagram.sourcePort = 3956;

    const auto writeResponse = dispatcher.dispatch(datagram);
    REQUIRE(writeResponse);
    REQUIRE(static_cast<unsigned char>((*writeResponse)[3]) == 0x87);

    REQUIRE(registers.read_u32(camera::core::addresses::kTriggerMode).value_or(0) == 1);
    const auto readResponse = dispatcher.dispatch(read_memory(camera::core::addresses::kTriggerMode, 4));
    REQUIRE(readResponse);
    REQUIRE(static_cast<unsigned char>((*readResponse)[3]) == 0x85);
    REQUIRE(read_be32(*readResponse, 12) == 1);
}

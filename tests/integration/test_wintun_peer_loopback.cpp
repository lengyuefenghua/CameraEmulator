#include "infra/win32/wintun_peer.hpp"
#include "wintun_test_support.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

TEST_CASE("Wintun peer creates distinct host and camera endpoints then cleans up", "[WintunPeer]") {
#ifdef _WIN32
    if (!camera::test::is_elevated()) SKIP("Wintun adapter lifecycle requires an elevated Windows test process");
    if (!camera::test::wintun_is_loadable()) SKIP("Wintun integration test requires a loadable wintun.dll beside the test executable");

    camera::core::CameraConfig config;
    config.id = "peer-test";
    config.ip = {198, 18, 0, 2};
    config.subnetMask = {255, 255, 255, 0};
    camera::infra::win32::WintunPeer peer;
    std::string error;

    REQUIRE(peer.start(config, camera::test::executable_directory(), error));
    REQUIRE(peer.is_running());
    REQUIRE(peer.info().hostAddress.host_value() != peer.info().cameraAddress.host_value());
    REQUIRE(peer.info().cameraAddress.host_value() == config.ip.host_value());
    peer.stop();
    REQUIRE_FALSE(peer.is_running());
#else
    SKIP("Wintun is Windows-only");
#endif
}

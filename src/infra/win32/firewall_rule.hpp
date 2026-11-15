#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace camera::infra::win32 {

// 相机通过 Wintun 主动向主机发送 GVSP（源端口 3957），没有出站流可供防火墙回包放行。
// 收包方是客户端进程（MVS/INOMV），不属于本程序，因此规则按“相机端来源地址”放行 UDP 入站。
[[nodiscard]] bool ensure_inbound_udp_rule(std::wstring_view ruleName, std::string_view remoteAddress,
                                           std::string& error);
[[nodiscard]] bool remove_inbound_rule(std::wstring_view ruleName) noexcept;

} // namespace camera::infra::win32

#include "infra/win32/firewall_rule.hpp"

#ifdef _WIN32

#include <netfw.h>
#include <windows.h>

#include <string>

namespace camera::infra::win32 {
namespace {

class ComScope final {
public:
    explicit ComScope(HRESULT result) : initialized_(result == S_OK) {}
    ~ComScope() {
        if (initialized_) CoUninitialize();
    }
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;

private:
    bool initialized_;
};

const char* hresult_text(HRESULT result) {
    switch (result) {
    case E_ACCESSDENIED: return "access denied (需要管理员权限)";
    default: return "COM call failed";
    }
}

std::wstring widen(std::string_view text) {
    if (text.empty()) return {};
    const auto length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length);
    return result;
}

} // namespace

bool ensure_inbound_udp_rule(std::wstring_view ruleName, std::string_view remoteAddress, std::string& error) {
    const ComScope com(CoInitializeEx(nullptr, COINIT_MULTITHREADED));

    INetFwPolicy2* policy = nullptr;
    auto result = CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwPolicy2),
                                   reinterpret_cast<void**>(&policy));
    if (FAILED(result) || !policy) {
        error = std::string("创建防火墙策略失败：") + hresult_text(result);
        return false;
    }

    INetFwRules* rules = nullptr;
    result = policy->get_Rules(&rules);
    if (FAILED(result) || !rules) {
        policy->Release();
        error = std::string("读取防火墙规则失败：") + hresult_text(result);
        return false;
    }

    // 同名规则先删除再添加，保证相机端地址变化时规则被更新。
    const std::wstring name(ruleName);
    BSTR existing = SysAllocString(name.c_str());
    rules->Remove(existing);
    SysFreeString(existing);

    INetFwRule* rule = nullptr;
    result = CoCreateInstance(__uuidof(NetFwRule), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwRule),
                              reinterpret_cast<void**>(&rule));
    if (FAILED(result) || !rule) {
        rules->Release();
        policy->Release();
        error = std::string("创建防火墙规则对象失败：") + hresult_text(result);
        return false;
    }

    const auto ruleNameText = SysAllocString(name.c_str());
    const auto remoteText = SysAllocString(widen(remoteAddress).c_str());
    const auto description = SysAllocString(L"CameraEmulator 虚拟相机 GVSP 入站放行");
    rule->put_Name(ruleNameText);
    rule->put_Description(description);
    rule->put_Protocol(NET_FW_IP_PROTOCOL_UDP);
    rule->put_Direction(NET_FW_RULE_DIR_IN);
    rule->put_Action(NET_FW_ACTION_ALLOW);
    rule->put_Profiles(NET_FW_PROFILE2_ALL);
    // 按来源地址放行，收包方可以是任一客户端进程（MVS/INOMV）。
    rule->put_RemoteAddresses(remoteText);
    rule->put_Enabled(VARIANT_TRUE);
    result = rules->Add(rule);

    SysFreeString(ruleNameText);
    SysFreeString(remoteText);
    SysFreeString(description);
    rule->Release();
    rules->Release();
    policy->Release();

    if (FAILED(result)) {
        error = std::string("添加入站放行规则失败：") + hresult_text(result);
        return false;
    }
    return true;
}

bool remove_inbound_rule(std::wstring_view ruleName) noexcept {
    const ComScope com(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    INetFwPolicy2* policy = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwPolicy2),
                                reinterpret_cast<void**>(&policy))) ||
        !policy) {
        return false;
    }
    bool removed = false;
    INetFwRules* rules = nullptr;
    if (SUCCEEDED(policy->get_Rules(&rules)) && rules) {
        const std::wstring name(ruleName);
        BSTR existing = SysAllocString(name.c_str());
        removed = SUCCEEDED(rules->Remove(existing));
        SysFreeString(existing);
        rules->Release();
    }
    policy->Release();
    return removed;
}

} // namespace camera::infra::win32

#endif

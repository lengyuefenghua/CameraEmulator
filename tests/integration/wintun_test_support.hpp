#pragma once

#ifdef _WIN32

#include <windows.h>

#include <filesystem>

namespace camera::test {

inline bool is_elevated() {
    HANDLE token{};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD size{};
    const auto result = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size) != FALSE;
    CloseHandle(token);
    return result && elevation.TokenIsElevated != 0;
}

inline std::filesystem::path executable_directory() {
    std::wstring path(MAX_PATH, L'\0');
    const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    path.resize(length);
    return std::filesystem::path(path).parent_path();
}

inline bool wintun_is_loadable() {
    const auto path = executable_directory() / "wintun.dll";
    const auto module = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR);
    if (!module) return false;
    FreeLibrary(module);
    return true;
}

} // namespace camera::test

#endif

#include <windows.h>

#include <string>

#include "autostart.h"

namespace cvn {
namespace {

constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kValueName = L"ClashVergeNative";

std::string WinErr(DWORD err) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                 FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, err, 0, (LPWSTR)&buf, 0, nullptr);
    std::wstring msg;
    if (n && buf) {
        msg.assign(buf, n);
        while (!msg.empty() && (msg.back() == L'\r' || msg.back() == L'\n' || msg.back() == L' ')) msg.pop_back();
    }
    if (buf) LocalFree(buf);
    if (msg.empty()) msg = L"error " + std::to_wstring(err);
    int m = WideCharToMultiByte(CP_UTF8, 0, msg.data(), (int)msg.size(), nullptr, 0, nullptr, nullptr);
    std::string out((size_t)m, '\0');
    WideCharToMultiByte(CP_UTF8, 0, msg.data(), (int)msg.size(), out.data(), m, nullptr, nullptr);
    return out + " (" + std::to_string(err) + ")";
}

}  // namespace

std::wstring AutoStart::BuildCommand(const std::wstring& exe_path) {
    return L"\"" + exe_path + L"\" --silent";
}

ApiResult AutoStart::SetEnabled(bool enabled, const std::wstring& exe_path) {
    HKEY h = nullptr;
    LONG rc = RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr);
    if (rc != ERROR_SUCCESS) return ApiResult::Fail("open Run key failed: " + WinErr((DWORD)rc));
    ApiResult res;
    if (enabled) {
        if (exe_path.empty()) {
            res = ApiResult::Fail("empty exe path");
        } else {
            std::wstring cmd = BuildCommand(exe_path);
            DWORD bytes = (DWORD)((cmd.size() + 1) * sizeof(wchar_t));
            rc = RegSetValueExW(h, kValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()), bytes);
            res = (rc == ERROR_SUCCESS) ? ApiResult::Ok() : ApiResult::Fail("set Run value failed: " + WinErr((DWORD)rc));
        }
    } else {
        rc = RegDeleteValueW(h, kValueName);
        res = (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND)
                  ? ApiResult::Ok()
                  : ApiResult::Fail("delete Run value failed: " + WinErr((DWORD)rc));
    }
    RegCloseKey(h);
    return res;
}

bool AutoStart::IsEnabled() {
    HKEY h = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &h) != ERROR_SUCCESS) return false;
    DWORD type = 0, size = 0;
    LONG rc = RegQueryValueExW(h, kValueName, nullptr, &type, nullptr, &size);
    RegCloseKey(h);
    if (rc != ERROR_SUCCESS) return false;
    if (type != REG_SZ && type != REG_EXPAND_SZ) return false;
    return size > sizeof(wchar_t);
}

}  // namespace cvn

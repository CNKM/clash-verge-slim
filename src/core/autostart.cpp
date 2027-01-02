#include <windows.h>

#include <string>

#include "autostart.h"
#include "core/yaml_util.h"

namespace cvs {
namespace {

constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kValueName = L"ClashVergeSlim";

}  // namespace

std::wstring AutoStart::BuildCommand(const std::wstring& exe_path) {
    return L"\"" + exe_path + L"\" --silent";
}

ApiResult AutoStart::SetEnabled(bool enabled, const std::wstring& exe_path) {
    HKEY h = nullptr;
    LONG rc = RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr);
    if (rc != ERROR_SUCCESS) return ApiResult::Fail("open Run key failed: " + winErr((DWORD)rc));
    ApiResult res;
    if (enabled) {
        if (exe_path.empty()) {
            res = ApiResult::Fail("empty exe path");
        } else {
            std::wstring cmd = BuildCommand(exe_path);
            DWORD bytes = (DWORD)((cmd.size() + 1) * sizeof(wchar_t));
            rc = RegSetValueExW(h, kValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()), bytes);
            res = (rc == ERROR_SUCCESS) ? ApiResult::Ok() : ApiResult::Fail("set Run value failed: " + winErr((DWORD)rc));
        }
    } else {
        rc = RegDeleteValueW(h, kValueName);
        res = (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND)
                  ? ApiResult::Ok()
                  : ApiResult::Fail("delete Run value failed: " + winErr((DWORD)rc));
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

}  // namespace cvs

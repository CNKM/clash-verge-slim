#include <windows.h>
#include <wininet.h>

#include <string>

#include "sysproxy.h"

namespace cvs {
namespace {

constexpr const wchar_t* kInetSettingsKey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings";

std::string W2U8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring U82W(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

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
    return W2U8(msg) + " (" + std::to_string(err) + ")";
}

std::wstring QueryString(HKEY h, const wchar_t* name) {
    DWORD type = 0, size = 0;
    if (RegQueryValueExW(h, name, nullptr, &type, nullptr, &size) != ERROR_SUCCESS) return {};
    if ((type != REG_SZ && type != REG_EXPAND_SZ) || size < sizeof(wchar_t)) return {};
    std::wstring val(size / sizeof(wchar_t), L'\0');
    if (RegQueryValueExW(h, name, nullptr, &type, reinterpret_cast<LPBYTE>(val.data()), &size) != ERROR_SUCCESS)
        return {};
    while (!val.empty() && val.back() == L'\0') val.pop_back();
    return val;
}

bool SetRegString(HKEY h, const wchar_t* name, const std::wstring& v) {
    DWORD bytes = (DWORD)((v.size() + 1) * sizeof(wchar_t));
    return RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(v.c_str()), bytes) == ERROR_SUCCESS;
}

bool SetRegDword(HKEY h, const wchar_t* name, DWORD v) {
    return RegSetValueExW(h, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v)) == ERROR_SUCCESS;
}

void NotifyWinInet() {
    InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0);
    InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0);
#ifdef INTERNET_OPTION_PROXY_SETTINGS_CHANGED
    InternetSetOptionW(nullptr, INTERNET_OPTION_PROXY_SETTINGS_CHANGED, nullptr, 0);
#endif
    // 广播 Internet Settings 变更：让已打开的浏览器/程序重读系统代理，不必重启浏览器
    DWORD_PTR res = 0;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                        reinterpret_cast<LPARAM>(L"Internet Settings"), SMTO_ABORTIFHUNG, 1000, &res);
}

bool ReadAllText(const std::wstring& path, std::string* out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    char buf[8192];
    DWORD n = 0;
    bool ok = false;
    if (ReadFile(f, buf, sizeof(buf), &n, nullptr)) {
        out->assign(buf, n);
        ok = true;
    }
    CloseHandle(f);
    return ok;
}

bool WriteAllText(const std::wstring& path, const std::string& text) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, text.data(), (DWORD)text.size(), &written, nullptr);
    CloseHandle(f);
    return ok && written == (DWORD)text.size();
}

}  // namespace

std::wstring SysProxy::DefaultBypass() {
    return L"<local>;localhost;127.*;10.*;172.16.*;192.168.*;169.254.*";
}

bool SysProxy::ReadState(SysProxyState* out) {
    HKEY h = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kInetSettingsKey, 0, KEY_READ, &h) != ERROR_SUCCESS) return false;
    DWORD enable = 0, size = sizeof(enable), type = 0;
    if (RegQueryValueExW(h, L"ProxyEnable", nullptr, &type, reinterpret_cast<LPBYTE>(&enable), &size) ==
            ERROR_SUCCESS &&
        type == REG_DWORD) {
        out->enable = enable != 0;
    }
    out->server = QueryString(h, L"ProxyServer");
    out->override_ = QueryString(h, L"ProxyOverride");
    RegCloseKey(h);
    return true;
}

bool SysProxy::IsEnabled() {
    SysProxyState st;
    return ReadState(&st) && st.enable;
}

std::string SysProxy::SerializeState(const SysProxyState& state) {
    std::string out;
    out += "ProxyEnable=";
    out += state.enable ? "1" : "0";
    out += "\n";
    out += "ProxyServer=";
    out += W2U8(state.server);
    out += "\n";
    out += "ProxyOverride=";
    out += W2U8(state.override_);
    out += "\n";
    return out;
}

bool SysProxy::ParseState(const std::string& text, SysProxyState* out) {
    SysProxyState st;
    bool saw_enable = false, saw_server = false, saw_override = false;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        auto eq = line.find('=');
        if (eq != std::string::npos) {
            std::string k = line.substr(0, eq);
            std::string v = line.substr(eq + 1);
            if (k == "ProxyEnable") {
                st.enable = (v == "1");
                saw_enable = true;
            } else if (k == "ProxyServer") {
                st.server = U82W(v);
                saw_server = true;
            } else if (k == "ProxyOverride") {
                st.override_ = U82W(v);
                saw_override = true;
            }
        }
        if (end == text.size()) break;
        pos = end + 1;
    }
    if (!saw_enable || !saw_server || !saw_override) return false;
    *out = std::move(st);
    return true;
}

ApiResult SysProxy::Enable(const std::wstring& host, int port, const std::wstring& bypass) {
    if (host.empty() || port <= 0 || port > 65535) return ApiResult::Fail("invalid proxy host/port");
    std::wstring server = host + L":" + std::to_wstring(port);
    std::wstring ov = bypass.empty() ? DefaultBypass() : bypass;
    HKEY h = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kInetSettingsKey, 0, KEY_SET_VALUE, &h) != ERROR_SUCCESS)
        return ApiResult::Fail("open Internet Settings key failed");
    bool ok = SetRegDword(h, L"ProxyEnable", 1) && SetRegString(h, L"ProxyServer", server) &&
              SetRegString(h, L"ProxyOverride", ov);
    RegCloseKey(h);
    if (!ok) return ApiResult::Fail("write proxy registry values failed");
    NotifyWinInet();
    return ApiResult::Ok();
}

ApiResult SysProxy::Disable() {
    HKEY h = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kInetSettingsKey, 0, KEY_SET_VALUE, &h) != ERROR_SUCCESS)
        return ApiResult::Fail("open Internet Settings key failed");
    bool ok = SetRegDword(h, L"ProxyEnable", 0);
    RegCloseKey(h);
    if (!ok) return ApiResult::Fail("write ProxyEnable failed");
    NotifyWinInet();
    return ApiResult::Ok();
}

ApiResult SysProxy::BackupTo(const std::wstring& path) {
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return ApiResult::Ok();  // keep original
    SysProxyState st;
    if (!ReadState(&st)) return ApiResult::Fail("read current proxy state failed");
    if (!WriteAllText(path, SerializeState(st))) return ApiResult::Fail("write backup file failed");
    return ApiResult::Ok();
}

ApiResult SysProxy::RestoreIfDirty(const std::wstring& path) {
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return ApiResult::Ok();  // clean
    std::string text;
    if (!ReadAllText(path, &text)) return ApiResult::Fail("read backup file failed");
    SysProxyState st;
    if (!ParseState(text, &st)) return ApiResult::Fail("parse backup file failed");
    HKEY h = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kInetSettingsKey, 0, KEY_SET_VALUE, &h) != ERROR_SUCCESS)
        return ApiResult::Fail("open Internet Settings key failed");
    bool ok = SetRegDword(h, L"ProxyEnable", st.enable ? 1u : 0u);
    if (st.server.empty())
        RegDeleteValueW(h, L"ProxyServer");
    else
        ok = ok && SetRegString(h, L"ProxyServer", st.server);
    if (st.override_.empty())
        RegDeleteValueW(h, L"ProxyOverride");
    else
        ok = ok && SetRegString(h, L"ProxyOverride", st.override_);
    RegCloseKey(h);
    if (!ok) return ApiResult::Fail("restore proxy registry values failed");
    NotifyWinInet();
    DeleteFileW(path.c_str());
    return ApiResult::Ok();
}

}  // namespace cvs

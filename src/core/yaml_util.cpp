// Clash Verge Slim — YAML/文件/路径基础工具（C01 模块）
#include "core/yaml_util.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cwctype>
#include <vector>

namespace cvs {

std::string toUtf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::wstring toLowerAscii(std::wstring s) {
    for (auto& c : s) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return s;
}

std::string trimBom(const std::string& s) {
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB &&
        static_cast<unsigned char>(s[2]) == 0xBF) {
        return s.substr(3);
    }
    return s;
}

std::wstring joinPath(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    wchar_t last = a.back();
    if (last == L'\\' || last == L'/') return a + b;
    return a + L"\\" + b;
}

bool ensureDir(const std::wstring& dir) {
    if (dir.empty()) return false;
    std::wstring cur;
    for (size_t i = 0; i < dir.size(); ++i) {
        wchar_t c = dir[i];
        cur.push_back(c);
        bool sep = (c == L'\\' || c == L'/');
        bool driveEnd = (cur.size() == 3 && cur[1] == L':' && sep);
        if ((sep || i + 1 == dir.size()) && !driveEnd) {
            if (!CreateDirectoryW(cur.c_str(), nullptr)) {
                DWORD e = GetLastError();
                if (e != ERROR_ALREADY_EXISTS) return false;
            }
        }
    }
    return true;
}

bool fileExists(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring appDataDir() {
    wchar_t buf[4096];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, 4096);
    if (n > 0 && n < 4096) return std::wstring(buf, n);
    return L".";
}

std::wstring dataDir() {
    wchar_t buf[4096];
    DWORD n = GetEnvironmentVariableW(L"CVS_APP_DIR", buf, 4096);
    std::wstring d;
    if (n > 0 && n < 4096) {
        d.assign(buf, n);
    } else {
        d = joinPath(appDataDir(), L"ClashVergeSlim");
    }
    ensureDir(d);
    ensureDir(joinPath(d, L"profiles"));
    ensureDir(joinPath(d, L"logs"));
    return d;
}

static void setErr(std::wstring* err, const std::wstring& msg) {
    if (err) *err = msg;
}

bool readFileUtf8(const std::wstring& path, std::string& out, std::wstring* err) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        setErr(err, L"open failed (" + std::to_wstring(GetLastError()) + L"): " + path);
        return false;
    }
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz)) {
        DWORD e = GetLastError();
        CloseHandle(h);
        setErr(err, L"size failed (" + std::to_wstring(e) + L"): " + path);
        return false;
    }
    if (sz.QuadPart < 0 || sz.QuadPart > (1LL << 30)) {
        CloseHandle(h);
        setErr(err, L"file too large: " + path);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    size_t got = 0;
    while (got < out.size()) {
        DWORD read = 0;
        DWORD want = static_cast<DWORD>(out.size() - got);
        if (!ReadFile(h, out.data() + got, want, &read, nullptr)) {
            DWORD e = GetLastError();
            CloseHandle(h);
            setErr(err, L"read failed (" + std::to_wstring(e) + L"): " + path);
            return false;
        }
        if (read == 0) break;
        got += read;
    }
    out.resize(got);
    CloseHandle(h);
    return true;
}

bool writeFileAtomic(const std::wstring& path, const std::string& data, std::wstring* err) {
    size_t slash = path.find_last_of(L"\\/");
    if (slash != std::wstring::npos) ensureDir(path.substr(0, slash));
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        setErr(err, L"create failed (" + std::to_wstring(GetLastError()) + L"): " + tmp);
        return false;
    }
    size_t written = 0;
    bool ok = true;
    while (written < data.size()) {
        DWORD w = 0;
        DWORD want = static_cast<DWORD>(data.size() - written);
        if (!WriteFile(h, data.data() + written, want, &w, nullptr) || w == 0) {
            ok = false;
            break;
        }
        written += w;
    }
    if (ok) FlushFileBuffers(h);
    DWORD werr = ok ? 0 : GetLastError();
    CloseHandle(h);
    if (!ok) {
        DeleteFileW(tmp.c_str());
        setErr(err, L"write failed (" + std::to_wstring(werr) + L"): " + tmp);
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DWORD e = GetLastError();
        DeleteFileW(tmp.c_str());
        setErr(err, L"replace failed (" + std::to_wstring(e) + L"): " + path);
        return false;
    }
    return true;
}

bool loadYamlFile(const std::wstring& path, YAML::Node& out, std::wstring* err) {
    std::string text;
    if (!readFileUtf8(path, text, err)) return false;
    try {
        out = YAML::Load(trimBom(text));
    } catch (const std::exception& e) {
        setErr(err, L"YAML parse error: " + toWide(e.what()));
        return false;
    }
    return true;
}

bool saveYamlFile(const std::wstring& path, const YAML::Node& node, std::wstring* err) {
    std::string text;
    try {
        text = YAML::Dump(node);
        if (!text.empty() && text.back() != '\n') text.push_back('\n');
    } catch (const std::exception& e) {
        setErr(err, L"YAML dump error: " + toWide(e.what()));
        return false;
    }
    return writeFileAtomic(path, text, err);
}

}  // namespace cvs

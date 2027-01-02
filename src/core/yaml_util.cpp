// Clash Verge Slim — YAML/文件/路径基础工具（C01 模块）
#include "core/yaml_util.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cwctype>
#include <string>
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

static std::wstring winErrMessage(unsigned long err) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, err, 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    std::wstring msg;
    if (n && buf) {
        msg.assign(buf, n);
        while (!msg.empty() && (msg.back() == L'\r' || msg.back() == L'\n' || msg.back() == L' ')) msg.pop_back();
    }
    if (buf) LocalFree(buf);
    return msg.empty() ? L"error " + std::to_wstring(err) : msg;
}

std::string winErr(unsigned long err) {
    return toUtf8(winErrMessage(err)) + " (" + std::to_string(err) + ")";
}

std::wstring winErrW(unsigned long err) {
    return winErrMessage(err) + L"（" + std::to_wstring(err) + L"）";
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
    // 只做同卷原子替换，不等待 FlushFileBuffers / WRITE_THROUGH 落盘：配置文件由本进程立即读回，
    // 强刷磁盘在部分机器上单次就要数百毫秒（启动生成 runtime.yaml 的最大瓶颈）。CloseHandle 后系统仍会正常回写。
    DWORD werr = ok ? 0 : GetLastError();
    CloseHandle(h);
    if (!ok) {
        DeleteFileW(tmp.c_str());
        setErr(err, L"write failed (" + std::to_wstring(werr) + L"): " + path);
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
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

namespace {

// 运行时配置、设置与订阅元数据都是普通 map/sequence/scalar。yaml-cpp 的通用 Emitter
// 在 140KB 级配置上需数百毫秒；这里直接按块风格输出同一棵 Node 树，普通字符串统一双引号转义，
// 仅保留布尔/数值/null 等类型字面量不加引号。输出仍由 yaml-cpp 解析验证，语义与通用 Dump 等价。
bool isTypedScalar(const std::string& s) {
    if (s.empty()) return false;
    if (s == "true" || s == "false" || s == "True" || s == "False" || s == "TRUE" || s == "FALSE") return true;
    if (s == "null" || s == "Null" || s == "NULL" || s == "~") return true;
    if (s == ".inf" || s == ".Inf" || s == ".INF" || s == "+.inf" || s == "+.Inf" || s == "+.INF" || s == "-.inf" ||
        s == "-.Inf" || s == "-.INF" || s == ".nan" || s == ".NaN" || s == ".NAN") return true;
    size_t i = (s[0] == '+' || s[0] == '-') ? 1 : 0;
    if (i == s.size()) return false;
    if (s.size() - i > 2 && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
        for (size_t j = i + 2; j < s.size(); ++j) {
            const char c = s[j];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
        }
        return true;
    }
    bool digits = true;
    for (size_t j = i; j < s.size(); ++j) {
        if (s[j] < '0' || s[j] > '9') { digits = false; break; }
    }
    if (digits) return true;
    if (s[i] == '.' || s[i] == '+' || s[i] == '-') return false;
    char* end = nullptr;
    errno = 0;
    std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size();
}

void appendQuoted(std::string& out, const std::string& s) {
    static const char* kHex = "0123456789ABCDEF";
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20 || c == 0x7F) {
                    out += "\\x";
                    out.push_back(kHex[c >> 4]);
                    out.push_back(kHex[c & 0x0F]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
}

void appendScalar(const YAML::Node& n, std::string& out) {
    if (!n || n.IsNull() || n.Type() == YAML::NodeType::Undefined) {
        out += "null";
        return;
    }
    const std::string v = n.Scalar();
    // 源文件里带引号/字面量样式的标量标签为 "!"，必须继续保持字符串语义。
    if (n.Tag() == "!" || !isTypedScalar(v)) {
        appendQuoted(out, v);
    } else {
        out += v;
    }
}

void appendBlock(const YAML::Node& node, std::string& out, size_t indent);

void appendAfterKey(const YAML::Node& v, std::string& out, size_t indent) {
    if (!v || v.IsNull() || v.Type() == YAML::NodeType::Undefined) {
        out += " null\n";
    } else if (v.IsScalar()) {
        out.push_back(' ');
        appendScalar(v, out);
        out.push_back('\n');
    } else if (v.size() == 0) {
        out += v.IsMap() ? " {}\n" : " []\n";
    } else {
        out.push_back('\n');
        appendBlock(v, out, indent + 2);
    }
}

void appendBlock(const YAML::Node& node, std::string& out, size_t indent) {
    if (!node || node.IsNull() || node.Type() == YAML::NodeType::Undefined) {
        out.append(indent, ' ');
        out += "null\n";
    } else if (node.IsScalar()) {
        out.append(indent, ' ');
        appendScalar(node, out);
        out.push_back('\n');
    } else if (node.IsMap()) {
        if (node.size() == 0) {
            out.append(indent, ' ');
            out += "{}\n";
            return;
        }
        for (const auto& kv : node) {
            out.append(indent, ' ');
            appendScalar(kv.first, out);
            out.push_back(':');
            appendAfterKey(kv.second, out, indent);
        }
    } else {
        if (node.size() == 0) {
            out.append(indent, ' ');
            out += "[]\n";
            return;
        }
        for (const auto& item : node) {
            out.append(indent, ' ');
            if (!item || item.IsNull() || item.IsScalar()) {
                out += "- ";
                appendScalar(item, out);
                out.push_back('\n');
            } else if (item.size() == 0) {
                out += item.IsMap() ? "- {}\n" : "- []\n";
            } else if (item.IsMap()) {
                out += "- ";
                bool first = true;
                for (const auto& kv : item) {
                    if (!first) out.append(indent + 2, ' ');
                    first = false;
                    appendScalar(kv.first, out);
                    out.push_back(':');
                    appendAfterKey(kv.second, out, indent + 2);
                }
            } else {
                out += "-\n";
                appendBlock(item, out, indent + 2);
            }
        }
    }
}

std::string dumpYamlFast(const YAML::Node& root) {
    std::string out;
    out.reserve(8192);
    appendBlock(root, out, 0);
    return out;
}

}  // namespace

bool saveYamlFile(const std::wstring& path, const YAML::Node& node, std::wstring* err) {
    std::string text;
    try {
        text = dumpYamlFast(node);
    } catch (const std::exception& e) {
        setErr(err, L"YAML dump error: " + toWide(e.what()));
        return false;
    }
    return writeFileAtomic(path, text, err);
}

}  // namespace cvs

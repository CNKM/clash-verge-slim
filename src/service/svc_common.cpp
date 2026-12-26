#include "svc_common.h"
#include <aclapi.h>
#include <bcrypt.h>
#include <sddl.h>
#include <cstdio>
#include <cwctype>
#include <vector>

namespace cvssvc {

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

std::wstring GetModulePath() {
    std::vector<wchar_t> buf(1024);
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
        if (n == 0) return {};
        if (n < buf.size() - 1) return std::wstring(buf.data(), n);
        buf.resize(buf.size() * 2);
    }
}

std::wstring GetCurrentUserSidString() {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return {};
    DWORD need = 0;
    GetTokenInformation(tok, TokenUser, nullptr, 0, &need);
    std::wstring result;
    if (need > 0) {
        std::vector<BYTE> buf(need);
        if (GetTokenInformation(tok, TokenUser, buf.data(), need, &need)) {
            TOKEN_USER* tu = reinterpret_cast<TOKEN_USER*>(buf.data());
            LPWSTR sidStr = nullptr;
            if (ConvertSidToStringSidW(tu->User.Sid, &sidStr) && sidStr) {
                result = sidStr;
                LocalFree(sidStr);
            }
        }
    }
    CloseHandle(tok);
    return result;
}

std::wstring ReadAllowedUserSidFromRegistry() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kRegistryKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return {};
    wchar_t buf[256] = {};
    DWORD type = 0, size = sizeof(buf);
    std::wstring sid;
    if (RegQueryValueExW(key, kRegistryAllowedSid, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS && type == REG_SZ) {
        sid = buf;
    }
    RegCloseKey(key);
    return sid;
}

bool WriteAllowedUserSidToRegistry(const std::wstring& sid, std::wstring& err) {
    HKEY key = nullptr;
    LONG rc = RegCreateKeyExW(HKEY_LOCAL_MACHINE, kRegistryKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (rc != ERROR_SUCCESS) {
        err = L"RegCreateKeyEx failed: " + std::to_wstring(rc);
        return false;
    }
    rc = RegSetValueExW(key, kRegistryAllowedSid, 0, REG_SZ, reinterpret_cast<const BYTE*>(sid.c_str()), (DWORD)((sid.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) {
        err = L"RegSetValueEx failed: " + std::to_wstring(rc);
        return false;
    }
    return true;
}

void DeleteAllowedUserSidFromRegistry() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kRegistryKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    RegDeleteValueW(key, kRegistryAllowedSid);
    RegCloseKey(key);
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, kRegistryKey);
}

std::wstring NowStamp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[64];
    swprintf(buf, 64, L"%04u-%02u-%02u %02u:%02u:%02u.%03u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return buf;
}

bool EnsureDirW(const std::wstring& dir) {
    if (dir.empty()) return false;
    DWORD attr = GetFileAttributesW(dir.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES) return (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    std::wstring cur;
    for (size_t i = 0; i < dir.size(); ++i) {
        wchar_t c = dir[i];
        cur.push_back(c);
        if ((c == L'\\' || c == L'/') && cur.size() > 1) {
            if (cur.size() == 3 && cur[1] == L':') continue;  // "C:\"
            CreateDirectoryW(cur.c_str(), nullptr);
        }
    }
    if (!cur.empty() && cur.back() != L'\\' && cur.back() != L'/') CreateDirectoryW(cur.c_str(), nullptr);
    attr = GetFileAttributesW(dir.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

void AppendLogLine(const std::wstring& logPath, const std::string& line) {
    if (logPath.empty()) return;
    size_t pos = logPath.find_last_of(L"\\/");
    if (pos != std::wstring::npos) EnsureDirW(logPath.substr(0, pos));
    HANDLE h = CreateFileW(logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    std::string s = "[" + WideToUtf8(NowStamp()) + "] " + line + "\r\n";
    DWORD wr = 0;
    WriteFile(h, s.data(), (DWORD)s.size(), &wr, nullptr);
    CloseHandle(h);
}

bool IsAbsolutePath(const std::wstring& p) {
    if (p.size() >= 3 && iswalpha(p[0]) && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) return true;
    if (p.size() >= 2 && p[0] == L'\\' && p[1] == L'\\') return true;
    return false;
}

std::wstring FileNameOf(const std::wstring& p) {
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? p : p.substr(pos + 1);
}

bool FileExistsW(const std::wstring& p) {
    DWORD attr = GetFileAttributesW(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirExistsW(const std::wstring& p) {
    DWORD attr = GetFileAttributesW(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// ---------------- 注册表字符串值（HKLM\SOFTWARE\ClashVergeSlim） ----------------

std::wstring ReadRegistryString(const wchar_t* name) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kRegistryKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return {};
    wchar_t buf[512] = {};
    DWORD type = 0, size = sizeof(buf);
    std::wstring out;
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS && type == REG_SZ) {
        out = buf;
    }
    RegCloseKey(key);
    return out;
}

bool WriteRegistryString(const wchar_t* name, const std::wstring& value, std::wstring& err) {
    HKEY key = nullptr;
    LONG rc = RegCreateKeyExW(HKEY_LOCAL_MACHINE, kRegistryKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (rc != ERROR_SUCCESS) {
        err = L"RegCreateKeyEx failed: " + std::to_wstring(rc);
        return false;
    }
    rc = RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                        (DWORD)((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) {
        err = L"RegSetValueEx failed: " + std::to_wstring(rc);
        return false;
    }
    return true;
}

void DeleteRegistryValue(const wchar_t* name) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kRegistryKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    RegDeleteValueW(key, name);
    RegCloseKey(key);
}

// ---------------- 受保护目录 ----------------

std::wstring ProtectedCoreDir() {
    wchar_t buf[1024] = {};
    DWORD n = GetEnvironmentVariableW(L"ProgramData", buf, 1024);
    std::wstring base = (n > 0 && n < 1024) ? std::wstring(buf, n) : std::wstring(L"C:\\ProgramData");
    while (!base.empty() && (base.back() == L'\\' || base.back() == L'/')) base.pop_back();
    return base + L"\\ClashVergeSlim\\core";
}

namespace {

bool IsReparsePath(const std::wstring& p) {
    DWORD attr = GetFileAttributesW(p.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) return false;
    return (attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

bool SetProtectedAcl(const std::wstring& dir, std::wstring& err) {
    // 关继承（D:P）；SYSTEM / Administrators 完全控制；Users 只读执行（GRGX = GENERIC_READ | GENERIC_EXECUTE）
    const wchar_t* sddl = L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;GRGX;;;BU)";
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &sd, nullptr)) {
        err = L"build ACL failed: " + std::to_wstring(GetLastError());
        return false;
    }
    BOOL present = FALSE, defaulted = FALSE;
    PACL dacl = nullptr;
    GetSecurityDescriptorDacl(sd, &present, &dacl, &defaulted);
    PSID admins = nullptr;
    ConvertStringSidToSidW(L"S-1-5-32-544", &admins);
    // 改属主需要 SeRestorePrivilege（管理员默认有，但默认关闭）
    HANDLE tok = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) {
        LUID luid{};
        if (LookupPrivilegeValueW(nullptr, SE_RESTORE_NAME, &luid)) {
            TOKEN_PRIVILEGES tp{};
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Luid = luid;
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            AdjustTokenPrivileges(tok, FALSE, &tp, sizeof(tp), nullptr, nullptr);
        }
        CloseHandle(tok);
    }
    DWORD rc = SetNamedSecurityInfoW(const_cast<LPWSTR>(dir.c_str()), SE_FILE_OBJECT,
                                     DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION | OWNER_SECURITY_INFORMATION,
                                     admins, nullptr, dacl, nullptr);
    if (rc != ERROR_SUCCESS) {
        // 非提权环境（例如测试）改不了属主：只设 DACL
        rc = SetNamedSecurityInfoW(const_cast<LPWSTR>(dir.c_str()), SE_FILE_OBJECT,
                                   DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, dacl,
                                   nullptr);
    }
    if (admins) LocalFree(admins);
    LocalFree(sd);
    if (rc != ERROR_SUCCESS) {
        err = L"set ACL failed: " + std::to_wstring(rc);
        return false;
    }
    return true;
}

bool FinalPathEquals(const std::wstring& dir) {
    HANDLE h = CreateFileW(dir.c_str(), FILE_LIST_DIRECTORY | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::vector<wchar_t> buf(4096);
    DWORD n = GetFinalPathNameByHandleW(h, buf.data(), (DWORD)buf.size(), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    CloseHandle(h);
    if (n == 0 || n >= buf.size()) return false;
    std::wstring finalPath(buf.data(), n);
    const std::wstring expect = L"\\\\?\\" + dir;
    return _wcsicmp(finalPath.c_str(), expect.c_str()) == 0;
}

}  // namespace

bool EnsureProtectedCoreDir(const std::wstring& dir, std::wstring& err) {
    if (dir.empty()) {
        err = L"empty protected dir";
        return false;
    }
    std::wstring parent = dir;
    const size_t pos = parent.find_last_of(L"\\/");
    if (pos != std::wstring::npos) parent = parent.substr(0, pos);
    if (IsReparsePath(parent)) {
        err = L"protected parent is a reparse point: " + parent;
        return false;
    }
    if (!EnsureDirW(parent)) {
        err = L"create dir failed: " + parent;
        return false;
    }
    if (!SetProtectedAcl(parent, err)) return false;
    if (IsReparsePath(dir)) {
        // 预先被替换成联接点 / 符号链接：只删链接本身，再重建真实目录
        RemoveDirectoryW(dir.c_str());
    }
    if (!EnsureDirW(dir)) {
        err = L"create dir failed: " + dir;
        return false;
    }
    if (!SetProtectedAcl(dir, err)) return false;
    if (!FinalPathEquals(dir)) {
        err = L"protected dir resolves elsewhere (reparse point in path?): " + dir;
        return false;
    }
    return true;
}

bool RemoveDirTree(const std::wstring& dir) {
    if (dir.empty()) return false;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            const std::wstring child = dir + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                    RemoveDirectoryW(child.c_str());
                } else {
                    RemoveDirTree(child);
                }
            } else {
                SetFileAttributesW(child.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(child.c_str());
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (RemoveDirectoryW(dir.c_str())) return true;
    return GetLastError() == ERROR_FILE_NOT_FOUND;
}

// ---------------- SHA-256 ----------------

bool Sha256OfHandle(HANDLE h, std::wstring& hexOut, std::wstring& err) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) {
        err = L"bcrypt open failed";
        return false;
    }
    DWORD objLen = 0, hashLen = 0, cb = 0;
    BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objLen), sizeof(objLen), &cb, 0);
    BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen), sizeof(hashLen), &cb, 0);
    std::vector<UCHAR> obj(objLen), hash(hashLen);
    BCRYPT_HASH_HANDLE hh = nullptr;
    bool ok = BCryptCreateHash(alg, &hh, obj.data(), objLen, nullptr, 0, 0) == 0;
    if (!ok) err = L"bcrypt create failed";
    if (ok) {
        LARGE_INTEGER zero{};
        SetFilePointerEx(h, zero, nullptr, FILE_BEGIN);
        std::vector<BYTE> buf(1 << 20);
        for (;;) {
            DWORD rd = 0;
            if (!ReadFile(h, buf.data(), static_cast<DWORD>(buf.size()), &rd, nullptr)) {
                ok = false;
                err = L"read failed: " + std::to_wstring(GetLastError());
                break;
            }
            if (rd == 0) break;
            if (BCryptHashData(hh, buf.data(), rd, 0) != 0) {
                ok = false;
                err = L"bcrypt hash failed";
                break;
            }
        }
    }
    if (ok && BCryptFinishHash(hh, hash.data(), hashLen, 0) != 0) {
        ok = false;
        err = L"bcrypt finish failed";
    }
    if (hh) BCryptDestroyHash(hh);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok) return false;
    static const wchar_t kHex[] = L"0123456789abcdef";
    hexOut.clear();
    for (UCHAR b : hash) {
        hexOut.push_back(kHex[b >> 4]);
        hexOut.push_back(kHex[b & 0x0F]);
    }
    return true;
}

bool Sha256OfFile(const std::wstring& path, std::wstring& hexOut, std::wstring& err) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        err = L"open failed: " + std::to_wstring(GetLastError());
        return false;
    }
    const bool ok = Sha256OfHandle(h, hexOut, err);
    CloseHandle(h);
    return ok;
}

}  // namespace cvssvc

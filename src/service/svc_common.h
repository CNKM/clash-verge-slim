#pragma once
#include <windows.h>
#include <string>

namespace cvssvc {

inline constexpr wchar_t kPipeName[] = L"\\\\.\\pipe\\clash-verge-slim-svc";
inline constexpr wchar_t kServiceName[] = L"ClashVergeSlimSvc";
inline constexpr wchar_t kServiceDisplayName[] = L"Clash Verge Slim Service";
inline constexpr wchar_t kRegistryKey[] = L"SOFTWARE\\ClashVergeSlim";
inline constexpr wchar_t kRegistryAllowedSid[] = L"AllowedUserSid";
inline constexpr wchar_t kRegistryCoreSha256[] = L"CoreSha256";
inline constexpr wchar_t kVersion[] = L"0.1.4";
inline constexpr wchar_t kFallbackLogPath[] = L"C:\\ProgramData\\ClashVergeSlim\\logs\\service.log";

std::string WideToUtf8(const std::wstring& w);
std::wstring Utf8ToWide(const std::string& s);
std::wstring GetModulePath();
std::wstring GetCurrentUserSidString();
std::wstring ReadAllowedUserSidFromRegistry();
bool WriteAllowedUserSidToRegistry(const std::wstring& sid, std::wstring& err);
void DeleteAllowedUserSidFromRegistry();
std::wstring NowStamp();
void AppendLogLine(const std::wstring& logPath, const std::string& line);
bool IsAbsolutePath(const std::wstring& p);
std::wstring FileNameOf(const std::wstring& p);
bool FileExistsW(const std::wstring& p);
bool DirExistsW(const std::wstring& p);
bool EnsureDirW(const std::wstring& dir);

// 注册表值读写（HKLM\SOFTWARE\ClashVergeSlim，仅管理员可写）
std::wstring ReadRegistryString(const wchar_t* name);
bool WriteRegistryString(const wchar_t* name, const std::wstring& value, std::wstring& err);
void DeleteRegistryValue(const wchar_t* name);

// 受保护目录：%ProgramData%\ClashVergeSlim\core（SYSTEM / 管理员可写，用户只读）
std::wstring ProtectedCoreDir();
// 建立受保护目录并设 ACL（SYSTEM / Administrators 完全控制、Users 只读执行、关继承、属主 Administrators）；
// 目录或父目录被替换成联接点 / 符号链接时拒绝。
bool EnsureProtectedCoreDir(const std::wstring& dir, std::wstring& err);
bool RemoveDirTree(const std::wstring& dir);

// SHA-256（小写十六进制）。Sha256OfHandle 从当前位置读到末尾，不改句柄位置语义。
bool Sha256OfHandle(HANDLE h, std::wstring& hexOut, std::wstring& err);
bool Sha256OfFile(const std::wstring& path, std::wstring& hexOut, std::wstring& err);

}  // namespace cvssvc

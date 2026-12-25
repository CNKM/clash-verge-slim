#pragma once
#include <windows.h>
#include <string>

namespace cvnsvc {

inline constexpr wchar_t kPipeName[] = L"\\\\.\\pipe\\clash-verge-native-svc";
inline constexpr wchar_t kServiceName[] = L"ClashVergeNativeSvc";
inline constexpr wchar_t kServiceDisplayName[] = L"Clash Verge Native Service";
inline constexpr wchar_t kRegistryKey[] = L"SOFTWARE\\ClashVergeNative";
inline constexpr wchar_t kRegistryAllowedSid[] = L"AllowedUserSid";
inline constexpr wchar_t kVersion[] = L"0.1.0";
inline constexpr wchar_t kFallbackLogPath[] = L"C:\\ProgramData\\ClashVergeNative\\logs\\service.log";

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

}  // namespace cvnsvc

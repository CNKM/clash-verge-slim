// Clash Verge Native · platform layer 实现
#include "platform.h"

#include <shlobj.h>

#include <cstdio>
#include <string>

namespace cvn::platform {

std::wstring exe_dir() {
  wchar_t buf[MAX_PATH * 4];
  DWORD n = GetModuleFileNameW(nullptr, buf, _countof(buf));
  if (n == 0) return L".";
  std::wstring s(buf, n);
  size_t pos = s.find_last_of(L"\\/");
  if (pos == std::wstring::npos) return L".";
  if (pos == 2 && s[1] == L':') return s.substr(0, pos + 1);  // drive root
  return s.substr(0, pos);
}

std::wstring app_dir() {
  wchar_t buf[MAX_PATH * 4];
  DWORD n = GetEnvironmentVariableW(L"CVN_APP_DIR", buf, _countof(buf));
  if (n > 0 && n < _countof(buf)) {
    std::wstring s(buf, n);
    while (s.size() > 3 && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    return s;
  }
  // 默认数据目录 = exe 同级 data\ 子目录（settings.yaml / profiles / logs / runtime.yaml 等都在这里）
  return exe_dir() + L"\\data";
}

std::wstring join_path(const std::wstring& a, const std::wstring& b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
  const wchar_t last = a.back();
  if (last == L'\\' || last == L'/') return a + b;
  return a + L"\\" + b;
}

bool path_exists(const std::wstring& path) {
  return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool ensure_dir(const std::wstring& path) {
  if (path.empty()) return false;
  if (path_exists(path)) return true;
  std::wstring cur;
  cur.reserve(path.size());
  for (size_t i = 0; i < path.size(); ++i) {
    cur.push_back(path[i]);
    if (path[i] == L'\\' || path[i] == L'/') {
      if (cur.size() > 3) CreateDirectoryW(cur.c_str(), nullptr);
    }
  }
  CreateDirectoryW(path.c_str(), nullptr);
  return path_exists(path);
}

WindowGeometry load_geometry(const std::wstring& ini_path) {
  WindowGeometry g;
  if (!path_exists(ini_path)) return g;
  const int w = GetPrivateProfileIntW(L"window", L"w", 0, ini_path.c_str());
  const int h = GetPrivateProfileIntW(L"window", L"h", 0, ini_path.c_str());
  const int x = GetPrivateProfileIntW(L"window", L"x", 0, ini_path.c_str());
  const int y = GetPrivateProfileIntW(L"window", L"y", 0, ini_path.c_str());
  const int mx = GetPrivateProfileIntW(L"window", L"maximized", 0, ini_path.c_str());
  if (w > 100 && h > 100) {
    g.x = x;
    g.y = y;
    g.w = w;
    g.h = h;
    g.maximized = (mx != 0);
    g.valid = true;
  }
  return g;
}

bool save_geometry(const std::wstring& ini_path, const WindowGeometry& g) {
  const size_t pos = ini_path.find_last_of(L"\\/");
  if (pos != std::wstring::npos) ensure_dir(ini_path.substr(0, pos));
  wchar_t buf[32];
  swprintf_s(buf, L"%d", g.x);
  WritePrivateProfileStringW(L"window", L"x", buf, ini_path.c_str());
  swprintf_s(buf, L"%d", g.y);
  WritePrivateProfileStringW(L"window", L"y", buf, ini_path.c_str());
  swprintf_s(buf, L"%d", g.w);
  WritePrivateProfileStringW(L"window", L"w", buf, ini_path.c_str());
  swprintf_s(buf, L"%d", g.h);
  WritePrivateProfileStringW(L"window", L"h", buf, ini_path.c_str());
  WritePrivateProfileStringW(L"window", L"maximized", g.maximized ? L"1" : L"0", ini_path.c_str());
  return true;
}

namespace {

struct VisibleCtx {
  RECT rc;
  bool visible;
};

BOOL CALLBACK MonitorEnumProc(HMONITOR, HDC, LPRECT lprc, LPARAM lp) {
  auto* ctx = reinterpret_cast<VisibleCtx*>(lp);
  RECT inter{};
  if (IntersectRect(&inter, &ctx->rc, lprc)) {
    ctx->visible = true;
    return FALSE;
  }
  return TRUE;
}

}  // namespace

bool geometry_visible(const WindowGeometry& g) {
  VisibleCtx ctx{ RECT{ g.x, g.y, g.x + g.w, g.y + g.h }, false };
  EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&ctx));
  return ctx.visible;
}

SingleInstance::SingleInstance(const std::wstring& name) : name_(name) {}

SingleInstance::~SingleInstance() {
  if (mutex_) CloseHandle(mutex_);
  mutex_ = nullptr;
}

bool SingleInstance::acquire() {
  if (mutex_) return first_;
  HANDLE h = CreateMutexW(nullptr, TRUE, name_.c_str());
  if (!h) return false;
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    already_ = true;
    CloseHandle(h);
    return false;
  }
  mutex_ = h;
  first_ = true;
  return true;
}

bool is_admin() {
  BOOL admin = FALSE;
  PSID grp = nullptr;
  SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
  if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0,
                               &grp)) {
    CheckTokenMembership(nullptr, grp, &admin);
    FreeSid(grp);
  }
  return admin != FALSE;
}

}  // namespace cvn::platform

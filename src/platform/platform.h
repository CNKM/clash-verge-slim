// Clash Verge Native · platform layer（路径 / 数据目录 / 几何持久化 / 单实例 / 权限查询）
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>

namespace cvn::platform {

// 运行 exe 所在目录（无尾随反斜杠，盘符根除外）。
std::wstring exe_dir();

// 数据目录：环境变量 CVN_APP_DIR 优先；否则 exe 同级 data\ 子目录（便携布局）。
std::wstring app_dir();

std::wstring join_path(const std::wstring& a, const std::wstring& b);
bool path_exists(const std::wstring& path);
bool ensure_dir(const std::wstring& path);

// 窗口几何（<data dir>\ui.ini）：
//   [window]
//   x=.. y=.. w=.. h=.. maximized=0|1
struct WindowGeometry {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  bool maximized = false;
  bool valid = false;
};

WindowGeometry load_geometry(const std::wstring& ini_path);
bool save_geometry(const std::wstring& ini_path, const WindowGeometry& g);
bool geometry_visible(const WindowGeometry& g);

// 单实例：命名 Mutex，第二实例 acquire() 返回 false。
inline constexpr wchar_t kSingleInstanceName[] = L"Local\\ClashVergeNative_SingleInstance";

class SingleInstance {
 public:
  explicit SingleInstance(const std::wstring& name = kSingleInstanceName);
  ~SingleInstance();
  SingleInstance(const SingleInstance&) = delete;
  SingleInstance& operator=(const SingleInstance&) = delete;

  bool acquire();
  bool already_running() const { return already_; }

 private:
  std::wstring name_;
  HANDLE mutex_ = nullptr;
  bool first_ = false;
  bool already_ = false;
};

bool is_admin();

}  // namespace cvn::platform

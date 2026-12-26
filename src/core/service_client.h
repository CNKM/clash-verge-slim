// Clash Verge Slim · 服务管道客户端（A01）：与 verge-svc.exe 的命名管道 IPC
#pragma once
#include <string>

#include "core/mihomo_client.h"

namespace cvs {

struct ServiceStatusInfo {
  bool running = false;
  unsigned long pid = 0;
  bool staged = false;
  std::wstring last_error;
  std::wstring mode;
};

class ServiceClient {
 public:
  // 短连接请求（每次新建连接，符合 S01 的短连接建议）。
  static ApiResult Ping(std::wstring* version = nullptr, std::wstring* mode = nullptr);
  static ApiResult Stage(const std::wstring& core_path, const std::wstring& data_dir,
                         const std::wstring& config_path);
  static ApiResult Start(bool skip_test, unsigned long* pid);
  static ApiResult Stop();
  static ApiResult Status(ServiceStatusInfo* out);
  static ApiResult ShutdownConsole();

  // SCM 查询：0 未知 / 1 未安装 / 2 已安装已停止 / 3 运行中
  static int QueryServiceState();
  // 通过 UAC（ShellExecuteExW runas）执行 `verge-svc.exe --install/--uninstall` 并等待退出码。
  static ApiResult Install(const std::wstring& svc_exe_path);
  static ApiResult Uninstall(const std::wstring& svc_exe_path);
  // 提权执行 `verge-svc.exe --install-core <core>`：把核心的 SHA-256 钉进 HKLM（服务只跑管理员批准过的核心）
  static ApiResult InstallCore(const std::wstring& svc_exe_path, const std::wstring& core_path);
};

}  // namespace cvs

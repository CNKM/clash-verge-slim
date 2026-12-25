# S01 输入：verge-svc.exe（Windows 服务 + 管道 IPC）+ TUN 方案

必读：`agents\_shared\contract.md`。
上游参考：
- 服务仓库 `F:\VAI\home\temp\clash-verge-plan\service-repo\src\{main.rs,install.rs,service\ipc.rs,service\core.rs,service\data.rs,service\process.rs}`
- App 侧 `temp\clash-verge-plan\upstream\src-tauri\src\core\service.rs`、`feat\tun.rs`（按需）

## 交付文件（自己名下）
1. **src\service\**（单 exe 多模式）：
   - 无参：SCM 服务模式（`ServiceMain`，SERVICE_WIN32_OWN_PROCESS，处理 STOP/SHUTDOWN）；
   - `--console`：交互控制台模式（不装服务，直接建管道处理请求，便于测试）；
   - `--install` / `--uninstall`：`CreateServiceW` / `DeleteService` / `ChangeServiceConfigW`（服务名 `ClashVergeNativeSvc`，显示名 `Clash Verge Native Service`，LocalSystem，auto start，binPath `"<exe>"`）；
   - `--version`。
2. **管道 IPC**：`\\.\pipe\clash-verge-native-svc`；4 字节 LE 长度 + UTF-8 JSON；`SECURITY_ATTRIBUTES` 允许 SYSTEM/Administrators/当前用户（或 Authenticated Users，权衡写进 output）；请求 `{cmd,...}`，响应 `{ok,error,data}`；命令：
   - `ping`、`stage{core_path,data_dir,config_path}`、`start`（可先 `-t` 预检）、`stop`、`status`（running,pid,last_error）。
3. **进程管理**：`start` 校验绝对路径存在；已有子进程先停；`CreateProcessW core -d <data_dir> -f <config_path>`（`CREATE_NO_WINDOW`，stdout/stderr 重定向 `<data_dir>\logs\core.log` append）；记录 pid；`stop`：TerminateProcess + Wait；服务停止时清理子进程。日志写 `<data_dir>\logs\service.log`。
4. **build-service.cmd**：`cl /nologo /O2 /MT /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /I src src\service\*.cpp /link /SUBSYSTEM:CONSOLE /OUT:build\verge-svc.exe advapi32.lib user32.lib shell32.lib`（CRLF）。
5. **tests\S01**：测试客户端（C++ 或 PowerShell 脚本），沙箱 `F:\VAI\home\temp\clash-verge-plan\sandbox-S01` 里 `--console` 后调 ping/stage/start/stop/status（用本地 mihomo 最小配置，端口 17897/19097），验证核心被拉起与停掉；**不安装服务、不启用 TUN**。
6. **output.md**：协议表、ACL 设计、TUN 流程（开 TUN→服务 stage/start→controller 就绪→成功；失败/服务停→关 TUN 回退 sidecar）、阶段 5 验收步骤、wintun 验证清单（本机安装目录无单独 wintun.dll，但 verge-mihomo.exe 内含 wintun 字样，需阶段 5 首验）、风险清单（SYSTEM 写用户目录权限、双开、注销残留、日志位置等）。

## 约束
- 不执行 `--install/--uninstall`；不启动 TUN；不碰现有 Clash Verge；不用 7897/7898/7899/9097；不改 `build.cmd`。
- 回执：`agents\inbox\S01.report.md`。

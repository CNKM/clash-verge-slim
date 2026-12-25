# S01 输出：verge-svc.exe（Windows 服务 + 管道 IPC）+ TUN 方案

状态：完成（2026-12-25 00:03 +08:00）
角色：服务与 TUN 开发-S01

## 1. 交付物与构建

| 路径 | 说明 |
| --- | --- |
| `src\service\svc_common.h/.cpp` | 常量、UTF-8/UTF-16 转换、当前用户 SID、注册表 AllowedUserSid、日志追加、路径/目录工具 |
| `src\service\core_manager.h/.cpp` | stage 状态、`-t` 配置预检、mihomo 子进程启动/停止/状态、core.log 重定向 |
| `src\service\ipc_server.h/.cpp` | 命名管道服务、长度前缀 JSON 帧、命令分发、SDDL ACL |
| `src\service\service_main.h/.cpp` | SCM ServiceMain/Handler、`--console`、`--install`、`--uninstall` |
| `src\service\main.cpp` | 入口参数分发（`--version` / `--console` / `--install` / `--uninstall` / 无参服务模式） |
| `build-service.cmd` | CRLF；`cl /O2 /MT /utf-8 /std:c++20`，`/SUBSYSTEM:CONSOLE`，链接 `advapi32 user32 shell32 kernel32` |
| `tests\S01\svc_test.cpp` | 测试客户端（C++，WinHTTP 校验 controller） |
| `tests\S01\run_test.cmd` | 构建服务 + 构建测试 + 跑沙箱测试 |

构建产物：`build\verge-svc.exe`（debug，377,344 B）。`--version` 输出 `Clash Verge Native Service 0.1.0`。
构建命令：`build-service.cmd`（唯一输出目录 `build\`，对象放 `build\obj\svc\`，不污染 GUI 的 `build\obj\`）。

## 2. 实测结果（2026-12-25 00:02）

命令：`tests\S01\run_test.cmd`（沙箱 `F:\VAI\home\temp\clash-verge-plan\sandbox-S01`，mihomo = `D:\Program Files\Clash Verge\verge-mihomo.exe` v1.19.35）

```
PASS pipe connect
PASS ping
PASS status initial not running
PASS start before stage rejected
PASS stage invalid paths rejected
PASS start rejects invalid config (precheck)
PASS stage valid
PASS start core
PASS controller /version reachable      (http://127.0.0.1:19098/version, Bearer test-secret → 200)
PASS status running with pid
PASS stop core
PASS status not running after stop
PASS controller unreachable after stop
PASS core.log written
PASS service.log written
PASS shutdown console server
PASS svc process exited after shutdown
SUMMARY pass=17 fail=0
```

测试后检查：无 `verge-svc` 残留进程；17898/19098 无监听；现有 `verge-mihomo` pid 5476 未受影响。
**端口调整**：因并发任务 C02 正在使用 17897/19097，本测试改用 **17898/19098**（契约红线只禁 7897/7898/7899/9097）。

## 3. IPC 协议

- 管道名：`\\.\pipe\clash-verge-native-svc`（`PIPE_ACCESS_DUPLEX`，`PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS`，`FILE_FLAG_FIRST_PIPE_INSTANCE`）。
- 帧格式：4 字节小端无符号长度（上限 1 MiB）+ UTF-8 JSON；一条连接可连续发多条请求；客户端关闭或 `shutdown` 结束。
- 请求：`{"cmd":"...", ...}`；响应：`{"ok":bool,"error":"...","data":{...}}`。

| cmd | 请求字段 | 成功 data | 说明 |
| --- | --- | --- | --- |
| `ping` | — | `service, version, mode("console"|"service")` | 连通性/版本 |
| `stage` | `core_path, data_dir, config_path`（UTF-8 绝对路径，字符串） | `staged:true, core_path, data_dir, config_path` | 校验：绝对路径、core 存在且文件名含 `mihomo` 且 `.exe`、config 文件存在、data_dir 目录存在 |
| `start` | `skip_test`（可选 bool，默认 false） | `pid, running:true` | 先 `-t` 预检（可跳过）；已有子进程先停；`CreateProcessW core -d <data> -f <config>`（`CREATE_NO_WINDOW`，stdout/stderr → `<data>\logs\core.log` append）；400ms 内退出报错 |
| `stop` | — | `running:false` | `TerminateProcess` + 等待 3s |
| `status` | — | `running, pid, staged, core_path, data_dir, config_path, last_error` | 若核心已退出会关闭句柄并把退出码写进 `last_error` |
| `shutdown` | — | `{}` | 仅 `--console` 模式有效，服务模式返回错误 |

错误文案示例：`not staged`、`stage requires core_path, data_dir, config_path (strings)`、`stage requires absolute ...`、`core_path not found: ...`、`core_path must be a *mihomo*.exe binary`、`config_path not found: ...`、`data_dir not found: ...`、`config test failed (exit N): <末 600 字>`、`config test timeout`、`core exited immediately (exit N)`、`invalid json`、`missing cmd`、`unknown cmd: ...`。

日志：
- 核心日志：`<data_dir>\logs\core.log`（append）。
- 服务日志：`<data_dir>\logs\service.log`；尚未 stage 时落 `C:\ProgramData\ClashVergeNative\logs\service.log`。
- `--console` 同时把 `[verge-svc] ...` 打到 stderr。

## 4. ACL 与安全设计

- 管道 SDDL：`D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;<AllowedUserSid>)`
  - `SY`（LocalSystem）、`BA`（Administrators）完全控制；`<AllowedUserSid>` 只给读写。
  - 服务模式：`<AllowedUserSid>` 来自 `HKLM\SOFTWARE\ClashVergeNative\AllowedUserSid`，由 `--install`（UAC 提权、仍是安装者用户令牌）写入；缺失时退化为仅 SYSTEM+Administrators（GUI 需管理员才能连）。
  - `--console` 模式：用当前进程用户 SID（测试已验证同用户可连）。
- `PIPE_REJECT_REMOTE_CLIENTS`：拒绝远程客户端；`FILE_FLAG_FIRST_PIPE_INSTANCE`：防止双服务实例并存。
- 提权面收窄：`stage` 只接受文件名含 `mihomo` 且以 `.exe` 结尾的 core（防止任意 exe 以 SYSTEM 启动）；config/data 必须是已存在的绝对路径。
- 安装/卸载：`--install` 创建 `ClashVergeNativeSvc`（`SERVICE_WIN32_OWN_PROCESS`、`SERVICE_AUTO_START`、`LocalSystem`、binPath `"<exe>"`，已存在则 `ChangeServiceConfigW` 更新并尝试启动）；`--uninstall` 停止并 `DeleteService`，清理注册表值。**本次未执行**（需管理员，留阶段 5）。
- 服务停止：Handler 置 stop 事件；`ServiceMain` 调 `RequestStop()`（用一次管道连接唤醒 `ConnectNamedPipe`）→ detach IPC 线程（避免阻塞在空闲客户端 `ReadFile` 时无法 join）→ `mgr.Stop()` 终止核心 → `SERVICE_STOPPED`。进程退出会清理残留线程。

与上游 `clash-verge-service` 的差异：上游用 `\\.\pipe\clash-verge-service` + HMAC 签名 + 时间戳校验，命令 `GetClash/GetVersion/StartClash/StopClash`，`StartBody{core_type,bin_path,config_dir,config_file,log_file}`；本实现按契约简化为 4 字节长度前缀 JSON + `ping/stage/start/stop/status`，不引入 HMAC（靠管道 ACL + 路径校验），并加 `-t` 预检与 `skip_test`。

## 5. TUN 流程与回退

**开启 TUN**
1. GUI 设置页打开 TUN → 用 pipe `ping` 检查服务（失败 → 提示安装服务；用户同意后 `ShellExecuteExW(runas)` 执行 `verge-svc.exe --install`，等退出码）。
2. GUI 生成 `runtime.yaml`（`tun.enable: true` + stack/auto-route/auto-detect-interface/dns-hijack any:53），确保 `data_dir` 存在。
3. GUI 发 `stage{core_path, data_dir, config_path}` → 服务校验并记录。
4. GUI 发 `start` → 服务 `-t` 预检 → 以 SYSTEM 拉起 `verge-mihomo.exe -d <data> -f <runtime>` → 返回 `pid`。
5. GUI 轮询 controller（`127.0.0.1:19097` + `secret`）`/version` 至 200，并查 `/configs` 确认 `tun.enable == true` → 成功，状态条显示 TUN 开。

**失败与回退**
- `start` 失败（预检失败 / 核心秒退）或 pipe 不可达 / 服务未装：GUI 把 `settings.tun` 置 false，重建 `runtime.yaml`（`tun.enable: false`），以 sidecar（当前用户）启动核心，并提示「TUN 不可用，已回退普通模式」。
- 运行中服务被停/核心消失：GUI 轮询 `status` 发现 `running=false` → 同样自动关 TUN 并回退 sidecar。
- 关闭 TUN：`stop` → 服务终止 SYSTEM 核心 → GUI 用 `tun.enable:false` 重建 runtime → sidecar 启动。
- 退出：若 TUN 开着，先 `stop` 再退出 GUI；服务 `STOP/SHUTDOWN` 时也会清理子进程。
- 卸载服务前必须先关 TUN；`--uninstall` 停止服务并删服务与注册表值。

## 6. 阶段 5 验收步骤（与用户一起做）

0. 前置：记录现有 Clash Verge 状态（进程/监听/系统代理）；备份系统代理设置；确认 `D:\Program Files\Clash Verge` 与现有服务不受影响。
1. 构建：`build-service.cmd`（+ GUI 的 `build.cmd`）；确认 `build\verge-svc.exe` 存在。
2. 安装（UAC）：管理员执行 `build\verge-svc.exe --install`；`sc query ClashVergeNativeSvc` → `RUNNING`；`reg query HKLM\SOFTWARE\ClashVergeNative /v AllowedUserSid` 有当前用户 SID。
3. 普通用户下 pipe `ping`（GUI 或测试客户端）→ `ok:true, mode:"service"`。
4. 准备 TUN 测试配置：`runtime.yaml` 含 `tun: {enable: true, stack: system, auto-route: true, auto-detect-interface: true, dns-hijack: [any:53]}`；测试端口用 17899/19099（不碰 7897/9097，也不与现有 Clash Verge 冲突）；系统代理先关闭。
5. `stage` → `start` → controller `/version` 200；`Get-NetAdapter` 观察 mihomo/wintun 虚拟网卡；对比开/关 TUN 时出口 IP 与直连可达性。
6. `stop` → 确认虚拟网卡消失、路由恢复、原网络正常。
7. 回退测试：`sc stop ClashVergeNativeSvc` → GUI 检测到服务停 → 自动关 TUN 回退 sidecar；确认 sidecar 核心能起。
8. 卸载：`verge-svc.exe --uninstall` → `sc query` 报 1060（不存在）、注册表值删除、无残留 mihomo。
9. 记录：`<data_dir>\logs\service.log`、`core.log`、`C:\ProgramData\ClashVergeNative\logs\service.log`；事件查看器有无服务错误。

## 7. wintun 验证清单（阶段 5 首验）

- [ ] `verge-mihomo.exe` 内含 `wintun.dll` 字样（偏移 30817494，已确认字符串存在）；启动 TUN 后检查 `<data_dir>` 或 `%TEMP%` 是否释放出 `wintun.dll`。
- [ ] SYSTEM 身份下 `-t` 预检带 `tun.enable: true` 是否通过（是否要求管理员）。
- [ ] TUN 启动后 `Get-NetAdapter` 是否出现 mihomo 虚拟网卡、路由表/DNS 是否按 `auto-route`/`dns-hijack` 生效。
- [ ] 关闭 TUN 后网卡与路由是否干净移除（无残留 198.18.0.1/16 路由）。
- [ ] 系统代理关闭时 TUN 是否独立生效；系统代理与 TUN 同时开的行为记录。
- [ ] `<data_dir>` 在用户 `%APPDATA%` 下由 SYSTEM 创建的文件（`cache.db`、`logs\core.log`）属主/ACL 是否影响 GUI 用户后续读写（若影响 → 改核心 data_dir 到 `%ProgramData%\ClashVergeNative\runtime` 或由 GUI 预创建文件授权）。

## 8. 风险清单

1. **SYSTEM 写用户目录权限**：核心由 SYSTEM 启动，可能创建属主为 SYSTEM 的 `cache.db`/日志，普通用户后续写入/删除可能失败。阶段 5 首验；备选方案：服务运行核心时把 `data_dir` 放到 `%ProgramData%\ClashVergeNative\runtime`。
2. **双开/端口冲突**：TUN（SYSTEM）与 sidecar 切换时若旧核心未停，新核心会因端口占用秒退；`start` 已做「先停旧子进程 + 400ms 秒退检测」；GUI 需严格状态机。
3. **注销/强杀残留**：服务正常 STOP/SHUTDOWN 会停核心；服务被强杀或系统断电可能残留 mihomo（上游有 stop_other_mihomo_processes，本实现未做全局清理）；阶段 5 可加 PID 文件或按进程名清理。
4. **空闲连接阻塞停止**：服务停止时若客户端保持空闲连接，IPC 线程阻塞在 `ReadFile`；当前 detach 线程后进程退出（服务已 STOPPED）。GUI 侧应使用短连接（每请求新建连接）或请求后立即关闭。
5. **AllowedUserSid 缺失**：未走 `--install` 或注册表被清 → 服务管道只允许 SYSTEM/Admins；GUI 连不上时提示重新安装服务。
6. **`-t` 预检开销**：每次 `start` 约 0.4–1s；可传 `skip_test:true`（不建议 GUI 默认跳过）。
7. **日志路径**：未 stage 前服务日志在 `C:\ProgramData\ClashVergeNative\logs\service.log`；普通用户可能不可写（console 模式静默失败，仅 stderr 可见）。
8. **服务启动失败码**：`--install` 里 `StartServiceW` 失败仅打印错误码；阶段 5 需检查 `sc query` 与事件日志。
9. **服务 exe 为 CONSOLE 子系统**：服务模式由 SCM 启动无窗口；但 exe 属性显示为控制台程序（按输入要求）。

## 9. 接口变更请求（给总包/其他角色）

- **A01（AppController）**：请实现 `ServiceClient`（短连接）：`Ping/Stage/Start/Stop/Status`；安装/卸载通过 `ShellExecuteExW(runas)` 调 `verge-svc.exe --install/--uninstall` 并等待退出码；pipe 名 `\\.\pipe\clash-verge-native-svc`。
- **C01（runtime_config）**：`runtime.yaml` 需为绝对路径；`data_dir` 已存在；`core_path` 文件名默认 `verge-mihomo.exe`（含 `mihomo` 字样即可通过校验）；TUN 开关通过 runtime 的 `tun.enable` 体现。
- **契约**：无破坏性变更；建议在契约 §6 补充：服务 `stage` 校验 core 文件名含 `mihomo`；服务日志路径规则；pipe 为短连接更稳。

## 10. 待确认 / 备注

- 本次**未执行** `--install/--uninstall`、未启用 TUN、未安装服务（按约束）；服务模式（SCM）只编译未实跑，阶段 5 首验。
- 测试端口用 17898/19098（避开并发 C02 的 17897/19097），已记录。
- `--console` 的 ACL 用当前用户 SID；测试客户端同用户连通，已验证。
- 上游参考：`service-repo\src\service\{ipc.rs,data.rs,core.rs}`、`install.rs`、`main.rs`。

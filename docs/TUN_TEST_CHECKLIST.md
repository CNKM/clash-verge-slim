# Wave 3 TUN 真机测试清单（需用户在场 + UAC）

目的：验证 Clash Verge Native 的 TUN 全链路——服务安装 → 应用内开 TUN → 出口验证 → 关 TUN 回退 → 服务卸载。
原则：只动本项目的服务（`ClashVergeNativeSvc`）与沙箱目录；不碰现有 Clash Verge 的配置/进程；系统代理保持关闭；测试后必须卸载服务并清理残留。

## 准备

- 项目根：`F:\VAI\home\dev\clash-verge-native`
- 沙箱：`F:\VAI\home\temp\clash-verge-plan\sandbox-A01`（含 `Country.mmdb`/`geoip.dat`/`geosite.dat`、真实订阅 `profiles\testsuid01.yaml`、端口 17897/19097）
- 检查脚本：`tests\T03\run_tun_check.cmd <precheck|install|status|pipe|uninstall|exitip|adapters|all>`
- 应用启动（PowerShell）：
  ```
  $env:CVN_APP_DIR = 'F:\VAI\home\temp\clash-verge-plan\sandbox-A01'
  .\build\ClashVergeNative.exe
  ```
- 开 TUN 前先确认当前订阅节点可用（节点不可达时开 TUN 会断网：流量全走代理）。

## 步骤与判定

### 0. 基线 precheck（无需管理员，只读）
```
tests\T03\run_tun_check.cmd precheck
```
记录：`service=NotInstalled`、`pipe ping=(no response)`、`ProxyEnable=0`、`tun adapters=none`、`exit ip=<直连出口IP>`。

### 1. 安装服务（管理员）
- 方式 A（脚本）：在**管理员 PowerShell** 中运行 `tests\T03\run_tun_check.cmd install`
- 方式 B（应用内）：设置页 → TUN 模式行右侧「安装服务」→ 同意 UAC
判定：
- `Get-Service ClashVergeNativeSvc` 为 `Running`；
- `tests\T03\run_tun_check.cmd pipe` 返回 `ping` 含 `"mode":"service"`；
- 设置页 TUN 行副标题显示“TUN 服务运行中”，按钮变为「卸载」，TUN 开关可用。

### 2. 开 TUN（应用内）
- 设置页 → 打开 TUN 模式 开关（观察通知条，无“需要安装服务”提示）。
判定：
- 设置页 TUN 行显示“已开启 · 服务模式”，状态栏显示 TUN：开，核心运行中（服务模式）；
- `tests\T03\run_tun_check.cmd adapters` 出现 `Meta`（Meta Tunnel）适配器，状态 Up；
- `tests\T03\run_tun_check.cmd exitip` 出口 IP 与基线不同（走代理节点）；
- `%CVN_APP_DIR%\logs\service.log` 有 `staged`/`core started` 记录，`core.log` 出现 TUN 启动日志（`tun` 相关）；
- 任务管理器中 `verge-mihomo.exe` 由服务派生（SYSTEM，需管理员查看属主）；普通核心进程不残留双开；
- 网页可访问（curl 或浏览器打开一个 https 站点）。

### 3. 关 TUN（应用内）
判定：
- 设置页 TUN 行恢复“已关闭 · TUN 服务运行中”，状态栏 TUN：关；
- 适配器消失（`adapters` 返回 none）；
- `exitip` 恢复基线（或直连出口）；
- `service.log` 追加 `core stopped`；核心回到普通用户进程模式；
- 无残留 `verge-mihomo.exe` 双进程。
- 注意：关 TUN 可能需 20–30 秒才完成（service stop 阻塞，已知待优化）。

### 4. 回退/异常测试
- 服务停止状态下开 TUN（`sc stop ClashVergeNativeSvc` 后）：应用应提示需要安装服务/自动回退普通模式，不能卡死；
- 可选：强杀核心后观察服务是否重启/报错可读（记录行为即可）。

### 5. 卸载服务（管理员）
```
tests\T03\run_tun_check.cmd uninstall
```
判定：`Get-Service ClashVergeNativeSvc` 不存在；设置页 TUN 行显示“TUN 服务未安装”并出现「安装服务」按钮；`adapters` 为 none；无残留 `verge-svc.exe`/`verge-mihomo.exe` 进程。

### 6. 收尾核对
- `ProxyEnable=0`（系统代理未被改）；无残留进程；17897/19097 未监听；
- 结果写入 `tests\T03\REPORT.md`（含每步判定与异常）。

## 重点观察项（已知风险）

1. SYSTEM 身份运行的核心写用户数据目录（`%CVN_APP_DIR%`）的 ACL 是否可写（日志/缓存）。
2. wintun 驱动是否已内嵌于 `verge-mihomo.exe`（不依赖外部 `wintun.dll`）。
3. TUN 关闭时 mihomo `/configs` 返回的 `tun.stack` 为 `"Mips"`（默认值），开启后应为 `system`/`gvisor`/`mixed`。
4. TUN 开启后应用能否正常读取核心状态与流量（服务模式下 `running_via_service_` 路径）。
5. 关闭 TUN 耗时：`ServiceClient::Stop()` 管道请求阻塞、无超时，服务停核心慢时界面无响应。

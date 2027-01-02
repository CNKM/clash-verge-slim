# Clash Verge Slim v0.1.7 发布说明

## 这是什么

Clash Verge Slim 是用 Windows 原生 C++ 重写的 Clash Verge 精简版：
- 界面：Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition 自绘，无 WebView、无第三方 UI 框架；
- 内核：复用 mihomo（`verge-mihomo.exe`，v1.19.36）；
- 服务：自写 `verge-svc.exe`（Windows 服务）负责 TUN；
- 定位：只保留代理与 TUN 核心功能，是 clash-verge-rev 的**非官方衍生**（GPL-3.0-only）；作者 **PeerLessSoul**。

## 本版变更（v0.1.6 → v0.1.7）

- **修复：服务模式开启 TUN 后本机断网（核心自己的直连出站被自身 TUN 回灌）**
  - 根因：实际出口网卡的 IPv4 Forwarding 开启时，mihomo 的 DIRECT 拨号会再次被自己的 TUN 捕获并拒绝，核心日志出现大量 `reject loopback connection`；仅靠原来的 `auto-detect-interface: true` 不能避免。
  - `runtime_config.cpp`：启用 TUN 时枚举默认 IPv4 路由，选择 Up / Connected 且非 Wintun/TUN 的物理出口，写入顶层 `interface-name` 与 `tun.interface-name`，并设 `tun.auto-detect-interface: false`；没有可用出口时保留自动检测回退。
  - **每次生成启用 TUN 的配置都分配唯一 Wintun 设备名 `Meta<8位hex>`**：服务用 `TerminateProcess` 停核心后，同名 Wintun 设备可能残留为 phantom，下一次创建会静默失败（核心仍存活但 `/configs` 的 `tun.enable` 回到 false，也不会出现适配器）；唯一设备名让连续开关 TUN 都能成功。
  - **开启 TUN 后核验实际状态**：`app_controller.cpp` 在控制器就绪后轮询 `/configs`，只有 `tun.enable == true` 才进入运行态；核验失败自动停服务核心、恢复 `tun: false` 并回退普通核心，不再误报「TUN 已开启」。
  - `build.cmd` / `build-release.cmd` 应用目标新增链接 `iphlpapi.lib`；README 中英补充 Windows TUN 与 IPv4 转发限制。
- 版本号 0.1.6 → 0.1.7（程序、服务、文件版本与清单）。

## 验证

- **debug 构建**：真实 GUI 连续开关 TUN 三次均成功，生成三个不同的 Wintun 设备名（`Meta3509ba91`、`Metac292ab53`、`Metaf44caef7`）；加入 `/configs` 激活核验后的版本再次开启成功。
- **release 构建**：`FileVersion` / `ProductVersion` 均为 `0.1.7`，服务管道 `ping` 返回 `0.1.7`；在 `build\release\data` 的真实订阅数据上开启 TUN，服务核心创建 `Metaebc23b11`，`/configs` 返回 `tun.enable=True`、`auto-detect=False`、`stack=System`；Google `generate_204` 返回 204、百度返回 200、ipify 返回 200 且出口为代理 IP；关闭 TUN 后适配器消失、默认路由回到物理网卡、直连 HTTPS 健康。
- **核心日志**：成功配置下 TUN 探测 12/12 次原始 HTTPS 健康，`reject loopback connection` 计数 0、DNS 解析失败计数 0。

## 使用条件（重要）

Windows 上请确保**实际出口网卡的 IPv4 转发处于关闭状态**。Windows 移动热点 / Internet 连接共享（ICS）会重新开启转发；第三方 VPN / 加速器也可能留下转发开启的虚拟网卡。

管理员 PowerShell 检查与关闭（把网卡索引换成实际出口）：

```powershell
Get-NetIPInterface -AddressFamily IPv4 | Select-Object ifIndex,InterfaceAlias,Forwarding
Set-NetIPInterface -InterfaceIndex <出口网卡索引> -AddressFamily IPv4 -Forwarding Disabled
```

本机调试时已把「以太网」（ifIndex 16）的 IPv4 Forwarding 从 `Enabled` 改为 `Disabled`；应用本身无法替管理员修改这项系统设置，只会在配置中正确绑定物理出口并核验 TUN 是否真正启用。

## 包含功能

- 3 个页面：代理、订阅、设置（左侧栏 140 设计宽，左下居中版本号，版本号上方两行「速率 · 本次运行累计」）
- 底部状态栏：核心状态、模式切换（规则/全局/直连）、当前订阅、当前节点、系统代理与 TUN 指示灯
- 代理：分组芯片条、节点列表、延迟、类型、单节点测速、搜索、当前组测速、滚动条、自动组提示、去重节点分组
- 订阅：本地/URL 导入、更新、设为当前、删除、流量/到期信息、编辑、自动更新间隔
- 设置：系统代理 / TUN 开关卡、TUN 服务安装与状态、混合端口、允许局域网、TUN 栈、系统代理绕过、去重节点分组、性能选项、开机自启、静默启动、语言、数据目录、核心与 GeoIP 更新、关于
- 界面语言：简体中文 / English（外部 JSON 语言文件）
- 图标：「染色狐」应用图标 + 8 个托盘状态图标
- 版本徽章与程序自更新（GitHub Releases `CNKM/clash-verge-slim`）
- 托盘菜单、关闭到托盘、单实例、无边框自绘、窗口尺寸/位置记忆、DPI 感知
- 所有输入框支持鼠标定位光标、拖拉选中、选区替换与 Ctrl+A/C/X/V

## 安装与使用

1. 解压 `clash-verge-slim-v0.1.7-win64.zip` 到任意目录（确保 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe` 在同一目录）。
2. 运行 `ClashVergeSlim.exe`（可加 `--silent` 只显示托盘）。
3. 到「订阅」页导入订阅（URL 或本地 YAML 文件），等待拉取并设为当前。
4. 「代理」页选节点、测速；底部状态栏可切换模式。
5. 「设置」页顶部可开关系统代理与 TUN 模式；首次开 TUN 需先点 TUN 行右侧「安装服务」（管理员权限/UAC），装好后按钮变为「卸载」。若机器上已安装旧版服务，本版可直接使用原有服务与已批准的核心哈希。
6. 退出：右键托盘图标 → 退出。

## 已知限制

- 关闭 TUN 可能需要 20–30 秒生效（期间后台任务队列可能被阻塞，待优化）。
- 开启 TUN 后若所选节点不可达会断网（流量全部走代理），属订阅/节点问题。
- 物理出口网卡 IPv4 转发开启会导致 TUN 自回灌；应用无法替管理员关闭，需按上方「使用条件」处理。
- 强制结束核心后 Windows 可能留下不可用的 Wintun 设备实例；本版通过每次启用使用唯一设备名规避，系统重启会清理历史 phantom 设备。
- 不包含：脚本、合并、连接页、规则页、日志页、WebDAV、主题、UWP loopback、Tailscale、全局热键。
- 真实订阅链接属敏感信息，不在本发布包与仓库中。

## 构建与校验

- debug：`build.cmd` → `build\ClashVergeSlim.exe`（1,567,744 字节，SHA-256 `837A34F37330CBE438FEB5AF2352659658805354A4FF81E3460927653A7252EE`）。
- release：`build-release.cmd` → `build\release\ClashVergeSlim.exe`（1,494,528 字节，SHA-256 `BEDF5F777B16F05BBD3E6C70F3C8DBA2B369113C41648AFBF313420E7DC91571`）；`build\release\verge-svc.exe`（366,592 字节，SHA-256 `2B3C36C3D1A7C60DE6D4FAA5336ACAC07D4127C7E69DC568FB439477547B3F4D`）。
- 打包：`packaging\stage-release.ps1 -Version 0.1.7 -SkipBuild`；zip 与 SHA-256 见下方及 GitHub Release 页面。
- 许可证：GPL-3.0-only（见 LICENSE）；第三方声明见 NOTICE；源码见仓库。

## 资产

- `clash-verge-slim-v0.1.7-win64.zip`（含 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe`、`LICENSE`、`NOTICE`、`README.md`、`RELEASE_NOTES.md`，以及 `data\` 下的 GeoIP 数据与 `data\language\` 语言文件）
- zip 的 SHA-256 与字节数见 GitHub Release 页面的资产说明（正文末尾）。

**zip SHA-256**：`25B8193999E807505FFACB297337ADB2E1EBC50A642086AB568EC110A152A644`（40240105 字节）

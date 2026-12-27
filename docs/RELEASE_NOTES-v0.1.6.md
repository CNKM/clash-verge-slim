# Clash Verge Slim v0.1.6 发布说明

## 这是什么

Clash Verge Slim 是用 Windows 原生 C++ 重写的 Clash Verge 精简版：
- 界面：Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition 自绘，无 WebView、无第三方 UI 框架；
- 内核：复用 mihomo（`verge-mihomo.exe`，v1.19.36）；
- 服务：自写 `verge-svc.exe`（Windows 服务）负责 TUN；
- 定位：只保留代理与 TUN 核心功能，是 clash-verge-rev 的**非官方衍生**（GPL-3.0-only）；作者 **PeerLessSoul**。

## 本版变更（v0.1.5 → v0.1.6）

- **修复：双击托盘图标后主窗口只显示、不置前**（窗口恢复到屏幕上，但仍被别的窗口压着）：托盘回调里本进程不是前台进程，`SetForegroundWindow` 被前台锁拦下
  - 新增 `MainWindow::ShowToFront()`：最小化时 `SW_RESTORE`、否则 `SW_SHOWNORMAL` → `AttachThreadInput` 挂到当前前台线程 → `BringWindowToTop` / `SetForegroundWindow` / `SetActiveWindow` / `SetFocus` → 仍不在前台则 `HWND_TOPMOST` → `HWND_NOTOPMOST` 兜底
  - 托盘双击、托盘菜单「显示主窗口」、点击启动提示卡统一走它
- README 中英：托盘一节补充双击托盘图标显示并置前
- 版本号 0.1.5 → 0.1.6（程序、服务、文件版本与清单）

## 包含功能

- 3 个页面：代理、订阅、设置（左侧栏 140 设计宽，左下居中版本号，版本号上方两行「速率 · 本次运行累计」）
- 底部状态栏：核心状态（运行中只显示绿点+「核心运行中」，未运行时出现「启动/重试」）、模式切换（规则/全局/直连，绿/蓝/紫三色）、当前订阅、当前节点（点击可跳转）、系统代理与 TUN 指示灯
- 代理：分组芯片条（支持彩色 emoji 分组名）、节点列表（选中/延迟/类型/单节点测速）、搜索过滤（支持点击定位光标与拖拉选字）、测速当前组（8 线程并行，逐节点回写，列表按延迟升序实时重排；启动后自动对默认分组测一次）、滚动条可拖动、自动组不可手动切换提示、**去重节点分组**（把不重复的节点单独成组并排第一，选节点同步到其它可选择分组，可在设置页开关）
- 订阅：本地/URL 导入、更新、设为当前、删除（确认弹窗）、流量/到期信息、编辑（名称 / URL / 自动更新间隔，**分钟**为单位，0 = 关闭）
- 设置：顶部「系统代理 / TUN 模式」开关卡（TUN 行内联服务状态与“安装服务/卸载”按钮；开系统代理时刷新 WinINet 并广播 `WM_SETTINGCHANGE`）→ 基础（混合端口、允许局域网、TUN 栈与 `?` 说明浮层、系统代理绕过、去重节点分组）→ 性能（并发建连、GeoIP 快速匹配、关闭进程匹配、无 IPv6 时关闭 IPv6、精简内核日志；每行标签下方一行小字说明）→ 启动（开机自启、静默启动）→ 其他（语言、数据目录、核心版本 + 检查/下载/安装更新、GeoIP 数据 + 检查/更新、关于：三行显示 版本 + GPL-3.0-only、作者 PeerLessSoul、源码的可点击 GitHub 超链接）
- 界面语言：简体中文 / English（设置 → 其他 → 语言，切换立即生效）；语言文件为外部 JSON `data\language\zh-CN.json` / `en-US.json`（不嵌入 exe）；首次启动跟随系统 UI 语言；缺 key 回退中文
- 图标：「染色狐」应用图标 + 8 个托盘状态图标（系统代理 / TUN × 规则·全局·直连，另加未开启、仅 TUN 两态），托盘随状态变色
- 内核更新：GitHub Release 检查、8 线程并行下载、SHA-256 校验、解包安装并重启核心（TUN 运行中禁止安装）
- GeoIP 数据更新：MetaCubeX/meta-rules-dat（Country.mmdb / geoip.dat / geosite.dat）
- 版本徽章与程序自更新：启动约 9 秒后后台检查 GitHub Releases（CNKM/clash-verge-slim）；有新版本时侧栏底部版本号前显示小红点（点击 → 确认框 → 8 线程 Range 并行下载 →「重启并更新」退出并由临时脚本全量覆盖程序目录后重启，保留 %APPDATA%\ClashVergeSlim 的订阅与设置）；已是最新时只显示版本号
- 启动提示：右下角自绘提示卡（图标 + 「Clash Verge Slim / 已经启动」，3.5 秒自动消失，点击显示主窗口）
- 静默启动（设置开关或 `--silent`）；标题栏图标；被截断文字悬停显示完整 tooltip
- 内置节点过滤：默认剔除“拉取于”前缀节点与 `8.8.8.8` 服务器节点（可在 settings.yaml 的 `node_filters` 配置）
- 托盘：显示主窗口、系统代理、TUN、模式切换、退出（右键菜单为 Windows 11 深色原生菜单风格）；关闭按钮隐藏到托盘，托盘“退出”才真正退出并关闭系统代理
- 单实例窗口、无边框自绘、窗口尺寸/位置记忆、DPI 感知；标题栏只有「最小化 + 关闭」（不支持最大化，可拖四边缩放）
- 所有输入框支持鼠标点击定位光标、按住拖拉选中、选区替换与 Ctrl+A/C/X/V

## 安装与使用

1. 解压 `clash-verge-slim-v0.1.6-win64.zip` 到任意目录（确保 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe` 在同一目录）。
2. 运行 `ClashVergeSlim.exe`（可加 `--silent` 只显示托盘）。
3. 到「订阅」页导入订阅（URL 或本地 YAML 文件），等待拉取并设为当前。
4. 「代理」页选节点、测速；底部状态栏可切换模式。
5. 「设置」页顶部可开关系统代理与 TUN 模式；首次开 TUN 需先点 TUN 行右侧「安装服务」（管理员权限/UAC），装好后该按钮变为「卸载」。
6. 退出：右键托盘图标 → 退出。

## 已知限制

- TUN 服务只运行管理员批准过的核心：安装服务、核心更新、程序自更新时各会弹一次 UAC；取消后 TUN 会拒绝启动（重新安装服务或 `verge-svc.exe --install-core <核心路径>` 可重新批准）。
- 关闭 TUN 可能需要 20–30 秒生效（期间后台任务队列可能被阻塞，待优化）。
- 开 TUN 后若所选节点不可达会断网（流量全部走代理），属订阅/节点问题。
- 侧栏累计为「本次运行」累计（程序退出清零），不写盘；需要跨重启统计请看订阅页的流量（已用 / 总量）。
- 不包含：脚本/合并/连接页/规则页/日志页/WebDAV/主题/UWP/Tailscale/全局热键（按裁剪范围移除）。
- 真实订阅链接属敏感信息，不在本发布包与仓库中。
- 人工交互项（托盘菜单、输入框拖拉选字、拖动缩放、确认弹窗、文件选择、关闭到托盘/托盘退出、提示卡点击、UAC 批准）未做自动化，由人工实测确认。

## 构建与校验

- 本版只改窗口置前（`main_window.*`、`toast_window.cpp`）：debug 构建后用沙箱实例复现验证——`--silent` 隐藏启动，别的窗口在前台时向主窗口投递托盘双击回调（`WM_APP_TRAY` / `WM_LBUTTONDBLCLK`），窗口由不可见变为可见且 `GetForegroundWindow()` = 主窗口；未做全量回归。
- release 构建 `build-release.cmd` + 打包 `packaging\stage-release.ps1`（zip 与 SHA-256 见下方）。
- 许可证：GPL-3.0-only（见 LICENSE）；第三方声明见 NOTICE；源码见仓库。

## 资产

- `clash-verge-slim-v0.1.6-win64.zip`（含 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe`、`LICENSE`、`NOTICE`、`README.md`、`RELEASE_NOTES.md`，以及 `data\` 下的 GeoIP 数据与 `data\language\` 语言文件）
- zip 的 SHA-256 与字节数见 GitHub Release 页面的资产说明（正文末尾）。

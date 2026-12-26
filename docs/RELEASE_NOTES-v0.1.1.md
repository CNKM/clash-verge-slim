# Clash Verge Slim v0.1.1 发布说明

## 这是什么

Clash Verge Slim 是用 Windows 原生 C++ 重写的 Clash Verge 精简版：
- 界面：Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition 自绘，无 WebView、无第三方 UI 框架；
- 内核：复用 mihomo（`verge-mihomo.exe`，v1.19.36）；
- 服务：自写 `verge-svc.exe`（Windows 服务）负责 TUN；
- 定位：只保留代理与 TUN 核心功能，是 clash-verge-rev 的**非官方衍生**（GPL-3.0-only）；作者 **PeerLessSoul**。

## 本版变更（v0.1.0 → v0.1.1）

- **速度优化（设置页新增「性能」卡片）**：运行时配置新增 mihomo 性能键并按设置开关逐项生效——`tcp-concurrent`（解析出多个 IP 时并发建连）、`geodata-loader: standard`（GeoIP 匹配更快，内存略增）、规则里没有 `PROCESS-*` 时 `find-process-mode: off`、本机没有全局 IPv6 路由时强制 `ipv6: false`；`log-level` 默认 `warning`。设置页「性能」卡片 5 行开关（每行标签下方一行小字说明，默认全开），改动写入 `settings.yaml` 并即时重载运行时配置。
- **浏览器不用重启即走新代理**：开关系统代理时除写注册表外还刷新 WinINet 并广播 `WM_SETTINGCHANGE`（Internet Settings），已经开着的浏览器（Edge / Chrome）立刻走代理；切节点 / 切模式后主动断开核心里的已有连接（`DELETE /connections`），旧 keep-alive 连接不再黏在旧节点上。
- **启动自动测速默认分组**：启动后核心就绪、首次拿到分组时，自动对默认分组（第一个分组；开启去重分组时即「去重节点」）执行一次「测速当前组」（8 线程并行、逐节点回写、列表按延迟升序实时重排），打开代理页即可直接选延迟最低的节点；每次核心就绪只自动测一次。
- **标题栏去掉最大化按钮（彻底禁用最大化）**：标题栏只剩「最小化 + 关闭」两个按钮；双击标题栏不再最大化，启动忽略上次的最大化状态；窗口仍可拖四边缩放。
- **设置页「关于」精简**：去掉「基于 clash-verge-rev 的非官方衍生」字样与「引用资源」整块（4 条资源 / 5 个链接），只保留 3 行——`Clash Verge Slim <版本> · GPL-3.0-only`、作者 `PeerLessSoul`、源码链接（强调色 + 下划线，点击用默认浏览器打开）。
- **英文界面压字修复**：按钮宽度按文字实测自适应（Install service / Check for updates / Import from file / 弹窗与订阅卡按钮等英文长文案不再溢出或互相压字）；英文「System proxy bypass」改为「Proxy bypass」；「Data directory」标签与路径留出间距。
- **多语言**：删除 5 个 `settings.about_ref*` key，新增「性能」卡片 11 个 key，中英各 272 条（原 266）；`settings.about_line` 改为 `Clash Verge Slim {0} · GPL-3.0-only`。
- **README 双语重写**：`README.md` 改为开篇「为什么做这个」的新结构，新增英文镜像 `README.en.md`；新增「只做 Windows，别问跨平台」小节；非官方衍生声明与作者 / 仓库 / 发布页移到「许可」节。
- 版本号 0.1.0 → 0.1.1（程序、服务、文件版本与清单）。

## 包含功能

- 3 个页面：代理、订阅、设置（左侧栏可收窄，左下仅版本号）
- 底部状态栏：核心状态（运行中只显示绿点+「核心运行中」，未运行时出现「启动/重试」）、模式切换（规则/全局/直连）、当前订阅、当前节点（点击可跳转）、实时速率（定宽、↑ 橙 / ↓ 绿）、系统代理与 TUN 指示灯
- 代理：分组芯片条（支持彩色 emoji 分组名）、节点列表（选中/延迟/类型/单节点测速）、搜索过滤、测速当前组（8 线程并行，逐节点回写，列表按延迟升序实时重排；启动后自动对默认分组测一次）、滚动条可拖动、自动组不可手动切换提示、**去重节点分组**（把不重复的节点单独成组并排第一，选节点同步到其它可选择分组，可在设置页开关）
- 订阅：本地/URL 导入、更新、设为当前、删除（确认弹窗）、流量/到期信息、编辑（名称 / URL / 自动更新间隔，**分钟**为单位，0 = 关闭）
- 设置：顶部「系统代理 / TUN 模式」开关卡（TUN 行内联服务状态与“安装服务/卸载”按钮；开系统代理时刷新 WinINet 并广播 `WM_SETTINGCHANGE`）→ 基础（混合端口、允许局域网、TUN 栈与 `?` 说明浮层、系统代理绕过、去重节点分组）→ 性能（并发建连、GeoIP 快速匹配、关闭进程匹配、无 IPv6 时关闭 IPv6、精简内核日志；每行标签下方一行小字说明）→ 启动（开机自启、静默启动）→ 其他（语言、数据目录、核心版本 + 检查/下载/安装更新、GeoIP 数据 + 检查/更新、关于：三行显示 版本 + GPL-3.0-only、作者 PeerLessSoul、源码的可点击 GitHub 超链接）
- 界面语言：简体中文 / English（设置 → 其他 → 语言，切换立即生效）；语言文件为外部 JSON `data\language\zh-CN.json` / `en-US.json`（不嵌入 exe）；首次启动跟随系统 UI 语言；缺 key 回退中文
- 图标：「染色狐」应用图标 + 8 个托盘状态图标（系统代理 / TUN × 规则·全局·直连，另加未开启、仅 TUN 两态），托盘随状态变色
- 内核更新：GitHub Release 检查、8 线程并行下载、SHA-256 校验、解包安装并重启核心（TUN 运行中禁止安装）
- GeoIP 数据更新：MetaCubeX/meta-rules-dat（Country.mmdb / geoip.dat / geosite.dat）
- 版本徽章与程序自更新：启动约 9 秒后后台检查 GitHub Releases（CNKM/clash-verge-slim）；有新版本时侧栏版本号上方显示「有新版本 vX.Y.Z」（已是最新显示「已是最新」）；点击 → 确认框 → 8 线程 Range 并行下载 →「重启并更新」退出并由临时脚本全量覆盖程序目录后重启（保留 %APPDATA%\ClashVergeSlim 的订阅与设置）
- 启动提示：右下角自绘提示卡（图标 + 「Clash Verge Slim / 已经启动」，3.5 秒自动消失，点击显示主窗口）
- 静默启动（设置开关或 `--silent`）；标题栏图标；被截断文字悬停显示完整 tooltip
- 内置节点过滤：默认剔除“拉取于”前缀节点与 `8.8.8.8` 服务器节点（可在 settings.yaml 的 `node_filters` 配置）
- 托盘：显示主窗口、系统代理、TUN、模式切换、退出；关闭按钮隐藏到托盘，托盘“退出”才真正退出并关闭系统代理
- 单实例窗口、无边框自绘、窗口尺寸/位置记忆、DPI 感知；标题栏只有「最小化 + 关闭」（不支持最大化，可拖四边缩放）

## 安装与使用

1. 解压 `clash-verge-slim-v0.1.1-win64.zip` 到任意目录（确保 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe` 在同一目录）。
2. 运行 `ClashVergeSlim.exe`（可加 `--silent` 只显示托盘）。
3. 到「订阅」页导入订阅（URL 或本地 YAML 文件），等待拉取并设为当前。
4. 「代理」页选节点、测速；底部状态栏可切换模式。
5. 「设置」页顶部可开关系统代理与 TUN 模式；首次开 TUN 需先点 TUN 行右侧「安装服务」（管理员权限/UAC），装好后该按钮变为「卸载」。
6. 退出：右键托盘图标 → 退出。

## 已知限制

- TUN 真机已在沙箱验证：服务安装 → 开 TUN（服务拉起核心、创建 `Meta` 适配器）→ 关 TUN 回退；关闭 TUN 可能需 20–30 秒生效（期间后台任务队列可能被阻塞，待优化）。
- 开 TUN 后若所选节点不可达会断网（流量全部走代理），属订阅/节点问题。
- 不包含：脚本/合并/连接页/规则页/日志页/WebDAV/主题/UWP/Tailscale/全局热键（按裁剪范围移除）。
- 真实订阅链接属敏感信息，不在本发布包与仓库中。
- 人工交互项（托盘菜单、拖动缩放、确认弹窗、文件选择、关闭到托盘/托盘退出、提示卡点击）未做自动化，需人工使用确认。

## 构建与校验

- 回归：C01 115/115、C02 36/36、B01 通过、S01 17/17、T01 21/21 全过（debug 构建，版本 0.1.1）。
- 沙箱核验性能：`runtime.yaml` 含 `tcp-concurrent: true` / `geodata-loader: standard` / `find-process-mode: off` / `log-level: warning`（核心日志无 unknown / invalid 报错）；设置页「性能」卡片 5 行开关（标签下方一行小字说明），点击开关即时写入 `settings.yaml` 并重载 `runtime.yaml`（`tcp-concurrent` true → false → true）；切节点后活动连接被断开（curl 退出、分组已切到新节点）。
- 实测（mihomo 直连对比，61 个请求）：`log-level: warning` 日志 4 行 / 400 B vs `info` 69 行 / 8,489 B；30×1MB 平均 0.022s vs 0.021s、30 次小请求 0.83s vs 0.82s（无退化）。
- 沙箱截图核对设置页「关于」区（简体中文 / English 两套）：只有 3 行（版本 + GPL-3.0-only、作者、源码链接），无引用资源块、无衍生字样；侧栏版本号 v0.1.1。
- 英文界面放大核对（设置页顶部卡 / 基础卡 / 其他卡、订阅页）：Install service、Check for updates、Import from file / URL 均在按钮内，无压字、无截断；Data directory 与路径间距正常。
- 沙箱核验标题栏：只有 最小化 + 关闭 两个按钮（无最大化）；双击标题栏与 `SC_MAXIMIZE` 后窗口矩形不变（1690×1126）。
- 自更新：启动约 9 秒后检查 GitHub Releases（v0.1.0 旧版可检测到本版 v0.1.1）；下载 / 校验 / 替换流程在 v0.1.0 已沙箱实测。
- release 构建 `build-release.cmd` + 打包 `packaging\stage-release.ps1`（zip 与 SHA-256 见下方）。
- 许可证：GPL-3.0-only（见 LICENSE）；第三方声明见 NOTICE；源码见仓库。

## 资产

- `clash-verge-slim-v0.1.1-win64.zip`（含 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe`、`LICENSE`、`NOTICE`、`README.md`、`RELEASE_NOTES.md`，以及 `data\` 下的 GeoIP 数据与 `data\language\` 语言文件）
- zip 的 SHA-256 与字节数见 GitHub Release 页面的资产说明（正文末尾）。

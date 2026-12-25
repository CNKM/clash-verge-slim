# Clash Verge Native v0.1.0 发布说明

## 这是什么

Clash Verge Native 是用 Windows 原生 C++ 重写的 Clash Verge 精简版：
- 界面：Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition 自绘，无 WebView、无第三方 UI 框架；
- 内核：复用 mihomo（`verge-mihomo.exe`，v1.19.36）；
- 服务：自写 `verge-svc.exe`（Windows 服务）负责 TUN；
- 定位：只保留代理与 TUN 核心功能，是 clash-verge-rev 的**非官方衍生**（GPL-3.0-only）。

## 包含功能

- 3 个页面：代理、订阅、设置（左侧栏可收窄，左下仅版本号）
- 底部状态栏：核心状态（运行中只显示绿点+「核心运行中」，未运行时出现「启动/重试」）、模式切换（规则/全局/直连）、当前订阅、当前节点（点击可跳转）、实时速率（定宽、↑ 橙 / ↓ 绿）、系统代理与 TUN 指示灯
- 代理：分组芯片条（支持彩色 emoji 分组名）、节点列表（选中/延迟/类型/单节点测速）、搜索过滤、测速当前组（8 线程并行，逐节点回写，列表按延迟升序实时重排）、滚动条可拖动、自动组不可手动切换提示、**去重节点分组**（把不重复的节点单独成组并排第一，选节点同步到其它可选择分组，可在设置页开关）
- 订阅：本地/URL 导入、更新、设为当前、删除（确认弹窗）、流量/到期信息、编辑（名称 / URL / 自动更新间隔，**分钟**为单位，0 = 关闭）
- 设置：顶部「系统代理 / TUN 模式」开关卡（TUN 行内联服务状态与“安装服务/卸载”按钮）→ 基础（混合端口、允许局域网、TUN 栈与 `?` 说明浮层、系统代理绕过、去重节点分组）→ 启动（开机自启、静默启动）→ 其他（数据目录、核心版本 + 检查/下载/安装更新、GeoIP 数据 + 检查/更新、关于）
- 内核更新：GitHub Release 检查、8 线程并行下载、SHA-256 校验、解包安装并重启核心（TUN 运行中禁止安装）
- GeoIP 数据更新：MetaCubeX/meta-rules-dat（Country.mmdb / geoip.dat / geosite.dat）
- 启动提示：右下角自绘提示卡（图标 + 「Clash Verge Native / 已经启动」，3.5 秒自动消失，点击显示主窗口）
- 静默启动（设置开关或 `--silent`）；标题栏图标；被截断文字悬停显示完整 tooltip
- 内置节点过滤：默认剔除“拉取于”前缀节点与 `8.8.8.8` 服务器节点（可在 settings.yaml 的 `node_filters` 配置）
- 托盘：显示主窗口、系统代理、TUN、模式切换、退出；关闭按钮隐藏到托盘，托盘“退出”才真正退出并关闭系统代理
- 单实例窗口、无边框自绘、窗口尺寸/位置记忆、DPI 感知

## 安装与使用

1. 解压 `clash-verge-native-v0.1.0-win64.zip` 到任意目录（确保 `ClashVergeNative.exe`、`verge-mihomo.exe`、`verge-svc.exe` 在同一目录）。
2. 运行 `ClashVergeNative.exe`（可加 `--silent` 只显示托盘）。
3. 到「订阅」页导入订阅（URL 或本地 YAML 文件），等待拉取并设为当前。
4. 「代理」页选节点、测速；底部状态栏可切换模式。
5. 「设置」页顶部可开关系统代理与 TUN 模式；首次开 TUN 需先点 TUN 行右侧「安装服务」（管理员权限/UAC），装好后该按钮变为「卸载」。
6. 退出：右键托盘图标 → 退出。

## 已知限制

- TUN 真机已在沙箱验证：服务安装 → 开 TUN（服务拉起核心、创建 `Meta` 适配器）→ 关 TUN 回退；关闭 TUN 可能需 20–30 秒生效（期间后台任务队列可能被阻塞，待优化）。
- 开 TUN 后若所选节点不可达会断网（流量全部走代理），属订阅/节点问题。
- 不包含：脚本/合并/连接页/规则页/日志页/WebDAV/自动更新器/多语言/主题/UWP/Tailscale/全局热键（按裁剪范围移除）。
- 真实订阅链接属敏感信息，不在本发布包与仓库中。
- 人工交互项（托盘菜单、拖动缩放、确认弹窗、文件选择、关闭到托盘/托盘退出、提示卡点击）未做自动化，需人工使用确认。

## 构建与校验

- 回归：C01 115/115、C02 36/36、B01 通过、S01 17/17、T01 21/21 全过（debug 构建）。
- 沙箱实测（端口 17898/19098）：去重选节点同步（11 个分组同步到所选节点）、系统代理开关与退出恢复、自动更新分钟数编辑落盘、优雅退出无残留进程/端口。
- release 构建 `build-release.cmd` + 打包 `packaging\stage-release.ps1`（zip 与 SHA-256 见下方）。
- 许可证：GPL-3.0-only（见 LICENSE）；第三方声明见 NOTICE；源码见仓库。

## 资产

- `clash-verge-native-v0.1.0-win64.zip`（含 ClashVergeNative.exe、verge-mihomo.exe、verge-svc.exe、LICENSE、NOTICE、README.md、RELEASE_NOTES.md 与 data\ 下的 GeoIP 数据）
- zip 的 SHA-256 见 GitHub Release 页面的资产说明（下方）。

**zip SHA-256**：`29D12F27DF7C6BA370EF45E9E6109FEC955C85758C932FEF35D66AA14B3489C7`（40106625 字节）

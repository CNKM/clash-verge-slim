# Clash Verge Slim v0.1.4 发布说明

## 这是什么

Clash Verge Slim 是用 Windows 原生 C++ 重写的 Clash Verge 精简版：
- 界面：Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition 自绘，无 WebView、无第三方 UI 框架；
- 内核：复用 mihomo（`verge-mihomo.exe`，v1.19.36）；
- 服务：自写 `verge-svc.exe`（Windows 服务）负责 TUN；
- 定位：只保留代理与 TUN 核心功能，是 clash-verge-rev 的**非官方衍生**（GPL-3.0-only）；作者 **PeerLessSoul**。

## 本版变更（v0.1.3 → v0.1.4）

- **安全：TUN 服务只运行管理员批准过的核心**（不再允许客户端指定任意可执行文件）：
  - `verge-svc --install`（提权）时把同目录 `verge-mihomo.exe` 的 SHA-256 写入 `HKLM\SOFTWARE\ClashVergeSlim\CoreSha256`；新增 `verge-svc --install-core <路径>`，只更新该哈希（不复制核心文件）。
  - 服务模式 `stage` 校验核心哈希（打开文件只共享读并保持句柄到核心停止，防止校验后被调包），哈希不符即拒绝；`runtime.yaml` 复制到受保护目录 `%ProgramData%\ClashVergeSlim\core\`（SYSTEM / Administrators 可写、Users 只读、关继承），mihomo 的 `-d` 固定为 `core\data\`，GeoIP 数据用同盘硬链接（跨盘才复制）；`--uninstall` 一并清理。
  - 设置页「安装更新」替换完核心后、以及程序自更新（发布包自带核心）时，各多一次 UAC 批准新核心哈希；取消则提示 / 中止更新。
- **安全：服务停止竞态**：`RequestStop` 唤醒 `ConnectNamedPipe` 并对 IPC 线程 `CancelSynchronousIo` 打断阻塞读；`ServiceMain` 先 join IPC 线程再停止核心 / 销毁对象。
- **订阅更新 / URL 导入不再卡住控制器线程**：`httpGet` 移到独立线程（自动更新超时 30 s → 15 s），结果 Post 回 worker 再校验 / 落盘 / 重载；订阅更新期间 TUN / 系统代理开关也能立刻执行。
- **输入框粘贴不再误删选区**：先过滤要插入的内容，为空就不动选区；按「现有长度 − 选区长度 + 插入长度 ≤ 上限」截断后再替换。
- **端口输入框**：只收数字（键入与粘贴都过滤）；提交时要求整串都是数字（`7897x` 之类拒绝）、不溢出且在 1–65535。
- **订阅下载错误处理**：`WinHttpQueryDataAvailable` / `WinHttpReadData` 失败时返回错误（`ok=false`），不再把截断内容当成功。
- **程序自更新脚本加固**：备份旧 `ClashVergeSlim.exe` → 复制（重试耗尽记失败）→ 校验新 exe 的 FileVersion 等于目标版本 → 启动后 2.5 秒仍在运行才算成功；任一步失败还原备份并启动旧版；日志写到 `<数据目录>\logs\app-update.log`。
- 新增文案 key `notice.svc_core_not_approved`（中英各 267 → 268 条）；服务与程序链接 `bcrypt.lib`。
- 版本号 0.1.3 → 0.1.4（程序、服务、文件版本与清单）。

## 包含功能

- 3 个页面：代理、订阅、设置（左侧栏 140 设计宽，左下仅居中版本号）
- 底部状态栏：核心状态（运行中只显示绿点+「核心运行中」，未运行时出现「启动/重试」）、模式切换（规则/全局/直连，绿/蓝/紫三色）、当前订阅、当前节点（点击可跳转）、实时速率（定宽、↑ 橙 / ↓ 绿）、系统代理与 TUN 指示灯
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

1. 解压 `clash-verge-slim-v0.1.4-win64.zip` 到任意目录（确保 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe` 在同一目录）。
2. 运行 `ClashVergeSlim.exe`（可加 `--silent` 只显示托盘）。
3. 到「订阅」页导入订阅（URL 或本地 YAML 文件），等待拉取并设为当前。
4. 「代理」页选节点、测速；底部状态栏可切换模式。
5. 「设置」页顶部可开关系统代理与 TUN 模式；首次开 TUN 需先点 TUN 行右侧「安装服务」（管理员权限/UAC），装好后该按钮变为「卸载」。
6. 退出：右键托盘图标 → 退出。

## 已知限制

- TUN 服务现在只运行管理员批准过的核心：安装服务、核心更新、程序自更新时各会弹一次 UAC；取消后 TUN 会拒绝启动（重新安装服务或 `verge-svc.exe --install-core <核心路径>` 可重新批准）。
- TUN 真机此前已在沙箱验证；本版对服务端做了核心哈希校验、受保护目录与停止竞态修复，但本版未重开 TUN 真机复测（需管理员权限，且开 TUN 会影响本机网络）。
- 开 TUN 后若所选节点不可达会断网（流量全部走代理），属订阅/节点问题。
- 不包含：脚本/合并/连接页/规则页/日志页/WebDAV/主题/UWP/Tailscale/全局热键（按裁剪范围移除）。
- 真实订阅链接属敏感信息，不在本发布包与仓库中。
- 人工交互项（托盘菜单、输入框拖拉选字、拖动缩放、确认弹窗、文件选择、关闭到托盘/托盘退出、提示卡点击、UAC 批准）未做自动化，由人工实测确认。

## 构建与校验

- 回归：C01 115/115、C02 36/36、B01 通过、S01 17/17、T01 21/21、S02 15/15（服务安全：哈希不符拒绝、未批准拒绝、批准核心 stage/start/stop、runtime.yaml 复制、GeoIP 硬链接、阻塞在 ConnectNamedPipe / ReadFile 时 3 秒内停止）全过（debug 构建，版本 0.1.4）。
- 自更新脚本沙箱验证：版本不符回滚、成功保留新版、启动后立即退出回滚三条分支日志正确（`data\logs\app-update.log`）。
- release 构建 `build-release.cmd` + 打包 `packaging\stage-release.ps1`（zip 与 SHA-256 见下方）。
- 许可证：GPL-3.0-only（见 LICENSE）；第三方声明见 NOTICE；源码见仓库。

## 资产

- `clash-verge-slim-v0.1.4-win64.zip`（含 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe`、`LICENSE`、`NOTICE`、`README.md`、`RELEASE_NOTES.md`，以及 `data\` 下的 GeoIP 数据与 `data\language\` 语言文件）
- zip 的 SHA-256 与字节数见 GitHub Release 页面的资产说明（正文末尾）。

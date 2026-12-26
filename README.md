# Clash Verge Slim

**简体中文** | [English](README.en.md)

> 别的客户端在开功能发布会。我们只修一条路：能上外网，马上，别废话。

> **非官方衍生**：基于 [clash-verge-rev](https://github.com/clash-verge-rev/clash-verge-rev)（GPL-3.0-only）的产品思路与界面信息架构重写，与上游作者、mihomo 项目及其维护者没有任何关联、合作或背书关系。
>
> 作者：**PeerLessSoul** · 仓库：<https://github.com/CNKM/clash-verge-slim> · 发布页：<https://github.com/CNKM/clash-verge-slim/releases>

## 为什么做这个

因为受够了。

现在的代理客户端一个比一个胖：WebView 塞进来了，前端框架塞进来了，脚本引擎、规则编辑器、连接监控、日志中心、主题、插件、WebDAV、云同步挨个往里塞。打开一个客户端像开机房——浏览器内核先热身，前端框架再加载，插件挨个报到；等界面终于肯露面，我泡面都吃完了。点一下卡一下，切个节点像在求它。明明只是想上个外网，却要先学会一套脚本语言、三张规则表和一百个我永远不会点的开关。

我要的东西从头到尾只有一样：**一个代理**。

导入订阅、选个节点、开系统代理或 TUN、走人。就这么简单。要快。

所以我用原生 C++ 从零写了这个：Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition 直接画界面——**没有 WebView，没有浏览器内核，没有 Node，没有第三方 UI 框架**。主程序约 1.4 MB（release 构建；内核是 mihomo 官方二进制，约 64 MB，那不是我们写的代码）。三页：**代理 / 订阅 / 设置**，外加一条状态栏。没了。

如果你想要的是连接树、脚本引擎、规则链、主题商店和插件市场——出门右转，别的客户端很适合你，还附赠一百个开关等你慢慢研究。

如果你只是想要一个不挡路的代理：进来坐。

### 只做 Windows，别问跨平台

Windows 原生，就这一句：Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition，只给 Windows 10/11 x64 写。

什么狗屁跨平台，老子就是一个平台写一个。真到了非在 Linux 上用不可的那天，我会再写一个原生的 Linux 版——而不是把同一坨网页壳搬到三个系统上各卡一遍。

当然，有 AI 才敢这么狂。

## 有什么 / 没有什么

| 有 | 没有 |
| --- | --- |
| 代理页：分组、选节点、搜索、测速 | WebView / Tauri / Electron / React |
| 订阅页：URL / 本地 YAML 导入、自动更新、编辑 | 脚本、合并、覆写规则链 |
| 设置页：系统代理、TUN、端口、自启、语言、内核与 GeoIP 更新 | 连接页、规则页、日志页 |
| 底部状态栏：核心状态、模式、当前订阅 / 节点、实时速率、指示灯 | WebDAV、云同步、主题、插件 |
| 托盘图标随状态变色、系统代理 / TUN 一键开关 | UWP loopback、Tailscale、全局热键 |
| Windows 10/11 x64 原生（Win32 + D3D11 + D2D + DirectWrite） | 跨平台、Linux / macOS 版 |

别的客户端在开功能发布会，我们只开代理开关。

![Clash Verge Slim 主界面：代理页](docs/screenshots/main.png)

## 功能特性

### 代理
- 分组芯片条：按订阅 `proxy-groups` 顺序排列（内置 `GLOBAL` 排最后），支持彩色 emoji 分组名
- **去重节点分组**：把订阅里不重复的节点单独成组并排在第一位；在该组选节点会同步到其它可选择分组（跳过 DIRECT / REJECT 打头的组、自动组与 GLOBAL）；设置页可开关
- 节点列表：选中标记、类型、延迟、单节点测速；整行悬停手型光标
- 搜索节点（关键字过滤）
- **测速当前组**：8 线程并行、逐节点回写延迟，列表按延迟升序实时重排；测试期间按钮显示「正在测试…」且不可点，完成提示 5 秒后自动消失
- 自动选择组（url-test 等）不可手动切换，点击给出提示
- 三页滚动条均支持鼠标拖动

### 订阅
- 从 URL 导入 / 从本地文件导入（Clash YAML）
- 订阅卡：当前 / 远程·本地 / 自动更新徽章、流量（已用 / 总量）、到期时间、导入与更新时间；按钮「更新 / 编辑 / 删除 / 设为当前」
- 编辑弹窗：名称、订阅链接、自动更新间隔（**分钟**，默认 1440，0 = 关闭）与订阅 YAML 内容；当前订阅内容保存后自动重载核心
- 订阅更新不再用响应头 `profile-update-interval` 覆盖用户手动设置的间隔（仅首次导入采用响应头）
- 内置节点过滤：默认剔除名称以「拉取于」开头的节点与 `8.8.8.8` 服务器节点（可在 `settings.yaml` 的 `node_filters` 配置）

![订阅页](docs/screenshots/profiles.png)

### 设置
- 顶部「系统代理 / TUN 模式」开关卡；TUN 行内联服务状态与「安装服务 / 卸载」按钮
- **基础**：混合端口（1–65535）、允许局域网连接、TUN 栈（系统 / gVisor / 混合，带 `?` 说明浮层）、系统代理绕过（带 `?` 说明浮层）、去重节点分组
- **启动**：开机自启、静默启动
- **其他**：语言（简体中文 / English）、数据目录（打开）、核心版本（检查更新 / 下载更新 / 安装并重启核心）、GeoIP 数据（检查 / 更新数据）、**关于**（多行：版本与衍生声明、作者 `PeerLessSoul`、源码与引用资源的可点击 GitHub 超链接）

![设置页](docs/screenshots/settings.png)

### 底部状态栏
- 核心状态：运行中只显示绿点 +「核心运行中」；未运行 / 启动中 / 失败时显示「启动 / 启动中… / 重试」，不显示停止按钮、不显示控制器端口
- 模式切换：规则 / 全局 / 直连
- 当前订阅、当前节点（点击跳转到代理页）
- 实时速率：定宽区域，↑ 橙 `#F2994A` / ↓ 绿 `#2FD48A`，未运行时灰色「—」
- 系统代理 / TUN 状态指示灯（红 / 绿圆点）

### 内核与数据更新
- **内核更新**：`MetaCubeX/mihomo` 的 GitHub Release（Windows amd64 v2 资产 `mihomo-windows-amd64-v2-<tag>.zip`）→ 8 线程 Range 并行下载、SHA-256 校验、`tar` 解包、`-v` 校验版本 → 替换内核并重启核心；TUN 开启中禁止安装
- **GeoIP 数据更新**：`MetaCubeX/meta-rules-dat` 的 Release 资产 `geoip.dat` / `geosite.dat` / `geoip.metadb`（落盘为 `Country.mmdb`）
- 首次启动若数据目录缺少 GeoIP 数据：从程序目录 `data\` 或本机 Clash Verge（Rev）数据目录复制，避免 mihomo 首次启动自行去 GitHub 下载卡住
- 内核更新、GeoIP 数据更新、程序自身更新共用同一套实现：`FetchLatestRelease` 查 `releases/latest`（先走内核混合端口代理，失败回退直连）+ 各目标资产选择器；`DownloadReleaseAsset` 8 连接 Range 并行下载（文件小于 4 MB 或并行失败时回退单连接流式）

### 版本徽章与自动更新
- 启动约 9 秒后**后台线程**检查 GitHub Releases（`CNKM/clash-verge-slim` 的 latest），不影响界面操作；检查失败静默、不显示徽章
- 侧栏左下角版本号上方显示**版本徽章**：`有新版本 vX.Y.Z`（高亮）→ 点击弹确认框「发现新版本 vX.Y.Z，是否现在下载并更新？」→「下载并更新」→ `下载中 N%` → `重启并更新` → 点击后 `正在更新…`
- 下载：发布包 `clash-verge-slim-v<X.Y.Z>-win64.zip` 落到 `<数据目录>\app-update\`，8 线程 Range 并行、显示进度；失败显示 `更新失败`，点击可重试
- 安装：解压到 `<数据目录>\app-update\extract-<版本>` 并校验 `ClashVergeSlim.exe` → 程序退出 → 临时 PowerShell 脚本等待进程退出后把发布包**全量覆盖程序目录**（`ClashVergeSlim.exe`、`verge-svc.exe`、`verge-mihomo.exe`、`data\language`、`data\geo` 等）→ 重新启动程序
- **不动** `%APPDATA%\ClashVergeSlim` 里的订阅与设置；`已是最新` 徽章点击打开 Release 页面

### 界面语言（简体中文 / English）
- 设置 → 其他 → **语言**：`简体中文 | English`，切换**立即生效**并写入 `settings.yaml` 的 `language`
- 语言文件是**外部 JSON**，不嵌入 exe：`<数据目录>\language\zh-CN.json` 与 `en-US.json`（发布包与 `build\data\language` 自带）
- 首次启动（`language` 为空）**跟随系统** UI 语言：中文系统 → `zh-CN`，否则 `en-US`
- 缺 key 时依次回退：当前语言 → 中文 → key 本身；新增语言只需复制 `en-US.json` 为 `<lang>.json` 并翻译

英文界面截图见 [`docs/screenshots/en/`](docs/screenshots/en/)。

### 托盘与图标
- 托盘菜单：显示主窗口、系统代理、TUN 模式、模式（规则 / 全局 / 直连）、退出
- 关闭按钮隐藏到托盘；托盘「退出」才停止核心、恢复系统代理、关闭 TUN 并退出
- 启动提示：右下角自绘提示卡（图标 +「Clash Verge Slim / 已经启动」，3.5 秒自动消失，点击显示主窗口）
- 单实例运行；无边框自绘窗口；窗口位置 / 大小记忆；DPI 感知
- 图标「染色狐」：同一只白狐按状态整狐染色，托盘随 系统代理 / TUN × 规则·全局·直连 变色，另有未开启与仅 TUN 两态；应用图标（标题栏 / 任务栏 / 提示卡）为 `#9B8CFF` 款

![图标与托盘状态](docs/icons.png)

| 状态 | 颜色 | 状态 | 颜色 |
| --- | --- | --- | --- |
| 未开启（系统代理与 TUN 都关） | 灰 `#94A3B8` | TUN · 规则 | 黄 `#F0C24B` |
| 系统代理 · 规则 | 绿 `#2FD48A` | TUN · 全局 | 橙 `#FB923C` |
| 系统代理 · 全局 | 蓝 `#4C8DFF` | TUN · 直连 | 红 `#FF5E7D` |
| 系统代理 · 直连 | 紫 `#9B8CFF` | 仅 TUN 服务（系统代理关、TUN 开） | 青 `#22D3EE` |

## 下载与运行

1. 到 [Releases](https://github.com/CNKM/clash-verge-slim/releases) 下载 `clash-verge-slim-v<version>-win64.zip`（`<version>` 取自 `res\app.rc` 的 ProductVersion），解压到任意目录（确保 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe` 在同一目录，`data\` 随之保留）。
2. 运行 `ClashVergeSlim.exe`（可加 `--silent` 只驻留托盘）。
3. 「订阅」页导入订阅（URL 或本地 YAML），等待拉取并设为当前。
4. 「代理」页选节点、测速；底部状态栏可切换模式。
5. 「设置」页顶部可开关系统代理与 TUN 模式；首次开 TUN 需先点 TUN 行右侧「安装服务」（需要管理员权限 / UAC），装好后按钮变为「卸载」。
6. 退出：右键托盘图标 → 退出。

命令行参数：

```
ClashVergeSlim.exe                                  # 正常启动
ClashVergeSlim.exe --silent                         # 只显示托盘
ClashVergeSlim.exe --selftest --out <目录>          # 离屏渲染 selftest.png + selftest.log
ClashVergeSlim.exe --uitest --out <目录>            # 依次截三页 uitest-0..2.png + uitest.png + uitest.log
```

- 默认端口：mixed-port `7897`，controller `127.0.0.1:19097`（可在 `settings.yaml` 修改）
- 环境变量：`CVS_APP_DIR` 覆盖数据目录（测试沙箱用）、`CVS_CORE_PATH` 覆盖内核路径
- 数据目录：`%APPDATA%\ClashVergeSlim`
- TUN 服务：Windows 服务 `Clash Verge Slim Service`（`verge-svc.exe`），注册表 `HKLM\SOFTWARE\ClashVergeSlim`，命名管道 `\\.\pipe\clash-verge-slim-svc`

## 数据位置

| 内容 | 位置 |
| --- | --- |
| 设置（`settings.yaml`） | `%APPDATA%\ClashVergeSlim` |
| 订阅（`profiles.yaml` + `profiles\*.yaml`） | `%APPDATA%\ClashVergeSlim` |
| 运行配置（`runtime.yaml`） | `%APPDATA%\ClashVergeSlim` |
| 语言文件（`language\zh-CN.json` / `en-US.json`） | `%APPDATA%\ClashVergeSlim\language`；发布包默认带在 `data\language` |
| GeoIP 数据（`Country.mmdb` / `geoip.dat` / `geosite.dat` / `ASN.mmdb`） | `%APPDATA%\ClashVergeSlim`（首次从 `<程序目录>\data` 复制） |
| 日志（`logs\`） | `%APPDATA%\ClashVergeSlim` |
| 内核 | `<程序目录>\verge-mihomo.exe` |
| TUN 服务 | Windows 服务 `Clash Verge Slim Service` + `HKLM\SOFTWARE\ClashVergeSlim` |

## 构建

需要 MSVC（VS 18 BuildTools / Enterprise，`vcvars64.bat`），在项目根目录：

```
build.cmd            # debug 构建（默认，日常运行的构建）
build-release.cmd    # release 构建（/O2 /MT /GL /LTCG）
build-service.cmd    # 单独构建 verge-svc.exe（debug）
```

产物：`build\ClashVergeSlim.exe`、`build\verge-svc.exe`（release 在 `build\release\`）。`build\verge-mihomo.exe` 为 mihomo 官方 Windows amd64 二进制（v1.19.36），放在 exe 同目录。打包发布用 `packaging\stage-release.ps1`（可加 `-SkipBuild`），GitHub 发布用 `packaging\publish-github.ps1`。

仓库根的 `.gitignore` 已忽略 `build\`、`dist\`、`resources\bin\`、`resources\geo\`、日志与 IDE 文件。`verge-mihomo.exe` 与 GeoIP 数据体积较大、不进仓库：自行构建时把官方二进制放到 `resources\bin\verge-mihomo.exe`、GeoIP 数据放到 `resources\geo\`（`build.cmd` 会自动复制到 `build\`）。发布脚本 `publish-github.ps1` 走 GitHub REST API（`-ReplaceExisting` 可更新已有 Release 的正文并替换同名资产）。

## 测试

```
tests\C01\run_tests.cmd        # 配置 / 订阅 / 过滤 / 运行配置（115 PASS）
tests\C02\build_test.cmd       # mihomo 控制、核心进程、系统代理、自启（36 PASS）
tests\S01\run_test.cmd         # TUN 服务端（17 PASS）
tests\B01\run-selftest.cmd     # 壳 --selftest
tests\T01\run_e2e.cmd          # 端到端（沙箱 17897/19097，21 PASS）
```

## 项目结构

```
build.cmd / build-release.cmd / build-service.cmd   构建脚本（cl 直接编译到 build\）
.gitignore           忽略构建产物、本地临时、IDE 文件与第三方大二进制
resources\bin\        mihomo 官方 Windows amd64 二进制（不进仓库，随 Release 提供）
resources\geo\        GeoIP / GeoSite 数据（不进仓库，随 Release 提供）
res\                 图标（app.ico + 8 个托盘状态 ico）/ manifest / 版本信息
data\language\       界面语言文件（zh-CN.json / en-US.json，外部 JSON）
src\render\          D3D11 + D2D1.1 + DirectWrite + DirectComposition 渲染与离屏截图
src\platform\        路径、数据目录、单实例、窗口过程、权限查询
src\core\            配置 / 订阅 / 节点过滤 / 运行配置；i18n；mihomo 控制 / 核心进程 / 系统代理 / 自启；AppController（更新流程拆在 app_controller_update.cpp）
src\ui\main\         WinMain、主窗口、托盘、页面调度、--selftest / --uitest
src\ui\widgets\      自绘控件与绘制助手
src\ui\pages\        三页实现（代理 / 订阅 / 设置）与共享控件助手
src\service\         verge-svc.exe（TUN 服务）
packaging\           发布打包与 GitHub REST 发布脚本
docs\                发布说明、界面截图（docs\screenshots）、图标状态总览
tests\               测试脚本与报告
CHANGELOG.md         更新记录
```

## 关于（设置 → 关于）与引用资源

设置 → 其他 →「关于」为多行显示（链接为强调色 + 下划线，悬停高亮并显示手型光标，点击用默认浏览器打开；`<version>` 为当前构建版本，取自 `res\app.rc`）：

```
Clash Verge Slim <version> · 基于 clash-verge-rev 的非官方衍生 · GPL-3.0-only
作者：PeerLessSoul
源码：https://github.com/CNKM/clash-verge-slim
引用资源（点击链接打开对应仓库）
· clash-verge-rev — 上游衍生来源 · GPL-3.0-only
  https://github.com/clash-verge-rev/clash-verge-rev
· mihomo — 代理 / TUN 内核 · GPL-3.0 · 随发布附带未修改的官方 Windows amd64 二进制
  https://github.com/MetaCubeX/mihomo
· meta-rules-dat — GeoIP 数据（geoip.dat / geosite.dat / geoip.metadb）· GPL-3.0
  https://github.com/MetaCubeX/meta-rules-dat
· yaml-cpp 0.8.0 — YAML 读写 · MIT；nlohmann/json 3.12.0 — JSON 编解码 · MIT
  https://github.com/jbeder/yaml-cpp · https://github.com/nlohmann/json
```

![设置页「关于」区（简体中文）](docs/screenshots/settings-about.png)

英文界面：[docs/screenshots/en/settings-about.png](docs/screenshots/en/settings-about.png)。

引用资源明细：

| 资源 | 地址 | 许可 | 用途 |
| --- | --- | --- | --- |
| clash-verge-rev | <https://github.com/clash-verge-rev/clash-verge-rev> | GPL-3.0-only | 上游衍生来源：产品思路与界面信息架构 |
| mihomo（Clash.Meta） | <https://github.com/MetaCubeX/mihomo> | GPL-3.0 | 代理 / TUN 内核，随发布附带未修改的官方 Windows amd64 二进制（重命名为 `verge-mihomo.exe`，v1.19.36） |
| meta-rules-dat | <https://github.com/MetaCubeX/meta-rules-dat> | GPL-3.0 | GeoIP 数据（`geoip.dat` / `geosite.dat` / `geoip.metadb`） |
| yaml-cpp 0.8.0 | <https://github.com/jbeder/yaml-cpp> | MIT | 静态链接，YAML 读写 |
| nlohmann/json 3.12.0 | <https://github.com/nlohmann/json> | MIT | 头文件内联，控制接口与命名管道 JSON 编解码 |

本项目地址：**<https://github.com/CNKM/clash-verge-slim>**（源码、Issue、Releases），作者 **PeerLessSoul**；完整第三方声明见 `NOTICE`。

## 许可

- 本项目：**GPL-3.0-only**，见 [`LICENSE`](LICENSE)
- 非官方衍生：与 clash-verge-rev 作者、mihomo 项目及其维护者无关联
- 完整第三方组件与来源说明见 [`NOTICE`](NOTICE)

## 更新记录

见 [CHANGELOG.md](CHANGELOG.md)。

## 已知限制（丑话说在前）

- 关闭 TUN 可能需要 20–30 秒生效（期间后台任务队列可能被阻塞，待优化）
- 开启 TUN 后若所选节点不可达会断网（流量全部走代理），属订阅 / 节点问题
- 不包含：WebView / Tauri / React、脚本、合并、连接页、规则页、日志页、WebDAV、主题、UWP loopback、Tailscale、全局热键——不是漏了，是不做
- 只有 Windows 10/11 x64：没有跨平台版；哪天真要 Linux，会另写一个原生 Linux 版
- 程序自更新要求 Release 资产命名为 `clash-verge-slim-v<X.Y.Z>-win64.zip`（仓库无 Release 或资产名不符时：检查静默失败、不显示徽章 / 更新失败）

## 致谢

- [clash-verge-rev](https://github.com/clash-verge-rev/clash-verge-rev)：产品思路与界面信息架构
- [mihomo](https://github.com/MetaCubeX/mihomo)：代理与 TUN 内核
- [meta-rules-dat](https://github.com/MetaCubeX/meta-rules-dat)：GeoIP / GeoSite 数据
- [yaml-cpp](https://github.com/jbeder/yaml-cpp)、[nlohmann/json](https://github.com/nlohmann/json)：开源库

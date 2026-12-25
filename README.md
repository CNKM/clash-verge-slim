# Clash Verge Native

Windows 原生 C++（Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition）重写的精简版 Clash Verge。
**非官方衍生**：基于 [clash-verge-rev](https://github.com/clash-verge-rev/clash-verge-rev)（GPL-3.0-only），只保留代理与 TUN 核心功能。

## 定位

- 内核：复用 mihomo 二进制（`verge-mihomo.exe`）负责代理 / TUN / 协议 / 规则；
- 外壳：C++ 自绘无边框窗口（零 UI 第三方库），自带托盘、订阅管理、节点过滤、系统代理、TUN 服务管理；
- 只保留 **代理 / 订阅 / 设置** 3 页 + 底部状态栏（核心启停、模式切换、当前订阅/节点、速率、系统代理与 TUN 状态）+ 系统代理 + TUN + 托盘 + 订阅更新 + 选节点/测速 + 自启 + 内置节点过滤；
- 不包含：WebView / Tauri / React、脚本、合并、连接页、规则页、日志页、WebDAV、自动更新器、多语言、主题、UWP loopback、Tailscale、全局热键。

## 当前状态

- Wave 1（壳、配置、内核、服务、设计）与 Wave 2（AppController、UI、主窗集成、端到端测试、打包脚本）已完成；随后按反馈改为 **代理 / 订阅 / 设置 三页 + 底部状态栏**，并完成设置页重组（系统代理/TUN 开关置顶、TUN 行内联服务状态与安装/卸载、TUN 栈 `?` 说明浮层）；
- 测速：测速当前组为 8 线程并行，逐节点回写延迟，节点列表按延迟升序实时重排；测试期间按钮显示“正在测试…”且不可点；完成提示只在代理页显示并在 5 秒后自动消失；
- 三页滚动条均支持鼠标拖动；
- 组别芯片按订阅 `proxy-groups` 顺序排列（内置 GLOBAL 排最后）；节点整行悬停显示手型光标；状态栏「系统代理 / TUN」为红/绿圆点指示灯；通知默认 5 秒自动消失（切换节点也有提示）；订阅卡「编辑」可改名称、URL 与订阅 YAML 内容（当前订阅内容保存后自动重载核心）；设置页「系统代理绕过」带 `?` 说明浮层；
- 2026-12-26 凌晨补丁（v0.1.0 发布前）：彩色 emoji 分组/节点名；**去重节点分组**（设置页开关，不重复节点单独成组排第一，选节点同步其它可选择分组）；自动更新间隔改为**分钟**（默认 1440，编辑弹窗可改，0 = 关闭；订阅更新不再覆盖用户设置）；**内核更新**（检查/8 线程并行下载/校验/安装并重启核心）；**GeoIP 数据更新**；右下角自绘启动提示卡；静默启动；标题栏图标；截断文字悬停 tooltip；状态栏运行中不显示「停止」按钮、不显示控制器端口、速率区定宽 + 彩色箭头；图标按上游 icon.png 放大 1.25 重取全 PNG 尺寸；内核升至 mihomo v1.19.36；修复若干代理逻辑 BUG（详见 CHANGELOG）；
- `tests\T01\run_e2e.cmd`：21/21 PASS（三页 `--uitest` 截图、`--selftest`、节点过滤、端口释放、无残留进程）；C01 115/115、C02 36/36、S01 17/17、B01 通过；
- TUN 真机：服务安装（管理员）→ 设置页开 TUN → 服务拉起核心并创建 TUN 适配器（`Meta` / Meta Tunnel）→ 关 TUN 回退，已实测跑通（详见 `tests\T03\REPORT.md`）；沙箱订阅节点不可达，开 TUN 后出口不通属订阅问题；关闭 TUN 慢 20–30 秒（待优化）；
- 发布：v0.1.0（release 构建 + zip + GitHub 仓库/源码 + Release 资产）。

## 构建

需要 MSVC（VS 18 BuildTools/Enterprise，`vcvars64.bat`），在项目根目录：

```
build.cmd            # debug 构建（默认，唯一应日常运行的构建）
build-release.cmd    # release 构建（仅在用户明确要求“发布”时运行）
build-service.cmd    # 单独构建 verge-svc.exe（debug）
```

产物：`build\ClashVergeNative.exe`、`build\verge-svc.exe`（release 在 `build\release\`）。
`build\verge-mihomo.exe` 为 mihomo 官方 Windows amd64 二进制（v1.19.36），放在 exe 同目录。

## 运行

```
build\ClashVergeNative.exe
build\ClashVergeNative.exe --silent                   # 启动只显示托盘
build\ClashVergeNative.exe --selftest --out <目录>    # 离屏渲染截图 selftest.png + selftest.log
build\ClashVergeNative.exe --uitest --out <目录>      # 依次截三页 uitest-0..2.png + uitest.png + uitest.log
```

- 数据目录：`%APPDATA%\ClashVergeNative`（可用 `CVN_APP_DIR` 覆盖，测试沙箱用）；
- 默认端口：mixed-port `7897`，controller `127.0.0.1:19097`（可在 settings.yaml 修改）；
- 内核路径：`<exe 目录>\verge-mihomo.exe`（可用 `CVN_CORE_PATH` 覆盖）；
- 关闭按钮隐藏到托盘；托盘“退出”才停止核心、恢复系统代理、关闭 TUN 并退出。

## 测试

```
tests\C01\run_tests.cmd        # 配置/订阅/过滤/运行配置（115 PASS）
tests\C02\build_test.cmd       # mihomo 控制、核心进程、系统代理、自启（36 PASS）
tests\S01\run_test.cmd         # 服务端（17/17 PASS）
tests\B01\run-selftest.cmd     # 壳 --selftest
tests\T01\run_e2e.cmd          # 端到端（沙箱 17897/19097，21/21 PASS）
```

## 目录结构

```
build.cmd / build-release.cmd / build-service.cmd   构建脚本（cl 直接编译到 build\）
res\                 图标 / manifest / 版本信息
src\render\          D3D11 + D2D1.1 + DirectWrite + DirectComposition 渲染与离屏截图
src\platform\        路径、数据目录、单实例、窗口过程、权限查询
src\core\            配置/订阅/节点过滤/运行配置（C01）；mihomo 控制/核心进程/系统代理/自启（C02）；AppController/服务客户端
src\ui\main\         WinMain、主窗口、托盘、页面调度、--selftest/--uitest
src\ui\widgets\      自绘控件与绘制助手
src\ui\pages\        三页实现（代理/订阅/设置）与共享控件助手
src\service\         verge-svc.exe（TUN 服务，S01）
packaging\           发布打包与 GitHub REST 发布脚本
docs\                发布说明
tests\               测试脚本与报告
agents\              开发过程中的角色 prompt / 输入 / 输出 / 报告
```

## 许可与来源

- 本项目：GPL-3.0-only，见 `LICENSE`；
- 衍生自 [clash-verge-rev](https://github.com/clash-verge-rev/clash-verge-rev)（GPL-3.0-only），本项目为非官方衍生，与其作者无关联；
- 图标资源取自上游仓库（GPL-3.0）；
- 代理内核：[mihomo](https://github.com/MetaCubeX/mihomo)（GPL-3.0），随发布附带未修改的 `verge-mihomo.exe`；
- 静态链接/内联：yaml-cpp 0.8.0（MIT）、nlohmann/json 3.12.0（MIT）；
- 详见 `NOTICE`。

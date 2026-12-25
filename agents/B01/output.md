# B01 输出：工程骨架 + 渲染底座 + 空壳窗口/托盘

- 角色：基础架构师-基础-B01
- 状态：完成
- 时间：2026-12-25 00:05 +08:00
- 项目根：`F:\VAI\home\dev\clash-verge-native`

## 1. 交付摘要

- `build.cmd` 一条命令从零编出 `build\ClashVergeNative.exe`（debug，MSVC C++20，`/O2 /MT /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /wd4002`，`cl` 直调）。
- 无边框深色主窗：`WS_POPUP|WS_MINIMIZEBOX|WS_SYSMENU`（**无 WS_THICKFRAME**），D3D11→D2D1.1→DWrite→DirectComposition 渲染，自实现圆角/拖动/最小化/最大化/关闭/缩放/Per-Monitor V2 DPI。
- 左侧 4 项导航占位页（主页 / 代理 / 订阅 / 设置），当前页高亮，底部状态栏占位（`核心未启动 · 壳骨架` / `代理: 关 · TUN: 关 · 127.0.0.1:19097`）。
- 托盘图标（`res\tray.ico`，ID 102）+ 菜单「显示主窗口」「退出」；`WM_APP_TRAY = WM_APP+1`，`kCmdTrayShow=1001`、`kCmdTrayExit=1002`。
- 单实例：命名 Mutex `Local\ClashVergeNative_SingleInstance`，第二实例退出码 **2**。
- `--selftest --out <dir>`：屏幕 BitBlt + WIC 编码 PNG（`windowscodecs.lib`），产出 `selftest.png` + `selftest.log`，退出码 0；`--uitest` 同逻辑产出 `uitest.png` + `uitest.log`（临时验证用）。
- `README.md`（中文）、`LICENSE`（GPL-3.0 全文 35,826 B，取自上游仓库）、`res\app.ico`（ID 101）、`res\tray.ico`（ID 102）、`res\app.manifest`（PerMonitorV2）、`res\app.rc`（版本 0.1.0）。

## 2. 文件清单

| 路径 | 说明 |
| --- | --- |
| `build.cmd` | 构建脚本（CRLF）；自动探测 vcvars64（Enterprise→BuildTools→x86 BuildTools）；`rc` 资源；通配 `src\render|core|platform|ui\main|ui\widgets|ui\pages\*.cpp` + 存在则加 `src\third_party\yaml-cpp\src\*.cpp`；输出 `build\ClashVergeNative.exe` |
| `res\app.rc` / `res\app.manifest` / `res\app.ico` / `res\tray.ico` | 资源、清单、图标（GPL-3.0，README 已署名） |
| `src\render\d2d_shim.h/.cpp` | 从 CDiskLink-cpp 移植并改名（`cdl`→`cvn`，`cdl_shim`→`cvn_shim`，`CDLINK_*`→`CVN_*`）的 D2D/DWrite 兼容层 |
| `src\render\render_host.h/.cpp` | 渲染宿主（D3D11 + D2D1.1 + DirectComposition；`CVN_ROUND`/`CVN_FONT_SCALE` 环境变量；失败 `Recreate()`） |
| `src\render\theme.h` | 深色调色板与尺寸常量（重写） |
| `src\platform\platform.h/.cpp` | `exe_dir/app_dir/join_path/path_exists/ensure_dir/load_geometry/save_geometry/geometry_visible/SingleInstance/is_admin` |
| `src\ui\widgets\ui_widgets.h/.cpp` | 自绘控件工具箱（`Draw`、`W()`、`Rgb()`、`MeasureText`、`DrawWinButtonGlyph` 等；va 0=top 1=bottom 2=center，ha 0=left 1=right 2=center） |
| `src\ui\pages\pages.h/.cpp` | 页面接口 + 4 个占位页（详见第 4 节） |
| `src\ui\main\main_window.h/.cpp` | 主窗口：布局/绘制/输入/托盘/几何/selftest 截图 |
| `src\ui\main\main.cpp` | `WinMain`：解析 `--selftest --uitest --dpi <n> --out <dir>`，`CoInitializeEx`，单实例，消息循环 |
| `README.md` / `LICENSE` | 定位、非官方衍生声明、GPL-3.0、构建/运行/--selftest、目录结构、数据目录、端口 |
| `tests\B01\run-selftest.cmd` | 沙箱自测脚本（CRLF）：设 `CVN_APP_DIR` 后跑 `--selftest --out` |

未改 `src\core\` 下任何 C01/C02 文件；未改 `src\service\`、`build-service.cmd`。

## 3. 构建与验证（实测）

### 构建
```
cd /d F:\VAI\home\dev\clash-verge-native
build.cmd
```
- 清空 `build\obj` 与 `build\ClashVergeNative.exe` 后从零构建：**exit=0，无 error**，产物 `build\ClashVergeNative.exe` = **386,048 B**（2026-12-25 00:05）。
- 此时 `src\core\` 已有 C01/C02 的 18 个文件，通配自动纳入并链接通过（需要补 `ws2_32.lib`，见第 6 节）。
- 日志：`build\build.log`。

### --selftest（沙箱 `CVN_APP_DIR=F:\VAI\home\temp\clash-verge-plan\sandbox-B01`）
```
tests\B01\run-selftest.cmd
```
- 退出码 0；产物 `F:\VAI\home\temp\clash-verge-plan\sandbox-B01\out\selftest.png`（1690×1126，41,152 B）与 `selftest.log`。
- `selftest.log`：
  - `init ok: sysDpi=1.75 renderScale=2.00 fontScale=1.23 logical=845.0x563.0 pixel=1690x1126 appDir=...\sandbox-B01`
  - `selftest capture=ok path=...\out\selftest.png size=1690x1126 non_bg_pixels=1465642 frames=11`
- 截图目视核对：深色无边框、圆角、标题栏「Clash Verge Native」+ 最小化/最大化/关闭、左侧 4 项导航（主页选中）、内容区占位卡片「页面占位 / 由 U01 按 D01 规格实现」、底部状态栏文字正常，无乱码/错位/缺字。
- `--uitest --out` 同样退出码 0，产出 `uitest.png`（1690×1126）+ `uitest.log`。

### 正常模式（沙箱）
- 启动后进程存活；再启动第二实例 → **exit=2**；对第一实例 `CloseMainWindow()` → **exit=0**，无残留进程。
- 数据目录落盘：`sandbox-B01\logs\app.log`（`init ok ...`，无 `tray add failed` / `render failed` 记录）、`sandbox-B01\ui.ini`（`[window] x=1075 y=482 w=1690 h=1126 maximized=0`）。
- 托盘图标 `NIM_ADD` 成功（失败会写 `tray add failed err=` 到 app.log）；托盘菜单与点击未做自动化验证。

## 4. 页面接口（供 U01 接真实页面）

`src\ui\pages\pages.h`：
- `enum class PageId : int { Home=0, Proxies=1, Profiles=2, Settings=3, Count=4 }`
- `PageTitle(PageId)` / `PageSubtitle(PageId)`
- `struct PageCallbacks { std::function<void(PageId)> navigate; std::function<void()> invalidate; }`
- `struct PageDrawEnv { CanvasDrawingSession const* ds; float fontScale; float x,y,w,h; }`（x/y/w/h 为内容区，设计坐标）
- `class Page { id(); Draw(const PageDrawEnv&); OnClick/OnMouseMove/OnMouseUp/OnWheel/OnKey（返回 bool 表示已消费） }`
- `std::unique_ptr<Page> CreatePlaceholderPage(PageId, PageCallbacks);`
- `std::unique_ptr<Page> CreatePage(PageId, PageCallbacks);` —— **U01 只需替换 `CreatePage` 的实现**（或按页分文件并在 `pages.cpp` 分发），壳不用改。

壳侧约定：
- 绘制坐标：设计坐标 960×640（最小 800×540），`ds.Transform(uiScale_=0.88)` 后交给页面；`PageDrawEnv::fontScale` 已含 `uiScale_ * dpiScale` 折算，页面内文字直接用 `env.fontScale`。
- 输入：壳把屏幕坐标除以 `renderScale * uiScale_` 换成设计坐标后转发；`OnClick` 返回 true 时壳不再处理。
- 导航：点击左侧 4 项或 `cb.navigate(id)` 切换；`cb.invalidate()` 触发重绘。

## 5. 关键实现细节

- 窗口：`WS_POPUP|WS_MINIMIZEBOX|WS_SYSMENU`，无 `WS_THICKFRAME`；自实现圆角（DWM 系统边框会在圆角处露浅色角标，沿用 CDiskLink-cpp 结论）、标题栏拖动（`WM_NCHITTEST` 返回 `HTCAPTION` 区域）、8px 边缘缩放、最小化/最大化/关闭按钮。
- DPI：manifest `PerMonitorV2`；`WM_DPICHANGED` 时重建布局并按 `uiScale_` 重绘；`--dpi <n>` 可强制覆盖系统 DPI 用于测试。
- 数据目录：`platform::app_dir()` = 环境变量 `CVN_APP_DIR` 优先，否则 `%APPDATA%\ClashVergeNative`；`ui.ini` 存窗口几何；正常日志 `logs\app.log`，selftest 日志写 `selftest.log` 到 `--out` 目录。
- selftest/uitest 不占单实例 Mutex、不保存几何；窗口临时 `TOPMOST` 后 BitBlt 捕获自身窗口矩形并 WIC 保存 PNG，随后 `DestroyWindow` 退出。
- `WM_CLOSE` 当前**直接退出**（未做「关闭到托盘」）；托盘菜单「退出」走同一路径。

## 6. 接口变更请求

1. **`build.cmd` 链接库比契约第 2 节多 2 个**：
   - `windowscodecs.lib`：`--selftest` 用 WIC 编码 PNG（`wincodec.h`）。
   - `ws2_32.lib`：C02 `src\core\core_process.cpp` 的 `IsTcpPortListening` 用了 winsock（`socket/connect/select/WSAStartup` 等）；C02 回执第 3 条以为 build.cmd 已含，实际当时没有，已由 B01 补上，现链接通过。建议契约第 2 节同步补 `windowscodecs ws2_32`。
2. **`build.cmd` 编译选项新增** `/DYAML_CPP_STATIC_DEFINE`（静态编译 yaml-cpp 必需，否则 `node::m_amount` 报 C2720/C2491）与 `/wd4251 /wd4273 /wd4275`（压 yaml-cpp 的 DLL 接口警告）。建议写入契约第 2 节。
3. **`src\ui\pages`**：当前为 4 个占位页（`CreatePage` 直接返回 `CreatePlaceholderPage`）；U01 接真实页面时替换 `CreatePage` 实现即可，接口保持 `pages.h` 现状。
4. **`WM_CLOSE` 行为**（直接退出 vs 关闭到托盘）留 A01/U01 决策；若改为最小化到托盘，只动 `MainWindow::OnClose` 一处。
5. **`--uitest`** 已实现为与 `--selftest` 同逻辑（产出 `uitest.png`/`uitest.log` 后退出），避免占位开关挂起窗口；README 已同步。
6. **构建耦合提醒**：`build.cmd` 通配 `src\core\*.cpp`，C01/C02 文件已在构建内；后续若 core 新增依赖新系统库，需由 B01/总包在 `build.cmd` 链接列表补库（C01/C02 不得改 build.cmd）。

## 7. 已知问题 / 未验证项

- 托盘图标 `NIM_ADD` 已成功且无失败日志，但托盘右键菜单弹出、「显示主窗口」「退出」点击、托盘图标外观未做自动化/人工点击验证（需交互，留给 G1 验收）。
- 窗口拖动、8px 边缘缩放、最大化/还原、`WM_DPICHANGED` 路径已实现但只做了 selftest/启动关闭验证，未逐项手工交互验证。
- 多显示器/不同 DPI 混合场景未测（仅本机 1.75 缩放主屏，selftest 用 `renderScale=2.00` 离屏）。
- 现有 Clash Verge 观察：15:59 检查时 `clash-verge`(6568)/`verge-mihomo`(5476) 仍在；**00:02:55** 现有 Clash Verge 自行优雅退出（其 `latest.log` 记录 `Core running mode changed: Sidecar -> NotRunning` / `Interactive cleanup complete` / `Application exited`，退出代码 0），00:03 起本机已无 clash-verge/verge-mihomo 进程、7897 无监听。**非 B01 所为**（B01 程序不操作外部进程；本次验证只启动/关闭自己的 `ClashVergeNative.exe`）。请总包核实是否为用户本人关闭或其他任务/环境原因。
- `build\build.log` 为本次构建日志，可删。

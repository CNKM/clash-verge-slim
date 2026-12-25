# B01 输入：工程骨架 + 渲染底座 + 空壳窗口/托盘

项目根：`F:\VAI\home\dev\clash-verge-native`（已建 `agents\`）。
参考实现：`F:\VAI\home\dev\CDiskLink-cpp`（源码 + README 第八节规范）。
必读：`F:\VAI\home\README.md` 第八节；`agents\_shared\contract.md`。

## 任务
1. **build.cmd**（仿 CDiskLink-cpp/build.cmd）：
   - 找 `vcvars64.bat`（`D:\Program Files\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat`，否则 `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\...`，同 CDiskLink-cpp 的探测顺序）；
   - `rc /nologo /fo build\obj\app.res res\app.rc`；
   - 源文件通配：`src\render\*.cpp src\core\*.cpp src\platform\*.cpp src\ui\main\*.cpp src\ui\widgets\*.cpp src\ui\pages\*.cpp`，再加 `src\third_party\yaml-cpp\src\*.cpp`（存在才加）；
   - 输出 `build\ClashVergeNative.exe`；`/I src /I src\third_party\yaml-cpp\include`；
   - 链接库按契约第 2 节；`.cmd` 必须 CRLF。
2. **src\render**：从 CDiskLink-cpp 移植/精简 RenderHost + d2d_shim（D3D11→D2D1.1→DWrite→DirectComposition，设备丢失重建）。
3. **src\platform**：单实例（命名 Mutex，第二实例退出码 2）、DPI（Per-Monitor V2）、几何持久化（`config\ui.ini` 或数据目录均可，保持简单）。
4. **res\app.rc + 图标**：图标暂用上游 `temp\clash-verge-plan\upstream\src-tauri\icons\icon.ico`、`tray-icon.ico`（GPL-3.0，README 署名）；app.rc 带版本信息（Clash Verge Native 0.1.0）。
5. **src\ui\main**：WinMain、无边框窗（`WS_POPUP|WS_MINIMIZEBOX|WS_SYSMENU`，**不带 WS_THICKFRAME**，自实现缩放/圆角/DPI）、左侧导航 4 项（主页/代理/订阅/设置）占位页、标题栏最小化/关闭、托盘图标+菜单（显示主窗/退出，其余项留空）、单实例。
6. **--selftest --out <dir>**：启动渲染一帧保存 PNG 并退出 0（参考 CDiskLink-cpp 的截图做法；用 WIC 或等价系统 API）。
7. **README.md**（中文：定位、非官方衍生声明、GPL-3.0、构建/运行/--selftest、目录结构、数据目录、端口）、**LICENSE**（GPL-3.0 全文，可从上游 LICENSE 复制）。

## 验收
- `build.cmd` 编译通过；exe 启动显示窗口+托盘；`--selftest` 产出截图；不动现有 Clash Verge。
- 沙箱：`CVN_APP_DIR=F:\VAI\home\temp\clash-verge-plan\sandbox-B01` 跑 `--selftest`。
- `src\core\` 下 C01/C02 的文件可能稍后出现，build.cmd 用通配自动纳入；**不要**去改 `src\core\` 下的文件。

## 输出
`agents\B01\output.md`：文件清单、构建命令、--selftest 截图路径、已知问题、接口变更请求（如 UI 层需要 C01/C02 提供的入口）。
回执：`agents\inbox\B01.report.md`。

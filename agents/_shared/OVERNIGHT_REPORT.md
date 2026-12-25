# 过夜工作报告（2026-12-25 凌晨）

用户已睡，授权“做完自动关机”。本报告汇总 Wave 2（用户睡眠期间由总包直接实现）的完成情况、验证证据与待用户事项。

## 一、结论

- **Wave 2 全部完成**：A01 AppController、U01 四页 UI、主窗集成、离屏截图修复、T01 端到端测试、P01 发布工程。
- 最终 debug 构建：`build\ClashVergeNative.exe`（1,170,944 B 级），`build\verge-svc.exe` 未改动。
- `tests\T01\run_e2e.cmd` → **ALL PASS（21/21）**；四页 `--uitest` 截图已用图像识别逐页核验通过。
- 未执行：`build-release.cmd`、release 打包、GitHub 上传（等用户明确说“发布”）；`verge-svc.exe --install`、TUN 真机（Wave 3，需用户在场与 UAC）。
- 系统状态：未安装服务；未改系统代理（沙箱 `system_proxy: false`）；无残留 `ClashVergeNative` / `verge-mihomo` / `verge-svc` 进程；测试端口 17897/19097 已释放。

## 二、完成内容

### 1. A01 应用控制器（`src\core\app_controller.h/.cpp`、`service_client.h/.cpp`）
- `AppController` 单例：worker 线程 + 任务队列 + 200ms Tick；traffic 线程（mihomo `/traffic` WebSocket）。
- 命令：`StartCore/StopCore/SetMode/SelectProxy/RefreshProxies/TestDelay/TestGroupDelay/SetSystemProxy/SetTun/ApplySettings/ImportProfileUrl/ImportProfileFile/UpdateProfile/SetCurrentProfile/RemoveProfile/InstallService/UninstallService/DismissNotice/Notify`。
- `Snapshot()` 提供 CoreState、模式、系统代理/TUN、服务状态、订阅列表、分组/节点/延迟、速率、通知。
- 启动前 `IsTcpPortListening` 预检控制器端口；核心由 Job Object 托管（主进程被杀自动清理核心，已实测）。
- 修复：traffic WebSocket 关闭时 `WinHttpWebSocketClose` 阻塞约 10s → 改为直接 `WinHttpCloseHandle`，退出耗时 10.7s → **0.8s**。

### 2. U01 四页 UI（`src\ui\pages\`）
- `pages_common.h/.cpp`：卡片、按钮、开关、分段、输入框（含光标）、胶囊、滚动条、通知条、模态弹窗、速率/时间/流量格式化。
- `page_home.cpp`：核心状态卡（状态点/版本/启停/端口与数据目录）、模式分段、系统代理/TUN 开关（服务未装提示）、当前订阅/当前节点、实时速率。
- `page_proxies.cpp`：分组芯片条（整枚分页 + 左右箭头）、当前分组信息、节点列表（选中/类型/延迟胶囊/测速）、搜索框（键盘输入）、测速当前组、自动组不可手动切换提示。
- `page_profiles.cpp`：订阅列表（当前/远程胶囊、更新于/流量/到期、更新/设为当前/删除确认弹窗）、从 URL 导入（内联输入卡）、从文件导入（`GetOpenFileNameW`，build.cmd 已加 `comdlg32.lib`）。
- `page_settings.cpp`：混合端口输入（1–65535 校验）、允许局域网、系统代理绕过、TUN 栈分段、开机自启、静默启动、服务状态/安装/卸载确认弹窗、数据目录（打开）、核心版本、关于。
- `pages.cpp` 的 `CreatePage` 已分派到四页真实实现（占位页保留备用）。

### 3. 主窗集成（`src\ui\main\main_window.*`、`main.cpp`）
- `Run()` 启动 `AppController::Start(appDir, exeDir, headless)`，退出时 `Shutdown()`。
- 托盘菜单：显示主窗口 / 系统代理 / TUN 模式 / 模式：规则|全局|直连 / 退出。
- `WM_CLOSE` → 隐藏到托盘；托盘“退出” → 真正退出（停核心、恢复系统代理、关 TUN、保存设置）。
- 常规模式 500ms 刷新；`--silent` 只驻留托盘（已冒烟实测）；`--uitest` 等待核心就绪后依次截 4 页（`uitest-0..3.png` + `uitest.png`）。
- `WM_CHAR`/`WM_KEYDOWN`/`WM_MOUSEMOVE`/`WM_LBUTTONDOWN`/`WM_MOUSEWHEEL` 转发页面，页面消费后重绘。

### 4. 离屏截图修复（`src\render\render_host.*`）
- `RenderToPixels`：离屏 D2D 位图 + CPU_READ staging 读回 BGRA；`SaveScreenPng` 改用它 + WIC 编码 PNG（不再截屏）。
- 日志输出 `shutdown timing: app=..ms host=..ms` 便于回归观察退出耗时。

### 5. 测试（`tests\T01\`）
- `run_e2e.cmd` → `run_e2e.ps1`：自动准备沙箱（`sandbox-T01`，端口 17897/19097）、运行 `--uitest`/`--selftest`、校验截图/日志/运行配置/假节点过滤/代理数量/进程与端口清理。
- 结果：**ALL PASS 21/21**（uitest 4.1s、selftest 3.0s）；报告见 `tests\T01\REPORT.md`。

### 6. 发布工程（P01，未执行）
- `build-release.cmd`：release 构建（`/O2 /MT /GL /DNDEBUG /LTCG`）→ `build\release\ClashVergeNative.exe` + `verge-svc.exe`。
- `packaging\stage-release.ps1`：校验输入 → 暂存 `dist\clash-verge-native-v0.1.0-win64\` → `Compress-Archive` 出 zip → 打印 SHA-256。
- `packaging\publish-github.ps1`：GitHub REST API 建 release + 上传资产（仅生成不执行；需 `GITHUB_TOKEN`，可带 `-Proxy http://127.0.0.1:7897`）。
- `NOTICE`：clash-verge-rev / mihomo（GPL-3.0）、yaml-cpp / nlohmann-json（MIT）声明与非官方衍生说明。
- `docs\RELEASE_NOTES-v0.1.0.md`：发布说明草稿；`README.md` 已更新到 Wave 2 状态。

## 三、验证证据

- `build.cmd` 通过（exit 0，无 error）。
- `--uitest`（sandbox-A01，真实订阅样本）：exit 0、3.4s、4 页 `capture=ok`（1690×1126）。
- 视觉核验（图像识别）：主页/代理/订阅/设置四页均无重叠、无乱码、无缺字；分组芯片整枚分页；设置页“其他”卡在首屏下方需滚动（右侧有滚动条）。
- 假节点过滤：runtime.yaml 中“拉取于”“8.8.8.8”均不存在，代理数 72 → 71。
- 退出耗时：app=0.7s、host=0ms；无残留进程、端口释放。
- `--silent` 冒烟：进程存活、17897/19097 监听、核心 1 个；强杀主进程后核心随之退出、端口释放（Job Object 生效）。
- PowerShell 脚本语法检查：`stage-release.ps1`、`publish-github.ps1`、`run_e2e.ps1` 均 OK。

## 四、待用户事项

1. **人工交互验证**（建议）：启动 `build\ClashVergeNative.exe`（可用 `CVN_APP_DIR` 指向沙箱），检查托盘菜单、窗口拖动/缩放、弹窗（删除订阅/安装服务确认）、文本输入（搜索/端口/绕过/订阅 URL）、文件选择对话框、关闭到托盘与托盘退出。
2. **Wave 3 TUN 真机**（需用户在場/UAC）：
   - `build\verge-svc.exe --install`（管理员）→ 设置页显示“已安装” → 主页开 TUN → 验证出口 IP/流量 → 关 TUN → 卸载服务。
   - 验证点：SYSTEM 服务跑核心写用户数据目录 ACL、wintun 是否内嵌于 `verge-mihomo.exe`、`tun.stack` 值（关闭时 mihomo 返回 "Mips"）。
3. **Wave 4 发布**（需用户明确说“发布”）：
   - `build-release.cmd` → `powershell -File packaging\stage-release.ps1 -SkipBuild` → 用 `packaging\publish-github.ps1` 走 REST API 上传（本机 git 传输与 github.com 直连不通，需代理或 API）。
4. 可选：把默认 `node_filters` 扩展（例如过滤订阅信息类“节点”），或把设置页“其他”卡提到首屏（当前需滚动）。

## 五、沙箱与敏感数据

- 真实订阅仅保存在 `F:\VAI\home\temp\clash-verge-plan\sandbox-sub\`（URL 文件、响应头、sub.yaml），未写入报告、记忆或仓库。
- 测试沙箱：`temp\clash-verge-plan\sandbox-A01`（手工核验用）、`sandbox-T01`（脚本生成）；均在 temp 下，可随时删除。
- 未触碰原 Clash Verge 配置/进程；系统代理未被修改（ProxyEnable 保持 0）；未安装服务。

## 六、自动关机检查（结果：未关机）

关机前检查（2026-12-25 00:41）：

- `background_task op=list`：0 个任务；
- 项目进程：无 `ClashVergeNative` / `verge-mihomo` / `verge-svc` / `cl.exe` 残留；
- 测试端口 17897 / 19097 未监听；7897 未监听；
- 系统代理：`ProxyEnable=0`（未被修改）；服务未安装；
- `F:\VAI\home` 非 temp 目录最近 6 分钟只有本会话写入（clash-verge-native）；
- **但**：检测到 3 个 `vcolco-ai` 进程（core 11988 + 两个 `--start-home` 窗口 1204@22:27、2884@23:12:48）与 1 个 `vcolco-host`；其中另一会话进程 2884 在 10~20 秒采样中持续占用约 7% CPU（1204 约 2%），WebView2 子进程亦有明显 CPU 活动，无法确认其他会话已空闲。

按用户要求“检测其他 Session，都没有动着再关机”，**本次不执行自动关机**，机器保持开机，等待用户醒后确认。若用户确认其他会话已结束，可手动关机或让助手再执行。

## 七、用户 01:04 最终确认

- 关机：**不关机**（用户选择保持开机，自行关机）；
- 发布：**先不发布**（保留 release 构建/打包/上传脚本，待用户醒后明确说“发布”再执行；目前项目非 git 仓库、无 GITHUB_TOKEN、无远端）；
- 三个默认项：**全部按默认**（① 代理页订阅信息节点按普通节点显示；② 设置页“其他”卡需滚动，右侧已有滚动条；③ 默认节点过滤 = 拉取于前缀 + 8.8.8.8）；
- 遗留工作：Wave 3 TUN 真机（需用户在场与 UAC）、人工交互验证（托盘/弹窗/输入/拖动）、Wave 4 发布。

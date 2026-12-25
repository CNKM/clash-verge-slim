# Wave 1 任务台账（总包维护）

更新时间：2026-12-25 00:07 · **Gate G1 验收完成（5/5 通过，任务已清零）**

| 代号 | 角色 | task_session_id | 状态 | 验收 |
| --- | --- | --- | --- | --- |
| B01 | 基础架构师（骨架/渲染/托盘/--selftest） | tsk_d5740732affe72PVOfjz6DWWxr | 已验收·已移除 | 通过（build.cmd 出 386KB exe；--selftest exit 0 出 1690×1126 PNG；单实例 exit=2） |
| C01 | 配置开发（settings/profiles/订阅/runtime/过滤） | tsk_d57406d12ffeGUyvNMRyr96XoU | 已验收·已清理 | 通过（复跑 115 passed / 0 failed；真实订阅拉取 200/186KB 已存 temp） |
| C02 | 控制开发（mihomo 客户端/进程/系统代理/自启） | tsk_d57406697ffeCyYRH5Qho7UgKO | 已验收·已移除 | 通过（PASS 36/FAIL 0；端口释放无残留） |
| S01 | 服务/TUN 开发（verge-svc.exe + 管道 IPC） | tsk_d57405f37ffeNR2FFoPH5kIdWR | 已验收·已移除 | 通过（复跑 17/17 PASS；未装服务；TUN 留阶段 5） |
| D01 | 界面设计（4 页 UI 规格） | tsk_d574058eaffez2zYh0yh3RaQp2 | 已验收·已移除 | 通过（4 页线框图/token/组件/托盘/弹窗/文案/刷新/验收清单） |

## G1 环境记录
- 原有 Clash Verge 2.6.0 于 00:02:55 自行优雅退出（用户睡前关闭），系统代理已恢复（ProxyEnable=0）；当前无 clash-verge / verge-mihomo 进程。
- 真实订阅样本：`temp\clash-verge-plan\sandbox-sub\{sub.yaml,headers.txt,subscription-url.txt}`（含假节点 拉取于/8.8.8.8；头 subscription-userinfo + profile-update-interval:24）。

## Wave 2 说明（用户睡眠期间）
- background_task 的 propose 需用户点确认，无法在用户睡眠时派新任务 → **Wave 2 由总包直接接续实现**：A01 AppController、U01 四页 UI、T01 测试、P01 打包；TUN 真机（Wave 3）与发布（Wave 4）留用户醒后。


## Wave 2 完成记录（2026-12-25 00:40，总包直接实现）

| 项 | 状态 | 证据 |
| --- | --- | --- |
| A01 AppController + ServiceClient | 完成 | src\core\app_controller.*、service_client.*；build.cmd 通过 |
| U01 四页 UI | 完成 | src\ui\pages\{pages_common,page_home,page_proxies,page_profiles,page_settings}.*；--uitest 四页截图视觉核验通过 |
| 主窗集成 | 完成 | 托盘菜单（显示/系统代理/TUN/模式/退出）、WM_CLOSE 隐藏到托盘、--silent、500ms 刷新、键盘/滚轮转发 |
| 离屏截图修复 | 完成 | render_host::RenderToPixels + WIC PNG；selftest/uitest 均 capture=ok |
| T01 | 完成 | tests\T01\run_e2e.cmd → ALL PASS 21/21；tests\T01\REPORT.md |
| P01 | 完成（未执行发布） | build-release.cmd、packaging\stage-release.ps1、packaging\publish-github.ps1、NOTICE、docs\RELEASE_NOTES-v0.1.0.md、README 更新 |
| 其他修复 | 完成 | TrafficLoop 关闭握手导致退出 10.7s → 0.8s；代理分组芯片变量遮蔽；页面滚动条；--silent 冒烟通过 |
| 待用户 | 未完成 | Wave 3 TUN 真机（需 UAC）；Wave 4 发布（需用户喊“发布”）；人工交互验证（托盘/弹窗/输入/拖动） |

## 2026-12-25 晚 · 三页布局与真机进展（总包直接实现）

- 布局改为 代理 / 订阅 / 设置 三页 + 底部状态栏（取消主页；系统代理 + TUN 开关移到设置页）；侧栏收窄至 140、去掉左下 GPL 行。
- 设置页重组：顶部「系统代理 / TUN 模式」开关卡（TUN 行内联服务状态与安装/卸载按钮，删除独立服务卡）→ 基础（混合端口、允许局域网、TUN 栈 + `?` 说明浮层、系统代理绕过）→ 启动 → 其他。
- 代理页：测速当前组 8 线程并行、逐节点回写、列表按延迟升序实时重排；测试期间按钮显示“正在测试…”且不可点；完成通知只在代理页（scope=0）显示并 5 秒自动消失（Notice 新增 scope/expire_ms，Tick 清理过期）。
- 三页滚动条改为可拖动（ScrollBarGeom + DrawVScrollbar；WM_LBUTTONDOWN 时 SetCapture、WM_LBUTTONUP ReleaseCapture）。
- 诊断：PostMessage 合成点击失效根因 = PowerShell（DPI-unaware）发出的坐标被系统 ×1.75 放大；按换算后坐标点击即可。临时 DiagLog 仍在运行实例中，待用户测完删掉重编。
- TUN 真机：服务安装通过；20:36:48 与 20:43:28 两次开 TUN 成功（service.log staged/core started、`Meta` 适配器 Up、tun:true），关 TUN 回退正常但耗时 20–30 秒（待优化）；沙箱节点不可达 → 开 TUN 断网，用户决定自行测试 TUN，主会话不再代开。
- 回归：C01 115/115 通过；C02/B01/T01 因用户实例占用沙箱端口与运行中的服务，待收尾时重跑。
- 文档：README / CHANGELOG / docs\RELEASE_NOTES-v0.1.0.md / docs\TUN_TEST_CHECKLIST.md / tests\T03\REPORT.md 已更新为三页与新设置页。

## 2026-12-25 深夜 · 7 项反馈 + Wave 3 收尾（完成）

- 21:43–21:49 的 7 条反馈全部改码并通过 debug 构建（22:07）：组别芯片按订阅 proxy-groups 顺序（LoadGroupOrder + stable_sort，GLOBAL 排最后）；测速线程 detach + 完成后 Post 回队列（测速中可选节点）；节点整行/测速按钮悬停手型光标（Page::HandAt + WM_SETCURSOR）；状态栏系统代理/TUN 改红/绿圆点；PushNotice 默认 5s TTL + 切换节点通知；订阅卡「编辑」按钮 → 自绘模态编辑名称/URL/YAML 内容（多行编辑器，支持方向键/Home/End/Enter/Tab/点击定位/滚轮/Esc/Ctrl+V 粘贴；当前订阅内容改动保存后重载核心）；设置页「系统代理绕过」加 `?` 说明浮层。顺带修掉订阅卡按钮命中 id 冲突（改 200/230/260/290 分段，删除/设为当前此前点不动）。
- 验证：uitest out12/out13 三页 capture=ok；实机 PostMessage 点开编辑弹窗、输入 # 生效、Esc 关闭且订阅文件未改（mtime/大小不变）。
- 收尾（23:59–00:04）：删除临时 DiagLog 重编（build\ClashVergeNative.exe 1,218,048 B，无告警）；管理员卸载 TUN 服务（NotInstalled）；回归 C01 115/115、C02 36/36、B01 通过、S01 17/17、T01 ALL PASS（S01 重建 build\verge-svc.exe 377,344 B @00:04:06）。
- 收尾核对：ProxyEnable=0、无 ClashVergeNative/verge-mihomo/verge-svc 进程、17897/19097/17898/19098 未监听、服务未安装、无 TUN 适配器。
- 待办：Wave 4 发布（release 构建 + zip + GitHub REST 上传）等用户明确喊“发布”；已知未修：关 TUN 慢 20–30s（ServiceClient::Stop 无超时）；人工交互项（托盘菜单、拖动/缩放、确认弹窗、文件选择、关闭到托盘/托盘退出）需用户手验。

## 2026-12-26 凌晨 · 发布前审查与修复（总包直接实现）

- 新功能（01:00–01:27 全部进 debug exe，1,381,888 B @01:27:41）：彩色 emoji；去重节点分组（设置页开关）；自动更新间隔改分钟；内核更新（GitHub Release 检查/8 线程并行下载/SHA-256 校验/安装重启）；GeoIP 数据更新；右下角自绘启动提示卡；静默启动；标题栏 18px 图标；截断文字 tooltip；状态栏运行中无「停止」按钮、无控制器端口、速率区定宽 + 彩色箭头（↑ 橙 ↓ 绿）；图标用上游 icon.png 放大 1.25 重取 16–256 全 PNG（app.ico/tray.ico 60,972 B）；内核 mihomo v1.19.36。
- 用户指令（01:27:56）：「完整检查处理修正代理逻辑，BUG等等问题，修复完整后可以发布，另外发不完关机。」
- 代码审查 + 修复（01:31:41 重编 1,383,424 B，无告警）：内核更新/GeoIP 更新后系统代理被关（StopCore 会关；重启前记住并恢复）；订阅更新覆盖用户分钟间隔（updateProfile 不再采用响应头）；节点过滤空分组补 DIRECT；改混合端口后刷新系统代理地址；删最后一个订阅保持核心运行（空配置直连）；退出只关 Windows 代理、保留 system_proxy 状态（下次启动自动恢复）。
- 回归（01:32–01:33）：C01 115/115、C02 36/36、B01 exit=0、S01 17/17、T01 21/21 全过。
- 沙箱实测（sandbox-V01，17898/19098，用 PostMessage 模拟点击，k=clientW/960）：去重组选 🇬🇧 E-英国1 → 11 个分组 now 同步；设置页开系统代理 → ProxyEnable=1/127.0.0.1:17898、curl 走 17898 通、backup 生成；编辑订阅间隔 30 → profiles.yaml option.update_interval=30/allow_auto_update=true；托盘退出优雅退出、ProxyEnable=0、backup 删除、无残留；再次启动因 system_proxy=true 自动恢复 ProxyEnable=1（已验证）。
- 文档：CHANGELOG / docs\RELEASE_NOTES-v0.1.0.md / README 更新。
- 已知未修：关 TUN 慢 20–30s（worker 队列被阻塞 + ServiceClient::Stop 无超时）；TUN 真机不再代开。
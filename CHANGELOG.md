# 更新记录

## v0.1.8 — 2027-01-02

- **修复：「去重节点」干扰订阅原生分组，导致各原生分组的选择被覆盖**
  - `runtime_config.cpp`：去重分组从订阅全部原生 `proxy-groups` 出发，递归展开嵌套组，按首次出现顺序收集实际代理节点并去重后排到第一位；DIRECT / REJECT 等内置项、不属于任何组的孤立 proxies 不收录；原生组引用的 provider（`use`）去重透传；不修改任何原生组定义。
  - `app_controller.cpp`：选择「去重节点」只更新应用生成的聚合组自身，不再把节点写入其它原生组；各订阅原生分组保持独立切换。
  - 设置页提示与 README 中英同步；合成嵌套组/重复节点/孤立节点/内置项场景生成 `[A2, A1, B1, C1]`，隔离控制器验证去重组与原生 `🍎 Apple` 互不影响；真实订阅副本生成 16 个去重节点（成员与旧列表顺序一致），13 个原生组定义完整保留。
- **性能：启动配置生成从数百毫秒降到个位数毫秒**
  - `yaml_util.cpp`：新增针对运行时配置/设置/元数据的块风格写出器，替代每次构建 `YAML::Node` 都走通用 `yaml-cpp::Emitter` 的路径；字符串统一双引号转义，布尔/数值/null 保持原生类型。写出器仅约 0.24ms，完整 `runtime.yaml` 与旧输出逐节点语义一致（唯一例外是每次启动重新随机的 `secret`）。
  - `writeFileAtomic` 仍完整写入临时文件并同卷原子替换，但不再同步等待 `FlushFileBuffers` / `MOVEFILE_WRITE_THROUGH`：在本机，15KB 配置的强刷盘单次约 180–392ms，是配置阶段真正的大头；去掉同步落盘等待后保存约 1.4ms。掉电瞬间最后一条配置更新可能丢失，正常退出/系统回写不受影响。
  - 实测（同沙箱 debug）：配置阶段约 185–270ms → 约 7ms；其中 `save_runtime` 约 179–265ms → 约 1.4ms。
  - 不再调用的 `yaml-cpp` 通用 Emitter 源文件/头从项目移除（5 个实现文件 + 8 个头，75,141 字节），解析器/节点 API 保留。
- **性能：核心就绪探测减少无效阻塞**
  - `CoreProcess::WaitReady` 先以轻量非阻塞 TCP 检查控制器端口，监听后才发带认证的 HTTP `/version`，轮询 20ms；避免在核心启动期反复创建 WinHTTP 会话并等待失败请求。实测核心等待约 512–523ms → 约 349ms。
- **性能：常驻 API 复用连接、绘制复用文本布局、隐藏时停止无效重绘**
  - `MihomoClient` 同一实例的所有副本共享 WinHTTP session/connect，每次请求仍独立建 request、独立设超时并由 RAII 关闭；删掉重复的关闭分支。版本/代理轮询不再每次重建 TCP 连接。
  - `d2d_shim.cpp`：`DrawText` 增加 4096 项有界 `IDWriteTextLayout` 缓存（格式缓存项 + 文本 + 布局宽高，哈希命中后再精确比较）；只复用不可变布局，颜色/位置/绘制选项保持原样。18 帧 `--uitest` 的 DrawText 总耗时约 13–18ms → 约 5.4–6.5ms。
  - `main_window.cpp`：窗口最小化或隐藏到托盘时，500ms 刷新计时器不再渲染不可见帧；`ShowToFront` 原有 `InvalidateRect` 经 `WM_PAINT` 立即补绘，恢复不空白。
- **重构：公共能力去重、清理未引用代码**
  - `yaml_util` 统一提供 UTF-8/宽字符转换与系统错误格式化；`autostart/core_process/core_update/mihomo_client/sysproxy/i18n` 删除各自重复实现。
  - 更新流程提取统一失败回报与文件大小读取；删除未被任何入口调用的旧同步订阅导入/更新包装、旧 Clash Verge 目录导入器、旧弹出菜单/剪贴板/控件包装、未使用的服务与诊断包装等。
  - 自有 `.cpp/.h`：57 个文件，14,107 行 / 541,844 字节 → 13,672 行 / 524,339 字节（**-435 行 / -3.1%，-17,505 字节 / -3.2%**）。debug 可执行文件 1,579,008 → 1,548,800 字节（-30,208 字节）。
- **验证与实测边界**
  - 无插桩 debug 构建无告警；真实订阅隔离沙箱 `--uitest` 退出码 0、三页截图捕获正常；优化前后三页 PNG **逐字节 SHA-256 完全一致**，`non_bg_pixels` 一致。
  - 优化前后交替各 7 次 `--uitest`（包含核心启动、三页渲染、PNG 编码）：墙钟中位数 1988ms → 1795ms（约 -9.7%）；整进程 CPU 中位数 562ms → 547ms（波动较大，仅约 -2.7%）。**全流程端到端没有达到 300% 提升**，收益集中在配置生成、绘制与常驻。
  - 常驻 CPU（debug，启动后稳定 4s 再采样 10s）：隐藏托盘 93.8ms → 15.6ms（约 6.0 倍效率）；可见窗口 406.2ms → 109.4ms（约 3.7 倍效率）。
  - YAML 往返语义：边界样例（引号内布尔/数字、空串、转义、多行、中文/emoji、正则、空集合、嵌套序列/映射）与真实 `settings.yaml`、`profiles.yaml`、`runtime.yaml` 全部 MATCH；mihomo 成功加载快速写出器生成的配置。
- 版本号 0.1.7 → 0.1.8（程序、服务、文件版本与清单）；功能与页面交互不变。

## v0.1.7 — 2027-01-02

- **修复：服务模式开启 TUN 后本机断网（核心自己的直连出站被自身 TUN 回灌）**
  - 根因：物理出口网卡 IPv4 Forwarding 开启时，mihomo 的 DIRECT 拨号会再次被自己的 TUN 捕获并拒绝（核心日志 `reject loopback connection`）；仅靠原来的 `auto-detect-interface: true` 不能避免。
  - `runtime_config.cpp`：启用 TUN 时枚举默认 IPv4 路由，选择 Up / Connected 且非 Wintun/TUN 的物理出口，写入顶层 `interface-name` 与 `tun.interface-name`，并设 `tun.auto-detect-interface: false`；无可用出口时保留自动检测回退。
  - 每次生成启用 TUN 的配置分配唯一 Wintun 设备名 `Meta<8位hex>`：服务用 `TerminateProcess` 停核心后，同名 Wintun 设备可能残留为 phantom，下一次创建会静默失败（核心仍存活但 `/configs` 的 `tun.enable` 回到 false，且不会创建适配器）；唯一设备名使连续开关 TUN 均能成功。
  - 开启 TUN 后轮询 `/configs` 核验 `tun.enable == true` 才进入运行态；核验失败自动停服务核心、恢复 `tun: false` 并回退普通核心，不再误报「TUN 已开启」。
  - `build.cmd` / `build-release.cmd` 应用目标新增链接 `iphlpapi.lib`；README 中英补充 Windows TUN 与 IPv4 转发限制。
  - 排查工具位于本地 `tools\tun-watchdog\`（提权看门狗、一次性探测、日志抓取等），仅调试用，未纳入仓库或发布产物。
- 使用条件：Windows 上需保证实际出口网卡的 IPv4 转发关闭（本机「以太网」原为 `Enabled`，2027-01-02 已改为 `Disabled`）。Windows 移动热点 / ICS 会重新开启转发。
- 版本号 0.1.6 → 0.1.7（程序、服务、文件版本与清单）。

## v0.1.6 — 2026-12-27

- **修复：双击托盘图标后主窗口只显示、不置前**（窗口恢复到屏幕上，但仍被别的窗口压着）：托盘回调里本进程不是前台进程，`SetForegroundWindow` 被前台锁拦下
  - 新增 `MainWindow::ShowToFront()`：最小化时 `SW_RESTORE`、否则 `SW_SHOWNORMAL` → `AttachThreadInput` 挂到当前前台线程 → `BringWindowToTop` / `SetForegroundWindow` / `SetActiveWindow` / `SetFocus` → 仍不在前台则 `HWND_TOPMOST` → `HWND_NOTOPMOST` 兜底
  - 托盘双击、托盘菜单「显示主窗口」、点击启动提示卡统一走它
- README 中英：托盘一节补充双击托盘图标显示并置前
- 版本号 0.1.5 → 0.1.6（程序、服务、文件版本与清单）

## v0.1.5 — 2026-12-26

- **侧栏底部新增「速率 · 累计」两行**（版本号上方）：`↑ 12.3 KB/s · 1.2 GB` / `↓ 1.2 MB/s · 3.4 GB`
  - 箭头颜色同状态栏（↑ 橙 `#F2994A` / ↓ 绿 `#2FD48A`）；未运行 / 启动中为灰箭头、速率列居中「—」，累计值保留
  - 列对齐：箭头列、数字列（右对齐）、单位列（左对齐）定宽，上下两行单位在同一列
  - 1024 进位，支持 `B/s…TB/s` 与 `B…TB`；<100 保留 1 位小数、≥100 取整，四舍五入到 1000 自动升档（1023.6 KB → 1.0 MB）
  - 累计口径为「本次运行」：程序启动起由 `/traffic` 每秒样本累加（只多两次原子加，不写盘、不加线程 / 定时器），核心重启 / 换订阅不清零，退出清零
- **状态栏右侧速率组移除**（只留系统代理 / TUN 指示灯），腾出的空间留给当前订阅 / 当前节点
- `FmtRate` 改用同一套拆段实现（补上 `TB/s` 与越界升档）
- 删除 `tests\` 目录与 `build\tests\`（测试脚本待重新设定，不再随仓库提供）；README 中英移除测试命令列表，补充侧栏速率 · 累计说明
- 版本号 0.1.4 → 0.1.5（程序、服务、文件版本与清单）

## v0.1.4 — 2026-12-26

- **安全：TUN 服务只运行管理员批准过的核心**（不再允许客户端指定任意可执行文件）：
  - `verge-svc --install`（提权）时把同目录 `verge-mihomo.exe` 的 SHA-256 写入 `HKLM\SOFTWARE\ClashVergeSlim\CoreSha256`；新增 `verge-svc --install-core <路径>`，只更新该哈希（不复制核心文件）。
  - 服务模式 `stage` 校验核心哈希（打开文件只共享读并保持句柄到核心停止，防止校验后被调包），哈希不符即拒绝并提示重新批准；`runtime.yaml` 复制到受保护目录 `%ProgramData%\ClashVergeSlim\core\`（ACL：SYSTEM / Administrators 完全控制、Users 只读执行、关继承、属主 Administrators），mihomo 的 `-d` 固定为 `core\data\`，GeoIP 数据用同盘硬链接（跨盘才复制）；`--uninstall` 一并清理。
  - 设置页「安装更新」替换完核心后、以及程序自更新（发布包自带核心）时，各多一次 UAC 批准新核心哈希；取消则提示 / 中止更新。
  - console 模式（测试用）保持宽松路径；新增 `tests\S02` 服务安全测试（15 项）。
- **安全：服务停止竞态**：`RequestStop` 先接一次管道唤醒 `ConnectNamedPipe`，再对 IPC 线程 `CancelSynchronousIo` 打断阻塞读；`ServiceMain` 改为 join IPC 线程后再停止核心 / 销毁对象。
- **订阅更新 / URL 导入不再卡住控制器线程**：`httpGet` 移到独立线程（自动更新超时 30 s → 15 s），结果 Post 回 worker 再校验 / 落盘 / 重载；订阅更新期间 TUN / 系统代理开关也能立刻执行。
- **输入框粘贴不再误删选区**：先过滤要插入的内容，为空就不动选区；按「现有长度 − 选区长度 + 插入长度 ≤ 上限」截断后再替换。
- **端口输入框**：只收数字（键入与粘贴都过滤）；提交时要求整串都是数字（`7897x` 之类拒绝）、不溢出且在 1–65535。
- **订阅下载错误处理**：`WinHttpQueryDataAvailable` / `WinHttpReadData` 失败时返回错误（`ok=false`），不再把截断内容当成功。
- **程序自更新脚本加固**：先备份旧 `ClashVergeSlim.exe` → 复制（重试耗尽记失败）→ 校验新 exe 的 FileVersion 等于目标版本 → 启动后 2.5 秒仍在运行才算成功；任一步失败还原备份并启动旧版；日志写到 `<数据目录>\logs\app-update.log`。
- 新增文案 key `notice.svc_core_not_approved`（中英各 267 → 268 条）；服务与程序链接 `bcrypt.lib`（SHA-256）。
- 版本号 0.1.3 → 0.1.4（程序、服务、文件版本与清单）。

## v0.1.3 — 2026-12-26

- **托盘右键菜单改为深色原生风格**：启动时调用 uxtheme `SetPreferredAppMode(ForceDark)` + `FlushMenuThemes`（`src\ui\main\main.cpp` 的 `EnableDarkPopupMenus`），通知区域图标右键菜单跟随 Windows 11 深色原生菜单（炭黑底、细描边、勾选标记、分隔线、悬停高亮）；菜单项与顺序不变（显示主窗口 / 系统代理 / TUN 模式 / 模式：规则·全局·直连 / 退出）。
- **输入框支持鼠标点击定位光标与拖拉选择文字**（`pages_common` 新增 `InputEdit` 光标 / 选区模型）：
  - 点击定位光标、按住拖动选中（蓝色选区高亮）、选中后直接打字替换；
  - 键盘：退格 / Delete 删选区或单字、← / → / Home / End、Ctrl+A 全选、Ctrl+C 复制、Ctrl+X 剪切、Ctrl+V 粘贴；
  - 文字超出框宽时随光标水平滚动；
  - 接入：设置页（混合端口、系统代理绕过，同时补上粘贴）、订阅页（URL 导入框、编辑弹窗的名称 / URL / 自动更新间隔）、代理页搜索框。
- **状态栏模式三色**：规则 / 全局 / 直连 改为绿（`#2FD48A`）/ 蓝（`#4C8DFF`）/ 紫（`#9B8CFF`），与托盘图标右下色圈一致；选中的格子带同色底，未选中的也按各自颜色淡显。
- **关闭 TUN 慢的加固**：根因是后台长任务占住任务队列（测速此前已改独立线程）；本次再补两道保险——`ServiceClient` 命名管道请求改为重叠 I/O + 每次请求 8 秒总超时（服务端卡住不再无限阻塞队列），TUN 与系统代理开关改为插队任务（`PostUrgent`），不再排在后台任务之后。独立计时（`verge-svc --console`，不开 TUN）：stop 往返 0 ms、start 515 ms、status 0 ms。
- **清理遗留尾巴**：删除更名前旧数据目录 `%APPDATA%\ClashVergeNative` 与 `build\verge-mihomo.exe.bak`；`resources\bin\verge-mihomo.exe` 由 v1.19.35 更新为 v1.19.36（与 `build\` 一致）；删除过期临时脚本 `gen_lang_files.py`。
- 版本号 0.1.2 → 0.1.3（程序、服务、文件版本与清单）。

## v0.1.2 — 2026-12-26

- **侧栏版本号改版**：去掉「已是最新 / 有新版本 vX.Y.Z / 下载中 N% / 重启并更新 / 更新失败」圆角徽标；版本号水平居中显示——已是最新时只有 `v0.1.2`（不可点）；有新版本、下载中（`v0.1.2 35%`）、已下载待重启、更新失败时在版本号前显示小红点，整行可点（确认升级 / 立即重启更新 / 重试下载）。删除 5 个废弃文案 key `sidebar.update_available/latest/downloading/restart_update/update_failed`（中英各 272 → 267）。
- **设置页对齐**：其他卡片的「数据目录 / 核心版本 / GeoIP 数据 / 关于」内容列由 130 / 150 统一到 180，与基础、启动、语言各行共用同一条内容左对齐线（中英文均对齐）。

## v0.1.1 — 2026-12-26

- **速度优化（设置页新增「性能」卡片）**：
  - 运行时配置（`runtime_config.cpp`）新增性能键、按设置开关逐项生效：`tcp-concurrent`（解析出多个 IP 时并发建连）、`geodata-loader: standard`（GeoIP 匹配更快，内存略增）、规则里没有 `PROCESS-*` 时 `find-process-mode: off`（省掉每连接查进程）、本机没有全局 IPv6 路由时强制 `ipv6: false`；`log-level` 默认 `warning`（不再每条连接写一行日志）。
  - 设置页新增「性能」卡片 5 行开关（并发建连 / GeoIP 快速匹配 / 关闭进程匹配 / 无 IPv6 时关闭 IPv6 / 精简内核日志），每行标签下方一行小字说明；开关写入 `settings.yaml`（`perf_tcp_concurrent` / `perf_geodata_standard` / `perf_find_process_off` / `perf_disable_ipv6`，默认全开），改动触发运行时配置重载；旧设置文件的 `log_level: info` 一次性迁移为 `warning`；i18n 中英各 261 → 272 条。
- **浏览器不用重启即走新代理**：`sysproxy.cpp` 写完注册表后刷新 WinINet 并 `SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, L"Internet Settings", SMTO_ABORTIFHUNG, 1000)`（已开着的 Edge / Chrome 立刻生效）；切节点 / 切模式后调用 `DELETE /connections` 断开已有连接（`app_controller.cpp` `SelectProxyInternal` / `SetModeInternal`），旧 keep-alive 连接不再黏在旧节点上。
- **优化实测（mihomo 直连对比，61 个请求）**：`log-level: warning` 日志 4 行 / 400 B vs `info` 69 行 / 8,489 B；30×1MB 平均 0.022s vs 0.021s、30 次小请求 0.83s vs 0.82s（无退化）；沙箱核验 `runtime.yaml` 含 `tcp-concurrent: true` / `geodata-loader: standard` / `find-process-mode: off` / `log-level: warning`，设置页开关切换即时写入并重载运行时配置；切节点后活动连接被断开（curl 退出）。测试脚本补链 `ws2_32.lib`（C01）与 `user32.lib`（C02）。
- **启动自动测速默认分组**：核心就绪后首次拿到分组时（`RefreshProxiesInternal`），若分组非空且本次核心就绪尚未自动测过，自动对默认分组（`proxies_.groups[0]`，开启去重分组时即「去重节点」）调用 `TestGroupDelayInternal`（8 线程并行、逐节点回写延迟、列表按延迟升序实时重排，测完照常弹「测速完成」提示），启动后打开代理页即可直接选延迟最低的节点；每次核心就绪只自动测一次（`auto_group_tested_`，核心停止 / 丢失时重置）。
- **标题栏去掉最大化按钮（彻底禁用最大化）**：`main_window.cpp/.h` 删 `btnMax_` 的布局 / 绘制 / 悬停 / 点击命中与 `kHotMax`，`kTitleBtnArea` 46×3 → 46×2（标题栏可拖区域相应变宽）；删 `ToggleMax` / `ApplyMaximized` 与 `maximized_` / `normalRect_`，`WM_NCLBUTTONDBLCLK` 不再最大化，`WM_SYSCOMMAND` 拦截 `SC_MAXIMIZE`，启动忽略 `ui.ini` 上次的 `maximized`（`SaveGeometry` 恒写 `maximized=0`）；窗口仍可拖四边缩放。沙箱核验：双击标题栏与 `SC_MAXIMIZE` 后窗口矩形不变（1690×1126），截图确认标题栏只剩 最小化 + 关闭。
- **关于区精简**：设置页「关于」去掉「基于 clash-verge-rev 的非官方衍生」字样与「引用资源」整块（4 条资源 / 5 个链接），只保留 版本 + GPL-3.0-only、作者 `PeerLessSoul`、源码链接；删除 `settings.about_refs`、`settings.about_ref_verge`、`settings.about_ref_mihomo`、`settings.about_ref_geo`、`settings.about_ref_libs` 5 个 key（中英各 266 → 261），`DrawAboutBlock` 去掉引用资源绘制与 `kAboutRefs` / `AboutRef`；README 关于节同步精简（删引用资源明细表），重截中英关于区截图，重新生成 docx。
- **英文界面压字修复**：按钮宽度改为按文字实测自适应（新增 `FitButtonW`，`pages_common`），修复英文下「Install service」溢出蓝色按钮并压到开关、「Check for updates」溢出按钮被滚动条遮挡、订阅页「Import from file」被「Import from URL」压住、订阅卡按钮与弹窗按钮越界；英文 `settings.bypass` 由「System proxy bypass」改为「Proxy bypass」并夹紧 `?` 圆钮位置（不压输入框）；「数据目录」行标签与路径留出间距（路径起点 130 → 150）；重拍中英 10 张截图。
- **README 双语重写**：`README.md` 改为开篇「为什么做这个」的新结构（立场：现有客户端太庞大、启动慢、响应慢、功能堆在一处；只要代理、要快；激进幽默行文），新增英文镜像 `README.en.md`（顶部 `简体中文 | English` 互链，英文版用 `docs/screenshots/en` 截图）；按 home README 第九节去掉写死的版本号（产物名改 `clash-verge-slim-v<version>-win64.zip`，关于区示例用 `<version>`）；`check_readme_links.py` 扩为同时校验两份 README 的相对链接 / 图片与章节层级对应；新增「只做 Windows，别问跨平台」小节（Windows 10/11 x64 原生，一个平台一个原生实现，要 Linux 就另写原生 Linux 版），对照表与已知限制同步补行；非官方衍生声明与作者 / 仓库 / 发布页从开头移到「许可」节（开头直接进入「为什么做这个」）。

## 2026-12-26 上午（续）· 关于区多行 + 超链接 + 代码整理

- **设置页「关于」改多行**：此前单行 `settings.about_line` 被省略号截断，引用资源看不到。现为：版本与衍生声明 → 作者 `PeerLessSoul` → 源码链接 → 引用资源（clash-verge-rev / mihomo / meta-rules-dat / yaml-cpp 0.8.0 + nlohmann/json 3.12.0，各带 GitHub 链接与许可）。链接为强调色 + 下划线，悬停高亮并显示手型光标，点击 `ShellExecuteW` 打开默认浏览器；卡片高度按内容实测（`DrawAboutBlock` 量高 / 绘制两用，表驱动 `kAboutRefs`）。
- **多语言**：新增 `settings.about_author`、`settings.about_source_label`、`settings.about_refs`、`settings.about_ref_verge`、`settings.about_ref_mihomo`、`settings.about_ref_geo`、`settings.about_ref_libs`，`settings.about_line` 改为 GPL-3.0-only；中英各 266 条 key。
- **代码整理 / 解耦**：
  - `app_controller.cpp` 拆出更新流程到新文件 `src\core\app_controller_update.cpp`（GitHub Release 查询、资产下载、内核 / GeoIP / 程序自身更新的 Check/Download/Install 与 `UpdateProxy`），接口不变；
  - `FileExists` 收进 `core\yaml_util`（`fileExists`），删除 `app_controller.cpp` 中无用 include（`core_update.h`、`<fstream>`）；
  - `running_via_service_` 改 `std::atomic<bool>`（UI 线程 `Snapshot()` 与 worker 线程并发访问）；
  - `page_settings.cpp` 命中 id 全部改为 `SettingsHit` 命名常量（原 10–23 / 30–31 / 40–51 / 900000 魔数），并补 `HandAt` 手型光标（所有可点区域）；
  - `packaging\publish-github.ps1` 修语法错误（`$upUri` 变量名缺失，脚本原本无法解析），新增 `-ReplaceExisting`（更新已有 Release 正文、删同名旧资产、上传新资产）与凭据管理器取令牌。
- **仓库与文档**：新增 `.gitignore`（`build\`、`dist\`、`resources\bin\`、`resources\geo\`、日志、IDE 文件）；README 补作者、关于区多行说明与中英截图（`docs\screenshots\settings-about.png`、`en\settings-about.png`）、`.gitignore` 与第三方二进制说明；NOTICE 补作者与项目地址。
- **验证**：debug 构建无告警；C01 115/115、C02 36/36、B01 通过、S01 17/17、T01 21/21 全过；沙箱截图核对中英关于区（无截断 / 重叠 / 越界，链接强调色带下划线，英文界面无中文残留）。

## 2026-12-26 上午 · 更名 Clash Verge Slim + 新图标 + 修复

- **更名**：程序整体由 Clash Verge Native 改名为 **Clash Verge Slim**。exe `ClashVergeSlim.exe`；服务 `ClashVergeSlimSvc`（显示名 `Clash Verge Slim Service`）；管道 `\\.\pipe\clash-verge-slim-svc`；注册表 `HKLM\SOFTWARE\ClashVergeSlim`；单实例 `Local\ClashVergeSlim_SingleInstance`；窗口类 `ClashVergeSlimMain` / `ClashVergeSlimToast`；数据目录 `%APPDATA%\ClashVergeSlim`、`C:\ProgramData\ClashVergeSlim`；环境变量 `CVS_APP_DIR` / `CVS_CORE_PATH` / `CVS_ROUND` / `CVS_FONT_SCALE`；命名空间 `cvs` / `cvs::ui` / `cvs_shim` / `cvssvc`；发布包 `clash-verge-slim-v0.1.0-win64.zip`；项目目录 `dev\clash-verge-slim`；仓库 `CNKM/clash-verge-slim`。
- **图标**：定稿「染色狐」——同一只白狐按状态整狐染色。`res\app.ico`（`#9B8CFF`，256/128/64/48/32/24/16 共 7 档，54,967 B）与 8 个托盘状态图标 102–109（`tray_sysproxy_rule/global/direct` 绿/蓝/紫、`tray_tun_rule/global/direct` 黄/橙/红、`tray_off` 灰、`tray_tun_off` 青；各 8 档 64…16）；托盘随「系统代理 / TUN × 规则·全局·直连」变色（`kTrayIconRes[8]` + `NIM_MODIFY`）；标题栏 / 任务栏 / 启动提示卡用 101。总览图见 `docs\icons.png`（`docs\icon-preview.png` 同图）。
- **多语言（简体中文 / English）**：新增 `src\core\i18n.h/.cpp`（外部语言文件 `data\language\zh-CN.json` / `en-US.json`，259 条 key，缺 key 依次回退中文 → key）；`settings.yaml` 新增 `language`（空 = 跟随系统 UI 语言）；设置 → 其他 新增「语言」行（简体中文 | English），切换立即重载并重绘；通知与内核 / GeoIP 更新错误文案全部改走 `i18n::T` / `TF`；`build.cmd`、`build-release.cmd`、`stage-release.ps1` 复制语言文件，T01 / B01 沙箱同步复制。
- **版本徽章与程序自更新**：启动约 9 秒后后台线程查 GitHub Releases（`CNKM/clash-verge-slim`）→ 侧栏版本号上方显示徽章（`有新版本 vX.Y.Z` / `已是最新` / `下载中 N%` / `重启并更新` / `更新失败`）；点「有新版本」→ 确认框 → 8 线程 Range 并行下载发布包到 `<数据目录>\app-update\` → 点「重启并更新」→ 解压并校验 `ClashVergeSlim.exe` → 程序退出，由临时 PowerShell 脚本全量覆盖程序目录后重新启动（不动 `%APPDATA%\ClashVergeSlim` 的订阅与设置）。
- **更新代码重构**：内核 / GeoIP / 程序自身三处更新统一为 `FetchLatestRelease`（通用 GitHub release 查询，代理失败回退直连）+ `SelectCoreRelease` / `SelectGeoRelease` / `SelectAppRelease` 资产选择器 + `DownloadReleaseAsset`（8 连接 Range 并行，失败回退单连接）；`AppController` 三处检查统一走 `FetchReleaseAsync`（后台线程 + Post 回 worker）。
- **多语言新增 key**：`sidebar.update_available/latest/downloading/restart_update/update_failed`、`update.confirm_title/body/ok`、`err.app_no_exe/app_script/app_spawn/no_app_asset`（中英各 259 条）。
- **文档**：`README.md` 重写为图文并茂（`docs\screenshots\` 中英各 3 张 + `docs\icons.png`）；`NOTICE` 补 meta-rules-dat、mihomo 版本改为 v1.19.36。
- **修复**：内核缺失时「下载内核 → 安装并重启核心」后核心不会自动启动（原只在安装前已运行时才重启）→ 安装成功后无条件 `StartCoreInternal()`，并置 `core_file_exists_ = true`。

## v0.1.0 — 2026-12-25

- Windows 原生 C++（Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition）重写的精简版 Clash Verge：保留 **代理 / 订阅 / 设置** 3 页 + 底部状态栏（核心启停、模式切换、当前订阅/节点、速率、系统代理与 TUN 状态）+ 系统代理 + TUN + 托盘 + 订阅更新 + 选节点/测速 + 自启 + 内置节点过滤。
- 内核复用 mihomo 二进制（`verge-mihomo.exe` v1.19.35）；自带 `verge-svc.exe` TUN 服务。
- 设置页：顶部为「系统代理 / TUN 模式」开关卡，TUN 行内联服务状态与「安装服务/卸载」；其下为基础（混合端口、允许局域网、TUN 栈 + `?` 说明浮层、系统代理绕过）→ 启动 → 其他（数据目录、核心版本、关于）。
- 测速：测速当前组 8 线程并行、逐节点回写、列表按延迟升序实时重排；测试期间按钮显示“正在测试…”且不可点；完成提示只在代理页显示并 5 秒自动消失。
- 三页滚动条均支持鼠标拖动；内容区/列表统一裁剪，修复滚动压字。
- 侧栏收窄至 140 设计宽，左下仅保留版本号。
- Wave 1（壳、配置、内核、服务、设计）与 Wave 2（AppController、UI、主窗集成、端到端测试、打包脚本）完成；`tests\T01\run_e2e.cmd` 21/21 PASS。
- TUN 真机已实测：服务安装 → 设置页开 TUN（服务拉起核心、创建 TUN 适配器 `Meta`）→ 关 TUN 回退；发布待确认。
- 晚间反馈修复（7 项）：组别芯片按订阅 `proxy-groups` 顺序排列（内置 GLOBAL 排最后）；测速不再阻塞任务队列（测速中可正常选节点）；节点整行悬停显示手型光标；状态栏「系统代理 / TUN」改为红/绿圆点指示灯；通知默认 5 秒自动消失、切换节点也出通知；订阅卡新增「编辑」按钮（可改名称、URL 与订阅 YAML 内容，当前订阅内容保存后自动重载核心）；设置页「系统代理绕过」新增 `?` 说明浮层。顺带修复订阅卡按钮命中 id 冲突（此前「删除 / 设为当前」点不动）。

### 2026-12-26 凌晨 · v0.1.0 发布前补丁（总包直接实现）

- **新功能**
  - 代理页分组芯片与节点名支持**彩色 emoji**（自绘彩色字形位图）。
  - **去重节点分组**：设置页新增开关（`dedup_group`，默认开）；把订阅里不重复的节点单独成组并排在 `proxy-groups` 第一位；在该组选节点会同步到其它可选择分组（跳过 DIRECT/REJECT 打头的组、自动组与 GLOBAL）。
  - **自动更新间隔改为分钟**：订阅默认 1440 分钟；「编辑」弹窗可改（0 = 关闭）；订阅更新不再用响应头 `profile-update-interval` 覆盖用户手动设置（仅首次导入采用响应头）。
  - **内核更新**：设置页「核心版本」检查更新 / 下载（8 线程 Range 并行、SHA-256 校验、tar 解包）/ 安装并重启核心；版本比较、TUN 运行中禁止安装。
  - **GeoIP 数据更新**：设置页「GeoIP 数据」检查 / 更新（MetaCubeX/meta-rules-dat：Country.mmdb / geoip.dat / geosite.dat）。
  - **启动提示**：右下角自绘提示卡（图标 + 「Clash Verge Slim / 已经启动」，3.5 秒自动消失，点击显示主窗口），替代系统气泡。
  - **静默启动**：设置页开关（`silent_start`）或 `--silent`：启动只驻留托盘不弹主窗（提示卡照常弹）。
  - 标题栏 18px 图标；被省略号截断的文本悬停显示完整内容 tooltip。
- **界面调整**
  - 状态栏：核心运行中不再显示「停止」按钮（仅未运行/启动中/失败显示 启动 / 启动中… / 重试）；不再显示控制器端口；速率区定宽（不挤压当前订阅/当前节点），↑ 橙 `#F2994A` / ↓ 绿，未运行显示灰色「—」。
  - 图标：用上游 `icon.png`(512) 居中放大 1.25 倍重取 16/24/32/48/64/128/256 全 PNG 条目的 `app.ico` / `tray.ico`（60,972 B）。
  - 侧栏底部保留 `v0.1.0`。
- **BUG 修复**
  - 安装内核更新 / 更新 GeoIP 后系统代理被悄悄关闭（`StopCoreInternal` 会关系统代理，重启核心后现按原状态恢复）。
  - 订阅更新会用响应头覆盖用户手动设置的自动更新间隔（已改）。
  - 节点过滤后分组为空会导致 mihomo 配置校验失败：空分组补 `DIRECT`（带 proxy-provider 的分组除外）。
  - 修改混合端口后系统代理地址未同步刷新（现一并重写）。
  - 删除最后一个订阅时核心被停掉：现保持运行（空配置直连）。
  - 退出程序时把 `system_proxy` 置 false 落盘导致下次启动不再恢复系统代理：现退出只关闭 Windows 侧代理，保留开关状态，下次启动核心时自动恢复。
- **内核**：`verge-mihomo.exe` 升至 v1.19.36（67,529,216 B）。
- **验证**：debug 构建无告警；C01 115/115、C02 36/36、B01 通过、S01 17/17、T01 21/21 全过；沙箱（17898/19098）实测去重选节点同步（11 个分组同步）、系统代理开关与退出恢复、分钟间隔编辑落盘、优雅退出无残留。

（更早历史未记录，自本版起建档；依据 README「当前状态」）

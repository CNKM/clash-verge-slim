# Clash Verge Native — 完整工作计划 v2（并发波次版）

更新：2026-12-24 23:50 · 维护：总包（主会话）· 状态：待用户确认

## 1. 目标与最终验收

把 Clash Verge Rev 重建为 Windows 原生 C++ 精简版 **Clash Verge Native**（仓库 `clash-verge-native`，GPL-3.0，非官方衍生）：
- 继续复用 mihomo 二进制（`verge-mihomo.exe`）做代理/TUN/协议/规则内核；
- C++ 重写外壳：Win32 + D3D11 + D2D1.1 + DWrite + DirectComposition 自绘界面（零 UI 第三方库）；
- 只保留：主页 / 代理 / 订阅 / 设置 4 页 + 系统代理 + TUN + 托盘 + 订阅更新 + 选节点/测速 + 自启 + 内置节点过滤；
- 砍掉：脚本/合并/连接页/规则页/日志页/WebDAV/更新器/多语言/主题/UWP/Tailscale/热键等。

最终验收（发布前逐条过）：
- **A 日常代理**：导入订阅 → 更新 → 选节点 → 系统代理开 → 浏览器/curl 走代理；退出后系统代理恢复。
- **B 代理页**：分组展示、选节点、单节点/整组测速、模式切换（规则/全局/直连）、搜索。
- **C 订阅页**：URL/本地文件导入、更新、设为当前、删除、流量与到期显示；可选从现有 Clash Verge 导入。
- **D TUN**：安装服务（UAC）→ 开 TUN → 出口 IP 变化；关 TUN 恢复；服务异常/未装时自动关 TUN 并回退 sidecar。
- **E 稳定性**：单实例；强杀/崩溃后重启能清理残留 mihomo、恢复系统代理；端口冲突有明确提示。
- **F 交付物**：`ClashVergeNative.exe`、`verge-svc.exe`、随包 `verge-mihomo.exe`、README、LICENSE（GPL-3.0）、NOTICE（上游署名）、发布 zip；GitHub 发布仅在用户明确喊「发布」后执行。

## 2. 架构与数据流

```
ClashVergeNative.exe (GUI, Win32+D2D)
  ├─ 读/写 data dir：settings.yaml、profiles.yaml、profiles\<uid>.yaml、runtime.yaml、logs\*.log
  ├─ 生成 runtime.yaml（profile YAML + 覆盖键 + 节点过滤）
  ├─ sidecar：直接拉起 verge-mihomo.exe -d <data> -f <runtime.yaml>
  ├─ 控制：HTTP/WS 127.0.0.1:19097（Bearer secret，WinHTTP）
  ├─ 系统代理：HKCU Internet Settings + WinINet 刷新 + 备份/恢复 guard
  └─ TUN：\\.\pipe\clash-verge-native-svc → verge-svc.exe（SYSTEM）→ 拉起 mihomo
verge-svc.exe (Windows 服务)
  └─ 命名管道 IPC：4 字节 LE 长度 + UTF-8 JSON；ping/stage/start/stop/status
数据目录：%APPDATA%\ClashVergeNative（测试用 env CVN_APP_DIR 指到沙箱）
核心：<exe 目录>\verge-mihomo.exe（env CVN_CORE_PATH 覆盖）
```

约定细节见 `agents\_shared\contract.md`（唯一契约源，只有总包能改）。

## 3. 角色与文件所有权

| 波次 | 代号 | 角色 | 文件所有权 |
| --- | --- | --- | --- |
| W1 | B01 | 基础架构师 | build.cmd、res\、src\render\、src\platform\、src\ui\main\、src\ui\widgets\（基础控件）、src\ui\pages\（占位）、README.md、LICENSE、tests\B01\ |
| W1 | C01 | 配置开发 | src\core\settings.*、profiles.*、runtime_config.*、node_filter.*、yaml_util.*、src\third_party\yaml-cpp\、src\third_party\nlohmann\、tests\C01\ |
| W1 | C02 | 控制开发 | src\core\mihomo_client.*、core_process.*、sysproxy.*、autostart.*、tests\C02\ |
| W1 | S01 | 服务/TUN 开发 | src\service\、build-service.cmd、tests\S01\ |
| W1 | D01 | 界面设计 | agents\D01\output.md（只文档） |
| W2 | A01 | 应用集成 | src\core\app_controller.*、src\core\notice.*、tests\A01\ |
| W2 | U01 | UI 实现 | src\ui\pages\*、src\ui\widgets\*（新增控件） |
| W2 | T01 | 测试工程 | tests\T01\（端到端脚本、uitest 场景、REPORT.md） |
| W2 | P01 | 发布工程 | packaging\、build-release.cmd、NOTICE、scripts\release\、发布说明草稿 |
| W3 | S02 | TUN 真机 | 修复服务/TUN 缺陷（与 S01 源码同权，仅在 W3 生效） |
| 全程 | 总包 | 编排/验收 | agents\_shared\、agents\inbox\、契约、最终整合修复、对外汇报 |

规则：每个子任务只写自己名下文件；接口变更写进自己 `output.md` 的「接口变更请求」；子任务不直接问用户，疑问进回执由总包汇总。

## 4. 执行波次与验收闸门

### Wave 1 — 基础板块（立即并发，5 个后台任务）
| 代号 | 交付 | 验收标准 |
| --- | --- | --- |
| B01 | `build\ClashVergeNative.exe` 空壳：无边框深色主窗 + 4 项导航占位 + 托盘 + 单实例 + `--selftest` 截图 | build.cmd 编译通过；窗口/托盘可见；截图落盘；暴露页面接口供 U01 使用 |
| C01 | settings/profiles/订阅更新/runtime 生成/节点过滤 + yaml-cpp、nlohmann | `tests\C01` 全 PASS；output 含字段表、覆盖键表、示例、API |
| C02 | controller REST/WS 客户端、核心进程、系统代理、自启 | 沙箱（17897/19097）实测 PASS；无残留进程；不动系统代理 |
| S01 | `build\verge-svc.exe` + 管道 IPC + 安装/卸载模式 + TUN 方案文档 | `--console` 模式 ping/stage/start/stop/status 测试 PASS；不装服务 |
| D01 | 4 页 UI/交互/设计 token 规格 | 每页线框图 + 控件/状态/文案 + token 表 |

**Gate G1（总包）**：逐项验收 Wave 1 的 output + 回执 + 测试证据；合格→验收通过并 remove 对应任务；不合格→写退回原因（`agents\inbox\<代号>.reject.md`），重新派发或追加修复任务，直到通过。

### Wave 2 — 应用层与界面（G1 通过后并发，4 个后台任务）
| 代号 | 交付 | 验收标准 |
| --- | --- | --- |
| A01 | `AppController`：启动/恢复/核心启停/订阅/选节点/测速/模式/系统代理/TUN 命令 + 状态快照 + notice 队列 | `tests\A01` 沙箱集成测试 PASS；output 含 AppState/命令/事件 API |
| U01 | 4 页 D2D 自绘界面 + 控件 + 弹窗 + toast + 状态绑定 | 4 页截图通过自检；`--uitest` 走通切页/开关/选节点；符合 D01 规格 |
| T01 | 端到端脚本（沙箱启动、导入本地订阅、核心就绪、系统代理校验、崩溃恢复、服务 console 复核）+ `--uitest` 场景 + `tests\T01\REPORT.md` | 脚本可重复运行并留报告；缺陷清单进回执 |
| P01 | `packaging\stage-release.ps1`、`build-release.cmd`、zip、NOTICE、发布说明草稿、GitHub REST 发布脚本（不执行） | 产出 `build\release\ClashVergeNative-<ver>\` 与 zip；dry-run 通过 |

**Gate G2（总包 + 端到端）**：沙箱里跑通「订阅→runtime→mihomo→controller→UI 状态」全链路；UI 截图与 uitest 通过；系统代理开关与恢复验证；缺陷退回修复。

### Wave 3 — TUN 真机验收（与用户一起）
- 派 S02（或 S01 续作）：装服务（UAC，用户批准）→ 开 TUN → 出口 IP 验证 → 关 TUN/停服务回退 sidecar → 卸载服务；修复暴露的问题。
- **Gate G3**：TUN 开关、回退、卸载全部实测通过，现有 Clash Verge 不受影响。

### Wave 4 — 收尾与发布
- 总包：最终 selftest/uitest、清理、打包 zip、README/NOTICE 校对、发布说明；**只有用户明确喊「发布」才执行 GitHub 发布**（REST API）。

## 5. 协调与验收规则
1. 每个子任务：读 `agents\<代号>\prompt.md` + `input.md`（不存在则等待护栏）→ 干活 → 写 `agents\<代号>\output.md` + 回执 `agents\inbox\<代号>.report.md`（状态/摘要/产出/待确认/异常）→ 停止。
2. 总包值守：后台值守进程盯 `agents\inbox\*.report.md`，一次长等待被叫醒（不轮询）；等待期间做验收、契约维护、下一波 input 编写。
3. 每棒验收，不合格退回；验收通过立即 `background_task op=remove`（op=list 清零）。
4. 共享契约只有总包能改；子任务接口变更走 output 的「接口变更请求」，由总包裁决并同步契约。
5. 构建口径：默认 debug（build.cmd / build-service.cmd）；绝不 build-release，除非用户喊「发布」。

## 6. 风险与红线
- 本机 Clash Verge 2.6.0 在跑（7897 监听、系统代理开、TUN 关、服务未装）：全程沙箱目录 + 17897/19097 等测试端口；不碰现有配置/进程/系统代理/服务。
- TUN 需要管理员/服务（阶段 5 与用户一起做，UAC 由用户批准）；wintun 内嵌于 verge-mihomo.exe 待阶段 5 首验。
- 上游 GPL-3.0-only：衍生版 GPL-3.0 开源并保留署名，README 注明非官方衍生。
- 第三方库仅 yaml-cpp + nlohmann/json（MIT，静态），UI 零第三方库。
- 现有偏好：先确认后执行；调 computer 先告知；只在明确喊 build 时构建（本计划中 debug 构建用于自测，已写入契约；release 必须用户喊）。

## 7. 里程碑
- **M1 = G1**：底座、配置、控制、服务、UI 规格就绪（Wave 1 验收通过）。
- **M2 = G2**：应用层 + 4 页 UI 接通，沙箱端到端代理可用。
- **M3 = G3**：TUN 真机验收通过。
- **M4**：打包/文档就绪，等用户喊「发布」。

## 8. 变更记录
- v1（23:38）：初版阶段式计划（0-6 阶段）。
- v2（23:50）：按用户要求重定义完整工作计划；总包只做编排/验收；改为 Wave 1-4 并发波次 + G1-G3 验收闸门；新增 Wave 2 角色 A01/U01/T01/P01 与 Wave 3 S02。

- v2.1（2026-12-25 00:40）：Wave 2 由总包直接实现并验收：A01/U01/主窗集成/T01（21/21 PASS）/P01 脚本与文档完成；debug 构建与四页截图核验通过；Wave 3（TUN 真机）与 Wave 4（发布）留待用户。

- v2.2（2026-12-25 20:55）：三页布局 + 底部状态栏落地（取消主页）；设置页重组（系统代理/TUN 置顶、TUN 行内联服务状态与安装/卸载、TUN 栈 ? 说明浮层）；并行测速 + 延迟升序实时重排 + 按钮锁定；三页滚动条可拖动；测速通知仅代理页并 5s 自动消失；侧栏收窄 140、去 GPL 行。TUN 真机两次开通过（service.log staged/core started、Meta 适配器 Up、tun:true），关 TUN 回退正常但耗时 20–30s 待优化；沙箱节点不可达致开 TUN 断网，用户自行测试 TUN。C01 115/115；C02/B01/T01 待收尾重跑。
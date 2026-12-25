# Clash Verge Native — 并发开发契约（总包维护，2026-12-24）

## 0. 总包任务定义
总包（主会话）不直接写实现代码：负责架构与契约、拆解与派发后台子任务、写 input、盯回执、验收、整合、向用户汇报。

## 1. 路径
- 项目根：`F:\VAI\home\dev\clash-verge-native`
- 上游素材：`F:\VAI\home\temp\clash-verge-plan\upstream`（已 checkout：`src-tauri\src`、`crates`、`src\pages`、`src\locales\zh`、`src\components\{home,proxy,profile,setting,layout}`、`src-tauri\packages\windows`）
- 上游服务仓库：`F:\VAI\home\temp\clash-verge-plan\service-repo`（已 checkout `src`）
- 本机 Clash Verge 2.6.0：`D:\Program Files\Clash Verge`（`verge-mihomo.exe` = Mihomo Meta v1.19.35）
- 本机配置（只读、输出脱敏）：`%APPDATA%\io.github.clash-verge-rev.clash-verge-rev`
- 测试沙箱：`F:\VAI\home\temp\clash-verge-plan\sandbox-<代号>`（`CVN_APP_DIR` 指向它）
- 外网下载：`curl.exe -x http://127.0.0.1:7897`

## 2. 技术基线
- 按 `F:\VAI\home\README.md` 第八节：Win32 + D3D11 + D2D1.1 + DWrite + DirectComposition，无边框自绘，MSVC C++20，`/O2 /MT /EHsc /utf-8 /std:c++20 /DUNICODE /D_UNICODE /W3 /wd4002`，`build.cmd` 直调 `cl`。
- 只做 debug 构建与 debug 产物测试；绝不跑 build-release。唯一输出目录 `build\`。
- 链接库：`d3d11 dxgi dcomp d2d1 dwrite uuid ole32 oleaut32 shcore shell32 advapi32 user32 gdi32 winhttp wininet bcrypt`。
- 数据解析第三方：yaml-cpp + nlohmann/json（MIT，静态，放 `src\third_party\`）。UI 仍零第三方库。

## 3. 目录与文件所有权（只写自己名下）
- 总包：`agents\_shared\`、`agents\inbox\`、最终整合修复
- B01：`build.cmd`、`res\`、`src\render\`、`src\platform\`、`src\ui\main\`、`src\ui\widgets\`、`src\ui\pages\`（仅壳占位）、`README.md`、`LICENSE`、`tests\B01\`
- C01：`src\core\settings.*`、`profiles.*`、`runtime_config.*`、`node_filter.*`、`yaml_util.*`、`src\third_party\yaml-cpp\`、`src\third_party\nlohmann\`、`tests\C01\`
- C02：`src\core\mihomo_client.*`、`core_process.*`、`sysproxy.*`、`autostart.*`、`tests\C02\`
- S01：`src\service\`、`build-service.cmd`、`tests\S01\`
- D01：`agents\D01\output.md`
- 每个角色：`agents\<代号>\prompt.md`、`input.md`、`output.md`，回执 `agents\inbox\<代号>.report.md`
- 禁止改别人文件；需要别人接口改动 → 写进自己 `output.md` 的「接口变更请求」节。

## 4. 构建
- `build.cmd` → `build\ClashVergeNative.exe`：`src\render\*.cpp`、`src\core\*.cpp`、`src\platform\*.cpp`、`src\ui\main\*.cpp`、`src\ui\widgets\*.cpp`、`src\ui\pages\*.cpp`、`src\third_party\yaml-cpp\src\*.cpp`（存在才编）。
- `build-service.cmd` → `build\verge-svc.exe`。
- 各角色自测编译放 `build\tests\<代号>\`，不得改 `build.cmd` / `build-service.cmd`（B01/S01 各自除外）。

## 5. 数据目录（默认 `%APPDATA%\ClashVergeNative`，env `CVN_APP_DIR` 覆盖）
`settings.yaml`、`profiles.yaml`、`profiles\<uid>.yaml`、`runtime.yaml`、`logs\core.log`、`logs\app.log`、`sysproxy_backup.txt`

## 6. 约定值
- 默认 mixed-port 7897、controller `127.0.0.1:19097`、secret 每次启动随机 hex（写进 runtime.yaml）
- 核心路径默认 `<exe 目录>\verge-mihomo.exe`，env `CVN_CORE_PATH` 覆盖；启动 `-d <data> -f <runtime.yaml>`；预检 `-t -f`
- TUN 运行时：核心由 `verge-svc.exe`（SYSTEM）拉起；服务未装则 TUN 不可用并自动关 TUN 回退 sidecar
- 服务管道：`\\.\pipe\clash-verge-native-svc`；4 字节 LE 长度 + UTF-8 JSON；命令 ping/stage/start/stop/status

## 7. 模块接口约定（命名空间 `cvn`；G1 已按 C01/C02/S01 实际接口同步）
- `yaml_util.h`：toUtf8/toWide/joinPath/ensureDir/dataDir()（env `CVN_APP_DIR` 优先，否则 `%APPDATA%\ClashVergeNative`，自动建 `profiles\`、`logs\`）/readFileUtf8/writeFileAtomic/loadYamlFile/saveYamlFile
- `settings.h`：`struct Settings{int mixed_port=7897; bool allow_lan=false; bool system_proxy=false; bool tun=false; std::wstring tun_stack=L"system"; bool auto_launch=false; bool silent_start=false; std::wstring system_proxy_bypass; int controller_port=19097; std::wstring mode=L"rule"; std::wstring log_level=L"info"; std::vector<FilterRule> node_filters;};` `defaultSettings()/loadSettings(dataDir,err*)/saveSettings(dataDir,s,err*)`
- `node_filter.h`：`struct FilterRule{enum class Kind{NamePrefix,NameContains,ServerEquals} kind; std::wstring value;};` `applyNodeFilter(YAML::Node&, rules)` → 剔除数
- `profiles.h`：`struct Profile{uid,type,name,file,url,updated; bool has_extra; ProfileExtra extra; int update_interval_minutes=1440; bool allow_auto_update=true;}` `Profiles{current, items}`；`loadProfiles/saveProfiles/currentProfile/importFromUrl/importFromFile/updateProfile/setCurrent/removeProfile/importFromClashVergeDir`（只支持 remote/local；写回丢弃上游 `selected` 等未建模字段）
- `runtime_config.h`：`struct RuntimeResult{bool ok; std::wstring error,path,secret; int removed_nodes=0;};` `buildRuntimeConfig(const Settings&, const Profiles&, dataDir)`
- `mihomo_client.h`：`ApiResult`（定义于此，sysproxy/autostart 复用）；Version/Proxies/SelectProxy/Delay/GetConfigs/SetMode/Reload/CloseAllConnections/TrafficLoop；`GetConfigs().tun.stack` 在 TUN 关时返回 `"Mips"` 占位，仅 `tun_enable==true` 时使用
- `core_process.h`：`CoreProcess::Start(core_path, data_dir, config_path, log_path)`、Stop/IsRunning/WaitReady、`IsTcpPortListening(int port)`；应用层 Start 前须先 `IsTcpPortListening(controller_port)` 预检（控制器端口被占时 mihomo 不退出但 controller 不可用）
- `sysproxy.h`：Enable/Disable/RestoreIfDirty（复用 `ApiResult`）
- `autostart.h`：SetEnabled/IsEnabled（复用 `ApiResult`）
- `service`（S01）：pipe `\\.\pipe\clash-verge-native-svc`，4 字节 LE 长度 + UTF-8 JSON，`{"cmd":"ping|stage|start|stop|status|shutdown",...}` → `{"ok","error","data"}`；`stage` 校验 core 文件名含 `mihomo` 且 `.exe`；建议 GUI 用短连接；核心日志 `<data_dir>\logs\core.log`，服务日志 `<data_dir>\logs\service.log`（未 stage 时 `C:\ProgramData\ClashVergeNative\logs\service.log`）

## 8. 节点过滤（用户已确认）
内置规则替代 JS 脚本；默认规则示例：NamePrefix「拉取于」、ServerEquals「8.8.8.8」；过滤 proxies 时同步从 `proxy-groups[].proxies` 删除被剔除节点名。

## 9. 红线
- 不碰运行中的 `clash-verge` / `verge-mihomo`（pid 5476）；不用端口 7897/7898/7899/9097 做测试；不动系统代理（sysproxy 实测只做读/恢复校验）；不安装/启动服务（阶段 5 与用户一起做）；不改 `%APPDATA%\io.github.clash-verge-rev.clash-verge-rev`；不写 home 根目录。
- 子任务不直接问用户；疑问写回执，由总包汇总。
- 结束前写 `agents\<代号>\output.md` 与 `agents\inbox\<代号>.report.md`（状态：完成/受阻/待确认/异常；摘要；产出路径；接口变更请求；待确认项）。

## 10. 许可
上游 GPL-3.0-only；本项目 GPL-3.0，README 注明基于 clash-verge-rev 的非官方衍生并保留上游署名。

## 11. G1 接口变更记录（2026-12-25 00:07，总包裁决）
- 构建：链接库补 `windowscodecs.lib`（WIC 存 PNG）、`ws2_32.lib`（IsTcpPortListening）；编译选项补 `/DYAML_CPP_STATIC_DEFINE /wd4251 /wd4273 /wd4275`。
- C01：`Settings` 增 `mode`、`log_level`；`Profile` 增 `update_interval_minutes`、`allow_auto_update`；`saveProfiles` 写回不保留上游未建模字段（selected/desc 等）——接受。
- C02：`ApiResult` 定义在 `mihomo_client.h`；`core_process.h` 增 `IsTcpPortListening(int)`；`CoreProcess::Start(core_path, data_dir, config_path, log_path)`；TUN 关时 `GetConfigs().tun.stack` 返回 "Mips" 占位（仅 tun_enable==true 使用）；应用层 Start 前必须预检 controller 端口。
- S01：管道 `\\.\pipe\clash-verge-native-svc`，短连接；命令 ping/stage/start/stop/status（shutdown 仅 --console）；stage 校验 core 文件名含 `mihomo`；TUN 流程/回退见 `agents\S01\output.md`。
- B01：`src\ui\pages\pages.h` 页面接口（PageId/Page/PageCallbacks/PageDrawEnv/CreatePage）；U01 只需替换 `CreatePage` 实现；`--uitest` 与 `--selftest` 同逻辑出图。
- 产品裁决（总包，用户睡眠期间）：主窗关闭按钮（WM_CLOSE）→ 隐藏到托盘（保持核心/代理运行）；托盘菜单「退出」才真正停止核心、恢复系统代理、关 TUN 并退出。A01/U01 按此实现。

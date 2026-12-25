# C02 输入：mihomo 控制客户端 + 核心进程 + 系统代理 + 自启

必读：`agents\_shared\contract.md`；上游参考（按需）：
`temp\clash-verge-plan\upstream\src-tauri\src\core\sysopt.rs`、`feat\proxy.rs`、`utils\connections_stream.rs`、`core\manager\lifecycle.rs`。
核心：`D:\Program Files\Clash Verge\verge-mihomo.exe`（Mihomo Meta v1.19.35，已确认 `-v` 可跑）。
沙箱：`F:\VAI\home\temp\clash-verge-plan\sandbox-C02`（`CVN_APP_DIR`）。

## 交付文件（自己名下）
1. **src\core\mihomo_client.h/.cpp**（winhttp.lib）：
   - base `http://127.0.0.1:<port>`，头 `Authorization: Bearer <secret>`；
   - `Version()`（GET /version）、`Proxies()`（GET /proxies，精简返回 groups[name,type,now,all] 与 nodes[name,type,delay]）、`SelectProxy(group,node)`（PUT /proxies/{urlencode}，body `{"name":node}`）、`Delay(name,url,timeout_ms)`（GET /proxies/{name}/delay?url=...&timeout=...）、`GetConfigs()`、`SetMode(mode)`（PATCH /configs `{"mode":...}`）、`Reload(path)`（PUT /configs?force=true `{"path":...}`）、`CloseAllConnections()`（DELETE /connections）、`TrafficLoop(callback)`（WinHttpWebSocket 连 `/traffic`，回调 up/down，可停止）。
   - JSON 用 nlohmann（`src\third_party\nlohmann\json.hpp`，C01 负责放置；若暂缺可先声明并在 output 说明）。
   - 错误返回结构统一（ok/error/http_status），超时合理（普通 5s，测速按参数）。
2. **src\core\core_process.h/.cpp**：
   - `Start(dataDir, configPath, corePath, logPath)`：`CreateProcessW`，`CREATE_NO_WINDOW`，stdout/stderr 重定向 append 到 `logPath`，不继承无关句柄；
   - `Stop()`：TerminateProcess + Wait（若优雅退出不可用，实测说明）；`IsRunning()`、`GetPid()`、`WaitReady(port, secret, timeout_ms)`（轮询 `/version`）；
   - 端口占用/核心不存在给明确错误。
3. **src\core\sysproxy.h/.cpp**：
   - `Enable(host, port, bypass)`：写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Internet Settings` 的 ProxyEnable/ProxyServer/ProxyOverride，`InternetSetOptionW` INTERNET_OPTION_SETTINGS_CHANGED + REFRESH；
   - `Disable()`、`BackupTo(path)`、`RestoreIfDirty(path)`（启动时若存在备份文件则恢复并删备份）；
   - 默认 bypass：`<local>;localhost;127.*;10.*;172.16.*;192.168.*;169.254.*`。
4. **src\core\autostart.h/.cpp**：`HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 值 `ClashVergeNative` = `"<exe>" --silent`；`SetEnabled/IsEnabled`。
5. **tests\C02**：沙箱最小配置（mixed-port 17897、external-controller `127.0.0.1:19097`、secret `test-secret`、一个 direct + 一个 selector 测试组 + 一条规则）；流程：启动 core → WaitReady → version/proxies/select/delay/configs 切 mode 再切回/reload → Stop → 确认端口释放、无残留进程；打印 PASS/FAIL；测试结束必须清理 core 进程。

## 验收与约束
- 测试 PASS；`output.md` 记实测响应样例（截断）、API 最终签名、错误/超时策略、端口冲突与退出方式结论、接口变更请求、待确认项。
- **不**实际切换系统代理做实测（只读校验 + 用假数据测备份/恢复逻辑）；不碰现有 `clash-verge` / `verge-mihomo`（pid 5476）；不用 7897/7898/7899/9097；不改 build.cmd；不写 UI/配置模块。
- 回执：`agents\inbox\C02.report.md`。

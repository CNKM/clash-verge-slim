# C02 输出：mihomo 控制客户端 + 核心进程 + 系统代理 + 自启

状态：完成（沙箱实测 PASS 36 / FAIL 0）

## 1. 交付文件（均在 C02 名下）
| 文件 | 说明 |
| --- | --- |
| `src\core\mihomo_client.h/.cpp` | mihomo external-controller REST + `/traffic` WebSocket 客户端（WinHTTP） |
| `src\core\core_process.h/.cpp` | sidecar 核心进程启动/停止/健康检查 + `IsTcpPortListening` 辅助 |
| `src\core\sysproxy.h/.cpp` | 系统代理注册表读写 + WinINet 刷新 + 备份/恢复 guard（含纯序列化函数供单测） |
| `src\core\autostart.h/.cpp` | HKCU Run 开机自启（值名 `ClashVergeNative`） |
| `tests\C02\test_c02.cpp` | 沙箱集成测试（本地 204 服务 + mihomo 17897/19097） |
| `tests\C02\build_test.cmd` | 测试编译脚本 → `build\tests\C02\test_c02.exe`（505,344 B，debug） |

## 2. 最终 API（命名空间 `cvn`）

`mihomo_client.h`：
```cpp
struct ApiResult { bool ok; int http_status; std::string error; static Ok(int=200); static Fail(err, status=0); };
struct MihomoVersion { std::string version; bool meta; };
struct ProxyGroupInfo { std::wstring name, type, now; std::vector<std::wstring> all; };
struct ProxyNodeInfo  { std::wstring name, type; int delay = 0; };
struct ProxiesSnapshot { std::vector<ProxyGroupInfo> groups; std::vector<ProxyNodeInfo> nodes; };
struct ConfigSnapshot { std::wstring mode; int mixed_port; bool allow_lan; bool tun_enable; std::wstring tun_stack; };
struct TrafficSample { uint64_t up, down; };

class MihomoClient {
  MihomoClient(std::wstring host, int port, std::wstring secret);
  ApiResult Version(MihomoVersion*) const;
  ApiResult Proxies(ProxiesSnapshot*) const;
  ApiResult SelectProxy(const std::wstring& group, const std::wstring& node) const;
  ApiResult Delay(const std::wstring& name, const std::wstring& url, int timeout_ms, int* delay_ms) const;
  ApiResult GetConfigs(ConfigSnapshot*) const;
  ApiResult SetMode(const std::wstring& mode) const;
  ApiResult Reload(const std::wstring& config_path) const;
  ApiResult CloseAllConnections() const;
  bool TrafficLoop(const std::function<void(const TrafficSample&)>& cb, std::atomic<bool>* stop_flag) const;
};
```
`core_process.h`：
```cpp
struct ProcessStartResult { bool ok; std::string error; DWORD pid; };
class CoreProcess {
  ProcessStartResult Start(const std::wstring& core_path, const std::wstring& data_dir,
                           const std::wstring& config_path, const std::wstring& log_path);
  void Stop(); bool IsRunning() const; DWORD GetPid() const;
  bool WaitReady(int controller_port, const std::wstring& secret, int timeout_ms);
};
bool IsTcpPortListening(int port);   // 只读辅助，应用层在 Start 前预检 controller/mixed 端口
```
`sysproxy.h`：
```cpp
struct SysProxyState { bool enable; std::wstring server; std::wstring override_; };
class SysProxy {
  static ApiResult Enable(const std::wstring& host, int port, const std::wstring& bypass);
  static ApiResult Disable();
  static ApiResult BackupTo(const std::wstring& path);        // 已有备份则不覆盖（保留最初状态）
  static ApiResult RestoreIfDirty(const std::wstring& path);  // 有备份则恢复、刷新、删除文件
  static bool IsEnabled(); static bool ReadState(SysProxyState*);
  static std::wstring DefaultBypass();                        // <local>;localhost;127.*;10.*;172.16.*;192.168.*;169.254.*
  static std::string SerializeState(const SysProxyState&);    // 纯函数，供单测
  static bool ParseState(const std::string&, SysProxyState*);
};
```
`autostart.h`：
```cpp
class AutoStart {
  static ApiResult SetEnabled(bool enabled, const std::wstring& exe_path); // 值 = "<exe>" --silent
  static bool IsEnabled();
  static std::wstring BuildCommand(const std::wstring& exe_path);          // 纯函数，供单测
};
```

## 3. 沙箱实测记录
命令：
```
cmd /c F:\VAI\home\dev\clash-verge-native\tests\C02\build_test.cmd
set CVN_APP_DIR=F:\VAI\home\temp\clash-verge-plan\sandbox-C02
build\tests\C02\test_c02.exe
```
结果：**PASS 36 / FAIL 0**，输出存 `temp\clash-verge-plan\sandbox-C02\test_run.txt`。
沙箱配置：`sandbox-C02\data\runtime.yaml`（mixed-port 17897、external-controller 127.0.0.1:19097、secret test-secret、selector 组 TestGroup=[DIRECT,REJECT]）；日志 `sandbox-C02\data\logs\core.log`。
覆盖：Start → WaitReady → Version/Proxies → SelectProxy 双向切换 → Delay（本地 204 服务，1ms）→ GetConfigs → SetMode global/rule → Reload → CloseAllConnections → TrafficLoop 收到 2 帧 → Stop → 端口 19097/17897 释放、pid 无残留；SysProxy 只读读取 + 假数据序列化/解析 + BackupTo 写文件 + RestoreIfDirty 干净时 no-op；AutoStart 纯函数与只读查询。
测试后仅剩原有 `verge-mihomo`（pid 5476，属于本机 Clash Verge），未被触碰；未用 7897/7898/7899/9097。

响应样例（截断，原件在 `sandbox-C02\samples\`）：
- `GET /version` → `{"meta":true,"version":"v1.19.35"}`
- `GET /configs` → `{"port":0,...,"mixed-port":17897,"tun":{"enable":false,"device":"","stack":"Mips",...},"allow-lan":false,...,"mode":"rule",...}`
- `GET /proxies` → `{"proxies":{"DIRECT":{...,"type":"Direct"},"GLOBAL":{"all":["DIRECT","REJECT","TestGroup"],"now":"DIRECT","type":"Selector"},"TestGroup":{"all":["DIRECT","REJECT"],"now":"DIRECT","type":"Selector"},...}}`；实测顶层还含内置项 `COMPATIBLE/DIRECT/GLOBAL/PASS/PASS-RULE/REJECT/REJECT-DROP`（`Proxies()` 按「有 all 数组 → group，否则 → node」分类；本次 groups=2、nodes=6）。
- `GET /proxies/DIRECT/delay?url=...&timeout=3000` → `{"delay":1}`
- `PUT /proxies/TestGroup` body `{"name":"REJECT"}` → 204；`PATCH /configs` body `{"mode":"global"}` → 204；`PUT /configs?force=true` body `{"path":"..."}` → 204；`DELETE /connections` → 204。
- `WS /traffic`（101 升级）→ 文本帧 `{"up":<n>,"down":<n>}`，约 1 帧/秒；测试 1.5s 内收到 2 帧。

## 4. 错误 / 超时策略
- WinHTTP 会话按请求创建，`WINHTTP_ACCESS_TYPE_NO_PROXY`（loopback 控制器不走系统代理）。
- 超时：resolve 2s、connect 2s、send 5s；receive：`/version` 3s、`/proxies` 5s、选节点 5s、`/configs` GET 4s、PATCH 5s、`Reload` 10s、`DELETE /connections` 5s、`Delay` = timeout_ms + 4s、`/traffic` receive 10s。
- 返回统一 `ApiResult{ok, http_status, error}`；非 2xx → `HTTP <status>: <body 前 300 字节>`；Win32 错误带错误码与系统消息；JSON 解析失败单独报错。
- `SelectProxy`/`Delay` 的节点名与 `Reload` 的路径按 UTF-8 JSON 转义；路径段做 UTF-8 百分号编码（中文组名可用）。
- `Reload` 后调用方应等 ~300ms 再查 `/configs`（测试验证可行）。

## 5. 端口占用与退出方式结论
- **退出方式**：mihomo 无 shutdown API；`CoreProcess::Stop()` = `TerminateProcess` + `WaitForSingleObject(3000)`，并附加 Job Object（`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`），宿主进程崩溃时核心随之结束。实测停止后端口释放、pid 消失。
- **控制器端口被占**（实测：本机先用 TcpListener 占 19097 再启动核心）：mihomo **不会退出**，mixed-port 17897 仍监听，但 controller 不可用（`WaitReady` 会超时返回 false，不会提前感知）。→ **应用层（A01）必须在 Start 前用 `IsTcpPortListening(controller_port)` 预检**，占用时提示「端口被占用」；`WaitReady` 超时后展示 `core.log` 尾部。
- **核心不存在 / 配置不存在**：`Start()` 直接返回 `ok=false` 和明确错误（`core executable not found` / `config file not found`）。
- **TrafficLoop 停止延迟**：阻塞在 `WinHttpWebSocketReceive`，靠 mihomo 每秒推送来检查 stop 标志，最坏约 1 秒退出。

## 6. 接口变更请求（给总包）
1. `ApiResult` 定义在 `mihomo_client.h`，`sysproxy.h`/`autostart.h` 复用它（包含这两个头会间接包含 `mihomo_client.h`，无需额外链接库）。
2. 契约第 7 节的 `core_process.h` 增加 `bool IsTcpPortListening(int port)`；`CoreProcess::Start` 形参顺序为 `(core_path, data_dir, config_path, log_path)`。
3. 已核对 B01 的 `build.cmd`：链接库已含 `winhttp.lib wininet.lib ws2_32.lib`，`src\core\*.cpp` 通配会自动纳入本模块，无需 B01 改动。
4. 备注：`GetConfigs` 的 `tun.stack` 在 tun 关闭时实测返回 `"Mips"`（mihomo 的默认占位），UI 只在 `tun_enable==true` 时展示 stack。

## 7. 待确认 / 未实测（受约束未做）
- `SysProxy::Enable/Disable/RestoreIfDirty` 未对真实注册表执行（按约束只读校验 + 假数据单测）；阶段 3/G2 需在用户同意下实测开关与退出恢复。
- `AutoStart::SetEnabled` 未写真实 Run 键（只读校验 + 纯函数单测）；G2 实测。
- TUN 相关（服务拉起核心）不在 C02 范围，见 S01。
- `Delay` 只实测了 `DIRECT` 走本地 204；组名测速（整组延迟）未单独实测，mihomo 接口同形，留给 A01/U01 验证。
- 依赖 C01 的 `src\third_party\nlohmann\json.hpp`（已到位，953,436 B；C02 未改该文件）。

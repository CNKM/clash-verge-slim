# C01 输出：配置模型 + 订阅 + 运行时 YAML + 节点过滤

状态：完成（2026-12-24 23:56 – 2026-12-25 00:03）
测试：`tests\C01\run_tests.cmd` → **115 passed, 0 failed**（debug，`build\tests\C01\c01_tests.exe`，沙箱 `F:\VAI\home\temp\clash-verge-plan\sandbox-C01`）

## 1. 交付文件
- `src\core\yaml_util.h/.cpp`：UTF-8/宽字符转换、路径拼接、递归建目录、`dataDir()`（env `CVN_APP_DIR` 优先，否则 `%APPDATA%\ClashVergeNative`，自动建 `profiles\`、`logs\`）、文件读写、原子写（`.tmp` + `MoveFileExW(REPLACE_EXISTING|WRITE_THROUGH)`）、YAML 读写。
- `src\core\settings.h/.cpp`：`Settings`、`FilterRule`、`defaultSettings()`、`loadSettings/saveSettings`。
- `src\core\node_filter.h/.cpp`：`FilterRule` 匹配与 `applyNodeFilter`（过滤 proxies + 清理 proxy-groups 引用）。
- `src\core\profiles.h/.cpp`：`Profile/Profiles/ProfileExtra/SubscriptionMeta/HttpResult`、profiles.yaml 读写、uid 生成、订阅头解析、WinHTTP 拉取、导入/更新/切换/删除、从 Clash Verge 目录导入。
- `src\core\runtime_config.h/.cpp`：`buildRuntimeConfig`、`randomHexSecret`。
- `src\third_party\yaml-cpp\`：yaml-cpp 0.8.0（include + src + LICENSE；`dll.h` 顶部默认 `YAML_CPP_STATIC_DEFINE`，静态直编）。
- `src\third_party\nlohmann\json.hpp`（3.12.0）+ `LICENSE.MIT`；`src\third_party\README.md` 记录来源/许可/构建注意。
- `tests\C01\test_main.cpp`、`tests\C01\fixtures\*`、`tests\C01\run_tests.cmd`。

## 2. 最终 API（`namespace cvn`）
```cpp
// yaml_util.h
std::string toUtf8(const std::wstring&);  std::wstring toWide(const std::string&);
std::wstring toLowerAscii(std::wstring);  std::string trimBom(const std::string&);
std::wstring joinPath(const std::wstring&, const std::wstring&);
bool ensureDir(const std::wstring&);
std::wstring dataDir();  std::wstring appDataDir();
bool readFileUtf8(const std::wstring& path, std::string& out, std::wstring* err = nullptr);
bool writeFileAtomic(const std::wstring& path, const std::string& data, std::wstring* err = nullptr);
bool loadYamlFile(const std::wstring& path, YAML::Node& out, std::wstring* err = nullptr);
bool saveYamlFile(const std::wstring& path, const YAML::Node& node, std::wstring* err = nullptr);

// settings.h
struct FilterRule { enum class Kind { NamePrefix, NameContains, ServerEquals }; Kind kind; std::wstring value; };
struct Settings {
  int mixed_port=7897; bool allow_lan=false; bool system_proxy=false; bool tun=false;
  std::wstring tun_stack=L"system"; bool auto_launch=false; bool silent_start=false;
  std::wstring system_proxy_bypass; int controller_port=19097;
  std::wstring mode=L"rule"; std::wstring log_level=L"info";           // 契约外新增（runtime 需要）
  std::vector<FilterRule> node_filters;
};
Settings defaultSettings();
std::wstring settingsPath(const std::wstring& dataDir);
Settings loadSettings(const std::wstring& dataDir, std::wstring* err = nullptr);
bool saveSettings(const std::wstring& dataDir, const Settings&, std::wstring* err = nullptr);
const wchar_t* filterRuleKindName(FilterRule::Kind);
bool parseFilterRuleKind(const std::wstring&, FilterRule::Kind&);

// node_filter.h
bool nodeMatchesRule(const FilterRule&, const std::wstring& name, const std::wstring& server);
int applyNodeFilter(YAML::Node& config, const std::vector<FilterRule>& rules);

// profiles.h
struct ProfileExtra { uint64_t upload=0, download=0, total=0, expire=0; };
struct Profile { std::wstring uid,type,name,file,url; long long updated=0;
                 bool has_extra=false; ProfileExtra extra;
                 int update_interval_minutes=1440; bool allow_auto_update=true; };
struct Profiles { std::wstring current; std::vector<Profile> items; };
struct SubscriptionMeta { bool has_usage=false; ProfileExtra usage; int update_interval_minutes=0; std::wstring filename; };
struct HttpResult { bool ok=false; int status=0; std::string body, rawHeaders; std::wstring error; };
std::wstring profilesPath(const std::wstring& dataDir);
Profiles loadProfiles(const std::wstring& dataDir, std::wstring* err = nullptr);
bool saveProfiles(const std::wstring& dataDir, const Profiles&, std::wstring* err = nullptr);
const Profile* findProfile(const Profiles&, const std::wstring& uid);
const Profile* currentProfile(const Profiles&);
std::wstring profileFilePath(const std::wstring& dataDir, const Profile&);
std::wstring generateUid();
std::string headerValueFromRaw(const std::string& rawHeaders, const std::string& name);
bool parseSubscriptionUserInfo(const std::string& value, ProfileExtra& out);
int parseUpdateIntervalMinutes(const std::string& headerValue);
std::wstring parseContentDispositionFilename(const std::string& header);
std::wstring filenameFromUrl(const std::wstring& url);
bool parseSubscriptionMeta(const std::string& rawHeaders, const std::wstring& url, SubscriptionMeta& out);
bool validateSubscriptionYaml(const std::string& body, std::wstring* err = nullptr);
HttpResult httpGet(const std::wstring& url, int timeout_ms = 30000);
bool importFromUrl(dataDir, Profiles&, url, name, std::wstring* newUid, std::wstring* err);
bool importFromFile(dataDir, Profiles&, srcPath, name, std::wstring* newUid, std::wstring* err);
bool updateProfile(dataDir, Profiles&, uid, std::wstring* err);
bool setCurrent(Profiles&, uid);
bool removeProfile(dataDir, Profiles&, uid, std::wstring* err);
int importFromClashVergeDir(dataDir, Profiles&, clashVergeDir, std::wstring* err);

// runtime_config.h
struct RuntimeResult { bool ok=false; std::wstring error, path, secret; int removed_nodes=0; };
RuntimeResult buildRuntimeConfig(const Settings&, const Profiles&, const std::wstring& dataDir);
std::wstring randomHexSecret(size_t bytes = 16);
```

## 3. settings.yaml 字段表
| 键 | 类型 | 默认 | 说明 |
| --- | --- | --- | --- |
| mixed_port | int | 7897 | mihomo mixed-port |
| allow_lan | bool | false | 写入 allow-lan |
| system_proxy | bool | false | 系统代理开关（A01 用） |
| tun | bool | false | 写入 tun.enable |
| tun_stack | string | system | system/gvisor/mixed（非法值回落 system） |
| auto_launch | bool | false | 开机自启 |
| silent_start | bool | false | 静默启动 |
| system_proxy_bypass | string | "" | 系统代理绕过列表 |
| controller_port | int | 19097 | external-controller 端口（127.0.0.1） |
| mode | string | rule | rule/global/direct（非法值回落 rule） |
| log_level | string | info | mihomo log-level |
| node_filters | list | 2 条默认 | `{kind: name_prefix\|name_contains\|server_equals, value}`；默认 `name_prefix=拉取于`、`server_equals=8.8.8.8` |

未知键忽略；文件缺失 → `defaultSettings()`；解析失败 → 默认值 + err。

## 4. profiles.yaml 兼容子集
- 顶层 `current: <uid>`、`items:` 列表。
- item 字段：`uid`、`type`（仅 `remote`/`local`，其余类型如 merge/script/rules/proxies/groups 加载时忽略）、`name`、`file`（缺省 `<uid>.yaml`）、`url`、`updated`（unix 秒）、`extra{upload,download,total,expire}`、`option{update_interval,allow_auto_update}`。
- 文件落在 `<dataDir>\profiles\<file>`；`importFromUrl` 写 `<uid>.yaml` 并设 `extra/update_interval`（响应头无 interval 时保留 1440 默认）。
- `importFromClashVergeDir`：只导 remote/local；uid 冲突生成新 uid；仅当 `current` 为空时把上游 current 对应项设为当前；返回导入数量。

## 5. runtime.yaml 覆盖键表
| 键 | 值 |
| --- | --- |
| mixed-port | `settings.mixed_port` |
| allow-lan | `settings.allow_lan` |
| mode | `settings.mode`（rule/global/direct 校正） |
| log-level | `settings.log_level` |
| external-controller | `127.0.0.1:<controller_port>` |
| secret | 每次生成 16 字节随机 hex（32 字符，BCryptGenRandom），由 `RuntimeResult.secret` 返回 |
| 删除键 | `external-controller-pipe`、`external-controller-unix`、`external-controller-cors`、`socks-port`、`port`、`redir-port`、`tproxy-port` |
| tun.enable | `settings.tun` |
| tun.stack | `settings.tun_stack`（校正） |
| tun.auto-route / tun.auto-detect-interface | 强制 `true` |
| tun.mtu | 缺省补 1500（保留已有值） |
| tun.dns-hijack | `["any:53"]`（覆盖） |
| 开 TUN 时 dns | 若 `dns.enhanced-mode` 为 fake-ip 或未设置：`enable: true`、补 `fake-ip`、`fake-ip-range: 198.18.0.1/16`、`dns.ipv6 = 顶层 ipv6`；`ipv6=true` 且缺 `fake-ip-range6` 时补 `2001:2::0/64`；redir-host 不动 |

其余键（proxies/proxy-groups/rules/dns 其他字段/hosts 等）原样保留；`tun` 块内已有键（device/strict-route/route-exclude-address 等）保留。

示例片段（实际 sandbox 输出，secret 脱敏）：
```yaml
mixed-port: 17897
allow-lan: true
mode: global
log-level: debug
external-controller: 127.0.0.1:19097
secret: <32位随机hex>
tun:
  enable: true
  stack: gvisor
  auto-route: true
  auto-detect-interface: true
  mtu: 1500
  dns-hijack: [any:53]
dns:
  enable: true
  enhanced-mode: fake-ip
  fake-ip-range: 198.18.0.1/16
  nameserver: [223.5.5.5, 119.29.29.29]
proxies: [ ...过滤后的节点... ]
proxy-groups: [ ...已移除被剔除节点引用... ]
rules: [ ...原样保留... ]
```

## 6. 节点过滤语义
- `name_prefix`：节点名以 value 开头；`name_contains`：节点名包含 value；`server_equals`：server 等于 value；名称/服务器按 ASCII 大小写不敏感，中文原文比较。
- 只处理 `proxies` 中 map 项（取 `name`/`server`）；命中即从 `proxies` 删除，并同步从每个 `proxy-groups[].proxies` 的字符串项删除同名引用（保持 group 有效）；`use`（proxy-providers）不动。返回剔除数量。
- 默认规则（`defaultSettings()`）：`name_prefix=拉取于`、`server_equals=8.8.8.8`（本机样本 `拉取于>2026-12-24 23:35` / server 8.8.8.8 命中）。
- 对应上游 `profiles\saVpfceybFU6.js` 覆写脚本做的事：内置规则替代，不引入 JS 引擎。

## 7. 订阅解析口径
- 拉取：`WinHTTP`，UA `clash-verge/v2.6.1`，无代理直连（`WINHTTP_ACCESS_TYPE_NO_PROXY`），重定向 ALWAYS，gzip/deflate 解压，超时 30s；非 2xx 报错。
- `subscription-userinfo`（也接受 `*-subscription-userinfo`，如 `x-amz-meta-subscription-userinfo`）：`upload/download` 支持小数（截断为 u64），`total/expire` 为 u64。
- `profile-update-interval`：单位小时 → 分钟（溢出/非法返回 0）。
- 文件名：`content-disposition` 的 `filename*`（RFC5987 percent-decode）优先，否则 `filename`（去引号/反转义），否则 URL 路径最后一段（percent-decode）。
- 订阅校验：YAML 根为 mapping 且含 `proxies` 或 `proxy-providers`（允许 BOM）；失败不改旧文件（`updateProfile` 先校验后写）。
- 本地文件导入（`importFromFile`）同样要求含 proxies/proxy-providers。

## 8. 测试证据
`tests\C01\run_tests.cmd`（CRLF，cl 直编到 `build\tests\C01\`，`CVN_APP_DIR=...\sandbox-C01`）：
- settings 往返（默认 2 条过滤 + 改值保存再读）
- profiles 往返（remote/local/extra/interval/current）
- 节点过滤（默认规则 4→3、group 引用清理、NameContains、ServerEquals 大小写）
- runtime 生成（覆盖键全部断言、过滤生效、rules/dns 保留、TUN 开关两种状态、secret 重新生成）
- 订阅头解析（小数 usage、x-amz-meta、filename*、quoted filename、URL 回退、interval 溢出）
- 订阅校验（BOM/缺 proxies/坏 YAML/非 mapping）
- importFromFile、importFromClashVergeDir（含 uid 冲突二次导入）
结果：**115 passed, 0 failed**。

## 9. 接口变更请求 / 集成注意
1. `Settings` 在契约字段外新增 `mode`、`log_level`（runtime 覆盖需要）；请总包同步契约第 7 节。
2. `Profile` 新增 `update_interval_minutes`（默认 1440）、`allow_auto_update`（默认 true）；`Profiles` 写回时**不保留**上游的 `selected`/`desc` 等未建模字段（需要保留请告知）。
3. `dataDir()` 会确保 `profiles\`、`logs\` 目录存在；A01/UI 可直接用。
4. 集成顺序建议：`loadSettings` → `loadProfiles` → `buildRuntimeConfig`（拿 `secret` 与 `path`）→ C02 `CoreProcess::Start` + `MihomoClient(port=settings.controller_port, secret=r.secret)`；切换 profile/改设置后重建 runtime 并 `MihomoClient::Reload(r.path)`。
5. `build.cmd` 已由 B01 纳入 `src\third_party\yaml-cpp\src\*.cpp` 并带 `/DYAML_CPP_STATIC_DEFINE`（已实测兼容）；`dll.h` 也默认定义静态宏，双保险。
6. 本机样本脱敏检查：output 未包含任何订阅 URL/密码/secret。

## 10. 待确认项
- `importFromUrl/updateProfile` 的真实网络路径未用真实订阅实测（遵守沙箱/不碰现有配置；解析与校验函数已单测）。建议 G2 用本地 HTTP fixture 或经用户同意用现有订阅跑一次。
- 本地 profile 要求含 proxies/proxy-providers（与上游订阅校验一致）；纯规则片段不允许作为 profile。
- `saveProfiles` 写回时丢弃未建模字段（见 9.2），是否保留上游 `selected` 等请总包裁决。

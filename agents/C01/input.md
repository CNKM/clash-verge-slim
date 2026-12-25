# C01 输入：配置模型 + 订阅 + 运行时 YAML + 节点过滤

必读：`agents\_shared\contract.md`。
上游源码（`F:\VAI\home\temp\clash-verge-plan\upstream`）：
- `src-tauri\src\config\{verge.rs,clash.rs,profiles.rs,prfitem.rs}`
- `src-tauri\src\feat\{subscription.rs,profile.rs,config.rs}`
- `crates\clash-verge-config-render\src\{lib.rs,merge.rs,mihomo_yaml.rs,tun.rs}`
- `crates\clash-verge-subscription\src\lib.rs`
本机只读样本（**输出必须脱敏**：URL、密码、secret、token 不要原样写进 output）：
`%APPDATA%\io.github.clash-verge-rev.clash-verge-rev\{profiles.yaml,verge.yaml,clash-verge.yaml,profiles\*.yaml,profiles\*.js}`
其中 `profiles\saVpfceybFU6.js` 是现在过滤假节点的覆写脚本，读懂它做了什么即可（不要照搬 JS 引擎）。

## 交付文件（自己名下）
1. **第三方库**（curl `-x http://127.0.0.1:7897`）：
   - `src\third_party\yaml-cpp\`：release 源码（如 `https://github.com/jbeder/yaml-cpp/archive/refs/tags/0.8.0.zip`），保留 `include\`、`src\`、`LICENSE`；
   - `src\third_party\nlohmann\json.hpp`（MIT 单头，取自 `https://github.com/nlohmann/json/releases/latest/download/json.hpp` 或 release 包）。
   - 下载失败写回执，不换不明来源。
2. **src\core\yaml_util.h/.cpp**：YAML 文件读取/保存、原子写（临时文件 + `MoveFileExW(MOVEFILE_REPLACE_EXISTING)`）。
3. **src\core\settings.h/.cpp**：`settings.yaml` 读写，字段按契约（mixed_port、allow_lan、system_proxy、tun、tun_stack、auto_launch、silent_start、system_proxy_bypass、controller_port、node_filters），未知键保留或忽略要有说明。
4. **src\core\profiles.h/.cpp**：`profiles.yaml` 兼容子集（`current` + `items[]`：uid/type/name/file/url/updated/selected/extra{upload,download,total,expire}）；只支持 remote/local 两类；`importFromUrl`、`importFromFile`、`updateProfile`（含拉取+解析响应头）、`setCurrent`、`removeProfile`、`importFromClashVergeDir`（从现有 Clash Verge 配置目录复制 profile YAML 与 URL，uid 冲突处理）。
5. **src\core\runtime_config.h/.cpp**：profile YAML → `runtime.yaml`（原子写）。覆盖键：`mixed-port`、`allow-lan`、`mode`、`log-level`、`external-controller`（`127.0.0.1:<controller_port>`）、`secret`（随机 hex，返回给调用方）、`tun` 块（enable/stack/auto-route/auto-detect-interface/dns-hijack any:53）；保留其余键与 `dns`；先应用节点过滤；输出 `RuntimeResult{ok,error,path,secret}`。
6. **src\core\node_filter.h/.cpp**：`FilterRule{NamePrefix|NameContains|ServerEquals, value}`；过滤 `proxies`，并同步从 `proxy-groups[].proxies` 移除被剔除节点名（保持 group 有效）；返回剔除数量。默认示例规则：NamePrefix「拉取于」、ServerEquals「8.8.8.8」。
7. **订阅更新（WinHTTP，winhttp.lib）**：GET URL，UA 仿 Clash（如 `clash-verge/v2.6.1`），跟随重定向，30s 超时；解析 `subscription-userinfo`（upload/download/total/expire）、`profile-update-interval`、`content-disposition`；失败保留旧文件并返回错误。
8. **tests\C01**：fixtures（自制最小订阅 YAML、带假节点/组的 YAML）+ 测试源码 + 编译运行命令（`cl` 直编到 `build\tests\C01\`，不要动 build.cmd）；覆盖：settings 往返、profiles 往返、runtime 覆盖、节点过滤、订阅头解析（解析函数单测即可）。

## 验收
- 测试全 PASS；`output.md` 写：最终 API（头文件签名）、settings/profiles 字段表、runtime 覆盖键表 + 示例片段、过滤语义、订阅解析口径、接口变更请求、待确认项。
- 约束：不写 UI / controller / process / sysproxy；不改 build.cmd；不碰现有配置；沙箱 `CVN_APP_DIR=F:\VAI\home\temp\clash-verge-plan\sandbox-C01`。
- 回执：`agents\inbox\C01.report.md`。

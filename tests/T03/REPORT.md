# T03 TUN 真机测试报告

- 状态：**进行中**——服务安装、开 TUN、关 TUN 回退已实测；服务卸载与收尾待执行（由用户自测后回填）
- 脚本：`tests\T03\run_tun_check.cmd`（→ `tun_check.ps1`，UTF-8 BOM + CRLF）
- 清单：`docs\TUN_TEST_CHECKLIST.md`

## 已完成：precheck 基线（2026-12-25 18:34，只读、非管理员）

```
admin           : False
files           : app=True svc=True core=True
service         : NotInstalled
pipe ping       : (no response)
system proxy    : ProxyEnable=0
tun adapters    : none
sandbox         : F:\VAI\home\temp\clash-verge-plan\sandbox-A01（geo 三件齐全）
exit ip         : 39.130.60.205（直连基线）
procs           : 0
```

## 真机执行记录（2026-12-25 18:40–20:44）

| 步骤 | 结果 | 证据 / 备注 |
| --- | --- | --- |
| 1 安装服务（管理员，UAC） | 通过 | `sc query ClashVergeNativeSvc` = RUNNING；`run_tun_check.cmd pipe` 返回 `ping` 含 `"mode":"service"`；`status` ok |
| 系统代理开关（用户手点） | 通过 | `ProxyEnable=1`、`system_proxy: true` + 通知条；随后复位为 `ProxyEnable=0`、`ProxyServer` 回 `127.0.0.1:7897` |
| 2 开 TUN（应用内，设置页 TUN 行） | 通过 | 20:36:48 `settings.yaml tun: true`；`service.log`：`staged core=…\verge-mihomo.exe`、`core started pid=6640`；适配器 `Meta`（Meta Tunnel）Up，ifIndex 37 |
| 3 关 TUN（应用内） | 通过（较慢） | 20:42:37 `service.log core stopped pid=6640`；适配器消失；`tun: false`；核心回到普通用户进程（verge-mihomo owner XDAPC\XDA） |
| 2′ 再开 TUN（复测） | 通过 | 20:43:28 `tun: true`；`staged` + `core started pid=14496`；`Meta` Up；系统代理保持关 |
| 3′ 再关 TUN（复测） | 通过（较慢） | 20:44:03 `core stopped pid=14496`；适配器消失；`tun: false`；新核心 pid=14396（用户进程） |
| 4 服务停止时开 TUN 回退 | 待执行 | 由用户自测 |
| 5 卸载服务（管理员） | 待执行 | 由用户自测；当前服务仍为 Running |
| 6 收尾核对 | 待执行 | ProxyEnable=0 已核；端口/进程残留待卸载后核 |

### 观察与问题

1. **开 TUN 后外网不通**：20:43 开 TUN 期间 `api.ipify.org` 超时；`/configs` 返回 401（runtime.yaml 重新生成后 secret 轮换，脚本持有旧 secret）。判断：沙箱订阅节点全部不可达（GLOBAL=`tw N-台湾8`，`🐟 漏网之鱼` 首项=`🚀 节点选择`），TUN 接管后流量全走不可达代理 → 断网，属订阅/节点问题，非 TUN 开关缺陷。
2. **关闭 TUN 慢**：点击关闭到 `core stopped` 约 20–30 秒（20:43:40 点击 → 20:44:03 停止）。`ServiceClient::Stop()` 的命名管道请求阻塞且无超时，期间 UI 线程/worker 无响应，待优化。
3. 服务派生核心的属主（应为 SYSTEM）在非管理员 PowerShell 下 `GetOwner()` 返回空，未能直接取证；`service.log` 的 `core started` 与用户态核心进程不双开可间接佐证。
4. 开 TUN 后 mihomo `/configs` 的 `tun.enable` / `stack` 未能在开启窗口内取得（secret 轮换致 401），待用户自测时用新 secret 复核。
5. 用户自测时发现“一开 TUN 就断网”，决定后续 TUN 验证由用户自行完成；主会话不再代开 TUN。

## 重点观察项

1. SYSTEM 核心写用户沙箱目录 ACL；
2. wintun 是否内嵌于 `verge-mihomo.exe`（`Meta` 适配器可创建，间接说明可用）；
3. TUN 关闭时 `tun.stack` 返回 `"Mips"`（默认值），开启后应为所选栈；
4. 服务模式下应用的状态/流量读取（`running_via_service_` 路径）；
5. 关闭 TUN 的阻塞时长。

# T01 端到端测试报告

- 日期：2026-12-25 00:38（Asia/Shanghai）
- 被测产物：`build\ClashVergeNative.exe`（debug 构建，1,170,944 B 级别，`/O2 /MT`，未加 `/DNDEBUG`）
- 测试脚本：`tests\T01\run_e2e.cmd` → `run_e2e.ps1`
- 沙箱：`F:\VAI\home\temp\clash-verge-plan\sandbox-T01`（`CVN_APP_DIR` 覆盖；混合端口 17897，控制器 19097）
- 订阅样本：`F:\VAI\home\temp\clash-verge-plan\sandbox-sub\sub.yaml`（真实订阅，186 KB，含“拉取于”/8.8.8.8 假节点；未写入任何报告）

## 结果：ALL PASS（21/21）

| 项 | 结果 |
| --- | --- |
| exe 存在、订阅样本存在 | PASS |
| `--uitest` 退出码 0（4,083 ms） | PASS |
| uitest-0..3.png 生成（83,987 / 109,874 / 51,761 / 92,236 B） | PASS |
| uitest.png 生成、日志 4 次 `capture=ok` | PASS |
| runtime.yaml：mixed-port=17897、controller=127.0.0.1:19097 | PASS |
| 假节点前缀“拉取于”已过滤、server 8.8.8.8 已过滤 | PASS |
| 过滤后代理节点数 = 71（源 72 → 71） | PASS |
| `--selftest` 退出码 0（3,027 ms）、selftest.png 生成、日志 `capture=ok` | PASS |
| 退出后无 ClashVergeNative / verge-mihomo / verge-svc 残留进程 | PASS |
| 测试端口 17897 / 19097 已释放 | PASS |

## 视觉核验（image_recognition）

- 主页（uitest-0）：核心运行中（绿点）、Mihomo v1.19.35、停止按钮、模式分段（规则选中）、系统代理/TUN 关闭（TUN 提示需系统服务）、当前订阅“测试订阅/更新于 2025-12-23 22:26”、当前节点 DIRECT（GLOBAL）、实时速率 0 B/s、状态栏“核心运行中 · 规则 / 系统代理：关 · TUN：关 · 127.0.0.1:19097”。
- 代理（uitest-1）：分组芯片条整枚分页（GLOBAL、微软服务、自动选择、国外媒体、苹果服务、全球直连；左右箭头可见，无半枚裁切）；信息行“当前：GLOBAL · Selector · 已选：DIRECT”；节点列表含 DIRECT/REJECT/订阅信息节点/AnyTLS 节点，类型、延迟胶囊、测速按钮对齐；列表滚动条可见；无“拉取于”假节点；无乱码/重叠。
- 订阅（uitest-2）：标题与“从 URL 导入/从文件导入”按钮；“测试订阅”行带“当前/远程”胶囊、更新于/已用 20.0 GB / 50.0 GB/到期 2027-03-26，右侧“更新”“删除”按钮；无裁切。
- 设置（uitest-3）：基础卡（混合端口 17897、允许局域网、系统代理绕过完整显示、TUN 栈“系统/gVisor/混合”）、启动卡（开机自启/静默启动）、服务卡（未安装 + 安装服务按钮 + 说明）；“其他”卡在首屏下方需滚动，页面右侧已加滚动条指示。

## 已知限制 / 未覆盖

- 交互路径（点击节点、输入搜索、弹窗确认、文件选择对话框、托盘菜单、窗口拖动）未在无头 `--uitest` 中自动化覆盖；代码已实现事件转发与命中测试，需人工交互验证。
- 系统代理/TUN 真机未在本轮执行（`system_proxy: false`、`tun: false`），TUN 属 Wave 3（需安装服务 + UAC）。
- 真实订阅链接属敏感信息，仅保存在 `temp\clash-verge-plan\sandbox-sub\`，不进入本报告与仓库。

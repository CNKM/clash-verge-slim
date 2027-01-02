# Clash Verge Slim v0.1.8 发布说明

## 这是什么

Clash Verge Slim 是用 Windows 原生 C++ 重写的 Clash Verge 精简版：
- 界面：Win32 + Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition 自绘，无 WebView、无第三方 UI 框架；
- 内核：复用 mihomo（`verge-mihomo.exe`，v1.19.36）；
- 服务：自写 `verge-svc.exe`（Windows 服务）负责 TUN；
- 定位：只保留代理与 TUN 核心功能，是 clash-verge-rev 的**非官方衍生**（GPL-3.0-only）；作者 **PeerLessSoul**。

## 本版变更（v0.1.7 → v0.1.8）

### 修复
- **「去重节点」不再干扰订阅原生分组**：生成组改为递归汇总全部原生组可达的实际节点、按首次出现顺序去重；不修改任何原生组。选择去重节点只更新去重组自身，原生组可独立切换。合成嵌套组/重复节点/孤立节点/内置项场景验证通过；真实订阅隔离副本生成 16 个去重节点（成员与旧顺序一致），13 个原生组完整保留。

### 性能
- **配置生成与保存**：用专用的快速块风格 YAML 写出器替代通用 `yaml-cpp::Emitter`，写出约 0.24ms；`writeFileAtomic` 保留完整写入与同卷原子替换，但去掉同步等待磁盘强刷（本机 15KB 配置单次强刷约 180–392ms）。配置阶段实测约 **185–270ms → 约 7ms**，其中 `save_runtime` 约 **179–265ms → 约 1.4ms**。快速输出与旧输出逐节点语义一致（除每次启动重新随机的 `secret`）；边界样例和真实 settings/profiles/runtime 往返验证全部 MATCH，mihomo 正常加载。
- **核心就绪探测**：先轻量 TCP 探测控制器端口，监听后再发认证 HTTP 请求，20ms 细粒度轮询。核心等待实测约 **512–523ms → 约 349ms**。
- **常驻 API**：`MihomoClient` 的副本共享 WinHTTP session/connect，每次请求仍独立建 request、独立超时并 RAII 释放，版本/代理轮询不再每次重建 TCP。
- **页面绘制**：`DrawText` 增加 4096 项有界 DirectWrite 布局缓存（格式、文本、宽高精确匹配），颜色、位置、换行与绘制选项不变。18 帧 `--uitest` 的 DrawText 总耗时约 **13–18ms → 5.4–6.5ms**。
- **隐藏到托盘**：主窗口隐藏或最小化时，500ms 刷新计时器跳过不可见帧；恢复显示走原有 `InvalidateRect`/`WM_PAINT` 立即补绘。

### 精简与解耦
- `yaml_util` 统一 UTF-8/宽字符转换与系统错误格式化；`autostart/core_process/core_update/mihomo_client/sysproxy/i18n` 删除重复实现。
- 更新流程统一失败回报与文件大小读取；删除无调用入口的旧同步订阅导入/更新包装、旧 Clash Verge 目录导入器、旧弹出菜单/剪贴板/控件包装、未使用的服务和诊断包装。
- 不再使用的 `yaml-cpp` 通用 Emitter 5 个实现文件 + 8 个头从项目移除（75,141 字节），保留解析器/节点 API。
- 自有 `.cpp/.h`：57 个文件，**14,107 行 / 541,844 字节 → 13,672 行 / 524,339 字节**（-435 行 / -3.1%，-17,505 字节 / -3.2%）。release 主程序 **1,494,528 → 1,473,024 字节**（-21,504 字节 / -1.44%）。

## 验证与效率口径（重要）

- 无插桩 debug 构建无告警；真实订阅隔离沙箱 `--uitest` 退出码 0、三页截图捕获正常。优化前后三页 PNG **逐字节 SHA-256 完全一致**，`non_bg_pixels` 一致；去重/原生分组独立切换已有隔离控制器测试覆盖。
- **release 全流程**（启动核心、三页渲染、PNG 编码）旧 v0.1.7 与新 v0.1.8 交替各 7 次：全部退出码 0；墙钟中位数 **1986ms → 1791ms（-9.8%，约 1.11 倍）**；整进程 CPU 中位数 **562ms → 547ms（-2.7%，波动较大）**。
- **release 隐藏托盘稳态 CPU**（启动后稳定 10s，再采样 10s，各 3 次）：旧版中位数 **78.1ms/10s**，新版中位数 **15.6ms/10s**（样本 0、15.6、15.6ms），约 **5.0 倍效率 / CPU 降低 80%**。
- debug 早期单次采样：隐藏托盘 93.8→15.6ms/10s；可见窗口 406.2→109.4ms/10s（约 3.7 倍）；包含启动/提示卡阶段，仅供量级参考。
- **300% 是优化目标，不是所有场景都达到的实测值**：配置生成（约 27–39 倍）和隐藏常驻 CPU（约 5 倍）明显超过该目标；DrawText 约 2–3 倍；**端到端启动/三页全流程只提升约 11%，没有达到 300%**。主要剩余开销来自核心自身启动、固定 UI 刷新计时、PNG 编码等；没有通过删功能或改交互来虚增数字。

## 使用条件（TUN，同 v0.1.7）

Windows 上需保证实际出口网卡 IPv4 转发关闭；移动热点/ICS 会重新开启。首次开 TUN 仍需安装服务（UAC）。真实订阅链接属敏感信息，不在发布包与仓库中。其余已知限制与 v0.1.7 相同。

## 构建与校验

- debug：`build.cmd` → `build\ClashVergeSlim.exe`（功能/性能验证所用无插桩 debug 为 1,548,800 字节，SHA-256 `D662E5301AE8A83A93E0CCD3FB3C180F8D566BB5F6032AAA43236A2C65C98BBE`；最终源码版本标记为 0.1.8，release 为正式交付物）。
- release：`build-release.cmd` → `build\release\ClashVergeSlim.exe`（**1,473,024 字节**，SHA-256 `862EF74F61397E2B7ADCD6B22D43B1DDD5AD04FDB36692B0DD097B8E28587DC7`，FileVersion/ProductVersion 均为 `0.1.8`）；`build\release\verge-svc.exe`（**366,592 字节**，SHA-256 `DE35FB8E011A45EFDBA5098646AC6E065911DE355BE8AA17E17C514036D3C8F3`；服务管道 ping 返回 `version=0.1.8`）。
- 打包：`packaging\stage-release.ps1 -Version 0.1.8 -SkipBuild`。
- 许可证：GPL-3.0-only（见 LICENSE）；第三方声明见 NOTICE；源码见仓库。

## 资产

- `clash-verge-slim-v0.1.8-win64.zip`（含 `ClashVergeSlim.exe`、`verge-mihomo.exe`、`verge-svc.exe`、`LICENSE`、`NOTICE`、`README.md`、`RELEASE_NOTES.md`，以及 `data\` 下的 GeoIP 数据与 `data\language\` 语言文件）
- zip 的 SHA-256 与字节数见 GitHub Release 页面资产说明（正文末尾）。

**zip SHA-256**：`4E3E58C150F978F036BAC9FC46C10A52F40430F74F5375C45A1A9BB332D2D04E`（40231658 字节）

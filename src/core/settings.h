#pragma once
// Clash Verge Slim — 应用设置模型（settings.yaml）
#include <string>
#include <vector>

namespace cvs {

struct FilterRule {
    enum class Kind { NamePrefix, NameContains, ServerEquals };
    Kind kind = Kind::NameContains;
    std::wstring value;
};

struct Settings {
    int mixed_port = 7897;
    bool allow_lan = false;
    bool system_proxy = false;
    bool tun = false;
    std::wstring tun_stack = L"system";
    bool auto_launch = false;
    bool silent_start = false;
    bool dedup_group = true;  // 自动生成“去重节点”聚合分组（汇总订阅各组节点去重，独立选择，排第一）
    std::wstring system_proxy_bypass;
    int controller_port = 19097;
    std::wstring mode = L"rule";      // rule / global / direct
    std::wstring log_level = L"warning"; // mihomo log-level（默认 warning：info 下每条连接写一行日志）
    std::wstring language;            // 界面语言：空 = 跟随系统；"zh-CN" / "en-US"
    // 性能优化开关（设置页「性能」卡片；默认全开）
    bool perf_tcp_concurrent = true;    // mihomo tcp-concurrent：多 IP 并发建连
    bool perf_geodata_standard = true;  // mihomo geodata-loader: standard（GeoIP 快速匹配）
    bool perf_find_process_off = true;  // 无 PROCESS-* 规则时 find-process-mode: off
    bool perf_disable_ipv6 = true;      // 本机无 IPv6 路由时强制 ipv6: false
    std::vector<FilterRule> node_filters;
};

// 默认设置：含用户确认的内置节点过滤示例规则（NamePrefix「拉取于」、ServerEquals「8.8.8.8」）。
Settings defaultSettings();

std::wstring settingsPath(const std::wstring& dataDir);

// 文件不存在时返回 defaultSettings()；解析失败时返回 defaultSettings() 并填 err。
Settings loadSettings(const std::wstring& dataDir, std::wstring* err = nullptr);
bool saveSettings(const std::wstring& dataDir, const Settings& s, std::wstring* err = nullptr);

const wchar_t* filterRuleKindName(FilterRule::Kind k);
bool parseFilterRuleKind(const std::wstring& s, FilterRule::Kind& out);

}  // namespace cvs

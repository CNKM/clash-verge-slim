// Clash Verge Slim — 应用设置模型（settings.yaml）
#include "core/settings.h"

#include "core/yaml_util.h"

#include <algorithm>

namespace cvs {

namespace {
template <typename T>
bool getScalar(const YAML::Node& map, const char* key, T& out) {
    if (!map.IsMap()) return false;
    YAML::Node n = map[key];
    if (!n || !n.IsScalar()) return false;
    try {
        out = n.as<T>();
        return true;
    } catch (...) {
        return false;
    }
}
}  // namespace

const wchar_t* filterRuleKindName(FilterRule::Kind k) {
    switch (k) {
        case FilterRule::Kind::NamePrefix: return L"name_prefix";
        case FilterRule::Kind::NameContains: return L"name_contains";
        case FilterRule::Kind::ServerEquals: return L"server_equals";
    }
    return L"name_contains";
}

bool parseFilterRuleKind(const std::wstring& s, FilterRule::Kind& out) {
    std::wstring v = toLowerAscii(s);
    if (v == L"name_prefix" || v == L"nameprefix") {
        out = FilterRule::Kind::NamePrefix;
        return true;
    }
    if (v == L"name_contains" || v == L"namecontains") {
        out = FilterRule::Kind::NameContains;
        return true;
    }
    if (v == L"server_equals" || v == L"serverequals") {
        out = FilterRule::Kind::ServerEquals;
        return true;
    }
    return false;
}

Settings defaultSettings() {
    Settings s;
    s.node_filters.push_back(FilterRule{FilterRule::Kind::NamePrefix, L"拉取于"});
    s.node_filters.push_back(FilterRule{FilterRule::Kind::ServerEquals, L"8.8.8.8"});
    return s;
}

std::wstring settingsPath(const std::wstring& dataDir) {
    return joinPath(dataDir, L"settings.yaml");
}

Settings loadSettings(const std::wstring& dataDir, std::wstring* err) {
    std::wstring path = settingsPath(dataDir);
    YAML::Node root;
    if (!loadYamlFile(path, root, nullptr)) {
        // 文件不存在或不可读：用默认设置（err 仅回传真正的解析错误）
        return defaultSettings();
    }
    if (!root || root.IsNull()) return defaultSettings();
    if (!root.IsMap()) {
        if (err) *err = L"settings.yaml root is not a mapping";
        return defaultSettings();
    }
    Settings s = defaultSettings();
    s.node_filters.clear();  // 文件里没写就为空；写了才按文件
    const bool legacyFile = !root["perf_tcp_concurrent"];  // 旧版设置文件（没有性能开关）

    getScalar(root, "mixed_port", s.mixed_port);
    getScalar(root, "allow_lan", s.allow_lan);
    getScalar(root, "system_proxy", s.system_proxy);
    getScalar(root, "tun", s.tun);
    std::string tmp;
    if (getScalar(root, "tun_stack", tmp)) s.tun_stack = toWide(tmp);
    getScalar(root, "auto_launch", s.auto_launch);
    getScalar(root, "silent_start", s.silent_start);
    getScalar(root, "dedup_group", s.dedup_group);
    if (getScalar(root, "system_proxy_bypass", tmp)) s.system_proxy_bypass = toWide(tmp);
    getScalar(root, "controller_port", s.controller_port);
    if (getScalar(root, "mode", tmp)) s.mode = toWide(tmp);
    if (getScalar(root, "log_level", tmp)) s.log_level = toWide(tmp);
    // 旧版设置文件的 log_level: info 是旧默认值（当时没有开关）：v0.1.1 起默认 warning，旧文件一次性迁移
    if (legacyFile && s.log_level == L"info") s.log_level = L"warning";
    getScalar(root, "perf_tcp_concurrent", s.perf_tcp_concurrent);
    getScalar(root, "perf_geodata_standard", s.perf_geodata_standard);
    getScalar(root, "perf_find_process_off", s.perf_find_process_off);
    getScalar(root, "perf_disable_ipv6", s.perf_disable_ipv6);
    if (getScalar(root, "language", tmp)) s.language = toWide(tmp);

    YAML::Node filters = root["node_filters"];
    if (filters && filters.IsSequence()) {
        for (auto it : filters) {
            if (!it.IsMap()) continue;
            FilterRule r;
            std::string kindStr, val;
            if (!getScalar(it, "kind", kindStr) || !getScalar(it, "value", val)) continue;
            if (!parseFilterRuleKind(toWide(kindStr), r.kind)) continue;
            r.value = toWide(val);
            if (r.value.empty()) continue;
            s.node_filters.push_back(std::move(r));
        }
    }
    return s;
}

bool saveSettings(const std::wstring& dataDir, const Settings& s, std::wstring* err) {
    YAML::Node root(YAML::NodeType::Map);
    root["mixed_port"] = s.mixed_port;
    root["allow_lan"] = s.allow_lan;
    root["system_proxy"] = s.system_proxy;
    root["tun"] = s.tun;
    root["tun_stack"] = toUtf8(s.tun_stack);
    root["auto_launch"] = s.auto_launch;
    root["silent_start"] = s.silent_start;
    root["dedup_group"] = s.dedup_group;
    root["system_proxy_bypass"] = toUtf8(s.system_proxy_bypass);
    root["controller_port"] = s.controller_port;
    root["mode"] = toUtf8(s.mode);
    root["log_level"] = toUtf8(s.log_level);
    root["language"] = toUtf8(s.language);
    root["perf_tcp_concurrent"] = s.perf_tcp_concurrent;
    root["perf_geodata_standard"] = s.perf_geodata_standard;
    root["perf_find_process_off"] = s.perf_find_process_off;
    root["perf_disable_ipv6"] = s.perf_disable_ipv6;
    YAML::Node filters(YAML::NodeType::Sequence);
    for (const auto& r : s.node_filters) {
        YAML::Node item(YAML::NodeType::Map);
        item["kind"] = toUtf8(filterRuleKindName(r.kind));
        item["value"] = toUtf8(r.value);
        filters.push_back(item);
    }
    root["node_filters"] = filters;
    return saveYamlFile(settingsPath(dataDir), root, err);
}

}  // namespace cvs

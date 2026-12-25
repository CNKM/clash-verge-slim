// Clash Verge Native — 内置节点过滤
#include "core/node_filter.h"

#include "core/yaml_util.h"

namespace cvn {

bool nodeMatchesRule(const FilterRule& rule, const std::wstring& name, const std::wstring& server) {
    if (rule.value.empty()) return false;
    std::wstring val = toLowerAscii(rule.value);
    switch (rule.kind) {
        case FilterRule::Kind::NamePrefix: {
            std::wstring n = toLowerAscii(name);
            return n.size() >= val.size() && n.compare(0, val.size(), val) == 0;
        }
        case FilterRule::Kind::NameContains: {
            std::wstring n = toLowerAscii(name);
            return n.find(val) != std::wstring::npos;
        }
        case FilterRule::Kind::ServerEquals: {
            return toLowerAscii(server) == val;
        }
    }
    return false;
}

int applyNodeFilter(YAML::Node& config, const std::vector<FilterRule>& rules) {
    if (!config || !config.IsMap() || rules.empty()) return 0;
    YAML::Node proxies = config["proxies"];
    if (!proxies || !proxies.IsSequence()) return 0;

    std::vector<std::wstring> removed;
    YAML::Node kept(YAML::NodeType::Sequence);
    for (auto item : proxies) {
        bool drop = false;
        std::wstring name, server;
        if (item.IsMap()) {
            if (item["name"] && item["name"].IsScalar()) {
                try { name = toWide(item["name"].as<std::string>()); } catch (...) {}
            }
            if (item["server"] && item["server"].IsScalar()) {
                try { server = toWide(item["server"].as<std::string>()); } catch (...) {}
            }
            for (const auto& r : rules) {
                if (nodeMatchesRule(r, name, server)) {
                    drop = true;
                    break;
                }
            }
            if (drop) removed.push_back(name);
        }
        if (!drop) kept.push_back(item);
    }
    if (removed.empty()) return 0;

    config["proxies"] = kept;

    YAML::Node groups = config["proxy-groups"];
    if (groups && groups.IsSequence()) {
        for (auto g : groups) {
            if (!g.IsMap()) continue;
            YAML::Node gp = g["proxies"];
            if (!gp || !gp.IsSequence()) continue;
            YAML::Node ng(YAML::NodeType::Sequence);
            for (auto n : gp) {
                bool drop = false;
                if (n.IsScalar()) {
                    try {
                        std::wstring nm = toWide(n.as<std::string>());
                        for (const auto& rn : removed) {
                            if (rn == nm) {
                                drop = true;
                                break;
                            }
                        }
                    } catch (...) {}
                }
                if (!drop) ng.push_back(n);
            }
            // 过滤后分组为空会导致 mihomo 配置校验失败：补一个 DIRECT 兜底（有 proxy-provider 的分组除外）
            bool hasUse = false;
            if (g["use"] && g["use"].IsSequence() && g["use"].size() > 0) hasUse = true;
            if (ng.size() == 0 && gp.size() > 0 && !hasUse) ng.push_back(YAML::Node("DIRECT"));
            g["proxies"] = ng;
        }
    }
    return static_cast<int>(removed.size());
}

}  // namespace cvn

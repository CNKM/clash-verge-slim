#pragma once
// Clash Verge Native — 内置节点过滤（替代上游 JS 覆写脚本的假节点过滤）
#include <string>
#include <vector>

#include <yaml-cpp/yaml.h>

#include "core/settings.h"

namespace cvn {

// 规则匹配（名称/服务器均按 ASCII 大小写不敏感比较；中文按原文）。
bool nodeMatchesRule(const FilterRule& rule, const std::wstring& name, const std::wstring& server);

// 过滤 config["proxies"]，并同步从 config["proxy-groups"][].proxies 删除被剔除节点名。
// 返回剔除的 proxy 数量。config 非 map 或无 proxies 时返回 0。
int applyNodeFilter(YAML::Node& config, const std::vector<FilterRule>& rules);

}  // namespace cvn

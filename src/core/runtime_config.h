#pragma once
// Clash Verge Slim — 运行时配置生成（profile YAML + 设置覆盖 + 节点过滤 -> runtime.yaml）
#include <string>

#include "core/profiles.h"
#include "core/settings.h"

namespace cvs {

struct RuntimeResult {
    bool ok = false;
    std::wstring error;
    std::wstring path;
    std::wstring secret;
    int removed_nodes = 0;
};

// 读取 current profile 的 YAML，应用节点过滤与覆盖键后原子写入 <dataDir>\runtime.yaml。
RuntimeResult buildRuntimeConfig(const Settings& s, const Profiles& p, const std::wstring& dataDir);

// 生成 n 字节随机数的十六进制串（长度 2n，小写）。
std::wstring randomHexSecret(size_t bytes = 16);

// 应用自动生成的“去重节点”聚合分组名（汇总订阅原生各组节点并去重，独立选择，排在 proxy-groups 第一位）。
extern const wchar_t* kDedupGroupName;

}  // namespace cvs

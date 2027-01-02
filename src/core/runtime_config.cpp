// Clash Verge Slim — 运行时配置生成
#include "core/runtime_config.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winternl.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <bcrypt.h>

#include <algorithm>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/node_filter.h"
#include "core/yaml_util.h"

namespace cvs {

const wchar_t* kDedupGroupName = L"去重节点";

std::wstring randomHexSecret(size_t bytes) {
    std::vector<unsigned char> buf(bytes);
    if (BCryptGenRandom(nullptr, buf.data(), static_cast<ULONG>(buf.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        // 回退：时间种子（不应发生）
        for (size_t i = 0; i < bytes; ++i) buf[i] = static_cast<unsigned char>((GetTickCount64() >> (i % 8)) ^ (i * 131));
    }
    static const wchar_t* hex = L"0123456789abcdef";
    std::wstring out;
    out.reserve(bytes * 2);
    for (unsigned char b : buf) {
        out.push_back(hex[b >> 4]);
        out.push_back(hex[b & 0x0F]);
    }
    return out;
}

namespace {
bool scalarBool(const YAML::Node& n, bool def) {
    if (!n || !n.IsScalar()) return def;
    try { return n.as<bool>(); } catch (...) { return def; }
}

// 规则里是否有 PROCESS-* 类规则（有则保留 mihomo 默认的进程匹配）
bool rulesNeedProcess(const YAML::Node& rules) {
    if (!rules || !rules.IsSequence()) return false;
    for (const auto& r : rules) {
        if (!r.IsScalar()) continue;
        std::string t;
        try { t = r.as<std::string>(); } catch (...) { continue; }
        if (t.find("PROCESS-") != std::string::npos) return true;
    }
    return false;
}

// TUN 虚拟网卡名（本应用每次启用 TUN 会生成 Meta<hex> 唯一设备名，旧实例可能残留为 phantom）
bool isVirtualTunAlias(const std::wstring& alias) {
    for (const wchar_t* p : {L"Meta", L"Clash", L"Mihomo", L"wintun", L"utun", L"CVS"}) {
        if (_wcsnicmp(alias.c_str(), p, wcslen(p)) == 0) return true;
    }
    return false;
}

// 选择当前真正承载默认 IPv4 出站的物理网卡别名（跳过 Wintun/TUN 自身）。
// 背景：Windows 上 mihomo 的出站绑定只认顶层 interface-name；若绑到 TUN 自己或仍靠自动检测，
// 核心自己的 DIRECT 出站会再次被 TUN 抓回（reject loopback connection）。停止旧核心后调用本函数时
// 默认路由已回到物理网卡；即使旧 TUN 仍在，也会因别名过滤/接口未 Up 被跳过。
std::wstring primaryEgressAlias() {
    std::wstring bestAlias;
    unsigned long bestMetric = ~0UL;
    PMIB_IPFORWARD_TABLE2 table = nullptr;
    if (GetIpForwardTable2(AF_INET, &table) == NO_ERROR && table) {
        for (ULONG i = 0; i < table->NumEntries; ++i) {
            const MIB_IPFORWARD_ROW2& row = table->Table[i];
            if (row.DestinationPrefix.Prefix.si_family != AF_INET || row.DestinationPrefix.PrefixLength != 0) continue;
            if (row.DestinationPrefix.Prefix.Ipv4.sin_addr.s_addr != 0) continue;
            if (row.Loopback) continue;
            wchar_t name[256]{};
            if (ConvertInterfaceLuidToAlias(&row.InterfaceLuid, name, 255) != NO_ERROR) continue;
            std::wstring alias(name);
            if (alias.empty() || isVirtualTunAlias(alias)) continue;
            MIB_IF_ROW2 ifr{};
            ifr.InterfaceLuid = row.InterfaceLuid;
            ifr.InterfaceIndex = row.InterfaceIndex;
            if (GetIfEntry2(&ifr) != NO_ERROR) continue;
            if (ifr.OperStatus != IfOperStatusUp || ifr.MediaConnectState != MediaConnectStateConnected) continue;
            if (row.Metric < bestMetric) {
                bestMetric = row.Metric;
                bestAlias = alias;
            }
        }
        FreeMibTable(table);
    }
    if (!bestAlias.empty()) return bestAlias;

    // 回退：让系统按目标公网地址选路，再映射回接口别名
    SOCKADDR_INET dst{};
    dst.si_family = AF_INET;
    dst.Ipv4.sin_addr.s_addr = htonl(0xDF050505);  // 223.5.5.5
    MIB_IPFORWARD_ROW2 best{};
    SOCKADDR_INET src{};
    if (GetBestRoute2(nullptr, 0, nullptr, &dst, 0, &best, &src) != NO_ERROR) return L"";
    wchar_t name[256]{};
    if (ConvertInterfaceLuidToAlias(&best.InterfaceLuid, name, 255) != NO_ERROR) return L"";
    std::wstring alias(name);
    if (alias.empty() || isVirtualTunAlias(alias)) return L"";
    return alias;
}

// 本机是否有可用的全局 IPv6 路由（无则强制关闭 ipv6，避免 IPv6 解析/连接拖慢）
bool localHasIpv6Route() {
    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) return false;
    bool ok = false;
    SOCKET s = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    if (s != INVALID_SOCKET) {
        sockaddr_in6 dst{};
        dst.sin6_family = AF_INET6;
        dst.sin6_port = htons(53);
        if (InetPtonA(AF_INET6, "2400:3200::1", &dst.sin6_addr) == 1 &&
            connect(s, reinterpret_cast<const sockaddr*>(&dst), sizeof(dst)) == 0) {
            sockaddr_in6 local{};
            int len = sizeof(local);
            if (getsockname(s, reinterpret_cast<sockaddr*>(&local), &len) == 0)
                ok = !IN6_IS_ADDR_UNSPECIFIED(&local.sin6_addr) && !IN6_IS_ADDR_LOOPBACK(&local.sin6_addr);
        }
        closesocket(s);
    }
    WSACleanup();
    return ok;
}
}  // namespace

RuntimeResult buildRuntimeConfig(const Settings& s, const Profiles& p, const std::wstring& dataDir) {
    RuntimeResult r;
    const Profile* prof = currentProfile(p);
    // 没有订阅也生成最小运行配置（空配置，直连）：内核启动与订阅无关
    YAML::Node cfg(YAML::NodeType::Map);
    std::wstring err;
    if (prof) {
        std::wstring file = profileFilePath(dataDir, *prof);
        const bool loaded = loadYamlFile(file, cfg, &err);
        if (!loaded) {
            r.error = L"load profile failed: " + err;
            return r;
        }
        if (!cfg || !cfg.IsMap()) {
            r.error = L"profile YAML root is not a mapping";
            return r;
        }
        // 1) 节点过滤（proxies + proxy-groups 引用）
        r.removed_nodes = applyNodeFilter(cfg, s.node_filters);
    }

    // 2) 应用级覆盖键
    cfg["mixed-port"] = s.mixed_port;
    cfg["allow-lan"] = s.allow_lan;
    std::wstring mode = toLowerAscii(s.mode);
    if (mode != L"rule" && mode != L"global" && mode != L"direct") mode = L"rule";
    cfg["mode"] = toUtf8(mode);
    cfg["log-level"] = toUtf8(s.log_level.empty() ? L"warning" : s.log_level);
    cfg["external-controller"] = "127.0.0.1:" + std::to_string(s.controller_port);
    for (const char* key : {"external-controller-pipe", "external-controller-unix", "external-controller-cors",
                            "socks-port", "port", "redir-port", "tproxy-port"}) {
        cfg.remove(key);
    }
    r.secret = randomHexSecret(16);
    cfg["secret"] = toUtf8(r.secret);

    // 2.5) 性能相关键（设置页「性能」卡片可逐项开关，不改用户订阅的节点/规则）
    //   tcp-concurrent：目标/节点域名解析出多个 IP 时并发建连，缩短首次连接等待
    cfg["tcp-concurrent"] = s.perf_tcp_concurrent;
    //   geodata-loader: standard：GeoIP 规则匹配更快（内存占用略增）
    if (s.perf_geodata_standard) cfg["geodata-loader"] = "standard";
    //   find-process-mode：规则里没有 PROCESS-* 时关闭进程查找（省掉每连接查进程的开销）
    if (s.perf_find_process_off && !rulesNeedProcess(cfg["rules"])) cfg["find-process-mode"] = "off";
    //   ipv6：本机没有全局 IPv6 路由时强制关闭（订阅里开了 ipv6 也不会拖慢）
    if (s.perf_disable_ipv6 && scalarBool(cfg["ipv6"], false) && !localHasIpv6Route()) cfg["ipv6"] = false;

    // 3) TUN 块
    YAML::Node tun = cfg["tun"];
    if (!tun || !tun.IsMap()) tun = YAML::Node(YAML::NodeType::Map);
    tun["enable"] = s.tun;
    std::wstring stack = toLowerAscii(s.tun_stack.empty() ? L"system" : s.tun_stack);
    if (stack != L"system" && stack != L"gvisor" && stack != L"mixed") stack = L"system";
    tun["stack"] = toUtf8(stack);
    tun["auto-route"] = true;
    tun["auto-detect-interface"] = true;
    if (s.tun) {
        // 每次生成启用 TUN 的配置都换一个全新的 Wintun 设备名。服务停核心用 TerminateProcess，
        // 同名设备在强制终止后可能残留为 phantom，下一次 TUN 创建会静默失败（核心仍活着但 tun.enable 回到 false）。
        std::wstring dev = L"Meta" + randomHexSecret(4);
        tun["device"] = toUtf8(dev);
        // 真正控制 mihomo 出站绑定的是顶层 interface-name；tun.interface-name 一并写入保持一致。
        std::wstring egress = primaryEgressAlias();
        if (!egress.empty()) {
            std::string egressUtf8 = toUtf8(egress);
            cfg["interface-name"] = egressUtf8;
            tun["interface-name"] = egressUtf8;
            tun["auto-detect-interface"] = false;
        }
    }
    if (!tun["mtu"] || tun["mtu"].IsNull()) tun["mtu"] = 1500;
    YAML::Node hijack(YAML::NodeType::Sequence);
    hijack.push_back("any:53");
    tun["dns-hijack"] = hijack;
    cfg["tun"] = tun;

    // 4) 开 TUN 时按上游 use_tun 语义补 fake-ip DNS（仅 fake-ip/未设置时；redir-host 不动）
    if (s.tun) {
        YAML::Node dns = cfg["dns"];
        if (!dns || !dns.IsMap()) dns = YAML::Node(YAML::NodeType::Map);
        std::string em;
        if (dns["enhanced-mode"] && dns["enhanced-mode"].IsScalar()) {
            try { em = dns["enhanced-mode"].as<std::string>(); } catch (...) {}
        }
        if (em.empty() || em == "fake-ip") {
            dns["enable"] = true;
            if (!dns["enhanced-mode"] || dns["enhanced-mode"].IsNull()) dns["enhanced-mode"] = "fake-ip";
            if (!dns["fake-ip-range"] || dns["fake-ip-range"].IsNull()) dns["fake-ip-range"] = "198.18.0.1/16";
            bool ipv6 = scalarBool(cfg["ipv6"], false);
            dns["ipv6"] = ipv6;
            std::string range6;
            if (dns["fake-ip-range6"] && dns["fake-ip-range6"].IsScalar()) {
                try { range6 = dns["fake-ip-range6"].as<std::string>(); } catch (...) {}
            }
            bool blank = range6.find_first_not_of(" \t") == std::string::npos;
            if (ipv6 && blank) dns["fake-ip-range6"] = "2001:2::0/64";
        }
        cfg["dns"] = dns;
    }

    // 4.5) 去重节点：应用自动生成的独立聚合分组，不修改任何订阅原生分组。
    //      从订阅原生 proxy-groups 出发，递归展开嵌套组，按首次出现顺序收集实际代理节点并去重；
    //      DIRECT/REJECT 等内置项、不在任何组里的孤立 proxies 不收录；组内引用的 provider（use）原样透传。
    if (s.dedup_group) {
        YAML::Node gs = cfg["proxy-groups"];
        YAML::Node pr = cfg["proxies"];
        if (gs && gs.IsSequence() && !gs.IsNull()) {
            std::unordered_set<std::string> leafNames;
            if (pr && pr.IsSequence() && !pr.IsNull()) {
                for (const auto& n : pr) {
                    const YAML::Node nm = n["name"];
                    if (!nm || !nm.IsScalar()) continue;
                    try {
                        std::string name = nm.as<std::string>();
                        if (!name.empty()) leafNames.insert(name);
                    } catch (...) {
                    }
                }
            }

            std::vector<YAML::Node> groups;
            std::unordered_map<std::string, size_t> groupIndex;
            for (const auto& x : gs) {
                if (!x || !x.IsMap()) continue;
                const YAML::Node nm = x["name"];
                if (!nm || !nm.IsScalar()) continue;
                try {
                    std::string name = nm.as<std::string>();
                    if (name.empty()) continue;
                    groupIndex.emplace(name, groups.size());
                    groups.push_back(x);
                } catch (...) {
                }
            }

            const std::string dedupName = toUtf8(kDedupGroupName);
            if (!groups.empty() && groupIndex.find(dedupName) == groupIndex.end()) {
                std::vector<std::string> uniq;
                std::vector<std::string> providers;
                std::unordered_set<std::string> seenNodes;
                std::unordered_set<std::string> seenProviders;
                std::vector<unsigned char> mark(groups.size(), 0);

                std::function<void(size_t)> visit = [&](size_t gi) {
                    if (mark[gi] != 0) return;  // 已展开，或正处在递归环上
                    mark[gi] = 1;
                    YAML::Node members = groups[gi]["proxies"];
                    if (members && members.IsSequence()) {
                        for (const auto& m : members) {
                            if (!m.IsScalar()) continue;
                            std::string name;
                            try { name = m.as<std::string>(); } catch (...) { continue; }
                            if (name.empty()) continue;
                            if (leafNames.find(name) != leafNames.end()) {
                                if (seenNodes.insert(name).second) uniq.push_back(name);
                                continue;
                            }
                            auto it = groupIndex.find(name);
                            if (it != groupIndex.end()) visit(it->second);
                        }
                    }
                    YAML::Node uses = groups[gi]["use"];
                    if (uses && uses.IsSequence()) {
                        for (const auto& u : uses) {
                            if (!u.IsScalar()) continue;
                            std::string name;
                            try { name = u.as<std::string>(); } catch (...) { continue; }
                            if (!name.empty() && seenProviders.insert(name).second) providers.push_back(name);
                        }
                    }
                    mark[gi] = 2;
                };
                for (size_t i = 0; i < groups.size(); ++i) visit(i);

                if (!uniq.empty() || !providers.empty()) {
                    YAML::Node g(YAML::NodeType::Map);
                    g["name"] = dedupName;
                    g["type"] = "select";
                    if (!uniq.empty()) {
                        YAML::Node list(YAML::NodeType::Sequence);
                        for (const auto& n : uniq) list.push_back(n);
                        g["proxies"] = list;
                    }
                    if (!providers.empty()) {
                        YAML::Node list(YAML::NodeType::Sequence);
                        for (const auto& n : providers) list.push_back(n);
                        g["use"] = list;
                    }
                    YAML::Node out(YAML::NodeType::Sequence);
                    out.push_back(g);
                    for (const auto& x : gs) out.push_back(x);
                    cfg["proxy-groups"] = out;
                }
            }
        }
    }

    // 5) 原子写入 runtime.yaml
    r.path = joinPath(dataDir, L"runtime.yaml");
    const bool saved = saveYamlFile(r.path, cfg, &err);
    if (!saved) {
        r.error = L"save runtime.yaml failed: " + err;
        return r;
    }
    r.ok = true;
    return r;
}

}  // namespace cvs

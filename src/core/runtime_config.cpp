// Clash Verge Slim — 运行时配置生成
#include "core/runtime_config.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <string>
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
        if (!loadYamlFile(file, cfg, &err)) {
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

    // 4.5) 去重分组：不少订阅的分组是“虚”的（每组都列出同一批节点）。
    //      自动生成一个只含不重复节点（按 proxies 顺序）的 select 分组，并排在 proxy-groups 第一位。
    if (s.dedup_group) {
        YAML::Node pr = cfg["proxies"];
        if (pr && pr.IsSequence() && !pr.IsNull()) {
            std::vector<std::string> uniq;
            for (const auto& n : pr) {
                const YAML::Node nm = n["name"];
                if (!nm || !nm.IsScalar()) continue;
                std::string name;
                try { name = nm.as<std::string>(); } catch (...) { continue; }
                if (name.empty()) continue;
                if (std::find(uniq.begin(), uniq.end(), name) == uniq.end()) uniq.push_back(name);
            }
            if (!uniq.empty()) {
                YAML::Node g(YAML::NodeType::Map);
                g["name"] = toUtf8(kDedupGroupName);
                g["type"] = "select";
                YAML::Node list(YAML::NodeType::Sequence);
                for (const auto& n : uniq) list.push_back(n);
                g["proxies"] = list;
                YAML::Node out(YAML::NodeType::Sequence);
                out.push_back(g);
                YAML::Node gs = cfg["proxy-groups"];
                if (gs && gs.IsSequence() && !gs.IsNull()) {
                    for (const auto& x : gs) out.push_back(x);
                }
                cfg["proxy-groups"] = out;
            }
        }
    }

    // 5) 原子写入 runtime.yaml
    r.path = joinPath(dataDir, L"runtime.yaml");
    if (!saveYamlFile(r.path, cfg, &err)) {
        r.error = L"save runtime.yaml failed: " + err;
        return r;
    }
    r.ok = true;
    return r;
}

}  // namespace cvs

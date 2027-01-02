#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cvs {

struct ApiResult {
    bool ok = false;
    int http_status = 0;
    std::string error;

    static ApiResult Ok(int status = 200) {
        ApiResult r;
        r.ok = true;
        r.http_status = status;
        return r;
    }
    static ApiResult Fail(const std::string& err, int status = 0) {
        ApiResult r;
        r.ok = false;
        r.http_status = status;
        r.error = err;
        return r;
    }
};

struct MihomoVersion {
    std::string version;
    bool meta = false;
};

struct ProxyGroupInfo {
    std::wstring name;
    std::wstring type;
    std::wstring now;
    std::vector<std::wstring> all;
};

struct ProxyNodeInfo {
    std::wstring name;
    std::wstring type;
    int delay = 0;
};

struct ProxiesSnapshot {
    std::vector<ProxyGroupInfo> groups;
    std::vector<ProxyNodeInfo> nodes;
};

struct ConfigSnapshot {
    std::wstring mode;
    int mixed_port = 0;
    bool allow_lan = false;
    bool tun_enable = false;
    std::wstring tun_stack;
};

struct TrafficSample {
    uint64_t up = 0;
    uint64_t down = 0;
};

// Minimal WinHTTP client for the mihomo external-controller REST + /traffic WebSocket.
class MihomoClient {
public:
    MihomoClient(std::wstring host, int port, std::wstring secret);
    ~MihomoClient();

    ApiResult Version(MihomoVersion* out) const;
    ApiResult Proxies(ProxiesSnapshot* out) const;
    ApiResult SelectProxy(const std::wstring& group, const std::wstring& node) const;
    ApiResult Delay(const std::wstring& name, const std::wstring& url, int timeout_ms, int* delay_ms) const;
    ApiResult GetConfigs(ConfigSnapshot* out) const;
    ApiResult SetMode(const std::wstring& mode) const;
    ApiResult Reload(const std::wstring& config_path) const;
    ApiResult CloseAllConnections() const;

    // Blocking loop on the calling thread; returns true if the WebSocket handshake succeeded.
    // Stops when *stop_flag becomes true (checked after each received frame; mihomo pushes ~1/s)
    // or when the socket closes/errors.
    bool TrafficLoop(const std::function<void(const TrafficSample&)>& cb, std::atomic<bool>* stop_flag) const;

private:
    struct HttpResponse {
        unsigned long status = 0;
        std::string body;
    };

    ApiResult Request(const std::wstring& method, const std::wstring& path, const std::string& body,
                      HttpResponse* resp, int timeout_ms) const;

    struct Transport;
    std::wstring host_;
    int port_ = 0;
    std::wstring secret_;
    std::shared_ptr<Transport> transport_;  // 同一核心会话的所有客户端副本共享 WinHTTP 连接
};

}  // namespace cvs

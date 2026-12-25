#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

#include "mihomo_client.h"
#include "third_party/nlohmann/json.hpp"

namespace cvn {
namespace {

std::string W2U8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring U82W(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

std::string UrlEncode(const std::wstring& w) {
    static const char* kHex = "0123456789ABCDEF";
    std::string u = W2U8(w);
    std::string out;
    out.reserve(u.size() * 3);
    for (unsigned char c : u) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back((char)c);
        } else {
            out.push_back('%');
            out.push_back(kHex[c >> 4]);
            out.push_back(kHex[c & 0x0F]);
        }
    }
    return out;
}

std::string WinErr(DWORD err) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                 FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, err, 0, (LPWSTR)&buf, 0, nullptr);
    std::wstring msg;
    if (n && buf) {
        msg.assign(buf, n);
        while (!msg.empty() && (msg.back() == L'\r' || msg.back() == L'\n' || msg.back() == L' ')) msg.pop_back();
    }
    if (buf) LocalFree(buf);
    if (msg.empty()) msg = L"error " + std::to_wstring(err);
    return W2U8(msg) + " (" + std::to_string(err) + ")";
}

std::string StatusError(unsigned long status, const std::string& body) {
    std::string msg = "HTTP " + std::to_string(status);
    if (!body.empty()) {
        msg += ": ";
        msg += body.substr(0, 300);
    }
    return msg;
}

}  // namespace

MihomoClient::MihomoClient(std::wstring host, int port, std::wstring secret)
    : host_(std::move(host)), port_(port), secret_(std::move(secret)) {}

ApiResult MihomoClient::Request(const std::wstring& method, const std::wstring& path,
                                const std::string& body, HttpResponse* resp, int timeout_ms) const {
    resp->status = 0;
    resp->body.clear();

    HINTERNET hSession = WinHttpOpen(L"ClashVergeNative/0.1", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return ApiResult::Fail("WinHttpOpen failed: " + WinErr(GetLastError()));
    WinHttpSetTimeouts(hSession, 2000, 2000, 5000, timeout_ms > 0 ? timeout_ms : 5000);

    HINTERNET hConnect = WinHttpConnect(hSession, host_.c_str(), (INTERNET_PORT)port_, 0);
    if (!hConnect) {
        std::string e = WinErr(GetLastError());
        WinHttpCloseHandle(hSession);
        return ApiResult::Fail("WinHttpConnect failed: " + e);
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, method.c_str(), path.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!hRequest) {
        std::string e = WinErr(GetLastError());
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return ApiResult::Fail("WinHttpOpenRequest failed: " + e);
    }

    std::wstring headers = L"Authorization: Bearer " + secret_ +
                           L"\r\nContent-Type: application/json\r\nAccept: application/json\r\n";
    WinHttpAddRequestHeaders(hRequest, headers.c_str(), (DWORD)-1,
                             WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);

    BOOL sent = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                   body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(),
                                   (DWORD)body.size(), (DWORD)body.size(), 0);
    if (!sent) {
        std::string e = WinErr(GetLastError());
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return ApiResult::Fail("WinHttpSendRequest failed: " + e);
    }

    if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        std::string e = WinErr(GetLastError());
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return ApiResult::Fail("WinHttpReceiveResponse failed: " + e);
    }

    DWORD status = 0, status_len = sizeof(status);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_len, WINHTTP_NO_HEADER_INDEX);
    resp->status = status;

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail) || avail == 0) break;
        std::string chunk((size_t)avail, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(hRequest, chunk.data(), avail, &read) || read == 0) break;
        resp->body.append(chunk.data(), read);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (resp->status >= 200 && resp->status < 300) return ApiResult::Ok((int)resp->status);
    return ApiResult::Fail(StatusError(resp->status, resp->body), (int)resp->status);
}

ApiResult MihomoClient::Version(MihomoVersion* out) const {
    HttpResponse resp;
    ApiResult r = Request(L"GET", L"/version", "", &resp, 3000);
    if (!r.ok) return r;
    try {
        auto j = nlohmann::json::parse(resp.body);
        if (out) {
            out->version = j.value("version", std::string());
            out->meta = j.value("meta", false);
        }
    } catch (const std::exception& e) {
        return ApiResult::Fail(std::string("version: invalid json: ") + e.what());
    }
    return ApiResult::Ok((int)resp.status);
}

ApiResult MihomoClient::Proxies(ProxiesSnapshot* out) const {
    HttpResponse resp;
    ApiResult r = Request(L"GET", L"/proxies", "", &resp, 5000);
    if (!r.ok) return r;
    ProxiesSnapshot snap;
    try {
        auto j = nlohmann::json::parse(resp.body);
        const auto& ps = j.at("proxies");
        for (auto it = ps.begin(); it != ps.end(); ++it) {
            const std::string name = it.key();
            const auto& v = it.value();
            const std::string type = v.value("type", std::string());
            if (v.contains("all") && v["all"].is_array()) {
                ProxyGroupInfo g;
                g.name = U82W(name);
                g.type = U82W(type);
                if (v.contains("now") && v["now"].is_string()) g.now = U82W(v["now"].get<std::string>());
                for (const auto& n : v["all"]) {
                    if (n.is_string()) g.all.push_back(U82W(n.get<std::string>()));
                }
                snap.groups.push_back(std::move(g));
            } else {
                ProxyNodeInfo n;
                n.name = U82W(name);
                n.type = U82W(type);
                if (v.contains("history") && v["history"].is_array() && !v["history"].empty()) {
                    const auto& h = v["history"].back();
                    if (h.contains("delay") && h["delay"].is_number()) n.delay = h.value("delay", 0);
                }
                snap.nodes.push_back(std::move(n));
            }
        }
    } catch (const std::exception& e) {
        return ApiResult::Fail(std::string("proxies: invalid json: ") + e.what());
    }
    if (out) *out = std::move(snap);
    return ApiResult::Ok((int)resp.status);
}

ApiResult MihomoClient::SelectProxy(const std::wstring& group, const std::wstring& node) const {
    std::string body = nlohmann::json{{"name", W2U8(node)}}.dump();
    std::wstring path = L"/proxies/" + U82W(UrlEncode(group));
    HttpResponse resp;
    return Request(L"PUT", path, body, &resp, 5000);
}

ApiResult MihomoClient::Delay(const std::wstring& name, const std::wstring& url, int timeout_ms,
                              int* delay_ms) const {
    std::wstring path = L"/proxies/" + U82W(UrlEncode(name)) + L"/delay?url=" + U82W(UrlEncode(url)) +
                        L"&timeout=" + std::to_wstring(timeout_ms);
    HttpResponse resp;
    ApiResult r = Request(L"GET", path, "", &resp, timeout_ms + 4000);
    if (!r.ok) return r;
    try {
        auto j = nlohmann::json::parse(resp.body);
        if (delay_ms) *delay_ms = j.value("delay", 0);
    } catch (const std::exception& e) {
        return ApiResult::Fail(std::string("delay: invalid json: ") + e.what());
    }
    return ApiResult::Ok((int)resp.status);
}

ApiResult MihomoClient::GetConfigs(ConfigSnapshot* out) const {
    HttpResponse resp;
    ApiResult r = Request(L"GET", L"/configs", "", &resp, 4000);
    if (!r.ok) return r;
    try {
        auto j = nlohmann::json::parse(resp.body);
        ConfigSnapshot c;
        c.mode = U82W(j.value("mode", std::string()));
        c.mixed_port = j.value("mixed-port", 0);
        c.allow_lan = j.value("allow-lan", false);
        if (j.contains("tun") && j["tun"].is_object()) {
            const auto& t = j["tun"];
            c.tun_enable = t.value("enable", false);
            c.tun_stack = U82W(t.value("stack", std::string()));
        }
        if (out) *out = std::move(c);
    } catch (const std::exception& e) {
        return ApiResult::Fail(std::string("configs: invalid json: ") + e.what());
    }
    return ApiResult::Ok((int)resp.status);
}

ApiResult MihomoClient::SetMode(const std::wstring& mode) const {
    std::string body = nlohmann::json{{"mode", W2U8(mode)}}.dump();
    HttpResponse resp;
    return Request(L"PATCH", L"/configs", body, &resp, 5000);
}

ApiResult MihomoClient::Reload(const std::wstring& config_path) const {
    std::string body = nlohmann::json{{"path", W2U8(config_path)}}.dump();
    HttpResponse resp;
    return Request(L"PUT", L"/configs?force=true", body, &resp, 10000);
}

ApiResult MihomoClient::CloseAllConnections() const {
    HttpResponse resp;
    return Request(L"DELETE", L"/connections", "", &resp, 5000);
}

bool MihomoClient::TrafficLoop(const std::function<void(const TrafficSample&)>& cb,
                               std::atomic<bool>* stop_flag) const {
    HINTERNET hSession = WinHttpOpen(L"ClashVergeNative/0.1", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;
    WinHttpSetTimeouts(hSession, 2000, 2000, 5000, 1200);

    HINTERNET hConnect = WinHttpConnect(hSession, host_.c_str(), (INTERNET_PORT)port_, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", L"/traffic", nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }
    std::wstring headers = L"Authorization: Bearer " + secret_ + L"\r\n";
    WinHttpAddRequestHeaders(hRequest, headers.c_str(), (DWORD)-1,
                             WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    WinHttpSetOption(hRequest, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0);

    HINTERNET hWs = nullptr;
    if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD status = 0, slen = sizeof(status);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen, WINHTTP_NO_HEADER_INDEX);
        if (status == 101) hWs = WinHttpWebSocketCompleteUpgrade(hRequest, 0);
    }
    WinHttpCloseHandle(hRequest);

    bool ok = false;
    if (hWs) {
        ok = true;
        std::string acc;
        char buf[8192];
        for (;;) {
            if (stop_flag && stop_flag->load()) break;
            DWORD n = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE bt = WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE;
            DWORD err = WinHttpWebSocketReceive(hWs, buf, sizeof(buf), &n, &bt);
            if (err == ERROR_WINHTTP_TIMEOUT) continue;  // 无数据：回到循环顶部检查停止标志
            if (err != ERROR_SUCCESS) break;
            if (bt == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE ||
                bt == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE) {
                acc.append(buf, n);
                if (bt == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
                    try {
                        auto j = nlohmann::json::parse(acc);
                        TrafficSample s;
                        s.up = j.value("up", (uint64_t)0);
                        s.down = j.value("down", (uint64_t)0);
                        if (cb) cb(s);
                    } catch (...) {
                    }
                    acc.clear();
                }
            } else if (bt == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
                break;
            } else {
                acc.clear();
            }
        }
        // 不等待对端 close 帧：WinHttpWebSocketClose 会阻塞等待握手，导致退出拖慢约 10s
        WinHttpCloseHandle(hWs);
    }

    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

}  // namespace cvn

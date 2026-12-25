#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "core_process.h"
#include "mihomo_client.h"
#include "sysproxy.h"
#include "autostart.h"

using namespace cvn;

namespace {

int g_pass = 0;
int g_fail = 0;

void Check(bool cond, const std::string& name) {
    if (cond) {
        ++g_pass;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++g_fail;
        std::cout << "[FAIL] " << name << "\n";
    }
}

std::string W2U8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring GetEnvW(const wchar_t* name, const std::wstring& fallback) {
    DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return fallback;
    std::wstring out(n, L'\0');
    DWORD got = GetEnvironmentVariableW(name, out.data(), n);
    if (got == 0) return fallback;
    out.resize(got);
    return out;
}

bool WriteFileUtf8(const std::wstring& path, const std::string& text) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, text.data(), (DWORD)text.size(), &written, nullptr);
    CloseHandle(f);
    return ok && written == (DWORD)text.size();
}

void PrintLogTail(const std::wstring& path, size_t max_bytes = 1500) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        std::cout << "  (no core log at " << W2U8(path) << ")\n";
        return;
    }
    LARGE_INTEGER size{};
    GetFileSizeEx(f, &size);
    LONGLONG start = size.QuadPart > (LONGLONG)max_bytes ? size.QuadPart - (LONGLONG)max_bytes : 0;
    LARGE_INTEGER pos{};
    pos.QuadPart = start;
    SetFilePointerEx(f, pos, nullptr, FILE_BEGIN);
    std::string buf((size_t)(size.QuadPart - start), '\0');
    DWORD read = 0;
    ReadFile(f, buf.data(), (DWORD)buf.size(), &read, nullptr);
    CloseHandle(f);
    std::cout << "---- core.log tail ----\n" << buf.substr(0, read) << "\n-----------------------\n";
}

// Tiny local HTTP 204 server for the delay test (mihomo DIRECT -> 127.0.0.1:17898).
std::atomic<bool> g_http_stop{false};
SOCKET g_http_sock = INVALID_SOCKET;
std::thread g_http_thread;

bool StartLocal204Server(int port) {
    g_http_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_http_sock == INVALID_SOCKET) return false;
    int yes = 1;
    setsockopt(g_http_sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((u_short)port);
    if (bind(g_http_sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) return false;
    if (listen(g_http_sock, 8) != 0) return false;
    g_http_stop = false;
    g_http_thread = std::thread([port]() {
        while (!g_http_stop.load()) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(g_http_sock, &rfds);
            timeval tv{0, 200 * 1000};
            int sel = select(0, &rfds, nullptr, nullptr, &tv);
            if (sel <= 0) continue;
            SOCKET c = accept(g_http_sock, nullptr, nullptr);
            if (c == INVALID_SOCKET) continue;
            char buf[2048];
            int n = recv(c, buf, sizeof(buf), 0);
            (void)n;
            const char* resp = "HTTP/1.1 204 No Content\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            send(c, resp, (int)strlen(resp), 0);
            closesocket(c);
        }
    });
    return true;
}

void StopLocal204Server() {
    g_http_stop = true;
    if (g_http_sock != INVALID_SOCKET) {
        closesocket(g_http_sock);
        g_http_sock = INVALID_SOCKET;
    }
    if (g_http_thread.joinable()) g_http_thread.join();
}

}  // namespace

int wmain() {
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);

    const int kMixedPort = 17897;
    const int kControllerPort = 19097;
    const int kDelayServerPort = 17898;
    const std::wstring kSecret = L"test-secret";

    std::wstring sandbox = GetEnvW(L"CVN_APP_DIR", L"F:\\VAI\\home\\temp\\clash-verge-plan\\sandbox-C02");
    std::wstring data_dir = sandbox + L"\\data";
    std::wstring logs_dir = data_dir + L"\\logs";
    std::wstring runtime_path = data_dir + L"\\runtime.yaml";
    std::wstring log_path = logs_dir + L"\\core.log";
    CreateDirectoryW(sandbox.c_str(), nullptr);
    CreateDirectoryW(data_dir.c_str(), nullptr);
    CreateDirectoryW(logs_dir.c_str(), nullptr);

    std::wstring core_path = GetEnvW(L"CVN_CORE_PATH", L"D:\\Program Files\\Clash Verge\\verge-mihomo.exe");
    if (GetFileAttributesW(core_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::cout << "[FAIL] core not found: " << W2U8(core_path) << "\n";
        WSACleanup();
        return 2;
    }

    if (IsTcpPortListening(kMixedPort) || IsTcpPortListening(kControllerPort) ||
        IsTcpPortListening(kDelayServerPort)) {
        std::cout << "[FAIL] sandbox ports 17897/19097/17898 already in use; aborting without killing anything\n";
        WSACleanup();
        return 2;
    }

    const std::string config =
        "mixed-port: 17897\n"
        "allow-lan: false\n"
        "mode: rule\n"
        "log-level: info\n"
        "external-controller: 127.0.0.1:19097\n"
        "secret: test-secret\n"
        "proxies: []\n"
        "proxy-groups:\n"
        "  - name: TestGroup\n"
        "    type: select\n"
        "    proxies:\n"
        "      - DIRECT\n"
        "      - REJECT\n"
        "rules:\n"
        "  - DOMAIN-SUFFIX,example.com,DIRECT\n"
        "  - MATCH,DIRECT\n";
    if (!WriteFileUtf8(runtime_path, config)) {
        std::cout << "[FAIL] cannot write runtime.yaml\n";
        WSACleanup();
        return 2;
    }

    Check(StartLocal204Server(kDelayServerPort), "local 204 server on 17898");

    CoreProcess core;
    ProcessStartResult sr = core.Start(core_path, data_dir, runtime_path, log_path);
    Check(sr.ok, "CoreProcess::Start");
    if (!sr.ok) {
        std::cout << "  error: " << sr.error << "\n";
        StopLocal204Server();
        WSACleanup();
        return 1;
    }
    DWORD core_pid = sr.pid;
    std::cout << "  core pid=" << core_pid << "\n";

    bool ready = core.WaitReady(kControllerPort, kSecret, 15000);
    Check(ready, "CoreProcess::WaitReady");
    if (!ready) {
        PrintLogTail(log_path);
        core.Stop();
        StopLocal204Server();
        WSACleanup();
        return 1;
    }
    Check(core.IsRunning(), "CoreProcess::IsRunning");
    Check(core.GetPid() == core_pid, "CoreProcess::GetPid");

    MihomoClient client(L"127.0.0.1", kControllerPort, kSecret);

    MihomoVersion ver;
    ApiResult r = client.Version(&ver);
    Check(r.ok && !ver.version.empty(), "MihomoClient::Version");
    std::cout << "  version=" << ver.version << " meta=" << (ver.meta ? "true" : "false") << "\n";

    ProxiesSnapshot snap;
    r = client.Proxies(&snap);
    Check(r.ok, "MihomoClient::Proxies");
    bool has_group = false, group_now_direct = false;
    for (const auto& g : snap.groups) {
        if (g.name == L"TestGroup") {
            has_group = true;
            group_now_direct = (g.now == L"DIRECT");
        }
    }
    bool has_direct = false, has_reject = false;
    for (const auto& n : snap.nodes) {
        if (n.name == L"DIRECT") has_direct = true;
        if (n.name == L"REJECT") has_reject = true;
    }
    Check(has_group, "Proxies: group TestGroup present");
    Check(group_now_direct, "Proxies: TestGroup now=DIRECT");
    Check(has_direct && has_reject, "Proxies: DIRECT and REJECT nodes present");
    std::cout << "  groups=" << snap.groups.size() << " nodes=" << snap.nodes.size() << "\n";

    r = client.SelectProxy(L"TestGroup", L"REJECT");
    Check(r.ok, "SelectProxy TestGroup->REJECT");
    {
        ProxiesSnapshot snap2;
        ApiResult r2 = client.Proxies(&snap2);
        bool now_reject = false;
        for (const auto& g : snap2.groups)
            if (g.name == L"TestGroup") now_reject = (g.now == L"REJECT");
        Check(r2.ok && now_reject, "Proxies: TestGroup now=REJECT after select");
    }
    r = client.SelectProxy(L"TestGroup", L"DIRECT");
    Check(r.ok, "SelectProxy TestGroup->DIRECT");

    int delay = -1;
    r = client.Delay(L"DIRECT", L"http://127.0.0.1:17898/generate_204", 3000, &delay);
    Check(r.ok && delay >= 0, "Delay DIRECT via local 204");
    if (!r.ok) std::cout << "  delay error: " << r.error << "\n";
    std::cout << "  delay=" << delay << "ms\n";

    ConfigSnapshot cfg;
    r = client.GetConfigs(&cfg);
    Check(r.ok, "GetConfigs");
    Check(cfg.mode == L"rule" && cfg.mixed_port == kMixedPort && !cfg.tun_enable,
          "GetConfigs: mode=rule mixed-port=17897 tun=false");
    std::cout << "  mode=" << W2U8(cfg.mode) << " mixed-port=" << cfg.mixed_port
              << " tun=" << (cfg.tun_enable ? "true" : "false") << "\n";

    r = client.SetMode(L"global");
    Check(r.ok, "SetMode global");
    {
        ConfigSnapshot c2;
        ApiResult r2 = client.GetConfigs(&c2);
        Check(r2.ok && c2.mode == L"global", "GetConfigs: mode=global");
    }
    r = client.SetMode(L"rule");
    Check(r.ok, "SetMode rule");
    {
        ConfigSnapshot c3;
        ApiResult r3 = client.GetConfigs(&c3);
        Check(r3.ok && c3.mode == L"rule", "GetConfigs: mode=rule");
    }

    r = client.Reload(runtime_path);
    Check(r.ok, "Reload runtime.yaml");
    Sleep(300);
    {
        ConfigSnapshot c4;
        ApiResult r4 = client.GetConfigs(&c4);
        Check(r4.ok && c4.mode == L"rule" && c4.mixed_port == kMixedPort, "GetConfigs after reload");
    }

    r = client.CloseAllConnections();
    Check(r.ok, "CloseAllConnections");

    // Traffic WebSocket: expect at least one sample within ~4s.
    std::atomic<bool> stop_traffic{false};
    std::atomic<int> samples{0};
    std::atomic<uint64_t> last_down{0};
    std::thread traffic_thread([&]() {
        client.TrafficLoop(
            [&](const TrafficSample& s) {
                ++samples;
                last_down = s.down;
            },
            &stop_traffic);
    });
    for (int i = 0; i < 40 && samples.load() == 0; ++i) Sleep(100);
    stop_traffic = true;
    traffic_thread.join();
    Check(samples.load() >= 1, "TrafficLoop received /traffic sample");
    std::cout << "  traffic samples=" << samples.load() << " last_down=" << last_down.load() << "\n";

    // Stop + verify no residue.
    core.Stop();
    Check(!core.IsRunning(), "CoreProcess::Stop -> not running");
    Sleep(300);
    Check(!IsTcpPortListening(kControllerPort), "controller port 19097 released");
    Check(!IsTcpPortListening(kMixedPort), "mixed port 17897 released");
    bool alive = false;
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, core_pid);
    if (hp) {
        DWORD code = 0;
        if (GetExitCodeProcess(hp, &code)) alive = (code == STILL_ACTIVE);
        CloseHandle(hp);
    }
    Check(!alive, "no residual core process for pid");

    // ---- sysproxy (read-only against real registry; serialization with fake data) ----
    SysProxyState real_state;
    Check(SysProxy::ReadState(&real_state), "SysProxy::ReadState (read-only)");
    std::cout << "  current ProxyEnable=" << (real_state.enable ? "1" : "0") << "\n";
    {
        SysProxyState fake;
        fake.enable = true;
        fake.server = L"127.0.0.1:7897";
        fake.override_ = L"<local>;localhost";
        std::string text = SysProxy::SerializeState(fake);
        SysProxyState back;
        bool parsed = SysProxy::ParseState(text, &back);
        Check(parsed && back.enable && back.server == fake.server && back.override_ == fake.override_,
              "SysProxy Serialize/Parse roundtrip");
        SysProxyState bad;
        Check(!SysProxy::ParseState("garbage", &bad), "SysProxy Parse rejects garbage");
    }
    {
        std::wstring bak = sandbox + L"\\sysproxy_test.bak";
        DeleteFileW(bak.c_str());
        ApiResult br = SysProxy::BackupTo(bak);
        bool exists = GetFileAttributesW(bak.c_str()) != INVALID_FILE_ATTRIBUTES;
        Check(br.ok && exists, "SysProxy::BackupTo writes file");
        if (exists) {
            HANDLE f = CreateFileW(bak.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            char buf[1024];
            DWORD rd = 0;
            bool has_key = false;
            if (f != INVALID_HANDLE_VALUE && ReadFile(f, buf, sizeof(buf), &rd, nullptr)) {
                has_key = std::string(buf, rd).find("ProxyEnable=") != std::string::npos;
            }
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
            Check(has_key, "SysProxy backup contains ProxyEnable=");
            DeleteFileW(bak.c_str());
        }
        ApiResult rr = SysProxy::RestoreIfDirty(sandbox + L"\\no_such_backup.bak");
        Check(rr.ok, "SysProxy::RestoreIfDirty no-op when clean");
    }

    // ---- autostart (no registry mutation) ----
    Check(AutoStart::BuildCommand(L"C:\\Program Files\\CVN\\app.exe") ==
              L"\"C:\\Program Files\\CVN\\app.exe\" --silent",
          "AutoStart::BuildCommand");
    bool autostart_now = AutoStart::IsEnabled();
    Check(true, "AutoStart::IsEnabled callable");
    std::cout << "  autostart currently=" << (autostart_now ? "true" : "false") << "\n";

    StopLocal204Server();
    WSACleanup();

    std::cout << "==== PASS " << g_pass << " FAIL " << g_fail << " ====\n";
    return g_fail == 0 ? 0 : 1;
}

#include <windows.h>
#include <winhttp.h>
#include <cstdio>
#include <string>
#include <vector>
#include "third_party/nlohmann/json.hpp"

using json = nlohmann::json;

static int g_pass = 0;
static int g_fail = 0;

static void Check(bool cond, const char* name, const std::string& detail = "") {
    if (cond) {
        g_pass++;
        printf("PASS %s\n", name);
    } else {
        g_fail++;
        printf("FAIL %s %s\n", name, detail.c_str());
    }
}

static bool WriteAll(HANDLE h, const void* data, DWORD n) {
    const BYTE* p = static_cast<const BYTE*>(data);
    DWORD wr = 0;
    while (n > 0) {
        if (!WriteFile(h, p, n, &wr, nullptr) || wr == 0) return false;
        p += wr;
        n -= wr;
    }
    return true;
}

static bool ReadAll(HANDLE h, void* data, DWORD n) {
    BYTE* p = static_cast<BYTE*>(data);
    DWORD got = 0;
    while (got < n) {
        DWORD rd = 0;
        if (!ReadFile(h, p + got, n - got, &rd, nullptr) || rd == 0) return false;
        got += rd;
    }
    return true;
}

static bool SendFrame(HANDLE h, const std::string& s) {
    DWORD len = (DWORD)s.size();
    BYTE hdr[4] = {static_cast<BYTE>(len & 0xFF), static_cast<BYTE>((len >> 8) & 0xFF),
                   static_cast<BYTE>((len >> 16) & 0xFF), static_cast<BYTE>((len >> 24) & 0xFF)};
    return WriteAll(h, hdr, 4) && WriteAll(h, s.data(), len);
}

static bool RecvFrame(HANDLE h, std::string& out) {
    BYTE hdr[4];
    if (!ReadAll(h, hdr, 4)) return false;
    DWORD len = (DWORD)hdr[0] | ((DWORD)hdr[1] << 8) | ((DWORD)hdr[2] << 16) | ((DWORD)hdr[3] << 24);
    if (len == 0 || len > (1u << 20)) return false;
    out.resize(len);
    return ReadAll(h, out.data(), len);
}

static bool Request(HANDLE pipe, const json& req, json& resp) {
    if (!SendFrame(pipe, req.dump())) return false;
    std::string s;
    if (!RecvFrame(pipe, s)) return false;
    try {
        resp = json::parse(s);
    } catch (...) {
        return false;
    }
    return true;
}

static HANDLE ConnectPipe(int timeoutMs) {
    ULONGLONG start = GetTickCount64();
    for (;;) {
        HANDLE h = CreateFileW(L"\\\\.\\pipe\\clash-verge-native-svc", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) return h;
        if ((int)(GetTickCount64() - start) > timeoutMs) return INVALID_HANDLE_VALUE;
        Sleep(100);
    }
}

static DWORD HttpGetStatus(int port, const wchar_t* path, const wchar_t* bearer) {
    HINTERNET ses = WinHttpOpen(L"cvn-svc-test/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) return 0;
    WinHttpSetTimeouts(ses, 2000, 2000, 2000, 3000);
    HINTERNET con = WinHttpConnect(ses, L"127.0.0.1", (INTERNET_PORT)port, 0);
    DWORD status = 0;
    if (con) {
        HINTERNET req = WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
        if (req) {
            std::wstring hdr = std::wstring(L"Authorization: Bearer ") + bearer;
            if (WinHttpSendRequest(req, hdr.c_str(), (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(req, nullptr)) {
                DWORD sz = sizeof(status);
                WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz,
                                    WINHTTP_NO_HEADER_INDEX);
            }
            WinHttpCloseHandle(req);
        }
        WinHttpCloseHandle(con);
    }
    WinHttpCloseHandle(ses);
    return status;
}

static std::wstring JoinPath(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    wchar_t last = a.back();
    if (last == L'\\' || last == L'/') return a + b;
    return a + L"\\" + b;
}

static std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

static bool WriteTextFile(const std::wstring& path, const std::string& text) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = WriteAll(h, text.data(), (DWORD)text.size());
    CloseHandle(h);
    return ok;
}

static bool FileHasBytes(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return false;
    return d.nFileSizeLow > 0 || d.nFileSizeHigh > 0;
}

int wmain(int argc, wchar_t** argv) {
    std::wstring svcPath, corePath, sandbox;
    for (int i = 1; i < argc; ++i) {
        if (wcscmp(argv[i], L"--svc") == 0 && i + 1 < argc) svcPath = argv[++i];
        else if (wcscmp(argv[i], L"--core") == 0 && i + 1 < argc) corePath = argv[++i];
        else if (wcscmp(argv[i], L"--sandbox") == 0 && i + 1 < argc) sandbox = argv[++i];
    }
    if (svcPath.empty() || corePath.empty() || sandbox.empty()) {
        wprintf(L"usage: svc_test.exe --svc <verge-svc.exe> --core <verge-mihomo.exe> --sandbox <dir>\n");
        return 2;
    }

    std::wstring dataDir = JoinPath(sandbox, L"data");
    std::wstring logsDir = JoinPath(sandbox, L"logs");
    CreateDirectoryW(sandbox.c_str(), nullptr);
    CreateDirectoryW(dataDir.c_str(), nullptr);
    CreateDirectoryW(logsDir.c_str(), nullptr);
    std::wstring configPath = JoinPath(sandbox, L"config.yaml");
    const char* cfg =
        "mixed-port: 17898\n"
        "external-controller: 127.0.0.1:19098\n"
        "secret: test-secret\n"
        "mode: rule\n"
        "log-level: info\n"
        "allow-lan: false\n"
        "rules:\n"
        "  - MATCH,DIRECT\n";
    if (!WriteTextFile(configPath, cfg)) {
        printf("FAIL prepare config.yaml\n");
        return 1;
    }

    // Launch verge-svc --console with stdout/stderr redirected.
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE hSvcLog = CreateFileW(JoinPath(logsDir, L"svc_console.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                 OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    std::wstring svcCmd = L"\"" + svcPath + L"\" --console";
    std::vector<wchar_t> cmdBuf(svcCmd.begin(), svcCmd.end());
    cmdBuf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hSvcLog;
    si.hStdError = hSvcLog;
    si.hStdInput = nullptr;
    PROCESS_INFORMATION svcPi{};
    BOOL spawned = CreateProcessW(svcPath.c_str(), cmdBuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, sandbox.c_str(), &si, &svcPi);
    if (hSvcLog != INVALID_HANDLE_VALUE) CloseHandle(hSvcLog);
    if (!spawned) {
        printf("FAIL spawn verge-svc --console (%lu)\n", GetLastError());
        return 1;
    }
    CloseHandle(svcPi.hThread);
    HANDLE hSvcProc = svcPi.hProcess;

    HANDLE pipe = ConnectPipe(8000);
    Check(pipe != INVALID_HANDLE_VALUE, "pipe connect");
    if (pipe == INVALID_HANDLE_VALUE) {
        TerminateProcess(hSvcProc, 1);
        CloseHandle(hSvcProc);
        return 1;
    }

    json resp;
    bool ok = Request(pipe, json{{"cmd", "ping"}}, resp);
    Check(ok && resp.value("ok", false) && resp["data"].value("version", std::string()) != "", "ping");

    ok = Request(pipe, json{{"cmd", "status"}}, resp);
    Check(ok && resp.value("ok", false) && resp["data"].value("running", true) == false, "status initial not running");

    ok = Request(pipe, json{{"cmd", "start"}}, resp);
    Check(ok && resp.value("ok", true) == false, "start before stage rejected");

    ok = Request(pipe, json{{"cmd", "stage"}, {"core_path", "C:\\definitely_missing\\verge-mihomo.exe"}, {"data_dir", "C:\\definitely_missing"},
                            {"config_path", "C:\\definitely_missing\\x.yaml"}},
                 resp);
    Check(ok && resp.value("ok", true) == false, "stage invalid paths rejected");

    std::wstring badPath = JoinPath(sandbox, L"bad.yaml");
    WriteTextFile(badPath, "mixed-port: not-a-number\nmode: nonsense-mode\n");
    ok = Request(pipe, json{{"cmd", "stage"}, {"core_path", ToUtf8(corePath)}, {"data_dir", ToUtf8(dataDir)}, {"config_path", ToUtf8(badPath)}}, resp);
    bool badStaged = ok && resp.value("ok", false);
    ok = Request(pipe, json{{"cmd", "start"}}, resp);
    Check(badStaged && ok && resp.value("ok", true) == false && resp.value("error", std::string()).find("config test failed") != std::string::npos,
          "start rejects invalid config (precheck)", ok ? resp.value("error", std::string()) : "no response");

    ok = Request(pipe, json{{"cmd", "stage"}, {"core_path", ToUtf8(corePath)}, {"data_dir", ToUtf8(dataDir)}, {"config_path", ToUtf8(configPath)}}, resp);
    Check(ok && resp.value("ok", false), "stage valid", ok ? resp.value("error", std::string()) : "no response");

    ok = Request(pipe, json{{"cmd", "start"}}, resp);
    DWORD corePid = ok && resp.contains("data") ? resp["data"].value("pid", 0ul) : 0;
    Check(ok && resp.value("ok", false) && corePid > 0, "start core", ok ? resp.value("error", std::string()) : "no response");

    DWORD httpStatus = 0;
    for (int i = 0; i < 60 && corePid > 0; ++i) {
        httpStatus = HttpGetStatus(19098, L"/version", L"test-secret");
        if (httpStatus == 200) break;
        Sleep(150);
    }
    Check(httpStatus == 200, "controller /version reachable", "status=" + std::to_string(httpStatus));

    ok = Request(pipe, json{{"cmd", "status"}}, resp);
    Check(ok && resp.value("ok", false) && resp["data"].value("running", false) == true && resp["data"].value("pid", 0ul) == corePid,
          "status running with pid");

    ok = Request(pipe, json{{"cmd", "stop"}}, resp);
    Check(ok && resp.value("ok", false), "stop core");

    Sleep(300);
    ok = Request(pipe, json{{"cmd", "status"}}, resp);
    Check(ok && resp.value("ok", false) && resp["data"].value("running", true) == false, "status not running after stop");
    httpStatus = HttpGetStatus(19098, L"/version", L"test-secret");
    Check(httpStatus == 0, "controller unreachable after stop", "status=" + std::to_string(httpStatus));

    Check(FileHasBytes(JoinPath(dataDir, L"logs\\core.log")), "core.log written");
    Check(FileHasBytes(JoinPath(dataDir, L"logs\\service.log")), "service.log written");

    ok = Request(pipe, json{{"cmd", "shutdown"}}, resp);
    Check(ok && resp.value("ok", false), "shutdown console server");
    CloseHandle(pipe);
    DWORD wr = WaitForSingleObject(hSvcProc, 5000);
    Check(wr == WAIT_OBJECT_0, "svc process exited after shutdown");
    if (wr != WAIT_OBJECT_0) TerminateProcess(hSvcProc, 1);
    CloseHandle(hSvcProc);

    if (corePid > 0) {
        HANDLE hp = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, corePid);
        if (hp) {
            if (WaitForSingleObject(hp, 0) == WAIT_TIMEOUT) TerminateProcess(hp, 1);
            CloseHandle(hp);
        }
    }

    printf("SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

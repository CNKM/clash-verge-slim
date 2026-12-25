#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <string>
#include <vector>

#include "core_process.h"
#include "mihomo_client.h"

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

std::wstring ParentDir(const std::wstring& path) {
    size_t pos = path.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return {};
    return path.substr(0, pos);
}

void EnsureDir(const std::wstring& dir) {
    if (!dir.empty()) CreateDirectoryW(dir.c_str(), nullptr);
}

}  // namespace

CoreProcess::~CoreProcess() { Stop(); }

ProcessStartResult CoreProcess::Start(const std::wstring& core_path, const std::wstring& data_dir,
                                      const std::wstring& config_path, const std::wstring& log_path) {
    ProcessStartResult res;
    if (IsRunning()) {
        res.error = "core process already running";
        res.pid = pid_;
        return res;
    }
    if (GetFileAttributesW(core_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        res.error = "core executable not found: " + W2U8(core_path);
        return res;
    }
    if (GetFileAttributesW(config_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        res.error = "config file not found: " + W2U8(config_path);
        return res;
    }

    EnsureDir(data_dir);
    EnsureDir(ParentDir(log_path));

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hLog = CreateFileW(log_path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hLog == INVALID_HANDLE_VALUE) {
        res.error = "open log file failed: " + WinErr(GetLastError());
        return res;
    }

    std::wstring cmd = L"\"" + core_path + L"\" -d \"" + data_dir + L"\" -f \"" + config_path + L"\"";
    std::vector<wchar_t> cmd_buf(cmd.begin(), cmd.end());
    cmd_buf.push_back(L'\0');

    // Only the log handle is inherited (PROC_THREAD_ATTRIBUTE_HANDLE_LIST).
    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
    std::vector<BYTE> attr_mem(attr_size ? attr_size : 1);
    auto* attr = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_mem.data());
    bool attr_ok = InitializeProcThreadAttributeList(attr, 1, 0, &attr_size) != FALSE;
    HANDLE inherit_list[1] = {hLog};
    if (attr_ok) {
        UpdateProcThreadAttribute(attr, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit_list,
                                  sizeof(inherit_list), nullptr, nullptr);
    }

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdOutput = hLog;
    si.StartupInfo.hStdError = hLog;
    si.StartupInfo.hStdInput = nullptr;
    si.lpAttributeList = attr_ok ? attr : nullptr;

    PROCESS_INFORMATION pi{};
    DWORD flags = CREATE_NO_WINDOW | (attr_ok ? EXTENDED_STARTUPINFO_PRESENT : 0);
    BOOL ok = CreateProcessW(core_path.c_str(), cmd_buf.data(), nullptr, nullptr, TRUE, flags, nullptr,
                             data_dir.empty() ? nullptr : data_dir.c_str(), &si.StartupInfo, &pi);

    DWORD create_err = ok ? 0 : GetLastError();
    if (attr_ok) DeleteProcThreadAttributeList(attr);
    CloseHandle(hLog);

    if (!ok) {
        res.error = "CreateProcessW failed: " + WinErr(create_err);
        return res;
    }
    CloseHandle(pi.hThread);
    hProcess_ = pi.hProcess;
    pid_ = pi.dwProcessId;

    // Kill the core if this process dies unexpectedly (crash recovery).
    hJob_ = CreateJobObjectW(nullptr, nullptr);
    if (hJob_) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(hJob_, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
        AssignProcessToJobObject(hJob_, hProcess_);
    }

    res.ok = true;
    res.pid = pid_;
    return res;
}

void CoreProcess::Stop() {
    if (hProcess_) {
        DWORD code = 0;
        if (GetExitCodeProcess(hProcess_, &code) && code == STILL_ACTIVE) {
            TerminateProcess(hProcess_, 0);
            WaitForSingleObject(hProcess_, 3000);
        }
        CloseHandle(hProcess_);
        hProcess_ = nullptr;
    }
    if (hJob_) {
        CloseHandle(hJob_);
        hJob_ = nullptr;
    }
    pid_ = 0;
}

bool CoreProcess::IsRunning() const {
    if (!hProcess_) return false;
    DWORD code = 0;
    if (!GetExitCodeProcess(hProcess_, &code)) return false;
    return code == STILL_ACTIVE;
}

DWORD CoreProcess::GetPid() const { return IsRunning() ? pid_ : 0; }

bool CoreProcess::WaitReady(int controller_port, const std::wstring& secret, int timeout_ms) {
    ULONGLONG start = GetTickCount64();
    MihomoClient client(L"127.0.0.1", controller_port, secret);
    while (GetTickCount64() - start < (ULONGLONG)timeout_ms) {
        if (!IsRunning()) return false;
        MihomoVersion v;
        if (client.Version(&v).ok) return true;
        Sleep(150);
    }
    return false;
}

bool IsTcpPortListening(int port) {
    static bool wsa_ready = [] {
        WSADATA d{};
        WSAStartup(MAKEWORD(2, 2), &d);
        return true;
    }();
    (void)wsa_ready;
    if (port <= 0 || port > 65535) return false;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((u_short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    u_long nonblocking = 1;
    ioctlsocket(s, FIONBIO, &nonblocking);
    bool listening = false;
    int rc = connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    if (rc == 0) {
        listening = true;
    } else if (WSAGetLastError() == WSAEWOULDBLOCK) {
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(s, &wfds);
        timeval tv{0, 300 * 1000};
        if (select(0, nullptr, &wfds, nullptr, &tv) > 0) {
            int err = 0;
            int len = sizeof(err);
            if (getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &len) == 0) {
                listening = (err == 0);
            }
        }
    }
    closesocket(s);
    return listening;
}

}  // namespace cvn

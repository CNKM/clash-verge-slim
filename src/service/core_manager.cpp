#include "core_manager.h"
#include "svc_common.h"
#include <cstdio>
#include <cwctype>
#include <vector>

namespace cvnsvc {
namespace {

bool FileNameLooksLikeMihomo(const std::wstring& path) {
    std::wstring fn = FileNameOf(path);
    for (auto& ch : fn) ch = (wchar_t)towlower(ch);
    if (fn.size() <= 4) return false;
    if (fn.compare(fn.size() - 4, 4, L".exe") != 0) return false;
    return fn.find(L"mihomo") != std::wstring::npos;
}

}  // namespace

CoreManager::~CoreManager() {
    std::lock_guard<std::mutex> lk(mu_);
    StopLocked();
}

void CoreManager::Log(const std::wstring& msg) {
    std::wstring path = data_dir_.empty() ? std::wstring(kFallbackLogPath) : data_dir_ + L"\\logs\\service.log";
    AppendLogLine(path, WideToUtf8(msg));
    if (console_) fwprintf(stderr, L"[verge-svc] %ls\n", msg.c_str());
}

bool CoreManager::Stage(const std::wstring& core_path, const std::wstring& data_dir, const std::wstring& config_path, std::wstring& err) {
    std::lock_guard<std::mutex> lk(mu_);
    last_error_.clear();
    if (!IsAbsolutePath(core_path) || !IsAbsolutePath(data_dir) || !IsAbsolutePath(config_path)) {
        err = L"stage requires absolute core_path, data_dir and config_path";
        last_error_ = err;
        return false;
    }
    if (!FileExistsW(core_path)) {
        err = L"core_path not found: " + core_path;
        last_error_ = err;
        return false;
    }
    if (!FileNameLooksLikeMihomo(core_path)) {
        err = L"core_path must be a *mihomo*.exe binary";
        last_error_ = err;
        return false;
    }
    if (!FileExistsW(config_path)) {
        err = L"config_path not found: " + config_path;
        last_error_ = err;
        return false;
    }
    if (!DirExistsW(data_dir)) {
        err = L"data_dir not found: " + data_dir;
        last_error_ = err;
        return false;
    }
    core_path_ = core_path;
    data_dir_ = data_dir;
    config_path_ = config_path;
    staged_ = true;
    Log(L"staged core=" + core_path + L" data=" + data_dir + L" config=" + config_path);
    return true;
}

bool CoreManager::IsRunningLocked() {
    if (!hproc_) return false;
    DWORD code = 0;
    if (!GetExitCodeProcess(hproc_, &code) || code != STILL_ACTIVE) {
        CloseHandle(hproc_);
        hproc_ = nullptr;
        if (code != 0 && code != STILL_ACTIVE) {
            last_error_ = L"core exited (exit " + std::to_wstring(code) + L")";
        }
        pid_ = 0;
        return false;
    }
    return true;
}

void CoreManager::StopLocked() {
    if (!hproc_) {
        pid_ = 0;
        return;
    }
    DWORD code = 0;
    if (GetExitCodeProcess(hproc_, &code) && code == STILL_ACTIVE) {
        TerminateProcess(hproc_, 0);
        WaitForSingleObject(hproc_, 3000);
    }
    CloseHandle(hproc_);
    hproc_ = nullptr;
    Log(L"core stopped pid=" + std::to_wstring(pid_));
    pid_ = 0;
}

bool CoreManager::TestConfigLocked(std::wstring& err) {
    std::wstring cmd = L"\"" + core_path_ + L"\" -d \"" + data_dir_ + L"\" -f \"" + config_path_ + L"\" -t";
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE r = nullptr, w = nullptr;
    if (!CreatePipe(&r, &w, &sa, 0)) {
        err = L"CreatePipe failed: " + std::to_wstring(GetLastError());
        return false;
    }
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    HANDLE hNul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = w;
    si.hStdError = w;
    si.hStdInput = hNul;
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmdbuf(cmd.begin(), cmd.end());
    cmdbuf.push_back(L'\0');
    BOOL ok = CreateProcessW(core_path_.c_str(), cmdbuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, data_dir_.c_str(), &si, &pi);
    DWORD createErr = GetLastError();
    CloseHandle(w);
    if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
    if (!ok) {
        CloseHandle(r);
        err = L"config test spawn failed: " + std::to_wstring(createErr);
        return false;
    }
    std::string out;
    char buf[4096];
    ULONGLONG startTick = GetTickCount64();
    bool timedOut = false;
    for (;;) {
        DWORD avail = 0;
        if (PeekNamedPipe(r, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            DWORD want = avail > sizeof(buf) ? (DWORD)sizeof(buf) : avail;
            DWORD rd = 0;
            if (ReadFile(r, buf, want, &rd, nullptr) && rd > 0) out.append(buf, rd);
            continue;
        }
        DWORD st = WaitForSingleObject(pi.hProcess, 50);
        if (st == WAIT_OBJECT_0) {
            while (PeekNamedPipe(r, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
                DWORD want = avail > sizeof(buf) ? (DWORD)sizeof(buf) : avail;
                DWORD rd = 0;
                if (ReadFile(r, buf, want, &rd, nullptr) && rd > 0) out.append(buf, rd);
                else break;
            }
            break;
        }
        if (GetTickCount64() - startTick > 20000) {
            timedOut = true;
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 2000);
            break;
        }
    }
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(r);
    if (timedOut) {
        err = L"config test timeout";
        return false;
    }
    if (code != 0) {
        std::wstring tail = Utf8ToWide(out);
        if (tail.size() > 600) tail = tail.substr(tail.size() - 600);
        err = L"config test failed (exit " + std::to_wstring(code) + L"): " + tail;
        return false;
    }
    return true;
}

bool CoreManager::Start(bool skip_test, std::wstring& err, DWORD& out_pid) {
    std::lock_guard<std::mutex> lk(mu_);
    last_error_.clear();
    out_pid = 0;
    if (!staged_) {
        err = L"not staged";
        last_error_ = err;
        return false;
    }
    if (IsRunningLocked()) StopLocked();
    if (!skip_test) {
        if (!TestConfigLocked(err)) {
            last_error_ = err;
            Log(L"start rejected: " + err);
            return false;
        }
    }
    EnsureDirW(data_dir_ + L"\\logs");
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE hLog = CreateFileW((data_dir_ + L"\\logs\\core.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              &sa, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hLog == INVALID_HANDLE_VALUE) {
        err = L"open core.log failed: " + std::to_wstring(GetLastError());
        last_error_ = err;
        Log(err);
        return false;
    }
    HANDLE hNul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hLog;
    si.hStdError = hLog;
    si.hStdInput = hNul;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + core_path_ + L"\" -d \"" + data_dir_ + L"\" -f \"" + config_path_ + L"\"";
    std::vector<wchar_t> cmdbuf(cmd.begin(), cmd.end());
    cmdbuf.push_back(L'\0');
    BOOL ok = CreateProcessW(core_path_.c_str(), cmdbuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, data_dir_.c_str(), &si, &pi);
    DWORD createErr = GetLastError();
    CloseHandle(hLog);
    if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
    if (!ok) {
        err = L"CreateProcess failed: " + std::to_wstring(createErr);
        last_error_ = err;
        Log(err);
        return false;
    }
    CloseHandle(pi.hThread);
    hproc_ = pi.hProcess;
    pid_ = pi.dwProcessId;
    if (WaitForSingleObject(hproc_, 400) == WAIT_OBJECT_0) {
        DWORD code = 0;
        GetExitCodeProcess(hproc_, &code);
        CloseHandle(hproc_);
        hproc_ = nullptr;
        pid_ = 0;
        err = L"core exited immediately (exit " + std::to_wstring(code) + L")";
        last_error_ = err;
        Log(err);
        return false;
    }
    out_pid = pid_;
    Log(L"core started pid=" + std::to_wstring(pid_));
    return true;
}

bool CoreManager::Stop(std::wstring& err) {
    (void)err;
    std::lock_guard<std::mutex> lk(mu_);
    StopLocked();
    return true;
}

CoreStatus CoreManager::GetStatus() {
    std::lock_guard<std::mutex> lk(mu_);
    CoreStatus st;
    st.staged = staged_;
    st.running = IsRunningLocked();
    st.pid = st.running ? pid_ : 0;
    st.core_path = core_path_;
    st.data_dir = data_dir_;
    st.config_path = config_path_;
    st.last_error = last_error_;
    return st;
}

}  // namespace cvnsvc

#include "core_manager.h"
#include "svc_common.h"
#include <cstdio>
#include <cwctype>
#include <vector>

namespace cvssvc {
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
    if (Strict()) return StageStrictLocked(core_path, data_dir, config_path, err);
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

// 服务模式严格 stage：核心必须是管理员批准过的（SHA-256 与 HKLM 记录一致）；
// 配置复制到受保护目录；数据目录固定为受保护目录下 data\（GeoIP 硬链接 / 跨盘复制）。
bool CoreManager::StageStrictLocked(const std::wstring& core_path, const std::wstring& data_dir,
                                    const std::wstring& config_path, std::wstring& err) {
    auto fail = [&](const std::wstring& m) {
        err = m;
        last_error_ = m;
        return false;
    };
    if (!IsAbsolutePath(core_path) || !IsAbsolutePath(data_dir) || !IsAbsolutePath(config_path)) {
        return fail(L"stage requires absolute core_path, data_dir and config_path");
    }
    const std::wstring expect = strict_test_ ? strict_sha_ : ReadRegistryString(kRegistryCoreSha256);
    const std::wstring pdir = strict_test_ ? strict_dir_ : ProtectedCoreDir();
    if (expect.size() != 64) {
        return fail(L"service core is not approved; run: verge-svc.exe --install-core <verge-mihomo.exe>");
    }
    if (!FileNameLooksLikeMihomo(core_path)) return fail(L"core_path must be a *mihomo*.exe binary");
    // 打开核心：只允许读共享（禁止写 / 删除 / 改名），校验后一直持有到核心停止，防止调包
    HANDLE hCore = CreateFileW(core_path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (hCore == INVALID_HANDLE_VALUE) return fail(L"core_path not readable: " + core_path);
    BY_HANDLE_FILE_INFORMATION cfi{};
    if (!GetFileInformationByHandle(hCore, &cfi) || (cfi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        CloseHandle(hCore);
        return fail(L"core_path is a reparse point or unreadable: " + core_path);
    }
    std::wstring sha, herr;
    if (!Sha256OfHandle(hCore, sha, herr)) {
        CloseHandle(hCore);
        return fail(L"core hash failed: " + herr);
    }
    if (_wcsicmp(sha.c_str(), expect.c_str()) != 0) {
        CloseHandle(hCore);
        return fail(L"core hash mismatch: the core is not the version approved by an administrator; run: verge-svc.exe --install-core <path>");
    }

    // 配置：普通文件、非重解析点、<= 8 MB，读入后写到受保护目录
    if (!FileExistsW(config_path)) {
        CloseHandle(hCore);
        return fail(L"config_path not found: " + config_path);
    }
    HANDLE hCfg = CreateFileW(config_path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hCfg == INVALID_HANDLE_VALUE) {
        CloseHandle(hCore);
        return fail(L"config_path not readable: " + config_path);
    }
    BY_HANDLE_FILE_INFORMATION gfi{};
    LARGE_INTEGER gsize{};
    const bool gok = GetFileInformationByHandle(hCfg, &gfi) && GetFileSizeEx(hCfg, &gsize);
    if (!gok || (gfi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || gsize.QuadPart <= 0 || gsize.QuadPart > (8LL << 20)) {
        CloseHandle(hCfg);
        CloseHandle(hCore);
        return fail(L"config file invalid (reparse point, empty or larger than 8 MB)");
    }
    std::string cfg(static_cast<size_t>(gsize.QuadPart), '\0');
    size_t got = 0;
    while (got < cfg.size()) {
        DWORD rd = 0;
        const DWORD want = static_cast<DWORD>(cfg.size() - got > 0x100000 ? 0x100000 : cfg.size() - got);
        if (!ReadFile(hCfg, cfg.data() + got, want, &rd, nullptr) || rd == 0) break;
        got += rd;
    }
    CloseHandle(hCfg);
    if (got != cfg.size()) {
        CloseHandle(hCore);
        return fail(L"config read failed");
    }

    // 受保护目录（SYSTEM / 管理员可写，用户只读）；测试模式只建目录不设 ACL
    if (strict_test_) {
        if (!EnsureDirW(pdir)) {
            CloseHandle(hCore);
            return fail(L"create dir failed: " + pdir);
        }
    } else if (!EnsureProtectedCoreDir(pdir, herr)) {
        CloseHandle(hCore);
        return fail(L"protected dir: " + herr);
    }
    const std::wstring pdata = pdir + L"\\data";
    if (!EnsureDirW(pdata)) {
        CloseHandle(hCore);
        return fail(L"create data dir failed: " + pdata);
    }
    const std::wstring pcfg = pdir + L"\\runtime.yaml";
    const std::wstring tmp = pcfg + L".tmp";
    {
        HANDLE hTmp = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hTmp == INVALID_HANDLE_VALUE) {
            CloseHandle(hCore);
            return fail(L"write runtime.yaml failed: " + std::to_wstring(GetLastError()));
        }
        DWORD wr = 0;
        const BOOL wok = WriteFile(hTmp, cfg.data(), static_cast<DWORD>(cfg.size()), &wr, nullptr) && wr == cfg.size();
        CloseHandle(hTmp);
        if (!wok || !MoveFileExW(tmp.c_str(), pcfg.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(tmp.c_str());
            CloseHandle(hCore);
            return fail(L"commit runtime.yaml failed");
        }
    }

    // GeoIP 数据：同盘硬链接（零拷贝），跨盘或链接失败才复制
    static const wchar_t* kGeo[] = {L"Country.mmdb", L"geoip.metadb", L"geoip.dat", L"geosite.dat", L"ASN.mmdb"};
    for (const wchar_t* name : kGeo) {
        const std::wstring src = data_dir + L"\\" + name;
        if (!FileExistsW(src)) continue;
        const std::wstring dst = pdata + L"\\" + name;
        WIN32_FILE_ATTRIBUTE_DATA sa{}, da{};
        const bool haveS = GetFileAttributesExW(src.c_str(), GetFileExInfoStandard, &sa) != 0;
        const bool haveD = GetFileAttributesExW(dst.c_str(), GetFileExInfoStandard, &da) != 0;
        if (haveS && haveD && sa.nFileSizeLow == da.nFileSizeLow && sa.nFileSizeHigh == da.nFileSizeHigh) continue;
        if (haveD) {
            SetFileAttributesW(dst.c_str(), FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(dst.c_str());
        }
        if (!CreateHardLinkW(dst.c_str(), src.c_str(), nullptr)) {
            if (!CopyFileW(src.c_str(), dst.c_str(), FALSE)) {
                Log(L"geo data copy failed: " + std::wstring(name));
            }
        }
    }

    if (core_lock_) CloseHandle(core_lock_);
    core_lock_ = hCore;
    core_path_ = core_path;
    data_dir_ = pdata;
    config_path_ = pcfg;
    staged_ = true;
    Log(L"staged (approved sha256=" + sha + L") core=" + core_path_ + L" data=" + data_dir_ + L" config=" + config_path_);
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

void CoreManager::StopLocked(bool release_core_lock) {
    if (release_core_lock && core_lock_) {
        CloseHandle(core_lock_);
        core_lock_ = nullptr;
    }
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
    if (IsRunningLocked()) StopLocked(false);  // 重启核心：保持核心文件锁，防止校验后被调包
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

}  // namespace cvssvc

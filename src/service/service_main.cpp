#include "service_main.h"
#include "core_manager.h"
#include "ipc_server.h"
#include "svc_common.h"
#include <cstdio>
#include <thread>

namespace cvssvc {
namespace {

std::wstring DirOf(const std::wstring& p) {
    const size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? std::wstring() : p.substr(0, pos);
}

SERVICE_STATUS_HANDLE g_statusHandle = nullptr;
SERVICE_STATUS g_status{};
HANDLE g_stopEvent = nullptr;
IpcServer* g_server = nullptr;
std::thread g_ipcThread;

void ReportStatus(DWORD state, DWORD exitCode = 0, DWORD waitHint = 0) {
    g_status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_status.dwCurrentState = state;
    g_status.dwWin32ExitCode = exitCode;
    g_status.dwWaitHint = waitHint;
    g_status.dwControlsAccepted = (state == SERVICE_RUNNING) ? (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN) : 0;
    g_status.dwCheckPoint = (state == SERVICE_START_PENDING || state == SERVICE_STOP_PENDING) ? 1 : 0;
    if (g_statusHandle) SetServiceStatus(g_statusHandle, &g_status);
}

DWORD WINAPI HandlerEx(DWORD control, DWORD, LPVOID, LPVOID) {
    if (control == SERVICE_CONTROL_STOP || control == SERVICE_CONTROL_SHUTDOWN) {
        ReportStatus(SERVICE_STOP_PENDING, 0, 5000);
        if (g_stopEvent) SetEvent(g_stopEvent);
        return NO_ERROR;
    }
    if (control == SERVICE_CONTROL_INTERROGATE) return NO_ERROR;
    return ERROR_CALL_NOT_IMPLEMENTED;
}

void WINAPI ServiceMain(DWORD, LPWSTR*) {
    g_statusHandle = RegisterServiceCtrlHandlerExW(kServiceName, HandlerEx, nullptr);
    if (!g_statusHandle) return;
    ReportStatus(SERVICE_START_PENDING, 0, 5000);
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_stopEvent) {
        ReportStatus(SERVICE_STOPPED, ERROR_SERVICE_SPECIFIC_ERROR, 0);
        return;
    }
    CoreManager mgr;
    IpcServer server(mgr, false);
    g_server = &server;
    std::wstring err;
    if (!server.Init(err)) {
        AppendLogLine(kFallbackLogPath, "init failed: " + WideToUtf8(err));
        ReportStatus(SERVICE_STOPPED, ERROR_SERVICE_SPECIFIC_ERROR, 0);
        return;
    }
    AppendLogLine(kFallbackLogPath, "service started");
    g_ipcThread = std::thread([&server]() { server.Run(); });
    ReportStatus(SERVICE_RUNNING);
    WaitForSingleObject(g_stopEvent, INFINITE);
    AppendLogLine(kFallbackLogPath, "service stop requested");
    server.RequestStop();
    if (g_ipcThread.joinable()) {
        // 等 IPC 线程真正退出再析构 server / mgr（线程可能还阻塞在管道读上：反复取消它的同步 I/O）
        const HANDLE ipcThread = g_ipcThread.native_handle();
        for (int i = 0; i < 30; ++i) {
            if (WaitForSingleObject(ipcThread, 100) == WAIT_OBJECT_0) break;
            CancelSynchronousIo(ipcThread);
        }
        g_ipcThread.join();
    }
    mgr.Stop(err);
    g_server = nullptr;
    ReportStatus(SERVICE_STOPPED);
}

BOOL WINAPI ConsoleCtrlHandler(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT) {
        if (g_server) g_server->RequestStop();
        return TRUE;
    }
    return FALSE;
}

}  // namespace

int RunAsService() {
    SERVICE_TABLE_ENTRYW table[] = {{const_cast<LPWSTR>(kServiceName), ServiceMain}, {nullptr, nullptr}};
    if (!StartServiceCtrlDispatcherW(table)) {
        DWORD e = GetLastError();
        if (e == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT) {
            fwprintf(stderr, L"verge-svc.exe: not started by SCM. Use --console for interactive test.\n");
            return 1;
        }
        fwprintf(stderr, L"StartServiceCtrlDispatcher failed: %lu\n", e);
        return 1;
    }
    return 0;
}

int RunConsole(bool strict) {
    CoreManager mgr;
    mgr.SetConsoleMode(true);
    if (strict) {
        // 测试用：console 下按服务模式的严格校验跑（受保护目录 / 期望哈希由环境变量给出）
        wchar_t dir[1024] = {0};
        wchar_t sha[256] = {0};
        const DWORD n1 = GetEnvironmentVariableW(L"CVS_SVC_CORE_DIR", dir, 1024);
        const DWORD n2 = GetEnvironmentVariableW(L"CVS_SVC_CORE_SHA256", sha, 256);
        if (n1 == 0 || n1 >= 1024 || n2 == 0 || n2 >= 256) {
            fwprintf(stderr, L"--strict needs CVS_SVC_CORE_DIR and CVS_SVC_CORE_SHA256\n");
            return 2;
        }
        mgr.SetStrictTest(dir, sha);
    }
    IpcServer server(mgr, true);
    std::wstring err;
    if (!server.Init(err)) {
        fwprintf(stderr, L"init failed: %ls\n", err.c_str());
        return 1;
    }
    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);
    g_server = &server;
    wprintf(L"verge-svc %s console mode: listening on %s\n", kVersion, kPipeName);
    server.Run();
    mgr.Stop(err);
    g_server = nullptr;
    wprintf(L"verge-svc console mode stopped\n");
    return 0;
}

int InstallService() {
    std::wstring exePath = GetModulePath();
    if (exePath.empty()) {
        fwprintf(stderr, L"GetModuleFileName failed\n");
        return 1;
    }
    std::wstring binPath = L"\"" + exePath + L"\"";
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE | SC_MANAGER_CONNECT);
    if (!scm) {
        fwprintf(stderr, L"OpenSCManager failed (%lu). Run as administrator.\n", GetLastError());
        return 1;
    }
    SC_HANDLE svc = CreateServiceW(scm, kServiceName, kServiceDisplayName, SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS,
                                   SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, binPath.c_str(), nullptr, nullptr, nullptr,
                                   L"LocalSystem", nullptr);
    DWORD e = GetLastError();
    if (!svc && e == ERROR_SERVICE_EXISTS) {
        svc = OpenServiceW(scm, kServiceName, SERVICE_CHANGE_CONFIG | SERVICE_START | SERVICE_QUERY_STATUS);
        if (svc) {
            if (!ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, SERVICE_AUTO_START, SERVICE_NO_CHANGE, binPath.c_str(), nullptr,
                                      nullptr, nullptr, L"LocalSystem", nullptr, kServiceDisplayName)) {
                fwprintf(stderr, L"ChangeServiceConfig failed (%lu)\n", GetLastError());
            }
        }
    }
    if (!svc) {
        fwprintf(stderr, L"CreateService/OpenService failed (%lu)\n", GetLastError());
        CloseServiceHandle(scm);
        return 1;
    }
    std::wstring sid = GetCurrentUserSidString();
    std::wstring regErr;
    if (!sid.empty() && !WriteAllowedUserSidToRegistry(sid, regErr)) {
        fwprintf(stderr, L"WriteAllowedUserSid failed: %ls\n", regErr.c_str());
    }
    // 方案 A（不复制核心）：把同目录 verge-mihomo.exe 的 SHA-256 钉进 HKLM；服务只跑管理员批准过的核心
    {
        std::wstring perr;
        if (!EnsureProtectedCoreDir(ProtectedCoreDir(), perr)) {
            fwprintf(stderr, L"protected dir setup failed: %ls\n", perr.c_str());
        }
        const std::wstring corePath = DirOf(GetModulePath()) + L"\\verge-mihomo.exe";
        if (FileExistsW(corePath)) {
            std::wstring sha, herr;
            if (Sha256OfFile(corePath, sha, herr) && WriteRegistryString(kRegistryCoreSha256, sha, herr)) {
                wprintf(L"Core approved: %s\n", sha.c_str());
            } else {
                fwprintf(stderr, L"core approval failed: %ls\n", herr.c_str());
            }
        } else {
            fwprintf(stderr, L"verge-mihomo.exe not found next to verge-svc.exe; run: verge-svc.exe --install-core <path>\n");
        }
    }
    if (!StartServiceW(svc, 0, nullptr)) {
        DWORD se = GetLastError();
        if (se != ERROR_SERVICE_ALREADY_RUNNING) fwprintf(stderr, L"StartService failed (%lu)\n", se);
    }
    wprintf(L"Service installed: %s\n", kServiceName);
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return 0;
}

int UninstallService() {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) {
        fwprintf(stderr, L"OpenSCManager failed (%lu). Run as administrator.\n", GetLastError());
        return 1;
    }
    SC_HANDLE svc = OpenServiceW(scm, kServiceName, SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS);
    if (!svc) {
        DWORD e = GetLastError();
        CloseServiceHandle(scm);
        if (e == ERROR_SERVICE_DOES_NOT_EXIST) {
            wprintf(L"Service not installed: %s\n", kServiceName);
            DeleteRegistryValue(kRegistryCoreSha256);
            DeleteAllowedUserSidFromRegistry();
            RemoveDirTree(ProtectedCoreDir());
            return 0;
        }
        fwprintf(stderr, L"OpenService failed (%lu)\n", e);
        return 1;
    }
    SERVICE_STATUS ss{};
    ControlService(svc, SERVICE_CONTROL_STOP, &ss);
    for (int i = 0; i < 50; ++i) {
        SERVICE_STATUS_PROCESS ssp{};
        DWORD need = 0;
        if (!QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &need)) break;
        if (ssp.dwCurrentState == SERVICE_STOPPED) break;
        Sleep(100);
    }
    BOOL ok = DeleteService(svc);
    if (!ok) fwprintf(stderr, L"DeleteService failed (%lu)\n", GetLastError());
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    DeleteRegistryValue(kRegistryCoreSha256);
    DeleteAllowedUserSidFromRegistry();
    RemoveDirTree(ProtectedCoreDir());
    if (ok) wprintf(L"Service uninstalled: %s\n", kServiceName);
    return ok ? 0 : 1;
}

// 批准一个核心（提权运行）：把它的 SHA-256 写进 HKLM，服务之后只肯启动哈希一致的核心
int InstallCore(const std::wstring& core_path) {
    if (core_path.empty() || !FileExistsW(core_path)) {
        fwprintf(stderr, L"core not found: %ls\n", core_path.c_str());
        return 1;
    }
    std::wstring sha, err;
    if (!Sha256OfFile(core_path, sha, err)) {
        fwprintf(stderr, L"hash failed: %ls\n", err.c_str());
        return 1;
    }
    if (!EnsureProtectedCoreDir(ProtectedCoreDir(), err)) {
        fwprintf(stderr, L"protected dir setup failed: %ls\n", err.c_str());
        return 1;
    }
    if (!WriteRegistryString(kRegistryCoreSha256, sha, err)) {
        fwprintf(stderr, L"registry write failed (run as administrator?): %ls\n", err.c_str());
        return 1;
    }
    wprintf(L"Core approved: %s\n", sha.c_str());
    return 0;
}

}  // namespace cvssvc

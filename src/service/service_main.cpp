#include "service_main.h"
#include "core_manager.h"
#include "ipc_server.h"
#include "svc_common.h"
#include <cstdio>
#include <thread>

namespace cvssvc {
namespace {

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
    if (g_ipcThread.joinable()) g_ipcThread.detach();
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

int RunConsole() {
    CoreManager mgr;
    mgr.SetConsoleMode(true);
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
            DeleteAllowedUserSidFromRegistry();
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
    DeleteAllowedUserSidFromRegistry();
    if (ok) wprintf(L"Service uninstalled: %s\n", kServiceName);
    return ok ? 0 : 1;
}

}  // namespace cvssvc

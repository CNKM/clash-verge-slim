#include "service_main.h"
#include "svc_common.h"
#include <cstdio>
#include <cstring>

int wmain(int argc, wchar_t** argv) {
    if (argc >= 2) {
        if (wcscmp(argv[1], L"--version") == 0) {
            wprintf(L"Clash Verge Native Service %s\n", cvnsvc::kVersion);
            return 0;
        }
        if (wcscmp(argv[1], L"--console") == 0) return cvnsvc::RunConsole();
        if (wcscmp(argv[1], L"--install") == 0) return cvnsvc::InstallService();
        if (wcscmp(argv[1], L"--uninstall") == 0) return cvnsvc::UninstallService();
        wprintf(L"usage: verge-svc.exe [--console|--install|--uninstall|--version]\n");
        return 2;
    }
    return cvnsvc::RunAsService();
}

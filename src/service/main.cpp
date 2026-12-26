#include "service_main.h"
#include "svc_common.h"
#include <cstdio>
#include <cstring>

int wmain(int argc, wchar_t** argv) {
    if (argc >= 2) {
        if (wcscmp(argv[1], L"--version") == 0) {
            wprintf(L"Clash Verge Slim Service %s\n", cvssvc::kVersion);
            return 0;
        }
        if (wcscmp(argv[1], L"--console") == 0) return cvssvc::RunConsole();
        if (wcscmp(argv[1], L"--install") == 0) return cvssvc::InstallService();
        if (wcscmp(argv[1], L"--uninstall") == 0) return cvssvc::UninstallService();
        wprintf(L"usage: verge-svc.exe [--console|--install|--uninstall|--version]\n");
        return 2;
    }
    return cvssvc::RunAsService();
}

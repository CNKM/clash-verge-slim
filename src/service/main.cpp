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
        if (wcscmp(argv[1], L"--console") == 0) {
            const bool strict = (argc >= 3 && wcscmp(argv[2], L"--strict") == 0);
            return cvssvc::RunConsole(strict);
        }
        if (wcscmp(argv[1], L"--install") == 0) return cvssvc::InstallService();
        if (wcscmp(argv[1], L"--uninstall") == 0) return cvssvc::UninstallService();
        if (wcscmp(argv[1], L"--install-core") == 0) {
            if (argc < 3) {
                fwprintf(stderr, L"usage: verge-svc.exe --install-core <path-to-verge-mihomo.exe>\n");
                return 2;
            }
            return cvssvc::InstallCore(argv[2]);
        }
        wprintf(L"usage: verge-svc.exe [--console [--strict]|--install|--uninstall|--install-core <path>|--version]\n");
        return 2;
    }
    return cvssvc::RunAsService();
}

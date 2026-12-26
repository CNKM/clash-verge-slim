// Clash Verge Slim · WinMain
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <unknwn.h>
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <string>

#include "main_window.h"

namespace {
// 让系统弹出菜单（托盘右键菜单）走深色主题，与本程序深色界面一致（Win10 1903+ / Win11 原生深色菜单）
void EnableDarkPopupMenus() {
  HMODULE ux = LoadLibraryW(L"uxtheme.dll");
  if (!ux) return;
  using SetPreferredAppModeFn = int(WINAPI*)(int);
  using FlushMenuThemesFn = void(WINAPI*)();
  auto setMode = reinterpret_cast<SetPreferredAppModeFn>(GetProcAddress(ux, MAKEINTRESOURCEA(135)));
  auto flush = reinterpret_cast<FlushMenuThemesFn>(GetProcAddress(ux, MAKEINTRESOURCEA(136)));
  if (setMode) setMode(2);  // PreferredAppMode::ForceDark
  if (flush) flush();
  // 不卸载 uxtheme.dll：主题钩子随进程存活
}
}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  EnableDarkPopupMenus();

  cvs::ui::Options opt;
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv) {
    for (int i = 1; i < argc; ++i) {
      if (wcscmp(argv[i], L"--selftest") == 0) {
        opt.selftest = true;
      } else if (wcscmp(argv[i], L"--uitest") == 0) {
        opt.uitest = true;
      } else if (wcscmp(argv[i], L"--silent") == 0) {
        opt.silent = true;
      } else if (wcscmp(argv[i], L"--dpi") == 0 && i + 1 < argc) {
        opt.forceDpi = _wtoi(argv[++i]);
      } else if (wcscmp(argv[i], L"--out") == 0 && i + 1 < argc) {
        opt.outDir = argv[++i];
      }
    }
    LocalFree(argv);
  }

  const int rc = cvs::ui::MainWindow::Instance().Run(inst, opt);
  CoUninitialize();
  return rc;
}

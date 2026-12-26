// Clash Verge Slim · 右下角自定义提示卡实现（自绘卡片，不激活窗口）
#include "ui/main/toast_window.h"

#include <algorithm>
#include <cmath>

#include "core/i18n.h"
#include "render/render_host.h"
#include "ui/widgets/ui_widgets.h"

namespace cvs::ui {
namespace {

constexpr UINT_PTR kTimerExpire = 421;
constexpr ULONGLONG kAutoHideMs = 3500;
constexpr float kCardW = 320.0f;
constexpr float kCardH = 68.0f;
const wchar_t* kToastClass = L"ClashVergeSlimToast";

struct Toast {
  HWND hwnd = nullptr;
  HWND owner = nullptr;
  RenderHost host;
  bool hostReady = false;
  w2d::CanvasBitmap icon;
  ULONGLONG deadline = 0;
};

Toast* g_toast = nullptr;

void PaintToast(Toast* t, const CanvasDrawingSession& ds, float w, float h) {
  if (!t->icon.valid()) {
    HICON hi = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, 64, 64,
                                            LR_DEFAULTCOLOR));
    if (hi) {
      t->icon = w2d::CreateBitmapFromHicon(DeviceFromSession(ds), hi, 64);
      DestroyIcon(hi);
    }
  }
  ds.FillRoundedRectangle(0.5f, 0.5f, w - 1.0f, h - 1.0f, 10.0f, 10.0f, Rgb(0x151C2A));
  ds.DrawRoundedRectangle(0.5f, 0.5f, w - 1.0f, h - 1.0f, 10.0f, 10.0f, Rgb(0x2A3B5C), 1.0f);
  if (t->icon.valid()) {
    const float is = 40.0f;
    ds.DrawImage(t->icon, 14.0f, (h - is) * 0.5f, is, is);
  }
  Draw d(ds, DeviceFromSession(ds), 1.0f, w, h);
  d.Text(L"Clash Verge Slim", 64.0f, 12.0f, w - 96.0f, 22.0f, Rgb(0xE8EEF8), 13, 600, 0, 2);
  d.Text(i18n::T("toast.started"), 64.0f, 34.0f, w - 96.0f, 22.0f, Rgb(0x9FB0C8), 12, 400, 0, 2);
  // 右上角关闭 ×
  ds.DrawLine(w - 24.0f, 12.0f, w - 14.0f, 22.0f, Rgb(0x7F8CA3), 1.4f);
  ds.DrawLine(w - 14.0f, 12.0f, w - 24.0f, 22.0f, Rgb(0x7F8CA3), 1.4f);
}

void RenderToast(Toast* t) {
  if (!t || !t->hostReady) return;
  t->host.Render([t](const CanvasDrawingSession& ds, float w, float h) { PaintToast(t, ds, w, h); });
}

void PositionToast(Toast* t, bool show) {
  const float scale = t->host.dpi().renderScale > 0.0f ? t->host.dpi().renderScale : 1.0f;
  const int pw = static_cast<int>(std::lround(kCardW * scale));
  const int ph = static_cast<int>(std::lround(kCardH * scale));
  RECT work{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  const int x = work.right - pw - static_cast<int>(std::lround(18.0f * scale));
  const int y = work.bottom - ph - static_cast<int>(std::lround(12.0f * scale));
  UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER;
  if (show) flags |= SWP_SHOWWINDOW;
  SetWindowPos(t->hwnd, HWND_TOPMOST, x, y, pw, ph, flags);
  t->host.Resize(static_cast<UINT>(pw), static_cast<UINT>(ph));
}

void CloseToast(Toast* t, bool revealOwner) {
  if (!t || !t->hwnd) return;
  KillTimer(t->hwnd, kTimerExpire);
  ShowWindow(t->hwnd, SW_HIDE);
  if (revealOwner && t->owner) {
    ShowWindow(t->owner, SW_SHOWNORMAL);
    SetForegroundWindow(t->owner);
  }
}

LRESULT CALLBACK ToastProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  Toast* t = g_toast;
  switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      BeginPaint(hwnd, &ps);
      RenderToast(t);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_TIMER:
      if (wp == kTimerExpire && t && GetTickCount64() >= t->deadline) CloseToast(t, false);
      return 0;
    case WM_LBUTTONUP:
      CloseToast(t, true);
      return 0;
    default: break;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

void ShowStartupToast(HWND mainWindow) {
  if (!g_toast) {
    Toast* t = new Toast();
    t->owner = mainWindow;
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = ToastProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kToastClass;
    RegisterClassExW(&wc);
    t->hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kToastClass, L"", WS_POPUP, 0, 0,
                              10, 10, nullptr, nullptr, wc.hInstance, nullptr);
    if (!t->hwnd) {
      delete t;
      return;
    }
    g_toast = t;
    if (!t->host.Init(t->hwnd)) {
      DestroyWindow(t->hwnd);
      g_toast = nullptr;
      delete t;
      return;
    }
    t->hostReady = true;
  }
  g_toast->owner = mainWindow;
  g_toast->deadline = GetTickCount64() + kAutoHideMs;
  PositionToast(g_toast, true);
  ShowWindow(g_toast->hwnd, SW_SHOWNOACTIVATE);
  SetTimer(g_toast->hwnd, kTimerExpire, 150, nullptr);
  RenderToast(g_toast);
}

void HideStartupToast() {
  if (g_toast) CloseToast(g_toast, false);
}

}  // namespace cvs::ui

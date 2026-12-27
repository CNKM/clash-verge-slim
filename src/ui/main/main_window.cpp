// Clash Verge Slim · 主窗口实现（无边框自绘 + 4 项导航占位 + 托盘 + --selftest）
#include "main_window.h"

#include "core/app_controller.h"
#include "core/i18n.h"
#include "ui/main/toast_window.h"
#include "ui/pages/pages_common.h"

#include <shellapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <vector>

#ifndef GET_X_LPARAM
#define GET_X_LPARAM(lp) (static_cast<int>(static_cast<short>(LOWORD(lp))))
#endif
#ifndef GET_Y_LPARAM
#define GET_Y_LPARAM(lp) (static_cast<int>(static_cast<short>(HIWORD(lp))))
#endif

namespace cvs::ui {

namespace {

constexpr UINT WM_APP_TRAY = WM_APP + 1;
constexpr UINT_PTR kTimerSelftest = 101;
constexpr UINT_PTR kTimerPaint = 102;
constexpr UINT kTrayId = 1;
constexpr UINT kCmdTrayShow = 1001;
constexpr UINT kCmdTrayExit = 1002;
constexpr UINT kCmdTraySysProxy = 1010;
constexpr UINT kCmdTrayTun = 1011;
constexpr UINT kCmdTrayModeRule = 1020;
constexpr UINT kCmdTrayModeGlobal = 1021;
constexpr UINT kCmdTrayModeDirect = 1022;
constexpr UINT_PTR kTimerRefresh = 103;
constexpr int kHotNone = 0;
constexpr int kHotMin = 1;
constexpr int kHotClose = 3;
constexpr int kHotNavBase = 10;
constexpr int kHotAppUpdate = 20;

// 设计坐标（与 UI_SCALE 相乘后为逻辑像素）
constexpr float kDesignW = 960.0f;
constexpr float kDesignH = 640.0f;
constexpr float kMinDesignW = 800.0f;
constexpr float kMinDesignH = 540.0f;
constexpr float kSidebarW = 140.0f;
constexpr float kNavItemH = 42.0f;
constexpr float kStatusH = 28.0f;
constexpr float kTitleBtnArea = 46.0f * 2.0f;  // 最小化 + 关闭（无最大化按钮）

bool PointIn(const RectF& r, float x, float y) {
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

std::wstring HrText(const wchar_t* what, HRESULT hr) {
  wchar_t buf[160];
  swprintf_s(buf, L"%s hr=0x%08X", what, static_cast<unsigned>(hr));
  return buf;
}

}  // namespace

MainWindow& MainWindow::Instance() {
  static MainWindow w;
  return w;
}

void MainWindow::Log(const wchar_t* fmt, ...) {
  if (!logFile_) return;
  wchar_t buf[1024];
  va_list ap;
  va_start(ap, fmt);
  _vsnwprintf_s(buf, _countof(buf), _TRUNCATE, fmt, ap);
  va_end(ap);
  const int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
  if (n > 1) {
    std::string u(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, u.data(), n, nullptr, nullptr);
    fwrite(u.data(), 1, u.size(), logFile_);
    fputc('\n', logFile_);
    fflush(logFile_);
  }
}

int MainWindow::Run(HINSTANCE inst, const Options& opt) {
  inst_ = inst;
  opt_ = opt;
  selftest_ = opt.selftest;
  uitest_ = opt.uitest;
  const bool headless = selftest_ || uitest_;

  appDir_ = platform::app_dir();
  AppController::Instance().Start(appDir_, platform::exe_dir(), headless);

  if (!CreateWindowAndHost(inst)) {
    AppController::Instance().Shutdown();
    return 2;
  }

  const bool silentStart = opt_.silent || AppController::Instance().Snapshot().settings.silent_start;
  if (!silentStart || headless) {
    ShowWindow(hwnd_, SW_SHOWNORMAL);
    UpdateWindow(hwnd_);
  }
  RenderFrame();
  if (!headless) {
    // 右下角自绘提示卡（替代系统气泡通知）
    ShowStartupToast(hwnd_);
  }

  if (headless) {
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(hwnd_, kTimerPaint, 100, nullptr);
    SetTimer(hwnd_, kTimerSelftest, 300, nullptr);
  } else {
    SetTimer(hwnd_, kTimerRefresh, 500, nullptr);
  }

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  const ULONGLONG t_shutdown0 = GetTickCount64();
  AppController::Instance().Shutdown();
  const ULONGLONG t_shutdown1 = GetTickCount64();
  if (hostReady_) {
    host_.Shutdown();
    hostReady_ = false;
  }
  Log(L"shutdown timing: app=%llums host=%llums", t_shutdown1 - t_shutdown0, GetTickCount64() - t_shutdown1);
  if (logFile_) {
    fclose(logFile_);
    logFile_ = nullptr;
  }
  return 0;
}

bool MainWindow::CreateWindowAndHost(HINSTANCE inst) {
  appDir_ = platform::app_dir();
  platform::ensure_dir(appDir_);
  platform::ensure_dir(platform::join_path(appDir_, L"logs"));
  uiIni_ = platform::join_path(appDir_, L"ui.ini");

  if (selftest_ || uitest_) {
    outDir_ = opt_.outDir.empty() ? platform::join_path(appDir_, L"selftest-out") : opt_.outDir;
    platform::ensure_dir(outDir_);
    const std::wstring logPath = platform::join_path(outDir_, uitest_ ? L"uitest.log" : L"selftest.log");
    _wfopen_s(&logFile_, logPath.c_str(), L"wb");
    if (logFile_) {
      const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
      fwrite(bom, 1, 3, logFile_);
    }
  } else {
    const std::wstring logPath = platform::join_path(appDir_, L"logs\\app.log");
    _wfopen_s(&logFile_, logPath.c_str(), L"ab");
  }

  if (!selftest_ && !uitest_) {
    if (!single_.acquire()) {
      Log(L"single instance: another instance is already running");
      return false;
    }
  }

  UINT sysDpi = opt_.forceDpi > 0 ? static_cast<UINT>(opt_.forceDpi) : GetDpiForSystem();
  if (!sysDpi) sysDpi = 96;
  DpiInfo di = RenderHost::ComputeDpi(sysDpi);
  int winW = static_cast<int>(std::lround(kDesignW * uiScale_ * di.renderScale));
  int winH = static_cast<int>(std::lround(kDesignH * uiScale_ * di.renderScale));
  int x = 0, y = 0;
  const platform::WindowGeometry g = platform::load_geometry(uiIni_);
  if (g.valid && platform::geometry_visible(g)) {
    x = g.x;
    y = g.y;
    winW = g.w;
    winH = g.h;
    geometryApplied_ = true;
  } else {
    CenterWindow(winW, winH, &x, &y);
  }

  WNDCLASSEXW wc{ sizeof(wc) };
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = StaticWndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
  wc.lpszClassName = L"ClashVergeSlimMain";
  RegisterClassExW(&wc);

  hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, L"ClashVergeSlimMain", L"Clash Verge Slim",
                          WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, x, y, winW, winH, nullptr, nullptr, inst, this);
  if (!hwnd_) {
    Log(L"CreateWindowExW failed err=%lu", GetLastError());
    return false;
  }

  if (!host_.Init(hwnd_)) {
    Log(L"RenderHost::Init failed: %s", host_.lastError().c_str());
    return false;
  }
  if (opt_.forceDpi > 0) host_.SetDpi(static_cast<UINT>(opt_.forceDpi));
  hostReady_ = true;
  fontScale_ = host_.dpi().fontScale;

  PageCallbacks cb;
  cb.navigate = [this](PageId id) { SelectPage(id); };
  cb.invalidate = [this]() { Invalidate(); };
  for (int i = 0; i < static_cast<int>(PageId::Count); ++i) {
    pages_[i] = CreatePage(static_cast<PageId>(i), cb);
  }
  SelectPage(PageId::Proxies);

  AddTrayIcon();

  Log(L"init ok: sysDpi=%.2f renderScale=%.2f fontScale=%.2f logical=%.1fx%.1f pixel=%ux%u appDir=%s",
      host_.dpi().systemScale, host_.dpi().renderScale, host_.dpi().fontScale, host_.logicalW(), host_.logicalH(),
      host_.pixelW(), host_.pixelH(), appDir_.c_str());
  return true;
}

void MainWindow::CenterWindow(int w, int h, int* x, int* y) const {
  RECT work{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  const int ww = work.right - work.left, wh = work.bottom - work.top;
  *x = work.left + (ww - w) / 2;
  *y = work.top + (wh - h) / 2;
}

// ---------------------------------------------------------------------------
// Layout / paint
// ---------------------------------------------------------------------------
void MainWindow::ComputeLayout() {
  w_ = hostReady_ ? host_.logicalW() / uiScale_ : kDesignW;
  h_ = hostReady_ ? host_.logicalH() / uiScale_ : kDesignH;
  if (w_ < 10.0f || h_ < 10.0f) {
    w_ = kDesignW;
    h_ = kDesignH;
  }
  tbH_ = theme::TITLEBAR_H;
  const float bw = 46.0f, bh = 32.0f;
  const float bcy = 1.0f + (tbH_ - bh) * 0.5f;
  btnClose_ = RectF{ w_ - 1.0f - bw, bcy, bw, bh };
  btnMin_ = RectF{ w_ - 1.0f - bw * 2.0f, bcy, bw, bh };

  sidebar_ = RectF{ 1.0f, 1.0f + tbH_, kSidebarW, std::max(10.0f, h_ - 2.0f - tbH_ - kStatusH) };
  const float navX = sidebar_.x + 10.0f;
  const float navW = sidebar_.w - 20.0f;
  float navY = sidebar_.y + 16.0f;
  for (int i = 0; i < static_cast<int>(PageId::Count); ++i) {
    nav_[i] = RectF{ navX, navY, navW, kNavItemH };
    navY += kNavItemH + 6.0f;
  }
  appBadge_ = RectF{ sidebar_.x + 4.0f, sidebar_.y + sidebar_.h - 30.0f, sidebar_.w - 8.0f, 24.0f };  // 版本号行（有新版本时可点）
  const float statusY = h_ - 1.0f - kStatusH;
  statusBar_ = RectF{ 1.0f, statusY, w_ - 2.0f, kStatusH };
  const float contentX = sidebar_.x + sidebar_.w;
  content_ = RectF{ contentX, 1.0f + tbH_, std::max(10.0f, w_ - 1.0f - contentX),
                    std::max(10.0f, statusY - (1.0f + tbH_)) };
}

void MainWindow::RenderFrame() {
  if (!hostReady_) return;
  auto draw = [this](CanvasDrawingSession const& ds, float w, float h) {
    ds.Transform(winrt::Windows::Foundation::Numerics::float3x2(uiScale_, 0.0f, 0.0f, uiScale_, 0.0f, 0.0f));
    PaintScene(ds, w / uiScale_, h / uiScale_);
  };
  bool ok = host_.Render(draw);
  if (!ok) {
    Log(L"render failed: %s", host_.lastError().c_str());
    if (host_.Recreate()) {
      titleIcon_ = w2d::CanvasBitmap();  // 设备重建后旧位图失效，重画时重新生成
      ok = host_.Render(draw);
      Log(L"recreate after device lost: %s", ok ? L"ok" : L"failed");
    }
  }
  if (ok) ++frames_;
}

void MainWindow::PaintScene(CanvasDrawingSession const& ds, float w, float h) {
  Draw d(ds, DeviceFromSession(ds), fontScale_, w, h);
  ComputeLayout();
  const float radius = theme::WINDOW_RADIUS;

  d.FillRound(0.0f, 0.0f, w_, h_, radius, W(theme::BG));
  d.StrokeRound(0.0f, 0.0f, w_, h_, radius, W(theme::BORDER), 1.0f);

  DrawSidebar(d);
  DrawTitleBar(d);
  DrawContent(d);
  DrawStatusBar(d);

  // 悬停被省略号截断的文字 → 弹出完整文本提示
  {
    auto hitRegion = [&](const HoverTipRegion& r) {
      if (mouseX_ < r.x || mouseX_ >= r.x + r.w || mouseY_ < r.y || mouseY_ >= r.y + r.h) return false;
      DrawTooltip(d, r.text, mouseX_, mouseY_, 460.0f);
      return true;
    };
    bool tipShown = false;
    for (auto it = statusTips_.rbegin(); it != statusTips_.rend() && !tipShown; ++it) tipShown = hitRegion(*it);
    if (!tipShown) {
      const int pi = static_cast<int>(page_);
      if (pi >= 0 && pi < static_cast<int>(PageId::Count) && pages_[pi]) {
        const auto& tips = pages_[pi]->HoverTips();
        for (auto it = tips.rbegin(); it != tips.rend() && !tipShown; ++it) tipShown = hitRegion(*it);
      }
    }
  }

  // separators
  d.DrawLine(sidebar_.x + sidebar_.w, sidebar_.y, sidebar_.x + sidebar_.w, sidebar_.y + sidebar_.h, W(theme::BORDER),
             1.0f);
  d.DrawLine(1.0f, 1.0f + tbH_, w_ - 1.0f, 1.0f + tbH_, W(theme::BORDER), 1.0f);
}

void MainWindow::DrawTitleBar(Draw& d) {
  const float tbY = 1.0f;
  const int titlePx = d.Px(13);
  // 标题栏图标（资源 101）
  float textX = 20.0f;
  if (d.HasDevice()) {
    if (!titleIcon_.valid()) {
      HICON hi = static_cast<HICON>(LoadImageW(inst_, MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
      if (hi) {
        titleIcon_ = w2d::CreateBitmapFromHicon(d.dev, hi, 32);
        DestroyIcon(hi);
      }
    }
    if (titleIcon_.valid()) {
      const float is = 18.0f;
      d.ds.DrawImage(titleIcon_, 12.0f, (tbH_ - is) * 0.5f + tbY, is, is);
      textX = 12.0f + is + 8.0f;
    }
  }
  d.Text(L"Clash Verge Slim", textX, tbY, 220.0f, tbH_, W(theme::TEXT), titlePx, 600, 0, 2);

  DrawWinButtonGlyph(d, btnMin_, 0, hot_ == kHotMin);
  DrawWinButtonGlyph(d, btnClose_, 2, hot_ == kHotClose);
}

void MainWindow::DrawSidebar(Draw& d) {
  const float r = theme::WINDOW_RADIUS - 1.0f;
  d.FillRoundCorners(sidebar_.x, sidebar_.y, sidebar_.w, sidebar_.h, 0.0f, 0.0f, 0.0f, r, W(theme::SIDEBAR_BG));
  for (int i = 0; i < static_cast<int>(PageId::Count); ++i) {
    const bool active = static_cast<int>(page_) == i;
    const bool hover = hot_ == kHotNavBase + i;
    const RectF& nr = nav_[i];
    if (active) {
      d.FillRound(nr.x, nr.y, nr.w, nr.h, 8.0f, Rgb(0x1A2740));
      d.FillRound(nr.x, nr.y + 10.0f, 3.0f, nr.h - 20.0f, 1.5f, W(theme::ACCENT));
    } else if (hover) {
      d.FillRound(nr.x, nr.y, nr.w, nr.h, 8.0f, Rgb(0x121A28));
    }
    d.Text(PageTitle(static_cast<PageId>(i)), nr.x + 18.0f, nr.y, nr.w - 18.0f, nr.h,
           active ? W(theme::ACCENT) : (hover ? W(theme::TEXT) : W(theme::MUTED)), d.Px(12), active ? 600 : 400, 0,
           2);
  }
  const AppSnapshot snap = AppController::Instance().Snapshot();
  appUpdateState_ = snap.app_update_state;
  // 侧栏底部：版本号（水平居中）
  // 有新版本 / 下载中 / 已下载待重启 / 更新失败：版本号前加小红点，整行可点（升级 / 重启 / 重试）
  const float sbBottom = sidebar_.y + sidebar_.h;
  const int pxV = d.Px(10);
  // 速率 · 本次运行累计（两行；箭头颜色同状态栏：↑ 橙 #F2994A / ↓ 绿 #2FD48A）。
  // 列对齐：箭头列、数字列（右对齐）、单位列（左对齐）都定宽 → 上下两行的单位在同一列。
  {
    const bool running = snap.core_state == CoreState::Running;
    const WinColor upCol = running ? Rgb(0xF2994A) : W(theme::DIM);
    const WinColor downCol = running ? W(theme::GREEN) : W(theme::DIM);
    const WinColor numCol = running ? W(theme::TEXT) : W(theme::DIM);
    const WinColor unitCol = running ? W(theme::MUTED) : W(theme::DIM);
    const WinColor totCol = W(theme::MUTED);
    const WinColor sepCol = W(theme::DIM);
    const float arrowW = std::max(MeasureText(L"↑", pxV, 600), MeasureText(L"↓", pxV, 600));
    const float numW = std::max(MeasureText(L"99.9", pxV, 600), MeasureText(L"999", pxV, 600));
    float rateUnitW = 0.0f;
    for (const wchar_t* u : { L"B/s", L"KB/s", L"MB/s", L"GB/s", L"TB/s" })
      rateUnitW = std::max(rateUnitW, MeasureText(u, pxV, 600));
    float totUnitW = 0.0f;
    for (const wchar_t* u : { L"B", L"KB", L"MB", L"GB", L"TB" })
      totUnitW = std::max(totUnitW, MeasureText(u, pxV, 600));
    const float sepW = MeasureText(L"·", pxV, 600);
    const float gArrow = 3.0f, gNumUnit = 2.0f, gSep = 5.0f, rowH = 16.0f;
    const float rateW = numW + gNumUnit + rateUnitW;
    const float lineW = arrowW + gArrow + rateW + gSep + sepW + gSep + numW + gNumUnit + totUnitW;
    const float x0 = sidebar_.x + (sidebar_.w - lineW) * 0.5f;
    auto drawLine = [&](float y, const wchar_t* arrow, WinColor arrowCol, const ScaledValue& rate,
                        const ScaledValue& tot) {
      float x = x0;
      d.Text(arrow, x, y, arrowW + 2.0f, rowH, arrowCol, pxV, 600, 0, 2);
      x += arrowW + gArrow;
      if (running) {
        d.Text(rate.num, x, y, numW, rowH, numCol, pxV, 600, 1, 2);
        d.Text(rate.unit, x + numW + gNumUnit, y, rateUnitW + 2.0f, rowH, unitCol, pxV, 600, 0, 2);
      } else {
        d.Text(L"—", x, y, rateW, rowH, W(theme::DIM), pxV, 600, 2, 2);  // 未运行：破折号居中，避免离箭头太远
      }
      x += rateW + gSep;
      d.Text(L"·", x, y, sepW + 2.0f, rowH, sepCol, pxV, 600, 0, 2);
      x += sepW + gSep;
      d.Text(tot.num, x, y, numW, rowH, totCol, pxV, 600, 1, 2);
      d.Text(tot.unit, x + numW + gNumUnit, y, totUnitW + 2.0f, rowH, totCol, pxV, 600, 0, 2);
    };
    drawLine(sbBottom - 64.0f, L"↑", upCol, FmtRateParts(snap.traffic_up), FmtTotalParts(snap.traffic_total_up));
    drawLine(sbBottom - 48.0f, L"↓", downCol, FmtRateParts(snap.traffic_down), FmtTotalParts(snap.traffic_total_down));
  }
  {
    const int st = snap.app_update_state;
    const bool dot = (st == 3 || st == 4 || st == 5 || st == 7);
    std::wstring vtext = L"v" + snap.app_version;
    if (st == 4) {
      const int pct = static_cast<int>(snap.app_update_progress * 100.0f + 0.5f);
      vtext += L" " + std::to_wstring(pct) + L"%";
    }
    const int vWeight = dot ? 600 : 400;
    const float tw = MeasureText(vtext, pxV, vWeight);
    const float dotD = 6.0f, dotGap = 5.0f;
    const float groupW = (dot ? dotD + dotGap : 0.0f) + tw;
    float gx = sidebar_.x + (sidebar_.w - groupW) * 0.5f;
    const float vrowY = sbBottom - 28.0f, vrowH = 18.0f;
    if (dot) {
      d.FillCircle(gx + dotD * 0.5f, vrowY + vrowH * 0.5f, dotD * 0.5f, W(theme::RED));
      gx += dotD + dotGap;
    }
    WinColor vcol = dot ? W(theme::TEXT) : W(theme::DIM);
    if (dot && hot_ == kHotAppUpdate) vcol = W(theme::ACCENT);
    d.Text(vtext, gx, vrowY, tw + 2.0f, vrowH, vcol, pxV, vWeight, 0, 2);
  }
}

void MainWindow::DrawContent(Draw& d) {
  const float padX = 22.0f, padY = 18.0f;
  PageDrawEnv env;
  env.ds = &d.ds;
  env.fontScale = fontScale_;
  env.x = content_.x + padX;
  env.y = content_.y + padY;
  env.w = std::max(10.0f, content_.w - padX * 2.0f);
  env.h = std::max(10.0f, content_.h - padY * 2.0f);
  const int idx = static_cast<int>(page_);
  if (idx >= 0 && idx < static_cast<int>(PageId::Count) && pages_[idx]) {
    // 整页裁剪到内容区：任何页面绘制都不得越界到标题栏/状态栏/侧栏。
    winrt::Microsoft::Graphics::Canvas::CanvasLayer clip;
    if (env.ds) {
      clip = env.ds->CreateLayer(1.0f, winrt::Windows::Foundation::Rect{ content_.x, content_.y, content_.w, content_.h });
    }
    pages_[idx]->Draw(env);
    clip.Close();
  }
  if (appUpdConfirm_) {
    const AppSnapshot s = AppController::Instance().Snapshot();
    std::vector<Hit> mh;
    DrawModal(d, env, i18n::T("update.confirm_title"), i18n::TF("update.confirm_body", { s.app_latest_version }),
              i18n::T("common.cancel"), i18n::T("update.confirm_ok"), false, mh, 1, 2);
    if (mh.size() >= 2) {
      appUpdCancel_ = mh[0].r;
      appUpdOk_ = mh[1].r;
    }
  }
}

void MainWindow::DrawStatusBar(Draw& d) {
  statusHits_.clear();
  statusTips_.clear();
  const AppSnapshot s = AppController::Instance().Snapshot();
  const float r = theme::WINDOW_RADIUS - 1.0f;
  d.FillRoundCorners(statusBar_.x, statusBar_.y, statusBar_.w, statusBar_.h, 0.0f, 0.0f, r, r,
                     W(theme::SIDEBAR_BG));

  const int px = d.Px(10);
  const float cy = statusBar_.y + statusBar_.h * 0.5f;
  const float top = statusBar_.y + (statusBar_.h - 20.0f) * 0.5f;
  float x = statusBar_.x + 12.0f;

  // ---- 核心状态 + 启停 ----
  const bool running = s.core_state == CoreState::Running;
  const bool starting = s.core_state == CoreState::Starting;
  WinColor dot = W(theme::DIM);
  std::wstring st = i18n::T("status.core_stopped");
  if (running) { dot = W(theme::GREEN); st = i18n::T("status.core_running"); }
  else if (starting) { dot = W(theme::AMBER); st = i18n::T("status.core_starting"); }
  else if (s.core_state == CoreState::Failed) { dot = W(theme::RED); st = i18n::T("status.core_failed"); }
  d.FillCircle(x + 3.5f, cy, 3.5f, dot);
  x += 12.0f;
  d.Text(st, x, statusBar_.y, 120.0f, statusBar_.h, W(theme::TEXT), px, 600, 0, 2);
  x += MeasureText(st, px, 600) + 8.0f;

  // ---- 内核缺失 / 有更新 / 待安装 徽标（点击跳到设置页）----
  {
    std::wstring badge;
    WinColor fg = W(theme::AMBER);
    if (s.core_update_state == 7) {
      badge = i18n::T("badge.core_missing");
      fg = W(theme::RED);
    } else if (s.core_update_state == 3) {
      badge = i18n::T("badge.core_update");
    } else if (s.core_update_state == 5) {
      badge = i18n::T("badge.core_pending");
    }
    if (!badge.empty()) {
      const float bw = MeasureText(badge, px, 600) + 14.0f;
      const RectF br{ x, top, bw, 20.0f };
      if (statusHot_ == 7) d.FillRound(br.x, br.y, br.w, br.h, 6.0f, WhiteHoverBg());
      d.StrokeRound(br.x, br.y, br.w, br.h, 6.0f, fg, 1.0f);
      d.Text(badge, br.x, br.y, br.w, br.h, fg, px, 600, 2, 2);
      statusHits_.push_back({ br, 7 });
      x = br.right() + 8.0f;
    }
  }

  // 运行中不显示“停止”按钮；仅未运行/启动中/失败时显示 启动/启动中…/重试
  if (!running) {
    const std::wstring coreLabel = starting ? i18n::T("btn.starting") : (s.core_state == CoreState::Failed ? i18n::T("btn.retry") : i18n::T("btn.start"));
    const float coreW = std::max(44.0f, MeasureText(coreLabel, px, 400) + 18.0f);
    const RectF coreBtn{ x, top, coreW, 20.0f };
    if (statusHot_ == 1 && !starting) d.FillRound(coreBtn.x, coreBtn.y, coreBtn.w, coreBtn.h, 6.0f, WhiteHoverBg());
    d.StrokeRound(coreBtn.x, coreBtn.y, coreBtn.w, coreBtn.h, 6.0f, W(theme::BORDER), 1.0f);
    d.Text(coreLabel, coreBtn.x, coreBtn.y, coreBtn.w, coreBtn.h, starting ? W(theme::DIM) : W(theme::TEXT), px, 400, 2,
           2);
    if (!starting) statusHits_.push_back({ coreBtn, 1 });
    x = coreBtn.right() + 10.0f;
  }

  // ---- 模式切换（三色与托盘图标右下色圈一致：规则=绿、全局=蓝、直连=紫）----
  {
    const RectF seg{ x, top, 132.0f, 20.0f };
    const int sel = s.mode == L"global" ? 1 : (s.mode == L"direct" ? 2 : 0);
    const std::wstring labels[3] = { i18n::T("mode.rule"), i18n::T("mode.global"), i18n::T("mode.direct") };
    const uint32_t modeCol[3] = { 0x2FD48A, 0x4C8DFF, 0x9B8CFF };
    d.FillRound(seg.x, seg.y, seg.w, seg.h, 6.0f, InputBg());
    const float iw = seg.w / 3.0f;
    for (int i = 0; i < 3; ++i) {
      const float ix = seg.x + iw * static_cast<float>(i);
      const bool on = i == sel;
      if (on) {
        d.FillRound(ix + 1.5f, seg.y + 1.5f, iw - 3.0f, seg.h - 3.0f, 4.5f, Rgb(modeCol[i], running ? 0.22f : 0.10f));
      } else if (running && statusHot_ == 2 + i) {
        d.FillRound(ix + 1.5f, seg.y + 1.5f, iw - 3.0f, seg.h - 3.0f, 4.5f, WhiteHoverBg());
      }
      d.Text(labels[i], ix, seg.y, iw, seg.h,
             on ? Rgb(modeCol[i], running ? 1.0f : 0.45f) : Rgb(modeCol[i], running ? 0.70f : 0.35f), px,
             on ? 600 : 400, 2, 2);
      if (running) statusHits_.push_back({ RectF{ ix, seg.y, iw, seg.h }, 2 + i });
    }
    x = seg.right() + 12.0f;
  }

  // ---- 右侧：系统代理/TUN（绿灯=开，红灯=关）；速率已移到侧栏底部（版本号上方），这里不再重复 ----
  const std::wstring spLabel = i18n::T("status.sysproxy");
  const std::wstring tunLabel = L"TUN";
  const float wSp = 12.0f + MeasureText(spLabel, px, 400);
  const float wTun = 12.0f + MeasureText(tunLabel, px, 400);
  float rx = statusBar_.x + statusBar_.w - 12.0f;
  rx -= wTun;
  d.FillCircle(rx + 4.0f, cy, 4.0f, s.tun ? W(theme::GREEN) : W(theme::RED));
  d.Text(tunLabel, rx + 12.0f, statusBar_.y, wTun, statusBar_.h, W(theme::MUTED), px, 400, 0, 2);
  rx -= 14.0f;
  rx -= wSp;
  d.FillCircle(rx + 4.0f, cy, 4.0f, s.system_proxy ? W(theme::GREEN) : W(theme::RED));
  d.Text(spLabel, rx + 12.0f, statusBar_.y, wSp, statusBar_.h, W(theme::MUTED), px, 400, 0, 2);
  const float rightStart = rx - 12.0f;

  // ---- 中部：当前订阅 / 当前节点（点击跳转）----
  const float avail = rightStart - x;
  if (avail >= 120.0f) {
    const float half = (avail - 12.0f) * 0.5f;
    auto drawPair = [&](float px0, float maxW, const std::wstring& label, const std::wstring& value, int hitId) {
      if (statusHot_ == hitId) d.FillRound(px0 - 4.0f, top, maxW + 8.0f, 20.0f, 5.0f, WhiteHoverBg());
      const float lw = MeasureText(label, px, 400);
      d.Text(label, px0, statusBar_.y, lw + 4.0f, statusBar_.h, W(theme::MUTED), px, 400, 0, 2);
      const float vw = std::max(0.0f, maxW - lw);
      const std::wstring full = value.empty() ? L"—" : value;
      if (vw > 10.0f) {
        const std::wstring shown = ElideRight(full, vw, px, 600);
        if (shown != full) statusTips_.push_back({ px0 + lw, statusBar_.y, vw, statusBar_.h, full });
        d.Text(shown, px0 + lw, statusBar_.y, vw, statusBar_.h, W(theme::TEXT), px, 600, 0, 2);
      }
      statusHits_.push_back({ RectF{ px0 - 4.0f, top, maxW + 8.0f, 20.0f }, hitId });
    };
    drawPair(x, half, i18n::T("status.current_profile"), s.current_profile_name, 5);
    drawPair(x + half + 12.0f, half, i18n::T("status.current_node"), s.current_node, 6);
  }
}

void MainWindow::HandleStatusClick(int id) {
  AppController& app = AppController::Instance();
  const AppSnapshot s = app.Snapshot();
  if (id == 1) {
    if (s.core_state == CoreState::Running) app.StopCore();
    else if (s.core_state != CoreState::Starting) app.StartCore();
  } else if (id >= 2 && id <= 4) {
    if (s.core_state == CoreState::Running) app.SetMode(id == 2 ? L"rule" : (id == 3 ? L"global" : L"direct"));
  } else if (id == 5) {
    SelectPage(PageId::Profiles);
  } else if (id == 6) {
    SelectPage(PageId::Proxies);
  } else if (id == 7) {
    SelectPage(PageId::Settings);
  }
  Invalidate();
}

// ---------------------------------------------------------------------------
// Pages / tray / geometry
// ---------------------------------------------------------------------------
void MainWindow::SelectPage(PageId id) {
  const int i = static_cast<int>(id);
  if (i < 0 || i >= static_cast<int>(PageId::Count)) return;
  page_ = id;
  Invalidate();
}

void MainWindow::Invalidate() {
  if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// 显示主窗口并置前。托盘图标 / 提示卡的回调里本进程不是前台进程，直接 SetForegroundWindow 会被前台锁拦下
// （窗口只显示、不置前）：先把输入队列挂到当前前台线程，再 BringWindowToTop / SetForegroundWindow；
// 仍不在前台时用 TOPMOST 翻转兜底。最小化（标题栏最小化）时用 SW_RESTORE 还原。
void MainWindow::ShowToFront() {
  if (!hwnd_) return;
  if (IsIconic(hwnd_)) {
    ShowWindow(hwnd_, SW_RESTORE);
  } else {
    ShowWindow(hwnd_, SW_SHOWNORMAL);
  }
  const HWND fg = GetForegroundWindow();
  const DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
  const DWORD curThread = GetCurrentThreadId();
  const bool attached = fgThread && fgThread != curThread && AttachThreadInput(curThread, fgThread, TRUE) != 0;
  BringWindowToTop(hwnd_);
  SetForegroundWindow(hwnd_);
  SetActiveWindow(hwnd_);
  SetFocus(hwnd_);
  if (attached) AttachThreadInput(curThread, fgThread, FALSE);
  if (GetForegroundWindow() != hwnd_) {
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetWindowPos(hwnd_, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    SetForegroundWindow(hwnd_);
  }
  InvalidateRect(hwnd_, nullptr, FALSE);
}

namespace {
// 托盘图标资源：圆盘颜色 = TUN（蓝=关、紫=开）；右下色圈 = 系统代理（灰=关，绿/蓝/紫=开且规则/全局/直连）
// 0=都没开(蓝+灰)，1..3=系统代理开/TUN关(蓝+绿/蓝/紫)，4..6=TUN开+系统代理开(紫+绿/蓝/紫)，7=TUN开+系统代理关(紫+灰)
constexpr UINT kTrayIconRes[8] = {108, 102, 103, 104, 105, 106, 107, 109};

int TrayStateIndex(const AppSnapshot& s) {
  if (!s.system_proxy && !s.tun) return 0;
  if (!s.system_proxy) return 7;  // TUN 开、系统代理关 → 紫底灰圈
  int mode = 0;
  if (s.mode == L"global") mode = 1;
  else if (s.mode == L"direct") mode = 2;
  return (s.tun ? 4 : 1) + mode;
}

int TrayIconSizePx() {
  const int cx = GetSystemMetrics(SM_CXSMICON);  // 按 DPI 取小图标尺寸（100%→16、150%→24、175%→28）
  return cx > 0 ? cx : 16;
}
}  // namespace

HICON MainWindow::LoadTrayIcon(int idx) {
  const int cx = TrayIconSizePx();
  if (idx < 0 || idx > 7) idx = 0;
  HICON hi = static_cast<HICON>(
      LoadImageW(inst_, MAKEINTRESOURCEW(kTrayIconRes[idx]), IMAGE_ICON, cx, cx, LR_DEFAULTCOLOR));
  if (!hi) hi = static_cast<HICON>(LoadImageW(inst_, MAKEINTRESOURCEW(kTrayIconRes[0]), IMAGE_ICON, cx, cx, LR_DEFAULTCOLOR));
  if (!hi) hi = static_cast<HICON>(LoadImageW(inst_, MAKEINTRESOURCEW(101), IMAGE_ICON, cx, cx, LR_DEFAULTCOLOR));
  return hi;
}

void MainWindow::AddTrayIcon() {
  if (trayAdded_ || !hwnd_) return;
  NOTIFYICONDATAW nid{ sizeof(nid) };
  nid.hWnd = hwnd_;
  nid.uID = kTrayId;
  nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  nid.uCallbackMessage = WM_APP_TRAY;
  trayIconState_ = TrayStateIndex(AppController::Instance().Snapshot());
  nid.hIcon = LoadTrayIcon(trayIconState_);
  wcscpy_s(nid.szTip, L"Clash Verge Slim");
  if (Shell_NotifyIconW(NIM_ADD, &nid)) {
    trayAdded_ = true;
    trayHicon_ = nid.hIcon;
  } else {
    if (nid.hIcon) DestroyIcon(nid.hIcon);
    Log(L"tray add failed err=%lu", GetLastError());
  }
}

void MainWindow::UpdateTrayIcon() {
  if (!trayAdded_ || !hwnd_) return;
  const int idx = TrayStateIndex(AppController::Instance().Snapshot());
  if (idx == trayIconState_ && trayHicon_) return;
  HICON hi = LoadTrayIcon(idx);
  if (!hi) return;
  NOTIFYICONDATAW nid{ sizeof(nid) };
  nid.hWnd = hwnd_;
  nid.uID = kTrayId;
  nid.uFlags = NIF_ICON;
  nid.hIcon = hi;
  if (Shell_NotifyIconW(NIM_MODIFY, &nid)) {
    if (trayHicon_) DestroyIcon(trayHicon_);
    trayHicon_ = hi;
    trayIconState_ = idx;
  } else {
    DestroyIcon(hi);
  }
}

void MainWindow::ShowTrayBalloon(const std::wstring& title, const std::wstring& text) {
  if (!trayAdded_ || !hwnd_) return;
  NOTIFYICONDATAW nid{ sizeof(nid) };
  nid.hWnd = hwnd_;
  nid.uID = kTrayId;
  nid.uFlags = NIF_INFO;
  wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
  wcsncpy_s(nid.szInfo, text.c_str(), _TRUNCATE);
  nid.dwInfoFlags = NIIF_INFO;
  if (!Shell_NotifyIconW(NIM_MODIFY, &nid)) {
    Log(L"tray balloon failed err=%lu", GetLastError());
  }
}

void MainWindow::RemoveTrayIcon() {
  if (!trayAdded_ || !hwnd_) return;
  NOTIFYICONDATAW nid{ sizeof(nid) };
  nid.hWnd = hwnd_;
  nid.uID = kTrayId;
  Shell_NotifyIconW(NIM_DELETE, &nid);
  trayAdded_ = false;
  if (trayHicon_) {
    DestroyIcon(trayHicon_);
    trayHicon_ = nullptr;
  }
  trayIconState_ = -1;
}

void MainWindow::ShowTrayMenu() {
  const AppSnapshot s = AppController::Instance().Snapshot();
  HMENU m = CreatePopupMenu();
  if (!m) return;
  AppendMenuW(m, MF_STRING, kCmdTrayShow, i18n::T("tray.show").c_str());
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING | (s.system_proxy ? MF_CHECKED : 0), kCmdTraySysProxy, i18n::T("tray.sysproxy").c_str());
  AppendMenuW(m, MF_STRING | (s.tun ? MF_CHECKED : 0), kCmdTrayTun, i18n::T("tray.tun").c_str());
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING | (s.mode == L"rule" ? MF_CHECKED : 0), kCmdTrayModeRule, i18n::T("tray.mode_rule").c_str());
  AppendMenuW(m, MF_STRING | (s.mode == L"global" ? MF_CHECKED : 0), kCmdTrayModeGlobal, i18n::T("tray.mode_global").c_str());
  AppendMenuW(m, MF_STRING | (s.mode == L"direct" ? MF_CHECKED : 0), kCmdTrayModeDirect, i18n::T("tray.mode_direct").c_str());
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING, kCmdTrayExit, i18n::T("tray.exit").c_str());
  POINT pt{};
  GetCursorPos(&pt);
  SetForegroundWindow(hwnd_);
  TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd_, nullptr);
  PostMessageW(hwnd_, WM_NULL, 0, 0);
  DestroyMenu(m);
}

void MainWindow::SaveGeometry() {
  if (!hwnd_ || uiIni_.empty()) return;
  platform::WindowGeometry g;
  RECT rc{};
  if (IsIconic(hwnd_)) return;
  GetWindowRect(hwnd_, &rc);
  g.x = rc.left;
  g.y = rc.top;
  g.w = rc.right - rc.left;
  g.h = rc.bottom - rc.top;
  g.maximized = false;  // 不支持最大化：始终按普通窗口保存
  g.valid = (g.w > 0 && g.h > 0);
  if (g.valid) platform::save_geometry(uiIni_, g);
}

void MainWindow::OnClose() {
  if (closing_) return;
  closing_ = true;
  SaveGeometry();
  if (hostReady_) {
    host_.Shutdown();
    hostReady_ = false;
  }
  DestroyWindow(hwnd_);
}

void MainWindow::OnDestroy() {
  RemoveTrayIcon();
  KillTimer(hwnd_, kTimerSelftest);
  KillTimer(hwnd_, kTimerPaint);
  if (hostReady_) {
    host_.Shutdown();
    hostReady_ = false;
  }
  hwnd_ = nullptr;
  PostQuitMessage(0);
}

// ---------------------------------------------------------------------------
// selftest screenshot (PNG via WIC)
// ---------------------------------------------------------------------------
bool MainWindow::SaveScreenPng(const wchar_t* path, int* outW, int* outH, int* outNonBg) {
  if (!hostReady_) return false;
  // 离屏渲染：直接渲染到 D2D 目标位图再读回 BGRA，不依赖窗口是否被遮挡（BitBlt 屏幕捕获会抓到别的窗口）。
  auto draw = [this](CanvasDrawingSession const& ds, float w, float h) {
    ds.Transform(winrt::Windows::Foundation::Numerics::float3x2(uiScale_, 0.0f, 0.0f, uiScale_, 0.0f, 0.0f));
    PaintScene(ds, w / uiScale_, h / uiScale_);
  };
  std::vector<uint8_t> px;
  UINT uw = 0, uh = 0;
  if (!host_.RenderToPixels(draw, &px, &uw, &uh) || uw == 0 || uh == 0) {
    Log(L"offscreen render failed: %s", host_.lastError().c_str());
    return false;
  }
  const int w = static_cast<int>(uw), h = static_cast<int>(uh);

  int nonBg = 0;
  const unsigned char* p = px.data();
  for (int i = 0; i < w * h; ++i) {
    const unsigned char b = p[i * 4 + 0], g = p[i * 4 + 1], r = p[i * 4 + 2];
    if (!(r == 0x0A && g == 0x0D && b == 0x13)) ++nonBg;
  }
  if (outW) *outW = w;
  if (outH) *outH = h;
  if (outNonBg) *outNonBg = nonBg;

  bool ok = false;
  using Microsoft::WRL::ComPtr;
  ComPtr<IWICImagingFactory> fac;
  HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&fac));
  if (SUCCEEDED(hr)) {
    ComPtr<IWICBitmap> wbmp;
    hr = fac->CreateBitmapFromMemory(static_cast<UINT>(w), static_cast<UINT>(h), GUID_WICPixelFormat32bppBGRA,
                                     static_cast<UINT>(w * 4), static_cast<UINT>(w * h * 4), px.data(), &wbmp);
    ComPtr<IWICStream> stream;
    if (SUCCEEDED(hr)) hr = fac->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path, GENERIC_WRITE);
    ComPtr<IWICBitmapEncoder> enc;
    if (SUCCEEDED(hr)) hr = fac->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc);
    if (SUCCEEDED(hr)) hr = enc->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    ComPtr<IWICBitmapFrameEncode> frame;
    if (SUCCEEDED(hr)) hr = enc->CreateNewFrame(&frame, nullptr);
    if (SUCCEEDED(hr)) hr = frame->Initialize(nullptr);
    if (SUCCEEDED(hr)) hr = frame->SetSize(static_cast<UINT>(w), static_cast<UINT>(h));
    WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&pf);
    if (SUCCEEDED(hr)) hr = frame->WriteSource(wbmp.Get(), nullptr);
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = enc->Commit();
    ok = SUCCEEDED(hr);
    if (!ok) Log(L"WIC PNG save failed: %s", HrText(L"wic", hr).c_str());
  } else {
    Log(L"WIC factory failed: %s", HrText(L"CoCreateInstance", hr).c_str());
  }
  return ok;
}

// ---------------------------------------------------------------------------
// Window proc
// ---------------------------------------------------------------------------
LRESULT CALLBACK MainWindow::StaticWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    auto* self = static_cast<MainWindow*>(cs->lpCreateParams);
    if (self) {
      self->hwnd_ = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return TRUE;
  }
  auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (self) return self->HandleMessage(hwnd, msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT MainWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  const float scale = Scale();
  switch (msg) {
    case WM_NCHITTEST: {
      POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
      ScreenToClient(hwnd, &pt);
      RECT rc{};
      GetClientRect(hwnd, &rc);
      const int cw = rc.right, ch = rc.bottom;
      const int b = std::max(1, static_cast<int>(std::lround(theme::RESIZE_BORDER * scale)));
      const bool left = pt.x < b, right = pt.x >= cw - b, top = pt.y < b, bottom = pt.y >= ch - b;
      if (top && left) return HTTOPLEFT;
      if (top && right) return HTTOPRIGHT;
      if (bottom && left) return HTBOTTOMLEFT;
      if (bottom && right) return HTBOTTOMRIGHT;
      if (left) return HTLEFT;
      if (right) return HTRIGHT;
      if (top) return HTTOP;
      if (bottom) return HTBOTTOM;
      const float dx = pt.x / scale, dy = pt.y / scale;
      ComputeLayout();
      if (dy < tbH_ && dx < w_ - kTitleBtnArea) return HTCAPTION;
      return HTCLIENT;
    }
    case WM_SYSCOMMAND:
      // 不支持最大化：忽略 SC_MAXIMIZE（Win+Up / 系统命令等）
      if ((wp & 0xFFF0) == SC_MAXIMIZE) return 0;
      break;
    case WM_NCLBUTTONDOWN: {
      const UINT hit = static_cast<UINT>(wp);
      if (hit == HTLEFT || hit == HTRIGHT || hit == HTTOP || hit == HTBOTTOM || hit == HTTOPLEFT ||
          hit == HTTOPRIGHT || hit == HTBOTTOMLEFT || hit == HTBOTTOMRIGHT) {
        resizeHit_ = hit;
        GetWindowRect(hwnd, &resizeStartRect_);
        GetCursorPos(&resizeStartPt_);
        SetCapture(hwnd);
        return 0;
      }
      break;
    }
    case WM_GETMINMAXINFO: {
      auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
      mmi->ptMinTrackSize.x = static_cast<LONG>(std::lround(kMinDesignW * scale));
      mmi->ptMinTrackSize.y = static_cast<LONG>(std::lround(kMinDesignH * scale));
      return 0;
    }
    case WM_SIZE:
      if (wp != SIZE_MINIMIZED && hostReady_) {
        const UINT pw = LOWORD(lp), ph = HIWORD(lp);
        if (pw > 0 && ph > 0) {
          if (!host_.Resize(pw, ph)) Log(L"resize failed: %s", host_.lastError().c_str());
          RenderFrame();
        }
      }
      return 0;
    case WM_DPICHANGED: {
      if (hostReady_) host_.SetDpi(HIWORD(wp));
      fontScale_ = hostReady_ ? host_.dpi().fontScale : fontScale_;
      auto* prc = reinterpret_cast<RECT*>(lp);
      if (prc) {
        SetWindowPos(hwnd, nullptr, prc->left, prc->top, prc->right - prc->left, prc->bottom - prc->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
      }
      Invalidate();
      return 0;
    }
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      BeginPaint(hwnd, &ps);
      if (hostReady_) RenderFrame();
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_MOUSEMOVE: {
      if (resizeHit_) {
        POINT pt{};
        GetCursorPos(&pt);
        const int dx = pt.x - resizeStartPt_.x, dy = pt.y - resizeStartPt_.y;
        RECT r = resizeStartRect_;
        const int minW = static_cast<int>(std::lround(kMinDesignW * scale));
        const int minH = static_cast<int>(std::lround(kMinDesignH * scale));
        if (resizeHit_ == HTLEFT || resizeHit_ == HTTOPLEFT || resizeHit_ == HTBOTTOMLEFT)
          r.left = std::min(r.left + dx, r.right - minW);
        else if (resizeHit_ == HTRIGHT || resizeHit_ == HTTOPRIGHT || resizeHit_ == HTBOTTOMRIGHT)
          r.right = std::max(r.right + dx, r.left + minW);
        if (resizeHit_ == HTTOP || resizeHit_ == HTTOPLEFT || resizeHit_ == HTTOPRIGHT)
          r.top = std::min(r.top + dy, r.bottom - minH);
        else if (resizeHit_ == HTBOTTOM || resizeHit_ == HTBOTTOMLEFT || resizeHit_ == HTBOTTOMRIGHT)
          r.bottom = std::max(r.bottom + dy, r.top + minH);
        SetWindowPos(hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
      }
      mouseX_ = GET_X_LPARAM(lp) / scale;
      mouseY_ = GET_Y_LPARAM(lp) / scale;
      ComputeLayout();
      int hot = kHotNone;
      if (PointIn(btnMin_, mouseX_, mouseY_)) {
        hot = kHotMin;
      } else if (PointIn(btnClose_, mouseX_, mouseY_)) {
        hot = kHotClose;
      } else {
        for (int i = 0; i < static_cast<int>(PageId::Count); ++i) {
          if (PointIn(nav_[i], mouseX_, mouseY_)) hot = kHotNavBase + i;
        }
        if (PointIn(appBadge_, mouseX_, mouseY_) &&
            (appUpdateState_ == 3 || appUpdateState_ == 4 || appUpdateState_ == 5 || appUpdateState_ == 7))
          hot = kHotAppUpdate;
      }
      if (hot != hot_) {
        hot_ = hot;
        Invalidate();
      }
      int sh = 0;
      for (const auto& h : statusHits_) {
        if (PointIn(h.r, mouseX_, mouseY_)) { sh = h.id; break; }
      }
      if (sh != statusHot_) {
        statusHot_ = sh;
        Invalidate();
      }
      const int idx = static_cast<int>(page_);
      if (pages_[idx] && pages_[idx]->OnMouseMove(mouseX_, mouseY_)) Invalidate();
      return 0;
    }
    case WM_CHAR: {
      const int idx = static_cast<int>(page_);
      if (pages_[idx] && pages_[idx]->OnKey(0, static_cast<wchar_t>(wp))) Invalidate();
      return 0;
    }
    case WM_KEYDOWN: {
      if (appUpdConfirm_ && wp == VK_ESCAPE) {
        appUpdConfirm_ = false;
        Invalidate();
        return 0;
      }
      const int idx = static_cast<int>(page_);
      if ((wp == 'V' || wp == 'v') && (GetKeyState(VK_CONTROL) & 0x8000)) {
        std::wstring text;
        if (OpenClipboard(hwnd)) {
          HANDLE hd = GetClipboardData(CF_UNICODETEXT);
          if (hd) {
            const wchar_t* ps = static_cast<const wchar_t*>(GlobalLock(hd));
            if (ps) {
              text = ps;
              GlobalUnlock(hd);
            }
          }
          CloseClipboard();
        }
        if (pages_[idx] && pages_[idx]->OnPaste(text)) Invalidate();
        return 0;
      }
      if (pages_[idx] && pages_[idx]->OnKey(static_cast<unsigned>(wp), 0)) Invalidate();
      return 0;
    }
    case WM_LBUTTONDOWN: {
      SetFocus(hwnd);
      SetCapture(hwnd);  // 拖滚动条移出窗口也能继续收到 WM_MOUSEMOVE
      const float mx = GET_X_LPARAM(lp) / scale;
      const float my = GET_Y_LPARAM(lp) / scale;
      ComputeLayout();
      if (appUpdConfirm_) {
        if (PointIn(appUpdOk_, mx, my)) {
          appUpdConfirm_ = false;
          AppController::Instance().DownloadAppUpdate();
        } else if (PointIn(appUpdCancel_, mx, my)) {
          appUpdConfirm_ = false;
        }
        Invalidate();
        return 0;
      }
      if (PointIn(btnClose_, mx, my)) {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
      }
      if (PointIn(btnMin_, mx, my)) {
        ShowWindow(hwnd, SW_MINIMIZE);
        return 0;
      }
      for (int i = 0; i < static_cast<int>(PageId::Count); ++i) {
        if (PointIn(nav_[i], mx, my)) {
          SelectPage(static_cast<PageId>(i));
          return 0;
        }
      }
      if (PointIn(appBadge_, mx, my)) {
        const AppSnapshot s = AppController::Instance().Snapshot();
        if (s.app_update_state == 3) {
          appUpdConfirm_ = true;   // 有新版本：先弹确认框
          Invalidate();
        } else if (s.app_update_state == 5) {
          AppController::Instance().InstallAppUpdate();  // 已下载：退出并替换重启
        } else if (s.app_update_state == 7) {
          AppController::Instance().DownloadAppUpdate(); // 失败：点击重试下载
        }
        return 0;
      }
      for (const auto& h : statusHits_) {
        if (PointIn(h.r, mx, my)) {
          HandleStatusClick(h.id);
          return 0;
        }
      }
      const int idx = static_cast<int>(page_);
      if (pages_[idx] && pages_[idx]->OnClick(mx, my)) {
        Invalidate();
      }
      return 0;
    }
    case WM_LBUTTONUP:
      if (resizeHit_) {
        resizeHit_ = 0;
        ReleaseCapture();
        return 0;
      }
      if (GetCapture() == hwnd) ReleaseCapture();
      {
        const int idx = static_cast<int>(page_);
        if (pages_[idx] && pages_[idx]->OnMouseUp(GET_X_LPARAM(lp) / scale, GET_Y_LPARAM(lp) / scale)) Invalidate();
      }
      return 0;
    case WM_MOUSEWHEEL: {
      POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
      ScreenToClient(hwnd, &pt);
      mouseX_ = pt.x / scale;
      mouseY_ = pt.y / scale;
      const int idx = static_cast<int>(page_);
      if (pages_[idx] && pages_[idx]->OnWheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)))) Invalidate();
      return 0;
    }
    case WM_SETCURSOR:
      if (LOWORD(lp) == HTCLIENT) {
        bool hand = false;
        if (hostReady_) {
          POINT pt{};
          if (GetCursorPos(&pt)) {
            ScreenToClient(hwnd, &pt);
            const int idx = static_cast<int>(page_);
            if (pages_[idx] && pages_[idx]->HandAt(pt.x / scale, pt.y / scale)) hand = true;
            if (hot_ == kHotAppUpdate) hand = true;
          }
        }
        SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
        return TRUE;
      }
      switch (LOWORD(lp)) {
        case HTLEFT:
        case HTRIGHT:
          SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
          return TRUE;
        case HTTOP:
        case HTBOTTOM:
          SetCursor(LoadCursorW(nullptr, IDC_SIZENS));
          return TRUE;
        case HTTOPLEFT:
        case HTTOPRIGHT:
        case HTBOTTOMLEFT:
        case HTBOTTOMRIGHT: {
          POINT pt{};
          GetCursorPos(&pt);
          ScreenToClient(hwnd, &pt);
          RECT rc{};
          GetClientRect(hwnd, &rc);
          const int dx = std::min(pt.x, rc.right - pt.x);
          const int dy = std::min(pt.y, rc.bottom - pt.y);
          SetCursor(LoadCursorW(nullptr, dx <= dy ? IDC_SIZEWE : IDC_SIZENS));
          return TRUE;
        }
        default:
          break;
      }
      break;
    case WM_TIMER:
      if (wp == kTimerRefresh) {
        UpdateTrayIcon();
        if (AppController::Instance().Snapshot().exit_requested) {
          quitting_ = true;  // 自更新：退出后由临时脚本覆盖程序目录并重启
          PostMessageW(hwnd, WM_CLOSE, 0, 0);
          return 0;
        }
        if (!IsIconic(hwnd) && hostReady_) RenderFrame();
        return 0;
      }
      if (wp == kTimerPaint) {
        if (selftest_ || uitest_) RenderFrame();
        return 0;
      }
      if (wp == kTimerSelftest) {
        if (!(selftest_ || uitest_)) return 0;
        ++selftestTicks_;
        const AppSnapshot snap = AppController::Instance().Snapshot();
        bool ready = false;
        if (snap.core_state == CoreState::Running && !snap.groups.empty()) ready = true;
        else if (snap.core_state == CoreState::Failed) ready = true;
        else if (snap.core_state == CoreState::Stopped && snap.current_profile_uid.empty()) ready = true;
        else if (selftestTicks_ >= 30) ready = true;
        if (!ready) return 0;
        if (selftest_) {
          KillTimer(hwnd, kTimerSelftest);
          const std::wstring shot = platform::join_path(outDir_, L"selftest.png");
          RenderFrame();
          int w = 0, h = 0, nonBg = 0;
          const bool saved = SaveScreenPng(shot.c_str(), &w, &h, &nonBg);
          Log(L"selftest capture=%s path=%s size=%dx%d non_bg_pixels=%d frames=%d", saved ? L"ok" : L"fail",
              shot.c_str(), w, h, nonBg, frames_);
          DestroyWindow(hwnd_);
          return 0;
        }
        // uitest: 依次截 3 页（代理 / 订阅 / 设置）
        if (uitestStep_ < static_cast<int>(PageId::Count)) {
          SelectPage(static_cast<PageId>(uitestStep_));
          RenderFrame();
          wchar_t name[64];
          swprintf_s(name, L"uitest-%d.png", uitestStep_);
          const std::wstring shot = platform::join_path(outDir_, name);
          int w = 0, h = 0, nonBg = 0;
          const bool saved = SaveScreenPng(shot.c_str(), &w, &h, &nonBg);
          Log(L"uitest page=%d capture=%s size=%dx%d non_bg_pixels=%d", uitestStep_, saved ? L"ok" : L"fail", w, h, nonBg);
          if (uitestStep_ == 0) {
            const std::wstring shot0 = platform::join_path(outDir_, L"uitest.png");
            SaveScreenPng(shot0.c_str(), &w, &h, &nonBg);
          }
          ++uitestStep_;
          if (uitestStep_ >= static_cast<int>(PageId::Count)) {
            KillTimer(hwnd, kTimerSelftest);
            DestroyWindow(hwnd_);
          }
        }
        return 0;
      }
      break;
    case WM_APP_TRAY:
      if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
        ShowTrayMenu();
        return 0;
      }
      if (lp == WM_LBUTTONDBLCLK) {
        ShowToFront();
        return 0;
      }
      return 0;
    case WM_COMMAND: {
      const UINT cmd = LOWORD(wp);
      AppController& app = AppController::Instance();
      if (cmd == kCmdTrayShow) {
        ShowToFront();
        return 0;
      }
      if (cmd == kCmdTrayExit) {
        quitting_ = true;
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
      }
      if (cmd == kCmdTraySysProxy) {
        const AppSnapshot s = app.Snapshot();
        app.SetSystemProxy(!s.system_proxy);
        return 0;
      }
      if (cmd == kCmdTrayTun) {
        const AppSnapshot s = app.Snapshot();
        app.SetTun(!s.tun);
        return 0;
      }
      if (cmd == kCmdTrayModeRule) { app.SetMode(L"rule"); return 0; }
      if (cmd == kCmdTrayModeGlobal) { app.SetMode(L"global"); return 0; }
      if (cmd == kCmdTrayModeDirect) { app.SetMode(L"direct"); return 0; }
      break;
    }
    case WM_CLOSE:
      if (selftest_ || uitest_ || quitting_) {
        OnClose();
      } else {
        SaveGeometry();
        ShowWindow(hwnd_, SW_HIDE);
      }
      return 0;
    case WM_DESTROY:
      OnDestroy();
      return 0;
    case WM_CAPTURECHANGED:
      resizeHit_ = 0;
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace cvs::ui

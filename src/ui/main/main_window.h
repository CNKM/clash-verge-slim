// Clash Verge Slim · 主窗口（阶段 1 壳骨架）
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <unknwn.h>
#include <windows.h>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "platform/platform.h"
#include "render/render_host.h"
#include "render/theme.h"
#include "ui/pages/pages.h"
#include "ui/widgets/ui_widgets.h"

namespace cvs::ui {

struct Options {
  bool selftest = false;
  bool uitest = false;
  bool silent = false;
  int forceDpi = 0;
  std::wstring outDir;
};

class MainWindow {
 public:
  static MainWindow& Instance();
  int Run(HINSTANCE inst, const Options& opt);
  // 显示主窗口并置前（托盘双击 / 托盘菜单「显示主窗口」/ 点击启动提示卡）
  void ShowToFront();

 private:
  static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

  bool CreateWindowAndHost(HINSTANCE inst);
  void CenterWindow(int w, int h, int* x, int* y) const;
  void ComputeLayout();
  void RenderFrame();
  void PaintScene(CanvasDrawingSession const& ds, float w, float h);
  void DrawTitleBar(Draw& d);
  void DrawSidebar(Draw& d);
  void DrawContent(Draw& d);
  void DrawStatusBar(Draw& d);
  void HandleStatusClick(int id);
  void SelectPage(PageId id);
  void Invalidate();
  void AddTrayIcon();
  void UpdateTrayIcon();
  HICON LoadTrayIcon(int idx);
  void RemoveTrayIcon();
  void ShowTrayBalloon(const std::wstring& title, const std::wstring& text);
  void ShowTrayMenu();
  void OnClose();
  void OnDestroy();
  void SaveGeometry();
  bool SaveScreenPng(const wchar_t* path, int* outW, int* outH, int* outNonBg);
  void Log(const wchar_t* fmt, ...);

  float Scale() const { return (hostReady_ ? host_.dpi().renderScale : 1.0f) * uiScale_; }

  HWND hwnd_ = nullptr;
  HINSTANCE inst_ = nullptr;
  Options opt_;
  RenderHost host_;
  bool hostReady_ = false;
  bool selftest_ = false;
  bool uitest_ = false;
  bool closing_ = false;
  bool quitting_ = false;
  bool trayAdded_ = false;
  int trayIconState_ = -1;
  HICON trayHicon_ = nullptr;
  bool geometryApplied_ = false;
  int selftestTicks_ = 0;
  int uitestStep_ = 0;
  platform::SingleInstance single_;
  float uiScale_ = theme::UI_SCALE;
  float fontScale_ = 1.0f;
  int frames_ = 0;
  UINT resizeHit_ = 0;
  RECT resizeStartRect_{};
  POINT resizeStartPt_{};
  float mouseX_ = 0.0f, mouseY_ = 0.0f;
  int hot_ = 0;
  PageId page_ = PageId::Proxies;
  std::unique_ptr<Page> pages_[static_cast<int>(PageId::Count)];
  std::wstring appDir_;
  std::wstring uiIni_;
  std::wstring outDir_;
  FILE* logFile_ = nullptr;
  float w_ = 0.0f, h_ = 0.0f;
  float tbH_ = theme::TITLEBAR_H;
  RectF btnMin_, btnClose_;
  RectF sidebar_;
  RectF nav_[3];
  RectF appBadge_;          // 侧栏底部版本号行（有新版本时版本号前带红点，可点升级）
  int appUpdateState_ = 0;  // 程序自更新状态（绘制时刷新，供悬停命中判断）
  bool appUpdConfirm_ = false;
  RectF appUpdOk_, appUpdCancel_;
  RectF content_;
  RectF statusBar_;
  struct StatusHit {
    RectF r;
    int id = 0;
  };
  std::vector<StatusHit> statusHits_;
  std::vector<HoverTipRegion> statusTips_;
  int statusHot_ = 0;
  w2d::CanvasBitmap titleIcon_;  // 标题栏图标位图（懒创建）
};

}  // namespace cvs::ui

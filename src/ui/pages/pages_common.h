// Clash Verge Slim · 页面共享绘制助手（U01）
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <unknwn.h>
#include <windows.h>

#include <string>
#include <vector>

#include "core/app_controller.h"
#include "render/theme.h"
#include "ui/pages/pages.h"
#include "ui/widgets/ui_widgets.h"

namespace cvs::ui {

struct Hit {
  RectF r;
  int id = 0;
  bool contains(float x, float y) const { return r.contains(x, y); }
};

inline WinColor CardHoverBg() { return Rgb(0x182131); }
inline WinColor InputBg() { return Rgb(0x0F141E); }
inline WinColor AccentSoftBg() { return Rgb(0x4C8DFF, 0.16f); }
inline WinColor WhiteHoverBg() { return Rgb(0xFFFFFF, 0.06f); }

void DrawCard(Draw& d, float x, float y, float w, float h, bool active = false);
void DrawButton(Draw& d, const RectF& r, const std::wstring& label, int kind, bool hover, bool disabled);
// kind: 0 primary, 1 secondary, 2 danger, 3 ghost
// 按按钮文案实测宽度（DrawButton 的字号 d.Px(12) + 左右各 12 内边距），不小于 minW；英文等长文案不再溢出按钮
float FitButtonW(Draw& d, const std::wstring& label, int weight, float minW);
void DrawSwitch(Draw& d, float x, float y, bool on);
void DrawSegmented(Draw& d, const RectF& r, const std::vector<std::wstring>& items, int sel, bool enabled);
void DrawInputBox(Draw& d, const RectF& r, const std::wstring& text, const std::wstring& placeholder, bool focused);
void DrawPill(Draw& d, float x, float y, const std::wstring& text, WinColor fg, WinColor bg, float* outW = nullptr);

std::wstring FmtRate(uint64_t bytesPerSec);
std::wstring FmtTraffic(uint64_t bytes);
std::wstring FmtTime(long long unixSec, bool dateOnly = false);
std::wstring FmtUsedTotal(const ProfileView& p);

// 顶部 NoticeBar（返回占用高度；点击关闭时触发 DismissNotice）
// pageId：只显示 scope<0 或 scope==pageId 的通知。
float DrawNoticeBar(Draw& d, const PageDrawEnv& env, const AppSnapshot& snap, std::vector<Hit>& hits, float y,
                    int pageId);
// 模态弹窗（返回 true 表示命中取消/确认由调用方处理）
void DrawModal(Draw& d, const PageDrawEnv& env, const std::wstring& title, const std::wstring& body,
               const std::wstring& cancelLabel, const std::wstring& okLabel, bool danger,
               std::vector<Hit>& hits, int cancelId, int okId);

// 页面级纵向滚动条（仅当内容超出时绘制）
void DrawScrollbar(Draw& d, const PageDrawEnv& env, float top, float viewH, float contentH, float scroll);

// 可拖动纵向滚动条：DrawVScrollbar 绘制并返回几何；页面保存几何实现鼠标拖动。
struct ScrollBarGeom {
  RectF track;   // 命中区（14 宽，贴右缘）
  RectF thumb;   // 滑块
  float maxScroll = 0.0f;
  bool visible = false;
  bool HitTrack(float x, float y) const { return visible && track.contains(x, y); }
  bool HitThumb(float x, float y) const { return visible && thumb.contains(x, y); }
  float ScrollForY(float y, float grabDy) const;
};
ScrollBarGeom DrawVScrollbar(Draw& d, float rightX, float top, float viewH, float contentH, float scroll);

// 轴对齐裁剪作用域：构造时 Push，Close() 或析构时 Pop。用于把滚动内容/列表行限制在视口内。
class ClipScope {
 public:
  ClipScope(const PageDrawEnv& env, float x, float y, float w, float h);
  ~ClipScope();
  void Close();
  ClipScope(const ClipScope&) = delete;
  ClipScope& operator=(const ClipScope&) = delete;

 private:
  winrt::Microsoft::Graphics::Canvas::CanvasLayer layer_;
  bool closed_ = true;
};

std::unique_ptr<Page> CreateProxiesPage(PageCallbacks cb);
std::unique_ptr<Page> CreateProfilesPage(PageCallbacks cb);
std::unique_ptr<Page> CreateSettingsPage(PageCallbacks cb);

}  // namespace cvs::ui

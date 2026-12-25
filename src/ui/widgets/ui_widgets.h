// Clash Verge Native · 共享 UI 控件工具箱（T3 所有；T4 对话框可复用）
// 纯 Win2D 自绘：绘制原语、DirectWrite 测量/省略、菜单、tooltip、按钮/chip/复选框样式。
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <unknwn.h>
#include <windows.h>

#include "render/d2d_shim.h"  // 原生 Direct2D/DirectWrite 兼容层（替代 Win2D）

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "render/theme.h"

namespace cvn::ui {

namespace w2d = winrt::Microsoft::Graphics::Canvas;
namespace w2dt = winrt::Microsoft::Graphics::Canvas::Text;
namespace w2db = winrt::Microsoft::Graphics::Canvas::Brushes;
namespace w2dg = winrt::Microsoft::Graphics::Canvas::Geometry;

using CanvasDrawingSession = w2d::CanvasDrawingSession;
using CanvasDevice = w2d::CanvasDevice;
using CanvasTextFormat = w2dt::CanvasTextFormat;
using WinColor = winrt::Windows::UI::Color;

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------
struct RectF {
  float x = 0, y = 0, w = 0, h = 0;
  bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  float right() const { return x + w; }
  float bottom() const { return y + h; }
  RectF inset(float d) const { return RectF{ x + d, y + d, w - d * 2, h - d * 2 }; }
};

// ---------------------------------------------------------------------------
// Colors (cvn::Color -> Win2D)
// ---------------------------------------------------------------------------
WinColor W(cvn::Color c, float alpha = 1.0f);
WinColor Rgb(uint32_t rgb, float alpha = 1.0f);  // not "RGB": wingdi.h defines an RGB() macro
WinColor Mix(WinColor a, WinColor b, float t);

// Derived colors from the original QSS (parity-spec T02).
namespace col {
constexpr uint32_t RING_TRACK       = 0x1A2231;
constexpr uint32_t CARD_HOVER_BD    = 0x34405A;
constexpr uint32_t CARD_ACTIVE_BG   = 0x141E33;
constexpr uint32_t GHOST_BD         = 0x263043;
constexpr uint32_t GHOST_HOVER_BG   = 0x161E2C;
constexpr uint32_t PRIMARY_HOVER    = 0x5E9AFF;
constexpr uint32_t CHIP_BD          = 0x232D3E;
constexpr uint32_t CHIP_HOVER_BD    = 0x34405A;
constexpr uint32_t CHIP_HOVER_FG    = 0xC9D3E4;
constexpr uint32_t CHIP_CHECK_FG    = 0x9CC0FF;
constexpr uint32_t INPUT_BG         = 0x0E131C;
constexpr uint32_t ROW_HOVER_BG     = 0x141B28;
constexpr uint32_t ROW_HOVER_BD     = 0x232D3E;
constexpr uint32_t MORE_FG          = 0x7F8CA3;
constexpr uint32_t MORE_HOVER_BG    = 0x1C2534;
constexpr uint32_t TEXT_SUB         = 0xAEB9CC;
constexpr uint32_t ITEM_TEXT        = 0xD6DEEC;
constexpr uint32_t MENU_BG          = 0x121824;
constexpr uint32_t MENU_BD          = 0x263043;
constexpr uint32_t MENU_SEL         = 0x1C2A44;
constexpr uint32_t MENU_SEP         = 0x232D3E;
constexpr uint32_t DLG_BG           = 0x0E131C;
constexpr uint32_t DLG_HEAD         = 0x0B0F16;
constexpr uint32_t LOG_BG           = 0x0A0E15;
constexpr uint32_t LOG_TEXT         = 0xC9D3E4;
constexpr uint32_t SCROLL_HANDLE    = 0x2A3547;
constexpr uint32_t SCROLL_HOVER     = 0x34405A;
constexpr uint32_t Pbar_TRACK       = 0x0F1621;
constexpr uint32_t PLACEHOLDER      = 0x6B778C;
constexpr uint32_t CHECK_BD         = 0x6E82A6;
constexpr uint32_t CHECK_BG         = 0x101826;
constexpr uint32_t CHECK_ON_BD      = 0x7FB0FF;
constexpr uint32_t CARD_TITLE       = 0x96A3B8;
}  // namespace col

// ---------------------------------------------------------------------------
// Text measurement (DirectWrite; independent of the Win2D device)
// ---------------------------------------------------------------------------
enum class Font : uint8_t { Ui = 0, Mono = 1 };

float MeasureText(const std::wstring& s, int px, int weight = 400, Font font = Font::Ui);
float MeasureTextWrapped(const std::wstring& s, float maxW, int px, int weight = 400, Font font = Font::Ui);
std::wstring ElideRight(const std::wstring& s, float maxW, int px, int weight = 400, Font font = Font::Ui);
std::wstring ElideMiddle(const std::wstring& s, float maxW, int px, int weight = 400, Font font = Font::Ui);
float LineHeight(int px);

// ---------------------------------------------------------------------------
// Draw: per-frame drawing helper bound to a Win2D CanvasDrawingSession.
// All coordinates are logical pixels (same unit as RenderHost::DrawFn).
// ---------------------------------------------------------------------------
class Draw {
 public:
  Draw(CanvasDrawingSession ds, CanvasDevice dev, float fontScale, float w, float h);

  CanvasDrawingSession ds;
  CanvasDevice dev;  // may be null (fallback paths avoid device-only APIs)
  float fs;          // font scale (FONT_SCALE or 1.0 in compact mode)
  float w, h;

  int Px(int base) const;  // max(10, round(base * fs)) — same as Python build_qss()
  bool HasDevice() const { return static_cast<bool>(dev); }

  // primitives
  void FillRect(float x, float y, float w, float h, WinColor c);
  void FillRound(float x, float y, float w, float h, float r, WinColor c);
  void StrokeRound(float x, float y, float w, float h, float r, WinColor c, float sw = 1.0f);
  void FillRoundCorners(float x, float y, float w, float h, float tl, float tr, float br, float bl, WinColor c);
  void DrawLine(float x0, float y0, float x1, float y1, WinColor c, float sw = 1.0f);
  void DrawCircle(float cx, float cy, float r, WinColor c, float sw = 1.0f);
  void FillCircle(float cx, float cy, float r, WinColor c);
  void DrawArc(float cx, float cy, float r, float startRad, float sweepRad, WinColor c, float sw, bool roundCap);
  void FillRoundGradient(float x, float y, float w, float h, float r, WinColor c0, WinColor c1);

  // text: ha 0=left 1=right 2=center, va 0=top 1=bottom 2=center
  void Text(const std::wstring& s, float x, float y, float w, float h, WinColor c, int px, int weight = 400,
            int ha = 0, int va = 2, Font font = Font::Ui);
  void TextWrapped(const std::wstring& s, float x, float y, float w, float h, WinColor c, int px,
                   int weight = 400, Font font = Font::Ui);
};

// ---------------------------------------------------------------------------
// Shared widget drawing
// ---------------------------------------------------------------------------
void DrawPrimaryButton(Draw& d, const RectF& r, const std::wstring& label, bool hover, bool disabled);
void DrawGhostButton(Draw& d, const RectF& r, const std::wstring& label, bool hover, bool disabled);
void DrawChip(Draw& d, const RectF& r, const std::wstring& label, bool checked, bool hover);
void DrawCheckbox(Draw& d, float x, float y, bool checked, bool hover);
void DrawWinButtonGlyph(Draw& d, const RectF& r, int kind /*0 min, 1 max, 2 close*/, bool hover);
void DrawLogo(Draw& d, float x, float y, float size);
void DrawTooltip(Draw& d, const std::wstring& text, float mx, float my, float maxW);

// ---------------------------------------------------------------------------
// Popup menu (drawn as an overlay inside the main window)
// ---------------------------------------------------------------------------
struct MenuItem {
  std::wstring label;
  bool separator = false;
  bool enabled = true;
  int id = 0;
};
struct Menu {
  std::vector<MenuItem> items;
  float x = 0, y = 0, w = 0, h = 0;

  void SetItems(std::vector<MenuItem> it);
  void Layout(float px, float py, int fontPx, float winW, float winH);
  void Paint(Draw& d, int hot, int fontPx) const;
  int HitTest(float mx, float my, int fontPx) const;  // item index or -1
  float ItemHeight(int fontPx) const;
};

// Clipboard text helpers (search box editing).
bool GetClipboardText(HWND owner, std::wstring* out);
bool SetClipboardText(HWND owner, const std::wstring& text);

// Convert CanvasDrawingSession -> the underlying CanvasDevice (Win2D interop).
CanvasDevice DeviceFromSession(const CanvasDrawingSession& ds);

}  // namespace cvn::ui

// Clash Verge Native · 共享 UI 控件工具箱实现
#include "ui_widgets.h"

#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

namespace cvn::ui {

namespace {

constexpr float kPi = 3.14159265358979323846f;

const wchar_t* FamilyOf(Font f) {
  return f == Font::Mono ? L"Consolas" : L"Microsoft YaHei UI";
}

IDWriteFactory* DwFactory() {
  static IDWriteFactory* fac = nullptr;
  if (!fac) {
    Microsoft::WRL::ComPtr<IDWriteFactory> f;
    if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                      reinterpret_cast<IUnknown**>(f.GetAddressOf())))) {
      fac = f.Detach();
    }
  }
  return fac;
}

std::wstring MakeCacheKey(const std::wstring& s, int px, int weight, Font font) {
  std::wstring k;
  k.reserve(s.size() + 16);
  k += (font == Font::Mono ? L'M' : L'U');
  k += L'|';
  k += std::to_wstring(px);
  k += L'|';
  k += std::to_wstring(weight);
  k += L'|';
  k += s;
  return k;
}

float MeasureUncached(const std::wstring& s, int px, int weight, Font font) {
  if (s.empty()) return 0.0f;
  IDWriteFactory* fac = DwFactory();
  if (!fac) return static_cast<float>(s.size()) * px * 0.6f;
  Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt;
  HRESULT hr = fac->CreateTextFormat(FamilyOf(font), nullptr, static_cast<DWRITE_FONT_WEIGHT>(weight),
                                     DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                     static_cast<float>(std::max(1, px)), L"zh-CN", &fmt);
  if (FAILED(hr) || !fmt) return static_cast<float>(s.size()) * px * 0.6f;
  fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
  hr = fac->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), fmt.Get(), 100000.0f, 1000.0f, &layout);
  if (FAILED(hr) || !layout) return static_cast<float>(s.size()) * px * 0.6f;
  DWRITE_TEXT_METRICS m{};
  layout->GetMetrics(&m);
  return m.widthIncludingTrailingWhitespace;
}

// CanvasTextFormat cache (UI thread only).
CanvasTextFormat GetFormat(int px, int weight, int ha, int va, bool wrap, Font font) {
  struct Entry {
    uint64_t key;
    CanvasTextFormat fmt;
  };
  static std::vector<Entry> cache;
  const uint64_t key = (static_cast<uint64_t>(px) << 32) | (static_cast<uint64_t>(weight) << 16) |
                       (static_cast<uint64_t>(ha) << 8) | (static_cast<uint64_t>(va) << 4) |
                       (wrap ? 8ull : 0ull) | (font == Font::Mono ? 1ull : 0ull);
  for (auto& e : cache) {
    if (e.key == key) return e.fmt;
  }
  CanvasTextFormat f;
  f.FontFamily(FamilyOf(font));
  f.FontSize(static_cast<float>(px));
  f.FontWeight(winrt::Windows::UI::Text::FontWeight{ static_cast<uint16_t>(weight) });
  f.HorizontalAlignment(ha == 2   ? w2dt::CanvasHorizontalAlignment::Center
                        : ha == 1 ? w2dt::CanvasHorizontalAlignment::Right
                                  : w2dt::CanvasHorizontalAlignment::Left);
  f.VerticalAlignment(va == 0   ? w2dt::CanvasVerticalAlignment::Top
                      : va == 1 ? w2dt::CanvasVerticalAlignment::Bottom
                                : w2dt::CanvasVerticalAlignment::Center);
  f.WordWrapping(wrap ? w2dt::CanvasWordWrapping::Wrap : w2dt::CanvasWordWrapping::NoWrap);
  cache.push_back({ key, f });
  return f;
}

const w2dg::CanvasStrokeStyle& RoundStroke() {
  static w2dg::CanvasStrokeStyle style = [] {
    w2dg::CanvasStrokeStyle s;
    s.StartCap(w2dg::CanvasCapStyle::Round);
    s.EndCap(w2dg::CanvasCapStyle::Round);
    return s;
  }();
  return style;
}

}  // namespace

// ---------------------------------------------------------------------------
// Colors
// ---------------------------------------------------------------------------
WinColor W(cvn::Color c, float alpha) {
  const float a = std::clamp((c.a / 255.0f) * alpha, 0.0f, 1.0f);
  return WinColor{ static_cast<uint8_t>(std::lround(a * 255.0f)), c.r, c.g, c.b };
}

WinColor Rgb(uint32_t rgb, float alpha) {
  const float a = std::clamp(alpha, 0.0f, 1.0f);
  return WinColor{ static_cast<uint8_t>(std::lround(a * 255.0f)), static_cast<uint8_t>((rgb >> 16) & 0xFF),
                   static_cast<uint8_t>((rgb >> 8) & 0xFF), static_cast<uint8_t>(rgb & 0xFF) };
}

WinColor Mix(WinColor a, WinColor b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto m = [&](uint8_t x, uint8_t y) { return static_cast<uint8_t>(std::lround(x + (y - x) * t)); };
  return WinColor{ m(a.A, b.A), m(a.R, b.R), m(a.G, b.G), m(a.B, b.B) };
}

// ---------------------------------------------------------------------------
// Text measurement
// ---------------------------------------------------------------------------
float LineHeight(int px) { return std::ceil(static_cast<float>(px) * 1.34f); }

float MeasureText(const std::wstring& s, int px, int weight, Font font) {
  if (s.empty()) return 0.0f;
  static std::unordered_map<std::wstring, float> cache;
  const std::wstring key = MakeCacheKey(s, px, weight, font);
  auto it = cache.find(key);
  if (it != cache.end()) return it->second;
  if (cache.size() > 8000) {
    // 淘汰一批旧条目（不再整表清空，避免全部文本重新测量）
    size_t n = 0;
    for (auto it = cache.begin(); it != cache.end() && n < 2000;) {
      it = cache.erase(it);
      ++n;
    }
  }
  const float w = MeasureUncached(s, px, weight, font);
  cache.emplace(key, w);
  return w;
}

float MeasureTextWrapped(const std::wstring& s, float maxW, int px, int weight, Font font) {
  if (s.empty()) return 0.0f;
  IDWriteFactory* fac = DwFactory();
  if (!fac) return LineHeight(px) * static_cast<float>(std::count(s.begin(), s.end(), L'\n') + 1);
  Microsoft::WRL::ComPtr<IDWriteTextFormat> fmt;
  HRESULT hr = fac->CreateTextFormat(FamilyOf(font), nullptr, static_cast<DWRITE_FONT_WEIGHT>(weight),
                                     DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                     static_cast<float>(std::max(1, px)), L"zh-CN", &fmt);
  if (FAILED(hr) || !fmt) return LineHeight(px) * static_cast<float>(std::count(s.begin(), s.end(), L'\n') + 1);
  fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
  Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
  hr = fac->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), fmt.Get(), std::max(1.0f, maxW), 100000.0f,
                             &layout);
  if (FAILED(hr) || !layout) return LineHeight(px) * static_cast<float>(std::count(s.begin(), s.end(), L'\n') + 1);
  DWRITE_TEXT_METRICS m{};
  layout->GetMetrics(&m);
  return m.height;
}

std::wstring ElideRight(const std::wstring& s, float maxW, int px, int weight, Font font) {
  if (s.empty() || maxW <= 0) return L"";
  if (MeasureText(s, px, weight, font) <= maxW) return s;
  const std::wstring ell = L"\x2026";
  if (MeasureText(ell, px, weight, font) > maxW) return L"";
  size_t lo = 0, hi = s.size();
  while (lo < hi) {
    size_t mid = (lo + hi + 1) / 2;
    std::wstring cand = s.substr(0, mid) + ell;
    if (MeasureText(cand, px, weight, font) <= maxW)
      lo = mid;
    else
      hi = mid - 1;
  }
  return s.substr(0, lo) + ell;
}

std::wstring ElideMiddle(const std::wstring& s, float maxW, int px, int weight, Font font) {
  if (s.empty() || maxW <= 0) return L"";
  if (MeasureText(s, px, weight, font) <= maxW) return s;
  const std::wstring ell = L"\x2026";
  if (MeasureText(ell, px, weight, font) > maxW) return L"";
  const size_t n = s.size();
  size_t lo = 0, hi = n;
  while (lo < hi) {
    size_t mid = (lo + hi + 1) / 2;  // total chars kept
    const size_t pre = (mid + 1) / 2;
    const size_t suf = mid - pre;
    std::wstring cand = s.substr(0, pre) + ell + (suf ? s.substr(n - suf) : L"");
    if (MeasureText(cand, px, weight, font) <= maxW)
      lo = mid;
    else
      hi = mid - 1;
  }
  const size_t pre = (lo + 1) / 2;
  const size_t suf = lo - pre;
  return s.substr(0, pre) + ell + (suf ? s.substr(n - suf) : L"");
}

// ---------------------------------------------------------------------------
// Device interop
// ---------------------------------------------------------------------------
CanvasDevice DeviceFromSession(const CanvasDrawingSession& ds) { return ds.Device(); }

// ---------------------------------------------------------------------------
// Draw
// ---------------------------------------------------------------------------
Draw::Draw(CanvasDrawingSession d, CanvasDevice device, float fontScale, float width, float height)
    : ds(d), dev(device), fs(fontScale), w(width), h(height) {}

int Draw::Px(int base) const {
  const int v = static_cast<int>(std::lround(static_cast<double>(base) * fs));
  return std::max(10, v);
}

void Draw::FillRect(float x, float y, float ww, float hh, WinColor c) {
  if (ww <= 0 || hh <= 0) return;
  ds.FillRectangle(x, y, ww, hh, c);
}

void Draw::FillRound(float x, float y, float ww, float hh, float r, WinColor c) {
  if (ww <= 0 || hh <= 0) return;
  r = std::min(r, std::min(ww, hh) * 0.5f);
  ds.FillRoundedRectangle(x, y, ww, hh, r, r, c);
}

void Draw::StrokeRound(float x, float y, float ww, float hh, float r, WinColor c, float sw) {
  if (ww <= 0 || hh <= 0) return;
  r = std::min(r, std::min(ww, hh) * 0.5f);
  const float inset = sw * 0.5f;
  ds.DrawRoundedRectangle(x + inset, y + inset, ww - sw, hh - sw, std::max(0.0f, r - inset),
                          std::max(0.0f, r - inset), c, sw);
}

void Draw::FillRoundCorners(float x, float y, float ww, float hh, float tl, float tr, float br, float bl,
                            WinColor c) {
  if (ww <= 0 || hh <= 0) return;
  if (!dev) {
    FillRect(x, y, ww, hh, c);
    return;
  }
  try {
    w2dg::CanvasPathBuilder pb(dev);
    pb.BeginFigure(x + tl, y);
    pb.AddLine(x + ww - tr, y);
    if (tr > 0) pb.AddArc({ x + ww, y + tr }, tr, tr, 0.0f, w2dg::CanvasSweepDirection::Clockwise, w2dg::CanvasArcSize::Small);
    pb.AddLine(x + ww, y + hh - br);
    if (br > 0) pb.AddArc({ x + ww - br, y + hh }, br, br, 0.0f, w2dg::CanvasSweepDirection::Clockwise, w2dg::CanvasArcSize::Small);
    pb.AddLine(x + bl, y + hh);
    if (bl > 0) pb.AddArc({ x, y + hh - bl }, bl, bl, 0.0f, w2dg::CanvasSweepDirection::Clockwise, w2dg::CanvasArcSize::Small);
    pb.AddLine(x, y + tl);
    if (tl > 0) pb.AddArc({ x + tl, y }, tl, tl, 0.0f, w2dg::CanvasSweepDirection::Clockwise, w2dg::CanvasArcSize::Small);
    pb.EndFigure(w2dg::CanvasFigureLoop::Closed);
    auto geo = w2dg::CanvasGeometry::CreatePath(pb);
    ds.FillGeometry(geo, c);
  } catch (...) {
    FillRect(x, y, ww, hh, c);
  }
}

void Draw::DrawLine(float x0, float y0, float x1, float y1, WinColor c, float sw) {
  ds.DrawLine(x0, y0, x1, y1, c, sw);
}

void Draw::DrawCircle(float cx, float cy, float r, WinColor c, float sw) { ds.DrawCircle(cx, cy, r, c, sw); }

void Draw::FillCircle(float cx, float cy, float r, WinColor c) { ds.FillCircle(cx, cy, r, c); }

void Draw::DrawArc(float cx, float cy, float r, float startRad, float sweepRad, WinColor c, float sw, bool roundCap) {
  if (sweepRad <= 0.0001f) return;
  if (dev) {
    try {
      const float sx = cx + r * std::cos(startRad);
      const float sy = cy + r * std::sin(startRad);
      w2dg::CanvasPathBuilder pb(dev);
      pb.BeginFigure(sx, sy);
      pb.AddArc({ cx, cy }, r, r, startRad, sweepRad);
      pb.EndFigure(w2dg::CanvasFigureLoop::Open);
      auto geo = w2dg::CanvasGeometry::CreatePath(pb);
      if (roundCap) {
        ds.DrawGeometry(geo, c, sw, RoundStroke());
      } else {
        ds.DrawGeometry(geo, c, sw);
      }
      return;
    } catch (...) {
    }
  }
  const int steps = std::max(2, static_cast<int>(std::ceil(std::fabs(sweepRad) * 24.0f)));
  float px = cx + r * std::cos(startRad), py = cy + r * std::sin(startRad);
  for (int i = 1; i <= steps; ++i) {
    const float a = startRad + sweepRad * (static_cast<float>(i) / steps);
    const float nx = cx + r * std::cos(a), ny = cy + r * std::sin(a);
    ds.DrawLine(px, py, nx, ny, c, sw);
    px = nx;
    py = ny;
  }
}

void Draw::FillRoundGradient(float x, float y, float ww, float hh, float r, WinColor c0, WinColor c1) {
  if (!dev) {
    FillRound(x, y, ww, hh, r, c0);
    return;
  }
  try {
    w2db::CanvasLinearGradientBrush brush(dev, c0, c1);
    brush.StartPoint({ x, y });
    brush.EndPoint({ x + ww, y + hh });
    ds.FillRoundedRectangle(x, y, ww, hh, r, r, brush);
  } catch (...) {
    FillRound(x, y, ww, hh, r, c0);
  }
}

void Draw::Text(const std::wstring& s, float x, float y, float ww, float hh, WinColor c, int px, int weight,
                int ha, int va, Font font) {
  if (s.empty() || ww <= 0 || hh <= 0) return;
  auto fmt = GetFormat(px, weight, ha, va, false, font);
  ds.DrawText(winrt::hstring(s), x, y, ww, hh, c, fmt);
}

void Draw::TextWrapped(const std::wstring& s, float x, float y, float ww, float hh, WinColor c, int px, int weight,
                       Font font) {
  if (s.empty() || ww <= 0 || hh <= 0) return;
  auto fmt = GetFormat(px, weight, 0, 0, true, font);
  ds.DrawText(winrt::hstring(s), x, y, ww, hh, c, fmt);
}

// ---------------------------------------------------------------------------
// Widget drawing
// ---------------------------------------------------------------------------
void DrawPrimaryButton(Draw& d, const RectF& r, const std::wstring& label, bool hover, bool disabled) {
  const int px = d.Px(12);
  if (disabled) {
    d.FillRound(r.x, r.y, r.w, r.h, 8.0f, Rgb(col::GHOST_BD));
    d.Text(label, r.x, r.y, r.w, r.h, W(theme::DIM), px, 600, 2, 2);
    return;
  }
  d.FillRound(r.x, r.y, r.w, r.h, 8.0f, hover ? Rgb(col::PRIMARY_HOVER) : W(theme::ACCENT));
  d.Text(label, r.x, r.y, r.w, r.h, Rgb(0xFFFFFF), px, 600, 2, 2);
}

void DrawGhostButton(Draw& d, const RectF& r, const std::wstring& label, bool hover, bool disabled) {
  const int px = d.Px(12);
  if (hover && !disabled) d.FillRound(r.x, r.y, r.w, r.h, 8.0f, Rgb(col::GHOST_HOVER_BG));
  d.StrokeRound(r.x, r.y, r.w, r.h, 8.0f, Rgb(col::GHOST_BD), 1.0f);
  d.Text(label, r.x, r.y, r.w, r.h, disabled ? W(theme::DIM) : Rgb(col::TEXT_SUB), px, 400, 2, 2);
}

void DrawChip(Draw& d, const RectF& r, const std::wstring& label, bool checked, bool hover) {
  const int px = d.Px(11);
  if (checked) {
    d.FillRound(r.x, r.y, r.w, r.h, 14.0f, Rgb(0x4C8DFF, 0.14f));
    d.StrokeRound(r.x, r.y, r.w, r.h, 14.0f, W(theme::ACCENT), 1.0f);
    d.Text(label, r.x, r.y, r.w, r.h, Rgb(col::CHIP_CHECK_FG), px, 400, 2, 2);
  } else {
    if (hover) d.FillRound(r.x, r.y, r.w, r.h, 14.0f, Rgb(0x161E2C));
    d.StrokeRound(r.x, r.y, r.w, r.h, 14.0f, Rgb(hover ? col::CHIP_HOVER_BD : col::CHIP_BD), 1.0f);
    d.Text(label, r.x, r.y, r.w, r.h, hover ? Rgb(col::CHIP_HOVER_FG) : W(theme::MUTED), px, 400, 2, 2);
  }
}

void DrawCheckbox(Draw& d, float x, float y, bool checked, bool hover) {
  const float s = 16.0f;
  if (checked) {
    d.FillRound(x, y, s, s, 4.0f, W(theme::ACCENT));
    d.StrokeRound(x, y, s, s, 4.0f, Rgb(col::CHECK_ON_BD), 1.0f);
    d.DrawLine(x + 4.0f, y + 8.4f, x + 6.8f, y + 11.2f, Rgb(0xFFFFFF), 1.8f);
    d.DrawLine(x + 6.8f, y + 11.2f, x + 12.2f, y + 5.2f, Rgb(0xFFFFFF), 1.8f);
  } else {
    d.FillRound(x, y, s, s, 4.0f, Rgb(col::CHECK_BG));
    d.StrokeRound(x, y, s, s, 4.0f, Rgb(hover ? 0x4C8DFF : col::CHECK_BD), 1.0f);
  }
}

void DrawWinButtonGlyph(Draw& d, const RectF& r, int kind, bool hover) {
  if (hover) {
    if (kind == 2)
      d.FillRect(r.x, r.y, r.w, r.h, Rgb(0xE81123));
    else
      d.FillRect(r.x, r.y, r.w, r.h, Rgb(0x1B2331));
  }
  const WinColor c = Rgb((hover && kind == 2) ? 0xFFFFFF : 0xAEB9CC);
  const float cx = r.x + r.w * 0.5f;
  const float cy = r.y + r.h * 0.5f;
  if (kind == 0) {
    d.DrawLine(cx - 5.0f, cy + 3.0f, cx + 5.0f, cy + 3.0f, c, 1.2f);
  } else if (kind == 1) {
    d.ds.DrawRectangle(cx - 5.0f, cy - 4.0f, 10.0f, 9.0f, c, 1.2f);
  } else {
    d.DrawLine(cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f, c, 1.2f);
    d.DrawLine(cx + 4.0f, cy - 4.0f, cx - 4.0f, cy + 4.0f, c, 1.2f);
  }
}

void DrawLogo(Draw& d, float x, float y, float size) {
  const float r = size * 0.28f;
  d.FillRoundGradient(x, y, size, size, r, W(theme::ACCENT), W(theme::PURPLE));
  const float sw = size * 0.09f;
  const float rr = size * 0.19f;
  const WinColor white = Rgb(0xFFFFFF);
  d.DrawCircle(x + size * 0.40f, y + size * 0.50f, rr, white, sw);
  d.DrawCircle(x + size * 0.62f, y + size * 0.50f, rr, white, sw);
}

void DrawTooltip(Draw& d, const std::wstring& text, float mx, float my, float maxW) {
  if (text.empty()) return;
  const int px = 12;
  const float pad = 8.0f;
  // Natural single-line width if no explicit newline; otherwise wrap at maxW.
  float tw = maxW;
  if (text.find(L'\n') == std::wstring::npos) {
    tw = std::min(maxW, MeasureText(text, px) + 1.0f);
  }
  const float th = MeasureTextWrapped(text, tw, px);
  float bw = std::min(maxW, std::max(60.0f, tw)) + pad * 2;
  float bh = th + pad * 2 - 2.0f;
  float bx = mx + 14.0f;
  float by = my + 20.0f;
  if (bx + bw > d.w - 4.0f) bx = std::max(4.0f, d.w - bw - 4.0f);
  if (by + bh > d.h - 4.0f) by = std::max(4.0f, my - bh - 10.0f);
  d.FillRound(bx, by, bw, bh, 6.0f, Rgb(col::MENU_BG));
  d.StrokeRound(bx, by, bw, bh, 6.0f, Rgb(col::MENU_BD), 1.0f);
  d.TextWrapped(text, bx + pad, by + pad - 1.0f, bw - pad * 2, bh - pad * 2 + 2.0f, Rgb(col::ITEM_TEXT), px);
}

// ---------------------------------------------------------------------------
// Menu
// ---------------------------------------------------------------------------
void Menu::SetItems(std::vector<MenuItem> it) { items = std::move(it); }

float Menu::ItemHeight(int fontPx) const { return 7.0f + LineHeight(fontPx) + 7.0f; }

void Menu::Layout(float px, float py, int fontPx, float winW, float winH) {
  const float ih = ItemHeight(fontPx);
  float mw = 0.0f;
  float mh = 12.0f;  // padding 6 top + 6 bottom
  for (const auto& it : items) {
    if (it.separator) {
      mh += 11.0f;
    } else {
      mw = std::max(mw, MeasureText(it.label, fontPx) + 14.0f + 22.0f);
      mh += ih;
    }
  }
  w = std::max(120.0f, mw + 12.0f);
  h = mh;
  x = px;
  y = py;
  if (x + w > winW - 4.0f) x = std::max(4.0f, winW - w - 4.0f);
  if (y + h > winH - 4.0f) y = std::max(4.0f, py - h);
  if (x < 4.0f) x = 4.0f;
  if (y < 4.0f) y = 4.0f;
}

int Menu::HitTest(float mx, float my, int fontPx) const {
  if (mx < x || mx >= x + w || my < y || my >= y + h) return -1;
  const float ih = ItemHeight(fontPx);
  float cy = y + 6.0f;
  for (size_t i = 0; i < items.size(); ++i) {
    if (items[i].separator) {
      cy += 11.0f;
      continue;
    }
    if (my >= cy && my < cy + ih) return static_cast<int>(i);
    cy += ih;
  }
  return -1;
}

void Menu::Paint(Draw& d, int hot, int fontPx) const {
  d.FillRound(x, y, w, h, 8.0f, Rgb(col::MENU_BG));
  d.StrokeRound(x, y, w, h, 8.0f, Rgb(col::MENU_BD), 1.0f);
  const float ih = ItemHeight(fontPx);
  float cy = y + 6.0f;
  for (size_t i = 0; i < items.size(); ++i) {
    const auto& it = items[i];
    if (it.separator) {
      d.DrawLine(x + 8.0f + 6.0f, cy + 5.5f, x + w - 8.0f - 6.0f, cy + 5.5f, Rgb(col::MENU_SEP), 1.0f);
      cy += 11.0f;
      continue;
    }
    if (static_cast<int>(i) == hot && it.enabled) {
      d.FillRound(x + 6.0f, cy, w - 12.0f, ih, 5.0f, Rgb(col::MENU_SEL));
    }
    d.Text(it.label, x + 6.0f + 14.0f, cy, w - 12.0f - 36.0f, ih,
           it.enabled ? Rgb(col::ITEM_TEXT) : W(theme::DIM), fontPx, 400, 0, 2);
    cy += ih;
  }
}

// ---------------------------------------------------------------------------
// Clipboard
// ---------------------------------------------------------------------------
bool GetClipboardText(HWND owner, std::wstring* out) {
  if (!out) return false;
  out->clear();
  bool opened = false;
  for (int i = 0; i < 5 && !opened; ++i) {
    opened = OpenClipboard(owner) != FALSE;
    if (!opened) Sleep(10);
  }
  if (!opened) return false;
  bool ok = false;
  HANDLE h = GetClipboardData(CF_UNICODETEXT);
  if (h) {
    const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h));
    if (p) {
      *out = p;
      GlobalUnlock(h);
      ok = true;
    }
  }
  CloseClipboard();
  return ok;
}

bool SetClipboardText(HWND owner, const std::wstring& text) {
  bool opened = false;
  for (int i = 0; i < 5 && !opened; ++i) {
    opened = OpenClipboard(owner) != FALSE;
    if (!opened) Sleep(10);
  }
  if (!opened) return false;
  EmptyClipboard();
  const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
  HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
  bool ok = false;
  if (h) {
    void* p = GlobalLock(h);
    if (p) {
      memcpy(p, text.c_str(), bytes);
      GlobalUnlock(h);
      ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr;
    }
    if (!ok) GlobalFree(h);
  }
  CloseClipboard();
  return ok;
}

}  // namespace cvn::ui

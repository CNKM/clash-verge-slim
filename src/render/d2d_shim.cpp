// Clash Verge Slim · 原生 Direct2D / DirectWrite 渲染兼容层实现
// 语义尽量对齐 Win2D 1.28.3（见 third_party/win2d-src）：文字对齐/换行/裁剪、圆弧参数、颜色分段等。
#include "d2d_shim.h"

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstring>
#include <unordered_map>
#include <vector>

using cvs_shim::ComPtr;

namespace {

using namespace winrt::Microsoft::Graphics::Canvas;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

}  // namespace

namespace winrt::Microsoft::Graphics::Canvas {

ID2D1Factory1* SharedD2dFactory() {
  static ComPtr<ID2D1Factory1> fac = [] {
    ComPtr<ID2D1Factory1> f;
    D2D1_FACTORY_OPTIONS fo{};
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &fo,
                      reinterpret_cast<void**>(f.GetAddressOf()));
    return f;
  }();
  return fac.Get();
}

}  // namespace winrt::Microsoft::Graphics::Canvas

namespace {

using namespace winrt::Microsoft::Graphics::Canvas;

ID2D1Factory1* D2dFactory() { return SharedD2dFactory(); }

IDWriteFactory* DwFactory() {
  static ComPtr<IDWriteFactory> fac = [] {
    ComPtr<IDWriteFactory> f;
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                        reinterpret_cast<IUnknown**>(f.GetAddressOf()));
    return f;
  }();
  return fac.Get();
}

D2D1_COLOR_F ToColorF(winrt::Windows::UI::Color c) {
  return D2D1::ColorF(c.R / 255.0f, c.G / 255.0f, c.B / 255.0f, c.A / 255.0f);
}

uint32_t PackArgb(winrt::Windows::UI::Color c) {
  return (static_cast<uint32_t>(c.A) << 24) | (static_cast<uint32_t>(c.R) << 16) |
         (static_cast<uint32_t>(c.G) << 8) | static_cast<uint32_t>(c.B);
}

winrt::Windows::UI::Color UnpackArgb(uint32_t v) {
  return winrt::Windows::UI::Color{ static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16),
                                    static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v) };
}

// 实色画刷缓存（随 DeviceState 释放；上限保护，正常情况下调色板只有几十种颜色）
ID2D1SolidColorBrush* GetBrush(DeviceState* st, winrt::Windows::UI::Color c) {
  if (!st || !st->ctx) return nullptr;
  const uint32_t key = PackArgb(c);
  auto it = st->solidBrushes.find(key);
  if (it != st->solidBrushes.end()) return it->second.Get();
  if (st->solidBrushes.size() > 512) st->solidBrushes.clear();
  ComPtr<ID2D1SolidColorBrush> b;
  if (FAILED(st->ctx->CreateSolidColorBrush(ToColorF(c), &b)) || !b) return nullptr;
  ID2D1SolidColorBrush* raw = b.Get();
  st->solidBrushes.emplace(key, std::move(b));
  return raw;
}

struct FmtEntry {
  ComPtr<IDWriteTextFormat> fmt;
  ComPtr<IDWriteInlineObject> sign;
};

// IDWriteTextFormat 缓存（按属性键；Win2D 内部同样做格式缓存，避免每帧新建 DWrite 格式）
FmtEntry* GetFmt(const Text::CanvasTextFormat& f) {
  static std::unordered_map<std::wstring, FmtEntry> cache;
  std::wstring key = f.family();
  key.push_back(L'|');
  key += std::to_wstring(static_cast<long long>(std::llround(f.size() * 100.0)));
  key.push_back(L'|');
  key += std::to_wstring(f.weight());
  key.push_back(L'|');
  key += std::to_wstring(static_cast<int>(f.ha()));
  key.push_back(L'|');
  key += std::to_wstring(static_cast<int>(f.va()));
  key.push_back(L'|');
  key += std::to_wstring(static_cast<int>(f.wrap()));
  key.push_back(L'|');
  key += std::to_wstring(static_cast<int>(f.trimGran()));
  key.push_back(L'|');
  key += std::to_wstring(static_cast<int>(f.trimSign()));
  auto it = cache.find(key);
  if (it != cache.end()) return &it->second;
  if (cache.size() > 512) cache.clear();

  IDWriteFactory* dw = DwFactory();
  if (!dw) return nullptr;
  FmtEntry e;
  if (FAILED(dw->CreateTextFormat(f.family().c_str(), nullptr, static_cast<DWRITE_FONT_WEIGHT>(f.weight()),
                                  DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, std::max(1.0f, f.size()),
                                  L"zh-CN", &e.fmt)) ||
      !e.fmt) {
    return nullptr;
  }
  e.fmt->SetTextAlignment(f.ha() == Text::CanvasHorizontalAlignment::Center
                              ? DWRITE_TEXT_ALIGNMENT_CENTER
                              : f.ha() == Text::CanvasHorizontalAlignment::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                                                : DWRITE_TEXT_ALIGNMENT_LEADING);
  e.fmt->SetParagraphAlignment(f.va() == Text::CanvasVerticalAlignment::Center
                                   ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER
                                   : f.va() == Text::CanvasVerticalAlignment::Bottom ? DWRITE_PARAGRAPH_ALIGNMENT_FAR
                                                                                     : DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
  e.fmt->SetWordWrapping(f.wrap() == Text::CanvasWordWrapping::Wrap ? DWRITE_WORD_WRAPPING_WRAP
                                                                    : DWRITE_WORD_WRAPPING_NO_WRAP);
  if (f.trimGran() != Text::CanvasTextTrimmingGranularity::None) {
    DWRITE_TRIMMING t{};
    t.granularity = f.trimGran() == Text::CanvasTextTrimmingGranularity::Word ? DWRITE_TRIMMING_GRANULARITY_WORD
                                                                             : DWRITE_TRIMMING_GRANULARITY_CHARACTER;
    t.delimiter = 0;
    t.delimiterCount = 0;
    if (f.trimSign() == Text::CanvasTrimmingSign::Ellipsis) dw->CreateEllipsisTrimmingSign(e.fmt.Get(), &e.sign);
    e.fmt->SetTrimming(&t, e.sign.Get());
  }
  auto res = cache.emplace(key, std::move(e));
  return &res.first->second;
}

// IDWriteTextLayout 缓存：界面大量静态标签每帧重复绘制，CreateTextLayout 是主要重复开销。
// 键包含格式缓存项、文本与布局宽高；布局与 GPU 设备无关，设备重建后仍可复用。
struct LayoutEntry {
  std::wstring text;
  FmtEntry* fmt = nullptr;
  uint32_t widthBits = 0;
  uint32_t heightBits = 0;
  ComPtr<IDWriteTextLayout> layout;
};

IDWriteTextLayout* GetCachedLayout(const winrt::hstring& text, FmtEntry* fe, float width, float height,
                                   IDWriteFactory* dw) {
  static std::unordered_map<uint64_t, std::vector<LayoutEntry>> buckets;
  static size_t entries = 0;
  uint32_t wb = 0, hb = 0;
  std::memcpy(&wb, &width, sizeof(wb));
  std::memcpy(&hb, &height, sizeof(hb));
  uint64_t hash = 1469598103934665603ull;
  auto mix = [&](uint64_t v) {
    hash ^= v;
    hash *= 1099511628211ull;
  };
  mix(reinterpret_cast<uintptr_t>(fe));
  mix((static_cast<uint64_t>(wb) << 32) | hb);
  for (size_t i = 0; i < text.size(); ++i) mix(static_cast<uint16_t>(text.c_str()[i]));
  auto it = buckets.find(hash);
  if (it != buckets.end()) {
    for (const auto& e : it->second) {
      if (e.fmt == fe && e.widthBits == wb && e.heightBits == hb && e.text.size() == text.size() &&
          e.text.compare(0, e.text.size(), text.c_str(), text.size()) == 0) {
        return e.layout.Get();
      }
    }
  }
  ComPtr<IDWriteTextLayout> layout;
  if (FAILED(dw->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), fe->fmt.Get(), width, height,
                                  &layout)) ||
      !layout) {
    return nullptr;
  }
  if (entries >= 4096) {
    buckets.clear();
    entries = 0;
  }
  LayoutEntry e;
  e.text.assign(text.c_str(), text.size());
  e.fmt = fe;
  e.widthBits = wb;
  e.heightBits = hb;
  e.layout = layout;
  IDWriteTextLayout* raw = layout.Get();
  buckets[hash].push_back(std::move(e));
  ++entries;
  return raw;
}

D2D1_CAP_STYLE ToCap(Geometry::CanvasCapStyle c) {
  switch (c) {
    case Geometry::CanvasCapStyle::Square: return D2D1_CAP_STYLE_SQUARE;
    case Geometry::CanvasCapStyle::Round: return D2D1_CAP_STYLE_ROUND;
    case Geometry::CanvasCapStyle::Triangle: return D2D1_CAP_STYLE_TRIANGLE;
    default: return D2D1_CAP_STYLE_FLAT;
  }
}

}  // namespace

namespace winrt::Microsoft::Graphics::Canvas {

// ---------------------------------------------------------------------------
// SessionState / CanvasLayer
// ---------------------------------------------------------------------------
SessionState::~SessionState() {
  if (!active || !dev || !dev->ctx) return;
  ID2D1DeviceContext* ctx = dev->ctx.Get();
  while (clipDepth > 0) {
    ctx->PopAxisAlignedClip();
    --clipDepth;
  }
  ctx->EndDraw();
  ctx->SetTarget(nullptr);
  active = false;
}

void CanvasLayer::Close() {
  if (!st_) return;
  if (st_->clipDepth > 0 && st_->dev && st_->dev->ctx) {
    st_->dev->ctx->PopAxisAlignedClip();
    --st_->clipDepth;
  }
  st_.reset();
}

// ---------------------------------------------------------------------------
// CanvasDrawingSession
// ---------------------------------------------------------------------------
ID2D1DeviceContext* CanvasDrawingSession::Ctx() const {
  return (st_ && st_->dev) ? st_->dev->ctx.Get() : nullptr;
}

CanvasDevice CanvasDrawingSession::Device() const {
  if (!st_ || !st_->dev) return CanvasDevice();
  return CanvasDevice(st_->dev);
}

void CanvasDrawingSession::Close() const {
  if (!st_ || !st_->active) return;
  ID2D1DeviceContext* ctx = Ctx();
  if (ctx) {
    while (st_->clipDepth > 0) {
      ctx->PopAxisAlignedClip();
      --st_->clipDepth;
    }
    st_->endHr = ctx->EndDraw();
    ctx->SetTarget(nullptr);
  }
  st_->active = false;
}

void CanvasDrawingSession::Transform(const winrt::Windows::Foundation::Numerics::float3x2& m) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx) return;
  ctx->SetTransform(D2D1::Matrix3x2F(m.m11, m.m12, m.m21, m.m22, m.m31, m.m32));
}

void CanvasDrawingSession::FillRectangle(float x, float y, float w, float h, winrt::Windows::UI::Color c) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || w <= 0.0f || h <= 0.0f) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->FillRectangle(D2D1::RectF(x, y, x + w, y + h), b);
}

void CanvasDrawingSession::FillRoundedRectangle(float x, float y, float w, float h, float rx, float ry,
                                                winrt::Windows::UI::Color c) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || w <= 0.0f || h <= 0.0f) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), rx, ry), b);
}

void CanvasDrawingSession::FillRoundedRectangle(float x, float y, float w, float h, float rx, float ry,
                                                const Brushes::CanvasLinearGradientBrush& brush) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || w <= 0.0f || h <= 0.0f) return;
  D2D1_GRADIENT_STOP stops[2] = { { 0.0f, ToColorF(brush.color0()) }, { 1.0f, ToColorF(brush.color1()) } };
  ComPtr<ID2D1GradientStopCollection> coll;
  if (FAILED(ctx->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &coll))) return;
  D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES props = D2D1::LinearGradientBrushProperties(
      D2D1::Point2F(brush.start().x, brush.start().y), D2D1::Point2F(brush.end().x, brush.end().y));
  ComPtr<ID2D1LinearGradientBrush> b;
  if (FAILED(ctx->CreateLinearGradientBrush(&props, nullptr, coll.Get(), &b))) return;
  ctx->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), rx, ry), b.Get());
}

void CanvasDrawingSession::DrawRoundedRectangle(float x, float y, float w, float h, float rx, float ry,
                                                winrt::Windows::UI::Color c, float strokeWidth) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || w <= 0.0f || h <= 0.0f) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), rx, ry), b, strokeWidth);
}

void CanvasDrawingSession::DrawRectangle(float x, float y, float w, float h, winrt::Windows::UI::Color c,
                                         float strokeWidth) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || w <= 0.0f || h <= 0.0f) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->DrawRectangle(D2D1::RectF(x, y, x + w, y + h), b, strokeWidth);
}

void CanvasDrawingSession::DrawLine(float x0, float y0, float x1, float y1, winrt::Windows::UI::Color c,
                                    float strokeWidth) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1), b, strokeWidth);
}

void CanvasDrawingSession::DrawCircle(float cx, float cy, float r, winrt::Windows::UI::Color c, float strokeWidth) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || r <= 0.0f) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), b, strokeWidth);
}

void CanvasDrawingSession::FillCircle(float cx, float cy, float r, winrt::Windows::UI::Color c) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || r <= 0.0f) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), b);
}

void CanvasDrawingSession::DrawText(const winrt::hstring& text, float x, float y, float w, float h,
                                    winrt::Windows::UI::Color c, const Text::CanvasTextFormat& fmt) const {
  DrawText(text, winrt::Windows::Foundation::Rect{ x, y, w, h }, c, fmt);
}

void CanvasDrawingSession::DrawText(const winrt::hstring& text, const winrt::Windows::Foundation::Rect& rect,
                                    winrt::Windows::UI::Color c, const Text::CanvasTextFormat& fmt) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || text.size() == 0 || rect.Width <= 0.0f || rect.Height <= 0.0f) return;
  FmtEntry* fe = GetFmt(fmt);
  if (!fe) return;
  IDWriteFactory* dw = DwFactory();
  if (!dw) return;
  IDWriteTextLayout* layout = GetCachedLayout(text, fe, rect.Width, rect.Height, dw);
  if (!layout) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (!b) return;
  ctx->DrawTextLayout(D2D1::Point2F(rect.X, rect.Y), layout, b, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
}

void CanvasDrawingSession::DrawTextLayout(const Text::CanvasTextLayout& layout, float x, float y,
                                          winrt::Windows::UI::Color c) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || !layout.Get()) return;
  DeviceState* ds = st_->dev.get();
  for (const auto& rc : layout.colors()) {
    ID2D1SolidColorBrush* rb = GetBrush(ds, UnpackArgb(rc.second));
    if (!rb) continue;
    DWRITE_TEXT_RANGE range{ static_cast<UINT32>(rc.first.first), static_cast<UINT32>(rc.first.second) };
    layout.Get()->SetDrawingEffect(rb, range);
  }
  ID2D1SolidColorBrush* b = GetBrush(ds, c);
  if (!b) return;
  ctx->DrawTextLayout(D2D1::Point2F(x, y), layout.Get(), b, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
}

void CanvasDrawingSession::DrawImage(const CanvasBitmap& bmp, float x, float y, float w, float h,
                                     float opacity) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || !bmp.Get() || w <= 0.0f || h <= 0.0f) return;
  const D2D1_RECT_F dst = D2D1::RectF(x, y, x + w, y + h);
  ctx->DrawBitmap(bmp.Get(), &dst, opacity, D2D1_INTERPOLATION_MODE_LINEAR, nullptr);
}

CanvasBitmap CreateBitmapFromHicon(const CanvasDevice& device, HICON icon, int size) {
  CanvasBitmap out;
  auto dev = device.state();
  if (!dev || !dev->ctx || !icon || size <= 0) return out;
  ICONINFO ii{};
  if (!GetIconInfo(icon, &ii)) return out;
  BITMAP bm{};
  const bool hasColor = ii.hbmColor && GetObjectW(ii.hbmColor, sizeof(bm), &bm) && bm.bmWidth > 0 && bm.bmHeight > 0;
  if (!hasColor) {
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    return out;
  }
  const int iw = bm.bmWidth, ih = bm.bmHeight;
  BITMAPINFO bi{};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = iw;
  bi.bmiHeader.biHeight = -ih;  // top-down
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  std::vector<uint8_t> px(static_cast<size_t>(iw) * static_cast<size_t>(ih) * 4, 0);
  HDC dc = GetDC(nullptr);
  const int lines = dc ? GetDIBits(dc, ii.hbmColor, 0, static_cast<UINT>(ih), px.data(), &bi, DIB_RGB_COLORS) : 0;
  if (dc) ReleaseDC(nullptr, dc);
  DeleteObject(ii.hbmColor);
  if (ii.hbmMask) DeleteObject(ii.hbmMask);
  if (lines == 0) return out;
  // 无 alpha 通道（老式图标）按全不透明处理
  bool hasAlpha = false;
  for (size_t i = 3; i < px.size(); i += 4) {
    if (px[i] != 0) { hasAlpha = true; break; }
  }
  const uint8_t opaque = hasAlpha ? 0 : 255;
  for (size_t i = 0; i < px.size(); i += 4) {
    const uint32_t a = hasAlpha ? px[i + 3] : opaque;
    px[i + 0] = static_cast<uint8_t>(px[i + 0] * a / 255);
    px[i + 1] = static_cast<uint8_t>(px[i + 1] * a / 255);
    px[i + 2] = static_cast<uint8_t>(px[i + 2] * a / 255);
    px[i + 3] = static_cast<uint8_t>(a);
  }
  // 缩放到 size×size（双线性）
  std::vector<uint8_t> dst(static_cast<size_t>(size) * static_cast<size_t>(size) * 4, 0);
  if (iw == size && ih == size) {
    dst = px;
  } else {
    for (int y = 0; y < size; ++y) {
      const float sy = (static_cast<float>(y) + 0.5f) * static_cast<float>(ih) / static_cast<float>(size) - 0.5f;
      int y0 = static_cast<int>(std::floor(sy));
      const float fy = sy - static_cast<float>(y0);
      int y1 = y0 + 1;
      y0 = std::clamp(y0, 0, ih - 1);
      y1 = std::clamp(y1, 0, ih - 1);
      for (int x = 0; x < size; ++x) {
        const float sx = (static_cast<float>(x) + 0.5f) * static_cast<float>(iw) / static_cast<float>(size) - 0.5f;
        int x0 = static_cast<int>(std::floor(sx));
        const float fx = sx - static_cast<float>(x0);
        int x1 = x0 + 1;
        x0 = std::clamp(x0, 0, iw - 1);
        x1 = std::clamp(x1, 0, iw - 1);
        for (int ch = 0; ch < 4; ++ch) {
          const float v00 = px[(static_cast<size_t>(y0) * iw + x0) * 4 + ch];
          const float v10 = px[(static_cast<size_t>(y0) * iw + x1) * 4 + ch];
          const float v01 = px[(static_cast<size_t>(y1) * iw + x0) * 4 + ch];
          const float v11 = px[(static_cast<size_t>(y1) * iw + x1) * 4 + ch];
          const float v = (v00 * (1 - fx) + v10 * fx) * (1 - fy) + (v01 * (1 - fx) + v11 * fx) * fy;
          dst[(static_cast<size_t>(y) * size + x) * 4 + ch] = static_cast<uint8_t>(std::clamp(v + 0.5f, 0.0f, 255.0f));
        }
      }
    }
  }
  D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
  ComPtr<ID2D1Bitmap> bmp;
  if (FAILED(dev->ctx->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(size), static_cast<UINT32>(size)), dst.data(),
                                    static_cast<UINT32>(size * 4), &props, &bmp)) ||
      !bmp) {
    return out;
  }
  return CanvasBitmap(dev, bmp, size, size);
}

void CanvasDrawingSession::FillGeometry(const Geometry::CanvasGeometry& g, winrt::Windows::UI::Color c) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || !g.Get()) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->FillGeometry(g.Get(), b);
}

void CanvasDrawingSession::DrawGeometry(const Geometry::CanvasGeometry& g, winrt::Windows::UI::Color c,
                                        float strokeWidth) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || !g.Get()) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->DrawGeometry(g.Get(), b, strokeWidth);
}

void CanvasDrawingSession::DrawGeometry(const Geometry::CanvasGeometry& g, winrt::Windows::UI::Color c,
                                        float strokeWidth, const Geometry::CanvasStrokeStyle& style) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || !g.Get()) return;
  ID2D1SolidColorBrush* b = GetBrush(st_->dev.get(), c);
  if (b) ctx->DrawGeometry(g.Get(), b, strokeWidth, style.Get());
}

CanvasLayer CanvasDrawingSession::CreateLayer(float opacity, const winrt::Windows::Foundation::Rect& rect) const {
  ID2D1DeviceContext* ctx = Ctx();
  if (!ctx || !st_) return CanvasLayer();
  // 本工程只用到 opacity=1 的矩形裁剪：与 Win2D 相同，退化为 PushAxisAlignedClip
  (void)opacity;
  ctx->PushAxisAlignedClip(D2D1::RectF(rect.X, rect.Y, rect.X + rect.Width, rect.Y + rect.Height),
                           D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  ++st_->clipDepth;
  return CanvasLayer(st_);
}

// ---------------------------------------------------------------------------
// CanvasSwapChain
// ---------------------------------------------------------------------------
CanvasSwapChain::CanvasSwapChain(std::shared_ptr<DeviceState> dev, cvs_shim::ComPtr<IDXGISwapChain1> sc,
                                 cvs_shim::ComPtr<ID2D1Bitmap1> target)
    : st_(std::move(dev)), sc_(std::move(sc)), target_(std::move(target)) {}

CanvasDrawingSession CanvasSwapChain::CreateDrawingSession(winrt::Windows::UI::Color clearColor) {
  if (!st_ || !st_->ctx || !target_) return CanvasDrawingSession();
  ID2D1DeviceContext* ctx = st_->ctx.Get();
  ctx->SetTarget(target_.Get());
  ctx->SetTransform(D2D1::Matrix3x2F::Identity());
  ctx->BeginDraw();
  ctx->Clear(ToColorF(clearColor));
  auto s = std::make_shared<SessionState>();
  s->dev = st_;
  s->active = true;
  return CanvasDrawingSession(std::move(s));
}

HRESULT CanvasSwapChain::Present() {
  if (!sc_) return E_FAIL;
  return sc_->Present(1, 0);
}

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------
namespace Text {

CanvasTextLayout::CanvasTextLayout(const CanvasDevice& device, const winrt::hstring& text,
                                   const CanvasTextFormat& format, float maxW, float maxH) {
  (void)device;  // DWrite 文本布局与 GPU 设备无关
  FmtEntry* fe = GetFmt(format);
  IDWriteFactory* dw = DwFactory();
  if (!fe || !dw) return;
  ComPtr<IDWriteTextLayout> layout;
  if (FAILED(dw->CreateTextLayout(text.c_str(), text.size(), fe->fmt.Get(), std::max(1.0f, maxW),
                                  std::max(1.0f, maxH), &layout)) ||
      !layout) {
    return;
  }
  layout_ = layout;
}

void CanvasTextLayout::SetFontWeight(int32_t start, int32_t len, winrt::Windows::UI::Text::FontWeight w) {
  if (!layout_ || start < 0 || len <= 0) return;
  DWRITE_TEXT_RANGE range{ static_cast<UINT32>(start), static_cast<UINT32>(len) };
  layout_->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(w.Weight), range);
}

}  // namespace Text

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------
namespace Geometry {

ID2D1StrokeStyle* CanvasStrokeStyle::Get() const {
  if (!style_) {
    ID2D1Factory1* fac = D2dFactory();
    if (!fac) return nullptr;
    D2D1_STROKE_STYLE_PROPERTIES p =
        D2D1::StrokeStyleProperties(ToCap(startCap_), ToCap(endCap_), D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER, 10.0f,
                                    D2D1_DASH_STYLE_SOLID, 0.0f);
    fac->CreateStrokeStyle(p, nullptr, 0, &style_);
  }
  return style_.Get();
}

CanvasGeometry CanvasGeometry::CreatePath(const CanvasPathBuilder& builder) {
  if (!builder.geo_) return CanvasGeometry();
  if (builder.sink_) builder.sink_->Close();
  return CanvasGeometry(builder.geo_);
}

CanvasPathBuilder::CanvasPathBuilder(const CanvasDevice& device) {
  (void)device;  // 路径几何与设备无关（ID2D1Factory 创建）
  ID2D1Factory1* fac = D2dFactory();
  if (!fac) return;
  ComPtr<ID2D1PathGeometry> geo;
  if (FAILED(fac->CreatePathGeometry(&geo)) || !geo) return;
  ComPtr<ID2D1GeometrySink> sink;
  if (FAILED(geo->Open(&sink)) || !sink) return;
  geo_ = geo;
  sink_ = sink;
}

void CanvasPathBuilder::BeginFigure(float x, float y) {
  if (!sink_) return;
  sink_->BeginFigure(D2D1::Point2F(x, y), D2D1_FIGURE_BEGIN_FILLED);
  inFigure_ = true;
}

void CanvasPathBuilder::AddLine(float x, float y) {
  if (!sink_ || !inFigure_) return;
  sink_->AddLine(D2D1::Point2F(x, y));
}

void CanvasPathBuilder::AddArc(winrt::Windows::Foundation::Numerics::float2 endPoint, float radiusX, float radiusY,
                               float rotationAngle, CanvasSweepDirection sweepDirection, CanvasArcSize arcSize) {
  if (!sink_ || !inFigure_) return;
  D2D1_ARC_SEGMENT seg{};
  seg.point = D2D1::Point2F(endPoint.x, endPoint.y);
  seg.size = D2D1::SizeF(radiusX, radiusY);
  seg.rotationAngle = rotationAngle * 180.0f / kPi;  // Win2D: XMConvertToDegrees(rotationAngle)
  seg.sweepDirection =
      (sweepDirection == CanvasSweepDirection::Clockwise) ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
  seg.arcSize = (arcSize == CanvasArcSize::Large) ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;
  sink_->AddArc(seg);
}

// 与 Win2D CanvasPathBuilder::AddArcAroundEllipse 同逻辑：中心点 + 起始角 + 扫角（弧度）
void CanvasPathBuilder::AddArc(winrt::Windows::Foundation::Numerics::float2 centerPoint, float radiusX, float radiusY,
                               float startAngle, float sweepAngle) {
  if (!sink_ || !inFigure_) return;
  const bool isFullCircle = std::fabs(sweepAngle) >= kTwoPi - FLT_EPSILON;
  if (isFullCircle) sweepAngle = (sweepAngle < 0) ? -kPi : kPi;

  const D2D1_POINT_2F startPoint{ centerPoint.x + std::cos(startAngle) * radiusX,
                                  centerPoint.y + std::sin(startAngle) * radiusY };
  const D2D1_POINT_2F endPoint{ centerPoint.x + std::cos(startAngle + sweepAngle) * radiusX,
                                centerPoint.y + std::sin(startAngle + sweepAngle) * radiusY };

  D2D1_ARC_SEGMENT arc{};
  arc.point = endPoint;
  arc.size = D2D1::SizeF(radiusX, radiusY);
  arc.rotationAngle = 0.0f;
  arc.sweepDirection =
      (sweepAngle >= 0.0f) ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
  arc.arcSize = (std::fabs(sweepAngle) > kPi) ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;

  sink_->AddLine(startPoint);
  sink_->AddArc(arc);
  if (isFullCircle) {
    arc.point = startPoint;
    sink_->AddArc(arc);
  }
}

void CanvasPathBuilder::EndFigure(CanvasFigureLoop loop) {
  if (!sink_) return;
  sink_->EndFigure(loop == CanvasFigureLoop::Closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
  inFigure_ = false;
}

}  // namespace Geometry

// ---------------------------------------------------------------------------
// Brushes
// ---------------------------------------------------------------------------
namespace Brushes {

CanvasLinearGradientBrush::CanvasLinearGradientBrush(const CanvasDevice& device, winrt::Windows::UI::Color c0,
                                                     winrt::Windows::UI::Color c1)
    : c0_(c0), c1_(c1) {
  (void)device;
}

}  // namespace Brushes

}  // namespace winrt::Microsoft::Graphics::Canvas

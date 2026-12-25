// Clash Verge Native · 原生 Direct2D / DirectWrite 渲染兼容层
// 提供与 Win2D 同名同形的类型（winrt::Microsoft::Graphics::Canvas::*），让 UI 绘制代码保持不变。
// 实现：D3D11 + ID2D1DeviceContext + IDWriteTextLayout + DirectComposition（见 d2d_shim.cpp / render_host.cpp）。
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <unknwn.h>
#include <windows.h>
#include <d2d1_1.h>
#include <d2d1_2.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// 避免在 winrt::Microsoft 命名空间内被解析到 winrt::Microsoft::WRL
namespace cvn_shim {
template <class T>
using ComPtr = ::Microsoft::WRL::ComPtr<T>;
}  // namespace cvn_shim

namespace winrt {

// --- 基础值类型（字段名/顺序对齐 WinRT 投影，保持聚合初始化写法）---
struct hstring {
  hstring() = default;
  hstring(const wchar_t* s) : s_(s ? s : L"") {}
  hstring(const std::wstring& s) : s_(s) {}
  const wchar_t* c_str() const { return s_.c_str(); }
  const wchar_t* data() const { return s_.c_str(); }
  uint32_t size() const { return static_cast<uint32_t>(s_.size()); }
  const std::wstring& wstr() const { return s_; }

 private:
  std::wstring s_;
};

namespace Windows::UI {
struct Color {
  uint8_t A = 0, R = 0, G = 0, B = 0;
};
}  // namespace Windows::UI

namespace Windows::UI::Text {
struct FontWeight {
  uint16_t Weight = 400;
};
}  // namespace Windows::UI::Text

namespace Windows::Foundation {
struct Rect {
  float X = 0, Y = 0, Width = 0, Height = 0;
};
namespace Numerics {
struct float2 {
  float x = 0, y = 0;
};
struct float3x2 {
  float m11 = 1, m12 = 0, m21 = 0, m22 = 1, m31 = 0, m32 = 0;
};
}  // namespace Numerics
}  // namespace Windows::Foundation

namespace Microsoft::Graphics::Canvas {

// 全局共享的 D2D 工厂：渲染宿主、路径几何、笔划样式必须用同一个工厂实例，
// 否则 EndDraw 会报 D2DERR_WRONG_FACTORY (0x88990012)。
ID2D1Factory1* SharedD2dFactory();

// ---------------------------------------------------------------------------
// 设备状态：D2D 设备 + 设备上下文 + 实色画刷缓存（随设备一起释放）
// ---------------------------------------------------------------------------
struct DeviceState {
  cvn_shim::ComPtr<ID2D1Factory1> factory;
  cvn_shim::ComPtr<ID2D1Device1> device;
  cvn_shim::ComPtr<ID2D1DeviceContext> ctx;
  std::unordered_map<uint32_t, cvn_shim::ComPtr<ID2D1SolidColorBrush>> solidBrushes;
};

class CanvasDevice {
 public:
  CanvasDevice() = default;
  CanvasDevice(std::nullptr_t) {}
  explicit CanvasDevice(std::shared_ptr<DeviceState> st) : st_(std::move(st)) {}
  // 仅文本测量用：DWrite 布局不需要 GPU 设备，返回空设备即可
  static CanvasDevice GetSharedDevice() { return CanvasDevice(); }
  bool operator==(const CanvasDevice& o) const { return st_ == o.st_; }
  bool operator!=(const CanvasDevice& o) const { return st_ != o.st_; }
  explicit operator bool() const { return static_cast<bool>(st_); }
  const std::shared_ptr<DeviceState>& state() const { return st_; }

 private:
  std::shared_ptr<DeviceState> st_;
};

// 位图（用于在自绘界面里画图标）
class CanvasBitmap {
 public:
  CanvasBitmap() = default;
  CanvasBitmap(std::shared_ptr<DeviceState> dev, cvn_shim::ComPtr<ID2D1Bitmap> bmp, int w, int h)
      : dev_(std::move(dev)), bmp_(std::move(bmp)), w_(w), h_(h) {}
  int width() const { return w_; }
  int height() const { return h_; }
  bool valid() const { return static_cast<bool>(bmp_); }
  explicit operator bool() const { return valid(); }
  ID2D1Bitmap* Get() const { return bmp_.Get(); }

 private:
  std::shared_ptr<DeviceState> dev_;
  cvn_shim::ComPtr<ID2D1Bitmap> bmp_;
  int w_ = 0, h_ = 0;
};

// 把 HICON 转成 size×size 的 32bpp 预乘位图
CanvasBitmap CreateBitmapFromHicon(const CanvasDevice& device, HICON icon, int size);

namespace Text {

enum class CanvasHorizontalAlignment { Left = 0, Center = 1, Right = 2 };
enum class CanvasVerticalAlignment { Top = 0, Center = 1, Bottom = 2 };
enum class CanvasWordWrapping { Wrap = 0, NoWrap = 1 };
enum class CanvasTextTrimmingGranularity { None = 0, Character = 1, Word = 2 };
enum class CanvasTrimmingSign { None = 0, Ellipsis = 1 };

class CanvasTextFormat {
 public:
  CanvasTextFormat() = default;
  void FontFamily(const wchar_t* family) { family_ = family ? family : L""; }
  void FontFamily(const std::wstring& family) { family_ = family; }
  void FontSize(float px) { size_ = px; }
  void FontWeight(winrt::Windows::UI::Text::FontWeight w) { weight_ = w.Weight; }
  void HorizontalAlignment(CanvasHorizontalAlignment a) { ha_ = a; }
  void VerticalAlignment(CanvasVerticalAlignment a) { va_ = a; }
  void WordWrapping(CanvasWordWrapping w) { wrap_ = w; }
  void TrimmingGranularity(CanvasTextTrimmingGranularity g) { trimGran_ = g; }
  void TrimmingSign(CanvasTrimmingSign s) { trimSign_ = s; }

  const std::wstring& family() const { return family_; }
  float size() const { return size_; }
  uint16_t weight() const { return weight_; }
  CanvasHorizontalAlignment ha() const { return ha_; }
  CanvasVerticalAlignment va() const { return va_; }
  CanvasWordWrapping wrap() const { return wrap_; }
  CanvasTextTrimmingGranularity trimGran() const { return trimGran_; }
  CanvasTrimmingSign trimSign() const { return trimSign_; }

 private:
  std::wstring family_ = L"Segoe UI";
  float size_ = 12.0f;
  uint16_t weight_ = 400;
  CanvasHorizontalAlignment ha_ = CanvasHorizontalAlignment::Left;
  CanvasVerticalAlignment va_ = CanvasVerticalAlignment::Top;
  CanvasWordWrapping wrap_ = CanvasWordWrapping::Wrap;
  CanvasTextTrimmingGranularity trimGran_ = CanvasTextTrimmingGranularity::None;
  CanvasTrimmingSign trimSign_ = CanvasTrimmingSign::None;
};

class CanvasTextLayout {
 public:
  CanvasTextLayout() = default;
  CanvasTextLayout(const CanvasDevice& device, const winrt::hstring& text, const CanvasTextFormat& format, float maxW,
                   float maxH);
  winrt::Windows::Foundation::Rect LayoutBounds() const;
  void SetColor(int32_t start, int32_t len, winrt::Windows::UI::Color c);
  void SetFontWeight(int32_t start, int32_t len, winrt::Windows::UI::Text::FontWeight w);
  IDWriteTextLayout* Get() const { return layout_.Get(); }
  explicit operator bool() const { return static_cast<bool>(layout_); }
  // 供绘制会话在 DrawTextLayout 时应用分段颜色
  const std::vector<std::pair<std::pair<int32_t, int32_t>, uint32_t>>& colors() const { return colors_; }

 private:
  cvn_shim::ComPtr<IDWriteTextLayout> layout_;
  std::vector<std::pair<std::pair<int32_t, int32_t>, uint32_t>> colors_;
};

}  // namespace Text

namespace Geometry {

enum class CanvasSweepDirection { CounterClockwise = 0, Clockwise = 1 };
enum class CanvasArcSize { Small = 0, Large = 1 };
enum class CanvasFigureLoop { Open = 0, Closed = 1 };
enum class CanvasCapStyle { Flat = 0, Square = 1, Round = 2, Triangle = 3 };

class CanvasStrokeStyle {
 public:
  CanvasStrokeStyle() = default;
  void StartCap(CanvasCapStyle c) {
    startCap_ = c;
    style_.Reset();
  }
  void EndCap(CanvasCapStyle c) {
    endCap_ = c;
    style_.Reset();
  }
  ID2D1StrokeStyle* Get() const;

 private:
  CanvasCapStyle startCap_ = CanvasCapStyle::Flat;
  CanvasCapStyle endCap_ = CanvasCapStyle::Flat;
  mutable cvn_shim::ComPtr<ID2D1StrokeStyle> style_;
};

class CanvasPathBuilder;

class CanvasGeometry {
 public:
  CanvasGeometry() = default;
  explicit CanvasGeometry(cvn_shim::ComPtr<ID2D1Geometry> g) : geo_(std::move(g)) {}
  static CanvasGeometry CreatePath(const CanvasPathBuilder& builder);
  ID2D1Geometry* Get() const { return geo_.Get(); }
  explicit operator bool() const { return static_cast<bool>(geo_); }

 private:
  cvn_shim::ComPtr<ID2D1Geometry> geo_;
};

class CanvasPathBuilder {
 public:
  explicit CanvasPathBuilder(const CanvasDevice& device);
  void BeginFigure(float x, float y);
  void AddLine(float x, float y);
  void AddArc(winrt::Windows::Foundation::Numerics::float2 endPoint, float radiusX, float radiusY,
              float rotationAngle, CanvasSweepDirection sweepDirection, CanvasArcSize arcSize);
  void AddArc(winrt::Windows::Foundation::Numerics::float2 centerPoint, float radiusX, float radiusY,
              float startAngle, float sweepAngle);
  void EndFigure(CanvasFigureLoop loop);

 private:
  friend class CanvasGeometry;
  cvn_shim::ComPtr<ID2D1PathGeometry> geo_;
  mutable cvn_shim::ComPtr<ID2D1GeometrySink> sink_;
  bool inFigure_ = false;
};

}  // namespace Geometry

namespace Brushes {

class CanvasLinearGradientBrush {
 public:
  CanvasLinearGradientBrush() = default;
  CanvasLinearGradientBrush(const CanvasDevice& device, winrt::Windows::UI::Color c0, winrt::Windows::UI::Color c1);
  void StartPoint(winrt::Windows::Foundation::Numerics::float2 p) { start_ = p; }
  void EndPoint(winrt::Windows::Foundation::Numerics::float2 p) { end_ = p; }
  winrt::Windows::UI::Color color0() const { return c0_; }
  winrt::Windows::UI::Color color1() const { return c1_; }
  winrt::Windows::Foundation::Numerics::float2 start() const { return start_; }
  winrt::Windows::Foundation::Numerics::float2 end() const { return end_; }

 private:
  winrt::Windows::UI::Color c0_{}, c1_{};
  winrt::Windows::Foundation::Numerics::float2 start_{ 0.0f, 0.0f };
  winrt::Windows::Foundation::Numerics::float2 end_{ 1.0f, 0.0f };
};

}  // namespace Brushes

// ---------------------------------------------------------------------------
// 绘制会话
// ---------------------------------------------------------------------------
struct SessionState {
  std::shared_ptr<DeviceState> dev;
  bool active = false;
  int clipDepth = 0;
  HRESULT endHr = S_OK;
  ~SessionState();
};

class CanvasLayer {
 public:
  CanvasLayer() = default;
  explicit CanvasLayer(std::shared_ptr<SessionState> st) : st_(std::move(st)) {}
  void Close();

 private:
  std::shared_ptr<SessionState> st_;
};

class CanvasDrawingSession {
 public:
  CanvasDrawingSession() = default;
  explicit CanvasDrawingSession(std::shared_ptr<SessionState> st) : st_(std::move(st)) {}

  CanvasDevice Device() const;
  void Close() const;
  HRESULT EndHr() const { return st_ ? st_->endHr : E_FAIL; }
  bool active() const { return st_ && st_->active; }

  void Transform(const winrt::Windows::Foundation::Numerics::float3x2& m) const;

  void FillRectangle(float x, float y, float w, float h, winrt::Windows::UI::Color c) const;
  void FillRoundedRectangle(float x, float y, float w, float h, float rx, float ry,
                            winrt::Windows::UI::Color c) const;
  void FillRoundedRectangle(float x, float y, float w, float h, float rx, float ry,
                            const Brushes::CanvasLinearGradientBrush& brush) const;
  void DrawRoundedRectangle(float x, float y, float w, float h, float rx, float ry, winrt::Windows::UI::Color c,
                            float strokeWidth = 1.0f) const;
  void DrawRectangle(float x, float y, float w, float h, winrt::Windows::UI::Color c,
                     float strokeWidth = 1.0f) const;
  void DrawLine(float x0, float y0, float x1, float y1, winrt::Windows::UI::Color c,
                float strokeWidth = 1.0f) const;
  void DrawCircle(float cx, float cy, float r, winrt::Windows::UI::Color c, float strokeWidth = 1.0f) const;
  void FillCircle(float cx, float cy, float r, winrt::Windows::UI::Color c) const;
  void DrawText(const winrt::hstring& text, float x, float y, float w, float h, winrt::Windows::UI::Color c,
                const Text::CanvasTextFormat& fmt) const;
  void DrawText(const winrt::hstring& text, const winrt::Windows::Foundation::Rect& rect,
                winrt::Windows::UI::Color c, const Text::CanvasTextFormat& fmt) const;
  void DrawTextLayout(const Text::CanvasTextLayout& layout, float x, float y, winrt::Windows::UI::Color c) const;
  void DrawImage(const CanvasBitmap& bmp, float x, float y, float w, float h, float opacity = 1.0f) const;
  void FillGeometry(const Geometry::CanvasGeometry& g, winrt::Windows::UI::Color c) const;
  void DrawGeometry(const Geometry::CanvasGeometry& g, winrt::Windows::UI::Color c, float strokeWidth) const;
  void DrawGeometry(const Geometry::CanvasGeometry& g, winrt::Windows::UI::Color c, float strokeWidth,
                    const Geometry::CanvasStrokeStyle& style) const;
  CanvasLayer CreateLayer(float opacity, const winrt::Windows::Foundation::Rect& rect) const;

 private:
  ID2D1DeviceContext* Ctx() const;
  std::shared_ptr<SessionState> st_;
};

class CanvasSwapChain {
 public:
  CanvasSwapChain() = default;
  CanvasSwapChain(std::shared_ptr<DeviceState> dev, cvn_shim::ComPtr<IDXGISwapChain1> sc,
                  cvn_shim::ComPtr<ID2D1Bitmap1> target);
  CanvasDrawingSession CreateDrawingSession(winrt::Windows::UI::Color clearColor);
  HRESULT Present();
  explicit operator bool() const { return static_cast<bool>(st_) && static_cast<bool>(target_); }

 private:
  std::shared_ptr<DeviceState> st_;
  cvn_shim::ComPtr<IDXGISwapChain1> sc_;
  cvn_shim::ComPtr<ID2D1Bitmap1> target_;
};

}  // namespace Microsoft::Graphics::Canvas
}  // namespace winrt

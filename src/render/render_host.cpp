// 原生 Direct2D 呈现宿主实现：D3D11 设备 -> 合成交换链 -> DirectComposition -> ID2D1DeviceContext -> 交换链目标位图
#include "render_host.h"
#include "theme.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

using Microsoft::WRL::ComPtr;
using winrt::Microsoft::Graphics::Canvas::CanvasDevice;
using winrt::Microsoft::Graphics::Canvas::CanvasDrawingSession;
using winrt::Microsoft::Graphics::Canvas::CanvasSwapChain;
using winrt::Microsoft::Graphics::Canvas::DeviceState;

namespace cvs {

namespace {

int EnvInt(const wchar_t* name, int fallback) {
  wchar_t buf[16];
  DWORD n = GetEnvironmentVariableW(name, buf, 16);
  if (n == 0 || n >= 16) return fallback;
  wchar_t* end = nullptr;
  long v = wcstol(buf, &end, 10);
  if (end == buf) return fallback;
  return static_cast<int>(v);
}

float EnvFloat(const wchar_t* name, float fallback) {
  wchar_t buf[64];
  DWORD n = GetEnvironmentVariableW(name, buf, 64);
  if (n == 0 || n >= 64) return fallback;
  wchar_t* end = nullptr;
  float v = wcstof(buf, &end);
  if (end == buf || !(v > 0.0f)) return fallback;
  return v;
}

// 与 Python round() 一致：四舍六入五成双
float PyRound(float x) {
  float f = std::floor(x);
  float d = x - f;
  if (d > 0.5f) return f + 1.0f;
  if (d < 0.5f) return f;
  return (static_cast<int>(f) % 2 == 0) ? f : f + 1.0f;
}

std::wstring HrText(const wchar_t* what, HRESULT hr) {
  wchar_t buf[160];
  swprintf_s(buf, L"%s failed hr=0x%08X", what, static_cast<unsigned>(hr));
  return buf;
}

}  // namespace

DpiInfo RenderHost::ComputeDpi(UINT dpi) {
  float sys = dpi ? static_cast<float>(dpi) / 96.0f : 1.0f;
  if (sys < 1.0f) sys = 1.0f;
  float snap = std::max(1.0f, PyRound(sys));
  int roundEnv = EnvInt(L"CVS_ROUND", -1);
  bool rounded = roundEnv >= 0 ? (roundEnv == 1) : ((sys - static_cast<int>(sys)) >= 0.75f);
  float defFont = rounded ? (1.15f * sys / snap) : 1.15f;
  DpiInfo info;
  info.systemScale = sys;
  info.rounded = rounded;
  info.renderScale = rounded ? snap : sys;
  info.fontScale = EnvFloat(L"CVS_FONT_SCALE", defFont * theme::UI_FONT_BOOST);
  return info;
}

bool RenderHost::CreateDevice() {
  D3D_FEATURE_LEVEL fl{};
  HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                 nullptr, 0, D3D11_SDK_VERSION, d3d_.ReleaseAndGetAddressOf(), &fl,
                                 ctx_.ReleaseAndGetAddressOf());
  if (FAILED(hr)) {
    hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                           D3D11_SDK_VERSION, d3d_.ReleaseAndGetAddressOf(), &fl, ctx_.ReleaseAndGetAddressOf());
  }
  if (FAILED(hr)) {
    lastError_ = L"D3D11CreateDevice failed";
    return false;
  }

  ComPtr<IDXGIDevice> dxgiDev;
  if (FAILED(d3d_.As(&dxgiDev))) {
    lastError_ = L"QueryInterface IDXGIDevice failed";
    return false;
  }

  // 用 shim 的全局工厂：路径几何/笔划样式由它创建，混用不同工厂会触发 D2DERR_WRONG_FACTORY
  d2dFactory_ = winrt::Microsoft::Graphics::Canvas::SharedD2dFactory();
  if (!d2dFactory_) {
    lastError_ = L"D2D1CreateFactory failed";
    return false;
  }
  ComPtr<ID2D1Device> d2dDev;
  hr = d2dFactory_->CreateDevice(dxgiDev.Get(), d2dDev.GetAddressOf());
  if (FAILED(hr)) {
    lastError_ = HrText(L"ID2D1Factory1::CreateDevice", hr);
    return false;
  }
  d2dDevice_.Reset();
  if (FAILED(d2dDev.As(&d2dDevice_)) || !d2dDevice_) {
    lastError_ = L"QueryInterface ID2D1Device1 failed";
    return false;
  }
  hr = d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, d2dCtx_.ReleaseAndGetAddressOf());
  if (FAILED(hr) || !d2dCtx_) {
    lastError_ = HrText(L"ID2D1Device1::CreateDeviceContext", hr);
    return false;
  }
  d2dCtx_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  d2dCtx_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

  deviceState_ = std::make_shared<DeviceState>();
  deviceState_->factory = d2dFactory_;
  deviceState_->device = d2dDevice_;
  deviceState_->ctx = d2dCtx_;
  canvasDevice_ = CanvasDevice(deviceState_);
  return true;
}

bool RenderHost::CreateSwapChain() {
  if (!hwnd_ || !d3d_ || pixelW_ == 0 || pixelH_ == 0) return false;
  ComPtr<IDXGIDevice> dxgiDev;
  if (FAILED(d3d_.As(&dxgiDev))) return false;
  ComPtr<IDXGIAdapter> adapter;
  if (FAILED(dxgiDev->GetAdapter(&adapter))) return false;
  ComPtr<IDXGIFactory2> fac;
  if (FAILED(adapter->GetParent(IID_PPV_ARGS(&fac)))) return false;

  DXGI_SWAP_CHAIN_DESC1 sd{};
  sd.Width = pixelW_;
  sd.Height = pixelH_;
  sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  sd.SampleDesc.Count = 1;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.BufferCount = 2;
  sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
  HRESULT hr = fac->CreateSwapChainForComposition(d3d_.Get(), &sd, nullptr, sc_.ReleaseAndGetAddressOf());
  if (FAILED(hr)) {
    lastError_ = HrText(L"CreateSwapChainForComposition", hr);
    return false;
  }

  hr = DCompositionCreateDevice(dxgiDev.Get(), IID_PPV_ARGS(dcomp_.ReleaseAndGetAddressOf()));
  if (FAILED(hr)) {
    lastError_ = HrText(L"DCompositionCreateDevice", hr);
    return false;
  }
  if (FAILED(dcomp_->CreateTargetForHwnd(hwnd_, TRUE, dcompTarget_.ReleaseAndGetAddressOf()))) {
    lastError_ = L"CreateTargetForHwnd failed";
    return false;
  }
  if (FAILED(dcomp_->CreateVisual(dcompVisual_.ReleaseAndGetAddressOf()))) {
    lastError_ = L"CreateVisual failed";
    return false;
  }
  if (FAILED(dcompVisual_->SetContent(sc_.Get()))) {
    lastError_ = L"SetContent failed";
    return false;
  }
  if (FAILED(dcompTarget_->SetRoot(dcompVisual_.Get()))) {
    lastError_ = L"SetRoot failed";
    return false;
  }
  dcomp_->Commit();
  return true;
}

bool RenderHost::CreateTarget() {
  if (!sc_ || !d2dCtx_) return false;
  ComPtr<IDXGISurface> surface;
  HRESULT hr = sc_->GetBuffer(0, IID_PPV_ARGS(&surface));
  if (FAILED(hr) || !surface) {
    lastError_ = HrText(L"IDXGISwapChain::GetBuffer", hr);
    return false;
  }
  const float dpi = 96.0f * dpi_.renderScale;
  D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
      D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
  hr = d2dCtx_->CreateBitmapFromDxgiSurface(surface.Get(), &bp, target_.ReleaseAndGetAddressOf());
  if (FAILED(hr) || !target_) {
    lastError_ = HrText(L"CreateBitmapFromDxgiSurface", hr);
    return false;
  }
  d2dCtx_->SetDpi(dpi, dpi);
  return true;
}

bool RenderHost::WrapSwapChain() {
  if (!sc_ || !deviceState_ || !d2dCtx_) return false;
  if (!target_ && !CreateTarget()) return false;
  canvasSwapChain_ = CanvasSwapChain(deviceState_, sc_, target_);
  logicalW_ = static_cast<float>(pixelW_) / dpi_.renderScale;
  logicalH_ = static_cast<float>(pixelH_) / dpi_.renderScale;
  return true;
}

void RenderHost::ReleaseTarget() {
  canvasSwapChain_ = CanvasSwapChain();
  if (d2dCtx_) d2dCtx_->SetTarget(nullptr);
  target_.Reset();
}

void RenderHost::ReleaseSwapChain() {
  ReleaseTarget();
  if (dcompVisual_) dcompVisual_->SetContent(nullptr);
  dcompTarget_.Reset();
  dcompVisual_.Reset();
  dcomp_.Reset();
  sc_.Reset();
}

void RenderHost::ReleaseDevice() {
  canvasDevice_ = CanvasDevice();
  deviceState_.reset();
  d2dCtx_.Reset();
  d2dDevice_.Reset();
  d2dFactory_.Reset();
  ctx_.Reset();
  d3d_.Reset();
}

bool RenderHost::Init(HWND hwnd) {
  hwnd_ = hwnd;
  UINT dpi = GetDpiForWindow(hwnd_);
  if (!dpi) dpi = 96;
  dpi_ = ComputeDpi(dpi);
  if (!CreateDevice()) return false;
  RECT rc{};
  GetClientRect(hwnd_, &rc);
  pixelW_ = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
  pixelH_ = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));
  if (!CreateSwapChain()) return false;
  return WrapSwapChain();
}

void RenderHost::Shutdown() {
  ReleaseSwapChain();
  ReleaseDevice();
  hwnd_ = nullptr;
}

bool RenderHost::Resize(UINT pixelW, UINT pixelH) {
  if (!sc_ || !d2dCtx_ || pixelW == 0 || pixelH == 0) return false;
  if (pixelW == pixelW_ && pixelH == pixelH_) {
    logicalW_ = static_cast<float>(pixelW_) / dpi_.renderScale;
    logicalH_ = static_cast<float>(pixelH_) / dpi_.renderScale;
    return true;
  }
  // ResizeBuffers 前必须先放掉对后缓冲的全部引用（D2D 目标位图 + 交换链包装）
  ReleaseTarget();
  HRESULT hr = sc_->ResizeBuffers(0, pixelW, pixelH, DXGI_FORMAT_UNKNOWN, 0);
  if (FAILED(hr)) {
    lastError_ = HrText(L"IDXGISwapChain::ResizeBuffers", hr);
    return false;
  }
  pixelW_ = pixelW;
  pixelH_ = pixelH;
  return WrapSwapChain();
}

void RenderHost::SetDpi(UINT dpi) {
  DpiInfo next = ComputeDpi(dpi ? dpi : 96);
  if (next.renderScale == dpi_.renderScale && next.fontScale == dpi_.fontScale) return;
  dpi_ = next;
  if (sc_ && d2dCtx_) {
    // D2D 要求目标位图 DPI 与设备上下文 DPI 一致：按新 DPI 重建目标位图
    ReleaseTarget();
    WrapSwapChain();
  }
}

bool RenderHost::Render(const DrawFn& draw) {
  if (!canvasSwapChain_) return false;
  winrt::Windows::UI::Color clear{ 0, 0, 0, 0 };
  CanvasDrawingSession ds = canvasSwapChain_.CreateDrawingSession(clear);
  if (!ds.active()) {
    lastError_ = L"CreateDrawingSession failed";
    return false;
  }
  if (draw) draw(ds, logicalW_, logicalH_);
  ds.Close();
  const HRESULT hr = ds.EndHr();
  if (FAILED(hr)) {
    lastError_ = HrText(L"ID2D1DeviceContext::EndDraw", hr);
    return false;
  }
  const HRESULT phr = canvasSwapChain_.Present();
  if (FAILED(phr)) {
    lastError_ = HrText(L"IDXGISwapChain::Present", phr);
    return false;
  }
  return true;
}

bool RenderHost::Recreate() {
  ReleaseSwapChain();
  ReleaseDevice();
  if (!CreateDevice()) return false;
  if (!CreateSwapChain()) return false;
  return WrapSwapChain();
}

bool RenderHost::RenderToPixels(const DrawFn& draw, std::vector<uint8_t>* outBgra, UINT* outW, UINT* outH) {
  if (!d2dCtx_ || !deviceState_ || pixelW_ == 0 || pixelH_ == 0) {
    lastError_ = L"RenderToPixels: render host not ready";
    return false;
  }
  const UINT w = pixelW_, h = pixelH_;
  const float dpi = 96.0f * dpi_.renderScale;
  D2D1_BITMAP_PROPERTIES1 tp = D2D1::BitmapProperties1(
      D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
  ComPtr<ID2D1Bitmap1> off;
  HRESULT hr = d2dCtx_->CreateBitmap(D2D1::SizeU(w, h), nullptr, 0, &tp, off.GetAddressOf());
  if (FAILED(hr) || !off) {
    lastError_ = HrText(L"CreateBitmap(offscreen)", hr);
    return false;
  }
  d2dCtx_->SetTarget(off.Get());
  d2dCtx_->SetDpi(dpi, dpi);
  d2dCtx_->SetTransform(D2D1::Matrix3x2F::Identity());
  d2dCtx_->BeginDraw();
  d2dCtx_->Clear(D2D1::ColorF(0, 0, 0, 0));
  auto st = std::make_shared<winrt::Microsoft::Graphics::Canvas::SessionState>();
  st->dev = deviceState_;
  st->active = true;
  CanvasDrawingSession ds(st);
  if (draw) draw(ds, logicalW_, logicalH_);
  ds.Close();
  hr = ds.EndHr();
  bool ok = false;
  if (SUCCEEDED(hr)) {
    D2D1_BITMAP_PROPERTIES1 sp = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
    ComPtr<ID2D1Bitmap1> staging;
    hr = d2dCtx_->CreateBitmap(D2D1::SizeU(w, h), nullptr, 0, &sp, staging.GetAddressOf());
    if (SUCCEEDED(hr) && staging) hr = staging->CopyFromBitmap(nullptr, off.Get(), nullptr);
    if (SUCCEEDED(hr) && staging) {
      D2D1_MAPPED_RECT mr{};
      hr = staging->Map(D2D1_MAP_OPTIONS_READ, &mr);
      if (SUCCEEDED(hr)) {
        outBgra->assign(static_cast<size_t>(w) * h * 4, 0);
        for (UINT y = 0; y < h; ++y) {
          memcpy(outBgra->data() + static_cast<size_t>(y) * w * 4, mr.bits + static_cast<size_t>(y) * mr.pitch,
                 static_cast<size_t>(w) * 4);
        }
        staging->Unmap();
        ok = true;
      }
    }
  }
  if (!ok) lastError_ = HrText(L"offscreen readback", hr);
  if (target_) {
    d2dCtx_->SetTarget(target_.Get());
  } else {
    d2dCtx_->SetTarget(nullptr);
  }
  if (outW) *outW = w;
  if (outH) *outH = h;
  return ok;
}

}  // namespace cvs

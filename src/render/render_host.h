// 原生 Direct2D 呈现宿主：D3D11 设备 -> 合成交换链 -> DirectComposition -> ID2D1DeviceContext
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <unknwn.h>
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <d2d1_1.h>
#include <wrl/client.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "d2d_shim.h"

namespace cvs {

struct DpiInfo {
  float systemScale = 1.0f;  // 实际系统缩放（DPI/96）
  float renderScale = 1.0f;  // 渲染用缩放：ROUND_DPI 时取整数栅格，否则同系统
  float fontScale = 1.15f;   // 字号倍率（对应原版 FONT_SCALE）
  bool rounded = false;      // 是否切到整数栅格（对应原版 ROUND_DPI）
};

class RenderHost {
 public:
  using DrawFn = std::function<void(winrt::Microsoft::Graphics::Canvas::CanvasDrawingSession const& ds,
                                    float logicalW, float logicalH)>;

  bool Init(HWND hwnd);
  void Shutdown();
  bool Resize(UINT pixelW, UINT pixelH);
  void SetDpi(UINT dpi);
  bool Render(const DrawFn& draw);
  bool Recreate();  // 设备丢失后整体重建

  // 离屏渲染同一场景到 BGRA 像素（用于 --selftest：不受窗口遮挡/屏幕捕获影响）。
  bool RenderToPixels(const DrawFn& draw, std::vector<uint8_t>* outBgra, UINT* outW, UINT* outH);

  DpiInfo dpi() const { return dpi_; }
  float logicalW() const { return logicalW_; }
  float logicalH() const { return logicalH_; }
  UINT pixelW() const { return pixelW_; }
  UINT pixelH() const { return pixelH_; }
  HWND hwnd() const { return hwnd_; }
  const std::wstring& lastError() const { return lastError_; }

  static DpiInfo ComputeDpi(UINT dpi);

 private:
  bool CreateDevice();
  bool CreateSwapChain();
  bool CreateTarget();
  bool WrapSwapChain();
  void ReleaseTarget();
  void ReleaseSwapChain();
  void ReleaseDevice();

  HWND hwnd_ = nullptr;
  UINT pixelW_ = 0;
  UINT pixelH_ = 0;
  float logicalW_ = 0.0f;
  float logicalH_ = 0.0f;
  DpiInfo dpi_{};
  std::wstring lastError_;

  Microsoft::WRL::ComPtr<ID3D11Device> d3d_;
  Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx_;
  Microsoft::WRL::ComPtr<IDXGISwapChain1> sc_;
  Microsoft::WRL::ComPtr<IDCompositionDevice> dcomp_;
  Microsoft::WRL::ComPtr<IDCompositionTarget> dcompTarget_;
  Microsoft::WRL::ComPtr<IDCompositionVisual> dcompVisual_;
  Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory_;
  Microsoft::WRL::ComPtr<ID2D1Device1> d2dDevice_;
  Microsoft::WRL::ComPtr<ID2D1DeviceContext> d2dCtx_;
  Microsoft::WRL::ComPtr<ID2D1Bitmap1> target_;
  std::shared_ptr<winrt::Microsoft::Graphics::Canvas::DeviceState> deviceState_;
  winrt::Microsoft::Graphics::Canvas::CanvasDevice canvasDevice_;
  winrt::Microsoft::Graphics::Canvas::CanvasSwapChain canvasSwapChain_;
};

}  // namespace cvs

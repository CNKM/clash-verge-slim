// Clash Verge Native · 页面接口（壳阶段占位；U01 按 D01 规格实现 4 页）
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <unknwn.h>
#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "render/d2d_shim.h"

namespace cvn::ui {

enum class PageId : int { Proxies = 0, Profiles = 1, Settings = 2, Count = 3 };

const wchar_t* PageTitle(PageId id);
const wchar_t* PageSubtitle(PageId id);

struct PageCallbacks {
  std::function<void(PageId)> navigate;
  std::function<void()> invalidate;
};

// 页面绘制环境：ds 指向当前帧绘制会话；x/y/w/h 为内容区（设计坐标）。
struct PageDrawEnv {
  winrt::Microsoft::Graphics::Canvas::CanvasDrawingSession const* ds = nullptr;
  float fontScale = 1.0f;
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

// 被省略号截断的文字区域（窗口设计坐标）；鼠标悬停时由主窗显示完整文本
struct HoverTipRegion {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
  std::wstring text;
};

// 页面基类：壳负责转发鼠标/键盘事件（设计坐标）与导航。
class Page {
 public:
  virtual ~Page() = default;
  virtual PageId id() const = 0;
  // 当前帧被省略号截断的文字区域（后压入的优先）
  virtual const std::vector<HoverTipRegion>& HoverTips() const {
    static const std::vector<HoverTipRegion> kEmpty;
    return kEmpty;
  }
  virtual void Draw(const PageDrawEnv& env) = 0;
  virtual bool OnClick(float /*x*/, float /*y*/) { return false; }
  virtual bool OnMouseMove(float /*x*/, float /*y*/) { return false; }
  virtual bool OnMouseUp(float /*x*/, float /*y*/) { return false; }
  virtual bool OnWheel(float /*delta*/) { return false; }
  virtual bool OnKey(unsigned /*vk*/, wchar_t /*ch*/) { return false; }
  // 悬停在该点是否显示手型光标（可点击区域）
  virtual bool HandAt(float /*x*/, float /*y*/) const { return false; }
  // Ctrl+V 粘贴文本（由主窗从剪贴板取出后传入）
  virtual bool OnPaste(const std::wstring& /*text*/) { return false; }
};

// U01 实现真实页面后，只需替换 CreatePage 的返回（保持接口不变）。
std::unique_ptr<Page> CreatePlaceholderPage(PageId id, PageCallbacks cb);
std::unique_ptr<Page> CreatePage(PageId id, PageCallbacks cb);

}  // namespace cvn::ui

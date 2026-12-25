// Clash Verge Native · 页面占位实现（壳阶段）
#include "pages.h"

#include <algorithm>
#include <utility>

#include "render/theme.h"
#include "ui/pages/pages_common.h"
#include "ui/widgets/ui_widgets.h"

namespace cvn::ui {

namespace {

using winrt::Microsoft::Graphics::Canvas::CanvasDrawingSession;

const wchar_t* kSubtitles[3] = {
    L"代理分组 · 选节点 · 延迟测速",
    L"订阅导入 · 更新 · 切换",
    L"系统代理 · TUN · 端口 · 服务 · 关于",
};

class PlaceholderPage : public Page {
 public:
  PlaceholderPage(PageId id, PageCallbacks cb) : id_(id), cb_(std::move(cb)) {}

  PageId id() const override { return id_; }

  void Draw(const PageDrawEnv& env) override {
    if (!env.ds) return;
    CanvasDrawingSession ds = *env.ds;
    cvn::ui::Draw d(ds, DeviceFromSession(ds), env.fontScale, env.w, env.h);
    d.Text(PageTitle(id_), env.x, env.y, env.w, 32.0f, W(theme::TEXT), d.Px(20), 600, 0, 1);
    d.Text(PageSubtitle(id_), env.x, env.y + 34.0f, env.w, 20.0f, W(theme::MUTED), d.Px(11), 400, 0, 1);

    const float cy = env.y + 70.0f;
    const float ch = std::max(120.0f, env.h - 70.0f);
    d.FillRound(env.x, cy, env.w, ch, 10.0f, W(theme::CARD));
    d.StrokeRound(env.x, cy, env.w, ch, 10.0f, W(theme::BORDER), 1.0f);
    d.Text(L"页面占位", env.x, cy + ch * 0.5f - 30.0f, env.w, 28.0f, W(theme::MUTED), d.Px(15), 600, 2, 2);
    d.Text(L"由 U01 按 D01 规格实现", env.x, cy + ch * 0.5f + 6.0f, env.w, 22.0f, W(theme::DIM), d.Px(11), 400, 2, 2);
  }

 private:
  PageId id_;
  PageCallbacks cb_;
};

}  // namespace

const wchar_t* PageTitle(PageId id) {
  switch (id) {
    case PageId::Proxies: return L"代理";
    case PageId::Profiles: return L"订阅";
    case PageId::Settings: return L"设置";
    default: return L"";
  }
}

const wchar_t* PageSubtitle(PageId id) {
  const int i = static_cast<int>(id);
  return (i >= 0 && i < 3) ? kSubtitles[i] : L"";
}

std::unique_ptr<Page> CreatePlaceholderPage(PageId id, PageCallbacks cb) {
  return std::make_unique<PlaceholderPage>(id, std::move(cb));
}

std::unique_ptr<Page> CreatePage(PageId id, PageCallbacks cb) {
  switch (id) {
    case PageId::Proxies: return CreateProxiesPage(std::move(cb));
    case PageId::Profiles: return CreateProfilesPage(std::move(cb));
    case PageId::Settings: return CreateSettingsPage(std::move(cb));
    default: return CreatePlaceholderPage(id, std::move(cb));
  }
}

}  // namespace cvn::ui

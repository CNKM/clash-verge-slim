// Clash Verge Slim · 代理页（U01，按 D01 规格）
#include <algorithm>
#include <climits>
#include <utility>

#include "core/i18n.h"
#include "ui/pages/pages_common.h"

namespace cvs::ui {

namespace {

using winrt::Microsoft::Graphics::Canvas::CanvasDrawingSession;

std::wstring LowerAscii(std::wstring s) {
  for (auto& c : s) {
    if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
  }
  return s;
}

class ProxiesPage : public Page {
 public:
  explicit ProxiesPage(PageCallbacks cb) : cb_(std::move(cb)) {}

  PageId id() const override { return PageId::Proxies; }
  const std::vector<HoverTipRegion>& HoverTips() const override { return tips_; }

  void Draw(const PageDrawEnv& env) override {
    hits_.clear();
    tips_.clear();
    sb_ = ScrollBarGeom{};
    if (!env.ds) return;
    CanvasDrawingSession ds = *env.ds;
    cvs::ui::Draw d(ds, DeviceFromSession(ds), env.fontScale, env.w, env.h);
    const AppSnapshot s = AppController::Instance().Snapshot();
    const float cw = env.w;
    inPx_ = d.Px(12);
    // 导入/切换订阅后：分组芯片回到第一个分组
    if (s.current_profile_uid != seenProfile_) {
      seenProfile_ = s.current_profile_uid;
      curGroup_.clear();
      listScroll_ = 0.0f;
      chipFirst_ = 0;
    }

    d.Text(i18n::T("proxies.title"), env.x, env.y, 120.0f, 30.0f, W(theme::TEXT), d.Px(20), 600, 0, 2);

    // 右上：搜索框 + 测速当前组
    const RectF btnTest{ env.x + cw - 96.0f, env.y + 2.0f, 96.0f, 30.0f };
    const RectF searchR{ btnTest.x - 8.0f - 200.0f, env.y + 2.0f, 200.0f, 30.0f };
    searchR_ = searchR;
    DrawInputBox(d, searchR, search_, i18n::T("proxies.search_placeholder"), searchFocus_, &searchEd_);
    hits_.push_back({ searchR, 11 });
    const bool groupTesting = !s.testing_group.empty();
    DrawButton(d, btnTest, groupTesting ? i18n::T("proxies.testing") : i18n::T("proxies.test_group"), 1, hover_ == 12,
               !(s.core_state == CoreState::Running) || groupTesting);
    if (!groupTesting) hits_.push_back({ btnTest, 12 });

    const float top = env.y + 42.0f;
    const float viewH = std::max(10.0f, env.h - 42.0f);
    float y = top;

    y += DrawNoticeBar(d, env, s, hits_, y, static_cast<int>(PageId::Proxies));

    if (s.core_state != CoreState::Running) {
      DrawCard(d, env.x, y, cw, 84.0f);
      d.Text(i18n::T("proxies.core_not_running"), env.x + 20.0f, y + 14.0f, cw - 140.0f, 26.0f, W(theme::AMBER), d.Px(13),
             600, 0, 2);
      d.Text(i18n::T("proxies.core_not_running_hint"), env.x + 20.0f, y + 44.0f, cw - 140.0f, 22.0f, W(theme::MUTED),
             d.Px(11), 400, 0, 2);
      const RectF br{ env.x + cw - 16.0f - 96.0f, y + 26.0f, 96.0f, 34.0f };
      DrawButton(d, br, i18n::T("proxies.start_core"), 0, hover_ == 40, false);
      hits_.push_back({ br, 40 });
      return;
    }

    if (s.groups.empty()) {
      DrawCard(d, env.x, y, cw, 120.0f);
      d.Text(i18n::T("proxies.empty_title"), env.x, y + 34.0f, cw, 24.0f, W(theme::MUTED), d.Px(14), 600, 2, 2);
      d.Text(i18n::T("proxies.empty_hint"), env.x, y + 64.0f, cw, 20.0f, W(theme::DIM), d.Px(11), 400, 2, 2);
      return;
    }

    // 当前分组解析
    int gidx = 0;
    for (size_t i = 0; i < s.groups.size(); ++i) {
      if (s.groups[i].name == curGroup_) { gidx = static_cast<int>(i); break; }
    }
    if (curGroup_.empty() || gidx == 0) curGroup_ = s.groups[0].name;
    const GroupView& g = s.groups[gidx];

    // ---- 分组芯片条（整枚显示；箭头按整枚翻页）----
    {
      const int px = d.Px(12);
      const float chipH = 30.0f;
      const int n = static_cast<int>(s.groups.size());
      std::vector<float> widths(static_cast<size_t>(n));
      float total = 0.0f;
      for (int i = 0; i < n; ++i) {
        widths[static_cast<size_t>(i)] = MeasureText(s.groups[static_cast<size_t>(i)].name, px, 600) + 22.0f;
        total += widths[static_cast<size_t>(i)] + 8.0f;
      }
      const bool overflow = total > cw - 8.0f;
      const float arrowW = overflow ? 22.0f : 0.0f;
      const float avail = cw - arrowW * 2.0f;
      if (chipFirst_ > n - 1) chipFirst_ = n - 1;
      if (chipFirst_ < 0) chipFirst_ = 0;
      if (chipFirst_ > gidx) chipFirst_ = gidx;
      auto calcLast = [&](int first) {
        float used = 0.0f;
        int last = first - 1;
        for (int i = first; i < n; ++i) {
          const float wNext = widths[static_cast<size_t>(i)] + (last >= first ? 8.0f : 0.0f);
          if (last >= first && used + wNext > avail + 0.5f) break;
          used += wNext;
          last = i;
        }
        return last;
      };
      int lastVisible = calcLast(chipFirst_);
      if (gidx > lastVisible) {
        chipFirst_ = gidx;
        lastVisible = calcLast(chipFirst_);
      }
      ClipScope clip(env, env.x, y, cw, chipH);
      float cx = env.x + arrowW;
      for (int i = chipFirst_; i <= lastVisible && i < n; ++i) {
        const float chipW = widths[static_cast<size_t>(i)];
        const RectF cr{ cx, y, chipW, chipH };
        const bool on = i == gidx;
        d.FillRound(cr.x, cr.y, cr.w, cr.h, 6.0f, on ? AccentSoftBg() : W(theme::CARD));
        if (!on) d.StrokeRound(cr.x, cr.y, cr.w, cr.h, 6.0f, W(theme::BORDER), 1.0f);
        const std::wstring& gname = s.groups[static_cast<size_t>(i)].name;
        const std::wstring gshown = ElideRight(gname, chipW - 14.0f, px, 600);
        if (gshown != gname) tips_.push_back({ cr.x, cr.y, cr.w, cr.h, gname });
        d.Text(gshown, cr.x, cr.y, cr.w, cr.h, on ? W(theme::ACCENT) : W(theme::MUTED), px, on ? 600 : 400, 2, 2);
        hits_.push_back({ cr, 100 + i });
        cx += chipW + 8.0f;
      }
      if (overflow) {
        const RectF l{ env.x, y, arrowW, chipH };
        const RectF r{ env.x + cw - arrowW, y, arrowW, chipH };
        d.Text(L"‹", l.x, l.y, l.w, l.h, chipFirst_ > 0 ? W(theme::TEXT) : W(theme::DIM), d.Px(16), 400, 2, 2);
        d.Text(L"›", r.x, r.y, r.w, r.h, lastVisible < n - 1 ? W(theme::TEXT) : W(theme::DIM), d.Px(16), 400, 2, 2);
        hits_.push_back({ l, 90 });
        hits_.push_back({ r, 91 });
      }
      y += chipH + 8.0f;
    }

    // ---- 分组信息行 ----
    {
      const std::wstring info = i18n::TF("proxies.info", { g.name, g.type, g.now.empty() ? std::wstring(L"—") : g.now });
      if (ElideRight(info, cw, d.Px(11), 400) != info) tips_.push_back({ env.x, y, cw, 20.0f, info });
      d.Text(ElideRight(info, cw, d.Px(11), 400), env.x, y, cw, 20.0f, W(theme::MUTED), d.Px(11), 400, 0, 2);
      y += 26.0f;
    }

    // ---- 节点列表 ----
    const float listTop = y;
    const float listH = std::max(60.0f, top + viewH - listTop);
    const float rowH = 44.0f;

    // 搜索过滤
    const std::wstring key = LowerAscii(search_);
    std::vector<int> rows;
    for (size_t i = 0; i < g.nodes.size(); ++i) {
      if (key.empty() || LowerAscii(g.nodes[i].name).find(key) != std::wstring::npos) rows.push_back(static_cast<int>(i));
    }
    // 按延迟从低到高排序：已测节点在前（越小越前），超时/未测排最后；同值保持原顺序
    auto delayKey = [&](int ni) {
      auto it = s.delays.find(g.nodes[static_cast<size_t>(ni)].name);
      if (it == s.delays.end()) return INT_MAX;
      if (it->second < 0) return INT_MAX - 1;
      return it->second;
    };
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) { return delayKey(a) < delayKey(b); });
    const float maxScroll = std::max(0.0f, static_cast<float>(rows.size()) * rowH - listH);
    listScroll_ = std::clamp(listScroll_, 0.0f, maxScroll);

    DrawCard(d, env.x, listTop, cw, listH);
    if (rows.empty()) {
      d.Text(i18n::T("proxies.no_match_title"), env.x, listTop + listH * 0.5f - 22.0f, cw, 22.0f, W(theme::MUTED), d.Px(13), 600, 2, 2);
      d.Text(i18n::T("proxies.no_match_hint"), env.x, listTop + listH * 0.5f + 4.0f, cw, 18.0f, W(theme::DIM), d.Px(11), 400, 2, 2);
      return;
    }

    const int px12 = d.Px(12);
    const int px11 = d.Px(11);
    const float listBottom = listTop + listH;
    ClipScope listClip(env, env.x, listTop, cw, listH);
    for (size_t k = 0; k < rows.size(); ++k) {
      const float ry = listTop + static_cast<float>(k) * rowH - listScroll_;
      if (ry + rowH <= listTop || ry >= listBottom) continue;
      const NodeView& n = g.nodes[static_cast<size_t>(rows[k])];
      const int rowId = 200 + rows[k];
      const bool selected = g.selectable && !g.now.empty() && n.name == g.now;
      const bool hover = hover_ == rowId;
      if (selected) d.FillRound(env.x + 4.0f, ry + 3.0f, cw - 8.0f, rowH - 6.0f, 8.0f, AccentSoftBg());
      else if (hover) d.FillRound(env.x + 4.0f, ry + 3.0f, cw - 8.0f, rowH - 6.0f, 8.0f, CardHoverBg());
      if (selected) d.FillRound(env.x + 4.0f, ry + 10.0f, 3.0f, rowH - 20.0f, 1.5f, W(theme::ACCENT));

      // radio dot
      const float cx = env.x + 20.0f, cy = ry + rowH * 0.5f;
      if (selected) {
        d.FillCircle(cx, cy, 6.0f, W(theme::ACCENT));
        d.FillCircle(cx, cy, 2.5f, W(theme::BG));
      } else {
        d.DrawCircle(cx, cy, 5.5f, W(theme::DIM), 1.5f);
      }
      // 名称
      const float nameW = cw - 34.0f - 230.0f;
      const std::wstring nshown = ElideRight(n.name, nameW, px12, selected ? 600 : 400);
      if (nshown != n.name) tips_.push_back({ env.x + 34.0f, ry, nameW, rowH, n.name });
      d.Text(nshown, env.x + 34.0f, ry, nameW, rowH, W(theme::TEXT), px12, selected ? 600 : 400, 0, 2);
      // 类型
      d.Text(n.type, env.x + cw - 226.0f, ry, 64.0f, rowH, W(theme::DIM), px11, 400, 1, 2);
      // 延迟胶囊
      int delay = INT_MIN;
      auto dit = s.delays.find(n.name);
      if (dit != s.delays.end()) delay = dit->second;
      std::wstring dtext = L"—";
      WinColor dcol = W(theme::DIM);
      if (delay == -1) { dtext = i18n::T("proxies.timeout"); dcol = W(theme::RED); }
      else if (delay > 0) {
        dtext = std::to_wstring(delay) + L" ms";
        dcol = delay < 150 ? W(theme::GREEN) : (delay < 400 ? W(theme::AMBER) : W(theme::RED));
      }
      const float pillX = env.x + cw - 156.0f;
      d.FillRound(pillX, ry + 11.0f, 60.0f, 22.0f, 6.0f, Rgb(0x0F141E));
      d.Text(dtext, pillX, ry + 11.0f, 60.0f, 22.0f, dcol, px11, 400, 2, 2);
      // 测速按钮
      const RectF tr{ env.x + cw - 88.0f, ry + 9.0f, 62.0f, 26.0f };
      DrawButton(d, tr, i18n::T("proxies.test"), 3, hover_ == 300 + static_cast<int>(rows[k]), false);
      // 命中区裁剪到列表视口；先入整行、后入测速按钮（后入优先），点测速不再被整行吞掉
      const float hy0 = std::max(ry, listTop);
      const float hy1 = std::min(ry + rowH, listBottom);
      if (hy1 > hy0) hits_.push_back({ RectF{ env.x, hy0, cw, hy1 - hy0 }, rowId });
      const float ty0 = std::max(tr.y, listTop);
      const float ty1 = std::min(tr.y + tr.h, listBottom);
      if (ty1 > ty0) hits_.push_back({ RectF{ tr.x, ty0, tr.w, ty1 - ty0 }, 300 + static_cast<int>(rows[k]) });
    }
    listClip.Close();

    // 滚动条（可拖动）
    sb_ = DrawVScrollbar(d, env.x + cw, listTop, listH, static_cast<float>(rows.size()) * rowH, listScroll_);
    if (sb_.visible) {
      // 轨道命中区优先于行命中：把滚动条热区作为最后入栈的命中
      hits_.push_back({ sb_.track, 95 });
    }
  }

  bool OnClick(float x, float y) override {
    if (sb_.HitTrack(x, y)) {
      sbDrag_ = true;
      sbGrab_ = sb_.HitThumb(x, y) ? (y - sb_.thumb.y) : sb_.thumb.h * 0.5f;
      listScroll_ = std::clamp(sb_.ScrollForY(y, sbGrab_), 0.0f, sb_.maxScroll);
      return true;
    }
    const int id = HitAt(x, y);
    AppController& app = AppController::Instance();
    const AppSnapshot s = app.Snapshot();
    if (id == 11) {
      searchFocus_ = true;
      searchEd_.Reset(InputIndexAt(search_, searchR_, x, inPx_));
      searchEd_.drag = true;
      return true;
    }
    if (id == 12) {
      searchFocus_ = false;
      if (s.core_state == CoreState::Running && s.testing_group.empty()) {
        const int gidx = GroupIndex(s);
        if (gidx >= 0) app.TestGroupDelay(s.groups[static_cast<size_t>(gidx)].name);
      }
      return true;
    }
    if (id == 40) { app.StartCore(); return true; }
    if (id == 90) { if (chipFirst_ > 0) --chipFirst_; return true; }
    if (id == 91) { ++chipFirst_; return true; }
    if (id >= 100 && id < 200) {
      const size_t i = static_cast<size_t>(id - 100);
      if (i < s.groups.size()) { curGroup_ = s.groups[i].name; listScroll_ = 0.0f; }
      return true;
    }
    if (id >= 300 && id < 400) {
      const int gidx = GroupIndex(s);
      if (gidx >= 0) {
        const GroupView& g = s.groups[static_cast<size_t>(gidx)];
        const size_t ni = static_cast<size_t>(id - 300);
        if (ni < g.nodes.size()) app.TestDelay(g.nodes[ni].name);
      }
      return true;
    }
    if (id >= 200 && id < 300) {
      const int gidx = GroupIndex(s);
      if (gidx >= 0) {
        const GroupView& g = s.groups[static_cast<size_t>(gidx)];
        const size_t ni = static_cast<size_t>(id - 200);
        if (ni < g.nodes.size()) {
          if (!g.selectable) {
            app.Notify(2, i18n::T("proxies.auto_group_locked"));
          } else {
            app.SelectProxy(g.name, g.nodes[ni].name);
          }
        }
      }
      return true;
    }
    if (id >= 900000) { app.DismissNotice(id - 900000); return true; }
    searchFocus_ = false;
    return false;
  }

  bool OnMouseMove(float x, float y) override {
    if (searchFocus_ && searchEd_.drag) {
      searchEd_.caret = InputIndexAt(search_, searchR_, x, inPx_);
      return true;
    }
    if (sbDrag_) {
      const float before = listScroll_;
      listScroll_ = std::clamp(sb_.ScrollForY(y, sbGrab_), 0.0f, sb_.maxScroll);
      return listScroll_ != before;
    }
    const int h = HitAt(x, y);
    if (h != hover_) { hover_ = h; return true; }
    return false;
  }

  bool OnMouseUp(float /*x*/, float /*y*/) override {
    if (searchEd_.drag) { searchEd_.drag = false; return true; }
    if (sbDrag_) { sbDrag_ = false; return true; }
    return false;
  }

  // 节点整行（200..299）与单节点测速按钮（300..399）悬停时显示手型光标
  bool HandAt(float x, float y) const override {
    const int id = HitAt(x, y);
    return id >= 200 && id < 400;
  }

  bool OnWheel(float delta) override {
    const float before = listScroll_;
    listScroll_ -= delta / 120.0f * 60.0f;
    if (listScroll_ < 0.0f) listScroll_ = 0.0f;
    if (sb_.visible && listScroll_ > sb_.maxScroll) listScroll_ = sb_.maxScroll;
    return listScroll_ != before;
  }

  bool OnPaste(const std::wstring& text) override {
    if (!searchFocus_) return false;
    return InputEditPaste(searchEd_, search_, text, nullptr, 0);
  }

  bool OnKey(unsigned vk, wchar_t ch) override {
    if (!searchFocus_) return false;
    if (vk == VK_ESCAPE) {
      search_.clear();
      searchEd_.Reset(0);
      searchFocus_ = false;
      return true;
    }
    if (vk == VK_RETURN) { searchFocus_ = false; return true; }
    return InputEditKey(searchEd_, search_, vk, ch, inPx_, nullptr, 0);
  }

 private:
  int GroupIndex(const AppSnapshot& s) const {
    for (size_t i = 0; i < s.groups.size(); ++i) {
      if (s.groups[i].name == curGroup_) return static_cast<int>(i);
    }
    return s.groups.empty() ? -1 : 0;
  }
  int HitAt(float x, float y) const {
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
      if (it->contains(x, y)) return it->id;
    }
    return 0;
  }
  PageCallbacks cb_;
  std::vector<Hit> hits_;
  std::vector<HoverTipRegion> tips_;
  int hover_ = 0;
  std::wstring curGroup_;
  std::wstring seenProfile_;
  std::wstring search_;
  bool searchFocus_ = false;
  InputEdit searchEd_;  // 搜索框光标与选区
  RectF searchR_{};
  int inPx_ = 12;       // 输入框字号（与 DrawInputBox 的 d.Px(12) 一致）
  int chipFirst_ = 0;
  float listScroll_ = 0.0f;
  ScrollBarGeom sb_;
  bool sbDrag_ = false;
  float sbGrab_ = 0.0f;
};

}  // namespace

std::unique_ptr<Page> CreateProxiesPage(PageCallbacks cb) { return std::make_unique<ProxiesPage>(std::move(cb)); }

}  // namespace cvs::ui

// Clash Verge Slim · 订阅页（U01，按 D01 规格）
#include "core/i18n.h"
#include "ui/pages/pages_common.h"

#include <commdlg.h>

#include <algorithm>
#include <utility>

namespace cvs::ui {

namespace {

using winrt::Microsoft::Graphics::Canvas::CanvasDrawingSession;

class ProfilesPage : public Page {
 public:
  explicit ProfilesPage(PageCallbacks cb) : cb_(std::move(cb)) {}

  PageId id() const override { return PageId::Profiles; }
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

    d.Text(i18n::T("profiles.title"), env.x, env.y, 120.0f, 30.0f, W(theme::TEXT), d.Px(20), 600, 0, 2);
    const std::wstring fromUrl = i18n::T("profiles.from_url");
    const std::wstring fromFile = i18n::T("profiles.from_file");
    const float wUrl = FitButtonW(d, fromUrl, 600, 104.0f);
    const float wFile = FitButtonW(d, fromFile, 400, 96.0f);
    const RectF btnUrl{ env.x + cw - wUrl, env.y + 2.0f, wUrl, 30.0f };
    const RectF btnFile{ btnUrl.x - 8.0f - wFile, env.y + 2.0f, wFile, 30.0f };
    DrawButton(d, btnUrl, fromUrl, 0, hover_ == 10, false);
    DrawButton(d, btnFile, fromFile, 1, hover_ == 11, false);
    hits_.push_back({ btnUrl, 10 });
    hits_.push_back({ btnFile, 11 });

    const float top = env.y + 42.0f;
    const float viewH = std::max(10.0f, env.h - 42.0f);
    float y = top - scroll_;

    ClipScope clip(env, env.x, top, env.w, viewH);

    y += DrawNoticeBar(d, env, s, hits_, y, static_cast<int>(PageId::Profiles));

    if (urlCardOpen_) {
      const float h = 112.0f;
      DrawCard(d, env.x, y, cw, h, true);
      d.Text(i18n::T("profiles.url_label"), env.x + 16.0f, y + 10.0f, 120.0f, 18.0f, W(theme::MUTED), d.Px(11), 400, 0, 2);
      const RectF ir{ env.x + 16.0f, y + 30.0f, cw - 32.0f, 34.0f };
      urlR_ = ir;
      DrawInputBox(d, ir, urlText_, L"https://example.com/subscribe", urlFocus_, &urlEd_);
      hits_.push_back({ ir, 12 });
      d.Text(i18n::T("profiles.url_hint"), env.x + 16.0f, y + 68.0f, cw - 200.0f, 18.0f,
             W(theme::DIM), d.Px(10), 400, 0, 2);
      const std::wstring urlOk = i18n::T("profiles.import_update");
      const std::wstring urlCancel = i18n::T("common.cancel");
      const float urlOkW = FitButtonW(d, urlOk, 600, 104.0f);
      const float urlCancelW = FitButtonW(d, urlCancel, 400, 72.0f);
      const RectF okR{ env.x + cw - 16.0f - urlOkW, y + 70.0f, urlOkW, 30.0f };
      const RectF cancelR{ okR.x - 8.0f - urlCancelW, okR.y, urlCancelW, 30.0f };
      DrawButton(d, cancelR, urlCancel, 1, hover_ == 13, false);
      DrawButton(d, okR, urlOk, 0, hover_ == 14, urlText_.empty());
      hits_.push_back({ cancelR, 13 });
      hits_.push_back({ okR, 14 });
      y += h + 12.0f;
    }

    if (s.profiles.empty()) {
      const float h = 130.0f;
      DrawCard(d, env.x, y, cw, h);
      d.Text(i18n::T("profiles.empty_title"), env.x, y + 40.0f, cw, 24.0f, W(theme::MUTED), d.Px(14), 600, 2, 2);
      d.Text(i18n::T("profiles.empty_hint"), env.x, y + 70.0f, cw, 20.0f, W(theme::DIM), d.Px(11), 400, 2, 2);
      y += h + 12.0f;
    } else {
      for (size_t i = 0; i < s.profiles.size(); ++i) {
        const ProfileView& p = s.profiles[i];
        const float h = 64.0f;
        DrawCard(d, env.x, y, cw, h, p.is_current);
        // 名称 + 胶囊
        float nx = env.x + 16.0f;
        const float nameMax = cw - 16.0f - 320.0f;
        const std::wstring fullName = p.name.empty() ? p.uid : p.name;
        const std::wstring nameShown = ElideRight(fullName, nameMax, d.Px(13), 600);
        if (nameShown != fullName) tips_.push_back({ nx, y + 8.0f, nameMax, 22.0f, fullName });
        d.Text(nameShown, nx, y + 8.0f, nameMax, 22.0f, W(theme::TEXT), d.Px(13), 600, 0, 2);
        nx += MeasureText(nameShown, d.Px(13), 600) + 8.0f;
        if (p.is_current) {
          float pw = 0.0f;
          DrawPill(d, nx, y + 9.0f, i18n::T("profiles.badge_current"), W(theme::ACCENT), AccentSoftBg(), &pw);
          nx += pw + 6.0f;
        }
        {
          float pw = 0.0f;
          DrawPill(d, nx, y + 9.0f, p.type == L"local" ? i18n::T("profiles.badge_local") : i18n::T("profiles.badge_remote"), W(theme::MUTED), Rgb(0x1B2434), &pw);
          nx += pw + 6.0f;
        }
        if (p.type != L"local") {
          float pw = 0.0f;
          const bool autoOn = p.allow_auto_update && p.update_interval_minutes > 0;
          const std::wstring t =
              autoOn ? i18n::TF("profiles.auto_update_on", { std::to_wstring(std::max(1, p.update_interval_minutes)) }) : i18n::T("profiles.auto_update_off");
          DrawPill(d, nx, y + 9.0f, t, autoOn ? W(theme::MUTED) : W(theme::DIM), Rgb(0x1B2434), &pw);
          nx += pw + 6.0f;
        }
        // 副文本
        std::wstring sub = (p.type == L"local" ? i18n::T("profiles.imported_at") : i18n::T("profiles.updated_at")) + FmtTime(p.updated);
        sub += L" · " + FmtUsedTotal(p);
        bool expired = false;
        if (p.has_extra && p.extra.expire > 0) {
          const long long nowSec = static_cast<long long>(::time(nullptr));
          expired = static_cast<long long>(p.extra.expire) < nowSec;
          sub += expired ? i18n::TF("profiles.expired_at", { FmtTime(p.extra.expire, true) })
                         : i18n::TF("profiles.expire_at", { FmtTime(p.extra.expire, true) });
        } else {
          sub += i18n::T("profiles.expire_none");
        }
        // 右侧按钮宽度按文字实测（英文 Delete / Set current / Updating 等不溢出），副文本让出按钮区
        const std::wstring delLbl = i18n::T("profiles.delete");
        const std::wstring editLbl = i18n::T("profiles.edit");
        const std::wstring setLbl = i18n::T("profiles.set_current");
        const std::wstring updLbl = p.updating ? i18n::T("profiles.updating") : i18n::T("profiles.update");
        const float delW = FitButtonW(d, delLbl, 400, 56.0f);
        const float editW = FitButtonW(d, editLbl, 400, 56.0f);
        const float setW = FitButtonW(d, setLbl, 400, 80.0f);
        const float updW = FitButtonW(d, updLbl, 400, 64.0f);
        float btnTotal = delW + 8.0f + editW + 8.0f;
        if (!p.is_current) btnTotal += setW + 8.0f;
        if (p.type != L"local") btnTotal += updW + 8.0f;
        const float subW = std::max(60.0f, cw - 32.0f - (btnTotal + 12.0f));
        if (ElideRight(sub, subW, d.Px(11), 400) != sub) tips_.push_back({ env.x + 16.0f, y + 36.0f, subW, 18.0f, sub });
        d.Text(ElideRight(sub, subW, d.Px(11), 400), env.x + 16.0f, y + 36.0f, subW, 18.0f,
               expired ? W(theme::RED) : W(theme::DIM), d.Px(11), 400, 0, 2);

        // 右侧按钮：更新 / 设为当前 / 编辑 / 删除
        // 命中 id 分段：200+i 更新、230+i 设为当前、260+i 删除、290+i 编辑（每段 30，最多 30 个订阅）
        float bx = env.x + cw - 16.0f;
        const RectF delR{ bx - delW, y + 18.0f, delW, 28.0f };
        bx -= delW + 8.0f;
        DrawButton(d, delR, delLbl, 2, hover_ == 260 + static_cast<int>(i), false);
        hits_.push_back({ delR, 260 + static_cast<int>(i) });
        const RectF editR{ bx - editW, y + 18.0f, editW, 28.0f };
        bx -= editW + 8.0f;
        DrawButton(d, editR, editLbl, 1, hover_ == 290 + static_cast<int>(i), false);
        hits_.push_back({ editR, 290 + static_cast<int>(i) });
        if (!p.is_current) {
          const RectF setR{ bx - setW, y + 18.0f, setW, 28.0f };
          bx -= setW + 8.0f;
          DrawButton(d, setR, setLbl, 1, hover_ == 230 + static_cast<int>(i), false);
          hits_.push_back({ setR, 230 + static_cast<int>(i) });
        }
        if (p.type != L"local") {
          const RectF updR{ bx - updW, y + 18.0f, updW, 28.0f };
          DrawButton(d, updR, updLbl, 1, hover_ == 200 + static_cast<int>(i), p.updating);
          hits_.push_back({ updR, 200 + static_cast<int>(i) });
        }
        y += h + 12.0f;
      }
    }

    clip.Close();
    const float contentH = (y + scroll_) - top;
    maxScroll_ = std::max(0.0f, contentH - viewH);
    scroll_ = std::clamp(scroll_, 0.0f, maxScroll_);
    sb_ = DrawVScrollbar(d, env.x + env.w, top, viewH, contentH, scroll_);

    if (!confirmUid_.empty()) {
      std::wstring name = confirmUid_;
      for (const auto& p : s.profiles) {
        if (p.uid == confirmUid_) name = p.name;
      }
      DrawModal(d, env, i18n::T("profiles.delete_title"), i18n::TF("profiles.delete_confirm", { name }), i18n::T("common.cancel"), i18n::T("profiles.delete"), true, hits_, 30, 31);
    }

    if (!editUid_.empty()) DrawEditor(d, env);
  }

  bool OnClick(float x, float y) override {
    const int id = HitAt(x, y);
    AppController& app = AppController::Instance();
    if (!editUid_.empty()) {
      EditorClick(id, x, y);
      return true;  // 模态期间吞掉其它点击
    }
    if (!confirmUid_.empty()) {
      if (id == 30) { confirmUid_.clear(); return true; }
      if (id == 31) {
        app.RemoveProfile(confirmUid_);
        confirmUid_.clear();
        return true;
      }
      return true;  // 模态期间吞掉其它点击
    }
    if (sb_.HitTrack(x, y)) {
      sbDrag_ = true;
      sbGrab_ = sb_.HitThumb(x, y) ? (y - sb_.thumb.y) : sb_.thumb.h * 0.5f;
      scroll_ = std::clamp(sb_.ScrollForY(y, sbGrab_), 0.0f, sb_.maxScroll);
      return true;
    }
    if (id == 10) {
      urlCardOpen_ = !urlCardOpen_;
      urlFocus_ = urlCardOpen_;
      urlEd_.Reset(static_cast<int>(urlText_.size()));
      return true;
    }
    if (id == 11) { PickFile(); return true; }
    if (id == 12) {
      urlFocus_ = true;
      urlEd_.Reset(InputIndexAt(urlText_, urlR_, x, inPx_));
      urlEd_.drag = true;
      return true;
    }
    if (id == 13) { urlCardOpen_ = false; urlFocus_ = false; return true; }
    if (id == 14) { SubmitUrl(); return true; }
    const AppSnapshot s = app.Snapshot();
    if (id >= 200 && id < 300) {
      const int kind = (id - 200) / 30;  // 0 更新 / 1 设为当前 / 2 删除 / 3 编辑
      const size_t i = static_cast<size_t>((id - 200) % 30);
      if (i < s.profiles.size()) {
        const std::wstring uid = s.profiles[i].uid;
        if (kind == 0) app.UpdateProfile(uid);
        else if (kind == 1) app.SetCurrentProfile(uid);
        else if (kind == 2) confirmUid_ = uid;
        else OpenEditor(s.profiles[i]);
      }
      return true;
    }
    if (id >= 900000) { app.DismissNotice(id - 900000); return true; }
    urlFocus_ = false;
    return false;
  }

  bool OnMouseMove(float x, float y) override {
    if (editEd_.drag && editField_ >= 1 && editField_ <= 3) {
      const std::wstring& buf = (editField_ == 1) ? editName_ : (editField_ == 2 ? editUrl_ : editInterval_);
      const RectF& rr = (editField_ == 1) ? editNameR_ : (editField_ == 2 ? editUrlR_ : editIntR_);
      editEd_.caret = InputIndexAt(buf, rr, x, inPx_);
      return true;
    }
    if (urlEd_.drag && urlFocus_) {
      urlEd_.caret = InputIndexAt(urlText_, urlR_, x, inPx_);
      return true;
    }
    if (sbDrag_) {
      const float before = scroll_;
      scroll_ = std::clamp(sb_.ScrollForY(y, sbGrab_), 0.0f, sb_.maxScroll);
      return scroll_ != before;
    }
    const int h = HitAt(x, y);
    if (h != hover_) { hover_ = h; return true; }
    return false;
  }

  bool OnMouseUp(float /*x*/, float /*y*/) override {
    if (editEd_.drag || urlEd_.drag) {
      editEd_.drag = false;
      urlEd_.drag = false;
      return true;
    }
    if (sbDrag_) { sbDrag_ = false; return true; }
    return false;
  }

  bool OnWheel(float delta) override {
    if (!editUid_.empty()) return true;  // 模态期间吞掉滚轮
    if (maxScroll_ <= 0.0f) return false;
    const float before = scroll_;
    scroll_ = std::clamp(scroll_ - delta / 120.0f * 60.0f, 0.0f, maxScroll_);
    return scroll_ != before;
  }

  bool OnPaste(const std::wstring& text) override {
    if (editUid_.empty()) {
      if (!urlFocus_) return false;
      return InputEditPaste(urlEd_, urlText_, text, nullptr, 0);
    }
    std::wstring* buf = (editField_ == 1) ? &editName_ : (editField_ == 2 ? &editUrl_ : &editInterval_);
    if (editField_ == 3) {
      return InputEditPaste(editEd_, *buf, text, [](wchar_t c) { return c >= L'0' && c <= L'9'; }, 5);
    }
    return InputEditPaste(editEd_, *buf, text, nullptr, 0);
  }

  bool OnKey(unsigned vk, wchar_t ch) override {
    if (!editUid_.empty()) {
      if (vk == VK_ESCAPE) { CloseEditor(); return true; }
      return EditorKey(vk, ch);
    }
    if (!urlFocus_) return false;
    if (vk == VK_ESCAPE) { urlFocus_ = false; urlCardOpen_ = false; return true; }
    if (vk == VK_RETURN) { SubmitUrl(); return true; }
    return InputEditKey(urlEd_, urlText_, vk, ch, inPx_, nullptr, 0);
  }

 private:
  // ===================== 订阅编辑模态（名称 / URL / 自动更新间隔） =====================
  void OpenEditor(const ProfileView& p) {
    editUid_ = p.uid;
    editName_ = p.name;
    editUrl_ = p.url;
    editRemote_ = (p.type != L"local");
    int minutes = 0;
    if (p.allow_auto_update && p.update_interval_minutes > 0) {
      minutes = p.update_interval_minutes;
      if (minutes < 1) minutes = 1;
    }
    editInterval_ = std::to_wstring(minutes);
    editField_ = 1;
    editEd_.Reset(static_cast<int>(editName_.size()));
    editErr_.clear();
    confirmUid_.clear();
  }

  void CloseEditor() {
    editUid_.clear();
    editField_ = 0;
    editErr_.clear();
  }

  void SaveEditor() {
    if (editUid_.empty()) return;
    int minutes = 0;
    for (wchar_t c : editInterval_) {
      if (c >= L'0' && c <= L'9') minutes = std::min(99999, minutes * 10 + static_cast<int>(c - L'0'));
    }
    if (editInterval_.empty()) minutes = 0;
    AppController& app = AppController::Instance();
    std::wstring name = editName_;
    if (name.empty() && editRemote_) name = HostOf(editUrl_);
    app.UpdateProfileMeta(editUid_, name, editRemote_ ? editUrl_ : L"", minutes);
    CloseEditor();
  }

  // URL 域名（去 scheme / 路径 / 端口 / userinfo），名称为空时兜底
  static std::wstring HostOf(const std::wstring& url) {
    std::wstring u = url;
    const size_t scheme = u.find(L"://");
    if (scheme != std::wstring::npos) u = u.substr(scheme + 3);
    const size_t end = u.find_first_of(L"/?#");
    if (end != std::wstring::npos) u = u.substr(0, end);
    const size_t at = u.rfind(L'@');
    if (at != std::wstring::npos) u = u.substr(at + 1);
    if (!u.empty() && u.front() == L'[') {
      const size_t rb = u.find(L']');
      if (rb != std::wstring::npos) return u.substr(0, rb + 1);
    }
    const size_t colon = u.find(L':');
    if (colon != std::wstring::npos) u = u.substr(0, colon);
    return u;
  }

  void EditorClick(int id, float x, float y) {
    (void)y;
    if (id == 50) {
      editField_ = 1;
      editEd_.Reset(InputIndexAt(editName_, editNameR_, x, inPx_));
      editEd_.drag = true;
      return;
    }
    if (id == 51) {
      editField_ = 2;
      editEd_.Reset(InputIndexAt(editUrl_, editUrlR_, x, inPx_));
      editEd_.drag = true;
      return;
    }
    if (id == 52) {
      editField_ = 3;
      editEd_.Reset(InputIndexAt(editInterval_, editIntR_, x, inPx_));
      editEd_.drag = true;
      return;
    }
    if (id == 53) { SaveEditor(); return; }
    if (id == 54) { CloseEditor(); return; }
  }

  bool EditorKey(unsigned vk, wchar_t ch) {
    std::wstring* buf = (editField_ == 1) ? &editName_ : (editField_ == 2 ? &editUrl_ : &editInterval_);
    if (vk == VK_RETURN) { SaveEditor(); return true; }
    if (vk == VK_TAB) {
      if (editField_ == 1) editField_ = editRemote_ ? 2 : 3;
      else if (editField_ == 2) editField_ = 3;
      else editField_ = 1;
      const std::wstring& nbuf = (editField_ == 1) ? editName_ : (editField_ == 2 ? editUrl_ : editInterval_);
      editEd_.Reset(static_cast<int>(nbuf.size()));
      return true;
    }
    if (editField_ == 3) {
      InputEditKey(editEd_, *buf, vk, ch, inPx_, [](wchar_t c) { return c >= L'0' && c <= L'9'; }, 5);
      return true;
    }
    InputEditKey(editEd_, *buf, vk, ch, inPx_, nullptr, 0);
    return true;  // 模态期间吞掉其它按键
  }

  void DrawEditor(cvs::ui::Draw& d, const PageDrawEnv& env) {
    const float cw = env.w;
    d.FillRect(env.x - 22.0f, env.y - 18.0f, cw + 44.0f, env.h + 36.0f, Rgb(0x000000, 0.55f));
    const float mw = std::min(cw - 40.0f, 560.0f);
    const float mh = std::min(env.h - 20.0f, 210.0f);
    const float mx = env.x + (cw - mw) * 0.5f;
    const float my = env.y + (env.h - mh) * 0.5f;
    d.FillRound(mx, my, mw, mh, 12.0f, Rgb(0x131A28));
    d.StrokeRound(mx, my, mw, mh, 12.0f, Rgb(0x2E3A4F), 1.0f);
    d.Text(i18n::T("profiles.edit_title"), mx + 18.0f, my + 10.0f, 200.0f, 24.0f, W(theme::TEXT), d.Px(14), 600, 0, 2);
    d.Text(i18n::T("profiles.edit_hint"), mx + 18.0f, my + 10.0f, mw - 36.0f, 24.0f, W(theme::DIM), d.Px(10), 400, 1, 2);

    const int px11 = d.Px(11);
    float y = my + 42.0f;
    // 名称
    d.Text(i18n::T("profiles.name_label"), mx + 18.0f, y, 60.0f, 30.0f, W(theme::MUTED), px11, 400, 0, 2);
    const RectF nameR{ mx + 78.0f, y + 1.0f, mw - 78.0f - 18.0f, 28.0f };
    editNameR_ = nameR;
    DrawInputBox(d, nameR, editName_, i18n::T("profiles.name_placeholder"), editField_ == 1, &editEd_);
    hits_.push_back({ nameR, 50 });
    y += 36.0f;
    // URL（仅远程订阅可编辑）
    d.Text(L"URL", mx + 18.0f, y, 60.0f, 30.0f, W(theme::MUTED), px11, 400, 0, 2);
    const RectF urlR{ mx + 78.0f, y + 1.0f, mw - 78.0f - 18.0f, 28.0f };
    if (editRemote_) {
      editUrlR_ = urlR;
      DrawInputBox(d, urlR, editUrl_, L"https://example.com/subscribe", editField_ == 2, &editEd_);
      hits_.push_back({ urlR, 51 });
    } else {
      DrawInputBox(d, urlR, i18n::T("profiles.no_url_local"), L"", false);
    }
    y += 36.0f;
    // 自动更新间隔（分钟，0 = 关闭）
    d.Text(i18n::T("profiles.auto_update_label"), mx + 18.0f, y, 60.0f, 30.0f, W(theme::MUTED), px11, 400, 0, 2);
    const float intW = 72.0f;
    const RectF intR{ mx + 78.0f, y + 1.0f, intW, 28.0f };
    if (editRemote_) {
      editIntR_ = intR;
      DrawInputBox(d, intR, editInterval_, L"1440", editField_ == 3, &editEd_);
      hits_.push_back({ intR, 52 });
      d.Text(i18n::T("profiles.auto_update_hint"), intR.right() + 10.0f, y,
             mw - 78.0f - 18.0f - intW - 10.0f, 30.0f, W(theme::DIM), px11, 400, 0, 2);
    } else {
      d.Text(i18n::T("profiles.local_no_auto"), mx + 78.0f, y, mw - 96.0f, 30.0f, W(theme::DIM), px11, 400, 0, 2);
    }
    // 底部按钮
    const float btnH = 30.0f;
    const float by = my + mh - 12.0f - btnH;
    const std::wstring saveLbl = i18n::T("profiles.save");
    const std::wstring cancelLbl = i18n::T("common.cancel");
    const float saveW = FitButtonW(d, saveLbl, 600, 84.0f);
    const float cancelW = FitButtonW(d, cancelLbl, 400, 72.0f);
    const RectF okR{ mx + mw - 18.0f - saveW, by, saveW, btnH };
    const RectF cancelR{ okR.x - 8.0f - cancelW, by, cancelW, btnH };
    DrawButton(d, cancelR, cancelLbl, 1, hover_ == 54, false);
    DrawButton(d, okR, saveLbl, 0, hover_ == 53, false);
    hits_.push_back({ cancelR, 54 });
    hits_.push_back({ okR, 53 });
  }

  void SubmitUrl() {
    if (urlText_.empty()) return;
    AppController::Instance().ImportProfileUrl(urlText_);
    urlText_.clear();
    urlCardOpen_ = false;
    urlFocus_ = false;
  }

  void PickFile() {
    wchar_t path[MAX_PATH * 4] = { 0 };
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = GetActiveWindow();
    std::wstring flt = i18n::T("profiles.filter_clash");
    flt += L" (*.yaml;*.yml)";
    flt.push_back(L'\0');
    flt += L"*.yaml;*.yml";
    flt.push_back(L'\0');
    flt += i18n::T("profiles.filter_all");
    flt += L" (*.*)";
    flt.push_back(L'\0');
    flt += L"*.*";
    flt.push_back(L'\0');
    ofn.lpstrFilter = flt.c_str();
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH * 4;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
      AppController::Instance().ImportProfileFile(path);
    }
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
  bool urlCardOpen_ = false;
  bool urlFocus_ = false;
  std::wstring urlText_;
  std::wstring confirmUid_;
  float scroll_ = 0.0f, maxScroll_ = 0.0f;
  ScrollBarGeom sb_;
  bool sbDrag_ = false;
  float sbGrab_ = 0.0f;
  // 编辑模态状态
  std::wstring editUid_, editName_, editUrl_, editInterval_, editErr_;
  bool editRemote_ = false;
  int editField_ = 0;  // 0 无 / 1 名称 / 2 URL / 3 自动更新间隔（分钟）
  // 输入框光标/选区（URL 卡片与编辑框共用一套，编辑框三格按当前 editField_ 复用）
  InputEdit urlEd_, editEd_;
  RectF urlR_{}, editNameR_{}, editUrlR_{}, editIntR_{};
  int inPx_ = 12;  // 输入框字号（与 DrawInputBox 的 d.Px(12) 一致）
};

}  // namespace

std::unique_ptr<Page> CreateProfilesPage(PageCallbacks cb) { return std::make_unique<ProfilesPage>(std::move(cb)); }

}  // namespace cvs::ui

// Clash Verge Slim · 页面共享绘制助手实现（U01）
#include "ui/pages/pages_common.h"

#include "core/i18n.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cvs::ui {

void DrawCard(Draw& d, float x, float y, float w, float h, bool active) {
  d.FillRound(x, y, w, h, 10.0f, W(theme::CARD));
  d.StrokeRound(x, y, w, h, 10.0f, active ? W(theme::ACCENT) : W(theme::BORDER), 1.0f);
}

void DrawButton(Draw& d, const RectF& r, const std::wstring& label, int kind, bool hover, bool disabled) {
  const float a = disabled ? 0.45f : 1.0f;
  const int px = d.Px(12);
  switch (kind) {
    case 0:  // primary
      d.FillRound(r.x, r.y, r.w, r.h, 8.0f, hover && !disabled ? Rgb(0x6AA0FF, a) : Rgb(0x4C8DFF, a));
      d.Text(label, r.x, r.y, r.w, r.h, Rgb(0xFFFFFF, a), px, 600, 2, 2);
      break;
    case 2:  // danger
      if (hover && !disabled) d.FillRound(r.x, r.y, r.w, r.h, 8.0f, Rgb(0xFF5E7D, 0.12f));
      d.StrokeRound(r.x, r.y, r.w, r.h, 8.0f, Rgb(0xFF5E7D, a), 1.0f);
      d.Text(label, r.x, r.y, r.w, r.h, Rgb(0xFF5E7D, a), px, 400, 2, 2);
      break;
    case 3:  // ghost
      if (hover && !disabled) d.FillRound(r.x, r.y, r.w, r.h, 8.0f, WhiteHoverBg());
      d.Text(label, r.x, r.y, r.w, r.h, Rgb(0x4C8DFF, a), px, 400, 2, 2);
      break;
    default:  // secondary
      d.FillRound(r.x, r.y, r.w, r.h, 8.0f, hover && !disabled ? CardHoverBg() : W(theme::CARD));
      d.StrokeRound(r.x, r.y, r.w, r.h, 8.0f, W(theme::BORDER), 1.0f);
      d.Text(label, r.x, r.y, r.w, r.h, W(theme::TEXT, a), px, 400, 2, 2);
      break;
  }
}

float FitButtonW(Draw& d, const std::wstring& label, int weight, float minW) {
  return std::max(minW, MeasureText(label, d.Px(12), weight) + 24.0f);
}

void DrawSwitch(Draw& d, float x, float y, bool on) {
  const float w = 40.0f, h = 22.0f;
  d.FillRound(x, y, w, h, 11.0f, on ? W(theme::ACCENT) : Rgb(0x2A3344));
  const float kx = on ? (x + w - 2.0f - 18.0f) : (x + 2.0f);
  d.FillCircle(kx + 9.0f, y + h * 0.5f, 9.0f, on ? Rgb(0xFFFFFF) : Rgb(0xC9D2E0));
}

void DrawSegmented(Draw& d, const RectF& r, const std::vector<std::wstring>& items, int sel, bool enabled) {
  const float a = enabled ? 1.0f : 0.45f;
  d.FillRound(r.x, r.y, r.w, r.h, 8.0f, InputBg());
  if (items.empty()) return;
  const float iw = r.w / static_cast<float>(items.size());
  for (size_t i = 0; i < items.size(); ++i) {
    const float ix = r.x + iw * static_cast<float>(i);
    const bool on = static_cast<int>(i) == sel;
    if (on) d.FillRound(ix + 2.0f, r.y + 2.0f, iw - 4.0f, r.h - 4.0f, 6.0f, Rgb(0x4C8DFF, 0.16f * a));
    d.Text(items[i], ix, r.y, iw, r.h, on ? Rgb(0x4C8DFF, a) : W(theme::MUTED, a), d.Px(12), on ? 600 : 400, 2, 2);
  }
}

namespace {
// 每个字符的累计宽度：pref[i] = 前 i 个字符的宽度和（绘制与命中用同一份宽度，光标位置一致）
void InputPrefixWidths(const std::wstring& text, int px, int weight, std::vector<float>* pref) {
  pref->assign(text.size() + 1, 0.0f);
  for (size_t i = 0; i < text.size(); ++i) {
    (*pref)[i + 1] = (*pref)[i] + MeasureText(std::wstring(1, text[i]), px, weight);
  }
}
}  // namespace

void InputEdit::Clamp(size_t len) {
  const int n = static_cast<int>(len);
  if (caret < 0) caret = 0;
  if (anchor < 0) anchor = 0;
  if (caret > n) caret = n;
  if (anchor > n) anchor = n;
}

int InputIndexAt(const std::wstring& text, const RectF& r, float x, int px, int weight) {
  std::vector<float> pref;
  InputPrefixWidths(text, px, weight, &pref);
  const float local = x - (r.x + 10.0f);
  int best = 0;
  float bestD = std::fabs(local);
  for (size_t i = 1; i <= text.size(); ++i) {
    const float d = std::fabs(pref[i] - local);
    if (d < bestD) {
      bestD = d;
      best = static_cast<int>(i);
    }
  }
  return best;
}

void DrawInputBox(Draw& d, const RectF& r, const std::wstring& text, const std::wstring& placeholder, bool focused,
                  const InputEdit* ed) {
  d.FillRound(r.x, r.y, r.w, r.h, 8.0f, InputBg());
  d.StrokeRound(r.x, r.y, r.w, r.h, 8.0f, focused ? W(theme::ACCENT) : Rgb(0x2E3A4F), 1.0f);
  const int px = d.Px(12);
  const float tx = r.x + 10.0f;
  const float tw = std::max(0.0f, r.w - 20.0f);
  const float caretTop = r.y + 8.0f, caretBottom = r.y + r.h - 8.0f;
  if (text.empty()) {
    d.Text(placeholder, tx, r.y, tw, r.h, W(theme::DIM), px, 400, 0, 2);
    if (focused) d.DrawLine(tx + 1.0f, caretTop, tx + 1.0f, caretBottom, W(theme::TEXT), 1.0f);
    return;
  }
  if (!focused || !ed) {
    // 未聚焦（或调用方没有编辑状态）：只读显示，超宽右侧省略
    const std::wstring shown = ElideRight(text, tw - (focused ? 6.0f : 0.0f), px, 400);
    d.Text(shown, tx, r.y, tw, r.h, W(theme::TEXT), px, 400, 0, 2);
    if (focused) {
      const float cw = std::min(tw - 4.0f, MeasureText(shown, px, 400));
      d.DrawLine(tx + cw + 1.0f, caretTop, tx + cw + 1.0f, caretBottom, W(theme::TEXT), 1.0f);
    }
    return;
  }
  std::vector<float> pref;
  InputPrefixWidths(text, px, 400, &pref);
  const int n = static_cast<int>(text.size());
  const int caret = std::clamp(ed->caret, 0, n);
  const int lo = std::clamp(ed->Lo(), 0, n), hi = std::clamp(ed->Hi(), 0, n);
  // 水平滚动：光标始终留在可见区（左边裁掉整字，不加省略号）
  int s = 0;
  while (s < caret && pref[caret] - pref[s] > tw - 4.0f) ++s;
  int e = s;
  while (e < n && pref[e + 1] - pref[s] <= tw) ++e;
  if (hi > lo) {
    const int a = std::max(lo, s), b = std::min(hi, e);
    if (b > a) {
      const float x0 = tx + pref[a] - pref[s];
      const float x1 = tx + pref[b] - pref[s];
      d.FillRound(x0, r.y + 4.0f, std::max(1.0f, x1 - x0), r.h - 8.0f, 3.0f, Rgb(0x4C8DFF, 0.38f));
    }
  }
  d.Text(text.substr(static_cast<size_t>(s), static_cast<size_t>(e - s)), tx, r.y, tw, r.h, W(theme::TEXT), px, 400,
         0, 2);
  const float cx = tx + pref[caret] - pref[s];
  d.DrawLine(cx + 1.0f, caretTop, cx + 1.0f, caretBottom, W(theme::TEXT), 1.0f);
}

bool CopyToClipboard(const std::wstring& s) {
  if (!OpenClipboard(nullptr)) return false;
  EmptyClipboard();
  const size_t bytes = (s.size() + 1) * sizeof(wchar_t);
  HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (h) {
    void* p = GlobalLock(h);
    if (p) {
      memcpy(p, s.c_str(), bytes);
      GlobalUnlock(h);
      if (SetClipboardData(CF_UNICODETEXT, h)) h = nullptr;  // 成功后所有权归系统
    }
    if (h) GlobalFree(h);
  }
  CloseClipboard();
  return true;
}

bool InputEditKey(InputEdit& ed, std::wstring& text, unsigned vk, wchar_t ch, int px,
                  const std::function<bool(wchar_t)>& accept, size_t maxLen) {
  (void)px;
  ed.Clamp(text.size());
  const int n = static_cast<int>(text.size());
  auto eraseSel = [&]() -> bool {
    if (!ed.HasSel()) return false;
    const int a = ed.Lo(), b = ed.Hi();
    text.erase(static_cast<size_t>(a), static_cast<size_t>(b - a));
    ed.Reset(a);
    return true;
  };
  if ((GetKeyState(VK_CONTROL) & 0x8000) != 0 && vk != 0) {
    if (vk == 'A') {
      ed.anchor = 0;
      ed.caret = n;
      return true;
    }
    if (vk == 'C') {
      if (ed.HasSel()) CopyToClipboard(text.substr(static_cast<size_t>(ed.Lo()), static_cast<size_t>(ed.Hi() - ed.Lo())));
      return true;
    }
    if (vk == 'X') {
      if (ed.HasSel()) {
        CopyToClipboard(text.substr(static_cast<size_t>(ed.Lo()), static_cast<size_t>(ed.Hi() - ed.Lo())));
        eraseSel();
      }
      return true;
    }
    return false;  // Ctrl+V 由主窗走页面 OnPaste
  }
  switch (vk) {
    case VK_LEFT:
      if (ed.HasSel()) ed.Reset(ed.Lo());
      else if (ed.caret > 0) ed.Reset(ed.caret - 1);
      return true;
    case VK_RIGHT:
      if (ed.HasSel()) ed.Reset(ed.Hi());
      else if (ed.caret < n) ed.Reset(ed.caret + 1);
      return true;
    case VK_HOME:
      ed.Reset(0);
      return true;
    case VK_END:
      ed.Reset(n);
      return true;
    case VK_BACK:
      if (eraseSel()) return true;
      if (ed.caret > 0) {
        text.erase(static_cast<size_t>(ed.caret - 1), 1);
        ed.Reset(ed.caret - 1);
      }
      return true;
    case VK_DELETE:
      if (eraseSel()) return true;
      if (ed.caret < n) text.erase(static_cast<size_t>(ed.caret), 1);
      return true;
    default:
      break;
  }
  if (ch >= 32 && ch != 127) {
    if (accept && !accept(ch)) return true;  // 拒收字符但仍算消费
    const int selLen = ed.HasSel() ? ed.Hi() - ed.Lo() : 0;
    if (maxLen > 0 && static_cast<size_t>(n - selLen + 1) > maxLen) return true;
    eraseSel();
    text.insert(static_cast<size_t>(ed.caret), 1, ch);
    ed.Reset(ed.caret + 1);
    return true;
  }
  return false;
}

bool InputEditPaste(InputEdit& ed, std::wstring& text, const std::wstring& clip,
                    const std::function<bool(wchar_t)>& accept, size_t maxLen) {
  ed.Clamp(text.size());
  std::wstring ins;
  for (wchar_t c : clip) {
    if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
    if (c < 32 || c == 127) continue;
    if (accept && !accept(c)) continue;
    ins.push_back(c);
  }
  if (ins.empty()) return true;  // 没有可插入内容：不动原选区
  const size_t selLen = ed.HasSel() ? static_cast<size_t>(ed.Hi() - ed.Lo()) : 0;
  const size_t after = text.size() - selLen;
  if (maxLen > 0) {
    if (after >= maxLen) return true;
    if (after + ins.size() > maxLen) ins.resize(maxLen - after);
  }
  if (ed.HasSel()) {
    const int lo = ed.Lo();
    text.erase(static_cast<size_t>(lo), selLen);
    ed.Reset(lo);
  }
  text.insert(static_cast<size_t>(ed.caret), ins);
  ed.Reset(ed.caret + static_cast<int>(ins.size()));
  return true;
}

void DrawPill(Draw& d, float x, float y, const std::wstring& text, WinColor fg, WinColor bg, float* outW) {
  const int px = d.Px(10);
  const float tw = MeasureText(text, px, 400);
  const float w = tw + 14.0f, h = 20.0f;
  d.FillRound(x, y, w, h, 6.0f, bg);
  d.Text(text, x, y, w, h, fg, px, 400, 2, 2);
  if (outW) *outW = w;
}

namespace {

// 1024 进位，拆成「数字 + 单位」两段：数字最多 4 个字符（99.9 / 999），
// 进位后四舍五入到 1000 自动升档（1023.6 KB → 1.0 MB），不会出现 "1024 KB" 这种越界写法。
ScaledValue ScaleToParts(double v, const wchar_t* const* units, int count) {
  int u = 0;
  while (u < count - 1 && v >= 1024.0) {
    v /= 1024.0;
    ++u;
  }
  for (;;) {
    wchar_t buf[32];
    if (v < 0.05) {
      wcscpy_s(buf, L"0");
    } else if (v < 99.95) {
      swprintf_s(buf, L"%.1f", v);
    } else if (v < 999.5 || u >= count - 1) {
      swprintf_s(buf, L"%.0f", v);
    } else {
      v /= 1024.0;
      ++u;
      continue;
    }
    return ScaledValue{ buf, units[u] };
  }
}

const wchar_t* const kRateUnits[] = { L"B/s", L"KB/s", L"MB/s", L"GB/s", L"TB/s" };
const wchar_t* const kSizeUnits[] = { L"B", L"KB", L"MB", L"GB", L"TB" };

}  // namespace

ScaledValue FmtRateParts(uint64_t bytesPerSec) {
  return ScaleToParts(static_cast<double>(bytesPerSec), kRateUnits, 5);
}

ScaledValue FmtTotalParts(uint64_t bytes) {
  return ScaleToParts(static_cast<double>(bytes), kSizeUnits, 5);
}

std::wstring FmtRate(uint64_t bytesPerSec) {
  const ScaledValue p = FmtRateParts(bytesPerSec);
  return p.num + L" " + p.unit;
}

std::wstring FmtTraffic(uint64_t bytes) {
  wchar_t buf[64];
  if (bytes < 1024ULL * 1024ULL) {
    swprintf_s(buf, L"%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
  } else {
    swprintf_s(buf, L"%.1f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
  }
  return buf;
}

std::wstring FmtTime(long long unixSec, bool dateOnly) {
  if (unixSec <= 0) return L"—";
  const time_t t = static_cast<time_t>(unixSec);
  struct tm tmv {};
  localtime_s(&tmv, &t);
  wchar_t buf[64];
  if (dateOnly) {
    wcsftime(buf, 64, L"%Y-%m-%d", &tmv);
  } else {
    wcsftime(buf, 64, L"%Y-%m-%d %H:%M", &tmv);
  }
  return buf;
}

std::wstring FmtUsedTotal(const ProfileView& p) {
  if (!p.has_extra || p.extra.total == 0) return i18n::T("common.traffic_none");
  return i18n::TF("common.traffic_used", { FmtTraffic(p.extra.upload + p.extra.download), FmtTraffic(p.extra.total) });
}

float DrawNoticeBar(Draw& d, const PageDrawEnv& env, const AppSnapshot& snap, std::vector<Hit>& hits, float y,
                    int pageId) {
  const Notice* pick = nullptr;
  for (auto it = snap.notices.rbegin(); it != snap.notices.rend(); ++it) {
    if (it->scope < 0 || it->scope == pageId) { pick = &*it; break; }
  }
  if (!pick) return 0.0f;
  const Notice& n = *pick;
  const float h = 36.0f;
  const WinColor accent = n.level >= 3 ? W(theme::RED) : (n.level == 2 ? W(theme::AMBER) : W(theme::ACCENT));
  d.FillRound(env.x, y, env.w, h, 8.0f, n.level >= 3 ? Rgb(0xFF5E7D, 0.12f) : (n.level == 2 ? Rgb(0xF0C24B, 0.12f) : Rgb(0x4C8DFF, 0.12f)));
  d.FillRound(env.x, y + 4.0f, 3.0f, h - 8.0f, 1.5f, accent);
  d.Text(ElideRight(n.text, env.w - 70.0f, d.Px(11), 400), env.x + 12.0f, y, env.w - 60.0f, h, W(theme::TEXT), d.Px(11), 400, 0, 2);
  const RectF closeR{ env.x + env.w - 34.0f, y + 6.0f, 24.0f, h - 12.0f };
  d.Text(L"×", closeR.x, closeR.y, closeR.w, closeR.h, W(theme::MUTED), d.Px(14), 400, 2, 2);
  hits.push_back({ closeR, 900000 + n.id });
  return h + 8.0f;
}

void DrawModal(Draw& d, const PageDrawEnv& env, const std::wstring& title, const std::wstring& body,
               const std::wstring& cancelLabel, const std::wstring& okLabel, bool danger, std::vector<Hit>& hits,
               int cancelId, int okId) {
  d.FillRect(env.x - 22.0f, env.y - 18.0f, env.w + 44.0f, env.h + 36.0f, Rgb(0x000000, 0.55f));
  const float mw = 380.0f, mh = 168.0f;
  const float mx = env.x + (env.w - mw) * 0.5f;
  const float my = env.y + (env.h - mh) * 0.5f;
  d.FillRound(mx, my, mw, mh, 12.0f, W(theme::CARD));
  d.StrokeRound(mx, my, mw, mh, 12.0f, Rgb(0x2E3A4F), 1.0f);
  d.Text(title, mx + 20.0f, my + 16.0f, mw - 40.0f, 24.0f, W(theme::TEXT), d.Px(14), 600, 0, 2);
  d.TextWrapped(body, mx + 20.0f, my + 48.0f, mw - 40.0f, 64.0f, W(theme::MUTED), d.Px(12));
  const float okW = FitButtonW(d, okLabel, danger ? 400 : 600, 84.0f);
  const float cancelW = FitButtonW(d, cancelLabel, 400, 72.0f);
  const RectF okR{ mx + mw - 20.0f - okW, my + mh - 20.0f - 34.0f, okW, 34.0f };
  const RectF cancelR{ okR.x - 8.0f - cancelW, okR.y, cancelW, 34.0f };
  DrawButton(d, cancelR, cancelLabel, 1, false, false);
  DrawButton(d, okR, okLabel, danger ? 2 : 0, false, false);
  hits.push_back({ cancelR, cancelId });
  hits.push_back({ okR, okId });
}

ClipScope::ClipScope(const PageDrawEnv& env, float x, float y, float w, float h) {
  if (env.ds && w > 0.0f && h > 0.0f) {
    layer_ = env.ds->CreateLayer(1.0f, winrt::Windows::Foundation::Rect{ x, y, w, h });
    closed_ = false;
  }
}

ClipScope::~ClipScope() { Close(); }

void ClipScope::Close() {
  if (closed_) return;
  layer_.Close();
  closed_ = true;
}

ScrollBarGeom DrawVScrollbar(Draw& d, float rightX, float top, float viewH, float contentH, float scroll) {
  ScrollBarGeom g;
  if (contentH <= viewH + 1.0f) return g;
  const float trackH = viewH - 6.0f;
  const float th = std::max(28.0f, trackH * (viewH / contentH));
  const float maxScroll = contentH - viewH;
  const float t = maxScroll > 0.0f ? std::clamp(scroll / maxScroll, 0.0f, 1.0f) : 0.0f;
  const float ty = top + 3.0f + (trackH - th) * t;
  d.FillRound(rightX - 6.0f, top + 3.0f, 4.0f, trackH, 2.0f, Rgb(0x1B2434));
  d.FillRound(rightX - 6.0f, ty, 4.0f, th, 2.0f, Rgb(0x3A4A63));
  g.track = RectF{ rightX - 14.0f, top, 14.0f, viewH };
  g.thumb = RectF{ rightX - 8.0f, ty, 8.0f, th };
  g.maxScroll = maxScroll;
  g.visible = true;
  return g;
}

float ScrollBarGeom::ScrollForY(float y, float grabDy) const {
  if (!visible) return 0.0f;
  const float travel = track.h - 6.0f - thumb.h;
  if (travel <= 0.001f) return 0.0f;
  const float t = std::clamp((y - grabDy - (track.y + 3.0f)) / travel, 0.0f, 1.0f);
  return t * maxScroll;
}

void DrawScrollbar(Draw& d, const PageDrawEnv& env, float top, float viewH, float contentH, float scroll) {
  if (contentH <= viewH + 1.0f) return;
  const float trackX = env.x + env.w - 6.0f;
  const float trackH = viewH - 6.0f;
  d.FillRound(trackX, top + 3.0f, 4.0f, trackH, 2.0f, Rgb(0x1B2434));
  const float th = std::max(28.0f, trackH * (viewH / contentH));
  const float maxScroll = contentH - viewH;
  const float ty = top + 3.0f + (trackH - th) * (maxScroll > 0.0f ? std::clamp(scroll / maxScroll, 0.0f, 1.0f) : 0.0f);
  d.FillRound(trackX, ty, 4.0f, th, 2.0f, Rgb(0x3A4A63));
}

}  // namespace cvs::ui

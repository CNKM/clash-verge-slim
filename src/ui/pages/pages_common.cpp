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

void DrawInputBox(Draw& d, const RectF& r, const std::wstring& text, const std::wstring& placeholder, bool focused) {
  d.FillRound(r.x, r.y, r.w, r.h, 8.0f, InputBg());
  d.StrokeRound(r.x, r.y, r.w, r.h, 8.0f, focused ? W(theme::ACCENT) : Rgb(0x2E3A4F), 1.0f);
  const int px = d.Px(12);
  const float tx = r.x + 10.0f;
  const float tw = std::max(0.0f, r.w - 20.0f);
  if (text.empty()) {
    d.Text(placeholder, tx, r.y, tw, r.h, W(theme::DIM), px, 400, 0, 2);
  } else {
    const std::wstring shown = ElideRight(text, tw - (focused ? 6.0f : 0.0f), px, 400);
    d.Text(shown, tx, r.y, tw, r.h, W(theme::TEXT), px, 400, 0, 2);
    if (focused) {
      const float cw = std::min(tw - 4.0f, MeasureText(shown, px, 400));
      d.DrawLine(tx + cw + 1.0f, r.y + 8.0f, tx + cw + 1.0f, r.y + r.h - 8.0f, W(theme::TEXT), 1.0f);
    }
  }
}

void DrawPill(Draw& d, float x, float y, const std::wstring& text, WinColor fg, WinColor bg, float* outW) {
  const int px = d.Px(10);
  const float tw = MeasureText(text, px, 400);
  const float w = tw + 14.0f, h = 20.0f;
  d.FillRound(x, y, w, h, 6.0f, bg);
  d.Text(text, x, y, w, h, fg, px, 400, 2, 2);
  if (outW) *outW = w;
}

std::wstring FmtRate(uint64_t bps) {
  // 单位按量级切换，且控制位数（<100 保留 1 位小数，>=100 取整），让数值字段在定宽内不溢出。
  wchar_t buf[64];
  if (bps < 1024ULL) {
    swprintf_s(buf, L"%llu B/s", static_cast<unsigned long long>(bps));
  } else if (bps < 1024ULL * 1024ULL) {
    const double kb = static_cast<double>(bps) / 1024.0;
    if (kb < 100.0) swprintf_s(buf, L"%.1f KB/s", kb);
    else swprintf_s(buf, L"%.0f KB/s", kb);
  } else if (bps < 1024ULL * 1024ULL * 1024ULL) {
    const double mb = static_cast<double>(bps) / (1024.0 * 1024.0);
    if (mb < 100.0) swprintf_s(buf, L"%.1f MB/s", mb);
    else swprintf_s(buf, L"%.0f MB/s", mb);
  } else {
    swprintf_s(buf, L"%.1f GB/s", static_cast<double>(bps) / (1024.0 * 1024.0 * 1024.0));
  }
  return buf;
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

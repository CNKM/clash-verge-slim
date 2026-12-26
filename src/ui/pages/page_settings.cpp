// Clash Verge Slim · 设置页（U01，按 D01 规格）
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <utility>

#include "core/i18n.h"
#include "ui/pages/pages_common.h"

namespace cvs::ui {

namespace {

using winrt::Microsoft::Graphics::Canvas::CanvasDrawingSession;

// ---------------- 关于块（多行文本 + 可点击 GitHub 超链接） ----------------
// 设置页命中 id（点击命中区；0 表示空白）
enum SettingsHit : int {
  kHitPortInput = 10,      // 混合端口输入框
  kHitAllowLan = 11,       // 允许局域网整行
  kHitBypassInput = 12,    // 系统代理绕过输入框
  kHitTunStackBase = 13,   // TUN 栈分段：13 system / 14 gvisor / 15 mixed
  kHitAutoLaunch = 16,     // 开机自启整行
  kHitSilentStart = 17,    // 静默启动整行
  kHitSvcInstall = 18,     // 安装服务按钮
  kHitSvcUninstall = 19,   // 卸载服务按钮
  kHitOpenDataDir = 20,    // 打开数据目录按钮
  kHitSysProxyRow = 21,    // 系统代理整行
  kHitTunRow = 22,         // TUN 模式整行
  kHitDedup = 23,          // 去重节点分组整行
  kHitPerfTcp = 24,        // 性能：并发建连整行
  kHitPerfGeo = 25,        // 性能：GeoIP 快速匹配整行
  kHitPerfProc = 26,       // 性能：关闭进程匹配整行
  kHitPerfIpv6 = 27,       // 性能：无 IPv6 时关闭 IPv6 整行
  kHitPerfLog = 28,        // 性能：精简内核日志整行
  kHitModalCancel = 30,    // 确认框：取消
  kHitModalOk = 31,        // 确认框：确定
  kHitTunTip = 40,         // TUN 栈 ? 说明
  kHitBypassTip = 41,      // 系统代理绕过 ? 说明
  kHitCoreCheck = 42,      // 内核：检查更新 / 重试
  kHitCoreDownload = 43,   // 内核：下载 / 下载内核
  kHitCoreInstall = 44,    // 内核：安装并重启
  kHitGeoCheck = 45,       // GeoIP：检查更新 / 重试
  kHitGeoUpdate = 46,      // GeoIP：更新数据
  kHitLangZh = 50,         // 语言：简体中文
  kHitLangEn = 51,         // 语言：English
  kHitAboutLinkBase = 60,  // 60：关于区源码超链接（点击用浏览器打开）
  kHitNoticeBase = 900000  // 通知条（DrawNoticeBar 的 id 偏移）
};

constexpr const wchar_t* kRepoUrl = L"https://github.com/CNKM/clash-verge-slim";

const wchar_t* AboutLinkUrl(int idx) {
  return idx == 0 ? kRepoUrl : nullptr;
}

// d 非空时绘制；返回块总高度（d 为空只量高，供卡片高度计算）
float DrawAboutBlock(Draw* d, float x, float y, float w, const AppSnapshot& s, int px11,
                     std::vector<Hit>* hits, int hover) {
  const float lh = 19.0f;
  const float gap = 3.0f;
  float cy = y;
  auto plain = [&](const std::wstring& text, WinColor col, int px) {
    const float h = MeasureTextWrapped(text, w, px, 400);
    if (d) d->TextWrapped(text, x, cy, w, h + 2.0f, col, px);
    cy += h + gap;
  };
  auto link = [&](float lx, const std::wstring& url, int id) {
    const float uw = MeasureText(url, px11, 400);
    if (d) {
      if (hover == id) d->FillRound(lx - 2.0f, cy - 1.0f, uw + 4.0f, lh + 2.0f, 4.0f, AccentSoftBg());
      d->Text(url, lx, cy, uw + 2.0f, lh, W(theme::ACCENT), px11, 400, 0, 2);
      d->DrawLine(lx, cy + lh - 4.0f, lx + uw, cy + lh - 4.0f, W(theme::ACCENT, 0.65f), 1.0f);
    }
    if (hits) hits->push_back({ RectF{ lx, cy, uw, lh }, id });
  };

  // 版本与许可、作者
  plain(i18n::TF("settings.about_line", { s.app_version }), W(theme::MUTED), px11);
  plain(i18n::TF("settings.about_author", { std::wstring(L"PeerLessSoul") }), W(theme::TEXT), px11);
  // 项目源码（超链接）
  {
    const std::wstring label = i18n::T("settings.about_source_label");
    const float lw = MeasureText(label, px11, 400);
    if (d) d->Text(label, x, cy, lw + 2.0f, lh, W(theme::MUTED), px11, 400, 0, 2);
    link(x + lw, kRepoUrl, kHitAboutLinkBase);
    cy += lh + gap;
  }
  return cy - y;
}

class SettingsPage : public Page {
 public:
  explicit SettingsPage(PageCallbacks cb) : cb_(std::move(cb)) {}

  PageId id() const override { return PageId::Settings; }
  const std::vector<HoverTipRegion>& HoverTips() const override { return tips_; }

  void Draw(const PageDrawEnv& env) override {
    hits_.clear();
    tips_.clear();
    sb_ = ScrollBarGeom{};
    if (!env.ds) return;
    CanvasDrawingSession ds = *env.ds;
    cvs::ui::Draw d(ds, DeviceFromSession(ds), env.fontScale, env.w, env.h);
    const AppSnapshot s = AppController::Instance().Snapshot();
    const Settings& st = s.settings;
    const float cw = env.w;
    if (focus_ != 1) {
      portText_ = std::to_wstring(st.mixed_port);
      portEd_.Reset(static_cast<int>(portText_.size()));
    }
    if (focus_ != 2) {
      bypassText_ = st.system_proxy_bypass;
      bypEd_.Reset(static_cast<int>(bypassText_.size()));
    }
    inPx_ = d.Px(12);

    d.Text(i18n::T("settings.title"), env.x, env.y, 120.0f, 30.0f, W(theme::TEXT), d.Px(20), 600, 0, 2);
    const float top = env.y + 38.0f;
    const float viewH = std::max(10.0f, env.h - 38.0f);
    float y = top - scroll_;

    y += DrawNoticeBar(d, env, s, hits_, y, static_cast<int>(PageId::Settings));

    const int px13 = d.Px(13);
    const int px11 = d.Px(11);
    const int px10 = d.Px(10);

    // 滚动内容裁剪在视口内（不压标题/不越到状态栏）
    ClipScope clip(env, env.x, top, env.w, viewH);

    // ---- 代理开关：系统代理 / TUN 模式（TUN 行内联服务状态与安装/卸载）----
    {
      const float h = 112.0f;
      DrawCard(d, env.x, y, cw, h);
      const RectF row1{ env.x, y, cw, h * 0.5f };
      const RectF row2{ env.x, y + h * 0.5f, cw, h * 0.5f };
      if (hover_ == kHitSysProxyRow) d.FillRound(row1.x + 2.0f, row1.y + 2.0f, row1.w - 4.0f, row1.h - 4.0f, 8.0f, WhiteHoverBg());
      if (hover_ == kHitTunRow) d.FillRound(row2.x + 2.0f, row2.y + 2.0f, row2.w - 4.0f, row2.h - 4.0f, 8.0f, WhiteHoverBg());
      d.DrawLine(env.x + 20.0f, y + h * 0.5f, env.x + cw - 20.0f, y + h * 0.5f, W(theme::BORDER), 1.0f);

      d.Text(i18n::T("settings.sysproxy"), env.x + 20.0f, row1.y + 8.0f, 200.0f, 24.0f, W(theme::TEXT), px13, 600, 0, 2);
      const std::wstring spSub =
          s.system_proxy ? i18n::TF("settings.sysproxy_on", { std::to_wstring(s.mixed_port) }) : i18n::T("settings.sysproxy_off");
      d.Text(spSub, env.x + 20.0f, row1.y + 32.0f, cw - 100.0f, 20.0f, s.system_proxy ? W(theme::GREEN) : W(theme::MUTED),
             px11, 400, 0, 2);
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, row1.y + (row1.h - 22.0f) * 0.5f, s.system_proxy);
      hits_.push_back({ row1, kHitSysProxyRow });

      d.Text(i18n::T("settings.tun"), env.x + 20.0f, row2.y + 8.0f, 200.0f, 24.0f, W(theme::TEXT), px13, 600, 0, 2);
      std::wstring tunSub;
      WinColor tunSubCol = W(theme::MUTED);
      if (s.tun) {
        tunSub = i18n::T("settings.tun_on_service");
        tunSubCol = W(theme::GREEN);
      } else if (s.service_state == 3) {
        tunSub = i18n::T("settings.tun_off_svc_running");
      } else if (s.service_state == 2) {
        tunSub = i18n::T("settings.tun_off_svc_installed");
        tunSubCol = W(theme::AMBER);
      } else if (s.service_state == 1) {
        tunSub = i18n::T("settings.tun_off_svc_missing");
      } else {
        tunSub = i18n::T("settings.tun_off_svc_checking");
        tunSubCol = W(theme::DIM);
      }
      d.Text(tunSub, env.x + 20.0f, row2.y + 32.0f, cw - 220.0f, 20.0f, tunSubCol, px11, 400, 0, 2);
      hits_.push_back({ row2, kHitTunRow });
      const std::wstring svcInstall = i18n::T("settings.svc_install");
      const std::wstring svcUninstall = i18n::T("settings.svc_uninstall");
      const float svcW = std::max(FitButtonW(d, svcInstall, 600, 84.0f), FitButtonW(d, svcUninstall, 400, 84.0f));
      const RectF svcBtn{ env.x + cw - 16.0f - 40.0f - 12.0f - svcW, row2.y + (row2.h - 26.0f) * 0.5f, svcW, 26.0f };
      if (s.service_state == 3 || s.service_state == 2) {
        DrawButton(d, svcBtn, svcUninstall, 2, hover_ == kHitSvcUninstall, false);
        hits_.push_back({ svcBtn, kHitSvcUninstall });
      } else if (s.service_state == 1) {
        DrawButton(d, svcBtn, svcInstall, 0, hover_ == kHitSvcInstall, false);
        hits_.push_back({ svcBtn, kHitSvcInstall });
      }
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, row2.y + (row2.h - 22.0f) * 0.5f, s.tun);
      y += h + 12.0f;
    }

    // ---- 基础 ----
    {
      const float h = 280.0f;
      DrawCard(d, env.x, y, cw, h);
      d.Text(i18n::T("settings.sec_basic"), env.x + 20.0f, y + 10.0f, 120.0f, 22.0f, W(theme::MUTED), px11, 600, 0, 2);

      // 混合端口
      float ry = y + 36.0f;
      d.Text(i18n::T("settings.mixed_port"), env.x + 20.0f, ry, 160.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      const RectF portR{ env.x + 180.0f, ry + 2.0f, 110.0f, 32.0f };
      portR_ = portR;
      DrawInputBox(d, portR, portText_, L"7897", focus_ == 1, &portEd_);
      hits_.push_back({ portR, kHitPortInput });
      d.Text(errText_.empty() ? L"1–65535" : errText_, portR.right() + 10.0f, ry, 200.0f, 36.0f,
             errText_.empty() ? W(theme::DIM) : W(theme::RED), px10, 400, 0, 2);
      d.DrawLine(env.x + 20.0f, ry + 42.0f, env.x + cw - 20.0f, ry + 42.0f, W(theme::BORDER), 1.0f);

      // 允许局域网
      ry += 48.0f;
      d.Text(i18n::T("settings.allow_lan"), env.x + 20.0f, ry, 200.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      d.Text(i18n::T("settings.allow_lan_hint"), env.x + 180.0f, ry, cw - 300.0f, 36.0f, W(theme::DIM), px10, 400, 0, 2);
      const RectF sw1{ env.x + cw - 16.0f - 40.0f, ry + 7.0f, 40.0f, 22.0f };
      DrawSwitch(d, sw1.x, sw1.y, st.allow_lan);
      hits_.push_back({ RectF{ env.x, ry, cw, 40.0f }, kHitAllowLan });
      d.DrawLine(env.x + 20.0f, ry + 42.0f, env.x + cw - 20.0f, ry + 42.0f, W(theme::BORDER), 1.0f);

      // TUN 栈（带 ? 说明浮层）
      ry += 48.0f;
      d.Text(i18n::T("settings.tun_stack"), env.x + 20.0f, ry, 160.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      const RectF segR{ env.x + 180.0f, ry + 2.0f, 240.0f, 32.0f };
      int sel = 0;
      if (st.tun_stack == L"gvisor") sel = 1;
      else if (st.tun_stack == L"mixed") sel = 2;
      DrawSegmented(d, segR, { i18n::T("settings.tun_stack_system"), std::wstring(L"gVisor"), i18n::T("settings.tun_stack_mixed") }, sel, true);
      const float iw = segR.w / 3.0f;
      for (int i = 0; i < 3; ++i) hits_.push_back({ RectF{ segR.x + iw * i, segR.y, iw, segR.h }, kHitTunStackBase + i });
      const float qcx = segR.right() + 24.0f, qcy = ry + 18.0f;
      if (stackTip_) d.FillCircle(qcx, qcy, 12.0f, AccentSoftBg());
      else if (hover_ == kHitTunTip) d.FillCircle(qcx, qcy, 12.0f, WhiteHoverBg());
      d.DrawCircle(qcx, qcy, 11.0f, stackTip_ ? W(theme::ACCENT) : W(theme::BORDER), 1.0f);
      d.Text(L"?", qcx - 12.0f, qcy - 12.0f, 24.0f, 24.0f, stackTip_ ? W(theme::ACCENT) : W(theme::MUTED), px11, 600, 2, 2);
      hits_.push_back({ RectF{ qcx - 13.0f, qcy - 13.0f, 26.0f, 26.0f }, kHitTunTip });
      stackTipY_ = ry + 44.0f;
      d.DrawLine(env.x + 20.0f, ry + 42.0f, env.x + cw - 20.0f, ry + 42.0f, W(theme::BORDER), 1.0f);

      // 系统代理绕过（带 ? 说明浮层）
      ry += 48.0f;
      const std::wstring bypLabel = i18n::T("settings.bypass");
      d.Text(bypLabel, env.x + 20.0f, ry, 160.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      const float bqcx = std::min(env.x + 20.0f + MeasureText(bypLabel, px13, 400) + 18.0f, env.x + 180.0f - 16.0f),
                  bqcy = ry + 18.0f;
      if (bypassTip_) d.FillCircle(bqcx, bqcy, 12.0f, AccentSoftBg());
      else if (hover_ == kHitBypassTip) d.FillCircle(bqcx, bqcy, 12.0f, WhiteHoverBg());
      d.DrawCircle(bqcx, bqcy, 11.0f, bypassTip_ ? W(theme::ACCENT) : W(theme::BORDER), 1.0f);
      d.Text(L"?", bqcx - 12.0f, bqcy - 12.0f, 24.0f, 24.0f, bypassTip_ ? W(theme::ACCENT) : W(theme::MUTED), px11, 600, 2, 2);
      hits_.push_back({ RectF{ bqcx - 13.0f, bqcy - 13.0f, 26.0f, 26.0f }, kHitBypassTip });
      bypassTipY_ = ry + 44.0f;
      const RectF bypR{ env.x + 180.0f, ry + 2.0f, cw - 180.0f - 20.0f, 32.0f };
      bypR_ = bypR;
      DrawInputBox(d, bypR, bypassText_, L"<local>;localhost;127.*;10.*;172.16.*;192.168.*;169.254.*", focus_ == 2,
                   &bypEd_);
      hits_.push_back({ bypR, kHitBypassInput });
      d.DrawLine(env.x + 20.0f, ry + 42.0f, env.x + cw - 20.0f, ry + 42.0f, W(theme::BORDER), 1.0f);

      // 去重节点分组（只列不重复节点，自动排第一组）
      ry += 48.0f;
      d.Text(i18n::T("settings.dedup"), env.x + 20.0f, ry, 200.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      d.Text(i18n::T("settings.dedup_hint"), env.x + 180.0f, ry, cw - 300.0f, 36.0f, W(theme::DIM), px10, 400, 0, 2);
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, ry + 7.0f, st.dedup_group);
      hits_.push_back({ RectF{ env.x, ry, cw, 40.0f }, kHitDedup });
      y += h + 12.0f;
    }

    // ---- 性能（每行：标签 + 下方小字说明 + 开关；改动即时重载运行时配置）----
    {
      const float h = 36.0f + 5.0f * 48.0f + 4.0f;
      DrawCard(d, env.x, y, cw, h);
      d.Text(i18n::T("settings.sec_perf"), env.x + 20.0f, y + 10.0f, 120.0f, 22.0f, W(theme::MUTED), px11, 600, 0, 2);
      const char* labels[5] = { "settings.perf_tcp", "settings.perf_geo", "settings.perf_proc",
                                "settings.perf_ipv6", "settings.perf_log" };
      const char* hints[5] = { "settings.perf_tcp_tip", "settings.perf_geo_tip", "settings.perf_proc_tip",
                               "settings.perf_ipv6_tip", "settings.perf_log_tip" };
      const bool states[5] = { st.perf_tcp_concurrent, st.perf_geodata_standard, st.perf_find_process_off,
                               st.perf_disable_ipv6, st.log_level != L"info" };
      const int rowIds[5] = { kHitPerfTcp, kHitPerfGeo, kHitPerfProc, kHitPerfIpv6, kHitPerfLog };
      float ry = y + 36.0f;
      for (int i = 0; i < 5; ++i) {
        d.Text(i18n::T(labels[i]), env.x + 20.0f, ry, 300.0f, 22.0f, W(theme::TEXT), px13, 400, 0, 2);
        const std::wstring hint = i18n::T(hints[i]);
        const float hintW = cw - 20.0f - 60.0f - 20.0f;
        if (ElideRight(hint, hintW, px10, 400) != hint) tips_.push_back({ env.x + 20.0f, ry + 22.0f, hintW, 20.0f, hint });
        d.Text(ElideRight(hint, hintW, px10, 400), env.x + 20.0f, ry + 22.0f, hintW, 20.0f, W(theme::DIM), px10, 400, 0, 2);
        DrawSwitch(d, env.x + cw - 16.0f - 40.0f, ry, states[i]);
        hits_.push_back({ RectF{ env.x, ry, cw, 46.0f }, rowIds[i] });
        if (i < 4) d.DrawLine(env.x + 20.0f, ry + 46.0f, env.x + cw - 20.0f, ry + 46.0f, W(theme::BORDER), 1.0f);
        ry += 48.0f;
      }
      y += h + 12.0f;
    }

    // ---- 启动 ----
    {
      const float h = 132.0f;
      DrawCard(d, env.x, y, cw, h);
      d.Text(i18n::T("settings.sec_startup"), env.x + 20.0f, y + 10.0f, 120.0f, 22.0f, W(theme::MUTED), px11, 600, 0, 2);
      float ry = y + 36.0f;
      d.Text(i18n::T("settings.autostart"), env.x + 20.0f, ry, 200.0f, 30.0f, W(theme::TEXT), px13, 400, 0, 2);
      d.Text(i18n::T("settings.autostart_hint"), env.x + 180.0f, ry, cw - 300.0f, 30.0f, W(theme::DIM), px10, 400, 0, 2);
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, ry + 4.0f, st.auto_launch);
      hits_.push_back({ RectF{ env.x, ry, cw, 34.0f }, kHitAutoLaunch });
      ry += 48.0f;
      d.Text(i18n::T("settings.silent_start"), env.x + 20.0f, ry, 200.0f, 30.0f, W(theme::TEXT), px13, 400, 0, 2);
      d.Text(i18n::T("settings.silent_start_hint"), env.x + 180.0f, ry, cw - 300.0f, 30.0f, W(theme::DIM), px10, 400, 0, 2);
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, ry + 4.0f, st.silent_start);
      hits_.push_back({ RectF{ env.x, ry, cw, 34.0f }, kHitSilentStart });
      y += h + 12.0f;
    }

    // ---- 其他 ----
    {
      // 关于块按内容实际高度测量（多行），卡片高度随之增长
      const float aboutH = DrawAboutBlock(nullptr, env.x + 180.0f, 0.0f, cw - 200.0f, s, px11, nullptr, 0);
      const float h = 228.0f + aboutH + 14.0f;
      DrawCard(d, env.x, y, cw, h);
      d.Text(i18n::T("settings.sec_other"), env.x + 20.0f, y + 10.0f, 120.0f, 22.0f, W(theme::MUTED), px11, 600, 0, 2);
      float ry = y + 36.0f;
      // 语言（简体中文 / English）：切换后立即重载文案
      d.Text(i18n::T("settings.language"), env.x + 20.0f, ry, 160.0f, 32.0f, W(theme::TEXT), px13, 400, 0, 2);
      {
        const RectF langR{ env.x + 180.0f, ry + 2.0f, 200.0f, 32.0f };
        const int lsel = i18n::CurrentLanguage() == L"en-US" ? 1 : 0;
        DrawSegmented(d, langR, { std::wstring(L"简体中文"), std::wstring(L"English") }, lsel, true);
        const float lw = langR.w / 2.0f;
        hits_.push_back({ RectF{ langR.x, langR.y, lw, langR.h }, kHitLangZh });
        hits_.push_back({ RectF{ langR.x + lw, langR.y, lw, langR.h }, kHitLangEn });
      }
      d.DrawLine(env.x + 20.0f, ry + 42.0f, env.x + cw - 20.0f, ry + 42.0f, W(theme::BORDER), 1.0f);
      ry += 48.0f;
      d.Text(i18n::T("settings.data_dir"), env.x + 20.0f, ry, 150.0f, 32.0f, W(theme::TEXT), px13, 400, 0, 2);
      const float ddX = env.x + 180.0f;
      const float ddW = std::max(80.0f, (env.x + cw - 20.0f - 72.0f - 12.0f) - ddX);
      if (ElideMiddle(s.data_dir, ddW, px10, 400) != s.data_dir) tips_.push_back({ ddX, ry, ddW, 32.0f, s.data_dir });
      d.Text(ElideMiddle(s.data_dir, ddW, px10, 400), ddX, ry, ddW, 32.0f, W(theme::MUTED), px10, 400, 0, 2);
      const RectF openR{ env.x + cw - 20.0f - 72.0f, ry + 1.0f, 72.0f, 30.0f };
      DrawButton(d, openR, i18n::T("settings.open"), 1, hover_ == kHitOpenDataDir, false);
      hits_.push_back({ openR, kHitOpenDataDir });
      ry += 48.0f;
      // 核心版本 + 检查更新 / 下载 / 安装（文字与按钮随内核更新状态切换）
      {
        d.Text(i18n::T("settings.core_version"), env.x + 20.0f, ry, 150.0f, 30.0f, W(theme::TEXT), px13, 400, 0, 2);
        auto mb = [](long long b) {
          wchar_t buf[32] = { 0 };
          swprintf_s(buf, L"%.1f MB", static_cast<double>(b) / (1024.0 * 1024.0));
          return std::wstring(buf);
        };
        const std::wstring cur = s.core_version.empty() ? L"Mihomo —" : (L"Mihomo " + s.core_version);
        std::wstring line = cur;
        WinColor col = W(theme::MUTED);
        std::wstring btn;
        int btnKind = 1;
        bool btnDisabled = false;
        int btnId = 0;
        float btnW = 92.0f;
        switch (s.core_update_state) {
          case 1:
            line = cur + i18n::T("settings.core_checking");
            btn = i18n::T("settings.checking");
            btnDisabled = true;
            break;
          case 2:
            line = cur + i18n::T("settings.core_latest");
            btn = i18n::T("settings.check_update");
            btnId = kHitCoreCheck;
            break;
          case 3:
            line = i18n::TF("settings.core_update_avail", { cur, s.core_latest_version });
            col = W(theme::AMBER);
            btn = i18n::T("settings.download_update");
            btnKind = 0;
            btnId = kHitCoreDownload;
            break;
          case 4: {
            const int pct = static_cast<int>(s.core_update_progress * 100.0f + 0.5f);
            line = i18n::TF("settings.core_downloading", { s.core_latest_version, std::to_wstring(pct), mb(s.core_update_done), mb(s.core_update_total) });
            btn = i18n::TF("settings.downloading_btn", { std::to_wstring(pct) });
            btnDisabled = true;
            btnW = 112.0f;
            break;
          }
          case 5:
            if (s.tun) {
              line = i18n::TF("settings.core_downloaded_tun", { s.core_latest_version });
              col = W(theme::AMBER);
              btn = i18n::T("settings.install_restart");
              btnDisabled = true;
              btnW = 128.0f;
            } else {
              line = i18n::TF("settings.core_downloaded_ready", { s.core_latest_version });
              col = W(theme::AMBER);
              btn = i18n::T("settings.install_restart");
              btnKind = 0;
              btnId = kHitCoreInstall;
              btnW = 128.0f;
            }
            break;
          case 6:
            line = i18n::TF("settings.installing", { s.core_latest_version });
            btn = i18n::T("settings.installing_btn");
            btnDisabled = true;
            btnW = 128.0f;
            break;
          case 7:
            line = s.core_latest_version.empty()
                       ? i18n::T("settings.core_missing")
                       : i18n::TF("settings.core_missing_download", { s.core_latest_version });
            col = W(theme::RED);
            btn = i18n::T("settings.download_core");
            btnKind = 0;
            btnId = kHitCoreDownload;
            btnW = 92.0f;
            break;
          case 8:
            line = i18n::TF("settings.failed", { s.core_update_msg.empty() ? i18n::T("settings.net_error") : s.core_update_msg });
            col = W(theme::RED);
            btn = i18n::T("settings.retry");
            btnId = kHitCoreCheck;
            btnW = 72.0f;
            break;
          default:
            line = cur;
            btn = i18n::T("settings.check_update");
            btnId = kHitCoreCheck;
            break;
        }
        btnW = std::max(btnW, FitButtonW(d, btn, btnKind == 0 ? 600 : 400, 0.0f));
        const RectF verBtn{ env.x + cw - 20.0f - btnW, ry + 1.0f, btnW, 28.0f };
        const float verTxW = std::max(80.0f, verBtn.x - (env.x + 180.0f) - 10.0f);
        if (ElideRight(line, verTxW, px11, 400) != line) tips_.push_back({ env.x + 180.0f, ry, verTxW, 30.0f, line });
        d.Text(ElideRight(line, verTxW, px11, 400), env.x + 180.0f, ry, verTxW, 30.0f, col, px11, 400, 0, 2);
        DrawButton(d, verBtn, btn, btnKind, btnId != 0 && hover_ == btnId, btnDisabled);
        if (btnId != 0) hits_.push_back({ verBtn, btnId });
      }
      ry += 48.0f;
      // GeoIP 数据（Country.mmdb / geoip.dat / geosite.dat）+ 检查更新 / 更新（来源 MetaCubeX/meta-rules-dat）
      {
        d.Text(i18n::T("settings.geoip"), env.x + 20.0f, ry, 150.0f, 30.0f, W(theme::TEXT), px13, 400, 0, 2);
        auto mb = [](long long b) {
          wchar_t buf[32] = { 0 };
          swprintf_s(buf, L"%.1f MB", static_cast<double>(b) / (1024.0 * 1024.0));
          return std::wstring(buf);
        };
        std::wstring line = i18n::T("settings.geo_unchecked");
        WinColor col = W(theme::MUTED);
        std::wstring btn = i18n::T("settings.check_update");
        int btnKind = 1;
        bool btnDisabled = false;
        int btnId = kHitGeoCheck;
        float btnW = 92.0f;
        switch (s.geo_update_state) {
          case 1:
            line = i18n::T("settings.checking_update");
            btn = i18n::T("settings.checking");
            btnDisabled = true;
            btnId = 0;
            break;
          case 2:
            line = i18n::TF("settings.geo_latest", { s.geo_latest_version });
            break;
          case 3:
            line = i18n::TF("settings.geo_update_avail", { s.geo_latest_version });
            col = W(theme::AMBER);
            btn = i18n::T("settings.update_data");
            btnKind = 0;
            btnId = kHitGeoUpdate;
            break;
          case 4: {
            const int pct = static_cast<int>(s.geo_update_progress * 100.0f + 0.5f);
            line = i18n::TF("settings.geo_updating", { std::to_wstring(pct), mb(s.geo_update_done), mb(s.geo_update_total) });
            btn = i18n::TF("settings.geo_updating_btn", { std::to_wstring(pct) });
            btnDisabled = true;
            btnId = 0;
            btnW = 112.0f;
            break;
          }
          case 5:
            line = i18n::TF("settings.failed", { s.geo_update_msg.empty() ? i18n::T("settings.net_error") : s.geo_update_msg });
            col = W(theme::RED);
            btn = i18n::T("settings.retry");
            btnId = kHitGeoCheck;
            btnW = 72.0f;
            break;
          default:
            break;
        }
        btnW = std::max(btnW, FitButtonW(d, btn, btnKind == 0 ? 600 : 400, 0.0f));
        const RectF geoBtn{ env.x + cw - 20.0f - btnW, ry + 1.0f, btnW, 28.0f };
        const float geoW = std::max(80.0f, geoBtn.x - (env.x + 180.0f) - 10.0f);
        if (ElideRight(line, geoW, px11, 400) != line) tips_.push_back({ env.x + 180.0f, ry, geoW, 30.0f, line });
        d.Text(ElideRight(line, geoW, px11, 400), env.x + 180.0f, ry, geoW, 30.0f, col, px11, 400, 0, 2);
        DrawButton(d, geoBtn, btn, btnKind, btnId != 0 && hover_ == btnId, btnDisabled);
        if (btnId != 0) hits_.push_back({ geoBtn, btnId });
      }
      ry += 48.0f;
      d.Text(i18n::T("settings.about"), env.x + 20.0f, ry, 150.0f, 26.0f, W(theme::TEXT), px13, 400, 0, 2);
      DrawAboutBlock(&d, env.x + 180.0f, ry, cw - 200.0f, s, px11, &hits_, hover_);
      y += h + 12.0f;
    }

    clip.Close();
    const float contentH = (y + scroll_) - top;
    maxScroll_ = std::max(0.0f, contentH - viewH);
    scroll_ = std::clamp(scroll_, 0.0f, maxScroll_);
    sb_ = DrawVScrollbar(d, env.x + env.w, top, viewH, contentH, scroll_);

    // ---- TUN 栈说明浮层（TIP）----
    if (stackTip_) {
      const float tw = std::min(cw - 40.0f, 640.0f);
      const float tx = env.x + cw - 20.0f - tw;
      const float ty = stackTipY_;
      const float th = 212.0f;
      d.FillRound(tx, ty, tw, th, 10.0f, Rgb(0x151D2C));
      d.StrokeRound(tx, ty, tw, th, 10.0f, Rgb(0x2E3A4F), 1.0f);
      d.Text(i18n::T("settings.tun_tip_title"), tx + 16.0f, ty + 10.0f, tw - 32.0f, 22.0f, W(theme::TEXT), d.Px(12), 600, 0, 2);
      float ly = ty + 38.0f;
      d.TextWrapped(i18n::T("settings.tun_tip_system"), tx + 16.0f,
                    ly, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      ly += 48.0f;
      d.TextWrapped(i18n::T("settings.tun_tip_gvisor"),
                    tx + 16.0f, ly, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      ly += 48.0f;
      d.TextWrapped(i18n::T("settings.tun_tip_mixed"), tx + 16.0f,
                    ly, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      d.Text(i18n::T("settings.tip_close"), tx + 16.0f, ty + th - 26.0f, tw - 32.0f, 18.0f, W(theme::DIM), d.Px(10), 400, 0, 2);
    }

    // ---- 系统代理绕过说明浮层（TIP）----
    if (bypassTip_) {
      const float tw = std::min(cw - 40.0f, 640.0f);
      const float tx = env.x + cw - 20.0f - tw;
      const float ty = bypassTipY_;
      const float th = 166.0f;
      d.FillRound(tx, ty, tw, th, 10.0f, Rgb(0x151D2C));
      d.StrokeRound(tx, ty, tw, th, 10.0f, Rgb(0x2E3A4F), 1.0f);
      d.Text(i18n::T("settings.bypass_tip_title"), tx + 16.0f, ty + 10.0f, tw - 32.0f, 22.0f, W(theme::TEXT), d.Px(12), 600, 0, 2);
      d.TextWrapped(i18n::T("settings.bypass_tip_1"), tx + 16.0f,
                    ty + 38.0f, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      d.TextWrapped(i18n::T("settings.bypass_tip_2"),
                    tx + 16.0f, ty + 84.0f, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      d.Text(i18n::T("settings.tip_close"), tx + 16.0f, ty + th - 24.0f, tw - 32.0f, 18.0f, W(theme::DIM), d.Px(10), 400, 0, 2);
    }

    if (confirmSvc_ != 0) {
      if (confirmSvc_ == 1) {
        DrawModal(d, env, i18n::T("settings.install_svc_title"), i18n::T("settings.install_svc_body"), i18n::T("common.cancel"),
                  i18n::T("settings.install_btn"), false, hits_, kHitModalCancel, kHitModalOk);
      } else {
        DrawModal(d, env, i18n::T("settings.uninstall_svc_title"), i18n::T("settings.uninstall_svc_body"), i18n::T("common.cancel"),
                  i18n::T("settings.uninstall_btn"), true, hits_, kHitModalCancel, kHitModalOk);
      }
    }
  }

  bool OnClick(float x, float y) override {
    const int id = HitAt(x, y);
    AppController& app = AppController::Instance();
    if (confirmSvc_ != 0) {
      if (id == kHitModalCancel) { confirmSvc_ = 0; return true; }
      if (id == kHitModalOk) {
        if (confirmSvc_ == 1) app.InstallService();
        else app.UninstallService();
        confirmSvc_ = 0;
        return true;
      }
      return true;
    }
    if (stackTip_ || bypassTip_) {
      stackTip_ = false;  // 点任意处关闭说明浮层
      bypassTip_ = false;
      return true;
    }
    if (id >= kHitAboutLinkBase && id < kHitAboutLinkBase + 16) {
      const wchar_t* url = AboutLinkUrl(id - kHitAboutLinkBase);
      if (url) ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
      return true;
    }
    if (id == kHitTunTip) { stackTip_ = true; bypassTip_ = false; return true; }
    if (id == kHitBypassTip) { bypassTip_ = true; stackTip_ = false; return true; }
    if (id == kHitPerfTcp || id == kHitPerfGeo || id == kHitPerfProc || id == kHitPerfIpv6 || id == kHitPerfLog) {
      if (focus_ == 1) SubmitPort();
      else if (focus_ == 2) SubmitBypass();
      focus_ = 0;
      AppSnapshot s = app.Snapshot();
      Settings ns = s.settings;
      if (id == kHitPerfTcp) ns.perf_tcp_concurrent = !ns.perf_tcp_concurrent;
      else if (id == kHitPerfGeo) ns.perf_geodata_standard = !ns.perf_geodata_standard;
      else if (id == kHitPerfProc) ns.perf_find_process_off = !ns.perf_find_process_off;
      else if (id == kHitPerfIpv6) ns.perf_disable_ipv6 = !ns.perf_disable_ipv6;
      else ns.log_level = (ns.log_level == L"info") ? L"warning" : L"info";
      app.ApplySettings(ns);
      return true;
    }
    if (id == kHitCoreCheck) { app.CheckCoreUpdate(true); return true; }
    if (id == kHitCoreDownload) { app.DownloadCoreUpdate(); return true; }
    if (id == kHitCoreInstall) { app.InstallCoreUpdate(); return true; }
    if (id == kHitGeoCheck) { app.CheckGeoUpdate(true); return true; }
    if (id == kHitGeoUpdate) { app.UpdateGeoData(); return true; }
    if (sb_.HitTrack(x, y)) {
      sbDrag_ = true;
      sbGrab_ = sb_.HitThumb(x, y) ? (y - sb_.thumb.y) : sb_.thumb.h * 0.5f;
      scroll_ = std::clamp(sb_.ScrollForY(y, sbGrab_), 0.0f, sb_.maxScroll);
      return true;
    }
    if (id == 0) {
      if (focus_ == 1) SubmitPort();
      else if (focus_ == 2) SubmitBypass();
      focus_ = 0;
      return false;
    }
    if (id == kHitPortInput) {
      focus_ = 1;
      portEd_.Reset(InputIndexAt(portText_, portR_, x, inPx_));
      portEd_.drag = true;
      return true;
    }
    if (id == kHitBypassInput) {
      focus_ = 2;
      bypEd_.Reset(InputIndexAt(bypassText_, bypR_, x, inPx_));
      bypEd_.drag = true;
      return true;
    }
    if (id == kHitAllowLan || id == kHitAutoLaunch || id == kHitSilentStart || id == kHitDedup) {
      if (focus_ == 1) SubmitPort();
      else if (focus_ == 2) SubmitBypass();
      focus_ = 0;
      AppSnapshot s = app.Snapshot();
      Settings ns = s.settings;
      if (id == kHitAllowLan) ns.allow_lan = !ns.allow_lan;
      else if (id == kHitAutoLaunch) ns.auto_launch = !ns.auto_launch;
      else if (id == kHitSilentStart) ns.silent_start = !ns.silent_start;
      else ns.dedup_group = !ns.dedup_group;
      app.ApplySettings(ns);
      return true;
    }
    if (id >= kHitTunStackBase && id < kHitTunStackBase + 3) {
      AppSnapshot s = app.Snapshot();
      Settings ns = s.settings;
      ns.tun_stack = id == kHitTunStackBase ? L"system" : (id == kHitTunStackBase + 1 ? L"gvisor" : L"mixed");
      app.ApplySettings(ns);
      return true;
    }
    if (id == kHitSysProxyRow || id == kHitTunRow) {
      if (focus_ == 1) SubmitPort();
      else if (focus_ == 2) SubmitBypass();
      focus_ = 0;
      const AppSnapshot s = app.Snapshot();
      if (id == kHitSysProxyRow) app.SetSystemProxy(!s.system_proxy);
      else app.SetTun(!s.tun);
      return true;
    }
    if (id == kHitSvcInstall) { confirmSvc_ = 1; return true; }
    if (id == kHitSvcUninstall) { confirmSvc_ = 2; return true; }
    if (id == kHitOpenDataDir) {
      const AppSnapshot s = app.Snapshot();
      ShellExecuteW(nullptr, L"open", s.data_dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      return true;
    }
    if (id == kHitLangZh || id == kHitLangEn) {
      const AppSnapshot s = app.Snapshot();
      Settings ns = s.settings;
      ns.language = (id == kHitLangZh) ? L"zh-CN" : L"en-US";
      app.ApplySettings(ns);
      if (cb_.invalidate) cb_.invalidate();
      return true;
    }
    if (id >= kHitNoticeBase) { app.DismissNotice(id - kHitNoticeBase); return true; }
    if (focus_ == 1) SubmitPort();
    else if (focus_ == 2) SubmitBypass();
    focus_ = 0;
    return false;
  }

  bool OnMouseMove(float x, float y) override {
    if (focus_ == 1 && portEd_.drag) {
      portEd_.caret = InputIndexAt(portText_, portR_, x, inPx_);
      return true;
    }
    if (focus_ == 2 && bypEd_.drag) {
      bypEd_.caret = InputIndexAt(bypassText_, bypR_, x, inPx_);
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
    if (portEd_.drag || bypEd_.drag) {
      portEd_.drag = false;
      bypEd_.drag = false;
      return true;
    }
    if (sbDrag_) { sbDrag_ = false; return true; }
    return false;
  }

  bool OnWheel(float delta) override {
    if (maxScroll_ <= 0.0f) return false;
    const float before = scroll_;
    scroll_ = std::clamp(scroll_ - delta / 120.0f * 60.0f, 0.0f, maxScroll_);
    return scroll_ != before;
  }

  bool HandAt(float x, float y) const override { return HitAt(x, y) != 0; }

  bool OnPaste(const std::wstring& text) override {
    if (focus_ == 0) return false;
    std::wstring& buf = (focus_ == 1) ? portText_ : bypassText_;
    InputEdit& ed = (focus_ == 1) ? portEd_ : bypEd_;
    static const std::function<bool(wchar_t)> digitsOnly = [](wchar_t c) { return c >= L'0' && c <= L'9'; };
    return InputEditPaste(ed, buf, text, focus_ == 1 ? digitsOnly : nullptr, focus_ == 1 ? 5 : 0);
  }

  bool OnKey(unsigned vk, wchar_t ch) override {
    if (focus_ == 0) return false;
    std::wstring& buf = (focus_ == 1) ? portText_ : bypassText_;
    InputEdit& ed = (focus_ == 1) ? portEd_ : bypEd_;
    if (vk == VK_ESCAPE) {
      focus_ = 0;
      ed.drag = false;
      errText_.clear();
      return true;
    }
    if (vk == VK_RETURN) {
      if (focus_ == 1) SubmitPort();
      else SubmitBypass();
      return true;
    }
    static const std::function<bool(wchar_t)> digitsOnly = [](wchar_t c) { return c >= L'0' && c <= L'9'; };
    return InputEditKey(ed, buf, vk, ch, inPx_, focus_ == 1 ? digitsOnly : nullptr, focus_ == 1 ? 5 : 0);
  }

 private:
  void SubmitPort() {
    wchar_t* end = nullptr;
    errno = 0;
    const long v = wcstol(portText_.c_str(), &end, 10);
    // 必须整串都是数字（"7897x" 之类拒绝），且不溢出、在 1..65535
    if (end == portText_.c_str() || *end != L'\0' || errno == ERANGE || v < 1 || v > 65535) {
      errText_ = i18n::T("settings.port_invalid");
      return;
    }
    errText_.clear();
    focus_ = 0;
    AppSnapshot s = AppController::Instance().Snapshot();
    Settings ns = s.settings;
    ns.mixed_port = static_cast<int>(v);
    AppController::Instance().ApplySettings(ns);
  }

  void SubmitBypass() {
    focus_ = 0;
    AppSnapshot s = AppController::Instance().Snapshot();
    Settings ns = s.settings;
    ns.system_proxy_bypass = bypassText_;
    AppController::Instance().ApplySettings(ns);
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
  int focus_ = 0;
  int confirmSvc_ = 0;
  bool stackTip_ = false;
  float stackTipY_ = 0.0f;
  bool bypassTip_ = false;
  float bypassTipY_ = 0.0f;
  std::wstring portText_;
  std::wstring bypassText_;
  InputEdit portEd_, bypEd_;   // 端口 / 绕过输入框的光标与选区
  RectF portR_{}, bypR_{};     // 输入框矩形（点击定位光标用）
  int inPx_ = 12;              // 输入框字号（与 DrawInputBox 的 d.Px(12) 一致）
  std::wstring errText_;
  float scroll_ = 0.0f, maxScroll_ = 0.0f;
  ScrollBarGeom sb_;
  bool sbDrag_ = false;
  float sbGrab_ = 0.0f;
};

}  // namespace

std::unique_ptr<Page> CreateSettingsPage(PageCallbacks cb) { return std::make_unique<SettingsPage>(std::move(cb)); }

}  // namespace cvs::ui

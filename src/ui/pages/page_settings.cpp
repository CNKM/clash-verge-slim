// Clash Verge Native · 设置页（U01，按 D01 规格）
#include <algorithm>
#include <cstdlib>
#include <utility>

#include "ui/pages/pages_common.h"

namespace cvn::ui {

namespace {

using winrt::Microsoft::Graphics::Canvas::CanvasDrawingSession;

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
    cvn::ui::Draw d(ds, DeviceFromSession(ds), env.fontScale, env.w, env.h);
    const AppSnapshot s = AppController::Instance().Snapshot();
    const Settings& st = s.settings;
    const float cw = env.w;
    if (focus_ != 1) portText_ = std::to_wstring(st.mixed_port);
    if (focus_ != 2) bypassText_ = st.system_proxy_bypass;

    d.Text(L"设置", env.x, env.y, 120.0f, 30.0f, W(theme::TEXT), d.Px(20), 600, 0, 2);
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
      if (hover_ == 21) d.FillRound(row1.x + 2.0f, row1.y + 2.0f, row1.w - 4.0f, row1.h - 4.0f, 8.0f, WhiteHoverBg());
      if (hover_ == 22) d.FillRound(row2.x + 2.0f, row2.y + 2.0f, row2.w - 4.0f, row2.h - 4.0f, 8.0f, WhiteHoverBg());
      d.DrawLine(env.x + 20.0f, y + h * 0.5f, env.x + cw - 20.0f, y + h * 0.5f, W(theme::BORDER), 1.0f);

      d.Text(L"系统代理", env.x + 20.0f, row1.y + 8.0f, 200.0f, 24.0f, W(theme::TEXT), px13, 600, 0, 2);
      const std::wstring spSub =
          s.system_proxy ? (L"已开启 · 127.0.0.1:" + std::to_wstring(s.mixed_port)) : L"已关闭";
      d.Text(spSub, env.x + 20.0f, row1.y + 32.0f, cw - 100.0f, 20.0f, s.system_proxy ? W(theme::GREEN) : W(theme::MUTED),
             px11, 400, 0, 2);
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, row1.y + (row1.h - 22.0f) * 0.5f, s.system_proxy);
      hits_.push_back({ row1, 21 });

      d.Text(L"TUN 模式", env.x + 20.0f, row2.y + 8.0f, 200.0f, 24.0f, W(theme::TEXT), px13, 600, 0, 2);
      std::wstring tunSub;
      WinColor tunSubCol = W(theme::MUTED);
      if (s.tun) {
        tunSub = L"已开启 · 服务模式";
        tunSubCol = W(theme::GREEN);
      } else if (s.service_state == 3) {
        tunSub = L"已关闭 · TUN 服务运行中";
      } else if (s.service_state == 2) {
        tunSub = L"已关闭 · TUN 服务已安装（未运行）";
        tunSubCol = W(theme::AMBER);
      } else if (s.service_state == 1) {
        tunSub = L"已关闭 · TUN 服务未安装";
      } else {
        tunSub = L"已关闭 · 正在检测 TUN 服务…";
        tunSubCol = W(theme::DIM);
      }
      d.Text(tunSub, env.x + 20.0f, row2.y + 32.0f, cw - 220.0f, 20.0f, tunSubCol, px11, 400, 0, 2);
      hits_.push_back({ row2, 22 });
      const RectF svcBtn{ env.x + cw - 16.0f - 40.0f - 12.0f - 84.0f, row2.y + (row2.h - 26.0f) * 0.5f, 84.0f, 26.0f };
      if (s.service_state == 3 || s.service_state == 2) {
        DrawButton(d, svcBtn, L"卸载", 2, hover_ == 19, false);
        hits_.push_back({ svcBtn, 19 });
      } else if (s.service_state == 1) {
        DrawButton(d, svcBtn, L"安装服务", 0, hover_ == 18, false);
        hits_.push_back({ svcBtn, 18 });
      }
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, row2.y + (row2.h - 22.0f) * 0.5f, s.tun);
      y += h + 12.0f;
    }

    // ---- 基础 ----
    {
      const float h = 280.0f;
      DrawCard(d, env.x, y, cw, h);
      d.Text(L"基础", env.x + 20.0f, y + 10.0f, 120.0f, 22.0f, W(theme::MUTED), px11, 600, 0, 2);

      // 混合端口
      float ry = y + 36.0f;
      d.Text(L"混合端口", env.x + 20.0f, ry, 160.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      const RectF portR{ env.x + 180.0f, ry + 2.0f, 110.0f, 32.0f };
      DrawInputBox(d, portR, portText_, L"7897", focus_ == 1);
      hits_.push_back({ portR, 10 });
      d.Text(errText_.empty() ? L"1–65535" : errText_, portR.right() + 10.0f, ry, 200.0f, 36.0f,
             errText_.empty() ? W(theme::DIM) : W(theme::RED), px10, 400, 0, 2);
      d.DrawLine(env.x + 20.0f, ry + 42.0f, env.x + cw - 20.0f, ry + 42.0f, W(theme::BORDER), 1.0f);

      // 允许局域网
      ry += 48.0f;
      d.Text(L"允许局域网连接", env.x + 20.0f, ry, 200.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      d.Text(L"同一局域网设备可连接此代理", env.x + 180.0f, ry, cw - 300.0f, 36.0f, W(theme::DIM), px10, 400, 0, 2);
      const RectF sw1{ env.x + cw - 16.0f - 40.0f, ry + 7.0f, 40.0f, 22.0f };
      DrawSwitch(d, sw1.x, sw1.y, st.allow_lan);
      hits_.push_back({ RectF{ env.x, ry, cw, 40.0f }, 11 });
      d.DrawLine(env.x + 20.0f, ry + 42.0f, env.x + cw - 20.0f, ry + 42.0f, W(theme::BORDER), 1.0f);

      // TUN 栈（带 ? 说明浮层）
      ry += 48.0f;
      d.Text(L"TUN 栈", env.x + 20.0f, ry, 160.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      const RectF segR{ env.x + 180.0f, ry + 2.0f, 240.0f, 32.0f };
      int sel = 0;
      if (st.tun_stack == L"gvisor") sel = 1;
      else if (st.tun_stack == L"mixed") sel = 2;
      DrawSegmented(d, segR, { L"系统", L"gVisor", L"混合" }, sel, true);
      const float iw = segR.w / 3.0f;
      for (int i = 0; i < 3; ++i) hits_.push_back({ RectF{ segR.x + iw * i, segR.y, iw, segR.h }, 13 + i });
      const float qcx = segR.right() + 24.0f, qcy = ry + 18.0f;
      if (stackTip_) d.FillCircle(qcx, qcy, 12.0f, AccentSoftBg());
      else if (hover_ == 40) d.FillCircle(qcx, qcy, 12.0f, WhiteHoverBg());
      d.DrawCircle(qcx, qcy, 11.0f, stackTip_ ? W(theme::ACCENT) : W(theme::BORDER), 1.0f);
      d.Text(L"?", qcx - 12.0f, qcy - 12.0f, 24.0f, 24.0f, stackTip_ ? W(theme::ACCENT) : W(theme::MUTED), px11, 600, 2, 2);
      hits_.push_back({ RectF{ qcx - 13.0f, qcy - 13.0f, 26.0f, 26.0f }, 40 });
      stackTipY_ = ry + 44.0f;
      d.DrawLine(env.x + 20.0f, ry + 42.0f, env.x + cw - 20.0f, ry + 42.0f, W(theme::BORDER), 1.0f);

      // 系统代理绕过（带 ? 说明浮层）
      ry += 48.0f;
      const std::wstring bypLabel = L"系统代理绕过";
      d.Text(bypLabel, env.x + 20.0f, ry, 160.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      const float bqcx = env.x + 20.0f + MeasureText(bypLabel, px13, 400) + 18.0f, bqcy = ry + 18.0f;
      if (bypassTip_) d.FillCircle(bqcx, bqcy, 12.0f, AccentSoftBg());
      else if (hover_ == 41) d.FillCircle(bqcx, bqcy, 12.0f, WhiteHoverBg());
      d.DrawCircle(bqcx, bqcy, 11.0f, bypassTip_ ? W(theme::ACCENT) : W(theme::BORDER), 1.0f);
      d.Text(L"?", bqcx - 12.0f, bqcy - 12.0f, 24.0f, 24.0f, bypassTip_ ? W(theme::ACCENT) : W(theme::MUTED), px11, 600, 2, 2);
      hits_.push_back({ RectF{ bqcx - 13.0f, bqcy - 13.0f, 26.0f, 26.0f }, 41 });
      bypassTipY_ = ry + 44.0f;
      const RectF bypR{ env.x + 180.0f, ry + 2.0f, cw - 180.0f - 20.0f, 32.0f };
      DrawInputBox(d, bypR, bypassText_, L"<local>;localhost;127.*;10.*;172.16.*;192.168.*;169.254.*", focus_ == 2);
      hits_.push_back({ bypR, 12 });
      d.DrawLine(env.x + 20.0f, ry + 42.0f, env.x + cw - 20.0f, ry + 42.0f, W(theme::BORDER), 1.0f);

      // 去重节点分组（只列不重复节点，自动排第一组）
      ry += 48.0f;
      d.Text(L"去重节点分组", env.x + 20.0f, ry, 200.0f, 36.0f, W(theme::TEXT), px13, 400, 0, 2);
      d.Text(L"只列不重复的节点，自动排在第一组", env.x + 180.0f, ry, cw - 300.0f, 36.0f, W(theme::DIM), px10, 400, 0, 2);
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, ry + 7.0f, st.dedup_group);
      hits_.push_back({ RectF{ env.x, ry, cw, 40.0f }, 23 });
      y += h + 12.0f;
    }

    // ---- 启动 ----
    {
      const float h = 132.0f;
      DrawCard(d, env.x, y, cw, h);
      d.Text(L"启动", env.x + 20.0f, y + 10.0f, 120.0f, 22.0f, W(theme::MUTED), px11, 600, 0, 2);
      float ry = y + 36.0f;
      d.Text(L"开机自启", env.x + 20.0f, ry, 200.0f, 30.0f, W(theme::TEXT), px13, 400, 0, 2);
      d.Text(L"登录 Windows 后自动启动", env.x + 180.0f, ry, cw - 300.0f, 30.0f, W(theme::DIM), px10, 400, 0, 2);
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, ry + 4.0f, st.auto_launch);
      hits_.push_back({ RectF{ env.x, ry, cw, 34.0f }, 16 });
      ry += 48.0f;
      d.Text(L"静默启动", env.x + 20.0f, ry, 200.0f, 30.0f, W(theme::TEXT), px13, 400, 0, 2);
      d.Text(L"启动时只显示托盘图标，不弹出主窗口", env.x + 180.0f, ry, cw - 300.0f, 30.0f, W(theme::DIM), px10, 400, 0, 2);
      DrawSwitch(d, env.x + cw - 16.0f - 40.0f, ry + 4.0f, st.silent_start);
      hits_.push_back({ RectF{ env.x, ry, cw, 34.0f }, 17 });
      y += h + 12.0f;
    }

    // ---- 其他 ----
    {
      const float h = 220.0f;
      DrawCard(d, env.x, y, cw, h);
      d.Text(L"其他", env.x + 20.0f, y + 10.0f, 120.0f, 22.0f, W(theme::MUTED), px11, 600, 0, 2);
      float ry = y + 36.0f;
      d.Text(L"数据目录", env.x + 20.0f, ry, 120.0f, 32.0f, W(theme::TEXT), px13, 400, 0, 2);
      const float ddW = cw - 20.0f - 180.0f - 90.0f;
      if (ElideMiddle(s.data_dir, ddW, px10, 400) != s.data_dir) tips_.push_back({ env.x + 130.0f, ry, ddW, 32.0f, s.data_dir });
      d.Text(ElideMiddle(s.data_dir, ddW, px10, 400), env.x + 130.0f, ry, ddW, 32.0f, W(theme::MUTED), px10, 400, 0, 2);
      const RectF openR{ env.x + cw - 20.0f - 72.0f, ry + 1.0f, 72.0f, 30.0f };
      DrawButton(d, openR, L"打开", 1, hover_ == 20, false);
      hits_.push_back({ openR, 20 });
      ry += 48.0f;
      // 核心版本 + 检查更新 / 下载 / 安装（文字与按钮随内核更新状态切换）
      {
        d.Text(L"核心版本", env.x + 20.0f, ry, 110.0f, 30.0f, W(theme::TEXT), px13, 400, 0, 2);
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
            line = cur + L" · 正在检查更新…";
            btn = L"检查中…";
            btnDisabled = true;
            break;
          case 2:
            line = cur + L" · 已是最新";
            btn = L"检查更新";
            btnId = 42;
            break;
          case 3:
            line = cur + L" → " + s.core_latest_version + L" 可用";
            col = W(theme::AMBER);
            btn = L"下载更新";
            btnKind = 0;
            btnId = 43;
            break;
          case 4: {
            const int pct = static_cast<int>(s.core_update_progress * 100.0f + 0.5f);
            line = s.core_latest_version + L" · 下载中 " + std::to_wstring(pct) + L"%（" + mb(s.core_update_done) + L" / " +
                   mb(s.core_update_total) + L"）";
            btn = L"下载中 " + std::to_wstring(pct) + L"%";
            btnDisabled = true;
            btnW = 112.0f;
            break;
          }
          case 5:
            if (s.tun) {
              line = s.core_latest_version + L" 已下载 · 请先关闭 TUN 再安装";
              col = W(theme::AMBER);
              btn = L"安装并重启核心";
              btnDisabled = true;
              btnW = 128.0f;
            } else {
              line = s.core_latest_version + L" 已下载并校验，等待安装";
              col = W(theme::AMBER);
              btn = L"安装并重启核心";
              btnKind = 0;
              btnId = 44;
              btnW = 128.0f;
            }
            break;
          case 6:
            line = L"正在安装 " + s.core_latest_version + L"…";
            btn = L"安装中…";
            btnDisabled = true;
            btnW = 128.0f;
            break;
          case 7:
            line = s.core_latest_version.empty()
                       ? L"未找到内核 verge-mihomo.exe"
                       : (L"未找到内核 verge-mihomo.exe（可下载 " + s.core_latest_version + L"）");
            col = W(theme::RED);
            btn = L"下载内核";
            btnKind = 0;
            btnId = 43;
            btnW = 92.0f;
            break;
          case 8:
            line = L"失败：" + (s.core_update_msg.empty() ? L"网络错误" : s.core_update_msg);
            col = W(theme::RED);
            btn = L"重试";
            btnId = 42;
            btnW = 72.0f;
            break;
          default:
            line = cur;
            btn = L"检查更新";
            btnId = 42;
            break;
        }
        const RectF verBtn{ env.x + cw - 20.0f - btnW, ry + 1.0f, btnW, 28.0f };
        const float verTxW = std::max(80.0f, verBtn.x - (env.x + 130.0f) - 10.0f);
        if (ElideRight(line, verTxW, px11, 400) != line) tips_.push_back({ env.x + 130.0f, ry, verTxW, 30.0f, line });
        d.Text(ElideRight(line, verTxW, px11, 400), env.x + 130.0f, ry, verTxW, 30.0f, col, px11, 400, 0, 2);
        DrawButton(d, verBtn, btn, btnKind, btnId != 0 && hover_ == btnId, btnDisabled);
        if (btnId != 0) hits_.push_back({ verBtn, btnId });
      }
      ry += 48.0f;
      // GeoIP 数据（Country.mmdb / geoip.dat / geosite.dat）+ 检查更新 / 更新（来源 MetaCubeX/meta-rules-dat）
      {
        d.Text(L"GeoIP 数据", env.x + 20.0f, ry, 110.0f, 30.0f, W(theme::TEXT), px13, 400, 0, 2);
        auto mb = [](long long b) {
          wchar_t buf[32] = { 0 };
          swprintf_s(buf, L"%.1f MB", static_cast<double>(b) / (1024.0 * 1024.0));
          return std::wstring(buf);
        };
        std::wstring line = L"未检查";
        WinColor col = W(theme::MUTED);
        std::wstring btn = L"检查更新";
        int btnKind = 1;
        bool btnDisabled = false;
        int btnId = 45;
        float btnW = 92.0f;
        switch (s.geo_update_state) {
          case 1:
            line = L"正在检查更新…";
            btn = L"检查中…";
            btnDisabled = true;
            btnId = 0;
            break;
          case 2:
            line = L"数据 " + s.geo_latest_version + L" · 已是最新";
            break;
          case 3:
            line = L"→ " + s.geo_latest_version + L" 可用";
            col = W(theme::AMBER);
            btn = L"更新数据";
            btnKind = 0;
            btnId = 46;
            break;
          case 4: {
            const int pct = static_cast<int>(s.geo_update_progress * 100.0f + 0.5f);
            line = L"更新中 " + std::to_wstring(pct) + L"%（" + mb(s.geo_update_done) + L" / " + mb(s.geo_update_total) +
                   L"）";
            btn = L"更新中 " + std::to_wstring(pct) + L"%";
            btnDisabled = true;
            btnId = 0;
            btnW = 112.0f;
            break;
          }
          case 5:
            line = L"失败：" + (s.geo_update_msg.empty() ? L"网络错误" : s.geo_update_msg);
            col = W(theme::RED);
            btn = L"重试";
            btnId = 45;
            btnW = 72.0f;
            break;
          default:
            break;
        }
        const RectF geoBtn{ env.x + cw - 20.0f - btnW, ry + 1.0f, btnW, 28.0f };
        const float geoW = std::max(80.0f, geoBtn.x - (env.x + 130.0f) - 10.0f);
        if (ElideRight(line, geoW, px11, 400) != line) tips_.push_back({ env.x + 130.0f, ry, geoW, 30.0f, line });
        d.Text(ElideRight(line, geoW, px11, 400), env.x + 130.0f, ry, geoW, 30.0f, col, px11, 400, 0, 2);
        DrawButton(d, geoBtn, btn, btnKind, btnId != 0 && hover_ == btnId, btnDisabled);
        if (btnId != 0) hits_.push_back({ geoBtn, btnId });
      }
      ry += 48.0f;
      d.Text(L"关于", env.x + 20.0f, ry, 120.0f, 26.0f, W(theme::TEXT), px13, 400, 0, 2);
      const std::wstring about = L"Clash Verge Native " + s.app_version + L" · 基于 clash-verge-rev 的非官方衍生 · GPL-3.0";
      if (ElideRight(about, cw - 150.0f, px11, 400) != about) tips_.push_back({ env.x + 130.0f, ry, cw - 150.0f, 26.0f, about });
      d.Text(about, env.x + 130.0f, ry, cw - 150.0f, 26.0f, W(theme::MUTED), px11, 400, 0, 2);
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
      d.Text(L"TUN 栈说明", tx + 16.0f, ty + 10.0f, tw - 32.0f, 22.0f, W(theme::TEXT), d.Px(12), 600, 0, 2);
      float ly = ty + 38.0f;
      d.TextWrapped(L"系统：Windows 内核 TCP/IP 协议栈，速度最快、CPU 占用最低；绝大多数场景首选（默认）。", tx + 16.0f,
                    ly, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      ly += 48.0f;
      d.TextWrapped(L"gVisor：用户态协议栈，兼容性最好、不依赖系统栈；吞吐与 CPU 开销略差，适合系统栈异常或与其它网络软件冲突时使用。",
                    tx + 16.0f, ly, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      ly += 48.0f;
      d.TextWrapped(L"混合：TCP 走系统栈、UDP 走 gVisor，兼顾速度与 UDP 兼容；适合游戏、语音等 UDP 流量较多的场景。", tx + 16.0f,
                    ly, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      d.Text(L"点击任意处关闭", tx + 16.0f, ty + th - 26.0f, tw - 32.0f, 18.0f, W(theme::DIM), d.Px(10), 400, 0, 2);
    }

    // ---- 系统代理绕过说明浮层（TIP）----
    if (bypassTip_) {
      const float tw = std::min(cw - 40.0f, 640.0f);
      const float tx = env.x + cw - 20.0f - tw;
      const float ty = bypassTipY_;
      const float th = 166.0f;
      d.FillRound(tx, ty, tw, th, 10.0f, Rgb(0x151D2C));
      d.StrokeRound(tx, ty, tw, th, 10.0f, Rgb(0x2E3A4F), 1.0f);
      d.Text(L"系统代理绕过说明", tx + 16.0f, ty + 10.0f, tw - 32.0f, 22.0f, W(theme::TEXT), d.Px(12), 600, 0, 2);
      d.TextWrapped(L"写入 Windows 系统代理的「对于下列字符开头的地址不使用代理服务器」列表，用分号分隔；命中的地址直连、不走代理。", tx + 16.0f,
                    ty + 38.0f, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      d.TextWrapped(L"常用值：<local> 本地地址；localhost；127.*；10.*；172.16.*；192.168.*；169.254.*（内网/局域网）。修改后需重新开启系统代理生效。",
                    tx + 16.0f, ty + 84.0f, tw - 32.0f, 46.0f, W(theme::MUTED), d.Px(10));
      d.Text(L"点击任意处关闭", tx + 16.0f, ty + th - 24.0f, tw - 32.0f, 18.0f, W(theme::DIM), d.Px(10), 400, 0, 2);
    }

    if (confirmSvc_ != 0) {
      if (confirmSvc_ == 1) {
        DrawModal(d, env, L"安装服务",
                  L"将安装 Windows 服务「Clash Verge Native Service」，安装过程需要管理员权限。安装后即可开启 TUN 模式。",
                  L"取消", L"安装", false, hits_, 30, 31);
      } else {
        DrawModal(d, env, L"卸载服务", L"卸载服务会先停止正在运行的核心，并关闭 TUN 模式。确定继续吗？", L"取消", L"卸载",
                  true, hits_, 30, 31);
      }
    }
  }

  bool OnClick(float x, float y) override {
    const int id = HitAt(x, y);
    AppController& app = AppController::Instance();
    if (confirmSvc_ != 0) {
      if (id == 30) { confirmSvc_ = 0; return true; }
      if (id == 31) {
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
    if (id == 40) { stackTip_ = true; bypassTip_ = false; return true; }
    if (id == 41) { bypassTip_ = true; stackTip_ = false; return true; }
    if (id == 42) { app.CheckCoreUpdate(true); return true; }
    if (id == 43) { app.DownloadCoreUpdate(); return true; }
    if (id == 44) { app.InstallCoreUpdate(); return true; }
    if (id == 45) { app.CheckGeoUpdate(true); return true; }
    if (id == 46) { app.UpdateGeoData(); return true; }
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
    if (id == 10) { focus_ = 1; return true; }
    if (id == 12) { focus_ = 2; return true; }
    if (id == 11 || id == 16 || id == 17 || id == 23) {
      if (focus_ == 1) SubmitPort();
      else if (focus_ == 2) SubmitBypass();
      focus_ = 0;
      AppSnapshot s = app.Snapshot();
      Settings ns = s.settings;
      if (id == 11) ns.allow_lan = !ns.allow_lan;
      else if (id == 16) ns.auto_launch = !ns.auto_launch;
      else if (id == 17) ns.silent_start = !ns.silent_start;
      else ns.dedup_group = !ns.dedup_group;
      app.ApplySettings(ns);
      return true;
    }
    if (id >= 13 && id <= 15) {
      AppSnapshot s = app.Snapshot();
      Settings ns = s.settings;
      ns.tun_stack = id == 13 ? L"system" : (id == 14 ? L"gvisor" : L"mixed");
      app.ApplySettings(ns);
      return true;
    }
    if (id == 21 || id == 22) {
      if (focus_ == 1) SubmitPort();
      else if (focus_ == 2) SubmitBypass();
      focus_ = 0;
      const AppSnapshot s = app.Snapshot();
      if (id == 21) app.SetSystemProxy(!s.system_proxy);
      else app.SetTun(!s.tun);
      return true;
    }
    if (id == 18) { confirmSvc_ = 1; return true; }
    if (id == 19) { confirmSvc_ = 2; return true; }
    if (id == 20) {
      const AppSnapshot s = app.Snapshot();
      ShellExecuteW(nullptr, L"open", s.data_dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      return true;
    }
    if (id >= 900000) { app.DismissNotice(id - 900000); return true; }
    if (focus_ == 1) SubmitPort();
    else if (focus_ == 2) SubmitBypass();
    focus_ = 0;
    return false;
  }

  bool OnMouseMove(float x, float y) override {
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
    if (sbDrag_) { sbDrag_ = false; return true; }
    return false;
  }

  bool OnWheel(float delta) override {
    if (maxScroll_ <= 0.0f) return false;
    const float before = scroll_;
    scroll_ = std::clamp(scroll_ - delta / 120.0f * 60.0f, 0.0f, maxScroll_);
    return scroll_ != before;
  }

  bool OnKey(unsigned vk, wchar_t ch) override {
    if (focus_ == 0) return false;
    std::wstring& buf = (focus_ == 1) ? portText_ : bypassText_;
    if (vk == VK_BACK) {
      if (!buf.empty()) buf.pop_back();
      return true;
    }
    if (vk == VK_ESCAPE) {
      focus_ = 0;
      errText_.clear();
      return true;
    }
    if (vk == VK_RETURN) {
      if (focus_ == 1) SubmitPort();
      else SubmitBypass();
      return true;
    }
    if (ch >= 32 && ch != 127) {
      if (focus_ == 1 && buf.size() >= 5) return true;
      buf.push_back(ch);
      return true;
    }
    return false;
  }

 private:
  void SubmitPort() {
    wchar_t* end = nullptr;
    const long v = wcstol(portText_.c_str(), &end, 10);
    if (end == portText_.c_str() || v < 1 || v > 65535) {
      errText_ = L"端口需为 1–65535";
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
  std::wstring errText_;
  float scroll_ = 0.0f, maxScroll_ = 0.0f;
  ScrollBarGeom sb_;
  bool sbDrag_ = false;
  float sbGrab_ = 0.0f;
};

}  // namespace

std::unique_ptr<Page> CreateSettingsPage(PageCallbacks cb) { return std::make_unique<SettingsPage>(std::move(cb)); }

}  // namespace cvn::ui

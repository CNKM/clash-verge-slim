// Clash Verge Slim · 应用控制器实现（A01）
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/app_controller.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdio>
#include <ctime>

#include "core/autostart.h"
#include "core/core_process.h"
#include "core/i18n.h"
#include "core/runtime_config.h"
#include "core/service_client.h"
#include "core/sysproxy.h"
#include "core/yaml_util.h"

namespace cvs {

namespace {

long long NowMs() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

std::wstring WInt(int v) { return std::to_wstring(v); }

}  // namespace

AppController& AppController::Instance() {
  static AppController c;
  return c;
}

std::wstring AppController::BackupPath() const { return data_dir_ + L"\\sysproxy_backup.txt"; }
std::wstring AppController::CoreLogPath() const { return data_dir_ + L"\\logs\\core.log"; }

std::wstring AppController::ResolveCorePath() const {
  wchar_t buf[1024];
  const DWORD n = GetEnvironmentVariableW(L"CVS_CORE_PATH", buf, 1024);
  if (n > 0 && n < 1024 && fileExists(buf)) return buf;
  return exe_dir_ + L"\\verge-mihomo.exe";
}

void AppController::Post(std::function<void()> fn) {
  {
    std::lock_guard<std::mutex> lk(q_mu_);
    tasks_.push_back(std::move(fn));
  }
  q_cv_.notify_one();
}

void AppController::PostUrgent(std::function<void()> fn) {
  {
    std::lock_guard<std::mutex> lk(q_mu_);
    tasks_.push_front(std::move(fn));
  }
  q_cv_.notify_one();
}

void AppController::Start(const std::wstring& data_dir, const std::wstring& exe_dir, bool headless) {
  if (started_) return;
  data_dir_ = data_dir;
  exe_dir_ = exe_dir;
  headless_ = headless;
  ensureDir(data_dir_);
  ensureDir(data_dir_ + L"\\profiles");
  ensureDir(data_dir_ + L"\\logs");
  {
    std::lock_guard<std::mutex> lk(mu_);
    settings_ = loadSettings(data_dir_);
    profiles_ = loadProfiles(data_dir_);
  }
  i18n::Load(data_dir_, settings_.language);  // 界面文案（空 = 跟随系统语言）
  service_state_ = ServiceClient::QueryServiceState();
  if (!headless_) SysProxy::RestoreIfDirty(BackupPath());
  quitting_.store(false);
  start_ms_ = NowMs();
  started_ = true;
  worker_ = std::thread([this] { WorkerLoop(); });
  Post([this] { StartCoreInternal(); });
}

void AppController::Shutdown() {
  if (!started_) return;
  quitting_.store(true);
  q_cv_.notify_all();
  if (worker_.joinable()) worker_.join();
  StopTraffic();
  if (running_via_service_) {
    ServiceClient::Stop();
    running_via_service_ = false;
  }
  core_.Stop();
  if (settings_.system_proxy) {
    if (!headless_) {
      SysProxy::Disable();
      DeleteFileW(BackupPath().c_str());
    }
    // 保留 settings_.system_proxy：下次启动核心时自动恢复系统代理（与 Clash Verge 行为一致），
    // 这里只关闭 Windows 侧代理。
  }
  client_.reset();
  started_ = false;
}

void AppController::WorkerLoop() {
  last_tick_ms_ = NowMs();
  last_proxies_ms_ = last_tick_ms_;
  last_service_ms_ = last_tick_ms_;
  for (;;) {
    std::function<void()> task;
    {
      std::unique_lock<std::mutex> lk(q_mu_);
      q_cv_.wait_for(lk, std::chrono::milliseconds(200),
                     [this] { return quitting_.load() || !tasks_.empty(); });
      if (quitting_.load()) break;
      if (!tasks_.empty()) {
        task = std::move(tasks_.front());
        tasks_.pop_front();
      }
    }
    if (task) task();
    if (quitting_.load()) break;
    Tick();
  }
}

void AppController::Tick() {
  const long long now = NowMs();
  // 启动后：先探测内核文件与版本（约 0.6s），再静默检查一次更新（约 5s；headless 不查网络）
  if (!core_probe_done_ && now - start_ms_ >= 600) {
    core_probe_done_ = true;
    CheckCoreFileAndVersion();
  }
  if (!headless_ && !core_auto_checked_ && core_probe_done_ && now - start_ms_ >= 5000) {
    core_auto_checked_ = true;
    CheckCoreUpdateInternal(false);
  }
  if (!headless_ && !geo_auto_checked_ && core_probe_done_ && now - start_ms_ >= 7000) {
    geo_auto_checked_ = true;
    CheckGeoUpdateInternal(false);
  }
  if (!headless_ && !app_auto_checked_ && core_probe_done_ && now - start_ms_ >= 9000) {
    app_auto_checked_ = true;
    CheckAppUpdateInternal(false);
  }
  // 订阅自动更新：每 30s 检查一次各远程订阅是否到点（间隔由「编辑订阅」里的自动更新分钟数决定）
  if (!headless_ && now - last_auto_update_ms_ >= 30000) {
    last_auto_update_ms_ = now;
    MaybeAutoUpdateProfiles();
  }
  {
    std::lock_guard<std::mutex> lk(mu_);
    notices_.erase(std::remove_if(notices_.begin(), notices_.end(),
                                  [now](const Notice& n) { return n.expire_ms > 0 && now >= n.expire_ms; }),
                   notices_.end());
  }
  CoreState st;
  { std::lock_guard<std::mutex> lk(mu_); st = state_; }
  if (st == CoreState::Running && client_) {
    if (now - last_tick_ms_ >= 2000) {
      last_tick_ms_ = now;
      MihomoVersion v;
      if (client_->Version(&v).ok) {
        std::lock_guard<std::mutex> lk(mu_);
        core_version_ = toWide(v.version);
      } else {
        const bool alive = running_via_service_ ? ServiceClient::Ping().ok : core_.IsRunning();
        if (!alive) HandleCoreLost();
      }
    }
    if (now - last_proxies_ms_ >= 6000) {
      last_proxies_ms_ = now;
      RefreshProxiesInternal();
    }
  }
  if (now - last_service_ms_ >= 4000) {
    last_service_ms_ = now;
    const int ss = ServiceClient::QueryServiceState();
    { std::lock_guard<std::mutex> lk(mu_); service_state_ = ss; }
    if (running_via_service_ && ss != 3) {
      StopTraffic();
      ServiceClient::Stop();
      core_.Stop();
      client_.reset();
      {
        std::lock_guard<std::mutex> lk(mu_);
        running_via_service_ = false;
        state_ = CoreState::Stopped;
        settings_.tun = false;
        saveSettings(data_dir_, settings_);
      }
      PushNotice(2, i18n::T("notice.tun_auto_off"));
      StartCoreInternal();
    }
  }
}

void AppController::HandleCoreLost() {
  StopTraffic();
  client_.reset();
  running_via_service_ = false;
  core_.Stop();
  {
    std::lock_guard<std::mutex> lk(mu_);
    state_ = CoreState::Stopped;
    core_pid_ = 0;
    proxies_ = ProxiesSnapshot{};
    proxies_valid_ = false;
    delays_.clear();
    auto_group_tested_ = false;
    current_node_.clear();
    current_node_group_.clear();
    if (settings_.tun) {
      settings_.tun = false;
      saveSettings(data_dir_, settings_);
    }
    if (settings_.system_proxy) {
      if (!headless_) {
        SysProxy::Disable();
        DeleteFileW(BackupPath().c_str());
      }
      settings_.system_proxy = false;
      saveSettings(data_dir_, settings_);
    }
  }
  PushNotice(3, i18n::T("notice.core_exited"));
}

void AppController::SetState(CoreState s, const std::wstring& err) {
  std::lock_guard<std::mutex> lk(mu_);
  state_ = s;
  if (!err.empty() || s == CoreState::Running) core_error_ = err;
}

void AppController::PushNotice(int level, const std::wstring& text, int scope, long long ttl_ms) {
  std::lock_guard<std::mutex> lk(mu_);
  if (notices_.size() >= 4) notices_.erase(notices_.begin());
  Notice n;
  n.id = next_notice_id_++;
  n.level = level;
  n.text = text;
  n.scope = scope;
  n.expire_ms = NowMs() + (ttl_ms > 0 ? ttl_ms : 5000);  // 未指定 TTL 时默认 5 秒自动消失
  notices_.push_back(std::move(n));
}

bool AppController::WaitReadyClient(MihomoClient& c, int timeout_ms) {
  const long long end = NowMs() + timeout_ms;
  while (NowMs() < end) {
    MihomoVersion v;
    if (c.Version(&v).ok) return true;
    Sleep(250);
  }
  return false;
}

bool AppController::PatchRuntimeSecret(const std::wstring& path, const std::wstring& secret) {
  if (secret.empty()) return true;
  std::string txt;
  if (!readFileUtf8(path, txt)) return false;
  const std::string repl = "secret: " + toUtf8(secret);
  size_t pos = txt.find("\nsecret:");
  if (pos == std::string::npos) {
    if (txt.rfind("secret:", 0) == 0) {
      const size_t lineEnd = txt.find('\n');
      txt = repl + (lineEnd == std::string::npos ? std::string() : txt.substr(lineEnd));
    } else {
      txt += "\n" + repl + "\n";
    }
  } else {
    const size_t start = pos + 1;
    const size_t lineEnd = txt.find('\n', start);
    const std::string tail = (lineEnd == std::string::npos) ? std::string() : txt.substr(lineEnd);
    txt = txt.substr(0, pos) + "\n" + repl + tail;
  }
  return writeFileAtomic(path, txt);
}

void AppController::RecomputeCurrentNode() {
  std::lock_guard<std::mutex> lk(mu_);
  current_node_.clear();
  current_node_group_.clear();
  if (proxies_.groups.empty()) return;
  // 状态栏「当前节点」：优先跟随用户最近手动选节点的分组（focus_group_）；没选过则取第一个分组
  const ProxyGroupInfo* pick = &proxies_.groups[0];
  if (!focus_group_.empty()) {
    for (const auto& g : proxies_.groups) {
      if (g.name == focus_group_) {
        pick = &g;
        break;
      }
    }
  }
  current_node_group_ = pick->name;
  current_node_ = pick->now;
}

void AppController::RefreshProxiesInternal() {
  if (!client_) return;
  ProxiesSnapshot ps;
  if (!client_->Proxies(&ps).ok) return;
  // 分组顺序按订阅（proxy-groups）先后排列；不在订阅里的（如内置 GLOBAL）排最后
  {
    std::vector<std::wstring> order;
    {
      std::lock_guard<std::mutex> lk(mu_);
      order = group_order_;
    }
    if (!order.empty()) {
      auto rank = [&order](const std::wstring& name) -> int {
        for (size_t i = 0; i < order.size(); ++i) {
          if (order[i] == name) return static_cast<int>(i);
        }
        return INT_MAX;
      };
      std::stable_sort(ps.groups.begin(), ps.groups.end(),
                       [&](const ProxyGroupInfo& a, const ProxyGroupInfo& b) { return rank(a.name) < rank(b.name); });
    }
  }
  {
    std::lock_guard<std::mutex> lk(mu_);
    proxies_ = std::move(ps);
    proxies_valid_ = true;
  }
  RecomputeCurrentNode();
  // 启动（或核心重新就绪）后首次拿到分组：自动测速默认分组（代理页默认显示的第一个分组），
  // 测完按延迟升序重排，用户可直接选延迟最低的节点。每次核心就绪只自动测一次。
  std::wstring auto_group;
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (!auto_group_tested_ && !proxies_.groups.empty()) {
      auto_group_tested_ = true;
      auto_group = proxies_.groups[0].name;
    }
  }
  if (!auto_group.empty() && !quitting_.load()) TestGroupDelayInternal(auto_group);
}

void AppController::StartTraffic() {
  StopTraffic();
  if (!client_ || quitting_.load()) return;
  MihomoClient c = *client_;
  traffic_stop_.store(false);
  traffic_thread_ = std::thread([this, c] {
    while (!traffic_stop_.load() && !quitting_.load()) {
      c.TrafficLoop(
          [this](const TrafficSample& s) {
            traffic_up_.store(s.up);
            traffic_down_.store(s.down);
            traffic_total_up_.fetch_add(s.up, std::memory_order_relaxed);
            traffic_total_down_.fetch_add(s.down, std::memory_order_relaxed);
          },
          &traffic_stop_);
      if (traffic_stop_.load() || quitting_.load()) break;
      Sleep(400);
    }
  });
}

void AppController::StopTraffic() {
  traffic_stop_.store(true);
  if (traffic_thread_.joinable()) traffic_thread_.join();
  traffic_up_.store(0);
  traffic_down_.store(0);
}

// 数据目录缺 GeoIP 数据时，从本机 Clash Verge（Rev）数据目录 / exe 同级目录复制。
// 否则 mihomo 首次启动会去 GitHub 下载 geoip.metadb（本机直连不通）卡住约 37s 导致启动超时。
void AppController::EnsureGeoData() {
  auto exists = [](const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; };
  auto sizeOf = [](const std::wstring& p) -> long long {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return 0;
    return (static_cast<long long>(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
  };
  const long long kMinGeo = 512LL * 1024;  // 真实 GeoIP 库数 MB；小于此值视为下载中断的残片
  const std::wstring dir = data_dir_;
  // 清掉无效 geoip.metadb（会被 mihomo 判 invalid 再触发下载）
  const std::wstring localMmdb = dir + L"\\geoip.metadb";
  if (exists(localMmdb) && sizeOf(localMmdb) < kMinGeo) DeleteFileW(localMmdb.c_str());
  if (exists(localMmdb) && sizeOf(localMmdb) >= kMinGeo) return;  // 已有有效 MMDB
  const std::wstring country = dir + L"\\Country.mmdb";
  if (exists(country) && sizeOf(country) >= kMinGeo) return;      // 已有 GeoIP 库

  std::vector<std::wstring> srcs;
  srcs.push_back(exe_dir_ + L"\\data");  // 发布/构建默认 GeoIP 所在（默认数据目录）
  srcs.push_back(exe_dir_ + L"\\geo");   // 兼容旧布局
  srcs.push_back(exe_dir_);
  wchar_t appdata[MAX_PATH] = { 0 };
  if (GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH) > 0) {
    srcs.push_back(std::wstring(appdata) + L"\\io.github.clash-verge-rev.clash-verge-rev");
  }
  for (const auto& src : srcs) {
    // 源目录里有有效 geoip.metadb 就直接用
    const std::wstring srcMmdb = src + L"\\geoip.metadb";
    if (exists(srcMmdb) && sizeOf(srcMmdb) >= kMinGeo) {
      if (CopyFileW(srcMmdb.c_str(), localMmdb.c_str(), FALSE)) return;
    }
    const std::wstring srcCountry = src + L"\\Country.mmdb";
    if (!exists(srcCountry) || sizeOf(srcCountry) < kMinGeo) continue;
    if (!CopyFileW(srcCountry.c_str(), country.c_str(), FALSE)) continue;
    for (const wchar_t* f : { L"geoip.dat", L"geosite.dat", L"ASN.mmdb" }) {
      const std::wstring from = src + L"\\" + f;
      const std::wstring to = dir + L"\\" + f;
      if (exists(from) && !exists(to)) CopyFileW(from.c_str(), to.c_str(), FALSE);
    }
    return;
  }
}

void AppController::StartCoreInternal() {
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (state_ == CoreState::Running || state_ == CoreState::Starting) return;
    state_ = CoreState::Starting;
    core_error_.clear();
  }
  EnsureGeoData();
  RuntimeResult rr = buildRuntimeConfig(settings_, profiles_, data_dir_);
  if (!rr.ok) {
    const std::wstring msg = i18n::TF("notice.gen_config_failed", { rr.error });
    SetState(CoreState::Failed, msg);
    PushNotice(3, i18n::TF("notice.core_start_failed", { msg }));
    return;
  }
  secret_ = rr.secret;
  runtime_path_ = rr.path;
  LoadGroupOrder(rr.path);
  if (IsTcpPortListening(settings_.controller_port)) {
    const std::wstring msg = i18n::TF("notice.controller_port_busy", { WInt(settings_.controller_port) });
    SetState(CoreState::Failed, msg);
    PushNotice(3, i18n::TF("notice.core_start_failed", { msg }));
    return;
  }
  const std::wstring corePath = ResolveCorePath();
  if (!fileExists(corePath)) {
    const std::wstring msg = i18n::TF("notice.core_not_found", { corePath });
    SetState(CoreState::Failed, msg);
    PushNotice(3, i18n::TF("notice.core_start_failed", { msg }));
    return;
  }

  // TUN：服务模式（失败自动回退 sidecar）
  if (settings_.tun) {
    if (service_state_ == 3) {
      ApiResult st = ServiceClient::Stage(corePath, data_dir_, runtime_path_);
      unsigned long pid = 0;
      if (st.ok) st = ServiceClient::Start(false, &pid);
      if (st.ok) {
        auto c = std::make_unique<MihomoClient>(L"127.0.0.1", settings_.controller_port, secret_);
        if (WaitReadyClient(*c, 9000)) {
          client_ = std::move(c);
          {
            std::lock_guard<std::mutex> lk(mu_);
            running_via_service_ = true;
            core_pid_ = pid;
            state_ = CoreState::Running;
            core_error_.clear();
          }
          StartTraffic();
          RefreshProxiesInternal();
          return;
        }
        st = ApiResult::Fail("controller not ready after service start");
      }
      ServiceClient::Stop();
      PushNotice(2, i18n::TF("notice.tun_start_failed_fallback", { toWide(st.error) }));
    } else {
      PushNotice(2, i18n::T("notice.tun_need_service_fallback"));
    }
    settings_.tun = false;
    saveSettings(data_dir_, settings_);
    rr = buildRuntimeConfig(settings_, profiles_, data_dir_);
    if (!rr.ok) {
      const std::wstring msg = i18n::TF("notice.gen_config_failed", { rr.error });
      SetState(CoreState::Failed, msg);
      PushNotice(3, i18n::TF("notice.core_start_failed", { msg }));
      return;
    }
    secret_ = rr.secret;
    runtime_path_ = rr.path;
  LoadGroupOrder(rr.path);
  }

  const ProcessStartResult pr = core_.Start(corePath, data_dir_, runtime_path_, CoreLogPath());
  if (!pr.ok) {
    const std::wstring msg = i18n::TF("notice.core_spawn_failed", { toWide(pr.error) });
    SetState(CoreState::Failed, msg);
    PushNotice(3, i18n::TF("notice.core_start_failed", { msg }));
    return;
  }
  if (!core_.WaitReady(settings_.controller_port, secret_, 9000)) {
    core_.Stop();
    const std::wstring msg = i18n::T("notice.core_not_ready");
    SetState(CoreState::Failed, msg);
    PushNotice(3, i18n::TF("notice.core_start_failed", { msg }));
    return;
  }
  client_ = std::make_unique<MihomoClient>(L"127.0.0.1", settings_.controller_port, secret_);
  {
    std::lock_guard<std::mutex> lk(mu_);
    running_via_service_ = false;
    core_pid_ = core_.GetPid();
    state_ = CoreState::Running;
    core_error_.clear();
  }
  MihomoVersion v;
  if (client_->Version(&v).ok) {
    std::lock_guard<std::mutex> lk(mu_);
    core_version_ = toWide(v.version);
  }
  StartTraffic();
  RefreshProxiesInternal();

  if (settings_.system_proxy && !headless_) {
    SysProxy::BackupTo(BackupPath());
    const std::wstring bypass =
        settings_.system_proxy_bypass.empty() ? SysProxy::DefaultBypass() : settings_.system_proxy_bypass;
    const ApiResult sr = SysProxy::Enable(L"127.0.0.1", settings_.mixed_port, bypass);
    if (!sr.ok) {
      PushNotice(3, i18n::TF("notice.sysproxy_set_failed", { toWide(sr.error) }));
      std::lock_guard<std::mutex> lk(mu_);
      settings_.system_proxy = false;
      saveSettings(data_dir_, settings_);
    }
  }
}

void AppController::StopCoreInternal() {
  StopTraffic();
  if (running_via_service_) {
    ServiceClient::Stop();
    running_via_service_ = false;
  }
  core_.Stop();
  client_.reset();
  {
    std::lock_guard<std::mutex> lk(mu_);
    state_ = CoreState::Stopped;
    core_pid_ = 0;
    proxies_ = ProxiesSnapshot{};
    proxies_valid_ = false;
    delays_.clear();
    auto_group_tested_ = false;
    current_node_.clear();
    current_node_group_.clear();
    if (settings_.system_proxy) {
      if (!headless_) {
        SysProxy::Disable();
        DeleteFileW(BackupPath().c_str());
      }
      settings_.system_proxy = false;
      saveSettings(data_dir_, settings_);
    }
    if (settings_.tun) {
      settings_.tun = false;
      saveSettings(data_dir_, settings_);
    }
  }
}

void AppController::ReloadCurrentProfileInternal() {
  CoreState st;
  { std::lock_guard<std::mutex> lk(mu_); st = state_; }
  if (st != CoreState::Running || !client_) {
    if (st == CoreState::Stopped || st == CoreState::Failed) StartCoreInternal();
    return;
  }
  RuntimeResult rr = buildRuntimeConfig(settings_, profiles_, data_dir_);
  if (!rr.ok) {
    PushNotice(3, i18n::TF("notice.gen_config_failed", { rr.error }));
    return;
  }
  PatchRuntimeSecret(rr.path, secret_);
  const ApiResult r = client_->Reload(rr.path);
  if (!r.ok) {
    PushNotice(3, i18n::TF("notice.reload_failed", { toWide(r.error) }));
    return;
  }
  runtime_path_ = rr.path;
  LoadGroupOrder(rr.path);
  Sleep(300);
  RefreshProxiesInternal();
}

void AppController::SetModeInternal(const std::wstring& mode) {
  if (mode != L"rule" && mode != L"global" && mode != L"direct") return;
  {
    std::lock_guard<std::mutex> lk(mu_);
    settings_.mode = mode;
    saveSettings(data_dir_, settings_);
  }
  CoreState st;
  { std::lock_guard<std::mutex> lk(mu_); st = state_; }
  if (st == CoreState::Running && client_) {
    const ApiResult r = client_->SetMode(mode);
    if (!r.ok) {
      PushNotice(3, i18n::TF("notice.mode_switch_failed", { toWide(r.error) }));
    } else {
      client_->CloseAllConnections();  // 切模式后断开已有连接，新连接按新模式走
    }
  }
}

void AppController::SelectProxyInternal(const std::wstring& group, const std::wstring& node) {
  if (!client_) {
    PushNotice(2, i18n::T("notice.core_not_running"));
    return;
  }
  const ApiResult r = client_->SelectProxy(group, node);
  if (!r.ok) {
    PushNotice(3, i18n::TF("notice.node_switch_failed", { toWide(r.error) }));
    return;
  }
  {
    std::lock_guard<std::mutex> lk(mu_);
    focus_group_ = group;  // 状态栏「当前节点」跟随这次选择
  }
  // 在“去重节点”分组里选节点：同步应用到订阅里其它可选分组（跳过以 DIRECT/REJECT 开头的直连/拦截分组），
  // 这样规则命中的分组也都换成这个节点，选择才真正生效。
  if (group == kDedupGroupName) {
    std::vector<std::wstring> targets;
    {
      std::lock_guard<std::mutex> lk(mu_);
      for (const auto& g : proxies_.groups) {
        if (g.name == group) continue;
        if (g.type != L"Selector") continue;
        if (!g.all.empty() && (g.all[0] == L"DIRECT" || g.all[0] == L"REJECT")) continue;
        if (std::find(g.all.begin(), g.all.end(), node) == g.all.end()) continue;
        targets.push_back(g.name);
      }
    }
    for (const auto& t : targets) client_->SelectProxy(t, node);
  }
  // 切节点后断开已有连接：系统代理地址不变，新连接自动走新节点；旧连接（HTTP/2 keep-alive 等）会黏在旧节点上，
  // 主动断开后浏览器下一个请求立刻用新节点，不用关浏览器。
  client_->CloseAllConnections();
  RefreshProxiesInternal();
  PushNotice(1, i18n::TF("notice.node_switched", { node }), 0, 5000);
}

void AppController::TestDelayInternal(const std::wstring& name) {
  if (!client_) return;
  int ms = 0;
  const ApiResult r = client_->Delay(name, L"https://www.gstatic.com/generate_204", 5000, &ms);
  std::lock_guard<std::mutex> lk(mu_);
  delays_[name] = r.ok ? ms : -1;
}

void AppController::TestGroupDelayInternal(const std::wstring& group) {
  if (!client_) return;
  std::vector<std::wstring> names;
  {
    std::lock_guard<std::mutex> lk(mu_);
    for (const auto& g : proxies_.groups) {
      if (g.name == group) {
        names = g.all;
        break;
      }
    }
    testing_group_ = group;
  }
  if (names.empty()) {
    std::lock_guard<std::mutex> lk(mu_);
    testing_group_.clear();
    return;
  }
  const MihomoClient c = *client_;
  const size_t total = names.size();
  auto next = std::make_shared<std::atomic<size_t>>(0);
  auto done = std::make_shared<std::atomic<size_t>>(0);
  const size_t kThreads = std::min<size_t>(8, total);
  // 不阻塞 worker：测速线程 detach 后自行跑完，最后把收尾任务投回队列；
  // 测速期间 worker 仍可处理选节点/切页/切模式等任务。
  for (size_t i = 0; i < kThreads; ++i) {
    std::thread([this, c, names, next, done, total, group] {
      for (;;) {
        const size_t idx = next->fetch_add(1);
        if (idx >= total) break;
        int ms = 0;
        const ApiResult r = c.Delay(names[idx], L"https://www.gstatic.com/generate_204", 5000, &ms);
        // 每个节点测完立即写入（UI 每帧按延迟升序重排，最快的逐步浮到前面）
        {
          std::lock_guard<std::mutex> lk(mu_);
          delays_[names[idx]] = r.ok ? ms : -1;
        }
        if (done->fetch_add(1) + 1 == total) {
          if (quitting_.load()) return;
          Post([this, group, total] {
            {
              std::lock_guard<std::mutex> lk(mu_);
              testing_group_.clear();
            }
            // 完成提示只在「代理」页（scope=0）显示，5 秒后自动消失
            PushNotice(1, i18n::TF("notice.latency_done", { group, std::to_wstring(total) }), 0, 5000);
          });
        }
      }
    }).detach();
  }
}

// ===================== 内核（mihomo）版本检查 / 下载 / 安装 =====================
void AppController::CheckCoreFileAndVersion() {
  const std::wstring path = ResolveCorePath();
  const bool exists = fileExists(path);
  std::wstring ver;
  if (exists) {
    std::wstring out;
    unsigned long code = 1;
    if (RunCapture(L"\"" + path + L"\" -v", &out, &code) && code == 0) {
      int v[3]{};
      for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] == L'v' && i + 1 < out.size() && out[i + 1] >= L'0' && out[i + 1] <= L'9') {
          if (ParseVersionTriple(out.substr(i + 1), v)) {
            ver = L"v" + std::to_wstring(v[0]) + L"." + std::to_wstring(v[1]) + L"." + std::to_wstring(v[2]);
            break;
          }
        }
      }
    }
  }
  std::lock_guard<std::mutex> lk(mu_);
  core_file_exists_ = exists;
  if (!exists) {
    core_update_state_ = 7;
    core_update_msg_.clear();
    return;
  }
  if (!ver.empty()) core_version_ = ver;
  if (core_update_state_ == 7) core_update_state_ = 0;
}

void AppController::SetSystemProxyInternal(bool on) {
  CoreState st;
  { std::lock_guard<std::mutex> lk(mu_); st = state_; }
  if (on) {
    if (st != CoreState::Running) {
      PushNotice(2, i18n::T("notice.sysproxy_core_not_running"));
      return;
    }
    if (headless_) {
      std::lock_guard<std::mutex> lk(mu_);
      settings_.system_proxy = true;
      return;
    }
    SysProxy::BackupTo(BackupPath());
    const std::wstring bypass =
        settings_.system_proxy_bypass.empty() ? SysProxy::DefaultBypass() : settings_.system_proxy_bypass;
    const ApiResult r = SysProxy::Enable(L"127.0.0.1", settings_.mixed_port, bypass);
    if (!r.ok) {
      PushNotice(3, i18n::TF("notice.sysproxy_set_failed", { toWide(r.error) }));
      return;
    }
    {
      std::lock_guard<std::mutex> lk(mu_);
      settings_.system_proxy = true;
      saveSettings(data_dir_, settings_);
    }
    PushNotice(1, i18n::T("notice.sysproxy_on"));
  } else {
    if (!headless_) {
      SysProxy::Disable();
      DeleteFileW(BackupPath().c_str());
    }
    {
      std::lock_guard<std::mutex> lk(mu_);
      settings_.system_proxy = false;
      saveSettings(data_dir_, settings_);
    }
    PushNotice(1, i18n::T("notice.sysproxy_off"));
  }
}

void AppController::SetTunInternal(bool on) {
  if (on) {
    if (service_state_ != 3) {
      PushNotice(2, i18n::T("notice.tun_need_service"));
      return;
    }
    CoreState st;
    { std::lock_guard<std::mutex> lk(mu_); st = state_; }
    if (st != CoreState::Running) {
      PushNotice(2, i18n::T("notice.tun_core_not_running"));
      return;
    }
    StopTraffic();
    if (running_via_service_) {
      ServiceClient::Stop();
    } else {
      core_.Stop();
    }
    client_.reset();
    {
      std::lock_guard<std::mutex> lk(mu_);
      running_via_service_ = false;
      state_ = CoreState::Stopped;
      settings_.tun = true;
      saveSettings(data_dir_, settings_);
    }
    RuntimeResult rr = buildRuntimeConfig(settings_, profiles_, data_dir_);
    if (!rr.ok) {
      PushNotice(3, i18n::TF("notice.tun_on_failed", { rr.error }));
      std::lock_guard<std::mutex> lk(mu_);
      settings_.tun = false;
      saveSettings(data_dir_, settings_);
      StartCoreInternal();
      return;
    }
    secret_ = rr.secret;
    runtime_path_ = rr.path;
  LoadGroupOrder(rr.path);
    const std::wstring corePath = ResolveCorePath();
    ApiResult sr = ServiceClient::Stage(corePath, data_dir_, runtime_path_);
    unsigned long pid = 0;
    if (sr.ok) sr = ServiceClient::Start(false, &pid);
    if (sr.ok) {
      auto c = std::make_unique<MihomoClient>(L"127.0.0.1", settings_.controller_port, secret_);
      if (WaitReadyClient(*c, 9000)) {
        // 控制器就绪不等于 TUN 适配器已创建：Wintun 创建失败时核心仍会响应 API，但 tun.enable 回到 false。
        // 必须核实实际状态，否则界面会误报“TUN 已开启”而全局流量并未被接管。
        bool tun_active = false;
        for (int i = 0; i < 20; ++i) {
          ConfigSnapshot cs;
          if (c->GetConfigs(&cs).ok && cs.tun_enable) { tun_active = true; break; }
          Sleep(150);
        }
        if (tun_active) {
          client_ = std::move(c);
          {
            std::lock_guard<std::mutex> lk(mu_);
            running_via_service_ = true;
            core_pid_ = pid;
            state_ = CoreState::Running;
          }
          StartTraffic();
          RefreshProxiesInternal();
          PushNotice(1, i18n::T("notice.tun_on"));
          return;
        }
        sr = ApiResult::Fail("tun adapter not active after start");
      } else {
        sr = ApiResult::Fail("controller not ready");
      }
    }
    ServiceClient::Stop();
    {
      std::lock_guard<std::mutex> lk(mu_);
      settings_.tun = false;
      saveSettings(data_dir_, settings_);
    }
    PushNotice(3, i18n::TF("notice.tun_on_failed_fallback", { toWide(sr.error) }));
    StartCoreInternal();
  } else {
    if (running_via_service_) {
      StopTraffic();
      ServiceClient::Stop();
      client_.reset();
      {
        std::lock_guard<std::mutex> lk(mu_);
        running_via_service_ = false;
        state_ = CoreState::Stopped;
        settings_.tun = false;
        saveSettings(data_dir_, settings_);
      }
      PushNotice(1, i18n::T("notice.tun_off"));
      StartCoreInternal();
    } else {
      std::lock_guard<std::mutex> lk(mu_);
      if (settings_.tun) {
        settings_.tun = false;
        saveSettings(data_dir_, settings_);
      }
    }
  }
}

void AppController::ApplySettingsInternal(const Settings& s) {
  Settings old;
  { std::lock_guard<std::mutex> lk(mu_); old = settings_; }
  const bool sysChanged = (s.system_proxy != old.system_proxy);
  const bool tunChanged = (s.tun != old.tun);
  Settings merged = s;
  merged.system_proxy = old.system_proxy;
  merged.tun = old.tun;
  {
    std::lock_guard<std::mutex> lk(mu_);
    settings_ = merged;
    saveSettings(data_dir_, settings_);
  }
  if (i18n::NormalizeLanguage(merged.language) != i18n::CurrentLanguage()) {
    i18n::Load(data_dir_, merged.language);  // 语言切换立即生效
  }
  if (sysChanged) SetSystemProxyInternal(s.system_proxy);
  if (tunChanged) SetTunInternal(s.tun);
  if (!headless_ && merged.auto_launch != old.auto_launch) {
    const std::wstring exe = exe_dir_ + L"\\ClashVergeSlim.exe";
    const ApiResult r = AutoStart::SetEnabled(merged.auto_launch, exe);
    if (!r.ok) PushNotice(3, i18n::TF("notice.autostart_failed", { toWide(r.error) }));
  }
  const bool runtimeChanged = merged.mixed_port != old.mixed_port || merged.allow_lan != old.allow_lan ||
                              merged.tun_stack != old.tun_stack || merged.mode != old.mode ||
                              merged.controller_port != old.controller_port || merged.log_level != old.log_level ||
                              merged.dedup_group != old.dedup_group ||
                              merged.perf_tcp_concurrent != old.perf_tcp_concurrent ||
                              merged.perf_geodata_standard != old.perf_geodata_standard ||
                              merged.perf_find_process_off != old.perf_find_process_off ||
                              merged.perf_disable_ipv6 != old.perf_disable_ipv6;
  if (runtimeChanged) {
    CoreState st;
    { std::lock_guard<std::mutex> lk(mu_); st = state_; }
    if (st == CoreState::Running && running_via_service_) {
      PushNotice(2, i18n::T("notice.tun_restart_needed"));
    } else if (st == CoreState::Running && client_) {
      ReloadCurrentProfileInternal();
    }
  }
  if ((merged.system_proxy_bypass != old.system_proxy_bypass || merged.mixed_port != old.mixed_port) &&
      settings_.system_proxy && !headless_) {
    SysProxy::Enable(L"127.0.0.1", settings_.mixed_port,
                     settings_.system_proxy_bypass.empty() ? SysProxy::DefaultBypass()
                                                           : settings_.system_proxy_bypass);
  }
}

namespace {
// 取 URL 的域名（去 scheme / 路径 / 端口 / userinfo），用作订阅默认名称
std::wstring UrlHostOf(const std::wstring& url) {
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
}  // namespace

void AppController::ImportProfileUrlInternal(const std::wstring& url) {
  if (url.empty()) return;
  const std::wstring autoName = UrlHostOf(url);
  // 网络抓取放到独立线程：不阻塞 worker 队列（TUN / 系统代理开关插队才能立刻执行）
  std::thread([this, url, autoName] {
    HttpResult r = httpGet(url);
    if (quitting_.load()) return;
    Post([this, url, autoName, r] { ApplyProfileImportInternal(url, autoName, r); });
  }).detach();
}

void AppController::ApplyProfileImportInternal(const std::wstring& url, const std::wstring& autoName, const HttpResult& r) {
  std::wstring uid, err;
  if (!importFromUrlBody(data_dir_, profiles_, url, autoName, r, &uid, &err)) {
    PushNotice(3, i18n::TF("notice.import_failed", { err }));
    return;
  }
  saveProfiles(data_dir_, profiles_);
  setCurrent(profiles_, uid);
  saveProfiles(data_dir_, profiles_);
  PushNotice(1, i18n::T("notice.sub_imported"));
  ReloadCurrentProfileInternal();
}

void AppController::ImportProfileFileInternal(const std::wstring& path) {
  if (path.empty()) return;
  std::wstring uid, err;
  if (!importFromFile(data_dir_, profiles_, path, L"", &uid, &err)) {
    PushNotice(3, i18n::TF("notice.import_failed", { err }));
    return;
  }
  saveProfiles(data_dir_, profiles_);
  if (profiles_.current.empty()) setCurrent(profiles_, uid);
  saveProfiles(data_dir_, profiles_);
  PushNotice(1, i18n::T("notice.local_imported"));
  if (profiles_.current == uid) ReloadCurrentProfileInternal();
}

void AppController::UpdateProfileInternal(const std::wstring& uid) {
  std::wstring url;
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (std::find(updating_uids_.begin(), updating_uids_.end(), uid) != updating_uids_.end()) return;
    updating_uids_.push_back(uid);
    for (const auto& p : profiles_.items) {
      if (p.uid == uid) {
        url = (p.type == L"remote") ? p.url : std::wstring();
        break;
      }
    }
  }
  if (url.empty()) {
    // 本地订阅 / 找不到：不用联网，直接走失败分支（错误信息与旧逻辑一致）
    ApplyProfileUpdateInternal(uid, HttpResult{});
    return;
  }
  // 网络抓取放到独立线程：不阻塞 worker 队列（TUN / 系统代理开关插队才能立刻执行）
  std::thread([this, uid, url] {
    HttpResult r = httpGet(url, 15000);
    if (quitting_.load()) return;
    Post([this, uid, r] { ApplyProfileUpdateInternal(uid, r); });
  }).detach();
}

void AppController::ApplyProfileUpdateInternal(const std::wstring& uid, const HttpResult& r) {
  std::wstring err;
  const bool ok = updateProfileBody(data_dir_, profiles_, uid, r, &err);
  {
    std::lock_guard<std::mutex> lk(mu_);
    updating_uids_.erase(std::remove(updating_uids_.begin(), updating_uids_.end(), uid), updating_uids_.end());
  }
  if (!ok) {
    PushNotice(3, i18n::TF("notice.update_failed", { err }));
    return;
  }
  saveProfiles(data_dir_, profiles_);
  PushNotice(1, i18n::T("notice.sub_updated"));
  if (uid == profiles_.current) ReloadCurrentProfileInternal();
}

void AppController::LoadGroupOrder(const std::wstring& runtime_path) {
  std::vector<std::wstring> order;
  try {
    YAML::Node root;
    if (loadYamlFile(runtime_path, root)) {
      const YAML::Node gs = root["proxy-groups"];
      if (gs && gs.IsSequence()) {
        for (const auto& g : gs) {
          const YAML::Node nm = g["name"];
          if (nm && nm.IsScalar()) order.push_back(toWide(nm.as<std::string>()));
        }
      }
    }
  } catch (...) {
  }
  std::lock_guard<std::mutex> lk(mu_);
  group_order_ = std::move(order);
  focus_group_.clear();  // 配置/订阅重载后回到默认：第一个分组
}

void AppController::UpdateProfileMetaInternal(const std::wstring& uid, const std::wstring& name,
                                             const std::wstring& url, int auto_update_minutes) {
  for (auto& p : profiles_.items) {
    if (p.uid != uid) continue;
    if (!name.empty()) p.name = name;
    if (p.type != L"local") p.url = url;
    if (auto_update_minutes >= 0) {
      p.update_interval_minutes = auto_update_minutes;
      p.allow_auto_update = auto_update_minutes > 0;
    }
    saveProfiles(data_dir_, profiles_);
    PushNotice(1, i18n::T("notice.sub_info_saved"));
    return;
  }
}

void AppController::UpdateProfileContentInternal(const std::wstring& uid, const std::wstring& content) {
  const Profile* p = findProfile(profiles_, uid);
  if (!p) return;
  const std::string body = toUtf8(content);
  std::wstring err;
  if (!validateSubscriptionYaml(body, &err)) {
    PushNotice(3, i18n::TF("notice.save_failed", { err }));
    return;
  }
  if (!writeFileAtomic(profileFilePath(data_dir_, *p), body, &err)) {
    PushNotice(3, i18n::TF("notice.save_failed", { err }));
    return;
  }
  PushNotice(1, i18n::T("notice.sub_content_saved"));
  if (uid == profiles_.current) ReloadCurrentProfileInternal();
}

std::wstring AppController::ReadProfileContent(const std::wstring& uid) const {
  std::lock_guard<std::mutex> lk(mu_);
  const Profile* p = findProfile(profiles_, uid);
  if (!p) return L"";
  std::string body;
  if (!readFileUtf8(profileFilePath(data_dir_, *p), body)) return L"";
  return toWide(trimBom(body));
}

void AppController::SetCurrentProfileInternal(const std::wstring& uid) {
  if (!setCurrent(profiles_, uid)) return;
  saveProfiles(data_dir_, profiles_);
  PushNotice(1, i18n::T("notice.sub_switched"));
  ReloadCurrentProfileInternal();
}

void AppController::RemoveProfileInternal(const std::wstring& uid) {
  const bool was_current = (profiles_.current == uid);
  std::wstring err;
  if (!removeProfile(data_dir_, profiles_, uid, &err)) {
    PushNotice(3, i18n::TF("notice.delete_failed", { err }));
    return;
  }
  saveProfiles(data_dir_, profiles_);
  PushNotice(1, i18n::T("notice.sub_deleted"));
  if (was_current) {
    // 删掉当前订阅后：有下一个订阅就切过去；一个都不剩时也保持内核运行（空配置直连）
    CoreState st;
    { std::lock_guard<std::mutex> lk(mu_); st = state_; }
    if (st == CoreState::Running) ReloadCurrentProfileInternal();
  }
}

void AppController::InstallServiceInternal() {
  const std::wstring svc = exe_dir_ + L"\\verge-svc.exe";
  if (!fileExists(svc)) {
    PushNotice(3, i18n::T("notice.svc_exe_missing"));
    return;
  }
  const ApiResult r = ServiceClient::Install(svc);
  if (!r.ok) {
    PushNotice(3, i18n::TF("notice.svc_install_failed", { toWide(r.error) }));
    return;
  }
  service_state_ = ServiceClient::QueryServiceState();
  PushNotice(1, i18n::T("notice.svc_installed"));
}

void AppController::UninstallServiceInternal() {
  const std::wstring svc = exe_dir_ + L"\\verge-svc.exe";
  if (!fileExists(svc)) {
    PushNotice(3, i18n::T("notice.svc_exe_missing"));
    return;
  }
  if (running_via_service_ || settings_.tun) SetTunInternal(false);
  const ApiResult r = ServiceClient::Uninstall(svc);
  if (!r.ok) {
    PushNotice(3, i18n::TF("notice.svc_uninstall_failed", { toWide(r.error) }));
    return;
  }
  service_state_ = ServiceClient::QueryServiceState();
  PushNotice(1, i18n::T("notice.svc_uninstalled"));
}

// ---- public async commands ----
void AppController::StartCore() { Post([this] { StartCoreInternal(); }); }
void AppController::StopCore() { Post([this] { StopCoreInternal(); }); }
void AppController::SetMode(const std::wstring& mode) { Post([this, mode] { SetModeInternal(mode); }); }
void AppController::SelectProxy(const std::wstring& group, const std::wstring& node) {
  Post([this, group, node] { SelectProxyInternal(group, node); });
}
void AppController::RefreshProxies() { Post([this] { RefreshProxiesInternal(); }); }
void AppController::TestDelay(const std::wstring& name) { Post([this, name] { TestDelayInternal(name); }); }
void AppController::TestGroupDelay(const std::wstring& group) { Post([this, group] { TestGroupDelayInternal(group); }); }
void AppController::SetSystemProxy(bool on) { PostUrgent([this, on] { SetSystemProxyInternal(on); }); }
void AppController::SetTun(bool on) { PostUrgent([this, on] { SetTunInternal(on); }); }
void AppController::ApplySettings(const Settings& s) { Post([this, s] { ApplySettingsInternal(s); }); }
void AppController::ImportProfileUrl(const std::wstring& url) { Post([this, url] { ImportProfileUrlInternal(url); }); }
void AppController::ImportProfileFile(const std::wstring& path) {
  Post([this, path] { ImportProfileFileInternal(path); });
}
void AppController::UpdateProfile(const std::wstring& uid) { Post([this, uid] { UpdateProfileInternal(uid); }); }
void AppController::SetCurrentProfile(const std::wstring& uid) {
  Post([this, uid] { SetCurrentProfileInternal(uid); });
}
void AppController::RemoveProfile(const std::wstring& uid) { Post([this, uid] { RemoveProfileInternal(uid); }); }
void AppController::UpdateProfileMeta(const std::wstring& uid, const std::wstring& name, const std::wstring& url,
                                      int auto_update_minutes) {
  Post([this, uid, name, url, auto_update_minutes] {
    UpdateProfileMetaInternal(uid, name, url, auto_update_minutes);
  });
}

// 订阅自动更新：到点的远程订阅逐个走 UpdateProfileInternal（拉取 URL → 写文件 → 当前订阅重载核心）
void AppController::MaybeAutoUpdateProfiles() {
  std::vector<std::wstring> due;
  {
    std::lock_guard<std::mutex> lk(mu_);
    const long long now_s = static_cast<long long>(std::time(nullptr));
    for (const auto& p : profiles_.items) {
      if (p.type != L"remote" || p.url.empty()) continue;
      if (!p.allow_auto_update || p.update_interval_minutes <= 0) continue;
      if (std::find(updating_uids_.begin(), updating_uids_.end(), p.uid) != updating_uids_.end()) continue;
      const long long interval = static_cast<long long>(p.update_interval_minutes) * 60;
      if (p.updated > 0 && now_s - p.updated < interval) continue;
      due.push_back(p.uid);
    }
  }
  for (const auto& uid : due) {
    if (quitting_.load()) break;
    UpdateProfileInternal(uid);
  }
}
void AppController::UpdateProfileContent(const std::wstring& uid, const std::wstring& content) {
  Post([this, uid, content] { UpdateProfileContentInternal(uid, content); });
}
void AppController::InstallService() { Post([this] { InstallServiceInternal(); }); }
void AppController::UninstallService() { Post([this] { UninstallServiceInternal(); }); }
void AppController::DismissNotice(int id) {
  std::lock_guard<std::mutex> lk(mu_);
  notices_.erase(std::remove_if(notices_.begin(), notices_.end(), [id](const Notice& n) { return n.id == id; }),
                 notices_.end());
}
void AppController::DismissAllNotices() {
  std::lock_guard<std::mutex> lk(mu_);
  notices_.clear();
}
void AppController::Notify(int level, const std::wstring& text) { PushNotice(level, text); }

AppSnapshot AppController::Snapshot() const {
  AppSnapshot s;
  std::lock_guard<std::mutex> lk(mu_);
  s.core_state = state_;
  s.core_version = core_version_;
  s.core_error = core_error_;
  s.core_update_state = core_update_state_;
  s.core_latest_version = core_latest_tag_;
  s.core_update_msg = core_update_msg_;
  s.core_update_done = core_update_done_;
  s.core_update_total = core_update_size_;
  s.core_update_progress = core_update_size_ > 0 ? static_cast<float>(core_update_done_) / static_cast<float>(core_update_size_) : 0.0f;
  s.geo_update_state = geo_update_state_;
  s.geo_latest_version = geo_latest_version_;
  s.geo_update_msg = geo_update_msg_;
  s.geo_update_done = geo_update_done_;
  s.geo_update_total = geo_update_total_;
  s.geo_update_progress =
      geo_update_total_ > 0 ? static_cast<float>(geo_update_done_) / static_cast<float>(geo_update_total_) : 0.0f;
  s.app_update_state = app_update_state_;
  s.app_latest_version = app_latest_version_;
  s.app_release_url = app_release_url_;
  s.app_update_msg = app_update_msg_;
  s.app_update_done = app_update_done_;
  s.app_update_total = app_update_size_;
  s.app_update_progress =
      app_update_size_ > 0 ? static_cast<float>(app_update_done_) / static_cast<float>(app_update_size_) : 0.0f;
  s.exit_requested = exit_requested_;
  s.mode = settings_.mode;
  s.system_proxy = settings_.system_proxy;
  s.tun = settings_.tun;
  s.service_state = service_state_;
  s.mixed_port = settings_.mixed_port;
  s.controller_port = settings_.controller_port;
  s.data_dir = data_dir_;
  s.exe_dir = exe_dir_;
  s.current_profile_uid = profiles_.current;
  if (const Profile* p = currentProfile(profiles_)) s.current_profile_name = p->name;
  s.current_node = current_node_;
  s.current_node_group = current_node_group_;
  s.core_pid = core_pid_;
  s.running_via_service = running_via_service_;
  s.traffic_up = traffic_up_.load();
  s.traffic_down = traffic_down_.load();
  s.traffic_total_up = traffic_total_up_.load();
  s.traffic_total_down = traffic_total_down_.load();
  s.settings = settings_;
  for (const auto& p : profiles_.items) {
    ProfileView v;
    v.uid = p.uid;
    v.name = p.name;
    v.type = p.type;
    v.url = p.url;
    v.updated = p.updated;
    v.is_current = (p.uid == profiles_.current);
    v.has_extra = p.has_extra;
    v.extra = p.extra;
    v.update_interval_minutes = p.update_interval_minutes;
    v.allow_auto_update = p.allow_auto_update;
    for (const auto& u : updating_uids_) {
      if (u == p.uid) v.updating = true;
    }
    s.profiles.push_back(v);
  }
  for (const auto& g : proxies_.groups) {
    GroupView gv;
    gv.name = g.name;
    gv.type = g.type;
    gv.now = g.now;
    gv.selectable = (g.type == L"Selector");
    for (const auto& n : g.all) {
      NodeView nv;
      nv.name = n;
      for (const auto& nd : proxies_.nodes) {
        if (nd.name == n) {
          nv.type = nd.type;
          break;
        }
      }
      if (nv.type.empty()) nv.type = L"Group";
      gv.nodes.push_back(nv);
    }
    s.groups.push_back(gv);
  }
  s.delays = delays_;
  s.testing_group = testing_group_;
  const long long snapNow = NowMs();
  for (const auto& n : notices_) {
    if (n.expire_ms > 0 && snapNow >= n.expire_ms) continue;
    s.notices.push_back(n);
  }
  return s;
}

}  // namespace cvs

// Clash Verge Native · 应用控制器实现（A01）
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
#include "core/core_update.h"
#include "core/runtime_config.h"
#include "core/service_client.h"
#include "core/sysproxy.h"
#include "core/yaml_util.h"

namespace cvn {

namespace {

long long NowMs() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool FileExists(const std::wstring& p) {
  const DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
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
  const DWORD n = GetEnvironmentVariableW(L"CVN_CORE_PATH", buf, 1024);
  if (n > 0 && n < 1024 && FileExists(buf)) return buf;
  return exe_dir_ + L"\\verge-mihomo.exe";
}

void AppController::Post(std::function<void()> fn) {
  {
    std::lock_guard<std::mutex> lk(q_mu_);
    tasks_.push_back(std::move(fn));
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
  // 订阅自动更新：每 30s 检查一次各远程订阅是否到点（间隔由「编辑订阅」里的自动更新小时数决定）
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
      PushNotice(2, L"TUN 模式已自动关闭：服务已停止");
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
  PushNotice(3, L"核心已退出，代理已停止");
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
    const std::wstring msg = L"生成运行配置失败：" + rr.error;
    SetState(CoreState::Failed, msg);
    PushNotice(3, L"核心启动失败：" + msg);
    return;
  }
  secret_ = rr.secret;
  runtime_path_ = rr.path;
  LoadGroupOrder(rr.path);
  if (IsTcpPortListening(settings_.controller_port)) {
    const std::wstring msg = L"控制器端口 " + WInt(settings_.controller_port) + L" 已被占用";
    SetState(CoreState::Failed, msg);
    PushNotice(3, L"核心启动失败：" + msg);
    return;
  }
  const std::wstring corePath = ResolveCorePath();
  if (!FileExists(corePath)) {
    const std::wstring msg = L"找不到核心：" + corePath;
    SetState(CoreState::Failed, msg);
    PushNotice(3, L"核心启动失败：" + msg);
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
      PushNotice(2, L"TUN 启动失败，已回退普通模式：" + toWide(st.error));
    } else {
      PushNotice(2, L"TUN 需要先安装服务，已回退普通模式");
    }
    settings_.tun = false;
    saveSettings(data_dir_, settings_);
    rr = buildRuntimeConfig(settings_, profiles_, data_dir_);
    if (!rr.ok) {
      const std::wstring msg = L"生成运行配置失败：" + rr.error;
      SetState(CoreState::Failed, msg);
      PushNotice(3, L"核心启动失败：" + msg);
      return;
    }
    secret_ = rr.secret;
    runtime_path_ = rr.path;
  LoadGroupOrder(rr.path);
  }

  const ProcessStartResult pr = core_.Start(corePath, data_dir_, runtime_path_, CoreLogPath());
  if (!pr.ok) {
    const std::wstring msg = L"启动核心失败：" + toWide(pr.error);
    SetState(CoreState::Failed, msg);
    PushNotice(3, L"核心启动失败：" + msg);
    return;
  }
  if (!core_.WaitReady(settings_.controller_port, secret_, 9000)) {
    core_.Stop();
    const std::wstring msg = L"核心未在 9 秒内就绪（详见 logs\\core.log）";
    SetState(CoreState::Failed, msg);
    PushNotice(3, L"核心启动失败：" + msg);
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
      PushNotice(3, L"设置系统代理失败：" + toWide(sr.error));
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
    PushNotice(3, L"生成运行配置失败：" + rr.error);
    return;
  }
  PatchRuntimeSecret(rr.path, secret_);
  const ApiResult r = client_->Reload(rr.path);
  if (!r.ok) {
    PushNotice(3, L"重载配置失败：" + toWide(r.error));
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
    if (!r.ok) PushNotice(3, L"切换模式失败：" + toWide(r.error));
  }
}

void AppController::SelectProxyInternal(const std::wstring& group, const std::wstring& node) {
  if (!client_) {
    PushNotice(2, L"核心未运行");
    return;
  }
  const ApiResult r = client_->SelectProxy(group, node);
  if (!r.ok) {
    PushNotice(3, L"切换节点失败：" + toWide(r.error));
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
  RefreshProxiesInternal();
  PushNotice(1, L"已切换到 " + node, 0, 5000);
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
            PushNotice(1, L"测速完成：" + group + L"（" + std::to_wstring(total) + L" 个节点）", 0, 5000);
          });
        }
      }
    }).detach();
  }
}

// ===================== 内核（mihomo）版本检查 / 下载 / 安装 =====================
void AppController::CheckCoreFileAndVersion() {
  const std::wstring path = ResolveCorePath();
  const bool exists = FileExists(path);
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

void AppController::CheckCoreUpdateInternal(bool manual) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (core_update_state_ == 4 || core_update_state_ == 6) return;
    core_update_state_ = 1;
    core_update_msg_.clear();
  }
  // 网络查询放到独立线程，避免卡住 worker（核心启停/选节点等命令照常响应）
  std::thread([this, manual] {
    const std::wstring proxy = UpdateProxy();
    CoreReleaseInfo info;
    std::wstring err;
    bool ok = FetchLatestCoreRelease(&info, &err, proxy);
    if (!ok && !proxy.empty()) ok = FetchLatestCoreRelease(&info, &err, L"");
    Post([this, manual, ok, info, err] {
      bool notify = false;
      {
        std::lock_guard<std::mutex> lk(mu_);
        if (!ok) {
          if (manual) {
            core_update_state_ = 8;
            core_update_msg_ = err;
          } else {
            core_update_state_ = core_file_exists_ ? 0 : 7;
            core_update_msg_.clear();
          }
          return;
        }
        core_latest_tag_ = info.tag;
        core_update_asset_id_ = info.asset_id;
        core_update_size_ = info.size;
        core_update_msg_.clear();
        if (!core_file_exists_) {
          core_update_state_ = 7;
        } else if (IsNewerVersion(info.tag, core_version_)) {
          core_update_state_ = 3;
          notify = !manual;
        } else {
          core_update_state_ = 2;
        }
      }
      if (notify) PushNotice(1, L"发现内核新版本 " + info.tag + L"，可在 设置 → 核心版本 下载更新", -1, 8000);
    });
  }).detach();
}

void AppController::DownloadCoreUpdateInternal() {
  std::wstring tag;
  long long id = 0;
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (core_update_state_ != 3 && core_update_state_ != 7) return;
    tag = core_latest_tag_;
    id = core_update_asset_id_;
    core_update_state_ = 4;
    core_update_done_ = 0;
    core_update_msg_.clear();
  }
  const std::wstring dir = data_dir_ + L"\\core-update";
  std::thread([this, tag, id, dir] {
    const std::wstring proxy = UpdateProxy();
    std::wstring err;
    long long asset_id = id;
    std::wstring tagv = tag;
    if (asset_id == 0) {
      CoreReleaseInfo info;
      if (!FetchLatestCoreRelease(&info, &err, proxy) && (proxy.empty() || !FetchLatestCoreRelease(&info, &err, L""))) {
        Post([this, err] {
          std::lock_guard<std::mutex> lk(mu_);
          core_update_state_ = 8;
          core_update_msg_ = err;
        });
        return;
      }
      asset_id = info.asset_id;
      tagv = info.tag;
      std::lock_guard<std::mutex> lk(mu_);
      core_latest_tag_ = tagv;
      core_update_asset_id_ = asset_id;
      core_update_size_ = info.size;
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring zip = dir + L"\\mihomo-" + tagv + L".zip";
    const bool dl = DownloadCoreAsset(asset_id, zip,
                                      [this](long long done, long long total) {
                                        std::lock_guard<std::mutex> lk(mu_);
                                        core_update_done_ = done;
                                        if (total > 0) core_update_size_ = total;
                                      },
                                      &err, proxy);
    if (!dl) {
      Post([this, err] {
        std::lock_guard<std::mutex> lk(mu_);
        core_update_state_ = 8;
        core_update_msg_ = err;
      });
      return;
    }
    const std::wstring ex = dir + L"\\extract-" + tagv;
    if (!ExtractZipWithTar(zip, ex, &err)) {
      Post([this, err] {
        std::lock_guard<std::mutex> lk(mu_);
        core_update_state_ = 8;
        core_update_msg_ = err;
      });
      return;
    }
    std::wstring exe;
    WIN32_FIND_DATAW fd{};
    HANDLE fh = FindFirstFileW((ex + L"\\*.exe").c_str(), &fd);
    if (fh != INVALID_HANDLE_VALUE) {
      exe = ex + L"\\" + fd.cFileName;
      FindClose(fh);
    }
    if (exe.empty()) {
      Post([this] {
        std::lock_guard<std::mutex> lk(mu_);
        core_update_state_ = 8;
        core_update_msg_ = L"解压后未找到内核可执行文件";
      });
      return;
    }
    std::wstring out;
    unsigned long code = 1;
    if (!RunCapture(L"\"" + exe + L"\" -v", &out, &code) || code != 0) {
      Post([this] {
        std::lock_guard<std::mutex> lk(mu_);
        core_update_state_ = 8;
        core_update_msg_ = L"内核校验失败：无法运行 -v";
      });
      return;
    }
    int a[3]{}, b[3]{};
    if (!ParseVersionTriple(out, a) || !ParseVersionTriple(tagv, b) || a[0] != b[0] || a[1] != b[1] || a[2] != b[2]) {
      Post([this] {
        std::lock_guard<std::mutex> lk(mu_);
        core_update_state_ = 8;
        core_update_msg_ = L"内核校验失败：版本不符";
      });
      return;
    }
    Post([this, exe, tagv] {
      {
        std::lock_guard<std::mutex> lk(mu_);
        core_pending_exe_ = exe;
        core_update_state_ = 5;
        core_update_done_ = core_update_size_;
      }
      PushNotice(1, L"内核 " + tagv + L" 已下载并校验，可在 设置 → 核心版本 安装", -1, 8000);
    });
  }).detach();
}

void AppController::InstallCoreUpdateInternal() {
  std::wstring tag, pending;
  bool tun = false;
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (core_update_state_ != 5) return;
    tun = settings_.tun;
    tag = core_latest_tag_;
    pending = core_pending_exe_;
  }
  if (tun) {
    std::lock_guard<std::mutex> lk(mu_);
    core_update_msg_ = L"TUN 开启中，请先关闭 TUN 再安装";
    return;
  }
  if (pending.empty()) return;
  {
    std::lock_guard<std::mutex> lk(mu_);
    core_update_state_ = 6;
    core_update_msg_.clear();
  }
  auto fail = [this](const std::wstring& msg) {
    std::lock_guard<std::mutex> lk(mu_);
    core_update_state_ = 8;
    core_update_msg_ = msg;
  };
  if (GetEnvironmentVariableW(L"CVN_CORE_PATH", nullptr, 0) > 0) {
    fail(L"已通过 CVN_CORE_PATH 指定内核，跳过替换");
    return;
  }
  const std::wstring target = ResolveCorePath();
  CoreState st;
  bool keep_sysproxy = false;
  { std::lock_guard<std::mutex> lk(mu_); st = state_; keep_sysproxy = settings_.system_proxy; }
  const bool was_running = (st == CoreState::Running && client_);
  if (was_running) StopCoreInternal();
  const std::wstring bak = target + L".bak";
  bool ok = true;
  if (FileExists(target)) {
    if (!MoveFileExW(target.c_str(), bak.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) ok = false;
  }
  if (ok && !CopyFileW(pending.c_str(), target.c_str(), FALSE)) ok = false;
  if (!ok) {
    if (FileExists(bak) && !FileExists(target)) MoveFileExW(bak.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
    fail(L"替换内核文件失败（文件可能被占用）");
    if (was_running) {
      { std::lock_guard<std::mutex> lk(mu_); settings_.system_proxy = keep_sysproxy; }
      StartCoreInternal();
    }
    return;
  }
  {
    std::lock_guard<std::mutex> lk(mu_);
    core_version_ = tag;
    core_update_state_ = 2;
    core_update_msg_.clear();
    core_pending_exe_.clear();
  }
  PushNotice(1, L"内核已更新到 " + tag, -1, 8000);
  if (was_running) {
    // StopCoreInternal 会关掉系统代理；重启核心前恢复用户原来的系统代理开关
    { std::lock_guard<std::mutex> lk(mu_); settings_.system_proxy = keep_sysproxy; }
    StartCoreInternal();
  }
}

void AppController::CheckCoreUpdate(bool manual) { Post([this, manual] { CheckCoreUpdateInternal(manual); }); }
void AppController::DownloadCoreUpdate() { Post([this] { DownloadCoreUpdateInternal(); }); }
void AppController::InstallCoreUpdate() { Post([this] { InstallCoreUpdateInternal(); }); }
void AppController::CheckGeoUpdate(bool manual) { Post([this, manual] { CheckGeoUpdateInternal(manual); }); }
void AppController::UpdateGeoData() { Post([this] { UpdateGeoDataInternal(); }); }

// 更新下载走内核混合端口代理（内核运行时），否则直连
std::wstring AppController::UpdateProxy() const {
  std::lock_guard<std::mutex> lk(mu_);
  if (state_ == CoreState::Running && settings_.mixed_port > 0) {
    return L"127.0.0.1:" + std::to_wstring(settings_.mixed_port);
  }
  return L"";
}

// GeoIP 数据（MetaCubeX/meta-rules-dat）：本地文件大小与最新 release 资产大小比对判断是否有更新
void AppController::CheckGeoUpdateInternal(bool manual) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (geo_update_state_ == 4) return;
    geo_update_state_ = 1;
    geo_update_msg_.clear();
  }
  const std::wstring dir = data_dir_;
  std::thread([this, manual, dir] {
    const std::wstring proxy = UpdateProxy();
    GeoReleaseInfo info;
    std::wstring err;
    bool ok = FetchLatestGeoRelease(&info, &err, proxy);
    if (!ok && !proxy.empty()) ok = FetchLatestGeoRelease(&info, &err, L"");
    bool up_to_date = false;
    if (ok) {
      auto fsz = [](const std::wstring& p) -> long long {
        WIN32_FILE_ATTRIBUTE_DATA d{};
        if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return -1;
        return (static_cast<long long>(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
      };
      const long long c = fsz(dir + L"\\Country.mmdb");
      const long long m = fsz(dir + L"\\geoip.metadb");
      const long long g = fsz(dir + L"\\geoip.dat");
      const long long s = fsz(dir + L"\\geosite.dat");
      up_to_date = (c == info.geoip_metadb_size || m == info.geoip_metadb_size) && g == info.geoip_dat_size &&
                   s == info.geosite_dat_size;
    }
    Post([this, manual, ok, info, err, up_to_date] {
      bool notify = false;
      {
        std::lock_guard<std::mutex> lk(mu_);
        if (!ok) {
          if (manual) {
            geo_update_state_ = 5;
            geo_update_msg_ = err;
          } else {
            geo_update_state_ = 0;
            geo_update_msg_.clear();
          }
          return;
        }
        geo_latest_version_ = info.published;
        geo_asset_geoip_dat_ = info.geoip_dat_id;
        geo_asset_geosite_dat_ = info.geosite_dat_id;
        geo_asset_geoip_metadb_ = info.geoip_metadb_id;
        geo_size_geoip_dat_ = info.geoip_dat_size;
        geo_size_geosite_dat_ = info.geosite_dat_size;
        geo_size_geoip_metadb_ = info.geoip_metadb_size;
        geo_update_msg_.clear();
        if (up_to_date) {
          geo_update_state_ = 2;
        } else {
          geo_update_state_ = 3;
          notify = !manual;
        }
      }
      if (notify) PushNotice(1, L"发现 GeoIP 数据更新（" + info.published + L"），可在 设置 → GeoIP 数据 更新", -1, 8000);
    });
  }).detach();
}

void AppController::UpdateGeoDataInternal() {
  std::wstring ver;
  long long id_geo = 0, id_site = 0, id_mmdb = 0, sz_geo = 0, sz_site = 0, sz_mmdb = 0;
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (geo_update_state_ == 4) return;
    geo_update_state_ = 4;
    geo_update_done_ = 0;
    geo_update_total_ = 0;
    geo_update_msg_.clear();
    ver = geo_latest_version_;
    id_geo = geo_asset_geoip_dat_;
    id_site = geo_asset_geosite_dat_;
    id_mmdb = geo_asset_geoip_metadb_;
    sz_geo = geo_size_geoip_dat_;
    sz_site = geo_size_geosite_dat_;
    sz_mmdb = geo_size_geoip_metadb_;
  }
  const std::wstring dir = data_dir_;
  const std::wstring tmp = dir + L"\\geo-update";
  std::thread([this, dir, tmp, ver, id_geo, id_site, id_mmdb, sz_geo, sz_site, sz_mmdb] {
    auto fail = [this](const std::wstring& msg) {
      std::lock_guard<std::mutex> lk(mu_);
      geo_update_state_ = 5;
      geo_update_msg_ = msg;
    };
    std::wstring v = ver;
    long long a = id_geo, b = id_site, c = id_mmdb, sa = sz_geo, sb = sz_site, sc = sz_mmdb;
    const std::wstring proxy = UpdateProxy();
    if (a == 0 || b == 0 || c == 0) {
      GeoReleaseInfo info;
      std::wstring err;
      if (!FetchLatestGeoRelease(&info, &err, proxy) && (proxy.empty() || !FetchLatestGeoRelease(&info, &err, L""))) {
        fail(err);
        return;
      }
      v = info.published;
      a = info.geoip_dat_id;
      b = info.geosite_dat_id;
      c = info.geoip_metadb_id;
      sa = info.geoip_dat_size;
      sb = info.geosite_dat_size;
      sc = info.geoip_metadb_size;
      std::lock_guard<std::mutex> lk(mu_);
      geo_latest_version_ = v;
      geo_asset_geoip_dat_ = a;
      geo_asset_geosite_dat_ = b;
      geo_asset_geoip_metadb_ = c;
      geo_size_geoip_dat_ = sa;
      geo_size_geosite_dat_ = sb;
      geo_size_geoip_metadb_ = sc;
    }
    CreateDirectoryW(tmp.c_str(), nullptr);
    {
      std::lock_guard<std::mutex> lk(mu_);
      geo_update_total_ = sa + sb + sc;
    }
    struct Job { long long id; const wchar_t* name; long long size; };
    const Job jobs[3] = { { a, L"geoip.dat", sa }, { b, L"geosite.dat", sb }, { c, L"geoip.metadb", sc } };
    long long base = 0;
    for (const Job& j : jobs) {
      const std::wstring dest = tmp + L"\\" + j.name;
      DeleteFileW(dest.c_str());
      std::wstring err;
      const bool ok = DownloadReleaseAsset(
          L"MetaCubeX/meta-rules-dat", j.id, dest,
          [this, base](long long done, long long) {
            std::lock_guard<std::mutex> lk(mu_);
            geo_update_done_ = base + done;
          },
          &err, proxy);
      if (!ok) {
        fail(err);
        return;
      }
      WIN32_FILE_ATTRIBUTE_DATA d{};
      long long got = -1;
      if (GetFileAttributesExW(dest.c_str(), GetFileExInfoStandard, &d)) {
        got = (static_cast<long long>(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
      }
      if (j.size > 0 && got != j.size) {
        fail(L"下载文件大小不符：" + std::wstring(j.name));
        return;
      }
      base += (got > 0 ? got : j.size);
      {
        std::lock_guard<std::mutex> lk(mu_);
        geo_update_done_ = base;
      }
    }
    // 安装回到 worker 线程：停核心 → 替换 → 重启核心
    Post([this, dir, tmp, v] {
      CoreState st;
      bool keep_sysproxy = false;
      { std::lock_guard<std::mutex> lk(mu_); st = state_; keep_sysproxy = settings_.system_proxy; }
      const bool was_running = (st == CoreState::Running && client_);
      if (was_running) StopCoreInternal();
      bool ok = true;
      if (!CopyFileW((tmp + L"\\geoip.dat").c_str(), (dir + L"\\geoip.dat").c_str(), FALSE)) ok = false;
      if (ok && !CopyFileW((tmp + L"\\geosite.dat").c_str(), (dir + L"\\geosite.dat").c_str(), FALSE)) ok = false;
      if (ok && !CopyFileW((tmp + L"\\geoip.metadb").c_str(), (dir + L"\\Country.mmdb").c_str(), FALSE)) ok = false;
      if (!ok) {
        {
          std::lock_guard<std::mutex> lk(mu_);
          geo_update_state_ = 5;
          geo_update_msg_ = L"替换 GeoIP 文件失败（文件可能被占用）";
        }
        if (was_running) {
          { std::lock_guard<std::mutex> lk(mu_); settings_.system_proxy = keep_sysproxy; }
          StartCoreInternal();
        }
        return;
      }
      DeleteFileW((dir + L"\\geoip.metadb").c_str());  // 统一用 Country.mmdb
      {
        std::lock_guard<std::mutex> lk(mu_);
        geo_update_state_ = 2;
        geo_update_msg_.clear();
      }
      PushNotice(1, L"GeoIP 数据已更新（" + v + L"）", -1, 8000);
      if (was_running) {
        { std::lock_guard<std::mutex> lk(mu_); settings_.system_proxy = keep_sysproxy; }
        StartCoreInternal();
      }
    });
  }).detach();
}

void AppController::SetSystemProxyInternal(bool on) {
  CoreState st;
  { std::lock_guard<std::mutex> lk(mu_); st = state_; }
  if (on) {
    if (st != CoreState::Running) {
      PushNotice(2, L"核心未运行，无法开启系统代理");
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
      PushNotice(3, L"设置系统代理失败：" + toWide(r.error));
      return;
    }
    {
      std::lock_guard<std::mutex> lk(mu_);
      settings_.system_proxy = true;
      saveSettings(data_dir_, settings_);
    }
    PushNotice(1, L"系统代理已开启");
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
    PushNotice(1, L"系统代理已关闭");
  }
}

void AppController::SetTunInternal(bool on) {
  if (on) {
    if (service_state_ != 3) {
      PushNotice(2, L"TUN 需要先安装服务，请在 设置 → TUN 模式 右侧点击「安装服务」");
      return;
    }
    CoreState st;
    { std::lock_guard<std::mutex> lk(mu_); st = state_; }
    if (st != CoreState::Running) {
      PushNotice(2, L"核心未运行，无法开启 TUN");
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
      PushNotice(3, L"开启 TUN 失败：" + rr.error);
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
        client_ = std::move(c);
        {
          std::lock_guard<std::mutex> lk(mu_);
          running_via_service_ = true;
          core_pid_ = pid;
          state_ = CoreState::Running;
        }
        StartTraffic();
        RefreshProxiesInternal();
        PushNotice(1, L"TUN 已开启");
        return;
      }
      sr = ApiResult::Fail("controller not ready");
    }
    ServiceClient::Stop();
    {
      std::lock_guard<std::mutex> lk(mu_);
      settings_.tun = false;
      saveSettings(data_dir_, settings_);
    }
    PushNotice(3, L"开启 TUN 失败，已回退普通模式：" + toWide(sr.error));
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
      PushNotice(1, L"TUN 已关闭");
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
  if (sysChanged) SetSystemProxyInternal(s.system_proxy);
  if (tunChanged) SetTunInternal(s.tun);
  if (!headless_ && merged.auto_launch != old.auto_launch) {
    const std::wstring exe = exe_dir_ + L"\\ClashVergeNative.exe";
    const ApiResult r = AutoStart::SetEnabled(merged.auto_launch, exe);
    if (!r.ok) PushNotice(3, L"设置开机自启失败：" + toWide(r.error));
  }
  const bool runtimeChanged = merged.mixed_port != old.mixed_port || merged.allow_lan != old.allow_lan ||
                              merged.tun_stack != old.tun_stack || merged.mode != old.mode ||
                              merged.controller_port != old.controller_port || merged.log_level != old.log_level ||
                              merged.dedup_group != old.dedup_group;
  if (runtimeChanged) {
    CoreState st;
    { std::lock_guard<std::mutex> lk(mu_); st = state_; }
    if (st == CoreState::Running && running_via_service_) {
      PushNotice(2, L"TUN 运行中，端口/TUN 栈修改将在下次启动生效");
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
  std::wstring uid, err;
  std::wstring autoName = UrlHostOf(url);
  if (!importFromUrl(data_dir_, profiles_, url, autoName, &uid, &err)) {
    PushNotice(3, L"导入失败：" + err);
    return;
  }
  saveProfiles(data_dir_, profiles_);
  setCurrent(profiles_, uid);
  saveProfiles(data_dir_, profiles_);
  PushNotice(1, L"订阅已导入");
  ReloadCurrentProfileInternal();
}

void AppController::ImportProfileFileInternal(const std::wstring& path) {
  if (path.empty()) return;
  std::wstring uid, err;
  if (!importFromFile(data_dir_, profiles_, path, L"", &uid, &err)) {
    PushNotice(3, L"导入失败：" + err);
    return;
  }
  saveProfiles(data_dir_, profiles_);
  if (profiles_.current.empty()) setCurrent(profiles_, uid);
  saveProfiles(data_dir_, profiles_);
  PushNotice(1, L"已导入本地配置");
  if (profiles_.current == uid) ReloadCurrentProfileInternal();
}

void AppController::UpdateProfileInternal(const std::wstring& uid) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    updating_uids_.push_back(uid);
  }
  std::wstring err;
  const bool ok = updateProfile(data_dir_, profiles_, uid, &err);
  {
    std::lock_guard<std::mutex> lk(mu_);
    updating_uids_.erase(std::remove(updating_uids_.begin(), updating_uids_.end(), uid), updating_uids_.end());
  }
  if (!ok) {
    PushNotice(3, L"更新失败：" + err);
    return;
  }
  saveProfiles(data_dir_, profiles_);
  PushNotice(1, L"订阅已更新");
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
    PushNotice(1, L"订阅信息已保存");
    return;
  }
}

void AppController::UpdateProfileContentInternal(const std::wstring& uid, const std::wstring& content) {
  const Profile* p = findProfile(profiles_, uid);
  if (!p) return;
  const std::string body = toUtf8(content);
  std::wstring err;
  if (!validateSubscriptionYaml(body, &err)) {
    PushNotice(3, L"保存失败：" + err);
    return;
  }
  if (!writeFileAtomic(profileFilePath(data_dir_, *p), body, &err)) {
    PushNotice(3, L"保存失败：" + err);
    return;
  }
  PushNotice(1, L"订阅内容已保存");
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
  PushNotice(1, L"已切换订阅");
  ReloadCurrentProfileInternal();
}

void AppController::RemoveProfileInternal(const std::wstring& uid) {
  const bool was_current = (profiles_.current == uid);
  std::wstring err;
  if (!removeProfile(data_dir_, profiles_, uid, &err)) {
    PushNotice(3, L"删除失败：" + err);
    return;
  }
  saveProfiles(data_dir_, profiles_);
  PushNotice(1, L"已删除订阅");
  if (was_current) {
    // 删掉当前订阅后：有下一个订阅就切过去；一个都不剩时也保持内核运行（空配置直连）
    CoreState st;
    { std::lock_guard<std::mutex> lk(mu_); st = state_; }
    if (st == CoreState::Running) ReloadCurrentProfileInternal();
  }
}

void AppController::InstallServiceInternal() {
  const std::wstring svc = exe_dir_ + L"\\verge-svc.exe";
  if (!FileExists(svc)) {
    PushNotice(3, L"找不到 verge-svc.exe");
    return;
  }
  const ApiResult r = ServiceClient::Install(svc);
  if (!r.ok) {
    PushNotice(3, L"安装服务失败：" + toWide(r.error));
    return;
  }
  service_state_ = ServiceClient::QueryServiceState();
  PushNotice(1, L"服务已安装");
}

void AppController::UninstallServiceInternal() {
  const std::wstring svc = exe_dir_ + L"\\verge-svc.exe";
  if (!FileExists(svc)) {
    PushNotice(3, L"找不到 verge-svc.exe");
    return;
  }
  if (running_via_service_ || settings_.tun) SetTunInternal(false);
  const ApiResult r = ServiceClient::Uninstall(svc);
  if (!r.ok) {
    PushNotice(3, L"卸载服务失败：" + toWide(r.error));
    return;
  }
  service_state_ = ServiceClient::QueryServiceState();
  PushNotice(1, L"服务已卸载");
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
void AppController::SetSystemProxy(bool on) { Post([this, on] { SetSystemProxyInternal(on); }); }
void AppController::SetTun(bool on) { Post([this, on] { SetTunInternal(on); }); }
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

}  // namespace cvn

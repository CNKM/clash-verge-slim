// Clash Verge Slim · 应用控制器（A01）：状态机、命令队列、核心/配置/系统代理/TUN 编排
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/core_process.h"
#include "core/core_update.h"
#include "core/mihomo_client.h"
#include "core/profiles.h"
#include "core/settings.h"

namespace cvs {

enum class CoreState { Stopped = 0, Starting = 1, Running = 2, Failed = 3 };

struct Notice {
  int id = 0;
  int level = 1;  // 1 info / 2 warn / 3 error
  std::wstring text;
  int scope = -1;          // -1 = 所有页面；否则仅该 PageId 页面显示
  long long expire_ms = 0;  // 0 = 不自动消失；否则到点自动移除
};

struct ProfileView {
  std::wstring uid, name, type, url;
  long long updated = 0;
  bool is_current = false;
  bool has_extra = false;
  ProfileExtra extra;
  bool updating = false;
  int update_interval_minutes = 0;
  bool allow_auto_update = false;
};

struct NodeView {
  std::wstring name, type;
};

struct GroupView {
  std::wstring name, type, now;
  bool selectable = false;
  std::vector<NodeView> nodes;
};

  inline constexpr wchar_t kAppVersion[] = L"0.1.6";

struct AppSnapshot {
  CoreState core_state = CoreState::Stopped;
  std::wstring core_version, core_error;
  // 内核文件与更新状态：0 未知 / 1 检查中 / 2 已是最新 / 3 有更新 / 4 下载中 / 5 已下载待安装 /
  // 6 安装中 / 7 内核文件缺失 / 8 失败
  int core_update_state = 0;
  std::wstring core_latest_version, core_update_msg;
  float core_update_progress = 0.0f;
  long long core_update_done = 0, core_update_total = 0;
  // GeoIP 数据（Country.mmdb / geoip.dat / geosite.dat）更新状态：0 未知 / 1 检查中 / 2 已是最新 /
  // 3 有更新 / 4 更新中 / 5 失败
  int geo_update_state = 0;
  std::wstring geo_latest_version, geo_update_msg;
  float geo_update_progress = 0.0f;
  long long geo_update_done = 0, geo_update_total = 0;
  // 程序自身版本（GitHub Releases）：0 未知 / 1 检查中 / 2 已是最新 / 3 有新版本 /
  // 4 下载中 / 5 已下载待安装 / 6 正在更新 / 7 失败
  int app_update_state = 0;
  std::wstring app_latest_version, app_release_url, app_update_msg;
  float app_update_progress = 0.0f;
  long long app_update_done = 0, app_update_total = 0;
  bool exit_requested = false;
  std::wstring mode = L"rule";
  bool system_proxy = false, tun = false;
  int service_state = 0;  // 0 unknown / 1 not installed / 2 installed stopped / 3 running
  int mixed_port = 7897, controller_port = 19097;
  std::wstring data_dir, exe_dir;
  std::wstring current_profile_uid, current_profile_name, current_node, current_node_group;
  unsigned long core_pid = 0;
  bool running_via_service = false;
  uint64_t traffic_up = 0, traffic_down = 0;
  uint64_t traffic_total_up = 0, traffic_total_down = 0;  // 本次运行累计（程序启动起，核心重启不清零）
  Settings settings;
  std::vector<ProfileView> profiles;
  std::vector<GroupView> groups;
  std::map<std::wstring, int> delays;  // node -> ms; -1 = timeout/fail
  std::wstring testing_group;          // 非空 = 正在测速该分组
  std::vector<Notice> notices;
  std::wstring app_version = kAppVersion;
};

class AppController {
 public:
  static AppController& Instance();

  void Start(const std::wstring& data_dir, const std::wstring& exe_dir, bool headless);
  void Shutdown();
  AppSnapshot Snapshot() const;

  // 异步命令（投递到 worker 线程）
  void StartCore();
  void StopCore();
  void SetMode(const std::wstring& mode);
  void SelectProxy(const std::wstring& group, const std::wstring& node);
  void RefreshProxies();
  void TestDelay(const std::wstring& name);
  void TestGroupDelay(const std::wstring& group);
  void SetSystemProxy(bool on);
  void SetTun(bool on);
  void ApplySettings(const Settings& s);
  void ImportProfileUrl(const std::wstring& url);
  void ImportProfileFile(const std::wstring& path);
  void UpdateProfile(const std::wstring& uid);
  void SetCurrentProfile(const std::wstring& uid);
  void RemoveProfile(const std::wstring& uid);
  void UpdateProfileMeta(const std::wstring& uid, const std::wstring& name, const std::wstring& url,
                         int auto_update_minutes = -1);
  void UpdateProfileContent(const std::wstring& uid, const std::wstring& content);
  std::wstring ReadProfileContent(const std::wstring& uid) const;
  void InstallService();
  void UninstallService();
  void CheckCoreUpdate(bool manual);
  void DownloadCoreUpdate();
  void InstallCoreUpdate();
  void CheckGeoUpdate(bool manual);
  void UpdateGeoData();
  void CheckAppUpdate(bool manual);
  void DownloadAppUpdate();
  void InstallAppUpdate();
  void DismissNotice(int id);
  void DismissAllNotices();
  void Notify(int level, const std::wstring& text);  // UI 侧即时提示（toast/notice）

 private:
  AppController() = default;
  void Post(std::function<void()> fn);
  void PostUrgent(std::function<void()> fn);  // 插到队首：用户开关（TUN / 系统代理）不被排队任务拖延
  void WorkerLoop();
  void Tick();

  void StartCoreInternal();
  void StopCoreInternal();
  void ReloadCurrentProfileInternal();
  void HandleCoreLost();
  void SetModeInternal(const std::wstring& mode);
  void SelectProxyInternal(const std::wstring& group, const std::wstring& node);
  void RefreshProxiesInternal();
  void TestDelayInternal(const std::wstring& name);
  void TestGroupDelayInternal(const std::wstring& group);
  void SetSystemProxyInternal(bool on);
  void SetTunInternal(bool on);
  void ApplySettingsInternal(const Settings& s);
  void ImportProfileUrlInternal(const std::wstring& url);
  void ImportProfileFileInternal(const std::wstring& path);
  void UpdateProfileInternal(const std::wstring& uid);
  // 网络抓取在独立线程做，结果 Post 回 worker 后由这两个函数落盘
  void ApplyProfileImportInternal(const std::wstring& url, const std::wstring& autoName, const HttpResult& r);
  void ApplyProfileUpdateInternal(const std::wstring& uid, const HttpResult& r);
  void SetCurrentProfileInternal(const std::wstring& uid);
  void RemoveProfileInternal(const std::wstring& uid);
  void UpdateProfileMetaInternal(const std::wstring& uid, const std::wstring& name, const std::wstring& url,
                                 int auto_update_minutes);
  void MaybeAutoUpdateProfiles();
  void UpdateProfileContentInternal(const std::wstring& uid, const std::wstring& content);
  void LoadGroupOrder(const std::wstring& runtime_path);
  void EnsureGeoData();
  std::wstring UpdateProxy() const;
  void CheckCoreFileAndVersion();
  void CheckCoreUpdateInternal(bool manual);
  void DownloadCoreUpdateInternal();
  void InstallCoreUpdateInternal();
  void CheckGeoUpdateInternal(bool manual);
  void UpdateGeoDataInternal();
  void CheckAppUpdateInternal(bool manual);
  // 统一：后台线程查 GitHub Release（独立线程，代理回退由 FetchLatestRelease 处理），完成后 Post 回 worker
  void FetchReleaseAsync(const std::wstring& repo,
                         std::function<void(const ReleaseInfo&, bool, const std::wstring&)> done);
  void DownloadAppUpdateInternal();
  void InstallAppUpdateInternal();
  void InstallServiceInternal();
  void UninstallServiceInternal();
  void StartTraffic();
  void StopTraffic();
  void PushNotice(int level, const std::wstring& text, int scope = -1, long long ttl_ms = 0);
  void SetState(CoreState s, const std::wstring& err = L"");
  void RecomputeCurrentNode();
  std::wstring ResolveCorePath() const;
  std::wstring BackupPath() const;
  std::wstring CoreLogPath() const;
  bool WaitReadyClient(MihomoClient& c, int timeout_ms);
  bool PatchRuntimeSecret(const std::wstring& path, const std::wstring& secret);

  std::wstring data_dir_, exe_dir_;
  bool headless_ = false;
  bool started_ = false;
  std::atomic<bool> quitting_{false};

  mutable std::mutex mu_;
  Settings settings_;
  Profiles profiles_;
  CoreState state_ = CoreState::Stopped;
  std::wstring core_version_, core_error_;
  std::atomic<bool> running_via_service_{ false };  // UI 线程 Snapshot() 也会读，故用原子量
  unsigned long core_pid_ = 0;
  int service_state_ = 0;
  std::wstring secret_, runtime_path_;
  ProxiesSnapshot proxies_;
  bool proxies_valid_ = false;
  std::map<std::wstring, int> delays_;
  std::wstring testing_group_;
  bool auto_group_tested_ = false;  // 本次核心就绪后已自动测速默认分组（第一个分组）
  std::vector<std::wstring> group_order_;  // 订阅 proxy-groups 顺序（芯片从左到右）
  // 内核文件与更新
  int core_update_state_ = 0;
  std::wstring core_latest_tag_, core_update_msg_, core_pending_exe_;
  long long core_update_asset_id_ = 0, core_update_size_ = 0, core_update_done_ = 0;
  bool core_file_exists_ = true;
  bool core_probe_done_ = false, core_auto_checked_ = false;
  // GeoIP 数据更新
  int geo_update_state_ = 0;
  std::wstring geo_latest_version_, geo_update_msg_;
  long long geo_update_done_ = 0, geo_update_total_ = 0;
  long long geo_asset_geoip_dat_ = 0, geo_asset_geosite_dat_ = 0, geo_asset_geoip_metadb_ = 0;
  long long geo_size_geoip_dat_ = 0, geo_size_geosite_dat_ = 0, geo_size_geoip_metadb_ = 0;
  bool geo_auto_checked_ = false;
  // 程序自身版本（GitHub Releases）更新
  int app_update_state_ = 0;
  std::wstring app_latest_version_, app_release_url_, app_update_msg_, app_update_asset_name_, app_update_zip_;
  long long app_update_asset_id_ = 0, app_update_size_ = 0, app_update_done_ = 0;
  bool app_auto_checked_ = false, exit_requested_ = false;
  long long start_ms_ = 0;
  std::vector<Notice> notices_;
  int next_notice_id_ = 1;
  std::wstring current_node_, current_node_group_;
  std::wstring focus_group_;  // 用户最近手动选节点的分组；状态栏「当前节点」跟随它，未选过则取第一个分组
  std::vector<std::wstring> updating_uids_;
  std::atomic<uint64_t> traffic_up_{0}, traffic_down_{0};
  std::atomic<uint64_t> traffic_total_up_{0}, traffic_total_down_{0};  // 只在程序启动时为 0，StopTraffic 不清

  // 仅 worker 线程使用
  std::unique_ptr<MihomoClient> client_;
  CoreProcess core_;

  // worker
  std::thread worker_;
  std::mutex q_mu_;
  std::condition_variable q_cv_;
  std::deque<std::function<void()>> tasks_;

  // traffic
  std::thread traffic_thread_;
  std::atomic<bool> traffic_stop_{true};

  long long last_tick_ms_ = 0;
  long long last_auto_update_ms_ = 0;
  long long last_proxies_ms_ = 0;
  long long last_service_ms_ = 0;
};

}  // namespace cvs

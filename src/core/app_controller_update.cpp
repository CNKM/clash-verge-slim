// Clash Verge Slim · 应用控制器 · 更新流程（内核 / GeoIP 数据 / 程序自身）
// 从 app_controller.cpp 拆出：GitHub Release 查询、资产下载、解压安装与重启。
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/app_controller.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "core/core_update.h"
#include "core/i18n.h"
#include "core/service_client.h"
#include "core/yaml_util.h"

namespace cvs {

// 统一的后台 GitHub Release 查询：独立线程 + 代理回退（FetchLatestRelease 内部处理）→ Post 回 worker 线程
void AppController::FetchReleaseAsync(const std::wstring& repo,
                                      std::function<void(const ReleaseInfo&, bool, const std::wstring&)> done) {
  std::thread([this, repo, done] {
    const std::wstring proxy = UpdateProxy();
    ReleaseInfo info;
    std::wstring err;
    const bool ok = FetchLatestRelease(repo, &info, &err, proxy);
    Post([this, ok, info, err, done] { done(info, ok, err); });
  }).detach();
}

void AppController::CheckCoreUpdateInternal(bool manual) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (core_update_state_ == 4 || core_update_state_ == 6) return;
    core_update_state_ = 1;
    core_update_msg_.clear();
  }
  FetchReleaseAsync(L"MetaCubeX/mihomo", [this, manual](const ReleaseInfo& ri, bool ok, const std::wstring& err) {
    CoreReleaseInfo info;
    std::wstring serr;
    if (ok) ok = SelectCoreRelease(ri, &info, &serr);
    bool notify = false;
    {
      std::lock_guard<std::mutex> lk(mu_);
      if (!ok) {
        if (manual) {
          core_update_state_ = 8;
          core_update_msg_ = serr.empty() ? err : serr;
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
    if (notify) PushNotice(1, i18n::TF("notice.core_update_found", { info.tag }), -1, 8000);
  });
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
        core_update_msg_ = i18n::T("err.extract_no_core");
      });
      return;
    }
    std::wstring out;
    unsigned long code = 1;
    if (!RunCapture(L"\"" + exe + L"\" -v", &out, &code) || code != 0) {
      Post([this] {
        std::lock_guard<std::mutex> lk(mu_);
        core_update_state_ = 8;
        core_update_msg_ = i18n::T("err.core_verify_run");
      });
      return;
    }
    int a[3]{}, b[3]{};
    if (!ParseVersionTriple(out, a) || !ParseVersionTriple(tagv, b) || a[0] != b[0] || a[1] != b[1] || a[2] != b[2]) {
      Post([this] {
        std::lock_guard<std::mutex> lk(mu_);
        core_update_state_ = 8;
        core_update_msg_ = i18n::T("err.core_verify_version");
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
      PushNotice(1, i18n::TF("notice.core_downloaded", { tagv }), -1, 8000);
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
    core_update_msg_ = i18n::T("err.tun_on_install");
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
  if (GetEnvironmentVariableW(L"CVS_CORE_PATH", nullptr, 0) > 0) {
    fail(i18n::T("err.core_path_override"));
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
  if (fileExists(target)) {
    if (!MoveFileExW(target.c_str(), bak.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) ok = false;
  }
  if (ok && !CopyFileW(pending.c_str(), target.c_str(), FALSE)) ok = false;
  if (!ok) {
    if (fileExists(bak) && !fileExists(target)) MoveFileExW(bak.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
    fail(i18n::T("err.core_replace_failed"));
    if (was_running) {
      { std::lock_guard<std::mutex> lk(mu_); settings_.system_proxy = keep_sysproxy; }
      StartCoreInternal();
    }
    return;
  }
  {
    std::lock_guard<std::mutex> lk(mu_);
    core_version_ = tag;
    core_file_exists_ = true;
    core_update_state_ = 2;
    core_update_msg_.clear();
    core_pending_exe_.clear();
  }
  PushNotice(1, i18n::TF("notice.core_updated", { tag }), -1, 8000);
  // 服务已安装：新核心的 SHA-256 要用一次 UAC 重新钉进 HKLM（服务只跑管理员批准过的核心）
  if (ServiceClient::QueryServiceState() >= 2) {
    const std::wstring svc = exe_dir_ + L"\\verge-svc.exe";
    const ApiResult ar = fileExists(svc) ? ServiceClient::InstallCore(svc, target) : ApiResult::Fail("verge-svc.exe not found");
    if (!ar.ok) PushNotice(2, i18n::T("notice.svc_core_not_approved"), -1, 8000);
  }
  if (was_running) {
    // StopCoreInternal 会关掉系统代理；重启核心前恢复用户原来的系统代理开关
    { std::lock_guard<std::mutex> lk(mu_); settings_.system_proxy = keep_sysproxy; }
  }
  // 无论安装前是否在运行（内核缺失/启动失败时也一样）：安装完成后直接启动内核
  StartCoreInternal();
}

void AppController::CheckCoreUpdate(bool manual) { Post([this, manual] { CheckCoreUpdateInternal(manual); }); }
void AppController::DownloadCoreUpdate() { Post([this] { DownloadCoreUpdateInternal(); }); }
void AppController::InstallCoreUpdate() { Post([this] { InstallCoreUpdateInternal(); }); }
void AppController::CheckGeoUpdate(bool manual) { Post([this, manual] { CheckGeoUpdateInternal(manual); }); }
void AppController::CheckAppUpdate(bool manual) { Post([this, manual] { CheckAppUpdateInternal(manual); }); }
void AppController::DownloadAppUpdate() { Post([this] { DownloadAppUpdateInternal(); }); }
void AppController::InstallAppUpdate() { Post([this] { InstallAppUpdateInternal(); }); }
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
  // GeoIP 数据（MetaCubeX/meta-rules-dat）：本地文件大小与最新 release 资产大小比对判断是否有更新
  const std::wstring dir = data_dir_;
  FetchReleaseAsync(L"MetaCubeX/meta-rules-dat",
                    [this, manual, dir](const ReleaseInfo& ri, bool ok, const std::wstring& err) {
    GeoReleaseInfo info;
    std::wstring serr;
    if (ok) ok = SelectGeoRelease(ri, &info, &serr);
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
    bool notify = false;
    {
      std::lock_guard<std::mutex> lk(mu_);
      if (!ok) {
        if (manual) {
          geo_update_state_ = 5;
          geo_update_msg_ = serr.empty() ? err : serr;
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
    if (notify) PushNotice(1, i18n::TF("notice.geo_update_found", { info.published }), -1, 8000);
  });
}

// 程序自身版本（GitHub Releases）：启动后台线程检查一次；有新版本时侧栏版本号上方显示徽章
void AppController::CheckAppUpdateInternal(bool manual) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (app_update_state_ == 4 || app_update_state_ == 6) return;
    app_update_state_ = 1;
    app_update_msg_.clear();
  }
  FetchReleaseAsync(L"CNKM/clash-verge-slim", [this, manual](const ReleaseInfo& ri, bool ok, const std::wstring& err) {
    AppReleaseInfo info;
    std::wstring serr;
    if (ok) ok = SelectAppRelease(ri, &info, &serr);
    std::lock_guard<std::mutex> lk(mu_);
    if (!ok) {
      app_update_state_ = manual ? 7 : 0;  // 自动检查失败静默（不显示徽章）
      app_update_msg_ = serr.empty() ? err : serr;
      return;
    }
    app_latest_version_ = info.tag;
    app_release_url_ = info.html_url;
    app_update_asset_id_ = info.asset_id;
    app_update_size_ = info.size;
    app_update_asset_name_ = info.asset_name;
    app_update_msg_.clear();
    app_update_state_ = IsNewerVersion(info.tag, kAppVersion) ? 3 : 2;
  });
}

void AppController::DownloadAppUpdateInternal() {
  long long asset_id = 0, total = 0;
  std::wstring name;
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (app_update_state_ != 3 && app_update_state_ != 7) return;
    if (app_update_asset_id_ == 0) return;
    app_update_state_ = 4;
    app_update_done_ = 0;
    app_update_msg_.clear();
    asset_id = app_update_asset_id_;
    total = app_update_size_;
    name = app_update_asset_name_;
  }
  const std::wstring dir = data_dir_ + L"\\app-update";
  const std::wstring zip = dir + L"\\" + (name.empty() ? std::wstring(L"update.zip") : name);
  std::thread([this, dir, zip, asset_id, total] {
    CreateDirectoryW(dir.c_str(), nullptr);
    DeleteFileW(zip.c_str());
    const std::wstring proxy = UpdateProxy();
    std::wstring err;
    auto prog = [this, total](long long done, long long) {
      std::lock_guard<std::mutex> lk(mu_);
      app_update_done_ = total > 0 ? std::min(done, total) : done;
    };
    bool ok = DownloadReleaseAsset(L"CNKM/clash-verge-slim", asset_id, zip, prog, &err, proxy);
    Post([this, ok, err, zip] {
      std::lock_guard<std::mutex> lk(mu_);
      if (!ok) {
        app_update_state_ = 7;
        app_update_msg_ = err;
        return;
      }
      app_update_zip_ = zip;
      app_update_state_ = 5;
      app_update_msg_.clear();
    });
  }).detach();
}

// 安装新版本：解压发布包 → 写临时 PowerShell 更新脚本（等本进程退出 → 全量覆盖程序目录 → 重新启动）→ 请求退出
void AppController::InstallAppUpdateInternal() {
  std::wstring zip, tag;
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (app_update_state_ != 5) return;
    app_update_state_ = 6;
    zip = app_update_zip_;
    tag = app_latest_version_;
  }
  const std::wstring ext = data_dir_ + L"\\app-update\\extract-" + (tag.empty() ? std::wstring(L"new") : tag);
  std::wstring err;
  if (!ExtractZipWithTar(zip, ext, &err)) {
    std::lock_guard<std::mutex> lk(mu_);
    app_update_state_ = 7;
    app_update_msg_ = err;
    return;
  }
  if (!fileExists(ext + L"\\ClashVergeSlim.exe")) {
    std::lock_guard<std::mutex> lk(mu_);
    app_update_state_ = 7;
    app_update_msg_ = i18n::T("err.app_no_exe");
    return;
  }
  // 发布包里带着新核心：服务已安装时先用一次 UAC 批准它的哈希，
  // 否则自更新重启后 TUN 会因哈希不符被服务拒绝（失败则中止更新，可重试）
  const std::wstring newCore = ext + L"\\verge-mihomo.exe";
  if (ServiceClient::QueryServiceState() >= 2 && fileExists(newCore)) {
    const std::wstring svc = exe_dir_ + L"\\verge-svc.exe";
    const ApiResult ar = fileExists(svc) ? ServiceClient::InstallCore(svc, newCore) : ApiResult::Fail("verge-svc.exe not found");
    if (!ar.ok) {
      std::lock_guard<std::mutex> lk(mu_);
      app_update_state_ = 7;
      app_update_msg_ = i18n::T("notice.svc_core_not_approved");
      return;
    }
  }
  auto psq = [](const std::wstring& in) {
    std::wstring out;
    for (wchar_t c : in) {
      if (c == L'\'') out += L"''";
      else out += c;
    }
    return out;
  };
  wchar_t tmp[MAX_PATH] = { 0 };
  GetTempPathW(MAX_PATH, tmp);
  const std::wstring script = std::wstring(tmp) + L"clash-verge-slim-update.ps1";
  // 期望版本：tag 去掉前导 v（与 exe 的 FileVersion 一致）
  std::wstring expect = tag;
  while (!expect.empty() && (expect[0] == L'v' || expect[0] == L'V')) expect.erase(0, 1);
  const std::wstring logPath = data_dir_ + L"\\logs\\app-update.log";
  std::wstring body;
  body += L"$ErrorActionPreference = 'SilentlyContinue'\r\n";
  body += L"$log = '" + psq(logPath) + L"'\r\n";
  body += L"function Log($m) { Add-Content -LiteralPath $log -Value ((Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' ' + $m) -Encoding UTF8 }\r\n";
  body += L"Log 'update script started'\r\n";
  body += L"$procId = " + std::to_wstring(GetCurrentProcessId()) + L"\r\n";
  body += L"for ($i = 0; $i -lt 240; $i++) { if (-not (Get-Process -Id $procId -ErrorAction SilentlyContinue)) { break }; Start-Sleep -Milliseconds 500 }\r\n";
  body += L"Start-Sleep -Milliseconds 700\r\n";
  body += L"$src = '" + psq(ext) + L"'\r\n";
  body += L"$dst = '" + psq(exe_dir_) + L"'\r\n";
  body += L"$exeDst = Join-Path $dst 'ClashVergeSlim.exe'\r\n";
  body += L"$bak = Join-Path $dst 'ClashVergeSlim.exe.bak'\r\n";
  body += L"$expect = '" + psq(expect) + L"'\r\n";
  body += L"function CopyRetry([string]$from, [string]$to) {\r\n";
  body += L"  for ($k = 0; $k -lt 30; $k++) {\r\n";
  body += L"    try { Copy-Item -LiteralPath $from -Destination $to -Force -ErrorAction Stop; return $true } catch { Start-Sleep -Milliseconds 300 }\r\n";
  body += L"  }\r\n";
  body += L"  return $false\r\n";
  body += L"}\r\n";
  body += L"if (Test-Path -LiteralPath $exeDst) { Copy-Item -LiteralPath $exeDst -Destination $bak -Force }\r\n";
  body += L"$script:failed = 0\r\n";
  body += L"Get-ChildItem -LiteralPath $src -Recurse -File | ForEach-Object {\r\n";
  body += L"  $rel = $_.FullName.Substring($src.Length + 1)\r\n";
  body += L"  $t = Join-Path $dst $rel\r\n";
  body += L"  $d = Split-Path -Parent $t\r\n";
  body += L"  if (-not (Test-Path -LiteralPath $d)) { New-Item -ItemType Directory -Force -Path $d | Out-Null }\r\n";
  body += L"  if (-not (CopyRetry $_.FullName $t)) { $script:failed++; Log ('copy failed: ' + $rel) }\r\n";
  body += L"}\r\n";
  body += L"$ver = ''\r\n";
  body += L"if (Test-Path -LiteralPath $exeDst) { $ver = (Get-Item -LiteralPath $exeDst).VersionInfo.FileVersion }\r\n";
  body += L"if ($failed -eq 0 -and $ver -eq $expect) {\r\n";
  body += L"  Log ('copied ok, version ' + $ver)\r\n";
  body += L"  $p = Start-Process -FilePath $exeDst -WorkingDirectory $dst -PassThru\r\n";
  body += L"  Start-Sleep -Milliseconds 2500\r\n";
  body += L"  if ($p -and -not $p.HasExited) {\r\n";
  body += L"    Log 'new version is running'\r\n";
  body += L"    Remove-Item -LiteralPath $bak -Force\r\n";
  body += L"    Remove-Item -LiteralPath $PSCommandPath -Force\r\n";
  body += L"    exit 0\r\n";
  body += L"  }\r\n";
  body += L"  Log 'new version exited early, rolling back'\r\n";
  body += L"} else {\r\n";
  body += L"  Log ('update failed (copyFailed=' + $failed + ', version=' + $ver + ', expect=' + $expect + '), rolling back')\r\n";
  body += L"}\r\n";
  body += L"if (Test-Path -LiteralPath $bak) { Copy-Item -LiteralPath $bak -Destination $exeDst -Force }\r\n";
  body += L"if (Test-Path -LiteralPath $exeDst) { Start-Process -FilePath $exeDst -WorkingDirectory $dst }\r\n";
  body += L"Log 'rolled back to previous version'\r\n";
  body += L"Remove-Item -LiteralPath $bak -Force\r\n";
  body += L"Remove-Item -LiteralPath $PSCommandPath -Force\r\n";
  {
    std::ofstream f(script.c_str(), std::ios::binary | std::ios::trunc);
    if (!f) {
      std::lock_guard<std::mutex> lk(mu_);
      app_update_state_ = 7;
      app_update_msg_ = i18n::T("err.app_script");
      return;
    }
    const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
    f.write(reinterpret_cast<const char*>(bom), 3);
    const std::string utf8 = toUtf8(body);
    f.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
  }
  std::wstring cmdline = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + script + L"\"";
  STARTUPINFOW si{ sizeof(si) };
  si.dwFlags = STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(nullptr, cmdline.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
    std::lock_guard<std::mutex> lk(mu_);
    app_update_state_ = 7;
    app_update_msg_ = i18n::T("err.app_spawn");
    return;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  {
    std::lock_guard<std::mutex> lk(mu_);
    exit_requested_ = true;  // UI 轮询到后退出；脚本等进程退出后覆盖程序目录并重启
  }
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
        fail(i18n::TF("err.download_size_mismatch", { std::wstring(j.name) }));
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
          geo_update_msg_ = i18n::T("err.geo_replace_failed");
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
      PushNotice(1, i18n::TF("notice.geo_updated", { v }), -1, 8000);
      if (was_running) {
        { std::lock_guard<std::mutex> lk(mu_); settings_.system_proxy = keep_sysproxy; }
        StartCoreInternal();
      }
    });
  }).detach();
}

}  // namespace cvs

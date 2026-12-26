// Clash Verge Slim · 内核（mihomo）更新：GitHub release 查询 / 资产下载 / 解压 / 版本比较
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace cvs {

// 通用 GitHub Release 信息（所有更新目标共用）
struct ReleaseAsset {
  std::wstring name;
  long long id = 0;
  long long size = 0;
};

struct ReleaseInfo {
  std::wstring tag;        // tag_name（如 v1.19.36 / v0.1.1）
  std::wstring html_url;   // Release 页面地址
  std::wstring published;  // published_at 前 10 位（YYYY-MM-DD）
  std::vector<ReleaseAsset> assets;
};

// 通用：GET https://api.github.com/repos/<repo>/releases/latest；proxy 非空先走代理，失败回退直连
bool FetchLatestRelease(const std::wstring& repo, ReleaseInfo* out, std::wstring* err, const std::wstring& proxy = L"");
// 资产选择：精确名 / 谓词
const ReleaseAsset* FindReleaseAsset(const ReleaseInfo& info, const std::wstring& name);
const ReleaseAsset* FindReleaseAssetIf(const ReleaseInfo& info,
                                       const std::function<bool(const std::wstring&)>& pred);
struct CoreReleaseInfo {
  std::wstring tag;         // 如 v1.19.36
  long long asset_id = 0;   // GitHub release asset id
  long long size = 0;       // 字节
  std::wstring asset_name;  // 如 mihomo-windows-amd64-v2-v1.19.36.zip
};

// GET https://api.github.com/repos/MetaCubeX/mihomo/releases/latest
// 选取 Windows amd64 v2 资产（mihomo-windows-amd64-v2-<tag>.zip）。
// proxy 形如 127.0.0.1:7897（内核运行时的混合端口）；空 = 直连。
bool FetchLatestCoreRelease(CoreReleaseInfo* out, std::wstring* err, const std::wstring& proxy = L"");

// 下载 release 资产到 dest：走 API 资产接口（Accept: application/octet-stream，跟随 302 到
// release-assets.githubusercontent.com；本机 github.com 直连不通时仍可用）。
// proxy 非空时优先走代理（内核混合端口），失败自动回退直连；大文件走 8 连接 Range 并行。
bool DownloadCoreAsset(long long asset_id, const std::wstring& dest,
                       const std::function<void(long long, long long)>& progress, std::wstring* err,
                       const std::wstring& proxy = L"");

// 通用：下载 GitHub repo 的 release 资产（repo 形如 MetaCubeX/meta-rules-dat）。
bool DownloadReleaseAsset(const std::wstring& repo, long long asset_id, const std::wstring& dest,
                          const std::function<void(long long, long long)>& progress, std::wstring* err,
                          const std::wstring& proxy = L"");

// GeoIP 数据（MetaCubeX/meta-rules-dat releases/latest）：geoip.dat / geosite.dat / geoip.metadb
struct GeoReleaseInfo {
  std::wstring published;        // 发布日期 YYYY-MM-DD（作显示版本）
  long long geoip_dat_id = 0, geoip_dat_size = 0;
  long long geosite_dat_id = 0, geosite_dat_size = 0;
  long long geoip_metadb_id = 0, geoip_metadb_size = 0;  // 落盘为 Country.mmdb
};

// GET https://api.github.com/repos/MetaCubeX/meta-rules-dat/releases/latest
bool FetchLatestGeoRelease(GeoReleaseInfo* out, std::wstring* err, const std::wstring& proxy = L"");

// 程序自身版本（GitHub Releases，仓库 CNKM/clash-verge-slim）
struct AppReleaseInfo {
  std::wstring tag;         // 如 v0.1.1
  std::wstring html_url;    // Release 页面地址
  long long asset_id = 0;   // 发布包资产 id（clash-verge-slim-v<X.Y.Z>-win64.zip）
  long long size = 0;       // 字节
  std::wstring asset_name;
};

// GET https://api.github.com/repos/CNKM/clash-verge-slim/releases/latest
bool FetchLatestAppRelease(AppReleaseInfo* out, std::wstring* err, const std::wstring& proxy = L"");

// 运行命令（隐藏窗口）并捕获 stdout/stderr；cmdline 形如 "\"C:\\path\\x.exe\" -v"。
bool RunCapture(const std::wstring& cmdline, std::wstring* out, unsigned long* exit_code);

// 用系统 tar.exe（bsdtar）解压 zip 到 dest_dir。
bool ExtractZipWithTar(const std::wstring& zip, const std::wstring& dest_dir, std::wstring* err);

// 从字符串中解析第一个 x.y.z 版本号三元组。
bool ParseVersionTriple(const std::wstring& s, int v[3]);

// candidate 是否比 current 新；current 无法解析时返回 true。
bool IsNewerVersion(const std::wstring& candidate, const std::wstring& current);

// 从通用 ReleaseInfo 选出各目标所需资产（失败时写 err）
bool SelectCoreRelease(const ReleaseInfo& info, CoreReleaseInfo* out, std::wstring* err);
bool SelectGeoRelease(const ReleaseInfo& info, GeoReleaseInfo* out, std::wstring* err);
bool SelectAppRelease(const ReleaseInfo& info, AppReleaseInfo* out, std::wstring* err);

}  // namespace cvs

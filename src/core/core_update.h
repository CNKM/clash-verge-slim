// Clash Verge Native · 内核（mihomo）更新：GitHub release 查询 / 资产下载 / 解压 / 版本比较
#pragma once
#include <functional>
#include <string>

namespace cvn {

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

// 运行命令（隐藏窗口）并捕获 stdout/stderr；cmdline 形如 "\"C:\\path\\x.exe\" -v"。
bool RunCapture(const std::wstring& cmdline, std::wstring* out, unsigned long* exit_code);

// 用系统 tar.exe（bsdtar）解压 zip 到 dest_dir。
bool ExtractZipWithTar(const std::wstring& zip, const std::wstring& dest_dir, std::wstring* err);

// 从字符串中解析第一个 x.y.z 版本号三元组。
bool ParseVersionTriple(const std::wstring& s, int v[3]);

// candidate 是否比 current 新；current 无法解析时返回 true。
bool IsNewerVersion(const std::wstring& candidate, const std::wstring& current);

}  // namespace cvn

// Clash Verge Slim · 内核（mihomo）更新实现
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/core_update.h"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/i18n.h"
#include "third_party/nlohmann/json.hpp"

namespace cvs {
namespace {

std::string W2U8(const std::wstring& s) {
  if (s.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
  return out;
}

std::wstring U82W(const std::string& s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
  return out;
}

std::wstring WinErr(DWORD err) {
  wchar_t* buf = nullptr;
  const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                 nullptr, err, 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
  std::wstring msg;
  if (n && buf) {
    msg.assign(buf, n);
    while (!msg.empty() && (msg.back() == L'\r' || msg.back() == L'\n' || msg.back() == L' ')) msg.pop_back();
  }
  if (buf) LocalFree(buf);
  if (msg.empty()) msg = L"error " + std::to_wstring(err);
  return msg + L"（" + std::to_wstring(err) + L"）";
}

struct Handles {
  HINTERNET sess = nullptr, conn = nullptr, req = nullptr;
  ~Handles() {
    if (req) WinHttpCloseHandle(req);
    if (conn) WinHttpCloseHandle(conn);
    if (sess) WinHttpCloseHandle(sess);
  }
};

// 通过本地内核混合端口代理（如 127.0.0.1:7897）发请求；proxy 为空 = 直连
void ApplyProxy(HINTERNET sess, const std::wstring& proxy) {
  if (proxy.empty() || !sess) return;
  WINHTTP_PROXY_INFO pi{};
  pi.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
  pi.lpszProxy = const_cast<LPWSTR>(proxy.c_str());
  pi.lpszProxyBypass = nullptr;
  WinHttpSetOption(sess, WINHTTP_OPTION_PROXY, &pi, sizeof(pi));
}

// 发起 HTTPS GET（跟随 302 重定向）；成功时 h->req 处于可读取状态。
bool OpenGet(const std::wstring& url, const std::wstring& accept, Handles* h, long long* content_len,
             std::wstring* err, const std::wstring& proxy) {
  URL_COMPONENTS uc{ sizeof(uc) };
  wchar_t host[256] = { 0 };
  wchar_t path[2048] = { 0 };
  uc.lpszHostName = host;
  uc.dwHostNameLength = static_cast<DWORD>(_countof(host));
  uc.lpszUrlPath = path;
  uc.dwUrlPathLength = static_cast<DWORD>(_countof(path));
  if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) {
    *err = i18n::T("err.url_parse");
    return false;
  }
  h->sess = WinHttpOpen(L"ClashVergeSlim/0.1", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                        WINHTTP_NO_PROXY_BYPASS, 0);
  if (!h->sess) {
    *err = i18n::TF("err.winhttp_open_err", { WinErr(GetLastError()) });
    return false;
  }
  ApplyProxy(h->sess, proxy);
  WinHttpSetTimeouts(h->sess, 8000, 8000, 15000, 30000);
  h->conn = WinHttpConnect(h->sess, host, uc.nPort, 0);
  if (!h->conn) {
    *err = i18n::TF("err.connect", { std::wstring(host) });
    return false;
  }
  const DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
  h->req = WinHttpOpenRequest(h->conn, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
  if (!h->req) {
    *err = i18n::T("err.winhttp_open_request");
    return false;
  }
  DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
  WinHttpSetOption(h->req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
  const std::wstring hdr = L"Accept: " + accept + L"\r\n";
  WinHttpAddRequestHeaders(h->req, hdr.c_str(), static_cast<DWORD>(-1),
                           WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
  if (!WinHttpSendRequest(h->req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(h->req, nullptr)) {
    *err = i18n::TF("err.network", { WinErr(GetLastError()) });
    return false;
  }
  DWORD status = 0, sl = sizeof(status);
  WinHttpQueryHeaders(h->req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status,
                      &sl, WINHTTP_NO_HEADER_INDEX);
  if (status != 200 && status != 206) {
    *err = L"HTTP " + std::to_wstring(status);
    return false;
  }
  if (content_len) {
    *content_len = 0;
    DWORD len = 0, ll = sizeof(len);
    if (WinHttpQueryHeaders(h->req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &len, &ll, WINHTTP_NO_HEADER_INDEX)) {
      *content_len = static_cast<long long>(len);
    }
  }
  return true;
}

bool ReadAll(HINTERNET req, std::string* out, std::wstring* err) {
  out->clear();
  for (;;) {
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(req, &avail)) {
      *err = i18n::T("err.read_response");
      return false;
    }
    if (avail == 0) break;
    std::string chunk(avail, '\0');
    DWORD read = 0;
    if (!WinHttpReadData(req, chunk.data(), avail, &read)) {
      *err = i18n::T("err.read_response");
      return false;
    }
    if (read == 0) break;
    out->append(chunk.data(), read);
  }
  return true;
}

struct UrlParts {
  std::wstring host, target;
  INTERNET_PORT port = 0;
  bool https = false;
};

bool CrackUrl(const std::wstring& url, UrlParts* p) {
  URL_COMPONENTS uc{ sizeof(uc) };
  wchar_t host[256] = { 0 };
  wchar_t path[2048] = { 0 };
  wchar_t extra[2048] = { 0 };
  uc.lpszHostName = host;
  uc.dwHostNameLength = static_cast<DWORD>(_countof(host));
  uc.lpszUrlPath = path;
  uc.dwUrlPathLength = static_cast<DWORD>(_countof(path));
  uc.lpszExtraInfo = extra;
  uc.dwExtraInfoLength = static_cast<DWORD>(_countof(extra));
  if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) return false;
  p->host = host;
  p->port = uc.nPort;
  p->https = uc.nScheme == INTERNET_SCHEME_HTTPS;
  p->target = std::wstring(path) + extra;
  return true;
}

// 发起带 Range 的 GET（不跟随重定向，要求 206）
bool OpenRangeGet(const std::wstring& url, const std::wstring& range, Handles* h, std::wstring* err,
                  const std::wstring& proxy) {
  UrlParts up;
  if (!CrackUrl(url, &up)) {
    *err = i18n::T("err.url_parse");
    return false;
  }
  h->sess = WinHttpOpen(L"ClashVergeSlim/0.1", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                        WINHTTP_NO_PROXY_BYPASS, 0);
  if (!h->sess) {
    *err = i18n::TF("err.winhttp_open_err", { WinErr(GetLastError()) });
    return false;
  }
  ApplyProxy(h->sess, proxy);
  WinHttpSetTimeouts(h->sess, 8000, 8000, 15000, 30000);
  h->conn = WinHttpConnect(h->sess, up.host.c_str(), up.port, 0);
  if (!h->conn) {
    *err = i18n::TF("err.connect", { up.host });
    return false;
  }
  h->req = WinHttpOpenRequest(h->conn, L"GET", up.target.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                              up.https ? WINHTTP_FLAG_SECURE : 0);
  if (!h->req) {
    *err = i18n::T("err.winhttp_open_request");
    return false;
  }
  DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
  WinHttpSetOption(h->req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
  const std::wstring hdr = L"Range: " + range + L"\r\n";
  WinHttpAddRequestHeaders(h->req, hdr.c_str(), static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
  if (!WinHttpSendRequest(h->req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(h->req, nullptr)) {
    *err = i18n::TF("err.network", { WinErr(GetLastError()) });
    return false;
  }
  DWORD status = 0, sl = sizeof(status);
  WinHttpQueryHeaders(h->req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status,
                      &sl, WINHTTP_NO_HEADER_INDEX);
  if (status != 206) {
    *err = L"HTTP " + std::to_wstring(status);
    return false;
  }
  return true;
}

// 解析资产 API 的 302 Location（不跟随重定向）
bool ResolveAssetLocation(const std::wstring& url, std::wstring* loc, std::wstring* err, const std::wstring& proxy) {
  UrlParts up;
  if (!CrackUrl(url, &up)) {
    *err = i18n::T("err.url_parse");
    return false;
  }
  Handles h;
  h.sess = WinHttpOpen(L"ClashVergeSlim/0.1", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!h.sess) {
    *err = i18n::T("err.winhttp_open");
    return false;
  }
  ApplyProxy(h.sess, proxy);
  WinHttpSetTimeouts(h.sess, 8000, 8000, 15000, 30000);
  h.conn = WinHttpConnect(h.sess, up.host.c_str(), up.port, 0);
  if (!h.conn) {
    *err = i18n::TF("err.connect", { up.host });
    return false;
  }
  h.req = WinHttpOpenRequest(h.conn, L"GET", up.target.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                             up.https ? WINHTTP_FLAG_SECURE : 0);
  if (!h.req) {
    *err = i18n::T("err.winhttp_open_request");
    return false;
  }
  DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
  WinHttpSetOption(h.req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
  WinHttpAddRequestHeaders(h.req, L"Accept: application/octet-stream\r\n", static_cast<DWORD>(-1),
                           WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
  if (!WinHttpSendRequest(h.req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(h.req, nullptr)) {
    *err = i18n::TF("err.network", { WinErr(GetLastError()) });
    return false;
  }
  DWORD status = 0, sl = sizeof(status);
  WinHttpQueryHeaders(h.req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sl,
                      WINHTTP_NO_HEADER_INDEX);
  if (status < 300 || status >= 400) {
    *err = L"HTTP " + std::to_wstring(status);
    return false;
  }
  wchar_t lbuf[4096] = { 0 };
  DWORD ll = sizeof(lbuf);
  if (!WinHttpQueryHeaders(h.req, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, lbuf, &ll, WINHTTP_NO_HEADER_INDEX)) {
    *err = i18n::T("err.redirect_no_location");
    return false;
  }
  *loc = lbuf;
  return true;
}

bool ProbeRangeTotal(const std::wstring& url, long long* total, std::wstring* err, const std::wstring& proxy) {
  Handles h;
  if (!OpenRangeGet(url, L"bytes=0-0", &h, err, proxy)) return false;
  wchar_t cr[256] = { 0 };
  DWORD cl = sizeof(cr);
  if (!WinHttpQueryHeaders(h.req, WINHTTP_QUERY_CUSTOM, L"Content-Range", cr, &cl, WINHTTP_NO_HEADER_INDEX)) {
    *err = i18n::T("err.no_content_range");
    return false;
  }
  const wchar_t* slash = wcschr(cr, L'/');
  if (!slash) {
    *err = i18n::T("err.content_range_parse");
    return false;
  }
  *total = _wtoi64(slash + 1);
  if (*total <= 0) {
    *err = i18n::T("err.content_range_size");
    return false;
  }
  return true;
}

// 单段 Range 下载并写入文件指定偏移
bool DownloadRangeToFile(const std::wstring& url, long long start, long long end, HANDLE file,
                         std::atomic<long long>* done, long long total,
                         const std::function<void(long long, long long)>& progress, std::wstring* err,
                         const std::wstring& proxy) {
  Handles h;
  const std::wstring range = L"bytes=" + std::to_wstring(start) + L"-" + std::to_wstring(end);
  if (!OpenRangeGet(url, range, &h, err, proxy)) return false;
  long long pos = start;
  for (;;) {
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(h.req, &avail)) {
      *err = i18n::T("err.range_read");
      return false;
    }
    if (avail == 0) break;
    std::string chunk(avail, '\0');
    DWORD read = 0;
    if (!WinHttpReadData(h.req, chunk.data(), avail, &read)) {
      *err = i18n::T("err.range_read");
      return false;
    }
    if (read == 0) break;
    if (pos + static_cast<long long>(read) > end + 1) read = static_cast<DWORD>(end + 1 - pos);
    OVERLAPPED ov{};
    ov.Offset = static_cast<DWORD>(pos & 0xFFFFFFFFLL);
    ov.OffsetHigh = static_cast<DWORD>((pos >> 32) & 0xFFFFFFFFLL);
    DWORD wrote = 0;
    if (!WriteFile(file, chunk.data(), read, &wrote, &ov) || wrote != read) {
      *err = i18n::T("err.write_download");
      return false;
    }
    pos += read;
    const long long d = done->fetch_add(read) + read;
    if (progress) progress(d, total);
    if (pos > end) break;
  }
  if (pos != end + 1) {
    *err = i18n::T("err.range_incomplete");
    return false;
  }
  return true;
}

// 多连接 Range 并行下载（本机单连接 ~30KB/s，多连接可线性加速）；失败由调用方回退单连接
bool DownloadAssetParallel(const std::wstring& api_url, const std::wstring& dest,
                           const std::function<void(long long, long long)>& progress, std::wstring* err,
                           const std::wstring& proxy) {
  std::wstring final_url;
  if (!ResolveAssetLocation(api_url, &final_url, err, proxy)) return false;
  long long total = 0;
  if (!ProbeRangeTotal(final_url, &total, err, proxy)) return false;
  if (total < 4LL * 1024 * 1024) {
    *err = i18n::T("err.small_file_single");
    return false;
  }
  constexpr int kParts = 8;
  HANDLE f = CreateFileW(dest.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) {
    *err = i18n::T("err.cannot_write");
    return false;
  }
  LARGE_INTEGER sz;
  sz.QuadPart = total;
  if (!SetFilePointerEx(f, sz, nullptr, FILE_BEGIN) || !SetEndOfFile(f)) {
    CloseHandle(f);
    DeleteFileW(dest.c_str());
    *err = i18n::T("err.preallocate");
    return false;
  }
  std::atomic<long long> done{0};
  std::atomic<bool> failed{false};
  std::mutex emu;
  std::wstring first_err;
  std::vector<std::thread> ths;
  const long long per = (total + kParts - 1) / kParts;
  for (int i = 0; i < kParts; ++i) {
    const long long s = per * i;
    if (s >= total) break;
    const long long e = std::min(total - 1, s + per - 1);
    ths.emplace_back([&, s, e] {
      HANDLE hf = CreateFileW(dest.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
      if (hf == INVALID_HANDLE_VALUE) {
        failed = true;
        return;
      }
      std::wstring e2;
      if (!DownloadRangeToFile(final_url, s, e, hf, &done, total, progress, &e2, proxy)) {
        failed = true;
        std::lock_guard<std::mutex> lk(emu);
        if (first_err.empty()) first_err = e2;
      }
      CloseHandle(hf);
    });
  }
  for (auto& t : ths) t.join();
  CloseHandle(f);
  if (failed) {
    DeleteFileW(dest.c_str());
    if (err && !first_err.empty()) *err = first_err;
    return false;
  }
  if (progress) progress(total, total);
  return true;
}

}  // namespace

namespace {

bool FetchLatestReleaseOnce(const std::wstring& repo, ReleaseInfo* out, std::wstring* err,
                            const std::wstring& proxy) {
  Handles h;
  long long len = 0;
  const std::wstring url = L"https://api.github.com/repos/" + repo + L"/releases/latest";
  if (!OpenGet(url, L"application/vnd.github+json", &h, &len, err, proxy)) return false;
  std::string body;
  if (!ReadAll(h.req, &body, err)) return false;
  try {
    const auto j = nlohmann::json::parse(body);
    ReleaseInfo r;
    r.tag = U82W(j.value("tag_name", std::string()));
    r.html_url = U82W(j.value("html_url", std::string()));
    r.published = U82W(j.value("published_at", std::string()));
    if (r.published.size() >= 10) r.published = r.published.substr(0, 10);
    if (j.contains("assets") && j["assets"].is_array()) {
      for (const auto& a : j["assets"]) {
        ReleaseAsset ra;
        ra.name = U82W(a.value("name", std::string()));
        ra.id = a.value("id", 0LL);
        ra.size = a.value("size", 0LL);
        r.assets.push_back(ra);
      }
    }
    *out = r;
    return true;
  } catch (const std::exception& e) {
    *err = i18n::TF("err.parse_release", { U82W(e.what()) });
    return false;
  }
}

}  // namespace

// 通用 GitHub Release 查询：GET /repos/<repo>/releases/latest；proxy 非空先走代理，失败自动回退直连
bool FetchLatestRelease(const std::wstring& repo, ReleaseInfo* out, std::wstring* err, const std::wstring& proxy) {
  std::wstring e1;
  if (FetchLatestReleaseOnce(repo, out, &e1, proxy)) return true;
  if (!proxy.empty()) {
    std::wstring e2;
    if (FetchLatestReleaseOnce(repo, out, &e2, L"")) return true;
    *err = e2;
    return false;
  }
  *err = e1;
  return false;
}

const ReleaseAsset* FindReleaseAsset(const ReleaseInfo& info, const std::wstring& name) {
  for (const auto& a : info.assets) {
    if (a.name == name) return &a;
  }
  return nullptr;
}

const ReleaseAsset* FindReleaseAssetIf(const ReleaseInfo& info,
                                       const std::function<bool(const std::wstring&)>& pred) {
  for (const auto& a : info.assets) {
    if (pred(a.name)) return &a;
  }
  return nullptr;
}

// 内核（MetaCubeX/mihomo）：Windows amd64 v2 资产 mihomo-windows-amd64-v2-<tag>.zip
bool SelectCoreRelease(const ReleaseInfo& info, CoreReleaseInfo* out, std::wstring* err) {
  if (info.tag.empty()) {
    *err = i18n::T("err.no_tag_name");
    return false;
  }
  const std::wstring want = L"mihomo-windows-amd64-v2-" + info.tag + L".zip";
  const ReleaseAsset* a = FindReleaseAsset(info, want);
  if (!a) {
    a = FindReleaseAssetIf(info, [](const std::wstring& n) {
      return n.rfind(L"mihomo-windows-amd64-v2-", 0) == 0 && n.size() > 4 &&
             n.compare(n.size() - 4, 4, L".zip") == 0 && n.find(L"-go") == std::wstring::npos;
    });
  }
  if (!a) {
    *err = i18n::T("err.no_windows_asset");
    return false;
  }
  out->tag = info.tag;
  out->asset_id = a->id;
  out->size = a->size;
  out->asset_name = a->name;
  return true;
}

// GeoIP 数据（MetaCubeX/meta-rules-dat）：geoip.dat / geosite.dat / geoip.metadb
bool SelectGeoRelease(const ReleaseInfo& info, GeoReleaseInfo* out, std::wstring* err) {
  if (info.published.empty()) {
    *err = i18n::T("err.no_published_at");
    return false;
  }
  GeoReleaseInfo r;
  r.published = info.published;
  const ReleaseAsset* a = FindReleaseAsset(info, L"geoip.dat");
  const ReleaseAsset* b = FindReleaseAsset(info, L"geosite.dat");
  const ReleaseAsset* c = FindReleaseAsset(info, L"geoip.metadb");
  if (a) { r.geoip_dat_id = a->id; r.geoip_dat_size = a->size; }
  if (b) { r.geosite_dat_id = b->id; r.geosite_dat_size = b->size; }
  if (c) { r.geoip_metadb_id = c->id; r.geoip_metadb_size = c->size; }
  if (r.geoip_dat_id == 0 || r.geosite_dat_id == 0 || r.geoip_metadb_id == 0) {
    *err = i18n::T("err.no_geo_assets");
    return false;
  }
  *out = r;
  return true;
}

// 程序自身（CNKM/clash-verge-slim）：发布包 clash-verge-slim-v<X.Y.Z>-win64.zip
bool SelectAppRelease(const ReleaseInfo& info, AppReleaseInfo* out, std::wstring* err) {
  if (info.tag.empty()) {
    *err = i18n::T("err.no_tag_name");
    return false;
  }
  std::wstring ver = info.tag;
  if (!ver.empty() && (ver[0] == L'v' || ver[0] == L'V')) ver.erase(0, 1);
  const ReleaseAsset* a = FindReleaseAsset(info, L"clash-verge-slim-v" + ver + L"-win64.zip");
  if (!a) {
    a = FindReleaseAssetIf(info, [](const std::wstring& n) {
      return n.size() > 4 && n.compare(n.size() - 4, 4, L".zip") == 0;
    });
  }
  if (!a) {
    *err = i18n::T("err.no_app_asset");
    return false;
  }
  out->tag = info.tag;
  out->html_url = info.html_url.empty() ? L"https://github.com/CNKM/clash-verge-slim/releases" : info.html_url;
  out->asset_id = a->id;
  out->size = a->size;
  out->asset_name = a->name;
  return true;
}

bool FetchLatestCoreRelease(CoreReleaseInfo* out, std::wstring* err, const std::wstring& proxy) {
  ReleaseInfo ri;
  if (!FetchLatestRelease(L"MetaCubeX/mihomo", &ri, err, proxy)) return false;
  return SelectCoreRelease(ri, out, err);
}

bool FetchLatestAppRelease(AppReleaseInfo* out, std::wstring* err, const std::wstring& proxy) {
  ReleaseInfo ri;
  if (!FetchLatestRelease(L"CNKM/clash-verge-slim", &ri, err, proxy)) return false;
  return SelectAppRelease(ri, out, err);
}

bool DownloadCoreAsset(long long asset_id, const std::wstring& dest,
                       const std::function<void(long long, long long)>& progress, std::wstring* err,
                       const std::wstring& proxy) {
  return DownloadReleaseAsset(L"MetaCubeX/mihomo", asset_id, dest, progress, err, proxy);
}

bool FetchLatestGeoRelease(GeoReleaseInfo* out, std::wstring* err, const std::wstring& proxy) {
  ReleaseInfo ri;
  if (!FetchLatestRelease(L"MetaCubeX/meta-rules-dat", &ri, err, proxy)) return false;
  return SelectGeoRelease(ri, out, err);
}

namespace {
bool DownloadOnce(const std::wstring& url, const std::wstring& dest,
                  const std::function<void(long long, long long)>& progress, const std::wstring& proxy,
                  std::wstring* err) {
  // 优先多连接 Range 并行下载（失败自动回退单连接流式）
  if (DownloadAssetParallel(url, dest, progress, err, proxy)) return true;
  Handles h;
  long long total = 0;
  if (!OpenGet(url, L"application/octet-stream", &h, &total, err, proxy)) return false;
  HANDLE f = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) {
    *err = i18n::T("err.cannot_write");
    return false;
  }
  long long done = 0;
  bool ok = true;
  for (;;) {
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(h.req, &avail)) {
      *err = i18n::T("err.download_interrupted");
      ok = false;
      break;
    }
    if (avail == 0) break;
    std::string chunk(avail, '\0');
    DWORD read = 0;
    if (!WinHttpReadData(h.req, chunk.data(), avail, &read)) {
      *err = i18n::T("err.download_interrupted");
      ok = false;
      break;
    }
    if (read == 0) break;
    DWORD wrote = 0;
    if (!WriteFile(f, chunk.data(), read, &wrote, nullptr) || wrote != read) {
      *err = i18n::T("err.write_download");
      ok = false;
      break;
    }
    done += static_cast<long long>(read);
    if (progress) progress(done, total);
  }
  CloseHandle(f);
  if (ok && done == 0) {
    *err = i18n::T("err.empty_download");
    ok = false;
  }
  if (!ok) DeleteFileW(dest.c_str());
  return ok;
}
}  // namespace

bool DownloadReleaseAsset(const std::wstring& repo, long long asset_id, const std::wstring& dest,
                          const std::function<void(long long, long long)>& progress, std::wstring* err,
                          const std::wstring& proxy) {
  const std::wstring url = L"https://api.github.com/repos/" + repo + L"/releases/assets/" + std::to_wstring(asset_id);
  if (DownloadOnce(url, dest, progress, proxy, err)) return true;
  if (proxy.empty()) return false;
  // 代理不通时回退直连
  std::wstring e2;
  if (DownloadOnce(url, dest, progress, L"", &e2)) return true;
  *err = e2;
  return false;
}

bool RunCapture(const std::wstring& cmdline, std::wstring* out, unsigned long* exit_code) {
  SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
  HANDLE rd = nullptr, wr = nullptr;
  if (!CreatePipe(&rd, &wr, &sa, 0)) return false;
  SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdOutput = wr;
  si.hStdError = wr;
  si.hStdInput = nullptr;
  PROCESS_INFORMATION pi{};
  std::wstring cmd = cmdline;
  const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  CloseHandle(wr);
  if (!ok) {
    CloseHandle(rd);
    return false;
  }
  std::string data;
  char buf[4096];
  DWORD n = 0;
  while (ReadFile(rd, buf, sizeof(buf), &n, nullptr) && n > 0) data.append(buf, n);
  CloseHandle(rd);
  WaitForSingleObject(pi.hProcess, 15000);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  if (exit_code) *exit_code = static_cast<unsigned long>(code);
  if (out) *out = U82W(data);
  return true;
}

bool ExtractZipWithTar(const std::wstring& zip, const std::wstring& dest_dir, std::wstring* err) {
  wchar_t sys[MAX_PATH] = { 0 };
  if (GetSystemDirectoryW(sys, MAX_PATH) == 0) {
    *err = i18n::T("err.no_system_dir");
    return false;
  }
  const std::wstring tar = std::wstring(sys) + L"\\tar.exe";
  if (GetFileAttributesW(tar.c_str()) == INVALID_FILE_ATTRIBUTES) {
    *err = i18n::T("err.no_tar");
    return false;
  }
  CreateDirectoryW(dest_dir.c_str(), nullptr);
  std::wstring out;
  unsigned long code = 1;
  if (!RunCapture(L"\"" + tar + L"\" -xf \"" + zip + L"\" -C \"" + dest_dir + L"\"", &out, &code)) {
    *err = i18n::T("err.tar_spawn");
    return false;
  }
  if (code != 0) {
    *err = i18n::TF("err.tar_exit", { std::to_wstring(code) });
    return false;
  }
  return true;
}

bool ParseVersionTriple(const std::wstring& s, int v[3]) {
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] < L'0' || s[i] > L'9') continue;
    int a = 0, b = 0, c = 0;
    if (swscanf_s(s.c_str() + i, L"%d.%d.%d", &a, &b, &c) == 3) {
      v[0] = a;
      v[1] = b;
      v[2] = c;
      return true;
    }
  }
  return false;
}

bool IsNewerVersion(const std::wstring& candidate, const std::wstring& current) {
  int a[3]{}, b[3]{};
  if (!ParseVersionTriple(candidate, a)) return false;
  if (!ParseVersionTriple(current, b)) return true;
  if (a[0] != b[0]) return a[0] > b[0];
  if (a[1] != b[1]) return a[1] > b[1];
  return a[2] > b[2];
}

}  // namespace cvs

// Clash Verge Slim — 订阅配置存储与订阅拉取
#include "core/profiles.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <map>
#include <random>

#include "core/yaml_util.h"

namespace cvs {

namespace {

long long nowUnix() { return static_cast<long long>(std::time(nullptr)); }

std::wstring toLowerAsciiStr(const std::string& s) {
    std::string r = s;
    for (auto& c : r) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return toWide(r);
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::string percentDecode(const std::string& s) {
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
            out.push_back(static_cast<char>((hex(s[i + 1]) << 4) | hex(s[i + 2])));
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

bool parseU64(const std::string& s, uint64_t& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    errno = 0;
    unsigned long long v = std::strtoull(s.c_str(), &end, 10);
    if (errno != 0 || end == s.c_str() || *end != '\0') return false;
    out = static_cast<uint64_t>(v);
    return true;
}

bool parseUsageNumber(const std::string& s, uint64_t& out) {
    if (parseU64(s, out)) return true;
    char* end = nullptr;
    errno = 0;
    double d = std::strtod(s.c_str(), &end);
    if (errno != 0 || end == s.c_str() || *end != '\0') return false;
    if (!std::isfinite(d) || d < 0.0 || d >= static_cast<double>(UINT64_MAX)) return false;
    out = static_cast<uint64_t>(d);
    return true;
}

std::wstring profileFileName(const Profile& p) {
    if (!p.file.empty()) return p.file;
    return p.uid + L".yaml";
}

}  // namespace

std::wstring profilesPath(const std::wstring& dataDir) { return joinPath(dataDir, L"profiles.yaml"); }

std::wstring profileFilePath(const std::wstring& dataDir, const Profile& p) {
    return joinPath(joinPath(dataDir, L"profiles"), profileFileName(p));
}

std::wstring generateUid() {
    static const wchar_t* kAlphabet = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    std::random_device rd;
    std::mt19937_64 gen((static_cast<uint64_t>(rd()) << 32) ^ rd() ^ static_cast<uint64_t>(nowUnix()));
    std::uniform_int_distribution<int> dist(0, 61);
    std::wstring uid;
    uid.reserve(11);
    for (int i = 0; i < 11; ++i) uid.push_back(kAlphabet[dist(gen)]);
    return uid;
}

Profiles loadProfiles(const std::wstring& dataDir, std::wstring* err) {
    Profiles out;
    YAML::Node root;
    if (!loadYamlFile(profilesPath(dataDir), root, nullptr)) return out;
    if (!root || root.IsNull()) return out;
    if (!root.IsMap()) {
        if (err) *err = L"profiles.yaml root is not a mapping";
        return out;
    }
    try {
        if (root["current"] && root["current"].IsScalar()) out.current = toWide(root["current"].as<std::string>());
    } catch (...) {}
    YAML::Node items = root["items"];
    if (!items || !items.IsSequence()) return out;
    for (auto it : items) {
        if (!it.IsMap()) continue;
        Profile p;
        try {
            auto getStr = [&](const char* key, std::wstring& dst) {
                YAML::Node n = it[key];
                if (n && n.IsScalar() && !n.IsNull()) dst = toWide(n.as<std::string>());
            };
            getStr("uid", p.uid);
            getStr("type", p.type);
            getStr("name", p.name);
            getStr("file", p.file);
            getStr("url", p.url);
            if (p.type != L"remote" && p.type != L"local") continue;  // 忽略 merge/script/rules/proxies/groups
            if (p.uid.empty()) continue;
            if (it["updated"] && it["updated"].IsScalar()) {
                try { p.updated = it["updated"].as<long long>(); } catch (...) {}
            }
            YAML::Node extra = it["extra"];
            if (extra && extra.IsMap()) {
                ProfileExtra e;
                try { if (extra["upload"] && extra["upload"].IsScalar()) e.upload = extra["upload"].as<uint64_t>(); } catch (...) {}
                try { if (extra["download"] && extra["download"].IsScalar()) e.download = extra["download"].as<uint64_t>(); } catch (...) {}
                try { if (extra["total"] && extra["total"].IsScalar()) e.total = extra["total"].as<uint64_t>(); } catch (...) {}
                try { if (extra["expire"] && extra["expire"].IsScalar()) e.expire = extra["expire"].as<uint64_t>(); } catch (...) {}
                p.extra = e;
                p.has_extra = true;
            }
            YAML::Node option = it["option"];
            if (option && option.IsMap()) {
                try {
                    if (option["update_interval"] && option["update_interval"].IsScalar()) {
                        int v = option["update_interval"].as<int>();
                        if (v > 0) p.update_interval_minutes = v;
                    }
                } catch (...) {}
                try {
                    if (option["allow_auto_update"] && option["allow_auto_update"].IsScalar()) {
                        p.allow_auto_update = option["allow_auto_update"].as<bool>();
                    }
                } catch (...) {}
            }
        } catch (...) {
            continue;
        }
        out.items.push_back(std::move(p));
    }
    if (!out.current.empty() && !findProfile(out, out.current)) out.current.clear();
    return out;
}

bool saveProfiles(const std::wstring& dataDir, const Profiles& p, std::wstring* err) {
    YAML::Node root(YAML::NodeType::Map);
    root["current"] = toUtf8(p.current);
    YAML::Node items(YAML::NodeType::Sequence);
    for (const auto& it : p.items) {
        YAML::Node n(YAML::NodeType::Map);
        n["uid"] = toUtf8(it.uid);
        n["type"] = toUtf8(it.type);
        n["name"] = toUtf8(it.name);
        n["file"] = toUtf8(profileFileName(it));
        if (!it.url.empty()) n["url"] = toUtf8(it.url);
        n["updated"] = it.updated;
        if (it.has_extra) {
            YAML::Node e(YAML::NodeType::Map);
            e["upload"] = it.extra.upload;
            e["download"] = it.extra.download;
            e["total"] = it.extra.total;
            e["expire"] = it.extra.expire;
            n["extra"] = e;
        }
        YAML::Node opt(YAML::NodeType::Map);
        opt["update_interval"] = it.update_interval_minutes;
        opt["allow_auto_update"] = it.allow_auto_update;
        n["option"] = opt;
        items.push_back(n);
    }
    root["items"] = items;
    return saveYamlFile(profilesPath(dataDir), root, err);
}

const Profile* findProfile(const Profiles& p, const std::wstring& uid) {
    for (const auto& it : p.items) {
        if (it.uid == uid) return &it;
    }
    return nullptr;
}

const Profile* currentProfile(const Profiles& p) {
    if (p.current.empty()) return nullptr;
    return findProfile(p, p.current);
}

// ---------------- header / meta parsing ----------------

std::string headerValueFromRaw(const std::string& rawHeaders, const std::string& name) {
    std::string want = name;
    for (auto& c : want) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    size_t pos = 0;
    while (pos < rawHeaders.size()) {
        size_t eol = rawHeaders.find("\r\n", pos);
        std::string line = rawHeaders.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
        pos = (eol == std::string::npos) ? rawHeaders.size() : eol + 2;
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = line.substr(0, colon);
        for (auto& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (key == want) return trim(line.substr(colon + 1));
    }
    return {};
}

bool parseSubscriptionUserInfo(const std::string& value, ProfileExtra& out) {
    bool any = false;
    size_t pos = 0;
    while (pos <= value.size()) {
        size_t semi = value.find(';', pos);
        std::string part = trim(value.substr(pos, semi == std::string::npos ? std::string::npos : semi - pos));
        pos = (semi == std::string::npos) ? value.size() + 1 : semi + 1;
        size_t eq = part.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(part.substr(0, eq));
        std::string v = trim(part.substr(eq + 1));
        uint64_t num = 0;
        if (k == "upload") {
            if (parseUsageNumber(v, num)) { out.upload = num; any = true; }
        } else if (k == "download") {
            if (parseUsageNumber(v, num)) { out.download = num; any = true; }
        } else if (k == "total") {
            if (parseU64(v, num)) { out.total = num; any = true; }
        } else if (k == "expire") {
            if (parseU64(v, num)) { out.expire = num; any = true; }
        }
    }
    return any;
}

int parseUpdateIntervalMinutes(const std::string& headerValue) {
    std::string v = trim(headerValue);
    uint64_t hours = 0;
    if (!parseU64(v, hours)) return 0;
    if (hours > static_cast<uint64_t>(INT_MAX) / 60) return 0;
    return static_cast<int>(hours * 60);
}

std::wstring parseContentDispositionFilename(const std::string& header) {
    std::vector<std::string> fields;
    std::string cur;
    bool quoted = false, escaped = false;
    for (char c : header) {
        if (escaped) {
            escaped = false;
            cur.push_back(c);
        } else if (quoted && c == '\\') {
            escaped = true;
            cur.push_back(c);
        } else if (c == '"') {
            quoted = !quoted;
            cur.push_back(c);
        } else if (!quoted && c == ';') {
            fields.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    fields.push_back(cur);

    std::wstring plain;
    for (const auto& f : fields) {
        size_t eq = f.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(f.substr(0, eq));
        std::string val = trim(f.substr(eq + 1));
        std::string lkey = key;
        for (auto& c : lkey) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (lkey == "filename*") {
            // RFC 5987: charset'lang'value
            size_t q1 = val.find('\'');
            size_t q2 = (q1 == std::string::npos) ? std::string::npos : val.find('\'', q1 + 1);
            std::string enc = (q2 == std::string::npos) ? val : val.substr(q2 + 1);
            std::wstring name = toWide(percentDecode(enc));
            if (!trim(toUtf8(name)).empty()) return name;
        } else if (lkey == "filename" && plain.empty()) {
            std::string v = val;
            if (v.size() >= 2 && v.front() == '"' && v.back() == '"') {
                std::string inner = v.substr(1, v.size() - 2);
                std::string un;
                for (size_t i = 0; i < inner.size(); ++i) {
                    if (inner[i] == '\\' && i + 1 < inner.size()) {
                        un.push_back(inner[++i]);
                    } else {
                        un.push_back(inner[i]);
                    }
                }
                v = un;
            }
            if (!trim(v).empty()) plain = toWide(v);
        }
    }
    return plain;
}

std::wstring filenameFromUrl(const std::wstring& url) {
    std::wstring u = url;
    size_t frag = u.find_first_of(L"#?");
    if (frag != std::wstring::npos) u = u.substr(0, frag);
    size_t slash = u.find_last_of(L'/');
    std::wstring seg = (slash == std::wstring::npos) ? u : u.substr(slash + 1);
    std::string dec = percentDecode(toUtf8(seg));
    std::wstring name = toWide(dec);
    if (name.find(L' ') != std::wstring::npos && trim(toUtf8(name)).empty()) return {};
    return name;
}

bool parseSubscriptionMeta(const std::string& rawHeaders, const std::wstring& url, SubscriptionMeta& out) {
    out = SubscriptionMeta{};
    // 逐行扫，接受 subscription-userinfo 及 *-subscription-userinfo（如 x-amz-meta-subscription-userinfo）
    size_t pos = 0;
    std::string userinfo, interval, disposition;
    while (pos < rawHeaders.size()) {
        size_t eol = rawHeaders.find("\r\n", pos);
        std::string line = rawHeaders.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
        pos = (eol == std::string::npos) ? rawHeaders.size() : eol + 2;
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = line.substr(0, colon);
        for (auto& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        std::string val = trim(line.substr(colon + 1));
        const std::string suffix = "subscription-userinfo";
        if (key.size() >= suffix.size() && key.compare(key.size() - suffix.size(), suffix.size(), suffix) == 0) {
            std::string prefix = key.substr(0, key.size() - suffix.size());
            if (prefix.empty() || prefix.back() == '-') {
                if (userinfo.empty()) userinfo = val;
            }
        } else if (key == "profile-update-interval") {
            if (interval.empty()) interval = val;
        } else if (key == "content-disposition") {
            if (disposition.empty()) disposition = val;
        }
    }
    if (!userinfo.empty()) {
        ProfileExtra e;
        if (parseSubscriptionUserInfo(userinfo, e)) {
            out.has_usage = true;
            out.usage = e;
        }
    }
    out.update_interval_minutes = parseUpdateIntervalMinutes(interval);
    std::wstring fn = parseContentDispositionFilename(disposition);
    if (fn.empty()) fn = filenameFromUrl(url);
    out.filename = fn;
    return out.has_usage || out.update_interval_minutes > 0 || !out.filename.empty();
}

bool validateSubscriptionYaml(const std::string& body, std::wstring* err) {
    try {
        YAML::Node root = YAML::Load(trimBom(body));
        if (!root || !root.IsMap()) {
            if (err) *err = L"subscription is not a YAML mapping";
            return false;
        }
        if (!root["proxies"] && !root["proxy-providers"]) {
            if (err) *err = L"subscription missing proxies / proxy-providers";
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        if (err) *err = L"subscription YAML parse error: " + toWide(e.what());
        return false;
    }
}

// ---------------- WinHTTP ----------------

HttpResult httpGet(const std::wstring& url, int timeout_ms) {
    HttpResult res;
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[8192]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 8192;
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) {
        res.error = L"invalid subscription URL";
        return res;
    }
    HINTERNET ses = WinHttpOpen(L"clash-verge/v2.6.1", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                                WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) {
        res.error = L"WinHttpOpen failed";
        return res;
    }
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(ses, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
    DWORD decomp = WINHTTP_DECOMPRESSION_FLAG_GZIP | WINHTTP_DECOMPRESSION_FLAG_DEFLATE;
    WinHttpSetOption(ses, WINHTTP_OPTION_DECOMPRESSION, &decomp, sizeof(decomp));
    WinHttpSetTimeouts(ses, 15000, 15000, 15000, timeout_ms);

    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (!con) {
        res.error = L"WinHttpConnect failed";
        WinHttpCloseHandle(ses);
        return res;
    }
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    bool ok = req && WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
              WinHttpReceiveResponse(req, nullptr);
    if (!ok) {
        res.error = L"HTTP request failed (" + std::to_wstring(GetLastError()) + L")";
    } else {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status,
                            &sz, WINHTTP_NO_HEADER_INDEX);
        res.status = static_cast<int>(status);

        DWORD hsz = 0;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &hsz,
                            WINHTTP_NO_HEADER_INDEX);
        if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && hsz > 0) {
            std::wstring wh(hsz / sizeof(wchar_t) + 2, L'\0');
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, wh.data(), &hsz,
                                    WINHTTP_NO_HEADER_INDEX)) {
                res.rawHeaders = toUtf8(wh.c_str());
            }
        }
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) {
                // 读取中途出错：不能把截断内容当成功
                res.error = L"HTTP read failed (" + std::to_wstring(GetLastError()) + L")";
                ok = false;
                break;
            }
            if (avail == 0) break;
            std::string chunk(avail, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(req, chunk.data(), avail, &read)) {
                res.error = L"HTTP read failed (" + std::to_wstring(GetLastError()) + L")";
                ok = false;
                break;
            }
            if (read == 0) break;
            chunk.resize(read);
            res.body += chunk;
            if (res.body.size() > (64u << 20)) {
                res.error = L"subscription body too large";
                ok = false;
                break;
            }
        }
        if (ok) res.ok = true;
    }
    if (req) WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return res;
}

// ---------------- profile operations ----------------

static bool fail(std::wstring* err, const std::wstring& msg) {
    if (err) *err = msg;
    return false;
}

bool importFromUrl(const std::wstring& dataDir, Profiles& p, const std::wstring& url, const std::wstring& name,
                   std::wstring* newUid, std::wstring* err) {
    if (url.empty()) return fail(err, L"empty URL");
    HttpResult r = httpGet(url);
    return importFromUrlBody(dataDir, p, url, name, r, newUid, err);
}

bool importFromUrlBody(const std::wstring& dataDir, Profiles& p, const std::wstring& url, const std::wstring& name,
                       const HttpResult& r, std::wstring* newUid, std::wstring* err) {
    if (!r.ok) return fail(err, r.error.empty() ? L"HTTP failed" : r.error);
    if (r.status < 200 || r.status >= 300) return fail(err, L"HTTP status " + std::to_wstring(r.status));
    std::wstring verr;
    if (!validateSubscriptionYaml(r.body, &verr)) return fail(err, verr);

    SubscriptionMeta meta;
    parseSubscriptionMeta(r.rawHeaders, url, meta);

    std::wstring uid = generateUid();
    while (findProfile(p, uid)) uid = generateUid();
    Profile prof;
    prof.uid = uid;
    prof.type = L"remote";
    prof.name = !name.empty() ? name : (!meta.filename.empty() ? meta.filename : L"remote");
    prof.file = uid + L".yaml";
    prof.url = url;
    prof.updated = nowUnix();
    prof.has_extra = meta.has_usage;
    prof.extra = meta.usage;
    if (meta.update_interval_minutes > 0) prof.update_interval_minutes = meta.update_interval_minutes;

    std::string body = trimBom(r.body);
    std::wstring werr;
    if (!writeFileAtomic(profileFilePath(dataDir, prof), body, &werr)) return fail(err, werr);
    p.items.push_back(prof);
    if (p.current.empty()) p.current = uid;
    if (!saveProfiles(dataDir, p, &werr)) return fail(err, werr);
    if (newUid) *newUid = uid;
    return true;
}

bool importFromFile(const std::wstring& dataDir, Profiles& p, const std::wstring& srcPath, const std::wstring& name,
                    std::wstring* newUid, std::wstring* err) {
    std::string body;
    std::wstring rerr;
    if (!readFileUtf8(srcPath, body, &rerr)) return fail(err, rerr);
    std::wstring verr;
    if (!validateSubscriptionYaml(body, &verr)) return fail(err, verr);

    std::wstring uid = generateUid();
    while (findProfile(p, uid)) uid = generateUid();
    Profile prof;
    prof.uid = uid;
    prof.type = L"local";
    prof.name = name;
    if (prof.name.empty()) {
        size_t slash = srcPath.find_last_of(L"\\/");
        prof.name = (slash == std::wstring::npos) ? srcPath : srcPath.substr(slash + 1);
    }
    prof.file = uid + L".yaml";
    prof.updated = nowUnix();
    std::wstring werr;
    if (!writeFileAtomic(profileFilePath(dataDir, prof), trimBom(body), &werr)) return fail(err, werr);
    p.items.push_back(prof);
    if (p.current.empty()) p.current = uid;
    if (!saveProfiles(dataDir, p, &werr)) return fail(err, werr);
    if (newUid) *newUid = uid;
    return true;
}

bool updateProfile(const std::wstring& dataDir, Profiles& p, const std::wstring& uid, std::wstring* err) {
    Profile* prof = nullptr;
    for (auto& it : p.items) {
        if (it.uid == uid) {
            prof = &it;
            break;
        }
    }
    if (!prof) return fail(err, L"profile not found");
    if (prof->type != L"remote" || prof->url.empty()) return fail(err, L"not a remote profile");
    HttpResult r = httpGet(prof->url);
    return updateProfileBody(dataDir, p, uid, r, err);
}

bool updateProfileBody(const std::wstring& dataDir, Profiles& p, const std::wstring& uid, const HttpResult& r,
                       std::wstring* err) {
    Profile* prof = nullptr;
    for (auto& it : p.items) {
        if (it.uid == uid) {
            prof = &it;
            break;
        }
    }
    if (!prof) return fail(err, L"profile not found");
    if (prof->type != L"remote" || prof->url.empty()) return fail(err, L"not a remote profile");
    if (!r.ok) return fail(err, r.error.empty() ? L"HTTP failed" : r.error);
    if (r.status < 200 || r.status >= 300) return fail(err, L"HTTP status " + std::to_wstring(r.status));
    std::wstring verr;
    if (!validateSubscriptionYaml(r.body, &verr)) return fail(err, verr);  // 失败保留旧文件

    SubscriptionMeta meta;
    parseSubscriptionMeta(r.rawHeaders, prof->url, meta);
    std::wstring werr;
    if (!writeFileAtomic(profileFilePath(dataDir, *prof), trimBom(r.body), &werr)) return fail(err, werr);
    prof->updated = nowUnix();
    if (meta.has_usage) {
      prof->has_extra = true;
      prof->extra = meta.usage;
    }
    // 不覆盖用户手动设置的自动更新间隔（响应头 profile-update-interval 只在首次导入时采用）
    if (!saveProfiles(dataDir, p, &werr)) return fail(err, werr);
    return true;
}

bool setCurrent(Profiles& p, const std::wstring& uid) {
    if (!findProfile(p, uid)) return false;
    p.current = uid;
    return true;
}

bool removeProfile(const std::wstring& dataDir, Profiles& p, const std::wstring& uid, std::wstring* err) {
    auto it = std::find_if(p.items.begin(), p.items.end(), [&](const Profile& x) { return x.uid == uid; });
    if (it == p.items.end()) return fail(err, L"profile not found");
    std::wstring path = profileFilePath(dataDir, *it);
    p.items.erase(it);
    DeleteFileW(path.c_str());
    if (p.current == uid) p.current = p.items.empty() ? L"" : p.items.front().uid;
    std::wstring werr;
    if (!saveProfiles(dataDir, p, &werr)) return fail(err, werr);
    return true;
}

int importFromClashVergeDir(const std::wstring& dataDir, Profiles& p, const std::wstring& clashVergeDir,
                            std::wstring* err) {
    YAML::Node root;
    std::wstring rerr;
    if (!loadYamlFile(joinPath(clashVergeDir, L"profiles.yaml"), root, &rerr)) {
        if (err) *err = rerr;
        return 0;
    }
    if (!root || !root.IsMap()) {
        if (err) *err = L"profiles.yaml is not a mapping";
        return 0;
    }
    std::wstring upstreamCurrent;
    try {
        if (root["current"] && root["current"].IsScalar()) upstreamCurrent = toWide(root["current"].as<std::string>());
    } catch (...) {}
    YAML::Node items = root["items"];
    if (!items || !items.IsSequence()) return 0;

    int imported = 0;
    std::wstring mappedCurrent;
    for (auto it : items) {
        if (!it.IsMap()) continue;
        std::wstring uid, type, name, file, url;
        try {
            auto getStr = [&](const char* key, std::wstring& dst) {
                YAML::Node n = it[key];
                if (n && n.IsScalar() && !n.IsNull()) dst = toWide(n.as<std::string>());
            };
            getStr("uid", uid);
            getStr("type", type);
            getStr("name", name);
            getStr("file", file);
            getStr("url", url);
        } catch (...) {
            continue;
        }
        if (type != L"remote" && type != L"local") continue;
        if (file.empty()) file = uid + L".yaml";
        if (uid.empty()) uid = generateUid();

        std::string body;
        std::wstring ferr;
        if (!readFileUtf8(joinPath(joinPath(clashVergeDir, L"profiles"), file), body, &ferr)) continue;

        std::wstring newUid = uid;
        if (findProfile(p, newUid)) {
            do {
                newUid = generateUid();
            } while (findProfile(p, newUid));
        }
        Profile prof;
        prof.uid = newUid;
        prof.type = type;
        prof.name = name;
        prof.file = newUid + L".yaml";
        prof.url = url;
        try {
            if (it["updated"] && it["updated"].IsScalar()) prof.updated = it["updated"].as<long long>();
        } catch (...) {}
        YAML::Node extra = it["extra"];
        if (extra && extra.IsMap()) {
            try {
                ProfileExtra e;
                if (extra["upload"] && extra["upload"].IsScalar()) e.upload = extra["upload"].as<uint64_t>();
                if (extra["download"] && extra["download"].IsScalar()) e.download = extra["download"].as<uint64_t>();
                if (extra["total"] && extra["total"].IsScalar()) e.total = extra["total"].as<uint64_t>();
                if (extra["expire"] && extra["expire"].IsScalar()) e.expire = extra["expire"].as<uint64_t>();
                prof.extra = e;
                prof.has_extra = true;
            } catch (...) {}
        }
        YAML::Node option = it["option"];
        if (option && option.IsMap()) {
            try {
                if (option["update_interval"] && option["update_interval"].IsScalar()) {
                    int v = option["update_interval"].as<int>();
                    if (v > 0) prof.update_interval_minutes = v;
                }
            } catch (...) {}
            try {
                if (option["allow_auto_update"] && option["allow_auto_update"].IsScalar()) {
                    prof.allow_auto_update = option["allow_auto_update"].as<bool>();
                }
            } catch (...) {}
        }
        std::wstring werr;
        if (!writeFileAtomic(profileFilePath(dataDir, prof), trimBom(body), &werr)) continue;
        p.items.push_back(prof);
        ++imported;
        if (uid == upstreamCurrent) mappedCurrent = newUid;
    }
    if (p.current.empty() && !mappedCurrent.empty()) p.current = mappedCurrent;
    if (imported > 0) {
        std::wstring werr;
        if (!saveProfiles(dataDir, p, &werr) && err) *err = werr;
    }
    return imported;
}

}  // namespace cvs

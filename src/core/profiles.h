#pragma once
// Clash Verge Slim — 订阅配置存储与订阅拉取（profiles.yaml 兼容子集）
#include <cstdint>
#include <string>
#include <vector>

namespace cvs {

struct ProfileExtra {
    uint64_t upload = 0;
    uint64_t download = 0;
    uint64_t total = 0;
    uint64_t expire = 0;
};

struct Profile {
    std::wstring uid;
    std::wstring type;  // "remote" | "local"
    std::wstring name;
    std::wstring file;  // 相对 dataDir\profiles 的文件名，如 <uid>.yaml
    std::wstring url;   // remote only（敏感：勿写入日志/文档）
    long long updated = 0;
    bool has_extra = false;
    ProfileExtra extra;
    int update_interval_minutes = 1440;
    bool allow_auto_update = true;
};

struct Profiles {
    std::wstring current;
    std::vector<Profile> items;
};

struct SubscriptionMeta {
    bool has_usage = false;
    ProfileExtra usage;
    int update_interval_minutes = 0;  // 0 = 响应头未给
    std::wstring filename;
};

std::wstring profilesPath(const std::wstring& dataDir);

// 读 profiles.yaml：只取 remote/local 两类；其余类型（merge/script/rules/proxies/groups）忽略。
Profiles loadProfiles(const std::wstring& dataDir, std::wstring* err = nullptr);
bool saveProfiles(const std::wstring& dataDir, const Profiles& p, std::wstring* err = nullptr);

const Profile* findProfile(const Profiles& p, const std::wstring& uid);
const Profile* currentProfile(const Profiles& p);
std::wstring profileFilePath(const std::wstring& dataDir, const Profile& p);
std::wstring generateUid();

// ---- 订阅响应头解析（纯函数，便于单测）----
std::string headerValueFromRaw(const std::string& rawHeaders, const std::string& name);
bool parseSubscriptionUserInfo(const std::string& value, ProfileExtra& out);
int parseUpdateIntervalMinutes(const std::string& headerValue);
std::wstring parseContentDispositionFilename(const std::string& header);
std::wstring filenameFromUrl(const std::wstring& url);
bool parseSubscriptionMeta(const std::string& rawHeaders, const std::wstring& url, SubscriptionMeta& out);
bool validateSubscriptionYaml(const std::string& body, std::wstring* err = nullptr);

// ---- 订阅拉取（WinHTTP）----
struct HttpResult {
    bool ok = false;
    int status = 0;
    std::string body;
    std::string rawHeaders;
    std::wstring error;
};
HttpResult httpGet(const std::wstring& url, int timeout_ms = 30000);

// ---- profile 操作 ----
bool importFromUrl(const std::wstring& dataDir, Profiles& p, const std::wstring& url, const std::wstring& name,
                   std::wstring* newUid, std::wstring* err);
// 用已拉取到的响应落盘（不联网）：控制器在后台线程 httpGet 后把结果 Post 回 worker 再调这两个
bool importFromUrlBody(const std::wstring& dataDir, Profiles& p, const std::wstring& url, const std::wstring& name,
                       const HttpResult& r, std::wstring* newUid, std::wstring* err);
bool importFromFile(const std::wstring& dataDir, Profiles& p, const std::wstring& srcPath, const std::wstring& name,
                    std::wstring* newUid, std::wstring* err);
bool updateProfile(const std::wstring& dataDir, Profiles& p, const std::wstring& uid, std::wstring* err);
bool updateProfileBody(const std::wstring& dataDir, Profiles& p, const std::wstring& uid, const HttpResult& r,
                       std::wstring* err);
bool setCurrent(Profiles& p, const std::wstring& uid);
bool removeProfile(const std::wstring& dataDir, Profiles& p, const std::wstring& uid, std::wstring* err);
// 从现有 Clash Verge 配置目录导入 remote/local profile（复制 YAML + URL）。
// uid 冲突时给新 uid；仅当 p.current 为空时把当前项设成上游 current 对应项。返回导入数量。
int importFromClashVergeDir(const std::wstring& dataDir, Profiles& p, const std::wstring& clashVergeDir,
                            std::wstring* err);

}  // namespace cvs

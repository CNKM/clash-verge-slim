// C01 单元测试：settings / profiles / node_filter / runtime_config / 订阅头解析 / 导入
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "core/node_filter.h"
#include "core/profiles.h"
#include "core/runtime_config.h"
#include "core/settings.h"
#include "core/yaml_util.h"

namespace fs = std::filesystem;

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, what)                                                       \
    do {                                                                        \
        if (cond) {                                                             \
            ++g_pass;                                                           \
        } else {                                                                \
            ++g_fail;                                                           \
            std::printf("FAIL: %s (line %d)\n", what, __LINE__);                \
        }                                                                       \
    } while (0)

static std::wstring g_data;
static std::wstring g_fixtures;

static std::wstring W(const char* s) { return cvn::toWide(s); }

static void cleanSandbox() {
    std::error_code ec;
    for (const wchar_t* f : {L"settings.yaml", L"profiles.yaml", L"runtime.yaml"}) {
        fs::remove(fs::path(g_data) / f, ec);
    }
    fs::remove_all(fs::path(g_data) / L"profiles", ec);
    fs::create_directories(fs::path(g_data) / L"profiles", ec);
}

static void testSettingsRoundtrip() {
    cleanSandbox();
    cvn::Settings def = cvn::loadSettings(g_data);
    CHECK(def.mixed_port == 7897, "default mixed_port");
    CHECK(def.controller_port == 19097, "default controller_port");
    CHECK(def.node_filters.size() == 2, "default filters count");
    CHECK(def.node_filters[0].kind == cvn::FilterRule::Kind::NamePrefix, "default filter0 kind");
    CHECK(def.node_filters[0].value == L"拉取于", "default filter0 value");
    CHECK(def.node_filters[1].kind == cvn::FilterRule::Kind::ServerEquals, "default filter1 kind");
    CHECK(def.node_filters[1].value == L"8.8.8.8", "default filter1 value");

    cvn::Settings s = def;
    s.mixed_port = 17897;
    s.allow_lan = true;
    s.system_proxy = true;
    s.tun = true;
    s.tun_stack = L"gvisor";
    s.auto_launch = true;
    s.silent_start = true;
    s.system_proxy_bypass = L"<local>;127.*";
    s.controller_port = 19097;
    s.mode = L"global";
    s.log_level = L"debug";
    s.node_filters.push_back(cvn::FilterRule{cvn::FilterRule::Kind::NameContains, L"剩余"});
    std::wstring err;
    CHECK(cvn::saveSettings(g_data, s, &err), "saveSettings");
    cvn::Settings r = cvn::loadSettings(g_data, &err);
    CHECK(r.mixed_port == 17897, "settings roundtrip mixed_port");
    CHECK(r.allow_lan && r.system_proxy && r.tun, "settings roundtrip bools");
    CHECK(r.tun_stack == L"gvisor", "settings roundtrip tun_stack");
    CHECK(r.auto_launch && r.silent_start, "settings roundtrip launch flags");
    CHECK(r.system_proxy_bypass == L"<local>;127.*", "settings roundtrip bypass");
    CHECK(r.controller_port == 19097, "settings roundtrip controller_port");
    CHECK(r.mode == L"global", "settings roundtrip mode");
    CHECK(r.log_level == L"debug", "settings roundtrip log_level");
    CHECK(r.node_filters.size() == 3, "settings roundtrip filters");
    CHECK(r.node_filters[2].kind == cvn::FilterRule::Kind::NameContains && r.node_filters[2].value == L"剩余",
          "settings roundtrip filter2");
}

static void testProfilesRoundtrip() {
    cleanSandbox();
    cvn::Profiles p;
    cvn::Profile a;
    a.uid = L"AAA111";
    a.type = L"remote";
    a.name = L"远程订阅";
    a.file = L"AAA111.yaml";
    a.url = L"https://example.invalid/sub";
    a.updated = 1798126504;
    a.has_extra = true;
    a.extra = {588288790ULL, 20863725247ULL, 53687091200ULL, 1805990400ULL};
    a.update_interval_minutes = 1440;
    p.items.push_back(a);
    cvn::Profile b;
    b.uid = L"BBB222";
    b.type = L"local";
    b.name = L"local file";
    b.file = L"BBB222.yaml";
    b.updated = 1700000000;
    p.items.push_back(b);
    p.current = L"AAA111";
    std::wstring err;
    CHECK(cvn::saveProfiles(g_data, p, &err), "saveProfiles");
    cvn::Profiles r = cvn::loadProfiles(g_data, &err);
    CHECK(r.current == L"AAA111", "profiles current");
    CHECK(r.items.size() == 2, "profiles count");
    CHECK(r.items[0].name == L"远程订阅", "profiles name");
    CHECK(r.items[0].url == L"https://example.invalid/sub", "profiles url");
    CHECK(r.items[0].has_extra && r.items[0].extra.total == 53687091200ULL, "profiles extra");
    CHECK(r.items[0].update_interval_minutes == 1440, "profiles interval");
    CHECK(r.items[1].type == L"local" && r.items[1].allow_auto_update, "profiles local");
    CHECK(cvn::currentProfile(r) && cvn::currentProfile(r)->uid == L"AAA111", "currentProfile");
}

static YAML::Node loadFixtureYaml(const std::wstring& rel) {
    YAML::Node n;
    std::wstring err;
    if (!cvn::loadYamlFile(cvn::joinPath(g_fixtures, rel), n, &err)) {
        std::printf("fixture load failed: %ls\n", err.c_str());
    }
    return n;
}

static void testNodeFilter() {
    YAML::Node cfg = loadFixtureYaml(L"profile_fake.yaml");
    CHECK(cfg && cfg.IsMap(), "fixture profile map");
    std::vector<cvn::FilterRule> rules = cvn::defaultSettings().node_filters;
    int removed = cvn::applyNodeFilter(cfg, rules);
    CHECK(removed == 1, "filter removed count");
    CHECK(cfg["proxies"].size() == 3, "filter proxies size");  // 4 - 1 fake
    bool fakeGone = true;
    for (auto it : cfg["proxies"]) {
        std::wstring nm = cvn::toWide(it["name"].as<std::string>());
        if (nm.find(L"拉取于") != std::wstring::npos) fakeGone = false;
    }
    CHECK(fakeGone, "filter fake proxy gone");
    for (auto g : cfg["proxy-groups"]) {
        for (auto n : g["proxies"]) {
            std::wstring nm = cvn::toWide(n.as<std::string>());
            CHECK(nm.find(L"拉取于") == std::wstring::npos, "filter group ref cleaned");
        }
    }
    // 额外规则：NameContains
    YAML::Node cfg2 = loadFixtureYaml(L"profile_fake.yaml");
    std::vector<cvn::FilterRule> r2 = {cvn::FilterRule{cvn::FilterRule::Kind::NameContains, L"JP"}};
    int removed2 = cvn::applyNodeFilter(cfg2, r2);
    CHECK(removed2 == 1, "NameContains removed");
    CHECK(cvn::nodeMatchesRule(cvn::FilterRule{cvn::FilterRule::Kind::ServerEquals, L"EXAMPLE.COM"}, L"x", L"example.com"),
          "ServerEquals case-insensitive");
}

static void testRuntimeConfig() {
    cleanSandbox();
    // 把 fixture 作为 local profile 写进沙箱
    std::string body;
    std::wstring err;
    CHECK(cvn::readFileUtf8(cvn::joinPath(g_fixtures, L"profile_fake.yaml"), body, &err), "read fixture");
    cvn::Profiles p;
    cvn::Profile prof;
    prof.uid = L"TESTPROF";
    prof.type = L"local";
    prof.name = L"test";
    prof.file = L"TESTPROF.yaml";
    prof.updated = 1;
    p.items.push_back(prof);
    p.current = prof.uid;
    CHECK(cvn::writeFileAtomic(cvn::profileFilePath(g_data, prof), body, &err), "write sandbox profile");

    cvn::Settings s = cvn::defaultSettings();
    s.mixed_port = 17897;
    s.allow_lan = true;
    s.tun = true;
    s.tun_stack = L"gvisor";
    s.controller_port = 19097;
    s.mode = L"global";
    s.log_level = L"debug";
    CHECK(cvn::saveSettings(g_data, s, &err), "save sandbox settings");

    cvn::RuntimeResult r = cvn::buildRuntimeConfig(s, p, g_data);
    CHECK(r.ok, "runtime build ok");
    if (!r.ok) {
        std::printf("runtime error: %ls\n", r.error.c_str());
        return;
    }
    CHECK(r.removed_nodes == 1, "runtime removed_nodes");
    CHECK(r.secret.size() == 32, "runtime secret length");
    CHECK(fs::exists(fs::path(r.path)), "runtime file exists");

    YAML::Node cfg;
    CHECK(cvn::loadYamlFile(r.path, cfg, &err), "runtime load");
    CHECK(cfg["mixed-port"].as<int>() == 17897, "runtime mixed-port");
    CHECK(cfg["allow-lan"].as<bool>() == true, "runtime allow-lan");
    CHECK(cfg["mode"].as<std::string>() == "global", "runtime mode");
    CHECK(cfg["log-level"].as<std::string>() == "debug", "runtime log-level");
    CHECK(cfg["external-controller"].as<std::string>() == "127.0.0.1:19097", "runtime external-controller");
    CHECK(cfg["secret"].as<std::string>() == cvn::toUtf8(r.secret), "runtime secret written");
    CHECK(!cfg["external-controller-pipe"], "runtime pipe removed");
    CHECK(!cfg["socks-port"], "runtime socks-port removed");
    CHECK(!cfg["port"], "runtime port removed");
    CHECK(cfg["tun"]["enable"].as<bool>() == true, "runtime tun.enable");
    CHECK(cfg["tun"]["stack"].as<std::string>() == "gvisor", "runtime tun.stack");
    CHECK(cfg["tun"]["auto-route"].as<bool>() == true, "runtime tun.auto-route");
    CHECK(cfg["tun"]["auto-detect-interface"].as<bool>() == true, "runtime tun.auto-detect-interface");
    CHECK(cfg["tun"]["mtu"].as<int>() == 1500, "runtime tun.mtu");
    CHECK(cfg["tun"]["dns-hijack"].IsSequence() && cfg["tun"]["dns-hijack"][0].as<std::string>() == "any:53",
          "runtime tun.dns-hijack");
    CHECK(cfg["dns"]["enable"].as<bool>() == true, "runtime dns.enable");
    CHECK(cfg["dns"]["enhanced-mode"].as<std::string>() == "fake-ip", "runtime dns.enhanced-mode");
    CHECK(cfg["dns"]["fake-ip-range"].as<std::string>() == "198.18.0.1/16", "runtime dns.fake-ip-range");
    CHECK(cfg["dns"]["nameserver"].IsSequence() && cfg["dns"]["nameserver"].size() == 2, "runtime dns preserved");
    CHECK(cfg["proxies"].size() == 3, "runtime proxies filtered");  // 4 - 1 fake
    CHECK(cfg["rules"].size() == 2, "runtime rules preserved");
    CHECK(cfg["rules"][0].as<std::string>().find("example.com") != std::string::npos, "runtime rule content");

    // tun 关闭：dns 保持原样，tun.enable=false
    s.tun = false;
    cvn::RuntimeResult r2 = cvn::buildRuntimeConfig(s, p, g_data);
    CHECK(r2.ok, "runtime build2 ok");
    YAML::Node cfg2;
    CHECK(cvn::loadYamlFile(r2.path, cfg2, &err), "runtime load2");
    CHECK(cfg2["tun"]["enable"].as<bool>() == false, "runtime tun off");
    CHECK(cfg2["dns"]["enhanced-mode"].as<std::string>() == "fake-ip", "runtime dns untouched when tun off");
    CHECK(cfg2["secret"].as<std::string>() != cvn::toUtf8(r.secret), "runtime secret regenerated");
}

static void testSubscriptionMeta() {
    std::string raw =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/yaml\r\n"
        "Subscription-Userinfo: upload=21679083060.1; download=5684389285.4; total=85899345920; expire=1800801383\r\n"
        "profile-update-interval: 2\r\n"
        "Content-Disposition: attachment; filename*=UTF-8''My%20Profile.yaml; filename=fallback.yaml\r\n"
        "\r\n";
    cvn::SubscriptionMeta m;
    CHECK(cvn::parseSubscriptionMeta(raw, L"https://example.com/fallback.yaml", m), "meta parse");
    CHECK(m.has_usage, "meta has_usage");
    CHECK(m.usage.upload == 21679083060ULL, "meta upload");
    CHECK(m.usage.download == 5684389285ULL, "meta download");
    CHECK(m.usage.total == 85899345920ULL, "meta total");
    CHECK(m.usage.expire == 1800801383ULL, "meta expire");
    CHECK(m.update_interval_minutes == 120, "meta interval 120");
    CHECK(m.filename == L"My Profile.yaml", "meta filename star");

    std::string raw2 =
        "HTTP/1.1 200 OK\r\n"
        "x-amz-meta-subscription-userinfo: upload=1; download=2; total=3; expire=4\r\n"
        "\r\n";
    cvn::SubscriptionMeta m2;
    CHECK(cvn::parseSubscriptionMeta(raw2, L"https://example.com/My%20Profile.yaml?token=x", m2), "meta2 parse");
    CHECK(m2.has_usage && m2.usage.upload == 1 && m2.usage.download == 2 && m2.usage.total == 3 && m2.usage.expire == 4,
          "meta2 usage");
    CHECK(m2.filename == L"My Profile.yaml", "meta2 url filename");
    CHECK(cvn::headerValueFromRaw(raw2, "X-AMZ-META-SUBSCRIPTION-USERINFO") == "upload=1; download=2; total=3; expire=4",
          "headerValue case-insensitive");
    CHECK(cvn::parseUpdateIntervalMinutes("2") == 120, "interval 2h");
    CHECK(cvn::parseUpdateIntervalMinutes("abc") == 0, "interval invalid");
    CHECK(cvn::parseUpdateIntervalMinutes("99999999999999999999") == 0, "interval overflow");
    CHECK(cvn::parseContentDispositionFilename("attachment; FileName=\"My; \\\"Work\\\".yaml\"") == L"My; \"Work\".yaml",
          "disposition quoted");
    CHECK(cvn::parseContentDispositionFilename("attachment") == L"", "disposition empty");
    CHECK(cvn::filenameFromUrl(L"https://example.com/a%26b.yaml?x=1#frag") == L"a&b.yaml", "filename from url");
}

static void testValidateSubscription() {
    std::wstring err;
    CHECK(cvn::validateSubscriptionYaml("proxies: []\n", &err), "validate proxies");
    CHECK(cvn::validateSubscriptionYaml("proxy-providers: {}\n", &err), "validate providers");
    CHECK(cvn::validateSubscriptionYaml("\xEF\xBB\xBFproxies: []\n", &err), "validate BOM");
    CHECK(!cvn::validateSubscriptionYaml("foo: 1\n", &err), "reject missing proxies");
    CHECK(!cvn::validateSubscriptionYaml("a: [1\n", &err), "reject bad yaml");
    CHECK(!cvn::validateSubscriptionYaml("- 1\n- 2\n", &err), "reject non-mapping");
}

static void testImportFromFile() {
    cleanSandbox();
    cvn::Profiles p;
    std::wstring uid, err;
    std::wstring src = cvn::joinPath(g_fixtures, L"sample_local.yaml");
    CHECK(cvn::importFromFile(g_data, p, src, L"我的本地配置", &uid, &err), "importFromFile");
    CHECK(!uid.empty(), "importFromFile uid");
    CHECK(p.items.size() == 1 && p.items[0].type == L"local", "importFromFile item");
    CHECK(p.items[0].name == L"我的本地配置", "importFromFile name");
    CHECK(p.current == uid, "importFromFile current");
    CHECK(fs::exists(cvn::profileFilePath(g_data, p.items[0])), "importFromFile file exists");
    cvn::Profiles r = cvn::loadProfiles(g_data);
    CHECK(r.items.size() == 1 && r.current == uid, "importFromFile persisted");
}

static void testImportFromClashVerge() {
    cleanSandbox();
    cvn::Profiles p;
    std::wstring err;
    std::wstring cvdir = cvn::joinPath(g_fixtures, L"clash-verge");
    int n = cvn::importFromClashVergeDir(g_data, p, cvdir, &err);
    CHECK(n == 2, "cv import count");
    CHECK(p.items.size() == 2, "cv import items");
    CHECK(p.current == L"abc123", "cv import current");
    CHECK(p.items[0].type == L"remote" && p.items[0].url == L"https://example.invalid/sub.yaml", "cv remote url");
    CHECK(p.items[0].has_extra && p.items[0].extra.total == 53687091200ULL, "cv remote extra");
    CHECK(p.items[0].update_interval_minutes == 1440, "cv remote interval");
    CHECK(fs::exists(cvn::profileFilePath(g_data, p.items[0])), "cv remote file copied");
    CHECK(p.items[1].type == L"local" && p.items[1].name == L"local one", "cv local item");

    // 再次导入：uid 冲突 → 新 uid
    int n2 = cvn::importFromClashVergeDir(g_data, p, cvdir, &err);
    CHECK(n2 == 2, "cv reimport count");
    CHECK(p.items.size() == 4, "cv reimport items");
    CHECK(p.items[2].uid != L"abc123" && p.items[3].uid != L"loc1", "cv conflict new uid");
    CHECK(p.current == L"abc123", "cv current unchanged");
}

int main() {
    wchar_t buf[4096];
    DWORD n = GetEnvironmentVariableW(L"CVN_APP_DIR", buf, 4096);
    if (n == 0 || n >= 4096) {
        std::printf("CVN_APP_DIR not set\n");
        return 2;
    }
    g_data.assign(buf, n);
    fs::create_directories(g_data);
    // fixtures 位于 tests\C01\fixtures（从 exe 位置推断：build\tests\C01 -> 项目根）
    fs::path exeDir = fs::absolute(fs::path(buf));  // 占位，下面用可执行文件路径更稳
    wchar_t mod[4096];
    DWORD m = GetModuleFileNameW(nullptr, mod, 4096);
    fs::path exe(mod);
    fs::path proj = exe.parent_path().parent_path().parent_path().parent_path();
    g_fixtures = (proj / L"tests" / L"C01" / L"fixtures").wstring();
    if (!fs::exists(g_fixtures)) {
        std::printf("fixtures dir not found: %ls\n", g_fixtures.c_str());
        return 2;
    }
    std::printf("sandbox: %ls\nfixtures: %ls\n", g_data.c_str(), g_fixtures.c_str());

    testSettingsRoundtrip();
    testProfilesRoundtrip();
    testNodeFilter();
    testRuntimeConfig();
    testSubscriptionMeta();
    testValidateSubscription();
    testImportFromFile();
    testImportFromClashVerge();

    std::printf("\n==== C01 tests: %d passed, %d failed ====\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

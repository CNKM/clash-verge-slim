// Clash Verge Slim · 多语言（i18n）实现
#include "core/i18n.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <utility>

#include "third_party/nlohmann/json.hpp"

namespace cvs::i18n {
namespace {

std::mutex g_mu;
std::map<std::string, std::wstring> g_cur;  // 当前语言
std::map<std::string, std::wstring> g_zh;   // zh-CN 回退
std::wstring g_lang = L"zh-CN";
bool g_loaded = false;

std::wstring utf8ToWide(const std::string& s) {
  if (s.empty()) return std::wstring();
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) return std::wstring();
  std::wstring out(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
  return out;
}

bool readTextFile(const std::wstring& path, std::string* out) {
  std::ifstream f(path.c_str(), std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  if (out->size() >= 3 && static_cast<unsigned char>((*out)[0]) == 0xEF &&
      static_cast<unsigned char>((*out)[1]) == 0xBB && static_cast<unsigned char>((*out)[2]) == 0xBF) {
    out->erase(0, 3);  // 去 UTF-8 BOM
  }
  return true;
}

bool loadJson(const std::wstring& path, std::map<std::string, std::wstring>* out) {
  std::string body;
  if (!readTextFile(path, &body)) return false;
  try {
    const nlohmann::json j = nlohmann::json::parse(body);
    if (!j.is_object()) return false;
    for (auto it = j.begin(); it != j.end(); ++it) {
      if (it.value().is_string()) (*out)[it.key()] = utf8ToWide(it.value().get<std::string>());
    }
    return true;
  } catch (...) {
    return false;
  }
}

}  // namespace

std::wstring SystemDefaultLanguage() {
  const LANGID id = GetUserDefaultUILanguage();
  return PRIMARYLANGID(id) == LANG_CHINESE ? L"zh-CN" : L"en-US";
}

std::wstring NormalizeLanguage(const std::wstring& lang) {
  if (lang.empty()) return SystemDefaultLanguage();
  std::wstring low;
  low.reserve(lang.size());
  for (wchar_t c : lang) low.push_back(c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c);
  if (low.rfind(L"zh", 0) == 0) return L"zh-CN";
  if (low.rfind(L"en", 0) == 0) return L"en-US";
  return lang;
}

bool Load(const std::wstring& dataDir, const std::wstring& lang) {
  const std::wstring id = NormalizeLanguage(lang);
  const std::wstring dir = dataDir + L"\\language\\";
  std::map<std::string, std::wstring> zh, cur;
  const bool zhOk = loadJson(dir + L"zh-CN.json", &zh);
  bool curOk = zhOk;
  if (id == L"zh-CN") {
    cur = zh;
  } else {
    curOk = loadJson(dir + id + L".json", &cur);
    if (!curOk) cur = zh;  // 缺当前语言文件 → 回退中文
  }
  std::lock_guard<std::mutex> lk(g_mu);
  g_zh.swap(zh);
  g_cur.swap(cur);
  g_lang = id;
  g_loaded = zhOk || curOk;
  return curOk;
}

std::wstring CurrentLanguage() {
  std::lock_guard<std::mutex> lk(g_mu);
  return g_lang;
}

std::wstring T(const char* key) {
  if (!key) return std::wstring();
  std::lock_guard<std::mutex> lk(g_mu);
  auto it = g_cur.find(key);
  if (it != g_cur.end()) return it->second;
  auto z = g_zh.find(key);
  if (z != g_zh.end()) return z->second;
  return utf8ToWide(std::string(key));  // 缺 key → 原样返回 key
}

std::wstring TF(const char* key, std::initializer_list<std::wstring> args) {
  std::wstring s = T(key);
  size_t i = 0;
  for (const std::wstring& a : args) {
    const std::wstring ph = L"{" + std::to_wstring(i) + L"}";
    size_t pos = 0;
    while ((pos = s.find(ph, pos)) != std::wstring::npos) {
      s.replace(pos, ph.size(), a);
      pos += a.size();
    }
    ++i;
  }
  return s;
}

bool Loaded() {
  std::lock_guard<std::mutex> lk(g_mu);
  return g_loaded;
}

}  // namespace cvs::i18n

// Clash Verge Slim · 多语言（i18n）：外部语言文件 <data dir>\language\<lang>.json
#pragma once
#include <initializer_list>
#include <string>

namespace cvs::i18n {

// 系统 UI 语言 → "zh-CN"（中文）或 "en-US"（其它）。
std::wstring SystemDefaultLanguage();

// 归一化语言 id：空 → 跟随系统；zh* → "zh-CN"；en* → "en-US"；其它原样返回。
std::wstring NormalizeLanguage(const std::wstring& lang);

// 从 <dataDir>\language\zh-CN.json 与 <dataDir>\language\<lang>.json 加载文案表。
// zh-CN 同时作为回退表；英文文件缺失时回退中文。返回当前语言文件是否加载成功。
bool Load(const std::wstring& dataDir, const std::wstring& lang);

// 当前生效的语言 id（"zh-CN" / "en-US" / …）。
std::wstring CurrentLanguage();

// 取文案：当前语言 → zh-CN → key 本身。
std::wstring T(const char* key);

// 取文案并把 {0} {1} … 依次替换为 args。
std::wstring TF(const char* key, std::initializer_list<std::wstring> args);

// 是否至少加载到一份语言表（测试 / 诊断用）。
bool Loaded();

}  // namespace cvs::i18n

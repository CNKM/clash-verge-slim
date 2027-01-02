#pragma once
// Clash Verge Slim — YAML/文件/路径基础工具（C01 模块）
#include <string>
#include <yaml-cpp/yaml.h>

namespace cvs {

std::string toUtf8(const std::wstring& s);
std::wstring toWide(const std::string& s);
std::wstring toLowerAscii(std::wstring s);
std::string trimBom(const std::string& s);
std::string winErr(unsigned long err);       // UTF-8 “系统消息 (错误码)”
std::wstring winErrW(unsigned long err);     // 宽字符 “系统消息（错误码）”

std::wstring joinPath(const std::wstring& a, const std::wstring& b);
bool ensureDir(const std::wstring& dir);
bool fileExists(const std::wstring& path);

// 数据目录：env CVS_APP_DIR 优先，否则 %APPDATA%\ClashVergeSlim；调用时确保目录存在。
std::wstring dataDir();
std::wstring appDataDir();

bool readFileUtf8(const std::wstring& path, std::string& out, std::wstring* err = nullptr);
bool writeFileAtomic(const std::wstring& path, const std::string& data, std::wstring* err = nullptr);

bool loadYamlFile(const std::wstring& path, YAML::Node& out, std::wstring* err = nullptr);
bool saveYamlFile(const std::wstring& path, const YAML::Node& node, std::wstring* err = nullptr);

}  // namespace cvs

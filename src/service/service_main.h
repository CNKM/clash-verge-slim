#pragma once
#include <string>

namespace cvssvc {

int RunAsService();
int RunConsole(bool strict = false);
int InstallService();
int UninstallService();
int InstallCore(const std::wstring& core_path);

}  // namespace cvssvc

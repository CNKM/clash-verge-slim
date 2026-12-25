#pragma once
#include <string>

#include "mihomo_client.h"

namespace cvn {

// HKCU Run entry: value "ClashVergeNative" = "<exe>" --silent
class AutoStart {
public:
    static ApiResult SetEnabled(bool enabled, const std::wstring& exe_path);
    static bool IsEnabled();
    static std::wstring BuildCommand(const std::wstring& exe_path);
};

}  // namespace cvn

#pragma once
#include <string>

#include "mihomo_client.h"

namespace cvn {

struct SysProxyState {
    bool enable = false;
    std::wstring server;
    std::wstring override_;
};

// Windows system proxy (HKCU Internet Settings) + crash-safe backup/restore guard.
class SysProxy {
public:
    static ApiResult Enable(const std::wstring& host, int port, const std::wstring& bypass);
    static ApiResult Disable();

    // Writes the current registry state to path; does not overwrite an existing backup
    // (so a crash-recovery backup of the original state survives repeated enables).
    static ApiResult BackupTo(const std::wstring& path);
    // If path exists: restore registry values from it, refresh WinINet, delete the file.
    static ApiResult RestoreIfDirty(const std::wstring& path);

    static bool IsEnabled();
    static bool ReadState(SysProxyState* out);
    static std::wstring DefaultBypass();

    // Exposed for unit tests (pure serialization, no registry access).
    static std::string SerializeState(const SysProxyState& state);
    static bool ParseState(const std::string& text, SysProxyState* out);
};

}  // namespace cvn

#pragma once
#include <string>
#include <windows.h>

namespace cvn {

struct ProcessStartResult {
    bool ok = false;
    std::string error;
    DWORD pid = 0;
};

// Owns one mihomo core child process (sidecar mode). Not thread-safe; call from one owner.
class CoreProcess {
public:
    CoreProcess() = default;
    ~CoreProcess();
    CoreProcess(const CoreProcess&) = delete;
    CoreProcess& operator=(const CoreProcess&) = delete;

    // Launches: "<core_path>" -d "<data_dir>" -f "<config_path>", no window,
    // stdout/stderr appended to log_path, child killed when the job handle closes.
    ProcessStartResult Start(const std::wstring& core_path, const std::wstring& data_dir,
                             const std::wstring& config_path, const std::wstring& log_path);

    // TerminateProcess + wait (mihomo has no shutdown endpoint). Safe to call repeatedly.
    void Stop();
    bool IsRunning() const;
    DWORD GetPid() const;

    // Polls the controller GET /version until it answers or timeout_ms elapses.
    // Returns false if the process exits early or the timeout expires.
    bool WaitReady(int controller_port, const std::wstring& secret, int timeout_ms);

private:
    HANDLE hProcess_ = nullptr;
    HANDLE hJob_ = nullptr;
    DWORD pid_ = 0;
};

// Read-only helper: true if something is accepting TCP connections on 127.0.0.1:port.
bool IsTcpPortListening(int port);

}  // namespace cvn

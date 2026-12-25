#pragma once
#include <windows.h>
#include <mutex>
#include <string>

namespace cvnsvc {

struct CoreStatus {
    bool staged = false;
    bool running = false;
    DWORD pid = 0;
    std::wstring core_path;
    std::wstring data_dir;
    std::wstring config_path;
    std::wstring last_error;
};

class CoreManager {
public:
    CoreManager() = default;
    ~CoreManager();
    CoreManager(const CoreManager&) = delete;
    CoreManager& operator=(const CoreManager&) = delete;

    void SetConsoleMode(bool on) { console_ = on; }

    bool Stage(const std::wstring& core_path, const std::wstring& data_dir, const std::wstring& config_path, std::wstring& err);
    bool Start(bool skip_test, std::wstring& err, DWORD& out_pid);
    bool Stop(std::wstring& err);
    CoreStatus GetStatus();

private:
    bool TestConfigLocked(std::wstring& err);
    bool IsRunningLocked();
    void StopLocked();
    void Log(const std::wstring& msg);

    std::mutex mu_;
    bool console_ = false;
    bool staged_ = false;
    std::wstring core_path_;
    std::wstring data_dir_;
    std::wstring config_path_;
    std::wstring last_error_;
    HANDLE hproc_ = nullptr;
    DWORD pid_ = 0;
};

}  // namespace cvnsvc

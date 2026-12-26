#pragma once
#include <windows.h>
#include <mutex>
#include <string>

namespace cvssvc {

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
    // 仅测试用：console 模式下强制走服务模式的严格校验（受保护目录 / 期望哈希由调用方给出）
    void SetStrictTest(const std::wstring& dir, const std::wstring& sha256) {
        strict_test_ = true;
        strict_dir_ = dir;
        strict_sha_ = sha256;
    }

    bool Stage(const std::wstring& core_path, const std::wstring& data_dir, const std::wstring& config_path, std::wstring& err);
    bool Start(bool skip_test, std::wstring& err, DWORD& out_pid);
    bool Stop(std::wstring& err);
    CoreStatus GetStatus();

private:
    // 服务模式（非 console）：只跑管理员批准过的核心（SHA-256 与 HKLM 记录一致），
    // 配置复制到受保护目录、数据目录固定为受保护目录下 data\（GeoIP 硬链接 / 跨盘复制）。
    bool Strict() const { return !console_ || strict_test_; }
    bool StageStrictLocked(const std::wstring& core_path, const std::wstring& data_dir, const std::wstring& config_path,
                           std::wstring& err);
    bool TestConfigLocked(std::wstring& err);
    bool IsRunningLocked();
    void StopLocked(bool release_core_lock = true);
    void Log(const std::wstring& msg);

    std::mutex mu_;
    bool console_ = false;
    bool strict_test_ = false;
    std::wstring strict_dir_, strict_sha_;
    bool staged_ = false;
    std::wstring core_path_;
    std::wstring data_dir_;
    std::wstring config_path_;
    std::wstring last_error_;
    HANDLE hproc_ = nullptr;
    HANDLE core_lock_ = nullptr;  // 校验后保持打开（拒绝写 / 删除共享），防止启动前被调包
    DWORD pid_ = 0;
};

}  // namespace cvssvc

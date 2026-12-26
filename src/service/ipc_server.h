#pragma once
#include <windows.h>
#include <atomic>
#include <string>
#include "core_manager.h"

namespace cvssvc {

class IpcServer {
public:
    IpcServer(CoreManager& mgr, bool console) : mgr_(mgr), console_(console) {}
    ~IpcServer();
    IpcServer(const IpcServer&) = delete;
    IpcServer& operator=(const IpcServer&) = delete;

    bool Init(std::wstring& err);
    void Run();
    void RequestStop();

private:
    void ServeClient(HANDLE hPipe);
    std::string HandleRequest(const std::string& body, bool& shutdownRequested);

    CoreManager& mgr_;
    bool console_ = false;
    std::atomic<bool> stopping_{false};
    std::atomic<HANDLE> run_thread_{nullptr};  // Run() 所在线程句柄（RequestStop 用它 CancelSynchronousIo）
    HANDLE stop_event_ = nullptr;
    PSECURITY_DESCRIPTOR sd_ = nullptr;
    SECURITY_ATTRIBUTES sa_{};
};

}  // namespace cvssvc

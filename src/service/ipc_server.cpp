#include "ipc_server.h"
#include "svc_common.h"
#include <sddl.h>
#include <cstdio>
#include <vector>
#include "third_party/nlohmann/json.hpp"

namespace cvssvc {
namespace {

bool ReadExact(HANDLE h, void* buf, DWORD n) {
    BYTE* p = reinterpret_cast<BYTE*>(buf);
    DWORD got = 0;
    while (got < n) {
        DWORD rd = 0;
        if (!ReadFile(h, p + got, n - got, &rd, nullptr) || rd == 0) return false;
        got += rd;
    }
    return true;
}

bool ReadFrame(HANDLE h, std::string& out) {
    unsigned char hdr[4];
    if (!ReadExact(h, hdr, 4)) return false;
    uint32_t len = (uint32_t)hdr[0] | ((uint32_t)hdr[1] << 8) | ((uint32_t)hdr[2] << 16) | ((uint32_t)hdr[3] << 24);
    if (len == 0 || len > (1u << 20)) return false;
    out.resize(len);
    return ReadExact(h, out.data(), len);
}

bool WriteFrame(HANDLE h, const std::string& s) {
    uint32_t len = (uint32_t)s.size();
    unsigned char hdr[4] = {static_cast<unsigned char>(len & 0xFF), static_cast<unsigned char>((len >> 8) & 0xFF),
                            static_cast<unsigned char>((len >> 16) & 0xFF), static_cast<unsigned char>((len >> 24) & 0xFF)};
    DWORD wr = 0;
    if (!WriteFile(h, hdr, 4, &wr, nullptr) || wr != 4) return false;
    if (!WriteFile(h, s.data(), (DWORD)s.size(), &wr, nullptr) || wr != (DWORD)s.size()) return false;
    return true;
}

std::string DumpJson(const nlohmann::json& j) {
    return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

}  // namespace

IpcServer::~IpcServer() {
    if (stop_event_) CloseHandle(stop_event_);
    if (sd_) LocalFree(sd_);
}

bool IpcServer::Init(std::wstring& err) {
    std::wstring sddl = L"D:P(A;;GA;;;SY)(A;;GA;;;BA)";
    std::wstring sid = console_ ? GetCurrentUserSidString() : ReadAllowedUserSidFromRegistry();
    if (!sid.empty()) sddl += L"(A;;GRGW;;;" + sid + L")";
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sd_, nullptr)) {
        err = L"build security descriptor failed: " + std::to_wstring(GetLastError());
        return false;
    }
    sa_.nLength = sizeof(sa_);
    sa_.lpSecurityDescriptor = sd_;
    sa_.bInheritHandle = FALSE;
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_event_) {
        err = L"CreateEvent failed: " + std::to_wstring(GetLastError());
        return false;
    }
    return true;
}

void IpcServer::RequestStop() {
    stopping_ = true;
    if (stop_event_) SetEvent(stop_event_);
    // 先接一次连接，让阻塞在 ConnectNamedPipe 的线程返回
    HANDLE h = CreateFileW(kPipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    // 若线程正阻塞在 ReadFile（客户端连着但不发数据），取消它的同步 I/O，保证 Run() 能退出
    HANDLE t = run_thread_.load();
    if (t && t != GetCurrentThread()) CancelSynchronousIo(t);
}

void IpcServer::Run() {
    HANDLE self = nullptr;
    if (DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &self, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
        run_thread_.store(self);
    }
    while (!stopping_) {
        HANDLE hPipe = CreateNamedPipeW(kPipeName, PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                                        PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, &sa_);
        if (hPipe == INVALID_HANDLE_VALUE) {
            DWORD e = GetLastError();
            AppendLogLine(kFallbackLogPath, "CreateNamedPipe failed: " + std::to_string(e));
            if (console_) fwprintf(stderr, L"[verge-svc] CreateNamedPipe failed: %lu\n", e);
            break;
        }
        BOOL connected = ConnectNamedPipe(hPipe, nullptr);
        if (!connected && GetLastError() == ERROR_PIPE_CONNECTED) connected = TRUE;
        if (!connected) {
            CloseHandle(hPipe);
            continue;
        }
        if (stopping_) {
            DisconnectNamedPipe(hPipe);
            CloseHandle(hPipe);
            break;
        }
        ServeClient(hPipe);
        FlushFileBuffers(hPipe);
        DisconnectNamedPipe(hPipe);
        CloseHandle(hPipe);
    }
    run_thread_.store(nullptr);
    if (self) CloseHandle(self);
}

void IpcServer::ServeClient(HANDLE hPipe) {
    for (;;) {
        if (stopping_) break;
        std::string body;
        if (!ReadFrame(hPipe, body)) break;
        bool shutdown = false;
        std::string resp = HandleRequest(body, shutdown);
        if (!WriteFrame(hPipe, resp)) break;
        if (shutdown) {
            stopping_ = true;
            if (stop_event_) SetEvent(stop_event_);
            break;
        }
    }
}

std::string IpcServer::HandleRequest(const std::string& body, bool& shutdownRequested) {
    using json = nlohmann::json;
    shutdownRequested = false;
    json resp;
    resp["ok"] = false;
    resp["error"] = "";
    resp["data"] = json::object();
    json req;
    try {
        req = json::parse(body);
    } catch (...) {
        resp["error"] = "invalid json";
        return DumpJson(resp);
    }
    if (!req.is_object() || !req.contains("cmd") || !req["cmd"].is_string()) {
        resp["error"] = "missing cmd";
        return DumpJson(resp);
    }
    std::string cmd = req["cmd"].get<std::string>();
    std::wstring err;
    if (cmd == "ping") {
        resp["ok"] = true;
        resp["data"]["service"] = "Clash Verge Slim Service";
        resp["data"]["version"] = WideToUtf8(kVersion);
        resp["data"]["mode"] = console_ ? "console" : "service";
    } else if (cmd == "stage") {
        auto getstr = [&](const char* key, std::wstring& out) -> bool {
            if (!req.contains(key) || !req[key].is_string()) return false;
            out = Utf8ToWide(req[key].get<std::string>());
            return true;
        };
        std::wstring core_path, data_dir, config_path;
        if (!getstr("core_path", core_path) || !getstr("data_dir", data_dir) || !getstr("config_path", config_path)) {
            resp["error"] = "stage requires core_path, data_dir, config_path (strings)";
            return DumpJson(resp);
        }
        if (mgr_.Stage(core_path, data_dir, config_path, err)) {
            resp["ok"] = true;
            resp["data"]["staged"] = true;
            resp["data"]["core_path"] = WideToUtf8(core_path);
            resp["data"]["data_dir"] = WideToUtf8(data_dir);
            resp["data"]["config_path"] = WideToUtf8(config_path);
        } else {
            resp["error"] = WideToUtf8(err);
        }
    } else if (cmd == "start") {
        bool skip_test = false;
        if (req.contains("skip_test") && req["skip_test"].is_boolean()) skip_test = req["skip_test"].get<bool>();
        DWORD pid = 0;
        if (mgr_.Start(skip_test, err, pid)) {
            resp["ok"] = true;
            resp["data"]["pid"] = (unsigned long)pid;
            resp["data"]["running"] = true;
        } else {
            resp["error"] = WideToUtf8(err);
        }
    } else if (cmd == "stop") {
        if (mgr_.Stop(err)) {
            resp["ok"] = true;
            resp["data"]["running"] = false;
        } else {
            resp["error"] = WideToUtf8(err);
        }
    } else if (cmd == "status") {
        CoreStatus st = mgr_.GetStatus();
        resp["ok"] = true;
        resp["data"]["running"] = st.running;
        resp["data"]["pid"] = (unsigned long)st.pid;
        resp["data"]["staged"] = st.staged;
        resp["data"]["core_path"] = WideToUtf8(st.core_path);
        resp["data"]["data_dir"] = WideToUtf8(st.data_dir);
        resp["data"]["config_path"] = WideToUtf8(st.config_path);
        resp["data"]["last_error"] = WideToUtf8(st.last_error);
    } else if (cmd == "shutdown") {
        if (!console_) {
            resp["error"] = "shutdown is only available in console mode";
        } else {
            resp["ok"] = true;
            shutdownRequested = true;
        }
    } else {
        resp["error"] = "unknown cmd: " + cmd;
    }
    return DumpJson(resp);
}

}  // namespace cvssvc

// Clash Verge Slim · 服务管道客户端实现
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/service_client.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdint>
#include <string>
#include <vector>

#include "core/yaml_util.h"
#include "third_party/nlohmann/json.hpp"

namespace cvs {

namespace {

constexpr wchar_t kPipeName[] = L"\\\\.\\pipe\\clash-verge-slim-svc";
constexpr wchar_t kServiceName[] = L"ClashVergeSlimSvc";

// 一次管道请求的总超时：服务端卡住（例如停核心/配置预检慢）时不再无限阻塞调用方
constexpr DWORD kPipeTimeoutMs = 8000;

// 重叠 I/O 读写：整次请求共用一个截止时间；超时返回 false（不再挂死任务队列）
bool PipeIo(HANDLE h, HANDLE ev, bool write, void* buf, DWORD len, ULONGLONG deadline) {
  DWORD done = 0;
  while (done < len) {
    const ULONGLONG now = GetTickCount64();
    if (now >= deadline) return false;
    const DWORD remain = static_cast<DWORD>(deadline - now);
    ResetEvent(ev);
    OVERLAPPED ov{};
    ov.hEvent = ev;
    char* p = static_cast<char*>(buf) + done;
    const DWORD chunk = len - done;
    const BOOL r = write ? WriteFile(h, p, chunk, nullptr, &ov) : ReadFile(h, p, chunk, nullptr, &ov);
    if (!r) {
      const DWORD e = GetLastError();
      if (e != ERROR_IO_PENDING) return false;
      if (WaitForSingleObject(ev, remain) != WAIT_OBJECT_0) {
        CancelIoEx(h, &ov);
        DWORD dn = 0;
        GetOverlappedResult(h, &ov, &dn, TRUE);  // 等取消完成，避免 OVERLAPPED 提前失效
        return false;
      }
    }
    DWORD n = 0;
    if (!GetOverlappedResult(h, &ov, &n, FALSE) || n == 0) return false;
    done += n;
  }
  return true;
}

ApiResult Request(const nlohmann::json& req, nlohmann::json* data, std::string* err) {
  HANDLE h = INVALID_HANDLE_VALUE;
  for (int attempt = 0; attempt < 2; ++attempt) {
    h = CreateFileW(kPipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (h != INVALID_HANDLE_VALUE) break;
    WaitNamedPipeW(kPipeName, 250);
  }
  if (h == INVALID_HANDLE_VALUE) {
    return ApiResult::Fail("service pipe unavailable (err " + std::to_string(GetLastError()) + ")");
  }
  HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  if (!ev) {
    CloseHandle(h);
    return ApiResult::Fail("service pipe event failed");
  }
  const ULONGLONG deadline = GetTickCount64() + kPipeTimeoutMs;
  const std::string body = req.dump();
  uint32_t len = static_cast<uint32_t>(body.size());
  bool ok = PipeIo(h, ev, true, &len, 4, deadline) &&
            PipeIo(h, ev, true, const_cast<char*>(body.data()), len, deadline);
  uint32_t rlen = 0;
  if (ok) ok = PipeIo(h, ev, false, &rlen, 4, deadline) && rlen > 0 && rlen <= (1u << 20);
  std::string rbody;
  if (ok) {
    rbody.resize(rlen);
    ok = PipeIo(h, ev, false, rbody.data(), rlen, deadline);
  }
  const bool timedOut = GetTickCount64() >= deadline;
  CloseHandle(ev);
  CloseHandle(h);
  if (!ok) return ApiResult::Fail(timedOut ? "service pipe timeout" : "service pipe I/O failed");
  try {
    nlohmann::json resp = nlohmann::json::parse(rbody);
    const bool rok = resp.value("ok", false);
    if (err) *err = resp.value("error", std::string());
    if (data) *data = resp.contains("data") ? resp["data"] : nlohmann::json::object();
    if (!rok) return ApiResult::Fail(resp.value("error", std::string("service error")));
    return ApiResult::Ok(200);
  } catch (...) {
    return ApiResult::Fail("service response is not valid json");
  }
}

ApiResult RunElevated(const std::wstring& exe, const wchar_t* params) {
  SHELLEXECUTEINFOW sei{ sizeof(sei) };
  sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
  sei.lpVerb = L"runas";
  sei.lpFile = exe.c_str();
  sei.lpParameters = params;
  sei.nShow = SW_HIDE;
  if (!ShellExecuteExW(&sei)) {
    return ApiResult::Fail("elevation cancelled or failed (err " + std::to_string(GetLastError()) + ")");
  }
  if (!sei.hProcess) return ApiResult::Fail("no process handle");
  WaitForSingleObject(sei.hProcess, 30000);
  DWORD code = 1;
  GetExitCodeProcess(sei.hProcess, &code);
  CloseHandle(sei.hProcess);
  if (code != 0) {
    std::string p;
    for (const wchar_t* q = params; q && *q; ++q) p.push_back(static_cast<char>(*q));
    return ApiResult::Fail(p + " failed, exit code " + std::to_string(code));
  }
  return ApiResult::Ok(200);
}

}  // namespace

ApiResult ServiceClient::Ping(std::wstring* version, std::wstring* mode) {
  nlohmann::json data;
  std::string err;
  ApiResult r = Request({{"cmd", "ping"}}, &data, &err);
  if (r.ok) {
    if (version) *version = toWide(data.value("version", std::string()));
    if (mode) *mode = toWide(data.value("mode", std::string()));
  }
  return r;
}

ApiResult ServiceClient::Stage(const std::wstring& core_path, const std::wstring& data_dir,
                               const std::wstring& config_path) {
  std::string err;
  return Request({{"cmd", "stage"},
                  {"core_path", toUtf8(core_path)},
                  {"data_dir", toUtf8(data_dir)},
                  {"config_path", toUtf8(config_path)}},
                 nullptr, &err);
}

ApiResult ServiceClient::Start(bool skip_test, unsigned long* pid) {
  nlohmann::json data;
  std::string err;
  nlohmann::json req = {{"cmd", "start"}};
  if (skip_test) req["skip_test"] = true;
  ApiResult r = Request(req, &data, &err);
  if (r.ok && pid) *pid = data.value("pid", 0ul);
  return r;
}

ApiResult ServiceClient::Stop() {
  std::string err;
  return Request({{"cmd", "stop"}}, nullptr, &err);
}

ApiResult ServiceClient::Status(ServiceStatusInfo* out) {
  nlohmann::json data;
  std::string err;
  ApiResult r = Request({{"cmd", "status"}}, &data, &err);
  if (r.ok && out) {
    out->running = data.value("running", false);
    out->pid = data.value("pid", 0ul);
    out->staged = data.value("staged", false);
    out->last_error = toWide(data.value("last_error", std::string()));
  }
  return r;
}

ApiResult ServiceClient::ShutdownConsole() {
  std::string err;
  return Request({{"cmd", "shutdown"}}, nullptr, &err);
}

int ServiceClient::QueryServiceState() {
  std::wstring ver, mode;
  if (Ping(&ver, &mode).ok) return 3;
  SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
  if (!scm) return 0;
  int state = 1;
  SC_HANDLE svc = OpenServiceW(scm, kServiceName, SERVICE_QUERY_STATUS);
  if (svc) {
    SERVICE_STATUS_PROCESS ssp{};
    DWORD needed = 0;
    if (QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &needed)) {
      state = (ssp.dwCurrentState == SERVICE_RUNNING || ssp.dwCurrentState == SERVICE_START_PENDING) ? 3 : 2;
    } else {
      state = 2;
    }
    CloseServiceHandle(svc);
  }
  CloseServiceHandle(scm);
  return state;
}

ApiResult ServiceClient::Install(const std::wstring& svc_exe_path) {
  return RunElevated(svc_exe_path, L"--install");
}

ApiResult ServiceClient::Uninstall(const std::wstring& svc_exe_path) {
  return RunElevated(svc_exe_path, L"--uninstall");
}

ApiResult ServiceClient::InstallCore(const std::wstring& svc_exe_path, const std::wstring& core_path) {
  const std::wstring params = L"--install-core \"" + core_path + L"\"";
  return RunElevated(svc_exe_path, params.c_str());
}

}  // namespace cvs

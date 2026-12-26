// Clash Verge Slim · S02 服务安全测试：
//   1) 服务模式严格 stage：核心 SHA-256 必须与批准值一致；配置复制到受保护目录；数据目录固定为受保护 data；
//      GeoIP 同盘硬链接；批准核心可启动 / 停止；
//   2) 停止竞态：IPC 线程阻塞在 ConnectNamedPipe / ReadFile 时 RequestStop 能在 3 秒内让 Run() 退出。
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "core_manager.h"
#include "ipc_server.h"
#include "svc_common.h"

using namespace cvssvc;

static int g_pass = 0, g_fail = 0;
static void Check(bool ok, const char* name, const std::wstring& detail = L"") {
    if (ok) {
        ++g_pass;
        printf("PASS %s\n", name);
    } else {
        ++g_fail;
        printf("FAIL %s %s\n", name, WideToUtf8(detail).c_str());
    }
}

static std::wstring Join(const std::wstring& a, const wchar_t* b) { return a + L"\\" + b; }

static bool WriteText(const std::wstring& path, const char* s) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    const BOOL ok = WriteFile(h, s, (DWORD)strlen(s), &wr, nullptr);
    CloseHandle(h);
    return ok && wr == strlen(s);
}

static bool SameFile(const std::wstring& a, const std::wstring& b) {
    HANDLE ha = CreateFileW(a.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE hb = CreateFileW(b.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    BY_HANDLE_FILE_INFORMATION ia{}, ib{};
    bool same = false;
    if (ha != INVALID_HANDLE_VALUE && hb != INVALID_HANDLE_VALUE && GetFileInformationByHandle(ha, &ia) &&
        GetFileInformationByHandle(hb, &ib)) {
        same = ia.dwVolumeSerialNumber == ib.dwVolumeSerialNumber && ia.nFileIndexHigh == ib.nFileIndexHigh &&
               ia.nFileIndexLow == ib.nFileIndexLow;
    }
    if (ha != INVALID_HANDLE_VALUE) CloseHandle(ha);
    if (hb != INVALID_HANDLE_VALUE) CloseHandle(hb);
    return same;
}

static std::wstring ReadText(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return L"";
    std::string s;
    char buf[4096];
    DWORD rd = 0;
    while (ReadFile(h, buf, sizeof(buf), &rd, nullptr) && rd > 0) s.append(buf, rd);
    CloseHandle(h);
    return Utf8ToWide(s);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) {
        printf("usage: svc_security_test.exe <verge-mihomo.exe> <sandbox dir>\n");
        return 2;
    }
    const std::wstring core = argv[1];
    const std::wstring root = argv[2];
    if (DirExistsW(root)) RemoveDirTree(root);
    EnsureDirW(root);
    const std::wstring pdir = Join(root, L"protected");
    const std::wstring srcData = Join(root, L"data");
    EnsureDirW(srcData);
    const std::wstring cfg = Join(root, L"config.yaml");
    const char* cfgText =
        "mixed-port: 17899\n"
        "external-controller: 127.0.0.1:19099\n"
        "secret: test-secret\n"
        "mode: rule\n"
        "log-level: info\n"
        "allow-lan: false\n"
        "rules:\n"
        "  - MATCH,DIRECT\n";
    WriteText(cfg, cfgText);
    // GeoIP 源文件（小假数据，只验证硬链接）
    const std::wstring geoSrc = Join(srcData, L"Country.mmdb");
    WriteText(geoSrc, "fake-geo-data-0123456789");

    std::wstring sha, herr;
    const bool haveSha = Sha256OfFile(core, sha, herr);
    Check(haveSha && sha.size() == 64, "sha256 of core", herr);

    // 假核心：名字像 mihomo 但内容不是（用 verge-svc.exe 改名）
    const std::wstring fake = Join(root, L"mihomo_fake.exe");
    const std::wstring svcExe = Join(root, L"svc_copy.exe");
    {
        // 用沙箱外传入的 svc 路径：argv[3] 可选；没有就用 core 自身复制后改名不行（哈希一致），改用截断文件
        if (argc >= 4) {
            CopyFileW(argv[3], svcExe.c_str(), FALSE);
            CopyFileW(svcExe.c_str(), fake.c_str(), FALSE);
        } else {
            WriteText(fake, "not a core");
        }
    }

    // ---- 1) 严格 stage ----
    {
        CoreManager mgr;
        mgr.SetConsoleMode(true);
        mgr.SetStrictTest(pdir, sha);
        std::wstring err;
        const bool okFake = mgr.Stage(fake, srcData, cfg, err);
        Check(!okFake && err.find(L"hash mismatch") != std::wstring::npos, "strict stage rejects core with wrong hash", err);

        err.clear();
        const bool ok = mgr.Stage(core, srcData, cfg, err);
        Check(ok, "strict stage accepts approved core", err);
        Check(FileExistsW(Join(pdir, L"runtime.yaml")), "runtime.yaml copied to protected dir");
        Check(ReadText(Join(pdir, L"runtime.yaml")) == Utf8ToWide(cfgText), "runtime.yaml content matches");
        const CoreStatus st = mgr.GetStatus();
        Check(st.staged && st.data_dir == Join(pdir, L"data"), "data dir is protected data dir", st.data_dir);
        Check(SameFile(geoSrc, Join(pdir, L"data\\Country.mmdb")), "geo file hardlinked into protected data dir");

        // 被拒绝的 stage 不能改变已 stage 的状态；再测未批准（空哈希）
        CoreManager mgr2;
        mgr2.SetConsoleMode(true);
        mgr2.SetStrictTest(pdir, L"");
        err.clear();
        const bool okNo = mgr2.Stage(core, srcData, cfg, err);
        Check(!okNo && err.find(L"not approved") != std::wstring::npos, "strict stage rejects when no approved hash", err);

        // 启动 / 停止批准过的核心
        DWORD pid = 0;
        err.clear();
        const bool started = mgr.Start(false, err, pid);
        Check(started && pid > 0, "start approved core", err);
        if (started) {
            Sleep(1200);
            std::wstring serr;
            mgr.Stop(serr);
            Check(!mgr.GetStatus().running, "stop approved core");
        }
    }

    // ---- 2) 停止竞态 ----
    {
        CoreManager mgr;
        mgr.SetConsoleMode(true);
        IpcServer srv(mgr, true);
        std::wstring err;
        Check(srv.Init(err), "ipc init (stop test 1)", err);
        std::thread t([&srv] { srv.Run(); });
        Sleep(400);  // 线程阻塞在 ConnectNamedPipe
        srv.RequestStop();
        const DWORD w = WaitForSingleObject(t.native_handle(), 3000);
        t.join();
        Check(w == WAIT_OBJECT_0, "stop while waiting for pipe connection (<=3s)");
    }
    {
        CoreManager mgr;
        mgr.SetConsoleMode(true);
        IpcServer srv(mgr, true);
        std::wstring err;
        Check(srv.Init(err), "ipc init (stop test 2)", err);
        std::thread t([&srv] { srv.Run(); });
        Sleep(400);
        HANDLE c = CreateFileW(kPipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        Check(c != INVALID_HANDLE_VALUE, "pipe client connect");
        if (c != INVALID_HANDLE_VALUE) {
            DWORD wr = 0;
            const char partial[2] = {0x10, 0x00};
            WriteFile(c, partial, 2, &wr, nullptr);  // 只发半个长度头 → 服务线程阻塞在 ReadFile
            Sleep(400);
            srv.RequestStop();
            const DWORD w = WaitForSingleObject(t.native_handle(), 3000);
            t.join();
            CloseHandle(c);
            Check(w == WAIT_OBJECT_0, "stop while blocked in pipe read (<=3s)");
        } else {
            srv.RequestStop();
            t.join();
        }
    }

    printf("SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
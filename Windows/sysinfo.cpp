#include "app.h"
#include <psapi.h>
#include <tlhelp32.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <winioctl.h>
#include <map>
#include <algorithm>

static std::wstring g_cpuName, g_gpuName, g_ramName, g_diskName;

static std::wstring RegStr(HKEY root, const wchar_t* sub, const wchar_t* name) {
    wchar_t buf[512] = L"";
    DWORD sz = sizeof(buf);
    if (RegGetValueW(root, sub, name, RRF_RT_REG_SZ, nullptr, buf, &sz) == ERROR_SUCCESS)
        return buf;
    return L"";
}

static std::wstring Trim(std::wstring v) {
    size_t a = v.find_first_not_of(L" \t");
    size_t b = v.find_last_not_of(L" \t");
    return (a == std::wstring::npos) ? L"" : v.substr(a, b - a + 1);
}

static std::wstring DiskModel() {
    HANDLE h = CreateFileW(L"\\\\.\\PhysicalDrive0", 0,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return L"";
    STORAGE_PROPERTY_QUERY q{};
    q.PropertyId = StorageDeviceProperty;
    q.QueryType = PropertyStandardQuery;
    BYTE buf[1024]{};
    DWORD ret = 0;
    std::wstring out;
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q),
                        buf, sizeof(buf), &ret, nullptr)) {
        auto* d = (STORAGE_DEVICE_DESCRIPTOR*)buf;
        std::string s;
        if (d->VendorIdOffset && d->VendorIdOffset < ret) s += (char*)buf + d->VendorIdOffset;
        if (d->ProductIdOffset && d->ProductIdOffset < ret) {
            if (!s.empty()) s += " ";
            s += (char*)buf + d->ProductIdOffset;
        }
        wchar_t w[512];
        MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, w, 512);
        out = Trim(w);
    }
    CloseHandle(h);
    return out;
}

void SysInfoInit() {
    g_cpuName = Trim(RegStr(HKEY_LOCAL_MACHINE,
        L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString"));
    if (g_cpuName.empty()) {
        SYSTEM_INFO si; GetNativeSystemInfo(&si);
        wchar_t b[64]; swprintf(b, 64, L"%u cores", si.dwNumberOfProcessors);
        g_cpuName = b;
    } else {
        SYSTEM_INFO si; GetNativeSystemInfo(&si);
        wchar_t b[64]; swprintf(b, 64, L"  (%u threads)", si.dwNumberOfProcessors);
        g_cpuName += b;
    }

    DISPLAY_DEVICEW dd{}; dd.cb = sizeof(dd);
    if (EnumDisplayDevicesW(nullptr, 0, &dd, 0)) g_gpuName = dd.DeviceString;
    if (g_gpuName.empty()) g_gpuName = L"Unknown adapter";

    MEMORYSTATUSEX ms; ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        double gb = (double)ms.ullTotalPhys / (1024.0 * 1024.0 * 1024.0);
        double usedGb = (double)(ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0);
        wchar_t b[96]; swprintf(b, 96, L"%.1f GB installed  ·  %.1f GB in use", gb, usedGb);
        g_ramName = b;
    }

    g_diskName = DiskModel();
    if (g_diskName.empty()) g_diskName = L"System drive";
}

const wchar_t* HwName(int stat) {
    switch (stat) {
    case ST_CPU:     return g_cpuName.c_str();
    case ST_GPU:     return g_gpuName.c_str();
    case ST_MEM:     return g_ramName.c_str();
    case ST_STORAGE: return g_diskName.c_str();
    }
    return L"";
}

void SysInfoRefreshRam() {
    MEMORYSTATUSEX ms; ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) return;
    double gb = (double)ms.ullTotalPhys / (1024.0 * 1024.0 * 1024.0);
    double usedGb = (double)(ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0);
    wchar_t b[96]; swprintf(b, 96, L"%.1f GB installed  ·  %.1f GB in use", gb, usedGb);
    g_ramName = b;
}

struct ProcPrev {
    ULONGLONG cpuTime = 0;
    ULONGLONG ioBytes = 0;
};
static std::map<DWORD, ProcPrev> g_prev;
static ULONGLONG g_prevTick = 0;
static std::vector<ProcRow> g_rows[ST_COUNT];
static std::vector<TaskRow> g_tasks;
static int g_appCount = 0, g_bgCount = 0;

static std::map<DWORD, bool> g_appPids;
static BOOL CALLBACK EnumWndCb(HWND hw, LPARAM) {
    if (!IsWindowVisible(hw)) return TRUE;
    if (GetWindow(hw, GW_OWNER) != nullptr) return TRUE;
    LONG_PTR ex = GetWindowLongPtrW(hw, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return TRUE;
    if (GetWindowTextLengthW(hw) == 0) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hw, &pid);
    if (pid) g_appPids[pid] = true;
    return TRUE;
}

static PDH_HQUERY   g_gq = nullptr;
static PDH_HCOUNTER g_gc = nullptr;
static bool         g_gqReady = false;

static void GpuPerProcInit() {
    if (g_gqReady) return;
    if (PdhOpenQueryW(nullptr, 0, &g_gq) != ERROR_SUCCESS) return;
    if (PdhAddEnglishCounterW(g_gq, L"\\GPU Engine(*)\\Utilization Percentage",
                              0, &g_gc) != ERROR_SUCCESS) {
        PdhCloseQuery(g_gq); g_gq = nullptr; return;
    }
    PdhCollectQueryData(g_gq);
    g_gqReady = true;
}

static void GpuPerProc(std::map<DWORD, double>& out) {
    GpuPerProcInit();
    if (!g_gqReady) return;
    if (PdhCollectQueryData(g_gq) != ERROR_SUCCESS) return;
    DWORD sz = 0, cnt = 0;
    if (PdhGetFormattedCounterArrayW(g_gc, PDH_FMT_DOUBLE, &sz, &cnt, nullptr) != PDH_MORE_DATA)
        return;
    std::vector<BYTE> buf(sz);
    auto items = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
    if (PdhGetFormattedCounterArrayW(g_gc, PDH_FMT_DOUBLE, &sz, &cnt, items) != ERROR_SUCCESS)
        return;
    std::map<std::pair<DWORD, std::wstring>, double> engines;
    for (DWORD i = 0; i < cnt; ++i) {
        const wchar_t* n = items[i].szName;
        if (!n || wcsncmp(n, L"pid_", 4) != 0) continue;
        DWORD pid = (DWORD)wcstoul(n + 4, nullptr, 10);
        double v = items[i].FmtValue.doubleValue;
        DWORD status = items[i].FmtValue.CStatus;
        const wchar_t* engine = wcsstr(n, L"luid_");
        if (!engine || (status != PDH_CSTATUS_VALID_DATA && status != PDH_CSTATUS_NEW_DATA)) continue;
        double& busy = engines[{pid, engine}];
        busy += v;
        out[pid] = std::min(100.0, std::max(out[pid], busy));
    }
}

void SysInfoSampleProcesses() {
    ULONGLONG now = GetTickCount64();
    double elapsed = (g_prevTick == 0) ? 0 : (double)(now - g_prevTick) / 1000.0;
    g_prevTick = now;

    SYSTEM_INFO si; GetNativeSystemInfo(&si);
    int cores = (int)si.dwNumberOfProcessors;
    if (cores < 1) cores = 1;

    std::map<DWORD, double> gpu;
    GpuPerProc(gpu);

    std::vector<ProcRow> cpuRows, memRows, ioRows, gpuRows;
    std::map<DWORD, ProcPrev> cur;
    g_appPids.clear();
    EnumWindows(EnumWndCb, 0);
    std::vector<TaskRow> tasks;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID == 0) continue;
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (!h) continue;

            FILETIME ct, et, kt, ut;
            ULONGLONG cpuTime = 0;
            if (GetProcessTimes(h, &ct, &et, &kt, &ut)) {
                cpuTime = (((ULONGLONG)kt.dwHighDateTime << 32) | kt.dwLowDateTime)
                        + (((ULONGLONG)ut.dwHighDateTime << 32) | ut.dwLowDateTime);
            }
            IO_COUNTERS io{};
            ULONGLONG ioBytes = 0;
            if (GetProcessIoCounters(h, &io)) ioBytes = io.ReadTransferCount + io.WriteTransferCount;

            PROCESS_MEMORY_COUNTERS pmc{}; pmc.cb = sizeof(pmc);
            SIZE_T ws = 0;
            if (GetProcessMemoryInfo(h, &pmc, sizeof(pmc))) ws = pmc.WorkingSetSize;

            cur[pe.th32ProcessID] = { cpuTime, ioBytes };

            auto it = g_prev.find(pe.th32ProcessID);
            if (it != g_prev.end() && elapsed > 0.05) {
                double dCpu = (double)(cpuTime - it->second.cpuTime) / 10000000.0;
                double pct = dCpu / (elapsed * cores) * 100.0;
                if (cpuTime >= it->second.cpuTime && pct > 0.05) cpuRows.push_back({ pe.szExeFile, pct });
                double dIo = (double)(ioBytes - it->second.ioBytes) / elapsed;
                if (ioBytes >= it->second.ioBytes && dIo > 1024) ioRows.push_back({ pe.szExeFile, dIo });
            }
            if (ws > 0) memRows.push_back({ pe.szExeFile, (double)ws });
            auto g = gpu.find(pe.th32ProcessID);
            if (g != gpu.end() && g->second > 0.05)
                gpuRows.push_back({ pe.szExeFile, g->second });

            {
                TaskRow t;
                t.name = pe.szExeFile;
                t.memBytes = (double)ws;
                t.isApp = g_appPids.count(pe.th32ProcessID) > 0;
                auto pv = g_prev.find(pe.th32ProcessID);
                if (pv != g_prev.end() && cpuTime >= pv->second.cpuTime && elapsed > 0.05)
                    t.cpu = (double)(cpuTime - pv->second.cpuTime) / 10000000.0
                            / (elapsed * cores) * 100.0;
                tasks.push_back(t);
            }

            CloseHandle(h);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    g_prev.swap(cur);

    auto top = [](std::vector<ProcRow>& v) {
        std::sort(v.begin(), v.end(),
                  [](const ProcRow& a, const ProcRow& b) { return a.value > b.value; });
        if (v.size() > 3) v.resize(3);
    };
    top(cpuRows); top(memRows); top(ioRows); top(gpuRows);

    g_rows[ST_CPU] = cpuRows;
    g_rows[ST_MEM] = memRows;
    g_rows[ST_STORAGE] = ioRows;
    g_rows[ST_GPU] = gpuRows;

    std::sort(tasks.begin(), tasks.end(), [](const TaskRow& a, const TaskRow& b) {
        if (a.isApp != b.isApp) return a.isApp;
        if (a.cpu != b.cpu) return a.cpu > b.cpu;
        return a.memBytes > b.memBytes;
    });
    g_appCount = 0; g_bgCount = 0;
    for (const TaskRow& t : tasks) (t.isApp ? g_appCount : g_bgCount)++;
    g_tasks.swap(tasks);

    SysInfoRefreshRam();
}

const std::vector<ProcRow>& TopProcesses(int stat) {
    static std::vector<ProcRow> empty;
    if (stat < 0 || stat >= ST_COUNT) return empty;
    return g_rows[stat];
}

const std::vector<TaskRow>& TaskList() { return g_tasks; }
int TaskCountApps() { return g_appCount; }
int TaskCountBackground() { return g_bgCount; }

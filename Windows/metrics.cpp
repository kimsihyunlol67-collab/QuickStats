#include "app.h"
#include <iphlpapi.h>
#include <icmpapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <process.h>
#include <algorithm>
#include <map>
#include <cwctype>

#pragma comment(lib, "iphlpapi.lib")

static ULONGLONG g_lastIdle = 0, g_lastKernel = 0, g_lastUser = 0;
static ULONGLONG FtToU(const FILETIME& f) {
    return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime;
}
static int SampleCpu() {
    FILETIME idle, kern, user;
    if (!GetSystemTimes(&idle, &kern, &user)) return 0;
    ULONGLONG i = FtToU(idle), k = FtToU(kern), u = FtToU(user);
    ULONGLONG di = i - g_lastIdle, dk = k - g_lastKernel, du = u - g_lastUser;
    g_lastIdle = i; g_lastKernel = k; g_lastUser = u;
    ULONGLONG total = dk + du;
    if (total == 0) return 0;
    double busy = (double)(total - di) / (double)total;
    if (busy < 0) busy = 0; if (busy > 1) busy = 1;
    return (int)(busy * 100.0 + 0.5);
}

static PDH_HQUERY   g_gpuQuery = nullptr;
static PDH_HCOUNTER g_gpuCounter = nullptr;
static bool         g_gpuReady = false;
static int          g_gpuPct = 0;

static void GpuInit() {
    if (PdhOpenQueryW(nullptr, 0, &g_gpuQuery) != ERROR_SUCCESS) return;
    if (PdhAddEnglishCounterW(g_gpuQuery,
            L"\\GPU Engine(*)\\Utilization Percentage",
            0, &g_gpuCounter) != ERROR_SUCCESS) {
        PdhCloseQuery(g_gpuQuery); g_gpuQuery = nullptr; return;
    }
    PdhCollectQueryData(g_gpuQuery);
    g_gpuReady = true;
}

static void SampleGpu() {
    if (!g_gpuReady) return;
    if (PdhCollectQueryData(g_gpuQuery) != ERROR_SUCCESS) return;
    DWORD bufSize = 0, itemCount = 0;
    PDH_STATUS st = PdhGetFormattedCounterArrayW(g_gpuCounter, PDH_FMT_DOUBLE,
                                                 &bufSize, &itemCount, nullptr);
    if (st != PDH_MORE_DATA || bufSize == 0) return;
    std::vector<BYTE> buf(bufSize);
    auto items = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
    if (PdhGetFormattedCounterArrayW(g_gpuCounter, PDH_FMT_DOUBLE,
                                     &bufSize, &itemCount, items) != ERROR_SUCCESS) return;
    // Combine processes on the same physical engine, then use the busiest engine.
    std::map<std::wstring, double> engines;
    double sum = 0;
    for (DWORD i = 0; i < itemCount; ++i) {
        const auto& item = items[i];
        if (!item.szName || (item.FmtValue.CStatus != PDH_CSTATUS_VALID_DATA &&
                             item.FmtValue.CStatus != PDH_CSTATUS_NEW_DATA)) continue;
        const wchar_t* engine = wcsstr(item.szName, L"luid_");
        if (!engine) continue;
        double& busy = engines[engine];
        busy += item.FmtValue.doubleValue;
        sum = std::max(sum, busy);
    }
    if (sum > 100) sum = 100;
    g_gpuPct = (int)(sum + 0.5);
}

static void GpuShutdown() {
    if (g_gpuQuery) { PdhCloseQuery(g_gpuQuery); g_gpuQuery = nullptr; }
    g_gpuReady = false;
}

static int SampleMem() {
    MEMORYSTATUSEX ms; ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) return 0;
    return (int)ms.dwMemoryLoad;
}

static double SampleStorageFreeGb() {
    wchar_t win[MAX_PATH] = L"C:\\";
    GetWindowsDirectoryW(win, MAX_PATH);
    win[3] = 0;
    ULARGE_INTEGER avail{}, total{}, freeb{};
    if (!GetDiskFreeSpaceExW(win, &avail, &total, &freeb)) return 0;
    return (double)avail.QuadPart / (1024.0 * 1024.0 * 1024.0);
}

static ULONGLONG g_lastOctets = 0, g_lastIn = 0, g_lastOut = 0;
static ULONGLONG g_lastNetTick = 0;
static double    g_netBps = 0;
double g_netUpBps = 0, g_netDownBps = 0;

static void SplitOctets(ULONGLONG* inOct, ULONGLONG* outOct) {
    *inOct = 0; *outOct = 0;
    PMIB_IF_TABLE2 tbl = nullptr;
    if (GetIfTable2(&tbl) != NO_ERROR || !tbl) return;
    for (ULONG i = 0; i < tbl->NumEntries; ++i) {
        const MIB_IF_ROW2& r = tbl->Table[i];
        if (r.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if (r.OperStatus != IfOperStatusUp) continue;
        if (r.InterfaceAndOperStatusFlags.FilterInterface) continue;
        *inOct += r.InOctets;
        *outOct += r.OutOctets;
    }
    FreeMibTable(tbl);
}

static void SampleNet() {
    ULONGLONG now = GetTickCount64();
    ULONGLONG in = 0, out = 0;
    SplitOctets(&in, &out);
    ULONGLONG oct = in + out;
    if (g_lastNetTick != 0 && now > g_lastNetTick) {
        double dt = (double)(now - g_lastNetTick) / 1000.0;
        if (in >= g_lastIn && out >= g_lastOut && dt > 0.05) {
            g_netBps = (double)(oct - g_lastOctets) / dt;
            g_netDownBps = (double)(in - g_lastIn) / dt;
            g_netUpBps = (double)(out - g_lastOut) / dt;
        } else {
            g_netBps = g_netUpBps = g_netDownBps = 0;
        }
    }
    g_lastOctets = oct; g_lastIn = in; g_lastOut = out;
    g_lastNetTick = now;
}

std::wstring FormatNetSpeed(double bytesPerSec, bool useBits) {
    double v = bytesPerSec < 0 ? 0 : bytesPerSec;
    wchar_t buf[64];
    if (useBits) {
        double bits = v * 8.0;
        if (bits >= 999950.0)      swprintf(buf, 64, L"%.1f Mbps", bits / 1000000.0);
        else if (bits >= 999.95)   swprintf(buf, 64, L"%.1f Kbps", bits / 1000.0);
        else                       swprintf(buf, 64, L"%.0f bps", bits);
    } else {
        if (v >= 1024.0 * 1023.95) swprintf(buf, 64, L"%.1f MB/s", v / (1024.0 * 1024.0));
        else if (v >= 1023.5)      swprintf(buf, 64, L"%.1f KB/s", v / 1024.0);
        else                       swprintf(buf, 64, L"%.0f B/s", v);
    }
    return buf;
}

static DWORD RefreshRateHz() {
    POINT pos = g_set.locked ? POINT{0, 0} : POINT{g_set.customX, g_set.customY};
    HMONITOR monitor = MonitorFromPoint(pos, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (!GetMonitorInfoW(monitor, &info) ||
        !EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) ||
        mode.dmDisplayFrequency <= 1) return 0;
    return mode.dmDisplayFrequency;
}

static volatile LONG  g_pingMs = -1;
static volatile LONG  g_pingTarget = -1;
static volatile LONG  g_pingStop = 0;
static HANDLE g_pingThread = nullptr;

static unsigned __stdcall PingThread(void*) {
    HANDLE h = IcmpCreateFile();
    if (h == INVALID_HANDLE_VALUE) return 0;
    char sendData[32] = { 0 };
    const DWORD replySize = sizeof(ICMP_ECHO_REPLY) + sizeof(sendData) + 8;
    std::vector<char> reply(replySize);
    while (!InterlockedCompareExchange(&g_pingStop, 0, 0)) {
        LONG target = InterlockedCompareExchange(&g_pingTarget, 0, 0);
        if (target < 0) { Sleep(100); continue; }
        const wchar_t* hostW = kPingHosts[target & 3];
        char host[64]; WideCharToMultiByte(CP_ACP, 0, hostW, -1, host, 64, nullptr, nullptr);
        IN_ADDR addr; addr.S_un.S_addr = inet_addr(host);
        DWORD n = IcmpSendEcho(h, addr.S_un.S_addr, sendData, sizeof(sendData),
                               nullptr, reply.data(), replySize, 1000);
        if (target != InterlockedCompareExchange(&g_pingTarget, 0, 0)) continue;
        if (n > 0 && ((PICMP_ECHO_REPLY)reply.data())->Status == IP_SUCCESS) {
            PICMP_ECHO_REPLY r = (PICMP_ECHO_REPLY)reply.data();
            InterlockedExchange(&g_pingMs, (LONG)r->RoundTripTime);
        } else {
            InterlockedExchange(&g_pingMs, -1);
        }
        for (int i = 0; i < 10 && !InterlockedCompareExchange(&g_pingStop, 0, 0); ++i)
            Sleep(100);
    }
    IcmpCloseHandle(h);
    return 0;
}

void MetricsInit() {
    SampleCpu(); SampleNet(); GpuInit();
    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
}

void UpdatePing(bool enabled) {
    LONG target = enabled && g_set.vis[ST_PING] ? g_set.pingHostIdx : -1;
    if (InterlockedExchange(&g_pingTarget, target) != target) {
        InterlockedExchange(&g_pingMs, -1);
        g_hist[ST_PING] = Hist{};
    }
    if (target >= 0 && !g_pingThread)
        g_pingThread = (HANDLE)_beginthreadex(nullptr, 0, PingThread, nullptr, 0, nullptr);
}

void MetricsShutdown() {
    InterlockedExchange(&g_pingStop, 1);
    if (g_pingThread) { WaitForSingleObject(g_pingThread, 2000); CloseHandle(g_pingThread); }
    GpuShutdown();
    WSACleanup();
}

void MetricsSample(StatSnapshot* out) {
    static ULONGLONG lastSlow = 0;
    ULONGLONG now = GetTickCount64();
    static int cpu = 0, mem = 0;
    static double stor = 0;
    if (now - lastSlow >= 400 || lastSlow == 0) {
        cpu = SampleCpu();
        SampleGpu();
        mem = SampleMem();
        SampleNet();
        stor = SampleStorageFreeGb();
        lastSlow = now;
    }
    out->refreshHz = RefreshRateHz();
    out->pingMs = InterlockedCompareExchange(&g_pingMs, 0, 0);
    out->netBytesPerSec = g_netBps;
    out->cpuPct         = cpu;
    out->gpuPct         = g_gpuPct;
    out->memPct         = mem;
    out->storageFreeGb  = stor;
}


typedef DWORD (WINAPI *PFN_EnumDTZ)(const DWORD, PDYNAMIC_TIME_ZONE_INFORMATION);
typedef BOOL  (WINAPI *PFN_TzLocalEx)(const DYNAMIC_TIME_ZONE_INFORMATION*,
                                      const SYSTEMTIME*, LPSYSTEMTIME);
static PFN_EnumDTZ   pEnumDTZ = nullptr;
static PFN_TzLocalEx pTzLocalEx = nullptr;
static bool          g_tzApiInit = false;

static void TzApiInit() {
    if (g_tzApiInit) return;
    g_tzApiInit = true;
    HMODULE k = GetModuleHandleW(L"kernel32.dll");
    if (!k) return;
    pEnumDTZ   = (PFN_EnumDTZ)  GetProcAddress(k, "EnumDynamicTimeZoneInformation");
    pTzLocalEx = (PFN_TzLocalEx)GetProcAddress(k, "SystemTimeToTzSpecificLocalTimeEx");
}

static std::vector<TzItem> g_tz;

static std::wstring Lower(std::wstring v) {
    for (auto& c : v) c = (wchar_t)towlower(c);
    return v;
}

const std::vector<TzItem>& TzList() {
    if (!g_tz.empty()) return g_tz;

    TzItem def;
    def.key = L"";
    def.label = (g_set.lang == 1) ? L"시스템 기본값" : L"Device default";
    def.search = L"default system 기본";
    g_tz.push_back(def);

    TzApiInit();
    if (!pEnumDTZ || !pTzLocalEx) return g_tz;

    DYNAMIC_TIME_ZONE_INFORMATION dtzi{};
    for (DWORD i = 0; ; ++i) {
        DWORD r = pEnumDTZ(i, &dtzi);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS) continue;

        SYSTEMTIME utc; GetSystemTime(&utc);
        TIME_ZONE_INFORMATION tzi{};
        BOOL dst = FALSE;
        int bias = dtzi.Bias + dtzi.StandardBias;
        if (GetTimeZoneInformationForYear(utc.wYear, &dtzi, &tzi)) {
            SYSTEMTIME loc{};
            if (pTzLocalEx(&dtzi, &utc, &loc)) {
                FILETIME fu, fl;
                SystemTimeToFileTime(&utc, &fu);
                SystemTimeToFileTime(&loc, &fl);
                LONGLONG du = ((LONGLONG)fu.dwHighDateTime << 32) | fu.dwLowDateTime;
                LONGLONG dl = ((LONGLONG)fl.dwHighDateTime << 32) | fl.dwLowDateTime;
                bias = -(int)((dl - du) / 600000000LL);
            }
        }
        (void)dst;
        int offMin = -bias;
        int a = offMin < 0 ? -offMin : offMin;
        wchar_t off[32];
        swprintf(off, 32, L"UTC%lc%02d:%02d", offMin < 0 ? L'-' : L'+', a / 60, a % 60);

        TzItem it;
        it.key = dtzi.TimeZoneKeyName;
        it.offsetMin = offMin;
        it.label = std::wstring(dtzi.StandardName[0] ? dtzi.StandardName : dtzi.TimeZoneKeyName)
                 + L" (" + off + L")";
        it.search = Lower(it.label + L" " + it.key);
        g_tz.push_back(it);
    }
    std::sort(g_tz.begin() + 1, g_tz.end(), [](const TzItem& a, const TzItem& b) {
        if (a.offsetMin != b.offsetMin) return a.offsetMin < b.offsetMin;
        return a.label < b.label;
    });
    return g_tz;
}

void TzNow(SYSTEMTIME* out) {
    TzApiInit();
    if (!g_set.tzKey[0] || !pEnumDTZ || !pTzLocalEx) { GetLocalTime(out); return; }
    static DYNAMIC_TIME_ZONE_INFORMATION dtzi{};
    if (wcscmp(dtzi.TimeZoneKeyName, g_set.tzKey) == 0) {
        SYSTEMTIME utc; GetSystemTime(&utc);
        if (pTzLocalEx(&dtzi, &utc, out)) return;
    }
    for (DWORD i = 0; ; ++i) {
        DWORD r = pEnumDTZ(i, &dtzi);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS) continue;
        if (wcscmp(dtzi.TimeZoneKeyName, g_set.tzKey) == 0) {
            SYSTEMTIME utc; GetSystemTime(&utc);
            if (pTzLocalEx(&dtzi, &utc, out)) {
                out->wMilliseconds = utc.wMilliseconds;
                return;
            }
            break;
        }
    }
    GetLocalTime(out);
}

const wchar_t* TzCurrentLabel() {
    const auto& list = TzList();
    for (const auto& t : list)
        if (t.key == g_set.tzKey) return t.label.c_str();
    return list[0].label.c_str();
}

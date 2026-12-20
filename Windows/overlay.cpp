#include "app.h"
#include <algorithm>
#include <utility>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

static HINSTANCE g_inst = nullptr;
static const wchar_t* kOvClass = L"QuickStatsOverlay";
static const wchar_t* kHitClass = L"QuickStatsHit";

enum HitKind { HIT_BAR = 0, HIT_PROC = 1 };
static HWND g_hitWin[2] = { nullptr, nullptr };


const ARGB kRainbowColors[9] = {
    0xFFFF8AD4, 0xFFFFC46B, 0xFFFFF3A0, 0xFFFFFFFF, 0xFFAFFFC7,
    0xFFA8F0FF, 0xFFAFC0FF, 0xFFE0B3FF, 0xFFFF8AD4
};
static const float kFlowWidthDp = 500.f;
static const ULONGLONG kFlowPeriodMs = 3000;

FlowCfg FlowOf(int which) {
    switch (which) {
    case FLOW_TIME:  return { &g_set.tRainbow, &g_set.tGradient, &g_set.tGradCount, g_set.tGradColor, g_set.tGradPos };
    case FLOW_INPUT: return { &g_set.iRainbow, &g_set.iGradient, &g_set.iGradCount, g_set.iGradColor, g_set.iGradPos };
    default:         return { &g_set.rainbow,  &g_set.gradient,  &g_set.gradCount,  g_set.gradColor,  g_set.gradPos };
    }
}

bool FlowEnabled(int which) {
    FlowCfg f = FlowOf(which);
    return *f.rainbow || *f.gradient;
}

static void BuildLoop(int which, std::vector<Color>& cols, std::vector<REAL>& pos, int alpha) {
    FlowCfg f = FlowOf(which);

    if (*f.rainbow) {
        for (int i = 0; i < 9; ++i) {
            cols.push_back(Color(WithA(kRainbowColors[i], alpha)));
            pos.push_back(i / 8.f);
        }
        return;
    }

    int n = *f.count;
    const ARGB* c = f.colors;
    const float* p = f.pos;

    std::vector<std::pair<float, ARGB>> stops;
    for (int i = 0; i < n; ++i) {
        float pp = p[i];
        if (pp < 0) pp = 0; if (pp > 1) pp = 1;
        stops.push_back({ pp, c[i] });
    }
    if (stops.empty()) stops.push_back({ 0.f, 0xFFFFFFFF });
    std::sort(stops.begin(), stops.end(),
              [](const std::pair<float,ARGB>& a, const std::pair<float,ARGB>& b) {
                  return a.first < b.first; });

    const float edge = 0.85f;
    float minP = stops.front().first, maxP = stops.back().first;
    float span = maxP - minP;

    float last = -1.f;
    for (auto& st : stops) {
        float norm = (span <= 0.f) ? 0.f : (st.first - minP) / span;
        float pp = norm * edge;
        if (pp <= last) pp = last + 0.0005f;
        last = pp;
        cols.push_back(Color(WithA(st.second, alpha)));
        pos.push_back(pp);
    }
    cols.push_back(Color(WithA(stops.front().second, alpha)));
    pos.push_back(1.f);
    pos.front() = 0.f;
}

Brush* MakeFlowBrush(int which, int alpha, float widthPx) {
    float gw = widthPx > 1.f ? widthPx : dpf(kFlowWidthDp);
    std::vector<Color> cols; std::vector<REAL> pos;
    BuildLoop(which, cols, pos, alpha);
    auto* b = new LinearGradientBrush(PointF(0.f, 0.f), PointF(gw, 0.f),
                                      cols.front(), cols.back());
    b->SetWrapMode(WrapModeTile);
    b->SetInterpolationColors(cols.data(), pos.data(), (INT)cols.size());
    float phase = (float)(GetTickCount64() % kFlowPeriodMs) / (float)kFlowPeriodMs * gw;
    b->TranslateTransform(-phase, 0.f);
    return b;
}

void DrawGradientBar(Graphics& g, RectF r, const ARGB* colors, const float* p, int n) {
    if (n <= 0) return;
    std::vector<std::pair<float, ARGB>> stops;
    for (int i = 0; i < n; ++i) stops.push_back({ p[i], colors[i] });
    std::sort(stops.begin(), stops.end(),
              [](const std::pair<float,ARGB>& a, const std::pair<float,ARGB>& b) {
                  return a.first < b.first; });
    if (stops.front().first > 0.f) stops.insert(stops.begin(), { 0.f, stops.front().second });
    if (stops.back().first < 1.f) stops.push_back({ 1.f, stops.back().second });

    std::vector<Color> cols; std::vector<REAL> ps;
    float last = -1.f;
    for (auto& st : stops) {
        float pp = st.first;
        if (pp <= last) pp = last + 0.0005f;
        if (pp > 1.f) pp = 1.f;
        last = pp;
        cols.push_back(Color(st.second));
        ps.push_back(pp);
    }
    ps.front() = 0.f; ps.back() = 1.f;
    LinearGradientBrush b(PointF(r.X - 0.5f, r.Y), PointF(r.GetRight(), r.Y),
                          cols.front(), cols.back());
    b.SetInterpolationColors(cols.data(), ps.data(), (INT)cols.size());
    GraphicsPath path;
    float rad = dpf(8.f), d = rad * 2;
    path.AddArc(r.X, r.Y, d, d, 180, 90);
    path.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    path.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    path.CloseFigure();
    g.FillPath(&b, &path);
}

static const char* kStatKeys[ST_COUNT] =
    { "lbl_hz", "lbl_ping", "lbl_net", "lbl_cpu", "lbl_gpu", "lbl_mem", "lbl_storage" };

static StatSnapshot g_snap;
Hist g_hist[ST_COUNT];

static void PushHistory(const StatSnapshot& s) {
    if (s.refreshHz) g_hist[ST_HZ].add((float)s.refreshHz);
    if (s.pingMs >= 0) g_hist[ST_PING].add((float)s.pingMs);
    g_hist[ST_NET].add((float)s.netBytesPerSec);
    g_hist[ST_CPU].add((float)s.cpuPct);
    g_hist[ST_GPU].add((float)s.gpuPct);
    g_hist[ST_MEM].add((float)s.memPct);
    g_hist[ST_STORAGE].add((float)s.storageFreeGb);
}

static std::wstring StatValue(int i, const StatSnapshot& s) {
    wchar_t buf[64];
    switch (i) {
    case ST_HZ: {
        if (!s.refreshHz) return L"-";
        swprintf(buf, 64, L"%lu", s.refreshHz);
        return buf;
    }
    case ST_PING:    if (s.pingMs < 0) return L"timeout";
                     swprintf(buf, 64, L"%dms", s.pingMs); return buf;
    case ST_NET:     return FormatNetSpeed(s.netBytesPerSec, g_set.netUseBits);
    case ST_CPU:     swprintf(buf, 64, L"%d%%", s.cpuPct); return buf;
    case ST_GPU:     swprintf(buf, 64, L"%d%%", s.gpuPct); return buf;
    case ST_MEM:     swprintf(buf, 64, L"%d%%", s.memPct); return buf;
    default:         swprintf(buf, 64, L"%.1fGB free", s.storageFreeGb); return buf;
    }
}

std::wstring StatValueOf(int i, const StatSnapshot& s) { return StatValue(i, s); }
const char* StatKeyOf(int i) { return kStatKeys[i]; }

void DrawPerfBarContent(Graphics& g, float x, float y, float* outW, float* outH,
                        const StatSnapshot& s) {
    const float gap = dpf(12.f);
    int alpha = (int)(g_set.textOpacity * 2.55f);
    float cx = x, h = TextH(g, fMonoBold);
    Brush* flow = FlowEnabled(false) ? MakeFlowBrush(false, alpha) : nullptr;
    for (int i = 0; i < ST_COUNT; ++i) {
        if (!g_set.vis[i]) continue;
        std::wstring lbl = T(kStatKeys[i]);
        std::wstring val = StatValue(i, s);
        if (flow) DrawTextB(g, lbl.c_str(), fMonoBold, flow, cx, y);
        else      DrawTextL(g, lbl.c_str(), fMonoBold, WithA(g_set.statColor[i], alpha), cx, y);
        cx += TextW(g, lbl.c_str(), fMonoBold) + dpf(4.f);
        if (flow) DrawTextB(g, val.c_str(), fMono, flow, cx, y);
        else      DrawTextL(g, val.c_str(), fMono, WithA(0xFFECECEC, alpha), cx, y);
        cx += TextW(g, val.c_str(), fMono) + gap;
    }
    delete flow;
    if (cx > x) cx -= gap;
    if (outW) *outW = cx - x;
    if (outH) *outH = h;
}

static SYSTEMTIME g_timeCache{};
static ULONGLONG  g_timeCacheAt = 0;

int TimeTickMs() {
    if (g_set.tIntervalMs > 0) return g_set.tIntervalMs;
    DEVMODEW dm{}; dm.dmSize = sizeof(dm);
    int hz = 60;
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1)
        hz = (int)dm.dmDisplayFrequency;
    int ms = 1000 / hz;
    return ms < 8 ? 8 : ms;
}

static void TimeParts(std::wstring out[TF_COUNT]) {
    ULONGLONG now = GetTickCount64();
    if (g_timeCacheAt == 0 || now - g_timeCacheAt >= (ULONGLONG)TimeTickMs()) {
        TzNow(&g_timeCache);
        g_timeCacheAt = now;
    }
    SYSTEMTIME st = g_timeCache;
    static const wchar_t* wdEn[7] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };
    static const wchar_t* wdKo[7] = { L"일", L"월", L"화", L"수", L"목", L"금", L"토" };
    wchar_t b[32];
    swprintf(b, 32, L"%02d", st.wMonth);            out[TF_MONTH] = b;
    swprintf(b, 32, L"/%02d", st.wDay);             out[TF_DAY] = b;
    swprintf(b, 32, L"/%04d", st.wYear);            out[TF_YEAR] = b;
    out[TF_WEEKDAY] = std::wstring(L" ") + (g_set.lang == 1 ? wdKo : wdEn)[st.wDayOfWeek];
    int h12 = st.wHour % 12; if (h12 == 0) h12 = 12;
    swprintf(b, 32, L" %02d", h12);                 out[TF_HOUR] = b;
    swprintf(b, 32, L":%02d", st.wMinute);          out[TF_MINUTE] = b;
    if (g_set.decimalSeconds)
        swprintf(b, 32, L":%02d.%03d %ls", st.wSecond, st.wMilliseconds, st.wHour < 12 ? L"AM" : L"PM");
    else
        swprintf(b, 32, L":%02d %ls", st.wSecond, st.wHour < 12 ? L"AM" : L"PM");
    out[TF_SECOND] = b;
}

void DrawTimeBarContent(Graphics& g, float x, float y, float* outW, float* outH) {
    std::wstring parts[TF_COUNT];
    TimeParts(parts);
    int alpha = (int)(g_set.tTextOpacity * 2.55f);
    float cx = x;
    Brush* flow = FlowEnabled(true) ? MakeFlowBrush(true, alpha) : nullptr;
    for (int i = 0; i < TF_COUNT; ++i) {
        if (!g_set.tVis[i]) continue;
        Font* f = (g_set.lang == 1 && i == TF_WEEKDAY) ? fKoStat : fMonoBold;
        if (flow) DrawTextB(g, parts[i].c_str(), f, flow, cx, y);
        else      DrawTextL(g, parts[i].c_str(), f, WithA(g_set.tColor[i], alpha), cx, y);
        cx += TextW(g, parts[i].c_str(), f);
    }
    delete flow;
    if (outW) *outW = cx - x;
    if (outH) *outH = TextH(g, fMonoBold);
}


void DrawSparkline(Graphics& g, RectF r, const Hist& h, ARGB color, Brush* flow) {
    Pen grid(Color(0x28FFFFFF), dpf(1.f));
    for (int i = 1; i < 3; ++i) {
        float gy = r.Y + r.Height * i / 3.f;
        g.DrawLine(&grid, r.X, gy, r.GetRight(), gy);
    }
    if (h.n < 2) return;

    float lo = h.mn(), hi = h.mx();
    if (hi - lo < 1e-6f) { lo -= 1.f; hi += 1.f; }
    float pad = (hi - lo) * 0.12f;
    lo -= pad; hi += pad;

    std::vector<PointF> pts;
    for (int i = 0; i < h.n; ++i) {
        float t = (h.n == 1) ? 0.f : (float)i / (h.n - 1);
        float v = (h.at(i) - lo) / (hi - lo);
        pts.push_back(PointF(r.X + r.Width * t, r.GetBottom() - r.Height * v));
    }

    std::vector<PointF> fill = pts;
    fill.push_back(PointF(r.GetRight(), r.GetBottom()));
    fill.push_back(PointF(r.X, r.GetBottom()));
    SolidBrush fb{Color(WithA(color, 50))};
    g.FillPolygon(&fb, fill.data(), (INT)fill.size());

    Pen line(Color(color), dpf(1.6f));
    line.SetLineJoin(LineJoinRound);
    line.SetStartCap(LineCapRound);
    line.SetEndCap(LineCapRound);
    if (flow) line.SetBrush(flow);
    g.DrawLines(&line, pts.data(), (INT)pts.size());
}

static RectF g_procArrow{};
static float PanelWidthDp()  { return 208.f; }
static float SparkHDp()      { return 38.f; }

static void DrawArrow(Graphics& g, RectF r, float openT, ARGB c);

static float DrawDetailPanel(Graphics* g, float x, float y, float w, const StatSnapshot& snap) {
    float pad = dpf(8.f);
    float cy = y + dpf(6.f);
    int alpha = (int)(g_set.textOpacity * 2.55f);
    ARGB small = 0xFF000000;
    if (g_set.bgOpacity >= 60) {
        int rr = (g_set.bgColor >> 16) & 0xFF, gg = (g_set.bgColor >> 8) & 0xFF, bb = g_set.bgColor & 0xFF;
        double lum = 0.299 * rr + 0.587 * gg + 0.114 * bb;
        if (lum < 128.0) small = 0xFFD8DEE4;
    }
    ARGB dim = WithA(small, alpha);
    ARGB val = WithA(0xFFECECEC, alpha);
    Brush* flow = (g && FlowEnabled(false)) ? MakeFlowBrush(false, alpha) : nullptr;

    Bitmap probe(1, 1, PixelFormat32bppARGB);
    Graphics mg(&probe);
    Graphics& gm = g ? *g : mg;

    auto textLine = [&](const wchar_t* t, Font* f, ARGB c) {
        if (g) DrawTextL(*g, t, f, c, x + pad, cy);
        cy += TextH(gm, f) + dpf(2.f);
    };

    for (int i = 0; i < ST_COUNT; ++i) {
        if (!g_set.vis[i]) continue;

        std::wstring lbl = T(StatKeyOf(i));
        std::wstring v = StatValueOf(i, snap);
        if (g) {
            if (flow) DrawTextB(*g, lbl.c_str(), fMonoBold, flow, x + pad, cy);
            else      DrawTextL(*g, lbl.c_str(), fMonoBold, WithA(g_set.statColor[i], alpha), x + pad, cy);
            float lw = TextW(gm, lbl.c_str(), fMonoBold) + dpf(6.f);
            if (flow) DrawTextB(*g, v.c_str(), fMono, flow, x + pad + lw, cy);
            else      DrawTextL(*g, v.c_str(), fMono, val, x + pad + lw, cy);
        }
        cy += TextH(gm, fMonoBold) + dpf(2.f);

        wchar_t sub[256] = L"";
        if (i == ST_CPU || i == ST_GPU || i == ST_MEM || i == ST_STORAGE) {
            wcsncpy(sub, HwName(i), 255);
        } else if (i == ST_PING) {
            swprintf(sub, 256, L"%ls  (%ls)", kPingNames[g_set.pingHostIdx & 3],
                     kPingHosts[g_set.pingHostIdx & 3]);
        } else if (i == ST_NET) {
            std::wstring d = FormatNetSpeed(g_netDownBps, g_set.netUseBits);
            std::wstring u = FormatNetSpeed(g_netUpBps, g_set.netUseBits);
            swprintf(sub, 256, L"down %ls   up %ls", d.c_str(), u.c_str());
        }
        if (sub[0]) textLine(sub, fMono, dim);

        const Hist& h = g_hist[i];
        wchar_t line[160];
        if (!h.n) {
            wcscpy(line, L"-");
        } else if (i == ST_NET) {
            std::wstring a = FormatNetSpeed(h.avg(), g_set.netUseBits);
            std::wstring m = FormatNetSpeed(h.mx(), g_set.netUseBits);
            swprintf(line, 160, L"max %ls  avg %ls", m.c_str(), a.c_str());
        } else if (i == ST_STORAGE) {
            swprintf(line, 160, L"min %.1fGB  max %.1fGB  avg %.1fGB", h.mn(), h.mx(), h.avg());
        } else if (i == ST_HZ) {
            swprintf(line, 160, L"min %d  max %d  avg %.1f Hz", (int)h.mn(), (int)h.mx(), h.avg());
        } else if (i == ST_PING) {
            swprintf(line, 160, L"min %dms  max %dms  avg %.1fms", (int)h.mn(), (int)h.mx(), h.avg());
        } else {
            swprintf(line, 160, L"min %d%%  max %d%%  avg %.1f%%", (int)h.mn(), (int)h.mx(), h.avg());
        }
        textLine(line, fMono, dim);
        cy += dpf(1.f);

        RectF sr(x + pad, cy, w - pad * 2, dpf(SparkHDp()));
        if (g) DrawSparkline(*g, sr, h, g_set.statColor[i], flow);
        cy += dpf(SparkHDp()) + dpf(4.f);

        const std::vector<ProcRow>& rows = TopProcesses(i);
        for (const ProcRow& r : rows) {
            wchar_t amount[48];
            if (i == ST_MEM)          swprintf(amount, 48, L"%.0f MB", r.value / (1024.0 * 1024.0));
            else if (i == ST_STORAGE) { std::wstring sp = FormatNetSpeed(r.value, false);
                                        swprintf(amount, 48, L"%ls", sp.c_str()); }
            else                      swprintf(amount, 48, L"%.1f%%", r.value);
            if (g) {
                float aw = TextW(gm, amount, fMono) + dpf(10.f);
                float nx = x + pad + dpf(8.f);
                DrawTextClip(*g, r.name.c_str(), fMono, dim, nx, cy, x + w - pad - aw - nx);
                DrawTextR(*g, amount, fMono, dim, x + w - pad, cy);
            }
            cy += TextH(gm, fMono) + dpf(1.f);
        }
        cy += dpf(6.f);
    }

    {
        float ah = TextH(gm, fMonoBold);
        RectF ar(x + pad, cy + dpf(2.f), dpf(8.f), dpf(9.f));
        if (g) {
            DrawArrow(*g, ar, g_set.procList ? 1.f : 0.f, val);
            DrawTextL(*g, L"Process", fMonoBold, val, x + pad + dpf(16.f), cy);
        }
        if (g) g_procArrow = RectF(x, cy - dpf(2.f), dpf(96.f), ah + dpf(6.f));
        cy += ah + dpf(6.f);

        if (g_set.procList) {
            const std::vector<TaskRow>& all = TaskList();
            int shownBg = 0;
            const int kBgLimit = 18;

            auto header = [&](const wchar_t* title, int count) {
                wchar_t h[64];
                swprintf(h, 64, L"%ls (%d)", title, count);
                if (g) DrawTextL(*g, h, fMonoBold, dim, x + pad + dpf(8.f), cy);
                cy += TextH(gm, fMonoBold) + dpf(3.f);
            };
            auto row = [&](const TaskRow& t) {
                wchar_t amt[64];
                swprintf(amt, 64, L"%4.1f%%  %5.0f MB", t.cpu, t.memBytes / (1024.0 * 1024.0));
                if (g) {
                    float aw = TextW(gm, amt, fMono) + dpf(10.f);
                    float nx = x + pad + dpf(18.f);
                    DrawTextClip(*g, t.name.c_str(), fMono, dim, nx, cy, x + w - pad - aw - nx);
                    DrawTextR(*g, amt, fMono, dim, x + w - pad, cy);
                }
                cy += TextH(gm, fMono) + dpf(1.f);
            };

            header(g_set.lang == 1 ? L"앱" : L"Apps", TaskCountApps());
            for (const TaskRow& t : all) if (t.isApp) row(t);
            cy += dpf(5.f);

            header(g_set.lang == 1 ? L"백그라운드 프로세스" : L"Background processes",
                   TaskCountBackground());
            for (const TaskRow& t : all) {
                if (t.isApp) continue;
                if (shownBg++ >= kBgLimit) break;
                row(t);
            }
            int rest = TaskCountBackground() - shownBg;
            if (rest > 0) {
                wchar_t more[64];
                swprintf(more, 64, g_set.lang == 1 ? L"… 외 %d개" : L"… and %d more", rest);
                if (g) DrawTextL(*g, more, fMono, dim, x + pad + dpf(18.f), cy);
                cy += TextH(gm, fMono) + dpf(1.f);
            }
            cy += dpf(4.f);
        }
    }

    delete flow;
    return cy + dpf(2.f) - y;
}

static void DrawArrow(Graphics& g, RectF r, float openT, ARGB c) {
    GraphicsPath p;
    PointF pts[3] = { PointF(-0.34f, -0.5f), PointF(0.5f, 0.f), PointF(-0.34f, 0.5f) };
    p.AddPolygon(pts, 3);
    Matrix m;
    m.Translate(r.X + r.Width / 2, r.Y + r.Height / 2);
    m.Scale(r.Width, r.Height);
    m.Rotate(90.f * openT);
    p.Transform(&m);
    SolidBrush b{Color(c)};
    g.FillPath(&b, &p);
}

struct OverlayWin {
    HWND hwnd = nullptr;
    bool isTime = false;
    bool running = false;
    bool dragging = false;
    POINT dragOff{};
    ULONGLONG lastData = 0;
    bool  expanded = false;
    float openT = 0.f;
    float animT = 0.f;
    ULONGLONG animAt = 0;
    ULONGLONG lastProc = 0;
    RectF arrowRect{};
};
static OverlayWin g_perf, g_time;

static HWND g_inputWnd = nullptr;
static const wchar_t* kInputClass = L"QuickStatsInputOverlay";

static void ApplyWindowOptions(HWND hw) {
    SetWindowPos(hw, g_set.keepTopmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowDisplayAffinity(hw, g_set.hideOnCapture ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
}

struct KeySurface {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ old = nullptr;
    void* pixels = nullptr;
    int w = 0, h = 0;

    void release() {
        if (old) SelectObject(dc, old);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        *this = KeySurface{};
    }

    bool resize(int width, int height) {
        if (dc && width == w && height == h) return true;
        release();
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = width;
        bi.bmiHeader.biHeight = -height;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        dc = CreateCompatibleDC(nullptr);
        bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!dc || !bitmap || !(old = SelectObject(dc, bitmap))) {
            release();
            return false;
        }
        w = width;
        h = height;
        return true;
    }
};
static KeySurface g_keys;

static void RenderInputOverlay(bool force = false) {
    if (!g_inputWnd || !g_set.keyOverlay) return;
    static bool pressed[INPUT_KEY_COUNT]{};
    bool redraw = force || FlowEnabled(FLOW_INPUT);
    for (int i = 0; i < INPUT_KEY_COUNT; ++i) {
        const auto& key = kInputLayout[i];
        bool down = g_set.inputKeyVis[i] && ((GetAsyncKeyState(key.vk) & 0x8000) ||
                    (key.vk2 && (GetAsyncKeyState(key.vk2) & 0x8000)));
        if (pressed[i] != down) redraw = true;
        pressed[i] = down;
    }
    if (!redraw && g_keys.dc) return;

    float pad = dpf(8), kbTotalH = 0.f, kbW = dpf(600);
    ARGB restBg = g_set.inputBgOn ? WithA(g_set.inputBgColor, (int)(g_set.inputBgOpacity*2.55f)) : 0;
    RectF krel[INPUT_KEY_COUNT];
    ComputeKeyboardLayout(kbW, dpf(30), dpf(4), krel, &kbTotalH);
    int iw = (int)(kbW + pad * 2), ih = (int)(kbTotalH + pad * 2);
    if (!g_keys.resize(iw, ih)) return;
    Bitmap bmp(iw, ih, iw * 4, PixelFormat32bppPARGB, (BYTE*)g_keys.pixels);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.Clear(Color(0,0,0,0));
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);

    int txtA = (int)(g_set.inputTextOpacity * 2.55f), fillA = (int)(g_set.inputBgOpacity * 2.55f);
    bool flowOn = FlowEnabled(FLOW_INPUT);
    Brush* flowText = flowOn ? MakeFlowBrush(FLOW_INPUT, txtA, (float)iw) : nullptr;
    Brush* flowFill = flowOn ? MakeFlowBrush(FLOW_INPUT, fillA, (float)iw) : nullptr;

    {
        float kx = pad, ky = pad;
        SolidBrush onAccent{Color(SK().onAccent)};
        for (int i = 0; i < INPUT_KEY_COUNT; ++i) {
            if (!g_set.inputKeyVis[i]) continue;
            const InputKeyDef& kd = kInputLayout[i];
            bool down = pressed[i];
            ARGB kc = g_set.inputKeyColor[i];
            RectF cellR(kx + krel[i].X, ky + krel[i].Y, krel[i].Width, krel[i].Height);
            float rad = dpf(5);
            if (down && flowFill) FillRRB(g, cellR, rad, flowFill);
            else FillRR(g, cellR, rad, down ? WithA(kc, fillA) : restBg);
            if (g_set.inputBorderOn) {
                if (flowText) StrokeRRB(g, cellR, rad, flowText, dpf(1));
                else          StrokeRR(g, cellR, rad, WithA(g_set.inputBorderColor, txtA), dpf(1));
            }
            SolidBrush tb{Color(WithA(kc, txtA))};
            Brush* textB = down ? (Brush*)&onAccent : (flowText ? flowText : (Brush*)&tb);
            DrawTextFit(g, kd.label, fSmall, textB, cellR);
        }
    }
    delete flowText;
    delete flowFill;
    g.Flush(FlushIntentionSync);
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int margin = dp(18);
    POINT p{ (g_set.inputPreset & 1) ? work.right-iw-margin : work.left+margin,
             (g_set.inputPreset & 2) ? work.bottom-ih-margin : work.top+margin };
    SIZE sz{iw, ih};
    POINT src{};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_inputWnd, nullptr, &p, &sz, g_keys.dc, &src, 0, &bf, ULW_ALPHA);
}

static LRESULT CALLBACK InputProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_TIMER: RenderInputOverlay(); return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE: RenderInputOverlay(true); break;
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_DESTROY:
        KillTimer(hw, 1);
        g_keys.release();
        g_inputWnd = nullptr;
        break;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}
static void EnsureInputClass() { static bool done=false; if(done) return; WNDCLASSEXW wc{}; wc.cbSize=sizeof(wc); wc.lpfnWndProc=InputProc; wc.hInstance=g_inst; wc.lpszClassName=kInputClass; RegisterClassExW(&wc); done=true; }
static void InputOverlayShow(bool on) {
    if (!on) {
        if (g_inputWnd) DestroyWindow(g_inputWnd);
        return;
    }
    EnsureInputClass();
    if (!g_inputWnd)
        g_inputWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                     kInputClass, L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, g_inst, nullptr);
    if (g_inputWnd) {
        ApplyWindowOptions(g_inputWnd);
        SetTimer(g_inputWnd, 1, 16, nullptr);
        RenderInputOverlay(true);
        ShowWindow(g_inputWnd, SW_SHOWNOACTIVATE);
    }
}

struct OvGeom { int x = 0, y = 0, w = 0, h = 0; };

static const float kPadX = 10.f, kPadY = 4.f;
static const float kArrowW = 16.f;

static void MeasureContent(bool isTime, float* cw, float* ch) {
    Bitmap probe(1, 1, PixelFormat32bppARGB);
    Graphics mg(&probe);
    mg.SetTextRenderingHint(TextRenderingHintAntiAlias);
    *cw = 0; *ch = 0;
    if (isTime) DrawTimeBarContent(mg, 0, 0, cw, ch);
    else        DrawPerfBarContent(mg, 0, 0, cw, ch, g_snap);
    if (*cw < 1) *cw = dpf(40.f);
}

static void ComputeGeom(OvGeom& gp, OvGeom& gt) {
    int scrW = GetSystemMetrics(SM_CXSCREEN), scrH = GetSystemMetrics(SM_CYSCREEN);
    float padX = dpf(kPadX), padY = dpf(kPadY);
    OvGeom* gg[2] = { &gp, &gt };

    for (int i = 0; i < 2; ++i) {
        bool isTime = (i == 1);
        bool locked = isTime ? g_set.tLocked    : g_set.locked;
        bool full   = isTime ? g_set.tFullWidth : g_set.fullWidth;
        int  preset = isTime ? g_set.tPreset    : g_set.preset;
        float cw, ch;
        MeasureContent(isTime, &cw, &ch);
        if (!isTime && g_set.advanced) cw += dpf(kArrowW);
        gg[i]->h = (int)(ch + padY * 2 + 0.5f);
        if (locked) {
            gg[i]->w = full ? scrW : (int)(cw + padX * 2 + 0.5f);
            gg[i]->x = 0;
            gg[i]->y = (preset == 0) ? 0 : (scrH - gg[i]->h);
        } else {
            gg[i]->w = (int)(cw + padX * 2 + 0.5f);
            gg[i]->x = isTime ? g_set.tCustomX : g_set.customX;
            gg[i]->y = isTime ? g_set.tCustomY : g_set.customY;
        }
    }

    if (g_set.advanced && g_perf.openT > 0.001f) {
        float ph = DrawDetailPanel(nullptr, 0, 0, (float)gp.w, g_snap) * g_perf.openT;
        int pw = dp(PanelWidthDp());
        gp.h += (int)(ph + 0.5f);
        if (gp.w < pw) gp.w = pw;
        if (g_set.locked && g_set.preset == 1) gp.y = scrH - gp.h;
    }

    if (g_perf.running && g_time.running &&
        g_set.locked && g_set.tLocked && g_set.preset == g_set.tPreset) {
        int gap = dp(10);
        if (!g_set.fullWidth && !g_set.tFullWidth && gp.w + gap + gt.w <= scrW) {
            gp.x = 0;
            gt.x = gp.w + gap;
        } else if (g_set.preset == 0) {
            gt.y = gp.y + gp.h;
        } else {
            gt.y = gp.y - gt.h;
        }
    }

    for (int i = 0; i < 2; ++i) {
        if (!(i ? g_set.tLocked : g_set.locked)) {
            OvGeom& bar = *gg[i];
            // Allow crossing monitor boundaries while dragging. Recover off-screen positions on release.
            if ((i ? g_time : g_perf).dragging) continue;
            POINT anchor{bar.x, bar.y};
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST), &mi)) {
                const RECT& r = mi.rcMonitor;
                bar.x = std::max<int>(r.left, std::min<int>(bar.x, r.right - bar.w));
                bar.y = std::max<int>(r.top, std::min<int>(bar.y, r.bottom - bar.h));
                continue;
            }
        }
        if (gg[i]->x > scrW - gg[i]->w) gg[i]->x = scrW - gg[i]->w;
        if (gg[i]->x < 0) gg[i]->x = 0;
        if (gg[i]->y > scrH - gg[i]->h) gg[i]->y = scrH - gg[i]->h;
        if (gg[i]->y < 0) gg[i]->y = 0;
    }
}

static void PlaceHit(int kind, RectF r, int winX, int winY, bool show);

static void RenderOverlay(OverlayWin& ow) {
    if (!ow.hwnd) return;

    bool locked = ow.isTime ? g_set.tLocked : g_set.locked;
    bool full   = ow.isTime ? g_set.tFullWidth : g_set.fullWidth;
    ARGB bg     = ow.isTime ? g_set.tBgColor : g_set.bgColor;
    int  bgOp   = ow.isTime ? g_set.tBgOpacity : g_set.bgOpacity;

    OvGeom gp, gt;
    ComputeGeom(gp, gt);
    const OvGeom& geo = ow.isTime ? gt : gp;
    int w = geo.w, h = geo.h, px = geo.x, py = geo.y;
    float padX = dpf(kPadX), padY = dpf(kPadY);

    bool adv = !ow.isTime && g_set.advanced;
    float panelH = 0.f, barTop = 0.f;
    if (adv && ow.openT > 0.001f) {
        panelH = DrawDetailPanel(nullptr, 0, 0, (float)w, g_snap) * ow.openT;
        if (g_set.preset == 1) barTop = panelH;
    }
    float barH = (float)h - panelH;

    Bitmap bmp(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&bmp);
        g.Clear(Color(0, 0, 0, 0));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        ARGB bgc = WithA(bg, (int)(bgOp * 2.55f));

        FillRR(g, RectF(0, 0, (float)w, (float)h), 0.f, bgc);

        float tx = padX;
        if (adv) {
            RectF ar(dpf(4.f), barTop + (barH - dpf(10.f)) / 2, dpf(8.f), dpf(10.f));
            DrawArrow(g, ar, ow.openT, WithA(0xFFECECEC, (int)(g_set.textOpacity * 2.55f)));
            ow.arrowRect = RectF(0, barTop, dpf(kArrowW), barH);
            tx += dpf(kArrowW) - dpf(2.f);
        }

        if (ow.isTime) DrawTimeBarContent(g, tx, barTop + padY, nullptr, nullptr);
        else           DrawPerfBarContent(g, tx, barTop + padY, nullptr, nullptr, g_snap);

        if (panelH > 0.5f) {
            float py0 = (g_set.preset == 1) ? 0.f : barH;
            Region old; g.GetClip(&old);
            g.SetClip(RectF(0, py0, (float)w, panelH));
            float full = DrawDetailPanel(nullptr, 0, 0, (float)w, g_snap);
            float slide = (g_set.preset == 1) ? (py0 + panelH - full) : py0 - (full - panelH);
            DrawDetailPanel(&g, 0, slide, (float)w, g_snap);
            g.SetClip(&old);
        }
    }

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    HDC screen = GetDC(nullptr);
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, dib);

    BitmapData bd;
    Rect lr(0, 0, w, h);
    if (bmp.LockBits(&lr, ImageLockModeRead, PixelFormat32bppARGB, &bd) == Ok) {
        BYTE* dst = (BYTE*)bits;
        for (int y = 0; y < h; ++y) {
            BYTE* src = (BYTE*)bd.Scan0 + y * bd.Stride;
            BYTE* d   = dst + y * w * 4;
            for (int x = 0; x < w; ++x) {
                BYTE b = src[0], gg = src[1], r = src[2], a = src[3];
                d[0] = (BYTE)(b * a / 255);
                d[1] = (BYTE)(gg * a / 255);
                d[2] = (BYTE)(r * a / 255);
                d[3] = a;
                src += 4; d += 4;
            }
        }
        bmp.UnlockBits(&bd);
    }

    POINT ptSrc{ 0, 0 }, ptDst{ px, py };
    SIZE  sz{ w, h };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(ow.hwnd, screen, &ptDst, &sz, mem, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(mem, old);
    DeleteObject(dib);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);

    if (!ow.isTime) {
        bool lockedNow = g_set.locked;
        bool useHits = lockedNow && g_set.advanced && ow.running;
        PlaceHit(HIT_BAR, ow.arrowRect, px, py, useHits);
        PlaceHit(HIT_PROC, g_procArrow, px, py, useHits && ow.openT > 0.9f);
    }
}

static void ApplyStyles(OverlayWin& ow) {
    if (!ow.hwnd) return;
    bool locked = ow.isTime ? g_set.tLocked : g_set.locked;
    bool needsClicks = !locked;
    LONG_PTR ex = GetWindowLongPtrW(ow.hwnd, GWL_EXSTYLE);
    if (!needsClicks) ex |= WS_EX_TRANSPARENT;
    else              ex &= ~WS_EX_TRANSPARENT;
    SetWindowLongPtrW(ow.hwnd, GWL_EXSTYLE, ex);

    ApplyWindowOptions(ow.hwnd);
}

static LRESULT CALLBACK OvProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    OverlayWin* ow = (OverlayWin*)GetWindowLongPtrW(hw, GWLP_USERDATA);
    switch (msg) {
    case WM_SETCURSOR:
        return TRUE;
    case WM_TIMER:
        if (ow && wp == 2) {
            const float kDurMs = 260.f;
            ULONGLONG now = GetTickCount64();
            float dt = (float)(now - ow->animAt);
            if (dt < 0) dt = 0;
            ow->animAt = now;
            float dir = ow->expanded ? 1.f : -1.f;
            ow->animT += dir * (dt / kDurMs);
            if (ow->animT <= 0.f) { ow->animT = 0.f; KillTimer(hw, 2); }
            if (ow->animT >= 1.f) { ow->animT = 1.f; KillTimer(hw, 2); }
            float t = ow->animT;
            ow->openT = 1.f - (1.f - t) * (1.f - t) * (1.f - t);
            RenderOverlay(*ow);
            return 0;
        }
        if (ow) {
            ULONGLONG now = GetTickCount64();
            if (!ow->isTime) {
                int iv = g_set.intervalMs;
                if (ow->lastData == 0 || now - ow->lastData >= (ULONGLONG)iv) {
                    MetricsSample(&g_snap);
                    PushHistory(g_snap);
                    ow->lastData = now;
                }
                if (g_set.advanced && ow->openT > 0.5f &&
                    (ow->lastProc == 0 || now - ow->lastProc >= 1000)) {
                    SysInfoSampleProcesses();
                    ow->lastProc = now;
                }
            }
            RenderOverlay(*ow);
            if (g_set.keepTopmost)
                SetWindowPos(hw, HWND_TOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (ow) {
            float mx = (float)GET_X_LPARAM(lp), my = (float)GET_Y_LPARAM(lp);
            if (!ow->isTime && g_set.advanced && ow->openT > 0.9f &&
                g_procArrow.Contains(mx, my)) {
                g_set.procList = !g_set.procList;
                SaveSettings();
                RenderOverlay(*ow);
                return 0;
            }
            if (!ow->isTime && g_set.advanced && ow->arrowRect.Contains(mx, my)) {
                ow->expanded = !ow->expanded;
                if (g_set.smoothMotion) {
                    ow->animAt = GetTickCount64();
                    SetTimer(hw, 2, 8, nullptr);
                } else {
                    ow->openT = ow->animT = ow->expanded ? 1.f : 0.f;
                    RenderOverlay(*ow);
                }
                return 0;
            }
            bool locked = ow->isTime ? g_set.tLocked : g_set.locked;
            if (locked) return 0;
            RECT r; GetWindowRect(hw, &r);
            POINT p; GetCursorPos(&p);
            ow->dragging = true;
            ow->dragOff.x = p.x - r.left;
            ow->dragOff.y = p.y - r.top;
            SetCapture(hw);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (ow && ow->dragging) {
            POINT p; GetCursorPos(&p);
            int nx = p.x - ow->dragOff.x, ny = p.y - ow->dragOff.y;
            if (ow->isTime) { g_set.tCustomX = nx; g_set.tCustomY = ny; }
            else            { g_set.customX = nx;  g_set.customY = ny; }
            RenderOverlay(*ow);
        }
        return 0;
    case WM_LBUTTONUP:
        if (ow && ow->dragging) { ow->dragging = false; ReleaseCapture(); RenderOverlay(*ow); SaveSettings(); }
        return 0;
    case WM_DESTROY:
        if (ow) { ow->hwnd = nullptr; ow->running = false; }
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

static LRESULT CALLBACK HitProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp);

static void PlaceHit(int kind, RectF r, int winX, int winY, bool show) {
    if (!show) {
        if (g_hitWin[kind]) ShowWindow(g_hitWin[kind], SW_HIDE);
        return;
    }
    if (!g_hitWin[kind]) {
        g_hitWin[kind] = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            kHitClass, L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, g_inst, nullptr);
        if (!g_hitWin[kind]) return;
        SetWindowLongPtrW(g_hitWin[kind], GWLP_USERDATA, (LONG_PTR)(LONG_PTR)kind);
        SetLayeredWindowAttributes(g_hitWin[kind], 0, 1, LWA_ALPHA);
    }
    SetWindowPos(g_hitWin[kind], g_set.keepTopmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                 winX + (int)r.X, winY + (int)r.Y,
                 (int)r.Width, (int)r.Height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

static void HideAllHits() {
    for (int i = 0; i < 2; ++i) if (g_hitWin[i]) ShowWindow(g_hitWin[i], SW_HIDE);
}

void OverlayInit(HINSTANCE hi) {
    g_inst = hi;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OvProc;
    wc.hInstance = hi;
    wc.hCursor = nullptr;
    wc.lpszClassName = kOvClass;
    RegisterClassExW(&wc);

    WNDCLASSEXW hc{};
    hc.cbSize = sizeof(hc);
    hc.lpfnWndProc = HitProc;
    hc.hInstance = hi;
    hc.hCursor = nullptr;
    hc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    hc.lpszClassName = kHitClass;
    RegisterClassExW(&hc);

    g_time.isTime = true;
}

static void ShowOverlay(OverlayWin& ow, bool on, UINT timerMs) {
    if (on) {
        if (!ow.hwnd) {
            ow.hwnd = CreateWindowExW(
                WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                kOvClass, L"", WS_POPUP, 0, 0, 10, 10,
                nullptr, nullptr, g_inst, nullptr);
            SetWindowLongPtrW(ow.hwnd, GWLP_USERDATA, (LONG_PTR)&ow);
        }
        ApplyStyles(ow);
        if (!ow.isTime) MetricsSample(&g_snap);
        RenderOverlay(ow);
        ShowWindow(ow.hwnd, SW_SHOWNOACTIVATE);
        SetTimer(ow.hwnd, 1, timerMs, nullptr);
        ow.running = true;
    } else if (ow.hwnd) {
        if (!ow.isTime) HideAllHits();
        KillTimer(ow.hwnd, 1);
        DestroyWindow(ow.hwnd);
        ow.hwnd = nullptr;
        ow.running = false;
    }
}

static void RenderBoth() {
    if (g_perf.hwnd) RenderOverlay(g_perf);
    if (g_time.hwnd) RenderOverlay(g_time);
}
UINT PerfTickMs() {
    UINT iv = (UINT)g_set.intervalMs;
    return FlowEnabled(false) ? std::min(iv, (UINT)33) : iv;
}
UINT TimeTickRenderMs() {
    UINT iv = (UINT)TimeTickMs();
    return FlowEnabled(true) ? std::min(iv, (UINT)33) : iv;
}
static LRESULT CALLBACK HitProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SETCURSOR) return TRUE;
    if (msg == WM_LBUTTONDOWN) {
        int kind = (int)(LONG_PTR)GetWindowLongPtrW(hw, GWLP_USERDATA);
        if (kind == HIT_PROC) {
            g_set.procList = !g_set.procList;
            SaveSettings();
            if (g_perf.hwnd) RenderOverlay(g_perf);
        } else if (g_perf.hwnd) {
            g_perf.expanded = !g_perf.expanded;
            if (g_set.smoothMotion) {
                g_perf.animAt = GetTickCount64();
                SetTimer(g_perf.hwnd, 2, 8, nullptr);
            } else {
                g_perf.openT = g_perf.animT = g_perf.expanded ? 1.f : 0.f;
                RenderOverlay(g_perf);
            }
        }
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

void PerfOverlayExpand(bool on) {
    g_perf.expanded = on;
    g_perf.openT = g_perf.animT = on ? 1.f : 0.f;
    if (g_perf.hwnd) RenderOverlay(g_perf);
}
void PerfOverlayShow(bool on) { UpdatePing(on); ShowOverlay(g_perf, on, PerfTickMs()); RenderBoth(); }
void TimeOverlayShow(bool on) { ShowOverlay(g_time, on, TimeTickRenderMs()); RenderBoth(); }
bool PerfOverlayRunning() { return g_perf.running; }
bool TimeOverlayRunning() { return g_time.running; }

void OverlaysApplySettings() {
    UpdatePing(g_perf.running);
    if (!g_set.advanced && g_perf.hwnd) {
        g_perf.expanded = false;
        g_perf.openT = 0.f;
        KillTimer(g_perf.hwnd, 2);
    }
    if (g_perf.hwnd) {
        ApplyStyles(g_perf);
        SetTimer(g_perf.hwnd, 1, PerfTickMs(), nullptr);
        RenderOverlay(g_perf);
    }
    if (g_time.hwnd) {
        ApplyStyles(g_time);
        SetTimer(g_time.hwnd, 1, TimeTickRenderMs(), nullptr);
        RenderOverlay(g_time);
    }
    InputOverlayShow(g_set.keyOverlay);
}

void InputOverlayApplySettings() { InputOverlayShow(g_set.keyOverlay); }

void OverlayShutdown() {
    PerfOverlayShow(false);
    TimeOverlayShow(false);
    InputOverlayShow(false);
}

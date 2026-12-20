#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x06010000
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>

using namespace Gdiplus;

enum SkinIndex { SK_GAMER, SK_LIGHT, SK_HUD, SK_MINT, SK_BLUE, SK_LILAC, SK_COUNT };
struct Skin {
    const wchar_t* id;
    ARGB bg, card, cardActive, stroke, accent, accentDim;
    ARGB text, textDim, iconBg, onAccent, previewBg;
    bool monoLabels;
    ARGB bgTop = 0;
};
const Skin& SkinAt(int index);
void RefreshSkinTheme();

enum StatIdx { ST_HZ=0, ST_PING, ST_NET, ST_CPU, ST_GPU, ST_MEM, ST_STORAGE, ST_COUNT };
enum TimeIdx { TF_MONTH=0, TF_DAY, TF_YEAR, TF_WEEKDAY, TF_HOUR, TF_MINUTE, TF_SECOND, TF_COUNT };
enum { INPUT_KEY_COUNT = 87 };

struct Settings {
    int  skin = 0;
    int  lang = 0;
    bool hideOnCapture = false;
    bool keepTopmost = true;

    bool keyOverlay = false;
    bool inputBorderOn = false;
    ARGB inputBorderColor = 0xFF22DD66;
    bool inputBgOn = true;
    ARGB inputBgColor = 0xFF000000;
    int inputBgOpacity = 45;
    int inputTextOpacity = 100;
    int inputPreset = 3;
    bool inputKeyVis[INPUT_KEY_COUNT];
    ARGB inputKeyColor[INPUT_KEY_COUNT];
    bool iRainbow = false;
    bool iGradient = false;
    int  iGradCount = 2;
    ARGB iGradColor[8] = { 0xFFFF9DD9, 0xFFACDFFF };
    float iGradPos[8]  = { 0.f, 1.f };

    Settings() {
        for (int i = 0; i < INPUT_KEY_COUNT; ++i) { inputKeyVis[i] = true; inputKeyColor[i] = 0xFF22DD66; }
    }

    ARGB bgColor = 0xFF000000;
    int  bgOpacity = 25;
    int  textOpacity = 100;
    bool netUseBits = true;
    bool vis[ST_COUNT]      = { true, true, true, true, true, true, true };
    ARGB statColor[ST_COUNT]= { 0xFF22DD66, 0xFFFF6B4A, 0xFF00E5FF, 0xFFFF9100,
                                0xFF7C5CFF, 0xFFFFD400, 0xFFFFFFFF };
    int  intervalMs = 1000;
    bool locked = true;
    bool fullWidth = false;
    int  preset = 0;
    int  customX = 200, customY = 200;
    int  pingHostIdx = 0;
    bool advanced = false;
    bool procList = false;
    bool smoothMotion = true;
    bool rainbow = false;
    bool gradient = false;
    int  gradCount = 2;
    ARGB gradColor[8] = { 0xFFFF9DD9, 0xFFACDFFF };
    float gradPos[8]  = { 0.f, 1.f };

    ARGB tBgColor = 0xFF000000;
    int  tBgOpacity = 25;
    int  tTextOpacity = 100;
    bool tVis[TF_COUNT]       = { true, true, true, true, true, true, true };
    ARGB tColor[TF_COUNT]     = { 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFF00E5FF,
                                  0xFFFFEA00, 0xFFFFEA00, 0xFFFF9100 };
    bool decimalSeconds = true;
    int  tIntervalMs = 100;
    bool tLocked = true;
    bool tFullWidth = false;
    int  tPreset = 0;
    int  tCustomX = 200, tCustomY = 600;
    wchar_t tzKey[128] = L"";
    bool tRainbow = false;
    bool tGradient = false;
    int  tGradCount = 2;
    ARGB tGradColor[8] = { 0xFFFF9DD9, 0xFFACDFFF };
    float tGradPos[8]  = { 0.f, 1.f };
};
extern Settings g_set;
void LoadSettings();
void SaveSettings();

inline const Skin& SK() { return SkinAt(g_set.skin); }

extern const ARGB kPalette[8];
extern const ARGB kBgPalette[6];
extern const wchar_t* kPingHosts[4];
extern const wchar_t* kPingNames[4];

// Tenkeyless (87-key ANSI) layout; x/y/w are in key units.
struct InputKeyDef { const wchar_t* label; int vk; float x, y, w; int vk2; };
extern const InputKeyDef kInputLayout[INPUT_KEY_COUNT];
extern const float kKbUnitsW, kKbUnitsH;

void ComputeKeyboardLayout(float totalW, float rowH, float gap, RectF* outRects, float* outTotalH = nullptr);

const wchar_t* T(const char* key);

extern float g_scale;
inline int   dp(float v) { return (int)(v * g_scale + 0.5f); }
inline float dpf(float v){ return v * g_scale; }

struct StatSnapshot {
    DWORD refreshHz = 0;
    int    pingMs = -1;
    double netBytesPerSec = 0;
    int    cpuPct = 0;
    int    gpuPct = 0;
    int    memPct = 0;
    double storageFreeGb = 0;
};
void   MetricsInit();
void   UpdatePing(bool enabled);
void   MetricsShutdown();
void   MetricsSample(StatSnapshot* out);
std::wstring FormatNetSpeed(double bytesPerSec, bool useBits);

struct TzItem {
    std::wstring key;
    std::wstring label;
    std::wstring search;
    int  offsetMin = 0;
};
const std::vector<TzItem>& TzList();
void TzNow(SYSTEMTIME* out);
const wchar_t* TzCurrentLabel();

extern Font *fTitle, *fSub, *fSection, *fCardTitle, *fCardSub, *fBtn, *fRow,
            *fSmall, *fMonoBold, *fMono, *fBig, *fPill, *fKo, *fKoStat;
void  UiInitFonts();
void  UiFreeFonts();

void  FillRR(Graphics& g, RectF r, float rad, ARGB c);
void  StrokeRR(Graphics& g, RectF r, float rad, ARGB c, float w = 1.f);
void  FillRRB(Graphics& g, RectF r, float rad, Brush* b);
void  StrokeRRB(Graphics& g, RectF r, float rad, Brush* b, float w = 1.f);
void  DrawTextFit(Graphics& g, const wchar_t* s, Font* f, Brush* b, RectF box);
void  DrawTextL(Graphics& g, const wchar_t* s, Font* f, ARGB c, float x, float y);
void  DrawTextB(Graphics& g, const wchar_t* s, Font* f, Brush* b, float x, float y);
void  DrawTextClip(Graphics& g, const wchar_t* s, Font* f, ARGB c, float x, float y, float maxW);
void  DrawTextC(Graphics& g, const wchar_t* s, Font* f, ARGB c, RectF box);
void  DrawTextR(Graphics& g, const wchar_t* s, Font* f, ARGB c, float right, float y);
float TextW(Graphics& g, const wchar_t* s, Font* f);
float TextH(Graphics& g, Font* f);
void  DrawTracked(Graphics& g, const wchar_t* s, Font* f, ARGB c, float x, float y, float track);

void  DrawSwitch(Graphics& g, RectF r, float progress, const Skin& s);
ARGB  DrawActionButton(Graphics& g, RectF r, float radius);
void  DrawSliderCtl(Graphics& g, RectF r, float t, const Skin& s);
void  DrawCheck(Graphics& g, RectF r, bool on, const Skin& s);
void  DrawSwatch(Graphics& g, RectF r, ARGB color, bool selected, const Skin& s);

void  IcoBolt(Graphics& g, RectF r, ARGB c);
void  IcoBars(Graphics& g, RectF r, ARGB c);
void  IcoClock(Graphics& g, RectF r, ARGB c);
void  IcoSliders(Graphics& g, RectF r, ARGB c);
void  IcoSparkle(Graphics& g, RectF r, ARGB c);
void  IcoChevron(Graphics& g, RectF r, ARGB c);
void  IcoBack(Graphics& g, RectF r, ARGB c);
void  IcoPlay(Graphics& g, RectF r, ARGB c);
void  IcoStop(Graphics& g, RectF r, ARGB c);
void  IcoGear(Graphics& g, RectF r, ARGB c);
void  IcoCrown(Graphics& g, RectF r, ARGB c);
void  IcoCheckMark(Graphics& g, RectF r, ARGB c);
void  IcoRainbow(Graphics& g, RectF r);
void  IcoSearch(Graphics& g, RectF r, ARGB c);
void  IcoClose(Graphics& g, RectF r, ARGB c);

inline ARGB WithA(ARGB c, int a) { return (ARGB)((c & 0x00FFFFFF) | ((ARGB)(a & 0xFF) << 24)); }

extern const ARGB kRainbowColors[9];
// Flow (rainbow / gradient) targets: 0 = perf bar, 1 = time bar, 2 = input overlay.
enum { FLOW_PERF = 0, FLOW_TIME = 1, FLOW_INPUT = 2 };
struct FlowCfg { bool* rainbow; bool* gradient; int* count; ARGB* colors; float* pos; };
FlowCfg FlowOf(int which);
bool  FlowEnabled(int which);
int   TimeTickMs();

struct Hist {
    static const int CAP = 60;
    float v[CAP] = {0};
    int   n = 0, head = 0;
    void  add(float x) { v[head] = x; head = (head + 1) % CAP; if (n < CAP) ++n; }
    float at(int i) const { return v[(head - n + i + CAP * 2) % CAP]; }
    float mn() const { if (!n) return 0; float m = at(0); for (int i=1;i<n;++i) m = (at(i) < m ? at(i) : m); return m; }
    float mx() const { if (!n) return 0; float m = at(0); for (int i=1;i<n;++i) m = (at(i) > m ? at(i) : m); return m; }
    float avg() const { if (!n) return 0; float s = 0; for (int i=0;i<n;++i) s += at(i); return s / n; }
};
extern Hist g_hist[ST_COUNT];
std::wstring StatValueOf(int i, const StatSnapshot& s);
const char*  StatKeyOf(int i);
void DrawSparkline(Graphics& g, RectF r, const Hist& h, ARGB color, Brush* flow);

struct ProcRow { std::wstring name; double value = 0; };
void SysInfoInit();
void SysInfoSampleProcesses();
const wchar_t* HwName(int stat);
const std::vector<ProcRow>& TopProcesses(int stat);

struct TaskRow { std::wstring name; double cpu = 0; double memBytes = 0; bool isApp = false; };
const std::vector<TaskRow>& TaskList();
int TaskCountApps();
int TaskCountBackground();


extern double g_netUpBps, g_netDownBps;
Brush* MakeFlowBrush(int which, int alpha, float widthPx = 0.f);
void  DrawGradientBar(Graphics& g, RectF r, const ARGB* colors, const float* pos, int n);

void OverlayInit(HINSTANCE hi);
void PerfOverlayShow(bool on);
void PerfOverlayExpand(bool on);
void TimeOverlayShow(bool on);
bool PerfOverlayRunning();
bool TimeOverlayRunning();
void OverlaysApplySettings();
void OverlayShutdown();
void InputOverlayApplySettings();

void DrawPerfBarContent(Graphics& g, float x, float y, float* outW, float* outH, const StatSnapshot& s);
void DrawTimeBarContent(Graphics& g, float x, float y, float* outW, float* outH);

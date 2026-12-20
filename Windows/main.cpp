#include "app.h"
#include <shellapi.h>
#include <string>
#include <algorithm>
#include <map>
#include <memory>

enum Page { PG_MAIN = 0, PG_PERF, PG_TIME, PG_APP, PG_PREMIUM, PG_TZ, PG_INPUT, PG_COUNT };
static Page  g_page = PG_MAIN;
static float g_scroll[PG_COUNT] = { 0 };
static float g_contentH = 0;
static HWND  g_hwnd = nullptr;
static StatSnapshot g_preview;

static bool g_reallyQuit = false;
static HANDLE g_singleton = nullptr;
struct Hit { int id; RectF r; };
static std::vector<Hit> g_hits;
static int  g_dragSlider = -1;
static RectF g_dragRect;

static bool g_keySel[INPUT_KEY_COUNT] = { false };
static bool AnyKeySelected() { for (bool b : g_keySel) if (b) return true; return false; }

enum {
    ID_NONE = 0,
    ID_APPSETTINGS = 1, ID_BACK, ID_PREMIUM,
    ID_PERF_SW, ID_PERF_START, ID_PERF_CFG,
    ID_TIME_SW, ID_TIME_START, ID_TIME_CFG,
    ID_NETBITS, ID_UNLOCK, ID_POS_TOP, ID_POS_BOT, ID_RESET,
    ID_TDECIMAL, ID_TUNLOCK, ID_TPOS_TOP, ID_TPOS_BOT, ID_TRESET,
    ID_OPT_CAPTURE, ID_OPT_TOPMOST,
    ID_SL_BGOP = 200, ID_SL_TXOP, ID_SL_TBGOP, ID_SL_TTXOP, ID_SL_INPUTOP, ID_SL_INPUTTXT,
    ID_SKIN = 300, ID_LANG = 320,
    ID_IV = 340, ID_TIV = 350,
    ID_PING = 360,
    ID_BARW = 380,
    ID_TBARW = 384,
    ID_TZ_ROW = 390, ID_TZ_SEARCH,
    ID_RAINBOW = 470, ID_GRADIENT, ID_GRAD_ADD, ID_ADVANCED, ID_SMOOTH,
    ID_TRAINBOW, ID_TGRADIENT, ID_TGRAD_ADD,
    ID_IRAINBOW = 480, ID_IGRADIENT, ID_IGRAD_ADD,
    ID_GRAD_BAR = 460, ID_TGRAD_BAR, ID_IGRAD_BAR,
    ID_PICK_OK = 400, ID_PICK_CANCEL, ID_PICK_SV, ID_PICK_HUE, ID_PICK_CLOSE,
    ID_PICK_FIELD = 410,
    ID_TZ_ITEM = 20000,
    ID_STATVIS = 1000,
    ID_STATCOL = 2000,
    ID_TVIS    = 3000,
    ID_TCOL    = 4000,
    ID_BGSW    = 5000,
    ID_TBGSW   = 5100
    ,ID_INPUT_KEYS = 600, ID_INPUT_SW, ID_INPUT_START, ID_INPUT_CFG
    ,ID_INPUT_BORDER = 610, ID_INPUT_BGON
    ,ID_INPUT_BORDERSW = 5200
    ,ID_INPUT_BGSW     = 5300
    ,ID_INPUT_POS = 660
    ,ID_INPUT_RESET = 670, ID_HIDE_KEYS, ID_SHOW_KEYS, ID_SHOW_ALL_KEYS
    ,ID_INPUT_KEY = 700
    ,ID_INPUT_COLOR = 800
};

// The UI timer runs only while a switch or page is in motion.
constexpr UINT_PTR kMotionTimer = 2;
constexpr int kSwitchMs = 170, kFadeMs = 200;
static ULONGLONG g_frameTime = 0;
static bool g_switchMoving = false;
static bool g_motionTimerOn = false;

static float Ease(ULONGLONG elapsed, int duration) {
    float t = std::min(1.f, (float)elapsed / duration);
    return t * t * (3.f - 2.f * t);
}

struct SwitchMotion {
    float from, target;
    ULONGLONG start;
    float position(ULONGLONG now) const {
        return from + (target - from) * Ease(now - start, kSwitchMs);
    }
};
static std::map<int, SwitchMotion> g_switches;

static float SwitchPosition(int id, bool on) {
    float target = on ? 1.f : 0.f;
    auto& sw = g_switches.try_emplace(id, SwitchMotion{target, target, g_frameTime}).first->second;
    float position = sw.position(g_frameTime);
    if (sw.target != target) sw = {position, target, g_frameTime};
    if (sw.from != target && g_frameTime - sw.start < kSwitchMs) g_switchMoving = true;
    return position;
}

static void Hits(int id, RectF r) { g_hits.push_back({ id, r }); }
static int  HitTest(float x, float y) {
    for (int i = (int)g_hits.size() - 1; i >= 0; --i)
        if (g_hits[i].r.Contains(x, y)) return g_hits[i].id;
    return ID_NONE;
}
static bool HitRect(int id, RectF* out) {
    for (auto& h : g_hits) if (h.id == id) { *out = h.r; return true; }
    return false;
}

static float LabelSection(Graphics& g, float x, float y, const wchar_t* t) {
    const Skin& s = SK();
    DrawTracked(g, t, fSection, s.textDim, x, y, dpf(1.3f));
    return y + TextH(g, fSection) + dpf(8.f);
}

static float RowToggle(Graphics& g, float x, float y, float w, const wchar_t* title,
                       const wchar_t* desc, bool on, int id) {
    const Skin& s = SK();
    float padX = dpf(14.f), padY = dpf(11.f);
    float swW = dpf(44.f), swH = dpf(25.f);
    float textW = w - padX * 2 - swW - dpf(12.f);
    float th = TextH(g, fRow);
    float dh = 0;
    RectF descBox;
    if (desc) {
        RectF box(0, 0, textW, 1000);
        RectF meas;
        StringFormat sf; sf.SetTrimming(StringTrimmingNone);
        g.MeasureString(desc, -1, fSmall, box, &sf, &meas);
        dh = meas.Height + dpf(3.f);
        descBox = RectF(x + padX, y + padY + th + dpf(3.f), textW, meas.Height);
    }
    float h = padY * 2 + th + dh;
    if (h < dpf(48.f)) h = dpf(48.f);
    RectF card(x, y, w, h);
    FillRR(g, card, dpf(12.f), s.card);
    StrokeRR(g, card, dpf(12.f), s.stroke, dpf(1.f));
    DrawTextL(g, title, fRow, s.text, x + padX, y + padY);
    if (desc) {
        SolidBrush b{Color(s.textDim)};
        StringFormat sf;
        g.DrawString(desc, -1, fSmall, descBox, &sf, &b);
    }
    RectF sw(x + w - padX - swW, y + (h - swH) / 2, swW, swH);
    DrawSwitch(g, sw, SwitchPosition(id, on), s);
    Hits(id, card);
    return y + h + dpf(10.f);
}

static float SegRow(Graphics& g, float x, float y, float w, const wchar_t** labels,
                    int n, int selected, int idBase, int perRow = 0, bool enabled = true) {
    const Skin& s = SK();
    if (perRow <= 0) perRow = n;
    float gap = dpf(8.f), hgt = dpf(38.f);
    int rows = (n + perRow - 1) / perRow;
    float bw = (w - gap * (perRow - 1)) / perRow;
    for (int i = 0; i < n; ++i) {
        int r = i / perRow, c = i % perRow;
        RectF b(x + c * (bw + gap), y + r * (hgt + gap), bw, hgt);
        bool sel = (i == selected);
        ARGB fill = sel ? s.accent : s.card;
        if (!enabled) fill = sel ? s.accentDim : s.card;
        FillRR(g, b, dpf(10.f), fill);
        if (!sel) StrokeRR(g, b, dpf(10.f), s.stroke, dpf(1.f));
        ARGB tc = sel ? s.onAccent : (enabled ? s.text : s.textDim);
        DrawTextC(g, labels[i], fBtn, tc, b);
        if (enabled) Hits(idBase + i, b);
    }
    return y + rows * (hgt + gap);
}

static float SliderRow(Graphics& g, float x, float y, float w, const wchar_t* label,
                       int value, int id) {
    const Skin& s = SK();
    wchar_t pct[16]; swprintf(pct, 16, L"%d%%", value);
    DrawTextL(g, label, fSmall, s.textDim, x, y);
    DrawTextR(g, pct, fSmall, s.text, x + w, y);
    y += TextH(g, fSmall) + dpf(6.f);
    RectF sl(x + dpf(9.f), y, w - dpf(18.f), dpf(22.f));
    DrawSliderCtl(g, sl, value / 100.f, s);
    Hits(id, RectF(x, y - dpf(4.f), w, dpf(30.f)));
    return y + dpf(28.f);
}

static float SwatchRow(Graphics& g, float x, float y, float w, const ARGB* colors, int n,
                       ARGB current, int idBase) {
    const Skin& s = SK();
    float d = dpf(26.f), gap = dpf(10.f);
    bool preset = false;
    for (int i = 0; i < n; ++i) {
        RectF r(x + i * (d + gap), y, d, d);
        bool sel = (colors[i] & 0xFFFFFF) == (current & 0xFFFFFF);
        preset = preset || sel;
        DrawSwatch(g, r, colors[i], sel, s);
        Hits(idBase + i, r);
    }
    RectF rb(x + n * (d + gap), y, d, d);
    IcoRainbow(g, rb);
    StrokeRR(g, rb, d / 2, preset ? s.stroke : s.accent, dpf(preset ? 1.f : 2.5f));
    Hits(idBase + n, rb);
    return y + d + dpf(12.f);
}

static float KeyboardGrid(Graphics& g, float x, float y, float w) {
    const Skin& s = SK();
    float pad = dpf(8.f), gap = dpf(3.f), rowH = dpf(21.f);
    static RectF rel[INPUT_KEY_COUNT]; float totalH = 0.f;
    ComputeKeyboardLayout(w - pad * 2, rowH, gap, rel, &totalH);
    RectF card(x, y, w, totalH + pad * 2);
    FillRR(g, card, dpf(12.f), s.card);
    StrokeRR(g, card, dpf(12.f), s.stroke, dpf(1.f));
    SolidBrush on{Color(s.text)}, off{Color(s.textDim)};
    for (int i = 0; i < INPUT_KEY_COUNT; ++i) {
        RectF b(x + pad + rel[i].X, y + pad + rel[i].Y, rel[i].Width, rel[i].Height);
        bool vis = g_set.inputKeyVis[i];
        bool sel = g_keySel[i];
        ARGB col = g_set.inputKeyColor[i];
        FillRR(g, b, dpf(4.f), vis ? WithA(col, 46) : s.card);
        StrokeRR(g, b, dpf(4.f), sel ? s.text : (vis ? col : s.stroke), sel ? dpf(2.f) : dpf(1.f));
        DrawTextFit(g, kInputLayout[i].label, fSmall, vis ? &on : &off, b);
        if (!vis) {
            Pen slash(Color(s.textDim), dpf(1.4f));
            g.DrawLine(&slash, b.X + gap, b.GetBottom() - gap, b.GetRight() - gap, b.Y + gap);
        }
        Hits(ID_INPUT_KEY + i, b);
    }
    return card.GetBottom() + dpf(12.f);
}

static float PageHeader(Graphics& g, float x, float y, float w, const wchar_t* title) {
    const Skin& s = SK();
    float d = dpf(30.f);
    RectF back(x, y, d, d);
    IcoBack(g, RectF(back.X + dpf(4.f), back.Y + dpf(4.f), d - dpf(8.f), d - dpf(8.f)), s.text);
    Hits(ID_BACK, RectF(x - dpf(6.f), y - dpf(6.f), d + dpf(12.f), d + dpf(12.f)));
    DrawTextL(g, title, fCardTitle, s.text, x + d + dpf(8.f), y + (d - TextH(g, fCardTitle)) / 2);
    return y + d + dpf(16.f);
}

static float PreviewBox(Graphics& g, float x, float y, float w, bool isTime) {
    const Skin& s = SK();
    float h = dpf(78.f);
    RectF box(x, y, w, h);
    FillRR(g, box, dpf(14.f), s.previewBg);
    StrokeRR(g, box, dpf(14.f), s.stroke, dpf(1.f));

    float cw = 0, chh = 0;
    Bitmap probe(1, 1, PixelFormat32bppARGB);
    Graphics mg(&probe);
    mg.SetTextRenderingHint(TextRenderingHintAntiAlias);
    if (isTime) DrawTimeBarContent(mg, 0, 0, &cw, &chh);
    else        DrawPerfBarContent(mg, 0, 0, &cw, &chh, g_preview);

    float padX = dpf(10.f), padY = dpf(4.f);
    float bw = cw + padX * 2, bh = chh + padY * 2;
    float maxW = w - dpf(20.f);
    float sc = (bw > maxW) ? (maxW / bw) : 1.f;
    bw *= sc; bh *= sc;
    RectF bar(x + (w - bw) / 2, y + (h - bh) / 2, bw, bh);
    ARGB bgc = isTime ? WithA(g_set.tBgColor, (int)(g_set.tBgOpacity * 2.55f))
                      : WithA(g_set.bgColor,  (int)(g_set.bgOpacity  * 2.55f));
    FillRR(g, bar, dpf(6.f) * sc, bgc);

    Matrix save; g.GetTransform(&save);
    g.TranslateTransform(bar.X, bar.Y);
    g.ScaleTransform(sc, sc);
    if (isTime) DrawTimeBarContent(g, padX, padY, nullptr, nullptr);
    else        DrawPerfBarContent(g, padX, padY, nullptr, nullptr, g_preview);
    g.SetTransform(&save);
    return y + h + dpf(22.f);
}


enum PickTarget { PT_NONE = 0, PT_STAT, PT_PERF_BG, PT_TFIELD, PT_TIME_BG,
                  PT_GRAD, PT_TGRAD, PT_INPUT_BORDER, PT_INPUT_BG, PT_INPUT_KEY, PT_IGRAD };

struct Picker {
    bool  open = false;
    int   target = PT_NONE;
    int   index = 0;
    float h = 0, sat = 1, val = 1;
    int   focus = -1;
    std::wstring buf[7];
    bool  dragSV = false, dragHue = false;
    RectF rSV, rHue;
};
static Picker g_pick;

static void RgbToHsv(ARGB c, float* h, float* s, float* v) {
    float r = ((c >> 16) & 0xFF) / 255.f, g = ((c >> 8) & 0xFF) / 255.f, b = (c & 0xFF) / 255.f;
    float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), d = mx - mn;
    *v = mx;
    *s = (mx <= 0.f) ? 0.f : d / mx;
    if (d <= 0.f) { *h = 0; return; }
    if (mx == r)      *h = 60.f * fmodf(((g - b) / d), 6.f);
    else if (mx == g) *h = 60.f * (((b - r) / d) + 2.f);
    else              *h = 60.f * (((r - g) / d) + 4.f);
    if (*h < 0) *h += 360.f;
}

static ARGB HsvToRgb(float h, float s, float v) {
    float c = v * s, x = c * (1 - fabsf(fmodf(h / 60.f, 2.f) - 1)), m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 60)       { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else              { r = c; b = x; }
    int R = (int)((r + m) * 255 + 0.5f), G = (int)((g + m) * 255 + 0.5f), B = (int)((b + m) * 255 + 0.5f);
    return 0xFF000000 | ((ARGB)R << 16) | ((ARGB)G << 8) | (ARGB)B;
}

static ARGB PickColor() { return HsvToRgb(g_pick.h, g_pick.sat, g_pick.val); }

static void PickSyncFields(int skip = -1) {
    ARGB c = PickColor();
    wchar_t b[16];
    if (skip != 0) { swprintf(b, 16, L"%02X%02X%02X", (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF); g_pick.buf[0] = b; }
    if (skip != 1) { swprintf(b, 16, L"%d", (c >> 16) & 0xFF); g_pick.buf[1] = b; }
    if (skip != 2) { swprintf(b, 16, L"%d", (c >> 8) & 0xFF);  g_pick.buf[2] = b; }
    if (skip != 3) { swprintf(b, 16, L"%d", c & 0xFF);         g_pick.buf[3] = b; }
    if (skip != 4) { swprintf(b, 16, L"%d", (int)(g_pick.h + 0.5f)); g_pick.buf[4] = b; }
    if (skip != 5) { swprintf(b, 16, L"%d", (int)(g_pick.sat * 100 + 0.5f)); g_pick.buf[5] = b; }
    if (skip != 6) { swprintf(b, 16, L"%d", (int)(g_pick.val * 100 + 0.5f)); g_pick.buf[6] = b; }
}

static void PickOpen(int target, int index, ARGB current) {
    g_pick.open = true;
    g_pick.target = target;
    g_pick.index = index;
    g_pick.focus = -1;
    RgbToHsv(current, &g_pick.h, &g_pick.sat, &g_pick.val);
    PickSyncFields();
}

static void PickCommitField(int i) {
    const std::wstring& t = g_pick.buf[i];
    if (t.empty()) return;
    if (i == 0) {
        if (t.size() != 6) return;
        ARGB v = (ARGB)wcstoul(t.c_str(), nullptr, 16);
        RgbToHsv(0xFF000000 | v, &g_pick.h, &g_pick.sat, &g_pick.val);
    } else if (i <= 3) {
        ARGB c = PickColor();
        int v = _wtoi(t.c_str()); if (v < 0) v = 0; if (v > 255) v = 255;
        int sh = (i == 1) ? 16 : (i == 2) ? 8 : 0;
        c = (c & ~((ARGB)0xFF << sh)) | ((ARGB)v << sh);
        RgbToHsv(c, &g_pick.h, &g_pick.sat, &g_pick.val);
    } else {
        int v = _wtoi(t.c_str()); if (v < 0) v = 0;
        if (i == 4) { if (v > 360) v = 360; g_pick.h = (float)(v % 360); }
        if (i == 5) { if (v > 100) v = 100; g_pick.sat = v / 100.f; }
        if (i == 6) { if (v > 100) v = 100; g_pick.val = v / 100.f; }
    }
    PickSyncFields(i);
}

static void PickApply() {
    ARGB c = PickColor();
    switch (g_pick.target) {
    case PT_STAT:    g_set.statColor[g_pick.index] = c; break;
    case PT_PERF_BG: g_set.bgColor = c; break;
    case PT_TFIELD:  g_set.tColor[g_pick.index] = c; break;
    case PT_TIME_BG: g_set.tBgColor = c; break;
    case PT_GRAD:    if (g_pick.index < 8) g_set.gradColor[g_pick.index] = c; break;
    case PT_TGRAD:   if (g_pick.index < 8) g_set.tGradColor[g_pick.index] = c; break;
    case PT_IGRAD:   if (g_pick.index < 8) g_set.iGradColor[g_pick.index] = c; break;
    case PT_INPUT_BORDER: g_set.inputBorderColor = c; break;
    case PT_INPUT_BG:     g_set.inputBgColor = c; break;
    case PT_INPUT_KEY:    for (int i = 0; i < INPUT_KEY_COUNT; ++i) if (g_keySel[i]) g_set.inputKeyColor[i] = c; break;
    }
    g_pick.open = false;
    SaveSettings();
    OverlaysApplySettings();
}

static void DrawPicker(Graphics& g, float cw, float chh) {
    const Skin& s = SK();
    SolidBrush scrim{Color(0xB0000000)};
    g.FillRectangle(&scrim, 0.f, 0.f, cw, chh);
    Hits(ID_PICK_CANCEL, RectF(0, 0, cw, chh));

    float w = std::min(dpf(320.f), cw - dpf(32.f));
    float pad = dpf(20.f);
    float cardH = dpf(508.f);
    float x = (cw - w) / 2, y = std::max(dpf(10.f), (chh - cardH) / 2);

    RectF card(x, y, w, cardH);
    FillRR(g, card, dpf(20.f), s.card);
    StrokeRR(g, card, dpf(20.f), s.stroke, dpf(1.f));
    Hits(ID_NONE, card);

    float ix = x + pad, iw = w - pad * 2, iy = y + pad;

    ARGB cur = PickColor();
    RectF sw(ix, iy, dpf(30.f), dpf(30.f));
    FillRR(g, sw, dpf(8.f), cur);
    StrokeRR(g, sw, dpf(8.f), s.stroke, dpf(1.f));
    DrawTextL(g, T("pick_color"), fCardTitle, s.text, sw.GetRight() + dpf(11.f),
              iy + (dpf(30.f) - TextH(g, fCardTitle)) / 2);
    RectF cls(ix + iw - dpf(26.f), iy + dpf(7.f), dpf(16.f), dpf(16.f));
    IcoClose(g, cls, s.textDim);
    Hits(ID_PICK_CLOSE, RectF(cls.X - dpf(8.f), cls.Y - dpf(8.f), dpf(32.f), dpf(32.f)));
    iy += dpf(48.f);

    float fieldH = dpf(150.f), hueW = dpf(22.f);
    RectF svr(ix, iy, iw - hueW - dpf(12.f), fieldH);
    g_pick.rSV = svr;
    {
        ARGB pure = HsvToRgb(g_pick.h, 1.f, 1.f);
        LinearGradientBrush hb(PointF(svr.X - 0.5f, svr.Y), PointF(svr.GetRight(), svr.Y),
                               Color(0xFFFFFFFF), Color(pure));
        g.FillRectangle(&hb, svr);
        LinearGradientBrush vb(PointF(svr.X, svr.Y - 0.5f), PointF(svr.X, svr.GetBottom()),
                               Color(0x00000000), Color(0xFF000000));
        g.FillRectangle(&vb, svr);
        StrokeRR(g, svr, dpf(6.f), s.stroke, dpf(1.f));
        float kx = svr.X + svr.Width * g_pick.sat;
        float ky = svr.Y + svr.Height * (1.f - g_pick.val);
        Pen ko(Color(0xFF000000), dpf(3.f)); g.DrawEllipse(&ko, kx - dpf(7.f), ky - dpf(7.f), dpf(14.f), dpf(14.f));
        Pen ki(Color(0xFFFFFFFF), dpf(1.8f)); g.DrawEllipse(&ki, kx - dpf(7.f), ky - dpf(7.f), dpf(14.f), dpf(14.f));
    }
    Hits(ID_PICK_SV, svr);

    RectF hue(svr.GetRight() + dpf(12.f), iy, hueW, fieldH);
    g_pick.rHue = hue;
    {
        LinearGradientBrush hb(PointF(hue.X, hue.Y - 0.5f), PointF(hue.X, hue.GetBottom()),
                               Color(0xFFFF0000), Color(0xFFFF0000));
        Color stops[7] = { Color(0xFFFF0000), Color(0xFFFFFF00), Color(0xFF00FF00),
                           Color(0xFF00FFFF), Color(0xFF0000FF), Color(0xFFFF00FF), Color(0xFFFF0000) };
        REAL pos[7] = { 0.f, 1.f/6, 2.f/6, 3.f/6, 4.f/6, 5.f/6, 1.f };
        hb.SetInterpolationColors(stops, pos, 7);
        GraphicsPath hp;
        float rr = hueW / 2;
        hp.AddArc(hue.X, hue.Y, hueW, hueW, 180, 180);
        hp.AddArc(hue.X, hue.GetBottom() - hueW, hueW, hueW, 0, 180);
        hp.CloseFigure();
        g.FillPath(&hb, &hp);
        float ky = hue.Y + hue.Height * (g_pick.h / 360.f);
        Pen ko(Color(0xFF000000), dpf(3.f));
        g.DrawEllipse(&ko, hue.X + rr - dpf(8.f), ky - dpf(8.f), dpf(16.f), dpf(16.f));
        Pen ki(Color(0xFFFFFFFF), dpf(1.8f));
        g.DrawEllipse(&ki, hue.X + rr - dpf(8.f), ky - dpf(8.f), dpf(16.f), dpf(16.f));
    }
    Hits(ID_PICK_HUE, hue);
    iy += fieldH + dpf(20.f);

    {
        float bh = dpf(62.f);
        RectF box(ix, iy, iw, bh);
        FillRR(g, box, dpf(10.f), s.bg);
        StrokeRR(g, box, dpf(10.f), s.stroke, dpf(1.f));
        RectF pv(ix + dpf(10.f), iy + dpf(10.f), dpf(42.f), dpf(42.f));
        FillRR(g, pv, dpf(8.f), cur);
        StrokeRR(g, pv, dpf(8.f), s.stroke, dpf(1.f));
        float tx = pv.GetRight() + dpf(13.f);
        DrawTextL(g, L"HTML  #", fMono, s.textDim, tx, iy + (bh - TextH(g, fMono)) / 2);
        tx += TextW(g, L"HTML  #", fMono) + dpf(4.f);
        bool foc = (g_pick.focus == 0);
        DrawTextL(g, g_pick.buf[0].c_str(), fMonoBold, s.text, tx, iy + (bh - TextH(g, fMonoBold)) / 2);
        if (foc) {
            float caret = tx + TextW(g, g_pick.buf[0].c_str(), fMonoBold) + dpf(1.f);
            SolidBrush cb{Color(s.accent)};
            g.FillRectangle(&cb, caret, iy + dpf(18.f), dpf(1.6f), bh - dpf(36.f));
        }
        Hits(ID_PICK_FIELD + 0, box);
        iy += bh + dpf(14.f);
    }

    const wchar_t* labels[6] = { L"R (Red)", L"G (Green)", L"B (Blue)",
                                 L"H (0-360)", L"S (0-100)", L"V (0-100)" };
    for (int row = 0; row < 2; ++row) {
        float gap = dpf(10.f), bw = (iw - gap * 2) / 3;
        for (int c = 0; c < 3; ++c) {
            int i = row * 3 + c;
            float bx = ix + c * (bw + gap);
            DrawTextL(g, labels[i], fMono, s.textDim, bx, iy);
            RectF box(bx, iy + dpf(16.f), bw, dpf(36.f));
            FillRR(g, box, dpf(8.f), s.bg);
            StrokeRR(g, box, dpf(8.f), (g_pick.focus == i + 1) ? s.accent : s.stroke, dpf(1.4f));
            DrawTextL(g, g_pick.buf[i + 1].c_str(), fMonoBold, s.text,
                      box.X + dpf(10.f), box.Y + (box.Height - TextH(g, fMonoBold)) / 2);
            if (g_pick.focus == i + 1) {
                float caret = box.X + dpf(10.f) + TextW(g, g_pick.buf[i + 1].c_str(), fMonoBold) + dpf(1.f);
                SolidBrush cb{Color(s.accent)};
                g.FillRectangle(&cb, caret, box.Y + dpf(8.f), dpf(1.6f), box.Height - dpf(16.f));
            }
            Hits(ID_PICK_FIELD + 1 + i, box);
        }
        iy += dpf(62.f);
    }

    iy += dpf(4.f);
    float gap = dpf(12.f), bw = (iw - gap) / 2, bh = dpf(46.f);
    RectF ok(ix, iy, bw, bh);
    ARGB okText = DrawActionButton(g, ok, dpf(12.f));
    DrawTextC(g, T("btn_ok"), fBtn, okText, ok);
    Hits(ID_PICK_OK, ok);
    RectF ca(ix + bw + gap, iy, bw, bh);
    FillRR(g, ca, dpf(12.f), s.card);
    StrokeRR(g, ca, dpf(12.f), s.accent, dpf(1.4f));
    DrawTextC(g, T("btn_cancel"), fBtn, s.accent, ca);
    Hits(ID_PICK_CANCEL, ca);
}


static int   g_gradDrag = -1;
static int   g_gradDragWhich = FLOW_PERF;
static RectF g_gradBarRect[3];
static const int kGradBarId[3] = { ID_GRAD_BAR, ID_TGRAD_BAR, ID_IGRAD_BAR };
static const int kGradAddId[3] = { ID_GRAD_ADD, ID_TGRAD_ADD, ID_IGRAD_ADD };
static const int kGradPick[3]  = { PT_GRAD, PT_TGRAD, PT_IGRAD };

static float GradEditor(Graphics& g, float x, float y, float w, int which) {
    const Skin& s = SK();
    FlowCfg fc = FlowOf(which);
    int    n  = *fc.count;
    ARGB*  cs = fc.colors;
    float* ps = fc.pos;

    float barH = dpf(26.f), handleR = dpf(9.f);
    float inset = handleR;
    RectF bar(x + inset, y, w - inset * 2, barH);
    DrawGradientBar(g, bar, cs, ps, n);
    StrokeRR(g, bar, dpf(8.f), s.stroke, dpf(1.f));
    g_gradBarRect[which] = bar;
    Hits(kGradBarId[which], RectF(bar.X - inset, y - dpf(4.f),
                                  bar.Width + inset * 2, barH + dpf(8.f)));
    for (int i = 0; i < n; ++i) {
        float hx = bar.X + bar.Width * ps[i];
        float cy = bar.Y + barH / 2;
        SolidBrush sh{Color(0x55000000)};
        g.FillEllipse(&sh, hx - handleR, cy - handleR + dpf(1.f), handleR * 2, handleR * 2);
        SolidBrush fb{Color(cs[i])};
        g.FillEllipse(&fb, hx - handleR, cy - handleR, handleR * 2, handleR * 2);
        Pen wp(Color(0xFFFFFFFF), dpf(2.f));
        g.DrawEllipse(&wp, hx - handleR, cy - handleR, handleR * 2, handleR * 2);
    }
    y += barH + dpf(10.f);

    float bw = dpf(96.f), bh = dpf(30.f);
    RectF add(x, y, bw, bh);
    FillRR(g, add, dpf(9.f), s.card);
    StrokeRR(g, add, dpf(9.f), s.stroke, dpf(1.f));
    DrawTextC(g, T("gradient_add"), fSmall, (n < 8) ? s.text : s.textDim, add);
    if (n < 8) Hits(kGradAddId[which], add);

    SolidBrush hb{Color(s.textDim)};
    StringFormat sf;
    RectF hbox(add.GetRight() + dpf(10.f), y, w - bw - dpf(10.f), dpf(40.f));
    RectF meas; g.MeasureString(T("gradient_hint"), -1, fSmall, hbox, &sf, &meas);
    g.DrawString(T("gradient_hint"), -1, fSmall, hbox, &sf, &hb);
    return y + std::max(bh, meas.Height) + dpf(16.f);
}

static void PageMain(Graphics& g, float W) {
    const Skin& s = SK();
    float pad = dpf(20.f), x = pad, w = W - pad * 2, y = dpf(14.f);

    float tile = dpf(44.f);
    RectF appTile(x, y, tile, tile);
    FillRR(g, appTile, dpf(13.f), s.accent);
    IcoBolt(g, RectF(x + dpf(11.f), y + dpf(10.f), tile - dpf(22.f), tile - dpf(20.f)), s.onAccent);

    float tx = x + tile + dpf(12.f);
    DrawTextL(g, T("app_name"), fTitle, s.text, tx, y + dpf(1.f));
    DrawTextL(g, T("main_subtitle"), fSub, s.textDim, tx, y + dpf(25.f));

    float chip = dpf(38.f);
    RectF cfg(x + w - chip, y + (tile - chip) / 2, chip, chip);
    FillRR(g, cfg, dpf(11.f), s.card);
    StrokeRR(g, cfg, dpf(11.f), s.stroke, dpf(1.f));
    IcoSliders(g, RectF(cfg.X + dpf(9.f), cfg.Y + dpf(10.f), chip - dpf(18.f), chip - dpf(20.f)), s.text);
    Hits(ID_APPSETTINGS, cfg);

    y += tile + dpf(22.f);
    y = LabelSection(g, x, y, T("section_overlays"));

    struct CardDef {
        const char* title; const char* desc; bool running;
        int swId, startId, cfgId; const char* startKey; const char* stopKey; const char* cfgKey;
        int icon;
    } cards[3] = {
        { "perf_card_title", "perf_card_desc", PerfOverlayRunning(),
          ID_PERF_SW, ID_PERF_START, ID_PERF_CFG, "start_perf", "stop_perf", "perf_settings", 0 },
        { "time_card_title", "time_card_desc", TimeOverlayRunning(),
          ID_TIME_SW, ID_TIME_START, ID_TIME_CFG, "start_time", "stop_time", "time_settings", 1 },
        { "input_card_title", "input_card_desc", g_set.keyOverlay,
          ID_INPUT_SW, ID_INPUT_START, ID_INPUT_CFG, "start_input", "stop_input", "input_settings", 0 }
    };

    for (int c = 0; c < 3; ++c) {
        CardDef& cd = cards[c];
        float rowH  = dpf(70.f);
        float btnH  = dpf(46.f);
        float cfgH  = dpf(52.f);
        float cardH = rowH + btnH + dpf(14.f) + dpf(1.f) + cfgH;
        RectF card(x, y, w, cardH);
        FillRR(g, card, dpf(16.f), s.card);
        StrokeRR(g, card, dpf(16.f), s.stroke, dpf(1.f));

        float it = dpf(38.f);
        RectF ico(x + dpf(16.f), y + (rowH - it) / 2, it, it);
        FillRR(g, ico, dpf(11.f), s.accent);
        RectF inner(ico.X + dpf(9.f), ico.Y + dpf(9.f), it - dpf(18.f), it - dpf(18.f));
        if (cd.icon == 0) IcoBars(g, inner, s.onAccent); else IcoClock(g, inner, s.onAccent);

        float txx = ico.GetRight() + dpf(12.f);
        DrawTextL(g, T(cd.title), fCardTitle, s.text, txx, y + dpf(18.f));
        DrawTextL(g, T(cd.desc), fCardSub, s.textDim, txx, y + dpf(38.f));

        float swW = dpf(46.f), swH = dpf(26.f);
        RectF sw(x + w - dpf(16.f) - swW, y + (rowH - swH) / 2, swW, swH);
        DrawSwitch(g, sw, SwitchPosition(cd.swId, cd.running), s);
        Hits(cd.swId, RectF(sw.X - dpf(8.f), sw.Y - dpf(8.f), swW + dpf(16.f), swH + dpf(16.f)));

        RectF btn(x + dpf(16.f), y + rowH, w - dpf(32.f), btnH);
        ARGB buttonText = DrawActionButton(g, btn, dpf(12.f));
        const wchar_t* lbl = T(cd.running ? cd.stopKey : cd.startKey);
        float lw = TextW(g, lbl, fBtn), ih = dpf(15.f);
        float startX = btn.X + (btn.Width - (lw + ih + dpf(9.f))) / 2;
        RectF ir(startX, btn.Y + (btnH - ih) / 2, ih, ih);
        if (cd.running) IcoStop(g, ir, buttonText); else IcoPlay(g, ir, buttonText);
        DrawTextL(g, lbl, fBtn, buttonText, startX + ih + dpf(9.f),
                  btn.Y + (btnH - TextH(g, fBtn)) / 2);
        Hits(cd.startId, btn);

        float dy = btn.GetBottom() + dpf(14.f);
        SolidBrush div{Color(s.stroke)};
        g.FillRectangle(&div, x, dy, w, dpf(1.f));

        RectF row(x, dy + dpf(1.f), w, cfgH);
        RectF gi(x + dpf(16.f), row.Y + (cfgH - dpf(17.f)) / 2, dpf(17.f), dpf(17.f));
        IcoGear(g, gi, s.textDim);
        DrawTextL(g, T(cd.cfgKey), fRow, s.text, gi.GetRight() + dpf(10.f),
                  row.Y + (cfgH - TextH(g, fRow)) / 2);
        IcoChevron(g, RectF(x + w - dpf(30.f), row.Y + (cfgH - dpf(18.f)) / 2, dpf(18.f), dpf(18.f)),
                   s.textDim);
        Hits(cd.cfgId, row);

        y += cardH + dpf(14.f);
    }

    y += dpf(6.f);
    float ph = dpf(62.f);
    RectF pc(x, y, w, ph);
    FillRR(g, pc, dpf(16.f), s.card);
    StrokeRR(g, pc, dpf(16.f), s.accent, dpf(1.f));
    float pt = dpf(34.f);
    RectF pti(x + dpf(14.f), y + (ph - pt) / 2, pt, pt);
    FillRR(g, pti, dpf(10.f), s.accent);
    IcoSparkle(g, RectF(pti.X + dpf(8.f), pti.Y + dpf(8.f), pt - dpf(16.f), pt - dpf(16.f)), s.onAccent);

    wchar_t priceBuf[24]; wcscpy(priceBuf, T("premium_price"));
    float pw = TextW(g, priceBuf, fPill) + dpf(24.f), phh = dpf(28.f);
    RectF pill(x + w - dpf(14.f) - pw, y + (ph - phh) / 2, pw, phh);
    FillRR(g, pill, dpf(9.f), s.accent);
    DrawTextC(g, priceBuf, fPill, s.onAccent, pill);

    float ptx = pti.GetRight() + dpf(12.f);
    DrawTextL(g, T("go_premium"), fCardTitle, s.text, ptx, y + dpf(13.f));
    {
        SolidBrush b{Color(s.textDim)};
        StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisCharacter);
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        RectF box(ptx, y + dpf(33.f), pill.X - ptx - dpf(10.f), dpf(20.f));
        g.DrawString(T("premium_desc"), -1, fSmall, box, &sf, &b);
    }
    Hits(ID_PREMIUM, pc);

    g_contentH = y + ph + dpf(20.f);
}

static const char* kStatLabelKeys[ST_COUNT] =
    { "lbl_hz", "lbl_ping", "lbl_net", "lbl_cpu", "lbl_gpu", "lbl_mem", "lbl_storage" };

static void PagePerf(Graphics& g, float W) {
    const Skin& s = SK();
    float pad = dpf(20.f), x = pad, w = W - pad * 2;
    float y = PageHeader(g, x, dpf(16.f), w, T("perf_title"));

    y = LabelSection(g, x, y, T("preview"));
    y = PreviewBox(g, x, y, w, false);

    y = LabelSection(g, x, y, T("background"));
    y = SliderRow(g, x, y, w, T("opacity"), g_set.bgOpacity, ID_SL_BGOP);
    y = SwatchRow(g, x, y, w, kBgPalette, 6, g_set.bgColor, ID_BGSW);
    y = SliderRow(g, x, y, w, T("text_opacity"), g_set.textOpacity, ID_SL_TXOP);
    y += dpf(10.f);

    y = RowToggle(g, x, y, w, T("net_unit_bits"), T("net_unit_bits_desc"),
                  g_set.netUseBits, ID_NETBITS);
    y += dpf(6.f);

    y = RowToggle(g, x, y, w, T("rainbow_text"), nullptr, g_set.rainbow, ID_RAINBOW);
    y = RowToggle(g, x, y, w, T("custom_gradient"), nullptr, g_set.gradient, ID_GRADIENT);
    if (g_set.gradient) y = GradEditor(g, x, y, w, false);
    y += dpf(4.f);

    y = LabelSection(g, x, y, T("text_colors"));
    if (FlowEnabled(false)) {
        SolidBrush nb{Color(s.textDim)};
        StringFormat nf;
        RectF nbox(x + dpf(2.f), y, w - dpf(4.f), dpf(40.f));
        RectF nm; g.MeasureString(T("flow_on_note"), -1, fSmall, nbox, &nf, &nm);
        g.DrawString(T("flow_on_note"), -1, fSmall, nbox, &nf, &nb);
        y += nm.Height + dpf(8.f);
    }
    {
        float rowH = dpf(40.f);
        RectF card(x, y, w, rowH * ST_COUNT + dpf(8.f));
        FillRR(g, card, dpf(12.f), s.card);
        StrokeRR(g, card, dpf(12.f), s.stroke, dpf(1.f));
        float ry = y + dpf(4.f);
        for (int i = 0; i < ST_COUNT; ++i) {
            float cb = dpf(19.f);
            RectF chk(x + dpf(12.f), ry + (rowH - cb) / 2, cb, cb);
            DrawCheck(g, chk, g_set.vis[i], s);
            Hits(ID_STATVIS + i, RectF(x, ry, dpf(86.f), rowH));
            DrawTextL(g, T(kStatLabelKeys[i]), fSmall,
                      g_set.vis[i] ? s.text : s.textDim,
                      chk.GetRight() + dpf(9.f), ry + (rowH - TextH(g, fSmall)) / 2);
            float d = dpf(17.f), gap = dpf(6.f);
            float sx = x + w - dpf(12.f) - (9 * d + 8 * gap);
            bool preset = false;
            for (int j = 0; j < 8; ++j) {
                RectF sw(sx + j * (d + gap), ry + (rowH - d) / 2, d, d);
                bool sel = (kPalette[j] & 0xFFFFFF) == (g_set.statColor[i] & 0xFFFFFF);
                preset = preset || sel;
                DrawSwatch(g, sw, kPalette[j], sel, s);
                Hits(ID_STATCOL + i * 10 + j, sw);
            }
            RectF rb(sx + 8 * (d + gap), ry + (rowH - d) / 2, d, d);
            IcoRainbow(g, rb);
            StrokeRR(g, rb, d / 2, preset ? s.stroke : s.accent, dpf(preset ? 1.f : 2.2f));
            Hits(ID_STATCOL + i * 10 + 8, rb);
            ry += rowH;
        }
        y = card.GetBottom() + dpf(18.f);
    }

    y = LabelSection(g, x, y, T("update_interval"));
    {
        const wchar_t* lbl[3] = { L"0.5s", L"1s", L"2s" };
        int sel = g_set.intervalMs <= 500 ? 0 : (g_set.intervalMs >= 2000 ? 2 : 1);
        y = SegRow(g, x, y, w, lbl, 3, sel, ID_IV) + dpf(12.f);
    }

    y = LabelSection(g, x, y, T("bar_width"));
    {
        const wchar_t* lbl[2] = { T("bar_wrap"), T("bar_full") };
        y = SegRow(g, x, y, w, lbl, 2, g_set.fullWidth ? 1 : 0, ID_BARW, 2) + dpf(14.f);
    }

    y = LabelSection(g, x, y, T("position"));
    y = RowToggle(g, x, y, w, T("unlock_drag"), nullptr, !g_set.locked, ID_UNLOCK);
    if (!g_set.locked) {
        SolidBrush b{Color(s.textDim)};
        StringFormat sf;
        RectF box(x + dpf(2.f), y, w - dpf(4.f), dpf(70.f));
        RectF meas; g.MeasureString(T("perf_unlock_hint"), -1, fSmall, box, &sf, &meas);
        g.DrawString(T("perf_unlock_hint"), -1, fSmall, box, &sf, &b);
        y += meas.Height + dpf(10.f);
    }
    {
        const wchar_t* lbl[2] = { T("pos_top"), T("pos_bottom") };
        y = SegRow(g, x, y, w, lbl, 2, g_set.preset, ID_POS_TOP, 2, g_set.locked) + dpf(10.f);
        SolidBrush b{Color(s.textDim)};
        StringFormat sf;
        RectF box(x + dpf(2.f), y, w - dpf(4.f), dpf(70.f));
        RectF meas; g.MeasureString(T("overlap_hint"), -1, fSmall, box, &sf, &meas);
        g.DrawString(T("overlap_hint"), -1, fSmall, box, &sf, &b);
        y += meas.Height + dpf(14.f);
    }

    y = LabelSection(g, x, y, T("ping_server"));
    y = SegRow(g, x, y, w, kPingNames, 4, g_set.pingHostIdx, ID_PING, 2) + dpf(14.f);

    y = LabelSection(g, x, y, T("advanced_title"));
    {
        SolidBrush b{Color(s.textDim)};
        StringFormat sf;
        RectF box(x + dpf(2.f), y, w - dpf(4.f), dpf(70.f));
        RectF meas; g.MeasureString(T("advanced_desc"), -1, fSmall, box, &sf, &meas);
        g.DrawString(T("advanced_desc"), -1, fSmall, box, &sf, &b);
        y += meas.Height + dpf(10.f);
    }
    y = RowToggle(g, x, y, w, T("advanced_enable"),
                  g_set.advanced ? T("advanced_warning") : nullptr,
                  g_set.advanced, ID_ADVANCED);
    if (g_set.advanced) {
        y = RowToggle(g, x, y, w, T("smooth_motion"), nullptr, g_set.smoothMotion, ID_SMOOTH);
    }
    y += dpf(8.f);

    {
        RectF btn(x, y, w, dpf(46.f));
        FillRR(g, btn, dpf(12.f), s.card);
        StrokeRR(g, btn, dpf(12.f), s.stroke, dpf(1.f));
        DrawTextC(g, T("reset_defaults"), fBtn, s.text, btn);
        Hits(ID_RESET, btn);
        y = btn.GetBottom();
    }
    g_contentH = y + dpf(24.f);
}

static const char* kTimeLabelKeys[TF_COUNT] =
    { "tf_month", "tf_day", "tf_year", "tf_weekday", "tf_hour", "tf_minute", "tf_second" };

static void PageTime(Graphics& g, float W) {
    const Skin& s = SK();
    float pad = dpf(20.f), x = pad, w = W - pad * 2;
    float y = PageHeader(g, x, dpf(16.f), w, T("time_title"));

    y = LabelSection(g, x, y, T("preview"));
    y = PreviewBox(g, x, y, w, true);

    y = LabelSection(g, x, y, T("background"));
    y = SliderRow(g, x, y, w, T("opacity"), g_set.tBgOpacity, ID_SL_TBGOP);
    y = SwatchRow(g, x, y, w, kBgPalette, 6, g_set.tBgColor, ID_TBGSW);
    y = SliderRow(g, x, y, w, T("text_opacity"), g_set.tTextOpacity, ID_SL_TTXOP);
    y += dpf(10.f);

    y = RowToggle(g, x, y, w, T("time_show_ms"), nullptr, g_set.decimalSeconds, ID_TDECIMAL);
    y += dpf(6.f);

    y = RowToggle(g, x, y, w, T("rainbow_text"), nullptr, g_set.tRainbow, ID_TRAINBOW);
    y = RowToggle(g, x, y, w, T("custom_gradient"), nullptr, g_set.tGradient, ID_TGRADIENT);
    if (g_set.tGradient) y = GradEditor(g, x, y, w, true);
    y += dpf(4.f);

    y = LabelSection(g, x, y, T("time_fields"));
    if (FlowEnabled(true)) {
        SolidBrush nb{Color(s.textDim)};
        StringFormat nf;
        RectF nbox(x + dpf(2.f), y, w - dpf(4.f), dpf(40.f));
        RectF nm; g.MeasureString(T("flow_on_note"), -1, fSmall, nbox, &nf, &nm);
        g.DrawString(T("flow_on_note"), -1, fSmall, nbox, &nf, &nb);
        y += nm.Height + dpf(8.f);
    }
    {
        float rowH = dpf(40.f);
        RectF card(x, y, w, rowH * TF_COUNT + dpf(8.f));
        FillRR(g, card, dpf(12.f), s.card);
        StrokeRR(g, card, dpf(12.f), s.stroke, dpf(1.f));
        float ry = y + dpf(4.f);
        for (int i = 0; i < TF_COUNT; ++i) {
            float cb = dpf(19.f);
            RectF chk(x + dpf(12.f), ry + (rowH - cb) / 2, cb, cb);
            DrawCheck(g, chk, g_set.tVis[i], s);
            Hits(ID_TVIS + i, RectF(x, ry, dpf(86.f), rowH));
            DrawTextL(g, T(kTimeLabelKeys[i]), fSmall,
                      g_set.tVis[i] ? s.text : s.textDim,
                      chk.GetRight() + dpf(9.f), ry + (rowH - TextH(g, fSmall)) / 2);
            float d = dpf(17.f), gap = dpf(6.f);
            float sx = x + w - dpf(12.f) - (9 * d + 8 * gap);
            bool preset = false;
            for (int j = 0; j < 8; ++j) {
                RectF sw(sx + j * (d + gap), ry + (rowH - d) / 2, d, d);
                bool sel = (kPalette[j] & 0xFFFFFF) == (g_set.tColor[i] & 0xFFFFFF);
                preset = preset || sel;
                DrawSwatch(g, sw, kPalette[j], sel, s);
                Hits(ID_TCOL + i * 10 + j, sw);
            }
            RectF rb(sx + 8 * (d + gap), ry + (rowH - d) / 2, d, d);
            IcoRainbow(g, rb);
            StrokeRR(g, rb, d / 2, preset ? s.stroke : s.accent, dpf(preset ? 1.f : 2.2f));
            Hits(ID_TCOL + i * 10 + 8, rb);
            ry += rowH;
        }
        y = card.GetBottom() + dpf(18.f);
    }

    y = LabelSection(g, x, y, T("update_interval"));
    {
        const wchar_t* lbl4[4] = { T("iv_frame"), L"0.1s", L"0.5s", L"1s" };
        const wchar_t* lbl3[3] = { L"0.1s", L"0.5s", L"1s" };
        if (g_set.decimalSeconds) {
            int sel = (g_set.tIntervalMs == 0) ? 0
                    : (g_set.tIntervalMs <= 100 ? 1 : (g_set.tIntervalMs >= 1000 ? 3 : 2));
            y = SegRow(g, x, y, w, lbl4, 4, sel, ID_TIV, 4) + dpf(12.f);
        } else {
            int sel = g_set.tIntervalMs <= 100 ? 0 : (g_set.tIntervalMs >= 1000 ? 2 : 1);
            y = SegRow(g, x, y, w, lbl3, 3, sel, ID_TIV + 1, 3) + dpf(12.f);
        }
    }

    y = LabelSection(g, x, y, T("bar_width"));
    {
        const wchar_t* lbl[2] = { T("bar_wrap"), T("bar_full") };
        y = SegRow(g, x, y, w, lbl, 2, g_set.tFullWidth ? 1 : 0, ID_TBARW, 2) + dpf(14.f);
    }

    y = LabelSection(g, x, y, T("position"));
    y = RowToggle(g, x, y, w, T("unlock_drag"), nullptr, !g_set.tLocked, ID_TUNLOCK);
    if (!g_set.tLocked) {
        SolidBrush b{Color(s.textDim)};
        StringFormat sf;
        RectF box(x + dpf(2.f), y, w - dpf(4.f), dpf(60.f));
        RectF meas; g.MeasureString(T("time_unlock_hint"), -1, fSmall, box, &sf, &meas);
        g.DrawString(T("time_unlock_hint"), -1, fSmall, box, &sf, &b);
        y += meas.Height + dpf(10.f);
    }
    {
        const wchar_t* lbl[2] = { T("pos_top"), T("pos_bottom") };
        y = SegRow(g, x, y, w, lbl, 2, g_set.tPreset, ID_TPOS_TOP, 2, g_set.tLocked) + dpf(10.f);
        SolidBrush b{Color(s.textDim)};
        StringFormat sf;
        RectF box(x + dpf(2.f), y, w - dpf(4.f), dpf(70.f));
        RectF meas; g.MeasureString(T("overlap_hint"), -1, fSmall, box, &sf, &meas);
        g.DrawString(T("overlap_hint"), -1, fSmall, box, &sf, &b);
        y += meas.Height + dpf(16.f);
    }

    y = LabelSection(g, x, y, T("time_zone"));
    {
        float h = dpf(48.f);
        RectF r(x, y, w, h);
        FillRR(g, r, dpf(12.f), s.card);
        StrokeRR(g, r, dpf(12.f), s.stroke, dpf(1.f));
        StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisCharacter);
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        SolidBrush tb{Color(s.text)};
        RectF box(x + dpf(14.f), y + (h - TextH(g, fRow)) / 2, w - dpf(52.f), dpf(24.f));
        g.DrawString(TzCurrentLabel(), -1, fRow, box, &sf, &tb);
        IcoChevron(g, RectF(x + w - dpf(30.f), y + (h - dpf(18.f)) / 2, dpf(18.f), dpf(18.f)), s.textDim);
        Hits(ID_TZ_ROW, r);
        y += h + dpf(18.f);
    }
    {
        RectF btn(x, y, w, dpf(46.f));
        FillRR(g, btn, dpf(12.f), s.card);
        StrokeRR(g, btn, dpf(12.f), s.stroke, dpf(1.f));
        DrawTextC(g, T("reset_defaults"), fBtn, s.text, btn);
        Hits(ID_TRESET, btn);
        y = btn.GetBottom();
    }
    g_contentH = y + dpf(24.f);
}

static void PageApp(Graphics& g, float W) {
    const Skin& s = SK();
    float pad = dpf(20.f), x = pad, w = W - pad * 2;
    float y = PageHeader(g, x, dpf(16.f), w, g_page == PG_INPUT ? T("input_settings") : T("settings_title"));

    if (g_page != PG_INPUT) {
    y = LabelSection(g, x, y, T("settings_skin"));
    {
        const wchar_t* names[SK_COUNT] = { T("skin_gamer"), T("skin_light"), T("skin_hud"),
                                          T("skin_mint"), T("skin_blue"), T("skin_lilac") };
        for (int i = 0; i < SK_COUNT; ++i) {
            float h = dpf(48.f);
            RectF r(x, y, w, h);
            bool sel = (g_set.skin == i);
            FillRR(g, r, dpf(12.f), sel ? s.accent : s.card);
            if (!sel) StrokeRR(g, r, dpf(12.f), s.stroke, dpf(1.f));
            const Skin& ps = SkinAt(i);
            float d = dpf(18.f);
            RectF dot(x + dpf(14.f), y + (h - d) / 2, d, d);
            FillRR(g, dot, d / 2, ps.bg);
            StrokeRR(g, dot, d / 2, ps.accent, dpf(3.f));
            DrawTextL(g, names[i], fRow, sel ? s.onAccent : s.text,
                      dot.GetRight() + dpf(12.f), y + (h - TextH(g, fRow)) / 2);
            if (sel) IcoCheckMark(g, RectF(x + w - dpf(32.f), y + (h - dpf(16.f)) / 2,
                                           dpf(16.f), dpf(16.f)), s.onAccent);
            Hits(ID_SKIN + i, r);
            y += h + dpf(8.f);
        }
        SolidBrush b{Color(s.textDim)};
        StringFormat sf;
        RectF box(x + dpf(2.f), y, w - dpf(4.f), dpf(44.f));
        RectF meas; g.MeasureString(T("settings_skin_desc"), -1, fSmall, box, &sf, &meas);
        g.DrawString(T("settings_skin_desc"), -1, fSmall, box, &sf, &b);
        y += meas.Height + dpf(20.f);
    }

    y = LabelSection(g, x, y, T("settings_language"));
    {
        const wchar_t* lbl[2] = { L"English", L"한국어" };
        Font* fnt[2] = { fBtn, fKo };
        float gap = dpf(8.f), hgt = dpf(38.f), bw = (w - gap) / 2;
        for (int i = 0; i < 2; ++i) {
            RectF b(x + i * (bw + gap), y, bw, hgt);
            bool sel = (g_set.lang == i);
            FillRR(g, b, dpf(10.f), sel ? s.accent : s.card);
            if (!sel) StrokeRR(g, b, dpf(10.f), s.stroke, dpf(1.f));
            DrawTextC(g, lbl[i], fnt[i], sel ? s.onAccent : s.text, b);
            Hits(ID_LANG + i, b);
        }
        y += hgt + dpf(16.f);
    }

    y = LabelSection(g, x, y, T("settings_options"));
    y = RowToggle(g, x, y, w, T("opt_hide_capture"), T("opt_hide_capture_d"),
                  g_set.hideOnCapture, ID_OPT_CAPTURE);
    y = RowToggle(g, x, y, w, T("opt_topmost"), T("opt_topmost_d"),
                  g_set.keepTopmost, ID_OPT_TOPMOST);
    }

    if (g_page != PG_INPUT) { g_contentH = y + dpf(44.f); return; }
    y += dpf(10.f);

    y = LabelSection(g, x, y, T("input_section"));
    y = RowToggle(g, x, y, w, T("input_keyboard"), T("input_keyboard_d"), g_set.keyOverlay, ID_INPUT_KEYS);
    y += dpf(4.f);

    y = LabelSection(g, x, y, T("input_border"));
    y = RowToggle(g, x, y, w, T("input_border"), T("input_border_d"), g_set.inputBorderOn, ID_INPUT_BORDER);
    y = SwatchRow(g, x, y, w, kPalette, 8, g_set.inputBorderColor, ID_INPUT_BORDERSW);

    y = LabelSection(g, x, y, T("input_bg"));
    y = RowToggle(g, x, y, w, T("input_bg"), T("input_bg_d"), g_set.inputBgOn, ID_INPUT_BGON);
    y = SwatchRow(g, x, y, w, kBgPalette, 6, g_set.inputBgColor, ID_INPUT_BGSW);
    y = SliderRow(g, x, y, w, T("input_opacity"), g_set.inputBgOpacity, ID_SL_INPUTOP);
    y = SliderRow(g, x, y, w, T("input_text_opacity"), g_set.inputTextOpacity, ID_SL_INPUTTXT);
    y += dpf(6.f);

    y = LabelSection(g, x, y, T("input_effects"));
    y = RowToggle(g, x, y, w, T("rainbow_text"), T("input_flow_d"), g_set.iRainbow, ID_IRAINBOW);
    y = RowToggle(g, x, y, w, T("custom_gradient"), nullptr, g_set.iGradient, ID_IGRADIENT);
    if (g_set.iGradient) y = GradEditor(g, x, y, w, FLOW_INPUT);
    y += dpf(6.f);

    y = LabelSection(g, x, y, T("input_layout"));
    {
        SolidBrush b{Color(s.textDim)};
        StringFormat sf;
        RectF box(x + dpf(2.f), y, w - dpf(4.f), dpf(50.f));
        std::wstring hintText = T("input_key_hint");
        if (FlowEnabled(FLOW_INPUT)) { hintText += L" "; hintText += T("flow_on_note"); }
        const wchar_t* hint = hintText.c_str();
        box.Height = dpf(140.f);
        RectF meas; g.MeasureString(hint, -1, fSmall, box, &sf, &meas);
        g.DrawString(hint, -1, fSmall, box, &sf, &b);
        y += meas.Height + dpf(10.f);
    }
    y = KeyboardGrid(g, x, y, w);
    const wchar_t* actions[] = {T("hide_keys"), T("show_keys"), T("show_all_keys")};
    float third = (w + dpf(8.f)) / 3.f;
    SegRow(g, x, y, third * 2 - dpf(8.f), actions, 2, -1, ID_HIDE_KEYS, 2, AnyKeySelected());
    y = SegRow(g, x + third * 2, y, third - dpf(8.f), actions + 2, 1, -1, ID_SHOW_ALL_KEYS) + dpf(6.f);
    DrawTextL(g, T("input_key_color"), fSmall, s.textDim, x, y); y += TextH(g, fSmall) + dpf(8.f);
    {
        float d = dpf(26.f), gap = dpf(10.f);
        bool anySel = AnyKeySelected();
        for (int i = 0; i < 8; ++i) {
            RectF sw(x + i * (d + gap), y, d, d);
            DrawSwatch(g, sw, kPalette[i], false, s);
            if (!anySel) { SolidBrush ob{Color(WithA(s.bg, 140))}; g.FillEllipse(&ob, sw); }
            Hits(ID_INPUT_COLOR + i, sw);
        }
        RectF rb(x + 8 * (d + gap), y, d, d);
        IcoRainbow(g, rb);
        StrokeRR(g, rb, d / 2, s.stroke, dpf(1.f));
        Hits(ID_INPUT_COLOR + 8, rb);
        y += d + dpf(16.f);
    }


    y = LabelSection(g, x, y, T("input_position"));
    { const wchar_t* p[4]={L"Top left",L"Top right",L"Bottom left",L"Bottom right"}; if(g_set.lang==1){p[0]=L"왼쪽 위";p[1]=L"오른쪽 위";p[2]=L"왼쪽 아래";p[3]=L"오른쪽 아래";} y=SegRow(g,x,y,w,p,4,g_set.inputPreset,ID_INPUT_POS,4)+dpf(14.f); }

    {
        RectF btn(x, y, w, dpf(46.f));
        FillRR(g, btn, dpf(12.f), s.card);
        StrokeRR(g, btn, dpf(12.f), s.stroke, dpf(1.f));
        DrawTextC(g, T("reset_defaults"), fBtn, s.text, btn);
        Hits(ID_INPUT_RESET, btn);
        y = btn.GetBottom() + dpf(10.f);
    }

    DrawTextC(g, T("version"), fSmall, s.textDim, RectF(x, y, w, dpf(20.f)));
    g_contentH = y + dpf(44.f);
}

static void PagePremium(Graphics& g, float W) {
    const Skin& s = SK();
    float pad = dpf(20.f), x = pad, w = W - pad * 2;
    float y = PageHeader(g, x, dpf(16.f), w, T("premium_title"));

    float badge = dpf(54.f);
    RectF b(x + (w - badge) / 2, y + dpf(6.f), badge, badge);
    FillRR(g, b, dpf(16.f), s.accent);
    IcoCrown(g, RectF(b.X + dpf(13.f), b.Y + dpf(15.f), badge - dpf(26.f), badge - dpf(30.f)), s.onAccent);
    y = b.GetBottom() + dpf(14.f);

    DrawTextC(g, T("premium_title"), fBig, s.text, RectF(x, y, w, dpf(32.f)));
    y += dpf(38.f);
    {
        const wchar_t* tag = T("premium_onetime");
        float tw = TextW(g, tag, fSection) + dpf(20.f);
        RectF pill(x + (w - tw) / 2, y, tw, dpf(22.f));
        FillRR(g, pill, dpf(11.f), s.accent);
        DrawTextC(g, tag, fSection, s.onAccent, pill);
        y += dpf(32.f);
    }
    {
        SolidBrush br{Color(s.textDim)};
        StringFormat sf; sf.SetAlignment(StringAlignmentCenter);
        RectF box(x, y, w, dpf(44.f));
        RectF meas; g.MeasureString(T("premium_sub"), -1, fSmall, box, &sf, &meas);
        g.DrawString(T("premium_sub"), -1, fSmall, box, &sf, &br);
        y += meas.Height + dpf(20.f);
    }

    struct F { const char* t; const char* d; } feats[4] = {
        { "feat_ads_t", "feat_ads_d" },
        { "feat_rainbow_t", "feat_rainbow_d" },
        { "feat_gradient_t", "feat_gradient_d" },
        { "feat_ping_t", "feat_ping_d" }
    };
    for (auto& f : feats) {
        float h = dpf(58.f);
        RectF r(x, y, w, h);
        FillRR(g, r, dpf(12.f), s.card);
        StrokeRR(g, r, dpf(12.f), s.stroke, dpf(1.f));
        float d = dpf(22.f);
        IcoCheckMark(g, RectF(x + dpf(16.f), y + (h - d) / 2, d, d), s.accent);
        DrawTextL(g, T(f.t), fRow, s.text, x + dpf(50.f), y + dpf(13.f));
        DrawTextL(g, T(f.d), fSmall, s.textDim, x + dpf(50.f), y + dpf(33.f));
        y += h + dpf(10.f);
    }

    y += dpf(8.f);
    RectF cta(x, y, w, dpf(50.f));
    ARGB ctaText = DrawActionButton(g, cta, dpf(14.f));
    DrawTextC(g, T("premium_cta"), fBtn, ctaText, cta);
    g_contentH = cta.GetBottom() + dpf(28.f);
}


static std::wstring g_tzQuery;
static bool         g_tzFocus = false;

static void PageTz(Graphics& g, float W) {
    const Skin& s = SK();
    float pad = dpf(20.f), x = pad, w = W - pad * 2;
    float y = PageHeader(g, x, dpf(16.f), w, T("time_zone"));

    {
        float h = dpf(42.f);
        RectF box(x, y, w, h);
        FillRR(g, box, dpf(11.f), s.card);
        StrokeRR(g, box, dpf(11.f), g_tzFocus ? s.accent : s.stroke, dpf(1.4f));
        IcoSearch(g, RectF(x + dpf(13.f), y + (h - dpf(16.f)) / 2, dpf(16.f), dpf(16.f)), s.textDim);
        float tx = x + dpf(38.f);
        if (g_tzQuery.empty() && !g_tzFocus)
            DrawTextL(g, T("tz_search"), fRow, s.textDim, tx, y + (h - TextH(g, fRow)) / 2);
        else {
            DrawTextL(g, g_tzQuery.c_str(), fRow, s.text, tx, y + (h - TextH(g, fRow)) / 2);
            if (g_tzFocus) {
                SolidBrush cb{Color(s.accent)};
                g.FillRectangle(&cb, tx + TextW(g, g_tzQuery.c_str(), fRow) + dpf(1.f),
                                y + dpf(11.f), dpf(1.6f), h - dpf(22.f));
            }
        }
        Hits(ID_TZ_SEARCH, box);
        y += h + dpf(12.f);
    }

    const auto& list = TzList();
    std::wstring q = g_tzQuery;
    for (auto& c : q) c = (wchar_t)towlower(c);
    float rowH = dpf(46.f);
    int shown = 0;
    for (size_t i = 0; i < list.size(); ++i) {
        const TzItem& it = list[i];
        if (!q.empty() && it.search.find(q) == std::wstring::npos) continue;
        bool sel = (it.key == g_set.tzKey);
        RectF r(x, y, w, rowH);
        FillRR(g, r, dpf(10.f), sel ? s.accent : s.card);
        if (!sel) StrokeRR(g, r, dpf(10.f), s.stroke, dpf(1.f));
        StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisCharacter);
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        SolidBrush tb{Color(sel ? s.onAccent : s.text)};
        RectF box(x + dpf(14.f), y + (rowH - TextH(g, fRow)) / 2, w - dpf(50.f), dpf(24.f));
        g.DrawString(it.label.c_str(), -1, fRow, box, &sf, &tb);
        if (sel) IcoCheckMark(g, RectF(x + w - dpf(32.f), y + (rowH - dpf(16.f)) / 2,
                                       dpf(16.f), dpf(16.f)), s.onAccent);
        Hits(ID_TZ_ITEM + (int)i, r);
        y += rowH + dpf(8.f);
        ++shown;
    }
    if (shown == 0) {
        DrawTextC(g, T("tz_search"), fSmall, s.textDim, RectF(x, y, w, dpf(40.f)));
        y += dpf(40.f);
    }
    g_contentH = y + dpf(20.f);
}

static void DrawPage(Bitmap& back, int cw, int chh) {
    const Skin& s = SK();
    Graphics g(&back);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    if (s.bgTop) {
        LinearGradientBrush bg(PointF(0, 0), PointF(cw * .28f, chh * .87f), Color(s.bgTop), Color(s.bg));
        bg.SetWrapMode(WrapModeTileFlipXY);
        g.FillRectangle(&bg, 0, 0, cw, chh);
    } else {
        g.Clear(Color(s.bg));
    }

    g_hits.clear();
    g.TranslateTransform(0, -g_scroll[g_page]);
    switch (g_page) {
    case PG_MAIN:    PageMain(g, (float)cw); break;
    case PG_PERF:    PagePerf(g, (float)cw); break;
    case PG_TIME:    PageTime(g, (float)cw); break;
    case PG_APP:     PageApp(g, (float)cw); break;
    case PG_PREMIUM: PagePremium(g, (float)cw); break;
    case PG_TZ:      PageTz(g, (float)cw); break;
    case PG_INPUT:   PageApp(g, (float)cw); break;
    default: break;
    }
    g.ResetTransform();
    for (auto& h : g_hits) h.r.Y -= g_scroll[g_page];

    if (g_pick.open) {
        g_hits.clear();
        DrawPicker(g, (float)cw, (float)chh);
    }

    if (g_contentH > chh) {
        float th = chh * (chh / g_contentH);
        if (th < dpf(30.f)) th = dpf(30.f);
        float ty = (chh - th) * (g_scroll[g_page] / (g_contentH - chh));
        FillRR(g, RectF(cw - dpf(5.f), ty, dpf(3.f), th), dpf(1.5f), WithA(s.textDim, 110));
    }

}

// Keep the last composited image so even a quick back navigation starts
// from exactly what was on screen. Only the destination builds hit regions.
static std::unique_ptr<Bitmap> g_frame, g_fadeFrom;
static ULONGLONG g_fadeStarted = 0;
static Page g_drawnPage = PG_COUNT;
static int g_drawnSkin = -1;
static bool g_drawnPicker = false;

static void StopUiMotion() {
    if (g_motionTimerOn) KillTimer(g_hwnd, kMotionTimer);
    g_motionTimerOn = false;
    g_switches.clear();
    g_switchMoving = false;
    g_frame.reset();
    g_fadeFrom.reset();
    g_drawnPage = PG_COUNT;
}

static void PaintWindow(HDC hdc, int cw, int chh, ULONGLONG now) {
    if (cw <= 0 || chh <= 0) return;
    if (g_frame && (g_frame->GetWidth() != (UINT)cw || g_frame->GetHeight() != (UINT)chh))
        StopUiMotion();
    bool pageChanged = g_drawnPage != g_page;
    if (pageChanged) g_switches.clear();
    if (g_frame && (pageChanged || g_drawnSkin != g_set.skin || g_drawnPicker != g_pick.open)) {
        g_fadeFrom = std::move(g_frame);
        g_fadeStarted = now;
    }
    g_drawnPage = g_page;
    g_drawnSkin = g_set.skin;
    g_drawnPicker = g_pick.open;
    g_frameTime = now;
    g_switchMoving = false;
    if (!g_frame) g_frame.reset(new Bitmap(cw, chh, PixelFormat32bppRGB));
    DrawPage(*g_frame, cw, chh);
    if (g_fadeFrom) {
        float t = Ease(now - g_fadeStarted, kFadeMs);
        if (t >= 1.f) {
            g_fadeFrom.reset();
        } else {
            ColorMatrix fade{};
            for (int i = 0; i < 5; ++i) fade.m[i][i] = 1.f;
            fade.m[3][3] = 1.f - t;
            ImageAttributes attr;
            attr.SetColorMatrix(&fade);
            Graphics blend(g_frame.get());
            blend.DrawImage(g_fadeFrom.get(), Rect(0, 0, cw, chh), 0, 0, cw, chh, UnitPixel, &attr);
        }
    }
    Graphics screen(hdc);
    screen.DrawImage(g_frame.get(), 0, 0, cw, chh);
    bool running = g_switchMoving || g_fadeFrom != nullptr;
    if (running && !g_motionTimerOn && g_hwnd)
        g_motionTimerOn = SetTimer(g_hwnd, kMotionTimer, 15, nullptr) != 0;
    else if (!running && g_motionTimerOn) {
        KillTimer(g_hwnd, kMotionTimer);
        g_motionTimerOn = false;
    }
}

static void ClampScroll() {
    RECT rc; GetClientRect(g_hwnd, &rc);
    float maxS = g_contentH - (float)(rc.bottom - rc.top);
    if (maxS < 0) maxS = 0;
    if (g_scroll[g_page] > maxS) g_scroll[g_page] = maxS;
    if (g_scroll[g_page] < 0) g_scroll[g_page] = 0;
}

static void ResetPerfDefaults() {
    Settings d;
    g_set.bgColor = d.bgColor; g_set.bgOpacity = d.bgOpacity;
    g_set.textOpacity = d.textOpacity; g_set.netUseBits = d.netUseBits;
    for (int i = 0; i < ST_COUNT; ++i) { g_set.vis[i] = d.vis[i]; g_set.statColor[i] = d.statColor[i]; }
    g_set.intervalMs = d.intervalMs; g_set.locked = d.locked; g_set.preset = d.preset;
    g_set.fullWidth = d.fullWidth;
    g_set.procList = false;
    g_set.advanced = d.advanced; g_set.smoothMotion = d.smoothMotion;
    g_set.rainbow = d.rainbow; g_set.gradient = d.gradient;
    g_set.gradCount = d.gradCount;
    for (int i = 0; i < 8; ++i) { g_set.gradColor[i] = d.gradColor[i]; g_set.gradPos[i] = d.gradPos[i]; }
    g_set.pingHostIdx = d.pingHostIdx;
}
static void ResetTimeDefaults() {
    Settings d;
    g_set.tBgColor = d.tBgColor; g_set.tBgOpacity = d.tBgOpacity;
    g_set.tTextOpacity = d.tTextOpacity; g_set.decimalSeconds = d.decimalSeconds;
    for (int i = 0; i < TF_COUNT; ++i) { g_set.tVis[i] = d.tVis[i]; g_set.tColor[i] = d.tColor[i]; }
    g_set.tIntervalMs = d.tIntervalMs; g_set.tLocked = d.tLocked; g_set.tPreset = d.tPreset;
    g_set.tFullWidth = d.tFullWidth; g_set.tzKey[0] = 0;
    g_set.tRainbow = d.tRainbow; g_set.tGradient = d.tGradient;
    g_set.tGradCount = d.tGradCount;
    for (int i = 0; i < 8; ++i) { g_set.tGradColor[i] = d.tGradColor[i]; g_set.tGradPos[i] = d.tGradPos[i]; }
}

static int GradWhichOfBar(int id) {
    for (int i = 0; i < 3; ++i) if (kGradBarId[i] == id) return i;
    return -1;
}

static int GradHandleAt(int which, float mx, float my) {
    RectF bar = g_gradBarRect[which];
    if (bar.Width <= 0) return -1;
    FlowCfg fc = FlowOf(which);
    int n = *fc.count;
    const float* ps = fc.pos;
    float best = dpf(14.f); int hit = -1;
    for (int i = 0; i < n; ++i) {
        float hx = bar.X + bar.Width * ps[i];
        float d = fabsf(mx - hx);
        if (d < best) { best = d; hit = i; }
    }
    return hit;
}

static void GradAddStop(int which) {
    FlowCfg fc = FlowOf(which);
    int& n     = *fc.count;
    ARGB* cs   = fc.colors;
    float* ps  = fc.pos;
    if (n >= 8) return;
    float bestGap = -1, at = 0.5f;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            if (ps[j] <= ps[i]) continue;
            bool between = true;
            for (int k = 0; k < n; ++k)
                if (ps[k] > ps[i] && ps[k] < ps[j]) { between = false; break; }
            if (between && ps[j] - ps[i] > bestGap) { bestGap = ps[j] - ps[i]; at = (ps[i] + ps[j]) / 2; }
        }
    cs[n] = 0xFFFFFFFF;
    ps[n] = at;
    ++n;
}

static void GradDeleteStop(int which, int i) {
    FlowCfg fc = FlowOf(which);
    int& n    = *fc.count;
    ARGB* cs  = fc.colors;
    float* ps = fc.pos;
    if (n <= 2 || i < 0 || i >= n) return;
    for (int k = i; k < n - 1; ++k) { cs[k] = cs[k + 1]; ps[k] = ps[k + 1]; }
    --n;
}

static void HandleClick(int id, float mx, float my) {
    bool changed = true;
    if (id >= ID_SKIN && id < ID_SKIN + SK_COUNT) {
        g_set.skin = id - ID_SKIN;
    } else if (id >= ID_TZ_ITEM) {
        const auto& list = TzList();
        size_t i = (size_t)(id - ID_TZ_ITEM);
        if (i < list.size()) {
            wcsncpy(g_set.tzKey, list[i].key.c_str(), 127);
            g_set.tzKey[127] = 0;
            g_page = PG_TIME;
            g_tzFocus = false;
            g_tzQuery.clear();
        }
    } else if (id >= ID_STATCOL && id < ID_STATCOL + 100) {
        int i = (id - ID_STATCOL) / 10, j = (id - ID_STATCOL) % 10;
        if (j == 8) { PickOpen(PT_STAT, i, g_set.statColor[i]); changed = false; }
        else        g_set.statColor[i] = kPalette[j];
    } else if (id >= ID_TCOL && id < ID_TCOL + 100) {
        int i = (id - ID_TCOL) / 10, j = (id - ID_TCOL) % 10;
        if (j == 8) { PickOpen(PT_TFIELD, i, g_set.tColor[i]); changed = false; }
        else        g_set.tColor[i] = kPalette[j];
    } else if (id >= ID_STATVIS && id < ID_STATVIS + ST_COUNT) {
        int i = id - ID_STATVIS; g_set.vis[i] = !g_set.vis[i];
    } else if (id >= ID_TVIS && id < ID_TVIS + TF_COUNT) {
        int i = id - ID_TVIS; g_set.tVis[i] = !g_set.tVis[i];
    } else if (id >= ID_INPUT_KEY && id < ID_INPUT_KEY + INPUT_KEY_COUNT) {
        int i = id - ID_INPUT_KEY;
        bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        if (ctrl) {
            g_keySel[i] = !g_keySel[i];
        } else {
            bool wasOnlySel = g_keySel[i] && AnyKeySelected() &&
                               [&]{ for (int k = 0; k < INPUT_KEY_COUNT; ++k) if (k != i && g_keySel[k]) return false; return true; }();
            for (bool& b : g_keySel) b = false;
            g_keySel[i] = !wasOnlySel;
        }
        changed = false;
    } else if (id >= ID_INPUT_COLOR && id < ID_INPUT_COLOR + 9) {
        int j = id - ID_INPUT_COLOR;
        if (j == 8) {
            for (int i = 0; i < INPUT_KEY_COUNT; ++i) {
                if (g_keySel[i]) { PickOpen(PT_INPUT_KEY, i, g_set.inputKeyColor[i]); break; }
            }
            changed = false;
        }
        else if (AnyKeySelected()) { for (int i = 0; i < INPUT_KEY_COUNT; ++i) if (g_keySel[i]) g_set.inputKeyColor[i] = kPalette[j]; }
        else changed = false;
    } else if (id >= ID_INPUT_BORDERSW && id < ID_INPUT_BORDERSW + 9) {
        int j = id - ID_INPUT_BORDERSW;
        if (j == 8) { PickOpen(PT_INPUT_BORDER, 0, g_set.inputBorderColor); changed = false; }
        else        g_set.inputBorderColor = kPalette[j];
    } else if (id >= ID_INPUT_BGSW && id < ID_INPUT_BGSW + 7) {
        int j = id - ID_INPUT_BGSW;
        if (j == 6) { PickOpen(PT_INPUT_BG, 0, g_set.inputBgColor); changed = false; }
        else        g_set.inputBgColor = kBgPalette[j];
    } else if (id >= ID_BGSW && id < ID_BGSW + 7) {
        int j = id - ID_BGSW;
        if (j == 6) { PickOpen(PT_PERF_BG, 0, g_set.bgColor); changed = false; }
        else        g_set.bgColor = kBgPalette[j];
    } else if (id >= ID_TBGSW && id < ID_TBGSW + 7) {
        int j = id - ID_TBGSW;
        if (j == 6) { PickOpen(PT_TIME_BG, 0, g_set.tBgColor); changed = false; }
        else        g_set.tBgColor = kBgPalette[j];
    } else if (id >= ID_PICK_FIELD && id < ID_PICK_FIELD + 7) {
        if (g_pick.focus >= 0) PickCommitField(g_pick.focus);
        PickSyncFields();
        g_pick.focus = id - ID_PICK_FIELD;
        changed = false;
    } else switch (id) {
    case ID_PICK_OK:     PickApply(); break;
    case ID_PICK_CANCEL:
    case ID_PICK_CLOSE:  g_pick.open = false; break;
    case ID_TZ_ROW:      g_page = PG_TZ; g_scroll[PG_TZ] = 0; changed = false; break;
    case ID_RAINBOW:     g_set.rainbow = !g_set.rainbow;
                         if (g_set.rainbow) g_set.gradient = false; break;
    case ID_GRADIENT:    g_set.gradient = !g_set.gradient;
                         if (g_set.gradient) g_set.rainbow = false; break;
    case ID_TRAINBOW:    g_set.tRainbow = !g_set.tRainbow;
                         if (g_set.tRainbow) g_set.tGradient = false; break;
    case ID_TGRADIENT:   g_set.tGradient = !g_set.tGradient;
                         if (g_set.tGradient) g_set.tRainbow = false; break;
    case ID_IRAINBOW:    g_set.iRainbow = !g_set.iRainbow;
                         if (g_set.iRainbow) g_set.iGradient = false; break;
    case ID_IGRADIENT:   g_set.iGradient = !g_set.iGradient;
                         if (g_set.iGradient) g_set.iRainbow = false; break;
    case ID_ADVANCED:    g_set.advanced = !g_set.advanced; break;
    case ID_SMOOTH:      g_set.smoothMotion = !g_set.smoothMotion; break;
    case ID_GRAD_ADD:    GradAddStop(FLOW_PERF); break;
    case ID_TGRAD_ADD:   GradAddStop(FLOW_TIME); break;
    case ID_IGRAD_ADD:   GradAddStop(FLOW_INPUT); break;
    case ID_TZ_SEARCH:   g_tzFocus = true; changed = false; break;
    case ID_BARW + 0:    g_set.fullWidth = false; break;
    case ID_BARW + 1:    g_set.fullWidth = true; break;
    case ID_TBARW + 0:   g_set.tFullWidth = false; break;
    case ID_TBARW + 1:   g_set.tFullWidth = true; break;
    case ID_APPSETTINGS: g_page = PG_APP; break;
    case ID_PREMIUM:     g_page = PG_PREMIUM; break;
    case ID_BACK:        g_page = (g_page == PG_TZ) ? PG_TIME : PG_MAIN;
                         g_tzFocus = false; changed = false; break;
    case ID_PERF_CFG:    g_page = PG_PERF; break;
    case ID_TIME_CFG:    g_page = PG_TIME; break;
    case ID_INPUT_CFG:   g_page = PG_INPUT; break;
    case ID_PERF_SW:
    case ID_PERF_START:  PerfOverlayShow(!PerfOverlayRunning()); break;
    case ID_TIME_SW:
    case ID_TIME_START:  TimeOverlayShow(!TimeOverlayRunning()); break;
    case ID_INPUT_SW:
    case ID_INPUT_START:  g_set.keyOverlay = !g_set.keyOverlay; break;
    case ID_NETBITS:     g_set.netUseBits = !g_set.netUseBits; break;
    case ID_TDECIMAL:    g_set.decimalSeconds = !g_set.decimalSeconds;
                         if (!g_set.decimalSeconds && g_set.tIntervalMs == 0)
                             g_set.tIntervalMs = 100;
                         break;
    case ID_UNLOCK:      g_set.locked = !g_set.locked; break;
    case ID_TUNLOCK:     g_set.tLocked = !g_set.tLocked; break;
    case ID_POS_TOP:     g_set.preset = 0; break;
    case ID_POS_BOT:     g_set.preset = 1; break;
    case ID_TPOS_TOP:    g_set.tPreset = 0; break;
    case ID_TPOS_BOT:    g_set.tPreset = 1; break;
    case ID_RESET:       ResetPerfDefaults(); break;
    case ID_TRESET:      ResetTimeDefaults(); break;
    case ID_OPT_CAPTURE: g_set.hideOnCapture = !g_set.hideOnCapture; break;
    case ID_OPT_TOPMOST: g_set.keepTopmost = !g_set.keepTopmost; break;
    case ID_INPUT_KEYS: g_set.keyOverlay = !g_set.keyOverlay; break;
    case ID_INPUT_BORDER: g_set.inputBorderOn = !g_set.inputBorderOn; break;
    case ID_INPUT_BGON:   g_set.inputBgOn = !g_set.inputBgOn; break;
    case ID_HIDE_KEYS:
    case ID_SHOW_KEYS:
    case ID_SHOW_ALL_KEYS:
        for (int i = 0; i < INPUT_KEY_COUNT; ++i) {
            if (id == ID_SHOW_ALL_KEYS || g_keySel[i]) g_set.inputKeyVis[i] = id != ID_HIDE_KEYS;
        }
        break;
    case ID_INPUT_RESET: {
        Settings d;
        g_set.inputBorderOn = d.inputBorderOn; g_set.inputBorderColor = d.inputBorderColor;
        g_set.inputBgOn = d.inputBgOn; g_set.inputBgColor = d.inputBgColor;
        g_set.inputBgOpacity = d.inputBgOpacity; g_set.inputTextOpacity = d.inputTextOpacity;
        g_set.inputPreset = d.inputPreset;
        for (int i = 0; i < INPUT_KEY_COUNT; ++i) { g_set.inputKeyVis[i] = d.inputKeyVis[i]; g_set.inputKeyColor[i] = d.inputKeyColor[i]; }
        g_set.iRainbow = d.iRainbow; g_set.iGradient = d.iGradient; g_set.iGradCount = d.iGradCount;
        for (int i = 0; i < 8; ++i) { g_set.iGradColor[i] = d.iGradColor[i]; g_set.iGradPos[i] = d.iGradPos[i]; }
        for (bool& b : g_keySel) b = false;
        break;
    }
    case ID_INPUT_POS + 0: case ID_INPUT_POS + 1: case ID_INPUT_POS + 2: case ID_INPUT_POS + 3: g_set.inputPreset = id - ID_INPUT_POS; break;
    case ID_IV + 0:      g_set.intervalMs = 500; break;
    case ID_IV + 1:      g_set.intervalMs = 1000; break;
    case ID_IV + 2:      g_set.intervalMs = 2000; break;
    case ID_TIV + 0:     g_set.tIntervalMs = 0; break;
    case ID_TIV + 1:     g_set.tIntervalMs = 100; break;
    case ID_TIV + 2:     g_set.tIntervalMs = 500; break;
    case ID_TIV + 3:     g_set.tIntervalMs = 1000; break;
    case ID_PING + 0: case ID_PING + 1: case ID_PING + 2: case ID_PING + 3:
        g_set.pingHostIdx = id - ID_PING; break;
    case ID_LANG + 0: case ID_LANG + 1:
        if (g_set.lang != id - ID_LANG) { g_set.lang = id - ID_LANG; UiInitFonts(); }
        break;
    default: changed = false; break;
    }
    if (changed) {
        SaveSettings();
        OverlaysApplySettings();
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void UpdatePickerDrag(float mx, float my) {
    if (g_pick.dragSV) {
        float t = (mx - g_pick.rSV.X) / g_pick.rSV.Width;
        float u = (my - g_pick.rSV.Y) / g_pick.rSV.Height;
        g_pick.sat = t < 0 ? 0 : (t > 1 ? 1 : t);
        g_pick.val = 1.f - (u < 0 ? 0 : (u > 1 ? 1 : u));
    } else if (g_pick.dragHue) {
        float u = (my - g_pick.rHue.Y) / g_pick.rHue.Height;
        u = u < 0 ? 0 : (u > 1 ? 1 : u);
        g_pick.h = u * 360.f;
        if (g_pick.h >= 360.f) g_pick.h = 359.9f;
    }
    PickSyncFields();
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void UpdateSlider(int id, float mx) {
    RectF r;
    if (!HitRect(id, &r)) return;
    float t = (mx - (r.X + dpf(9.f))) / (r.Width - dpf(18.f));
    if (t < 0) t = 0; if (t > 1) t = 1;
    int v = (int)(t * 100 + 0.5f);
    switch (id) {
    case ID_SL_BGOP:  g_set.bgOpacity = v; break;
    case ID_SL_TXOP:  g_set.textOpacity = v; break;
    case ID_SL_TBGOP: g_set.tBgOpacity = v; break;
    case ID_SL_TTXOP: g_set.tTextOpacity = v; break;
    case ID_SL_INPUTOP: g_set.inputBgOpacity = v; break;
    case ID_SL_INPUTTXT: g_set.inputTextOpacity = v; break;
    }
    OverlaysApplySettings();
    InvalidateRect(g_hwnd, nullptr, FALSE);
}


#define WM_TRAY   (WM_APP + 1)
#define IDM_SHOW  40001
#define IDM_EXIT  40002
static NOTIFYICONDATAW g_nid{};
static bool g_trayAdded = false;
static bool g_toldAboutTray = false;

static void TrayAdd(HWND hw) {
    if (g_trayAdded) return;
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hw;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101),
                                    IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                    GetSystemMetrics(SM_CYSMICON), 0);
    if (!g_nid.hIcon) g_nid.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wcscpy(g_nid.szTip, L"QuickStats");
    g_trayAdded = Shell_NotifyIconW(NIM_ADD, &g_nid) != FALSE;
}

static void TrayRemove() {
    if (!g_trayAdded) return;
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    g_trayAdded = false;
}

static void TrayBalloon(const wchar_t* text) {
    if (!g_trayAdded) return;
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_INFO;
    wcsncpy(n.szInfoTitle, L"QuickStats", 63);
    wcsncpy(n.szInfo, text, 255);
    n.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

static void TrayMenu(HWND hw) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, IDM_SHOW, T("tray_show"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_EXIT, T("tray_exit"));
    POINT p; GetCursorPos(&p);
    SetForegroundWindow(hw);
    TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, hw, nullptr);
    DestroyMenu(m);
}

static void ShowMainWindow(HWND hw) {
    ShowWindow(hw, SW_SHOW);
    ShowWindow(hw, SW_RESTORE);
    SetForegroundWindow(hw);
}

static LRESULT CALLBACK WndProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        SetTimer(hw, 1, 500, nullptr);
        TrayAdd(hw);
        return 0;
    case WM_TIMER:
        if (wp == kMotionTimer) {
            if (IsIconic(hw) || !IsWindowVisible(hw)) StopUiMotion();
            else InvalidateRect(hw, nullptr, FALSE);
            return 0;
        }
        UpdatePing(PerfOverlayRunning() || (IsWindowVisible(hw) && !IsIconic(hw) && g_page == PG_PERF));
        if (!IsWindowVisible(hw) || IsIconic(hw)) return 0;
        if (g_page == PG_PERF || g_page == PG_TIME) {
            if (g_page == PG_PERF) MetricsSample(&g_preview);
            InvalidateRect(hw, nullptr, FALSE);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hw, &ps);
        RECT rc; GetClientRect(hw, &rc);
        PaintWindow(hdc, rc.right - rc.left, rc.bottom - rc.top, GetTickCount64());
        EndPaint(hw, &ps);
        ClampScroll();
        return 0;
    }
    case WM_LBUTTONDOWN: {
        float mx = (float)GET_X_LPARAM(lp), my = (float)GET_Y_LPARAM(lp);
        int id = HitTest(mx, my);
        SetFocus(hw);
        if (g_pick.open && (id == ID_PICK_SV || id == ID_PICK_HUE)) {
            g_pick.focus = -1;
            g_pick.dragSV  = (id == ID_PICK_SV);
            g_pick.dragHue = (id == ID_PICK_HUE);
            SetCapture(hw);
            UpdatePickerDrag(mx, my);
            return 0;
        }
        if (GradWhichOfBar(id) >= 0) {
            int which = GradWhichOfBar(id);
            int h = GradHandleAt(which, mx, my);
            if (h >= 0) { g_gradDrag = h; g_gradDragWhich = which; SetCapture(hw); }
            return 0;
        }
        if (id >= ID_SL_BGOP && id <= ID_SL_INPUTTXT) {
            g_dragSlider = id;
            SetCapture(hw);
            UpdateSlider(id, mx);
        } else if (id != ID_NONE) {
            HandleClick(id, mx, my);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_gradDrag >= 0) {
            RectF bar = g_gradBarRect[g_gradDragWhich];
            float t = ((float)GET_X_LPARAM(lp) - bar.X) / bar.Width;
            if (t < 0) t = 0; if (t > 1) t = 1;
            FlowOf(g_gradDragWhich).pos[g_gradDrag] = t;
            OverlaysApplySettings();
            InvalidateRect(hw, nullptr, FALSE);
            return 0;
        }
        if (g_pick.dragSV || g_pick.dragHue)
            UpdatePickerDrag((float)GET_X_LPARAM(lp), (float)GET_Y_LPARAM(lp));
        else if (g_dragSlider >= 0) UpdateSlider(g_dragSlider, (float)GET_X_LPARAM(lp));
        return 0;
    case WM_LBUTTONUP:
        if (g_gradDrag >= 0) {
            RectF bar = g_gradBarRect[g_gradDragWhich];
            int i = g_gradDrag;
            FlowCfg fc = FlowOf(g_gradDragWhich);
            g_gradDrag = -1;
            ReleaseCapture();
            float hx = bar.X + bar.Width * fc.pos[i];
            if (fabsf((float)GET_X_LPARAM(lp) - hx) < dpf(3.f))
                PickOpen(kGradPick[g_gradDragWhich], i, fc.colors[i]);
            SaveSettings();
            InvalidateRect(hw, nullptr, FALSE);
            return 0;
        }
        if (g_pick.dragSV || g_pick.dragHue) {
            g_pick.dragSV = g_pick.dragHue = false;
            ReleaseCapture();
        } else if (g_dragSlider >= 0) {
            g_dragSlider = -1; ReleaseCapture(); SaveSettings();
        }
        return 0;
    case WM_RBUTTONUP: {
        if (g_pick.open) return 0;
        float mx = (float)GET_X_LPARAM(lp), my = (float)GET_Y_LPARAM(lp);
        int id = HitTest(mx, my);
        if (g_page == PG_INPUT && id >= ID_INPUT_KEY && id < ID_INPUT_KEY + INPUT_KEY_COUNT) {
            bool& visible = g_set.inputKeyVis[id - ID_INPUT_KEY];
            visible = !visible;
            SaveSettings();
            InputOverlayApplySettings();
            InvalidateRect(hw, nullptr, FALSE);
            return 0;
        }
        if (GradWhichOfBar(id) >= 0) {
            int which = GradWhichOfBar(id);
            int h = GradHandleAt(which, mx, my);
            if (h >= 0) {
                GradDeleteStop(which, h);
                SaveSettings();
                OverlaysApplySettings();
                InvalidateRect(hw, nullptr, FALSE);
            }
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int d = GET_WHEEL_DELTA_WPARAM(wp);
        g_scroll[g_page] -= d * dpf(0.55f) / 120.f * 100.f;
        ClampScroll();
        InvalidateRect(hw, nullptr, FALSE);
        return 0;
    }
    case WM_CHAR: {
        wchar_t ch = (wchar_t)wp;
        std::wstring* buf = nullptr;
        size_t maxLen = 64;
        if (g_pick.open && g_pick.focus >= 0) {
            buf = &g_pick.buf[g_pick.focus];
            maxLen = (g_pick.focus == 0) ? 6 : 3;
        } else if (g_page == PG_TZ && g_tzFocus) {
            buf = &g_tzQuery;
        }
        if (!buf) return 0;
        if (ch == VK_BACK) {
            if (!buf->empty()) buf->pop_back();
        } else if (ch == VK_RETURN || ch == VK_ESCAPE) {
            if (g_pick.open && g_pick.focus >= 0) { PickCommitField(g_pick.focus); g_pick.focus = -1; }
            else g_tzFocus = false;
        } else if (ch >= 32 && buf->size() < maxLen) {
            bool ok = true;
            if (g_pick.open && g_pick.focus == 0) ok = iswxdigit(ch);
            else if (g_pick.open && g_pick.focus > 0) ok = (ch >= L'0' && ch <= L'9');
            if (ok) *buf += (g_pick.open && g_pick.focus == 0) ? (wchar_t)towupper(ch) : ch;
        }
        if (g_pick.open && g_pick.focus >= 0) PickCommitField(g_pick.focus);
        InvalidateRect(hw, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            if (g_pick.open) g_pick.open = false;
            else if (g_page == PG_TZ) g_page = PG_TIME;
            else if (g_page != PG_MAIN) g_page = PG_MAIN;
            InvalidateRect(hw, nullptr, FALSE);
        }
        return 0;
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED) StopUiMotion();
        ClampScroll();
        InvalidateRect(hw, nullptr, FALSE);
        return 0;
    case WM_SETTINGCHANGE:
        RefreshSkinTheme();
        if (g_set.skin >= SK_MINT) InputOverlayApplySettings();
        InvalidateRect(hw, nullptr, FALSE);
        return 0;
    case WM_DPICHANGED: {
        g_scale = LOWORD(wp) / 96.0f;
        UiInitFonts();
        OverlaysApplySettings();
        RECT* r = (RECT*)lp;
        SetWindowPos(hw, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(hw, nullptr, TRUE);
        return 0;
    }
    case WM_CLOSE:
        if (!g_reallyQuit) {
            StopUiMotion();
            ShowWindow(hw, SW_HIDE);
            SaveSettings();
            if (!g_toldAboutTray) { g_toldAboutTray = true; TrayBalloon(T("tray_tip")); }
            return 0;
        }
        break;

    case WM_TRAY:
        if (LOWORD(lp) == WM_LBUTTONDBLCLK || LOWORD(lp) == WM_LBUTTONUP) ShowMainWindow(hw);
        else if (LOWORD(lp) == WM_RBUTTONUP) TrayMenu(hw);
        return 0;

    case WM_COMMAND:
        if (LOWORD(wp) == IDM_SHOW) ShowMainWindow(hw);
        else if (LOWORD(wp) == IDM_EXIT) { g_reallyQuit = true; DestroyWindow(hw); }
        return 0;

    case WM_DESTROY:
        StopUiMotion();
        SaveSettings();
        TrayRemove();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR cmdLine, int nCmd) {
    if (cmdLine) { const wchar_t* p = wcsstr(cmdLine, L"--page=");
                   if (p) { int v = _wtoi(p + 7); if (v >= 0 && v <= 4) g_page = (Page)v; } }
    HANDLE mtx = CreateMutexW(nullptr, TRUE, L"QuickStatsWindowsSingleton");
    if (mtx && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND prev = FindWindowW(L"QuickStatsMain", nullptr);
        if (prev) { ShowWindow(prev, SW_RESTORE); SetForegroundWindow(prev); }
        CloseHandle(mtx);
        return 0;
    }
    g_singleton = mtx;

    typedef BOOL (WINAPI *PFN_DPI)(void*);
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    PFN_DPI pAware = (PFN_DPI)GetProcAddress(u32, "SetProcessDpiAwarenessContext");
    if (pAware) pAware((void*)-4);
    else SetProcessDPIAware();

    GdiplusStartupInput gsi;
    ULONG_PTR gdiTok;
    GdiplusStartup(&gdiTok, &gsi, nullptr);

    LoadSettings();
    RefreshSkinTheme();

    HDC sdc = GetDC(nullptr);
    g_scale = GetDeviceCaps(sdc, LOGPIXELSX) / 96.0f;
    ReleaseDC(nullptr, sdc);

    UiInitFonts();
    MetricsInit();
    SysInfoInit();
    OverlayInit(hi);
    InputOverlayApplySettings();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(hi, MAKEINTRESOURCE(101));
    wc.hIconSm = LoadIcon(hi, MAKEINTRESOURCE(101));
    wc.lpszClassName = L"QuickStatsMain";
    RegisterClassExW(&wc);

    int cw = dp(430), chh = dp(624);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    if (chh > scrH - dp(80)) chh = scrH - dp(80);
    RECT r{ 0, 0, cw, chh };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);

    g_hwnd = CreateWindowExW(0, L"QuickStatsMain", L"QuickStats",
        (WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX & ~WS_THICKFRAME) | WS_BORDER,
        CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
        nullptr, nullptr, hi, nullptr);
    if (cmdLine && wcsstr(cmdLine, L"--start-perf")) PerfOverlayShow(true);
    if (cmdLine && wcsstr(cmdLine, L"--start-time")) TimeOverlayShow(true);
    if (cmdLine && wcsstr(cmdLine, L"--expand")) PerfOverlayExpand(true);

    ShowWindow(g_hwnd, nCmd);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    StopUiMotion();
    OverlayShutdown();
    MetricsShutdown();
    SaveSettings();
    UiFreeFonts();
    GdiplusShutdown(gdiTok);
    if (g_singleton) CloseHandle(g_singleton);
    return 0;
}

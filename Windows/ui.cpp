#include "app.h"

float g_scale = 1.0f;

Font *fTitle=nullptr, *fSub=nullptr, *fSection=nullptr, *fCardTitle=nullptr, *fCardSub=nullptr,
     *fBtn=nullptr, *fRow=nullptr, *fSmall=nullptr, *fMonoBold=nullptr, *fMono=nullptr,
     *fBig=nullptr, *fPill=nullptr, *fKo=nullptr, *fKoStat=nullptr;

static FontFamily* famUi   = nullptr;
static FontFamily* famMono = nullptr;
static FontFamily* famKo   = nullptr;

static void Del(Font*& f){ if(f){ delete f; f=nullptr; } }

void UiFreeFonts() {
    Del(fTitle); Del(fSub); Del(fSection); Del(fCardTitle); Del(fCardSub);
    Del(fBtn); Del(fRow); Del(fSmall); Del(fMonoBold); Del(fMono); Del(fBig); Del(fPill); Del(fKo); Del(fKoStat);
    if (famUi)   { delete famUi;   famUi = nullptr; }
    if (famMono) { delete famMono; famMono = nullptr; }
    if (famKo)   { delete famKo;   famKo = nullptr; }
}

void UiInitFonts() {
    UiFreeFonts();
    auto pick = [](const wchar_t* const* names, int n, const FontFamily* generic) {
        for (int i = 0; i < n; ++i) {
            FontFamily* f = new FontFamily(names[i]);
            if (f->GetLastStatus() == Ok && f->IsAvailable()) return f;
            delete f;
        }
        return generic->Clone();
    };
    const wchar_t* uiKo[] = { L"Malgun Gothic", L"맑은 고딕", L"Gulim", L"Batang",
                              L"Noto Sans KR", L"Noto Sans CJK KR", L"NanumGothic",
                              L"Segoe UI", L"Arial", L"Liberation Sans", L"DejaVu Sans", L"Tahoma" };
    const wchar_t* uiEn[] = { L"Segoe UI", L"Tahoma", L"Arial",
                              L"Liberation Sans", L"DejaVu Sans", L"Verdana" };
    const wchar_t* mono[] = { L"Consolas", L"Lucida Console", L"Courier New",
                              L"Liberation Mono", L"DejaVu Sans Mono" };
    if (g_set.lang == 1) famUi = pick(uiKo, (int)(sizeof(uiKo)/sizeof(*uiKo)), FontFamily::GenericSansSerif());
    else                 famUi = pick(uiEn, (int)(sizeof(uiEn)/sizeof(*uiEn)), FontFamily::GenericSansSerif());
    famMono = pick(mono, (int)(sizeof(mono)/sizeof(*mono)), FontFamily::GenericMonospace());
    famKo = pick(uiKo, (int)(sizeof(uiKo)/sizeof(*uiKo)), FontFamily::GenericSansSerif());

    fTitle     = new Font(famUi, dpf(20.f), FontStyleBold,    UnitPixel);
    fSub       = new Font(famUi, dpf(12.f), FontStyleRegular, UnitPixel);
    fSection   = new Font(famUi, dpf(11.f), FontStyleBold,    UnitPixel);
    fCardTitle = new Font(famUi, dpf(15.f), FontStyleBold,    UnitPixel);
    fCardSub   = new Font(famUi, dpf(12.f), FontStyleRegular, UnitPixel);
    fBtn       = new Font(famUi, dpf(14.f), FontStyleBold,    UnitPixel);
    fRow       = new Font(famUi, dpf(13.5f),FontStyleRegular, UnitPixel);
    fSmall     = new Font(famUi, dpf(11.5f),FontStyleRegular, UnitPixel);
    fPill      = new Font(famUi, dpf(12.5f),FontStyleBold,    UnitPixel);
    fBig       = new Font(famUi, dpf(24.f), FontStyleBold,    UnitPixel);
    fMonoBold  = new Font(famMono, dpf(12.f), FontStyleBold,  UnitPixel);
    fMono      = new Font(famMono, dpf(12.f), FontStyleRegular, UnitPixel);
    fKo        = new Font(famKo,   dpf(14.f), FontStyleBold,    UnitPixel);
    fKoStat    = new Font(famKo,   dpf(12.f), FontStyleBold,    UnitPixel);
}

static void RRPath(GraphicsPath& p, RectF r, float rad) {
    float d = rad * 2.f;
    if (d > r.Width)  d = r.Width;
    if (d > r.Height) d = r.Height;
    if (d <= 0.5f) { p.AddRectangle(r); return; }
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}

void FillRR(Graphics& g, RectF r, float rad, ARGB c) {
    GraphicsPath p; RRPath(p, r, rad);
    SolidBrush b{Color(c)}; g.FillPath(&b, &p);
}

void StrokeRR(Graphics& g, RectF r, float rad, ARGB c, float w) {
    GraphicsPath p;
    RRPath(p, RectF(r.X + w/2, r.Y + w/2, r.Width - w, r.Height - w), rad);
    Pen pen(Color(c), w); g.DrawPath(&pen, &p);
}

void FillRRB(Graphics& g, RectF r, float rad, Brush* b) {
    GraphicsPath p; RRPath(p, r, rad);
    g.FillPath(b, &p);
}

void StrokeRRB(Graphics& g, RectF r, float rad, Brush* b, float w) {
    GraphicsPath p;
    RRPath(p, RectF(r.X + w/2, r.Y + w/2, r.Width - w, r.Height - w), rad);
    Pen pen(b, w); g.DrawPath(&pen, &p);
}

static StringFormat* SF() {
    static StringFormat* s = nullptr;
    if (!s) {
        s = StringFormat::GenericTypographic()->Clone();
        s->SetFormatFlags(s->GetFormatFlags() | StringFormatFlagsNoClip | StringFormatFlagsNoWrap);
    }
    return s;
}

float TextW(Graphics& g, const wchar_t* s, Font* f) {
    RectF box;
    g.MeasureString(s, -1, f, PointF(0, 0), SF(), &box);
    return box.Width;
}
float TextH(Graphics& g, Font* f) {
    RectF box;
    g.MeasureString(L"Ag가", -1, f, PointF(0, 0), SF(), &box);
    return box.Height;
}
void DrawTextL(Graphics& g, const wchar_t* s, Font* f, ARGB c, float x, float y) {
    SolidBrush b{Color(c)};
    g.DrawString(s, -1, f, PointF(x, y), SF(), &b);
}
void DrawTextR(Graphics& g, const wchar_t* s, Font* f, ARGB c, float right, float y) {
    DrawTextL(g, s, f, c, right - TextW(g, s, f), y);
}
void DrawTextC(Graphics& g, const wchar_t* s, Font* f, ARGB c, RectF box) {
    float w = TextW(g, s, f), h = TextH(g, f);
    DrawTextL(g, s, f, c, box.X + (box.Width - w) / 2.f, box.Y + (box.Height - h) / 2.f);
}
// Centers text in box, shrinking it when it would not fit. The brush keeps its
// own coordinate space, so a flow brush stays continuous across many boxes.
void DrawTextFit(Graphics& g, const wchar_t* s, Font* f, Brush* b, RectF box) {
    float w = TextW(g, s, f), h = TextH(g, f);
    float maxW = box.Width - dpf(3.f), maxH = box.Height - dpf(1.f);
    float sc = 1.f;
    if (w > maxW && w > 0) sc = maxW / w;
    if (h * sc > maxH && h > 0) sc = maxH / h;
    float cx = box.X + box.Width / 2.f, cy = box.Y + box.Height / 2.f;
    if (sc >= 0.999f) { g.DrawString(s, -1, f, PointF(cx - w / 2.f, cy - h / 2.f), SF(), b); return; }
    GraphicsPath p;
    FontFamily fam; f->GetFamily(&fam);
    p.AddString(s, -1, &fam, f->GetStyle(), f->GetSize() * sc, PointF(cx - w * sc / 2.f, cy - h * sc / 2.f), SF());
    g.FillPath(b, &p);
}

void DrawTracked(Graphics& g, const wchar_t* s, Font* f, ARGB c, float x, float y, float track) {
    for (const wchar_t* p = s; *p; ++p) {
        wchar_t one[2] = { *p, 0 };
        DrawTextL(g, one, f, c, x, y);
        x += TextW(g, one, f) + track;
    }
}

inline ARGB MixC(ARGB a, ARGB b, float t) {
    auto ch = [&](int sh) {
        int va = (a >> sh) & 0xFF, vb = (b >> sh) & 0xFF;
        return (ARGB)(int)(va + (vb - va) * t) << sh;
    };
    return ch(24) | ch(16) | ch(8) | ch(0);
}

static ARGB BlendRgb(ARGB a, ARGB b, float t) {
    ARGB result = 0xFF000000;
    for (int shift : {0, 8, 16}) {
        float x = (float)((a >> shift) & 255), y = (float)((b >> shift) & 255);
        result |= (ARGB)(x + (y - x) * t + .5f) << shift;
    }
    return result;
}

ARGB DrawActionButton(Graphics& g, RectF r, float radius) {
    const Skin& s = SK();
    if (g_set.skin == SK_BLUE) {
        LinearGradientBrush fill(r, Color(0xFF1760CF), Color(0xFF5756C9), 15.f);
        FillRRB(g, r, dpf(8.f), &fill);
        StrokeRR(g, r, dpf(8.f), 0x22FFFFFF, dpf(1.f));
        return 0xFFFFFFFF;
    }
    if (g_set.skin == SK_LILAC) {
        FillRR(g, r, r.Height / 2, BlendRgb(s.card, s.accent, .08f));
        StrokeRR(g, r, r.Height / 2, BlendRgb(s.card, s.accent, .75f), dpf(1.2f));
        return s.accent;
    }
    FillRR(g, r, radius, s.accent);
    return s.onAccent;
}

void DrawSwitch(Graphics& g, RectF r, float progress, const Skin& s) {
    float h = r.Height;
    ARGB off = g_set.skin >= SK_MINT ? BlendRgb(s.card, s.textDim, .36f) : s.stroke;
    FillRR(g, r, h / 2.f, BlendRgb(off, s.accent, progress));
    float pad = dpf(2.f), d = h - pad * 2;
    float cx = r.X + pad + (r.Width - h) * progress;
    SolidBrush sh{Color(0x33000000)};
    g.FillEllipse(&sh, cx, r.Y + pad + dpf(0.6f), d, d);
    SolidBrush th{Color(BlendRgb(0xFFFFFFFF, g_set.skin >= SK_MINT ? s.onAccent : 0xFFFFFFFF, progress))};
    g.FillEllipse(&th, cx, r.Y + pad, d, d);
}

void DrawSliderCtl(Graphics& g, RectF r, float t, const Skin& s) {
    if (t < 0) t = 0; if (t > 1) t = 1;
    float cy = r.Y + r.Height / 2.f, th = dpf(4.f);
    RectF track(r.X, cy - th / 2, r.Width, th);
    FillRR(g, track, th / 2, s.stroke);
    RectF fill(r.X, cy - th / 2, r.Width * t, th);
    FillRR(g, fill, th / 2, s.accent);
    float kr = dpf(8.f);
    float kx = r.X + r.Width * t;
    SolidBrush ks{Color(0x33000000)};
    g.FillEllipse(&ks, kx - kr, cy - kr + dpf(1.f), kr * 2, kr * 2);
    SolidBrush kb{Color(s.accent)};
    g.FillEllipse(&kb, kx - kr, cy - kr, kr * 2, kr * 2);
    SolidBrush in{Color(s.onAccent)};
    g.FillEllipse(&in, kx - kr * 0.38f, cy - kr * 0.38f, kr * 0.76f, kr * 0.76f);
}

void DrawCheck(Graphics& g, RectF r, bool on, const Skin& s) {
    float rad = dpf(5.f);
    if (on) {
        FillRR(g, r, rad, s.accent);
        IcoCheckMark(g, RectF(r.X + r.Width*0.2f, r.Y + r.Height*0.2f, r.Width*0.6f, r.Height*0.6f), s.onAccent);
    } else {
        FillRR(g, r, rad, s.card);
        StrokeRR(g, r, rad, s.stroke, dpf(1.4f));
    }
}

void DrawSwatch(Graphics& g, RectF r, ARGB color, bool selected, const Skin& s) {
    float rad = r.Height / 2.f;
    FillRR(g, r, rad, color);
    StrokeRR(g, r, rad, selected ? s.accent : s.stroke, dpf(selected ? 2.5f : 1.f));
}

static void FillPoly(Graphics& g, ARGB c, const PointF* pts, int n) {
    SolidBrush b{Color(c)};
    g.FillPolygon(&b, pts, n);
}

void IcoBolt(Graphics& g, RectF r, ARGB c) {
    float x = r.X, y = r.Y, w = r.Width, h = r.Height;
    PointF p[6] = {
        PointF(x + w*0.58f, y),
        PointF(x + w*0.16f, y + h*0.56f),
        PointF(x + w*0.45f, y + h*0.56f),
        PointF(x + w*0.40f, y + h),
        PointF(x + w*0.86f, y + h*0.42f),
        PointF(x + w*0.55f, y + h*0.42f)
    };
    FillPoly(g, c, p, 6);
}

void IcoBars(Graphics& g, RectF r, ARGB c) {
    SolidBrush b{Color(c)};
    float w = r.Width * 0.20f, gap = r.Width * 0.10f;
    float hs[3] = { 0.45f, 0.75f, 1.0f };
    for (int i = 0; i < 3; ++i) {
        float hh = r.Height * hs[i];
        RectF bar(r.X + i * (w + gap) + r.Width*0.05f, r.GetBottom() - hh, w, hh);
        FillRR(g, bar, w * 0.35f, c);
    }
}

void IcoClock(Graphics& g, RectF r, ARGB c) {
    Pen p(Color(c), r.Width * 0.11f);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    float in = r.Width * 0.06f;
    g.DrawEllipse(&p, r.X + in, r.Y + in, r.Width - in*2, r.Height - in*2);
    float cx = r.X + r.Width/2, cy = r.Y + r.Height/2;
    g.DrawLine(&p, cx, cy, cx, cy - r.Height*0.27f);
    g.DrawLine(&p, cx, cy, cx + r.Width*0.21f, cy + r.Height*0.05f);
}

void IcoSliders(Graphics& g, RectF r, ARGB c) {
    Pen p(Color(c), r.Height * 0.10f);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    SolidBrush b{Color(c)};
    float ys[3] = { 0.24f, 0.5f, 0.76f };
    float ks[3] = { 0.68f, 0.35f, 0.58f };
    for (int i = 0; i < 3; ++i) {
        float y = r.Y + r.Height * ys[i];
        g.DrawLine(&p, r.X, y, r.GetRight(), y);
        float kr = r.Height * 0.13f;
        float kx = r.X + r.Width * ks[i];
        SolidBrush hole{Color(c)};
        g.FillEllipse(&hole, kx - kr, y - kr, kr*2, kr*2);
    }
}

void IcoSparkle(Graphics& g, RectF r, ARGB c) {
    float cx = r.X + r.Width/2, cy = r.Y + r.Height/2;
    float R = r.Width/2, w = r.Width * 0.115f;
    PointF p[8] = {
        PointF(cx, cy - R), PointF(cx + w, cy - w),
        PointF(cx + R, cy), PointF(cx + w, cy + w),
        PointF(cx, cy + R), PointF(cx - w, cy + w),
        PointF(cx - R, cy), PointF(cx - w, cy - w)
    };
    FillPoly(g, c, p, 8);
}

void IcoChevron(Graphics& g, RectF r, ARGB c) {
    Pen p(Color(c), r.Width * 0.16f);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); p.SetLineJoin(LineJoinRound);
    float x = r.X + r.Width*0.34f, cy = r.Y + r.Height/2;
    PointF pts[3] = { PointF(x, r.Y + r.Height*0.22f),
                      PointF(x + r.Width*0.30f, cy),
                      PointF(x, r.GetBottom() - r.Height*0.22f) };
    g.DrawLines(&p, pts, 3);
}

void IcoBack(Graphics& g, RectF r, ARGB c) {
    Pen p(Color(c), r.Width * 0.11f);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); p.SetLineJoin(LineJoinRound);
    float cy = r.Y + r.Height/2;
    g.DrawLine(&p, r.X + r.Width*0.18f, cy, r.GetRight() - r.Width*0.16f, cy);
    PointF pts[3] = { PointF(r.X + r.Width*0.46f, cy - r.Height*0.26f),
                      PointF(r.X + r.Width*0.18f, cy),
                      PointF(r.X + r.Width*0.46f, cy + r.Height*0.26f) };
    g.DrawLines(&p, pts, 3);
}

void IcoPlay(Graphics& g, RectF r, ARGB c) {
    PointF p[3] = { PointF(r.X + r.Width*0.22f, r.Y),
                    PointF(r.GetRight() - r.Width*0.14f, r.Y + r.Height/2),
                    PointF(r.X + r.Width*0.22f, r.GetBottom()) };
    FillPoly(g, c, p, 3);
}

void IcoStop(Graphics& g, RectF r, ARGB c) {
    FillRR(g, RectF(r.X + r.Width*0.16f, r.Y + r.Height*0.08f,
                    r.Width*0.68f, r.Height*0.84f), r.Width*0.14f, c);
}

void IcoGear(Graphics& g, RectF r, ARGB c) {
    float cx = r.X + r.Width/2, cy = r.Y + r.Height/2;
    float R = r.Width * 0.42f;
    SolidBrush b{Color(c)};
    for (int i = 0; i < 8; ++i) {
        float a = (float)(i * 3.14159265 / 4.0);
        GraphicsPath gp;
        RectF tooth(cx - r.Width*0.075f, cy - R - r.Height*0.10f, r.Width*0.15f, r.Height*0.22f);
        gp.AddRectangle(tooth);
        Matrix m; m.RotateAt(i * 45.f, PointF(cx, cy));
        gp.Transform(&m);
        g.FillPath(&b, &gp);
    }
    g.FillEllipse(&b, cx - R, cy - R, R*2, R*2);
    SolidBrush hole{Color(0x00000000)};
    Region rg(RectF(cx - R*0.42f, cy - R*0.42f, R*0.84f, R*0.84f));
    CompositingMode old = g.GetCompositingMode();
    g.SetCompositingMode(CompositingModeSourceCopy);
    SolidBrush clear{Color(0, 0, 0, 0)};
    g.FillEllipse(&clear, cx - R*0.40f, cy - R*0.40f, R*0.80f, R*0.80f);
    g.SetCompositingMode(old);
}

void IcoCrown(Graphics& g, RectF r, ARGB c) {
    float x = r.X, y = r.Y, w = r.Width, h = r.Height;
    PointF p[7] = {
        PointF(x + w*0.04f, y + h*0.78f),
        PointF(x + w*0.10f, y + h*0.24f),
        PointF(x + w*0.32f, y + h*0.52f),
        PointF(x + w*0.50f, y + h*0.14f),
        PointF(x + w*0.68f, y + h*0.52f),
        PointF(x + w*0.90f, y + h*0.24f),
        PointF(x + w*0.96f, y + h*0.78f)
    };
    FillPoly(g, c, p, 7);
    FillRR(g, RectF(x + w*0.04f, y + h*0.80f, w*0.92f, h*0.14f), h*0.06f, c);
}

void IcoCheckMark(Graphics& g, RectF r, ARGB c) {
    Pen p(Color(c), r.Width * 0.22f);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); p.SetLineJoin(LineJoinRound);
    PointF pts[3] = { PointF(r.X + r.Width*0.08f, r.Y + r.Height*0.52f),
                      PointF(r.X + r.Width*0.40f, r.GetBottom() - r.Height*0.12f),
                      PointF(r.GetRight() - r.Width*0.06f, r.Y + r.Height*0.14f) };
    g.DrawLines(&p, pts, 3);
}

void IcoRainbow(Graphics& g, RectF r) {
    static const ARGB hues[7] = { 0xFFFF0000, 0xFFFF8A00, 0xFFFFE500, 0xFF22DD66,
                                  0xFF00B3FF, 0xFF3B4CFF, 0xFF9B27FF };
    float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
    float rad = r.Width / 2;
    for (int i = 0; i < 7; ++i) {
        SolidBrush b{Color(hues[i])};
        GraphicsPath p;
        p.AddPie(cx - rad, cy - rad, rad * 2, rad * 2, i * 360.f / 7.f - 90.f, 360.f / 7.f + 0.6f);
        g.FillPath(&b, &p);
    }
    SolidBrush w{Color(0xFFFFFFFF)};
    g.FillEllipse(&w, cx - rad * 0.34f, cy - rad * 0.34f, rad * 0.68f, rad * 0.68f);
}

void IcoSearch(Graphics& g, RectF r, ARGB c) {
    Pen p(Color(c), r.Width * 0.13f);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    float d = r.Width * 0.62f;
    g.DrawEllipse(&p, r.X + r.Width * 0.06f, r.Y + r.Height * 0.06f, d, d);
    g.DrawLine(&p, r.X + r.Width * 0.70f, r.Y + r.Height * 0.70f,
                   r.GetRight() - r.Width * 0.06f, r.GetBottom() - r.Height * 0.06f);
}

void IcoClose(Graphics& g, RectF r, ARGB c) {
    Pen p(Color(c), r.Width * 0.13f);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    g.DrawLine(&p, r.X, r.Y, r.GetRight(), r.GetBottom());
    g.DrawLine(&p, r.GetRight(), r.Y, r.X, r.GetBottom());
}

void DrawTextB(Graphics& g, const wchar_t* s, Font* f, Brush* b, float x, float y) {
    g.DrawString(s, -1, f, PointF(x, y), SF(), b);
}

void DrawTextClip(Graphics& g, const wchar_t* s, Font* f, ARGB c, float x, float y, float maxW) {
    StringFormat sf;
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    SolidBrush b{Color(c)};
    g.DrawString(s, -1, f, RectF(x, y, maxW, TextH(g, f) * 1.6f), &sf, &b);
}

void ComputeKeyboardLayout(float totalW, float rowH, float gap, RectF* outRects, float* outTotalH) {
    float unitW = (totalW + gap) / kKbUnitsW;
    float unitH = rowH + gap;
    for (int i = 0; i < INPUT_KEY_COUNT; ++i) {
        const InputKeyDef& kd = kInputLayout[i];
        outRects[i] = RectF(kd.x * unitW, kd.y * unitH, kd.w * unitW - gap, rowH);
    }
    if (outTotalH) *outTotalH = kKbUnitsH * unitH - gap;
}

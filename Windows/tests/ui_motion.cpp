// Build with ui.cpp, data.cpp, overlay.cpp, metrics.cpp and sysinfo.cpp.
// Render offscreen with synthetic time. Never write the user's settings.
#include "../app.h"
#define SaveSettings() ((void)0)
#include "../main.cpp"
#undef SaveSettings
#include <cassert>

static ARGB pixel(int x, int y) {
    Color c;
    assert(g_frame->GetPixel(x,y,&c) == Ok);
    return c.GetValue();
}

int main(int argc, char**) {
    ULONG_PTR token;
    GdiplusStartupInput init;
    assert(GdiplusStartup(&token, &init, nullptr) == Ok);
    g_set.lang = 1;
    UiInitFonts();
    RefreshSkinTheme();
    OverlayInit(GetModuleHandleW(nullptr));
    g_hwnd = CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,430,624,
                             nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(g_hwnd);
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateBitmap(430,624,1,32,nullptr);
    auto old = SelectObject(dc,bmp);
    ULONGLONG t = 1000;
    auto draw = [&](int dt) { t += dt; PaintWindow(dc,430,624,t); };
    auto snapshot = [&](const wchar_t* name) {
        if (argc < 2) return;
        CLSID png = {0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
        assert(g_frame->Save(name,&png,nullptr)==Ok);
    };

    for(int i=0;i<SK_COUNT;++i) {
        g_page = PG_APP;
        draw(1); draw(kFadeMs);
        RectF r;
        for(int j=0;j<SK_COUNT;++j) assert(HitRect(ID_SKIN+j, &r));
        HandleClick(ID_SKIN+i,0,0);
        assert(g_set.skin==i);
        draw(0); draw(kFadeMs);
        if (i==SK_BLUE) snapshot(L"skins.png");
        ARGB before = pixel(44,36);
        HandleClick(ID_BACK,0,0);
        draw(0);
        assert(g_fadeFrom && g_motionTimerOn && pixel(44,36)==before);
        draw(kFadeMs/2);
        ARGB middle = pixel(44,36);
        draw(kFadeMs/2);
        assert(!g_fadeFrom && !g_motionTimerOn);
        assert(middle!=before && middle!=pixel(44,36));
        if (i>=SK_MINT) snapshot(i==SK_BLUE?L"blue.png":i==SK_MINT?L"mint.png":L"lilac.png");
        g_set.keyOverlay=true;
        draw(0);
        assert(g_motionTimerOn && g_switchMoving);
        draw(kSwitchMs/2);
        assert(fabs(SwitchPosition(ID_INPUT_SW,true)-.5f)<.001f);
        g_set.keyOverlay=false;
        draw(0);
        assert(fabs(SwitchPosition(ID_INPUT_SW,false)-.5f)<.001f);
        draw(kSwitchMs);
        assert(!g_motionTimerOn && SwitchPosition(ID_INPUT_SW,false)==0);
        printf("skin %d: navigation, toggle, reverse OK\n", i);
    }
    g_page=PG_APP; draw(0); draw(200);
    g_set.hideOnCapture=true; draw(0); draw(kSwitchMs/2);
    assert(fabs(SwitchPosition(ID_OPT_CAPTURE,true)-.5f)<.001f);
    g_page=PG_INPUT; draw(0); draw(50);
    g_page=PG_MAIN; draw(0); draw(200);
    assert(!g_motionTimerOn && !g_fadeFrom);
    StopUiMotion();
    DestroyWindow(g_hwnd);
    SelectObject(dc,old);
    DeleteObject(bmp);
    DeleteDC(dc);
    UiFreeFonts();
    GdiplusShutdown(token);
    puts("settings switch, rapid navigation, timer cleanup OK");
}

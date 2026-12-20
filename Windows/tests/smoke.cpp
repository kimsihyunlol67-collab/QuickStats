#include "overlay.cpp"
#include <cassert>
int main(){
    ULONG_PTR token;
    GdiplusStartupInput startup;
    assert(GdiplusStartup(&token,&startup,nullptr)==Ok);
    UiInitFonts();
    OverlayInit(GetModuleHandleW(nullptr));
    StatSnapshot s;
    s.refreshHz=144; s.pingMs=26;
    PushHistory(s);
    s.refreshHz=60; s.pingMs=-1;
    PushHistory(s);
    assert(g_hist[ST_PING].avg()==26 && g_hist[ST_PING].n==1);
    assert(g_hist[ST_HZ].avg()==102 && StatValue(ST_HZ,s)==L"60");
    s.refreshHz=0; PushHistory(s);
    assert(g_hist[ST_HZ].n==2 && StatValue(ST_HZ,s)==L"-");
    puts("stats OK");
    g_set.keyOverlay=true;
    g_set.hideOnCapture=true;
    g_set.inputBorderOn=true;
    g_set.inputBorderColor=0xffff0000;
    InputOverlayApplySettings();
    assert(IsWindowVisible(g_inputWnd) && g_keys.dc && g_keys.pixels);
    DWORD aff=0;
    BOOL ok=GetWindowDisplayAffinity(g_inputWnd,&aff);
    printf("affinity read=%d value=%lu\n",ok,aff);
    DWORD *pix=(DWORD*)g_keys.pixels;
    int red=0;
    for(int i=0;i<g_keys.w*g_keys.h;i++) if(pix[i]==0xffff0000) red++;
    printf("red pixels=%d\n",red);
    assert(red>0);
    for (bool& visible : g_set.inputKeyVis) visible = false;
    RenderInputOverlay(true);
    for (int i=0;i<g_keys.w*g_keys.h;i++) assert(!pix[i]);
    g_set.inputKeyVis[0] = true;
    RenderInputOverlay(true);
    int visiblePixels=0;
    for (int y=0;y<g_keys.h;++y) {
        for (int x=0;x<g_keys.w;++x) {
            if (!(pix[y*g_keys.w+x] >> 24)) continue;
            assert(x>=6 && x<=40 && y>=6 && y<=40);
            ++visiblePixels;
        }
    }
    printf("Esc pixels=%d\n",visiblePixels);
    assert(visiblePixels>500);
    for (bool& visible : g_set.inputKeyVis) visible = true;
    RenderInputOverlay(true);
    int restored=0;
    for (int i=0;i<g_keys.w*g_keys.h;i++) if(pix[i]==0xffff0000) ++restored;
    assert(restored==red);
    auto bitmap=g_keys.bitmap;
    g_set.keepTopmost=false;
    g_set.hideOnCapture=false;
    InputOverlayApplySettings();
    assert(!(GetWindowLongPtrW(g_inputWnd,GWL_EXSTYLE)&WS_EX_TOPMOST));
    assert(bitmap==g_keys.bitmap);
    g_set.iRainbow=true;
    RenderInputOverlay();
    g_set.keyOverlay=false;
    InputOverlayApplySettings();
    assert(!g_keys.dc && !g_inputWnd);
    puts("keyboard OK");
    g_set.vis[ST_PING]=false;
    MetricsInit();
    MetricsSample(&s); printf("Refresh rate %lu Hz\n",s.refreshHz);
    PerfOverlayShow(true); TimeOverlayShow(true);
    assert(IsWindowVisible(g_perf.hwnd) && IsWindowVisible(g_time.hwnd));
    OverlayShutdown();
    MetricsShutdown();
    UiFreeFonts();
    GdiplusShutdown(token);
    puts("shutdown OK");
}

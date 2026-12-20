#include "app.h"
#include <map>
#include <string>

static const Skin kSkins[SK_COUNT] = {
    { L"gamer", 0xFF0B0B0C, 0xFF141516, 0xFF101A12, 0xFF232527, 0xFF22DD66, 0xFF1B7F41,
                0xFFFFFFFF, 0xFF8A9099, 0xFF22DD66, 0xFF04150A, 0xFF101112, false },
    { L"light", 0xFFF2F3F5, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFE3E5E9, 0xFF1877F2, 0xFF9EC3FA,
                0xFF0D0F12, 0xFF6B7280, 0xFF1877F2, 0xFFFFFFFF, 0xFFFFFFFF, false },
    { L"hud",   0xFF04080D, 0xFF0A1520, 0xFF07202C, 0xFF123243, 0xFF22D3EE, 0xFF137082,
                0xFFE6F6FB, 0xFF5B8598, 0xFF0E2C3A, 0xFF03181E, 0xFF071018, true },
    { L"mint",  0xFF0E1515, 0xFF192322, 0xFF20342D, 0xFF2A3A37, 0xFF67E3B2, 0xFF36765D,
                0xFFF0FAF6, 0xFF9DB3AD, 0xFF67E3B2, 0xFF09271D, 0xFF101A18, false },
    { L"blue",  0xFF0C1120, 0xFF19253B, 0xFF243B60, 0xFF30415D, 0xFF8BBAFF, 0xFF476499,
                0xFFF2F6FF, 0xFF9FB1CE, 0xFF8BBAFF, 0xFF0E2346, 0xFF111C30, false, 0xFF152649 },
    { L"lilac", 0xFF181621, 0xFF24212E, 0xFF312C3F, 0xFF3C354D, 0xFFC4A7FF, 0xFF68578C,
                0xFFF6F2FF, 0xFFB2A9C1, 0xFFC4A7FF, 0xFF251935, 0xFF1C1825, false }
};

static const Skin kDaySkins[SK_COUNT - SK_MINT] = {
    { L"mint",  0xFFEEF4F2, 0xFFFFFFFF, 0xFFE6F5F0, 0xFFD2E1DD, 0xFF09785D, 0xFF95C8B9,
                0xFF142723, 0xFF596E68, 0xFF09785D, 0xFFFFFFFF, 0xFFFFFFFF, false },
    { L"blue",  0xFFF2F6FF, 0xFFFCFDFF, 0xFFE7EFFF, 0xFFD2DFF2, 0xFF225CCA, 0xFFA1B9EB,
                0xFF14294A, 0xFF4E6385, 0xFF225CCA, 0xFFFFFFFF, 0xFFFFFFFF, false, 0xFFE1EDFF },
    { L"lilac", 0xFFF4F1F9, 0xFFFFFFFF, 0xFFF4F1FA, 0xFFE1DAEF, 0xFF7550B5, 0xFFBDA9DE,
                0xFF271E3C, 0xFF685F77, 0xFF7550B5, 0xFFFFFFFF, 0xFFFFFFFF, false }
};

static bool g_daySkin = false;
void RefreshSkinTheme() {
    DWORD light = 0, size = sizeof(light);
    g_daySkin = RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size) == ERROR_SUCCESS && light != 0;
}
const Skin& SkinAt(int index) {
    if (index < 0 || index >= SK_COUNT) index = SK_GAMER;
    return (g_daySkin && index >= SK_MINT) ? kDaySkins[index - SK_MINT] : kSkins[index];
}

const ARGB kPalette[8] = {
    0xFFFFFFFF, 0xFF22DD66, 0xFF00E5FF, 0xFFFFD400,
    0xFFFF6B4A, 0xFFFF2D55, 0xFF7C5CFF, 0xFF000000
};
const ARGB kBgPalette[6] = {
    0xFF1A237E, 0xFF000000, 0xFFFFFFFF, 0xFF1B5E20, 0xFF4A148C, 0xFFB71C1C
};
const wchar_t* kPingHosts[4] = { L"8.8.8.8", L"1.1.1.1", L"9.9.9.9", L"208.67.222.222" };
const wchar_t* kPingNames[4] = { L"Google DNS", L"Cloudflare", L"Quad9", L"OpenDNS" };

const float kKbUnitsW = 18.25f, kKbUnitsH = 6.25f;
const InputKeyDef kInputLayout[INPUT_KEY_COUNT] = {
    // Function row
    { L"Esc", VK_ESCAPE, 0.f, 0.f, 1.f },
    { L"F1", VK_F1,  2.f, 0.f, 1.f }, { L"F2", VK_F2,  3.f, 0.f, 1.f }, { L"F3", VK_F3,  4.f, 0.f, 1.f }, { L"F4", VK_F4,  5.f, 0.f, 1.f },
    { L"F5", VK_F5,  6.5f,0.f, 1.f }, { L"F6", VK_F6,  7.5f,0.f, 1.f }, { L"F7", VK_F7,  8.5f,0.f, 1.f }, { L"F8", VK_F8,  9.5f,0.f, 1.f },
    { L"F9", VK_F9, 11.f, 0.f, 1.f }, { L"F10",VK_F10,12.f, 0.f, 1.f }, { L"F11",VK_F11,13.f, 0.f, 1.f }, { L"F12",VK_F12,14.f, 0.f, 1.f },
    { L"PrtSc", VK_SNAPSHOT, 15.25f, 0.f, 1.f }, { L"ScrLk", VK_SCROLL, 16.25f, 0.f, 1.f }, { L"Pause", VK_PAUSE, 17.25f, 0.f, 1.f },
    // Number row
    { L"`", VK_OEM_3, 0.f, 1.25f, 1.f },
    { L"1", '1', 1.f, 1.25f, 1.f }, { L"2", '2', 2.f, 1.25f, 1.f }, { L"3", '3', 3.f, 1.25f, 1.f }, { L"4", '4', 4.f, 1.25f, 1.f },
    { L"5", '5', 5.f, 1.25f, 1.f }, { L"6", '6', 6.f, 1.25f, 1.f }, { L"7", '7', 7.f, 1.25f, 1.f }, { L"8", '8', 8.f, 1.25f, 1.f },
    { L"9", '9', 9.f, 1.25f, 1.f }, { L"0", '0', 10.f, 1.25f, 1.f },
    { L"-", VK_OEM_MINUS, 11.f, 1.25f, 1.f }, { L"=", VK_OEM_PLUS, 12.f, 1.25f, 1.f }, { L"Back", VK_BACK, 13.f, 1.25f, 2.f },
    { L"Ins", VK_INSERT, 15.25f, 1.25f, 1.f }, { L"Home", VK_HOME, 16.25f, 1.25f, 1.f }, { L"PgUp", VK_PRIOR, 17.25f, 1.25f, 1.f },
    // Top letter row
    { L"Tab", VK_TAB, 0.f, 2.25f, 1.5f },
    { L"Q", 'Q', 1.5f, 2.25f, 1.f }, { L"W", 'W', 2.5f, 2.25f, 1.f }, { L"E", 'E', 3.5f, 2.25f, 1.f }, { L"R", 'R', 4.5f, 2.25f, 1.f },
    { L"T", 'T', 5.5f, 2.25f, 1.f }, { L"Y", 'Y', 6.5f, 2.25f, 1.f }, { L"U", 'U', 7.5f, 2.25f, 1.f }, { L"I", 'I', 8.5f, 2.25f, 1.f },
    { L"O", 'O', 9.5f, 2.25f, 1.f }, { L"P", 'P', 10.5f, 2.25f, 1.f },
    { L"[", VK_OEM_4, 11.5f, 2.25f, 1.f }, { L"]", VK_OEM_6, 12.5f, 2.25f, 1.f }, { L"\\", VK_OEM_5, 13.5f, 2.25f, 1.5f },
    { L"Del", VK_DELETE, 15.25f, 2.25f, 1.f }, { L"End", VK_END, 16.25f, 2.25f, 1.f }, { L"PgDn", VK_NEXT, 17.25f, 2.25f, 1.f },
    // Home row
    { L"Caps", VK_CAPITAL, 0.f, 3.25f, 1.75f },
    { L"A", 'A', 1.75f, 3.25f, 1.f }, { L"S", 'S', 2.75f, 3.25f, 1.f }, { L"D", 'D', 3.75f, 3.25f, 1.f }, { L"F", 'F', 4.75f, 3.25f, 1.f },
    { L"G", 'G', 5.75f, 3.25f, 1.f }, { L"H", 'H', 6.75f, 3.25f, 1.f }, { L"J", 'J', 7.75f, 3.25f, 1.f }, { L"K", 'K', 8.75f, 3.25f, 1.f },
    { L"L", 'L', 9.75f, 3.25f, 1.f },
    { L";", VK_OEM_1, 10.75f, 3.25f, 1.f }, { L"'", VK_OEM_7, 11.75f, 3.25f, 1.f }, { L"Enter", VK_RETURN, 12.75f, 3.25f, 2.25f },
    // Bottom letter row
    { L"Shift", VK_LSHIFT, 0.f, 4.25f, 2.25f },
    { L"Z", 'Z', 2.25f, 4.25f, 1.f }, { L"X", 'X', 3.25f, 4.25f, 1.f }, { L"C", 'C', 4.25f, 4.25f, 1.f }, { L"V", 'V', 5.25f, 4.25f, 1.f },
    { L"B", 'B', 6.25f, 4.25f, 1.f }, { L"N", 'N', 7.25f, 4.25f, 1.f }, { L"M", 'M', 8.25f, 4.25f, 1.f },
    { L",", VK_OEM_COMMA, 9.25f, 4.25f, 1.f }, { L".", VK_OEM_PERIOD, 10.25f, 4.25f, 1.f }, { L"/", VK_OEM_2, 11.25f, 4.25f, 1.f },
    { L"Shift", VK_RSHIFT, 12.25f, 4.25f, 2.75f },
    { L"\x2191", VK_UP, 16.25f, 4.25f, 1.f },
    // Modifier row (right Alt/Ctrl also match Korean Han/Eng and Hanja keys)
    { L"Ctrl", VK_LCONTROL, 0.f, 5.25f, 1.25f }, { L"Win", VK_LWIN, 1.25f, 5.25f, 1.25f }, { L"Alt", VK_LMENU, 2.5f, 5.25f, 1.25f },
    { L"Space", VK_SPACE, 3.75f, 5.25f, 6.25f },
    { L"Alt", VK_RMENU, 10.f, 5.25f, 1.25f, VK_HANGUL }, { L"Win", VK_RWIN, 11.25f, 5.25f, 1.25f },
    { L"Menu", VK_APPS, 12.5f, 5.25f, 1.25f }, { L"Ctrl", VK_RCONTROL, 13.75f, 5.25f, 1.25f, VK_HANJA },
    { L"\x2190", VK_LEFT, 15.25f, 5.25f, 1.f }, { L"\x2193", VK_DOWN, 16.25f, 5.25f, 1.f }, { L"\x2192", VK_RIGHT, 17.25f, 5.25f, 1.f },
};

Settings g_set;

struct Tr { const char* key; const wchar_t* en; const wchar_t* ko; };
static const Tr kTr[] = {
{"app_name",            L"QuickStats",                      L"QuickStats"},
{"main_subtitle",       L"Game performance overlay",        L"게임 성능 오버레이"},
{"section_overlays",    L"OVERLAYS",                        L"오버레이"},
{"perf_card_title",     L"Performance",                     L"성능"},
{"perf_card_desc",      L"Hz · Ping · CPU · GPU · Memory", L"Hz · 핑 · CPU · GPU · 메모리"},
{"time_card_title",     L"Time & Clock",                    L"시간 & 시계"},
{"time_card_desc",      L"Clock · Date",                    L"시계 · 날짜"},
{"start_perf",          L"Start Performance Overlay",       L"성능 오버레이 시작"},
{"stop_perf",           L"Stop Performance Overlay",        L"성능 오버레이 중지"},
{"perf_settings",       L"Performance Overlay Settings",    L"성능 오버레이 설정"},
{"start_time",          L"Start Time Overlay",              L"시계 오버레이 시작"},
{"stop_time",           L"Stop Time Overlay",               L"시계 오버레이 중지"},
{"time_settings",       L"Time Overlay Settings",           L"시계 오버레이 설정"},
{"input_card_title",    L"Keyboard Overlay",                   L"키보드 오버레이"},
{"input_card_desc",     L"87-key layout",                 L"87키 텐키리스"},
{"start_input",         L"Start Keyboard Overlay",              L"키보드 오버레이 시작"},
{"stop_input",          L"Stop Keyboard Overlay",               L"키보드 오버레이 중지"},
{"input_settings",      L"Keyboard Overlay Settings",           L"키보드 오버레이 설정"},
{"go_premium",          L"Go Premium",                      L"프리미엄 이용하기"},
{"premium_desc",        L"Every feature unlocked",
                        L"모든 기능이 해제됨"},
{"premium_price",       L"FREE",                            L"무료"},
{"settings_title",      L"Settings",                        L"설정"},
{"settings_skin",       L"Screen skin",                     L"화면 스킨"},
{"settings_skin_desc",  L"Mint, Blue and Lilac follow the Windows app theme.",
                        L"민트, 블루, 라일락은 Windows 앱 테마에 맞춰 바뀝니다."},
{"skin_mint",           L"Mint Solid",                       L"민트 솔리드"},
{"skin_blue",           L"Blue Gradient",                   L"블루 그라데이션"},
{"skin_lilac",          L"Lilac Outline",                   L"라일락 라인"},
{"skin_gamer",          L"Dark Gamer · neon green",         L"Dark Gamer · 네온 그린"},
{"skin_light",          L"Clean Minimal · light",           L"Clean Minimal · 라이트"},
{"skin_hud",            L"Tech HUD · cyan",                 L"Tech HUD · 시안"},
{"settings_language",   L"Language",                        L"언어"},
{"settings_options",    L"Options",                         L"옵션"},
{"input_section",       L"KEYBOARD OVERLAY",                   L"키보드 오버레이"},
{"input_keyboard",      L"Keyboard display",                L"키보드 표시"},
{"input_keyboard_d",    L"Show pressed keys in real time.", L"누른 키를 실시간으로 표시합니다."},
{"input_border",        L"Key border",                      L"키 테두리"},
{"input_border_d",      L"Draw an outline around each key.", L"각 키 주변에 테두리를 그립니다."},
{"input_bg",            L"Key background",                  L"키 배경"},
{"input_bg_d",          L"Fill each key with a background color.", L"각 키에 배경색을 채웁니다."},
{"input_opacity",       L"Overlay opacity",                 L"키보드 오버레이 투명도"},
{"input_text_opacity",  L"Text opacity",                    L"입력 글자 투명도"},
{"input_position",      L"Position",                         L"위치"},
{"input_layout",        L"Keys",                            L"키"},
{"input_key_hint", L"Click to select keys. Ctrl+click for multiple keys. Right-click to hide or show a key.",
                   L"키를 클릭해 선택하세요. Ctrl+클릭으로 여러 키를 선택하고, 우클릭으로 키를 숨기거나 다시 표시할 수 있습니다."},
{"hide_keys", L"Hide selected", L"선택 숨기기"},
{"show_keys", L"Show selected", L"선택 표시"},
{"show_all_keys", L"Show all", L"전체 표시"},
{"input_key_color",     L"Key color",                       L"키 색상"},
{"input_effects",       L"COLOR EFFECTS",                   L"색상 효과"},
{"input_flow_d",        L"Sweeps across key text and borders.",
                        L"키 글자와 테두리를 쓸고 지나갑니다."},
{"opt_hide_capture",    L"Hide overlay in screenshots",     L"스크린샷에서 오버레이 숨기기"},
{"opt_hide_capture_d",  L"Excludes the overlay windows from screenshots and screen recordings.",
                        L"화면 캡처와 화면 녹화에서 오버레이 창을 제외합니다."},
{"opt_topmost",         L"Keep overlay above other windows", L"오버레이를 항상 위에 유지"},
{"opt_topmost_d",       L"Re-asserts topmost every second. Borderless-window games only — exclusive fullscreen cannot be overlaid.",
                        L"1초마다 항상 위 상태를 다시 적용합니다. 전체화면 독점 모드 게임에는 표시되지 않습니다."},
{"perf_title",          L"Performance Overlay Settings",    L"성능 오버레이 설정"},
{"time_title",          L"Time Overlay Settings",           L"시계 오버레이 설정"},
{"preview",             L"Preview",                         L"미리보기"},
{"background",          L"Background",                      L"배경"},
{"opacity",             L"Opacity",                         L"불투명도"},
{"text_opacity",        L"Text Opacity",                    L"글자 불투명도"},
{"text_colors",         L"Text Colors",                     L"글자 색상"},
{"rainbow_text",        L"Rainbow text",                    L"무지개 텍스트"},
{"custom_gradient",     L"Custom gradient",                 L"커스텀 그라데이션"},
{"gradient_hint",       L"Drag to move · click to recolor · right-click to delete",
                        L"드래그로 이동 · 클릭해서 색 변경 · 오른쪽 클릭으로 삭제"},
{"gradient_add",        L"+ Add color",                     L"+ 색 추가"},
{"flow_on_note",        L"Flowing colors are on, so the per-item colors below are paused.",
                        L"흐르는 색이 켜져 있어 아래 항목별 색상은 잠시 꺼집니다."},
{"iv_frame",            L"1 frame",                         L"1 프레임"},
{"advanced_title",      L"Advanced (pull-out stats)",       L"고급 (펼치기 통계)"},
{"advanced_desc",       L"A pull-out arrow appears on the left edge of the overlay so you can see min/max/avg and a graph for each stat.",
                        L"오버레이 왼쪽에 펼치기 화살표가 나타나 각 항목의 최소/최대/평균과 그래프를 볼 수 있습니다."},
{"advanced_enable",     L"Enable Advanced stats",           L"고급 통계 사용"},
{"advanced_warning",    L"While this is on, the overlay bar itself accepts clicks even when locked (so you can click the arrow). Everything else on screen still works normally.",
                        L"이 기능을 켜면 잠금 상태에서도 오버레이 바가 클릭을 받습니다(화살표를 누를 수 있도록). 화면의 나머지는 정상 동작합니다."},
{"smooth_motion",       L"Smooth motion (animate the arrow & panel)",
                        L"부드러운 모션 (화살표·패널 애니메이션)"},
{"update_interval",     L"Update Interval",                 L"갱신 주기"},
{"position",            L"Position",                        L"위치"},
{"unlock_drag",         L"Unlock (drag the overlay anywhere)", L"잠금 해제 (오버레이를 자유롭게 드래그)"},
{"perf_unlock_hint",    L"Unlocked — start the overlay, then drag the bar to move it. Position presets are disabled while unlocked.",
                        L"잠금 해제됨 — 오버레이를 시작한 뒤 바를 드래그해 옮기세요. 해제 중에는 위치 프리셋이 비활성화됩니다."},
{"time_unlock_hint",    L"Unlocked — start the overlay, then drag the clock to move it.",
                        L"잠금 해제됨 — 오버레이를 시작한 뒤 시계를 드래그해 옮기세요."},
{"pos_top",             L"Top",                             L"위"},
{"pos_bottom",          L"Bottom",                          L"아래"},
{"net_unit_bits",       L"Show speed in bits",              L"속도를 비트로 표시"},
{"net_unit_bits_desc",  L"On: Mbps / Kbps (matches speed tests). Off: MB/s / KB/s",
                        L"켬: Mbps / Kbps (속도측정 사이트와 동일). 끔: MB/s / KB/s"},
{"time_show_ms",        L"Show milliseconds on seconds (e.g. 59.123)",
                        L"초에 밀리초 표시 (예: 59.123)"},
{"time_fields",         L"Fields",                          L"항목"},
{"ping_server",         L"Ping server",                     L"핑 서버"},
{"reset_defaults",      L"Reset to Defaults",               L"기본값으로 초기화"},
{"bar_width",           L"Bar width",                       L"바 너비"},
{"bar_wrap",            L"Fit to text",                     L"글씨 폭에 맞춤"},
{"bar_full",            L"Full screen width",               L"화면 전체 폭"},
{"overlap_hint",        L"If both overlays sit on the same edge they move aside automatically — side by side when both fit to text, stacked otherwise.",
                        L"두 오버레이가 같은 모서리에 있으면 자동으로 비켜섭니다. 둘 다 글씨 폭이면 나란히, 아니면 위아래로 놓입니다."},
{"time_zone",           L"Time zone",                       L"시간대"},
{"tz_device",           L"Device default",                  L"시스템 기본값"},
{"tz_search",           L"Search city or region",           L"도시 또는 지역 검색"},
{"pick_color",          L"Pick a color",                    L"색상 선택"},
{"btn_ok",              L"OK",                              L"확인"},
{"btn_cancel",          L"Cancel",                          L"취소"},
{"tray_show",           L"Open QuickStats",                 L"QuickStats 열기"},
{"tray_exit",           L"Exit",                            L"종료"},
{"tray_tip",            L"Closing the window keeps the overlays running. Quit from the tray icon.",
                        L"창을 닫아도 오버레이는 계속 켜져 있습니다. 완전히 끄려면 트레이 아이콘에서 종료하세요."},
{"back",                L"Back",                            L"뒤로"},
{"lbl_hz",             L"Hz",                             L"Hz"},
{"lbl_ping",            L"Ping",                            L"Ping"},
{"lbl_net",             L"Net",                             L"Net"},
{"lbl_cpu",             L"CPU",                             L"CPU"},
{"lbl_gpu",             L"GPU",                             L"GPU"},
{"lbl_mem",             L"Mem",                             L"Mem"},
{"lbl_storage",         L"Storage",                         L"Storage"},
{"tf_month",            L"Month",                           L"월"},
{"tf_day",              L"Day",                             L"일"},
{"tf_year",             L"Year",                            L"연도"},
{"tf_weekday",          L"Weekday",                         L"요일"},
{"tf_hour",             L"Hour",                            L"시"},
{"tf_minute",           L"Minute",                          L"분"},
{"tf_second",           L"Second",                          L"초"},
{"premium_title",       L"Premium",                         L"프리미엄"},
{"premium_onetime",     L"INCLUDED",                        L"기본 제공"},
{"premium_sub",         L"Every feature is already unlocked in the Windows build.",
                        L"윈도우 버전에서는 모든 기능이 이미 해제되어 있습니다."},
{"feat_ads_t",          L"No ads",                          L"광고 없음"},
{"feat_ads_d",          L"No banners, no interstitials",     L"배너도 전면 광고도 없음"},
{"feat_rainbow_t",      L"All stat colors",                 L"모든 항목 색상"},
{"feat_rainbow_d",      L"Full palette on every stat",       L"모든 항목에 전체 팔레트 사용"},
{"feat_gradient_t",     L"Background & opacity",            L"배경 & 불투명도"},
{"feat_gradient_d",     L"Tune the bar to your desktop",     L"바탕화면에 맞게 바를 조절"},
{"feat_ping_t",         L"Custom ping server",              L"핑 서버 선택"},
{"feat_ping_d",         L"Test latency against any host",    L"원하는 서버로 지연 시간 측정"},
{"premium_cta",         L"All Unlocked",                    L"모두 해제됨"},
{"version",             L"QuickStats for Windows · v25.2.1",L"QuickStats for Windows · v25.2.1"},
{"weekday_short",       L"Mon Tue Wed Thu Fri Sat Sun",     L"월 화 수 목 금 토 일"},
};

const wchar_t* T(const char* key) {
    for (const auto& t : kTr)
        if (strcmp(t.key, key) == 0) return g_set.lang == 1 ? t.ko : t.en;
    static wchar_t miss[64];
    MultiByteToWideChar(CP_ACP, 0, key, -1, miss, 64);
    return miss;
}

static std::wstring IniPath() {
    wchar_t path[MAX_PATH] = L"";
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, path)))
        return L"quickstats.ini";
    std::wstring dir = std::wstring(path) + L"\\QuickStats";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\settings.ini";
}

static void W(FILE* f, const char* k, long v) { fprintf(f, "%s=%ld\n", k, v); }

void SaveSettings() {
    std::wstring p = IniPath();
    FILE* f = _wfopen(p.c_str(), L"w");
    if (!f) return;
    W(f, "skin", g_set.skin);
    W(f, "lang", g_set.lang);
    W(f, "hideCapture", g_set.hideOnCapture);
    W(f, "keepTopmost", g_set.keepTopmost);
    W(f, "keyOverlay", g_set.keyOverlay);
    W(f, "inputBorderOn", g_set.inputBorderOn);
    W(f, "inputBorderColor", (long)g_set.inputBorderColor);
    W(f, "inputBgOn", g_set.inputBgOn);
    W(f, "inputBgColor", (long)g_set.inputBgColor);
    W(f, "inputBgOpacity", g_set.inputBgOpacity);
    W(f, "inputTextOpacity", g_set.inputTextOpacity);
    W(f, "inputPreset", g_set.inputPreset);
    for (int i = 0; i < INPUT_KEY_COUNT; ++i) { char k[32]; sprintf(k, "tklKey%d", i); W(f, k, g_set.inputKeyVis[i]); }
    for (int i = 0; i < INPUT_KEY_COUNT; ++i) { char k[32]; sprintf(k, "tklKeyCol%d", i); W(f, k, (long)g_set.inputKeyColor[i]); }
    W(f, "iRainbow", g_set.iRainbow);
    W(f, "iGradient", g_set.iGradient);
    W(f, "iGradCount", g_set.iGradCount);
    for (int i = 0; i < 8; ++i) {
        char k[32];
        sprintf(k, "iGradC%d", i); W(f, k, (long)g_set.iGradColor[i]);
        sprintf(k, "iGradP%d", i); W(f, k, (long)(g_set.iGradPos[i] * 10000));
    }
    W(f, "bgColor", (long)g_set.bgColor);
    W(f, "bgOpacity", g_set.bgOpacity);
    W(f, "textOpacity", g_set.textOpacity);
    W(f, "netUseBits", g_set.netUseBits);
    for (int i = 0; i < ST_COUNT; ++i) {
        char k[32];
        sprintf(k, "vis%d", i);   W(f, k, g_set.vis[i]);
        sprintf(k, "color%d", i); W(f, k, (long)g_set.statColor[i]);
    }
    W(f, "interval", g_set.intervalMs);
    W(f, "locked", g_set.locked);
    W(f, "fullWidth", g_set.fullWidth);
    W(f, "advanced", g_set.advanced);
    W(f, "procList", g_set.procList);
    W(f, "smoothMotion", g_set.smoothMotion);
    W(f, "rainbow", g_set.rainbow);
    W(f, "gradient", g_set.gradient);
    W(f, "gradCount", g_set.gradCount);
    for (int i = 0; i < 8; ++i) {
        char k[32];
        sprintf(k, "gradC%d", i); W(f, k, (long)g_set.gradColor[i]);
        sprintf(k, "gradP%d", i); W(f, k, (long)(g_set.gradPos[i] * 10000));
    }
    W(f, "preset", g_set.preset);
    W(f, "customX", g_set.customX);
    W(f, "customY", g_set.customY);
    W(f, "pingHost", g_set.pingHostIdx);
    W(f, "tBgColor", (long)g_set.tBgColor);
    W(f, "tBgOpacity", g_set.tBgOpacity);
    W(f, "tTextOpacity", g_set.tTextOpacity);
    for (int i = 0; i < TF_COUNT; ++i) {
        char k[32];
        sprintf(k, "tvis%d", i);   W(f, k, g_set.tVis[i]);
        sprintf(k, "tcolor%d", i); W(f, k, (long)g_set.tColor[i]);
    }
    W(f, "decimalSec", g_set.decimalSeconds);
    W(f, "tInterval", g_set.tIntervalMs);
    W(f, "tLocked", g_set.tLocked);
    W(f, "tFullWidth", g_set.tFullWidth);
    W(f, "tRainbow", g_set.tRainbow);
    W(f, "tGradient", g_set.tGradient);
    W(f, "tGradCount", g_set.tGradCount);
    for (int i = 0; i < 8; ++i) {
        char k[32];
        sprintf(k, "tGradC%d", i); W(f, k, (long)g_set.tGradColor[i]);
        sprintf(k, "tGradP%d", i); W(f, k, (long)(g_set.tGradPos[i] * 10000));
    }
    W(f, "tPreset", g_set.tPreset);
    W(f, "tCustomX", g_set.tCustomX);
    W(f, "tCustomY", g_set.tCustomY);
    {
        char tz[256] = "";
        WideCharToMultiByte(CP_UTF8, 0, g_set.tzKey, -1, tz, sizeof(tz), nullptr, nullptr);
        fprintf(f, "tzKey=%s\n", tz);
    }
    fclose(f);
}

void LoadSettings() {
    if (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN) g_set.lang = 1;

    std::wstring p = IniPath();
    FILE* f = _wfopen(p.c_str(), L"r");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "tzKey=", 6) == 0) {
            char* v = line + 6;
            v[strcspn(v, "\r\n")] = 0;
            MultiByteToWideChar(CP_UTF8, 0, v, -1, g_set.tzKey, 128);
            continue;
        }
        char key[64]; long val;
        if (sscanf(line, "%63[^=]=%ld", key, &val) != 2) continue;
        std::string k(key);
        auto is = [&](const char* n) { return k == n; };
        if      (is("skin"))        g_set.skin = (val >= 0 && val < SK_COUNT) ? (int)val : 0;
        else if (is("lang"))        g_set.lang = (int)val ? 1 : 0;
        else if (is("hideCapture")) g_set.hideOnCapture = val != 0;
        else if (is("keepTopmost")) g_set.keepTopmost = val != 0;
        else if (is("keyOverlay")) g_set.keyOverlay = val != 0;
        else if (is("inputBorderOn")) g_set.inputBorderOn = val != 0;
        else if (is("inputBorderColor")) g_set.inputBorderColor = (ARGB)val;
        else if (is("inputBgOn")) g_set.inputBgOn = val != 0;
        else if (is("inputBgColor")) g_set.inputBgColor = (ARGB)val;
        else if (is("inputBgOpacity")) g_set.inputBgOpacity = (int)val;
        else if (is("inputTextOpacity")) g_set.inputTextOpacity = (int)val;
        else if (is("inputPreset")) g_set.inputPreset = (int)val;
        else if (k.rfind("tklKeyCol", 0) == 0) { int i = atoi(k.c_str()+9); if (i >= 0 && i < INPUT_KEY_COUNT) g_set.inputKeyColor[i] = (ARGB)val; }
        else if (k.rfind("tklKey", 0) == 0) { int i = atoi(k.c_str()+6); if (i >= 0 && i < INPUT_KEY_COUNT) g_set.inputKeyVis[i] = val != 0; }
        else if (is("iRainbow"))    g_set.iRainbow = val != 0;
        else if (is("iGradient"))   g_set.iGradient = val != 0;
        else if (is("iGradCount"))  g_set.iGradCount = (val < 1) ? 1 : (val > 8 ? 8 : (int)val);
        else if (k.rfind("iGradC", 0) == 0 && k.size() == 7) { int i = k[6] - '0'; if (i >= 0 && i < 8) g_set.iGradColor[i] = (ARGB)val; }
        else if (k.rfind("iGradP", 0) == 0 && k.size() == 7) { int i = k[6] - '0'; if (i >= 0 && i < 8) g_set.iGradPos[i] = val / 10000.f; }
        else if (is("bgColor"))     g_set.bgColor = (ARGB)val;
        else if (is("bgOpacity"))   g_set.bgOpacity = (int)val;
        else if (is("textOpacity")) g_set.textOpacity = (int)val;
        else if (is("netUseBits"))  g_set.netUseBits = val != 0;
        else if (is("interval"))    g_set.intervalMs = (int)val;
        else if (is("locked"))      g_set.locked = val != 0;
        else if (is("fullWidth"))   g_set.fullWidth = val != 0;
        else if (is("advanced"))    g_set.advanced = val != 0;
        else if (is("procList"))    g_set.procList = val != 0;
        else if (is("smoothMotion")) g_set.smoothMotion = val != 0;
        else if (is("rainbow"))     g_set.rainbow = val != 0;
        else if (is("gradient"))    g_set.gradient = val != 0;
        else if (is("gradCount"))   g_set.gradCount = (val < 1) ? 1 : (val > 8 ? 8 : (int)val);
        else if (is("tRainbow"))    g_set.tRainbow = val != 0;
        else if (is("tGradient"))   g_set.tGradient = val != 0;
        else if (is("tGradCount"))  g_set.tGradCount = (val < 1) ? 1 : (val > 8 ? 8 : (int)val);
        else if (is("preset"))      g_set.preset = (int)val ? 1 : 0;
        else if (is("customX"))     g_set.customX = (int)val;
        else if (is("customY"))     g_set.customY = (int)val;
        else if (is("pingHost"))    g_set.pingHostIdx = (int)val & 3;
        else if (is("tBgColor"))    g_set.tBgColor = (ARGB)val;
        else if (is("tBgOpacity"))  g_set.tBgOpacity = (int)val;
        else if (is("tTextOpacity"))g_set.tTextOpacity = (int)val;
        else if (is("decimalSec"))  g_set.decimalSeconds = val != 0;
        else if (is("tInterval"))   g_set.tIntervalMs = (int)val;
        else if (is("tLocked"))     g_set.tLocked = val != 0;
        else if (is("tFullWidth"))  g_set.tFullWidth = val != 0;
        else if (is("tPreset"))     g_set.tPreset = (int)val ? 1 : 0;
        else if (is("tCustomX"))    g_set.tCustomX = (int)val;
        else if (is("tCustomY"))    g_set.tCustomY = (int)val;
        else if (k.rfind("vis", 0) == 0 && k.size() == 4) {
            int i = k[3] - '0'; if (i >= 0 && i < ST_COUNT) g_set.vis[i] = val != 0;
        } else if (k.rfind("color", 0) == 0 && k.size() == 6) {
            int i = k[5] - '0'; if (i >= 0 && i < ST_COUNT) g_set.statColor[i] = (ARGB)val;
        } else if (k.rfind("tvis", 0) == 0 && k.size() == 5) {
            int i = k[4] - '0'; if (i >= 0 && i < TF_COUNT) g_set.tVis[i] = val != 0;
        } else if (k.rfind("tcolor", 0) == 0 && k.size() == 7) {
            int i = k[6] - '0'; if (i >= 0 && i < TF_COUNT) g_set.tColor[i] = (ARGB)val;
        } else if (k.rfind("gradC", 0) == 0 && k.size() == 6) {
            int i = k[5] - '0'; if (i >= 0 && i < 8) g_set.gradColor[i] = (ARGB)val;
        } else if (k.rfind("gradP", 0) == 0 && k.size() == 6) {
            int i = k[5] - '0'; if (i >= 0 && i < 8) g_set.gradPos[i] = val / 10000.f;
        } else if (k.rfind("tGradC", 0) == 0 && k.size() == 7) {
            int i = k[6] - '0'; if (i >= 0 && i < 8) g_set.tGradColor[i] = (ARGB)val;
        } else if (k.rfind("tGradP", 0) == 0 && k.size() == 7) {
            int i = k[6] - '0'; if (i >= 0 && i < 8) g_set.tGradPos[i] = val / 10000.f;
        }
    }
    fclose(f);
}

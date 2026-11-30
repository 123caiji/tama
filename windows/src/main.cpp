#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WINVER
#define WINVER 0x0601
#endif
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
// MSVC's GDI+ headers call unqualified min()/max() inside inline helpers; NOMINMAX
// removes the macros, so the std overloads must be visible before <gdiplus.h>.
#include <algorithm>
using std::min;
using std::max;
#include <objidl.h>
#include <gdiplus.h>
#include <wtsapi32.h>
#include <string>
#include <ctime>
#include <vector>
#include <cmath>
#include <cwchar>
#include "KeyMap.hpp"
#include "InputEngine.hpp"
#include "CatPhysics.hpp"
#include "CatLife.hpp"
#include "CatRenderer.hpp"
#include "Reminder.hpp"
const char* g_lastActivity = "startup";   // 崩溃时记录最后阶段

// ---- 程序合成音效（不引入任何素材文件）----
namespace tama_sound {
constexpr int kRate = 22050;

inline void putHeader(std::vector<BYTE>& b, int dataBytes) {
    auto put32 = [&](size_t off, DWORD v) { memcpy(&b[off], &v, 4); };
    auto put16 = [&](size_t off, WORD v) { memcpy(&b[off], &v, 2); };
    b.assign(44 + dataBytes, 0);
    memcpy(&b[0], "RIFF", 4);
    put32(4, (DWORD)(36 + dataBytes));
    memcpy(&b[8], "WAVEfmt ", 8);
    put32(16, 16); put16(20, 1); put16(22, 1);
    put32(24, kRate); put32(28, kRate * 2);
    put16(32, 2); put16(34, 16);
    memcpy(&b[36], "data", 4);
    put32(40, (DWORD)dataBytes);
}

/// 一次轻轻的按键「哒」：18ms 噪声 + 指数衰减 + 低通
inline const std::vector<BYTE>& clickWav() {
    static std::vector<BYTE> wav;
    if (!wav.empty()) return wav;
    const int n = kRate * 18 / 1000;
    std::vector<short> pcm(n);
    float lp = 0.0f;
    unsigned seed = 12345u;
    for (int i = 0; i < n; i++) {
        seed = seed * 1103515245u + 12345u;
        float noise = ((float)((seed >> 16) & 0x7fff) / 16384.0f) - 1.0f;
        lp += (noise - lp) * 0.35f;
        float env = std::exp(-(float)i / (float)n * 7.0f);
        pcm[i] = (short)(lp * env * 5200.0f);
    }
    putHeader(wav, n * 2);
    memcpy(&wav[44], pcm.data(), pcm.size() * 2);
    return wav;
}

/// 呼噜：900ms 低频调幅噪声（28Hz），音量很低
inline const std::vector<BYTE>& purrWav() {
    static std::vector<BYTE> wav;
    if (!wav.empty()) return wav;
    const int n = kRate * 900 / 1000;
    std::vector<short> pcm(n);
    float lp = 0.0f;
    unsigned seed = 987654321u;
    for (int i = 0; i < n; i++) {
        seed = seed * 1103515245u + 12345u;
        float noise = ((float)((seed >> 16) & 0x7fff) / 16384.0f) - 1.0f;
        lp += (noise - lp) * 0.06f;
        float t = (float)i / (float)kRate;
        float am = 0.55f + 0.45f * std::sin(t * 6.2831853f * 28.0f);
        float fade = std::min(1.0f, std::min(t / 0.08f, (0.9f - t) / 0.15f));
        pcm[i] = (short)(lp * am * fade * 2600.0f);
    }
    putHeader(wav, n * 2);
    memcpy(&wav[44], pcm.data(), pcm.size() * 2);
    return wav;
}

inline void play(const std::vector<BYTE>& wav) {
    PlaySoundW(reinterpret_cast<LPCWSTR>(wav.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

}  // namespace tama_sound

#include "SkinLibrary.hpp"

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1 0x00000200
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x00000800
#endif

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "wtsapi32.lib")

namespace {

constexpr const wchar_t* APP_VERSION = L"0.12.0";
constexpr const wchar_t* VERSION_PROP = L"TamaVersion"; // set on the tray owner window so newer builds can take over older ones
constexpr const wchar_t* TRAY_OWNER_CLASS = L"TamaTrayOwnerClass";
constexpr const wchar_t* OVERLAY_CLASS = L"TamaOverlayWindowClass";
constexpr double FRAME_INTERVAL = 1.0 / 60.0;
// ---- 更新检查（安全受限）----
// 只做「查询 + 打开固定下载页」，**绝不下载、绝不执行任何远端文件**。
constexpr const wchar_t* OWN_REPO = L"123caiji/tama";
constexpr const wchar_t* UPSTREAM_REPO = L"chanke17/KuroCat";
constexpr const wchar_t* OWN_RELEASES_URL = L"https://github.com/123caiji/tama/releases/latest";
constexpr const wchar_t* UPSTREAM_RELEASES_URL = L"https://github.com/chanke17/KuroCat/releases/latest";
constexpr const wchar_t* UPSTREAM_BASELINE = L"1.4.0";          // 本项目移植时的上游版本
constexpr DWORD UPDATE_AUTO_INTERVAL_SEC = 6u * 3600u;          // 自动检查最短间隔 6h
constexpr size_t UPDATE_MAX_BODY = 65536;                       // 响应体上限 64KB
// 兼容遗留死代码的占位（应用内下载链路已不可达：startInAppUpdate 只打开浏览器）
constexpr const wchar_t* UPDATE_PAGE_URL = L"https://github.com/123caiji/tama/releases/latest";
constexpr const wchar_t* UPDATE_WIN_EXE_PATH = L"/"; // 不再下载可执行文件
constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT WM_WAKE_EXISTING = WM_APP + 2;
constexpr UINT WM_UPDATE_CHECK_DONE = WM_APP + 3;
constexpr UINT WM_UPDATE_DOWNLOAD_DONE = WM_APP + 4;
constexpr UINT WM_REQUEST_QUIT = WM_APP + 5; // posted by a newer / elevated instance that is taking over
constexpr UINT_PTR TIMER_RENDER = 1;
constexpr int HOTKEY_CLICKTHROUGH_ID = 101;
UINT g_msgTaskbarCreated = 0;
bool g_dshSleep = false;   // DSH 状态桥：外部要求睡觉

enum MenuCmd : UINT {
    CMD_TOGGLE_VISIBLE = 1001,
    CMD_TOGGLE_CLICKTHROUGH,
    CMD_TOGGLE_TOPMOST,
    CMD_TOGGLE_AUTOHIDE_FS,
    CMD_TOGGLE_AUTOSTART,
    CMD_TOGGLE_BADGES,
    CMD_TOGGLE_MOUSE_BADGES,
    CMD_TOGGLE_KEY_LEGENDS,
    CMD_TOGGLE_FOOT,
    CMD_TOGGLE_TAIL,
    CMD_TOGGLE_MARQUEE,
    CMD_TOGGLE_PET,
    CMD_OBS_OFF,
    CMD_OBS_TRANSPARENT,
    CMD_OBS_GREENSCREEN,
    CMD_TOGGLE_OBS_HIDE,
    CMD_TOGGLE_EDIT,
    CMD_LANG_ZH,
    CMD_LANG_EN,
    CMD_COAT_BLACK,
    CMD_COAT_SIAMESE,
    CMD_COAT_SHORTHAIR,
    CMD_COAT_ORANGE_WHITE,
    CMD_COAT_DAZED,
    CMD_KB_MILK,
    CMD_KB_HACKER,
    CMD_KB_RETRO,
    CMD_EYE_LIME,
    CMD_EYE_BLUE,
    CMD_EYE_AMBER,
    CMD_EYE_CYAN,
    CMD_EYE_SOFT_AMBER,
    CMD_EYE_REFERENCE_HAZEL,
    CMD_SCALE_65,
    CMD_SCALE_85,
    CMD_SCALE_100,
    CMD_SCALE_125,
    CMD_SCALE_150,
    CMD_DEMO_BURST,
    CMD_RESET_POS,
    CMD_CHECK_UPDATE,
    CMD_REMIND_REST_TOGGLE,
    CMD_REMIND_REST_25,
    CMD_REMIND_REST_45,
    CMD_REMIND_REST_60,
    CMD_REMIND_REST_90,
    CMD_REMIND_WATER_TOGGLE,
    CMD_REMIND_WATER_30,
    CMD_REMIND_WATER_60,
    CMD_REMIND_WATER_90,
    CMD_REMIND_SIT_TOGGLE,
    CMD_REMIND_DND,
    CMD_REMIND_TEST,
    CMD_FEED_TREAT,
    CMD_TOGGLE_SOUND,
    CMD_WANDER_NOW,
    CMD_TOGGLE_WANDER,
    CMD_OPEN_UPDATE,
    CMD_RELAUNCH_ADMIN,
    CMD_TOGGLE_RUN_AS_ADMIN,
    CMD_QUIT,
    CMD_COAT_TABBY,
    CMD_EYE_OLIVE_GOLD,
    CMD_TABLET_AUTO,
    CMD_TABLET_ON,
    CMD_TABLET_OFF,
    CMD_IMPORT_SKIN,
    CMD_OPEN_WORKSHOP,
    CMD_OPEN_SKINS_DIR,
    // ---- 气泡对话 & AI 桥（设置面板）----
    CMD_OPEN_SETTINGS_PANEL,
    CMD_BUBBLE_TOGGLE,
    CMD_BUBBLE_STYLE_0,
    CMD_BUBBLE_STYLE_1,
    CMD_BUBBLE_STYLE_2,
    CMD_BUBBLE_FONT_S,
    CMD_BUBBLE_FONT_M,
    CMD_BUBBLE_FONT_L,
    CMD_BUBBLE_HOLD_S,
    CMD_BUBBLE_HOLD_N,
    CMD_BUBBLE_HOLD_L,
    CMD_BUBBLE_STATUS_TOGGLE,
    CMD_BUBBLE_DETAIL_TOGGLE,
    CMD_BUBBLE_KEYS_TOGGLE,
    CMD_BUBBLE_TEST_SAY,
    CMD_AI_BRIDGE_TOGGLE,
    CMD_AI_ONCE,
    CMD_AI_OPEN_CONFIG,
    CMD_FEED_KIBBLE,        // 喂一袋猫粮
    CMD_LIFE_STATUS,        // 查看它现在的状态
    CMD_LIFE_TALK_TOGGLE,   // 自己找话说 开关
    CMD_LIFE_WEATHER_TOGGLE,// 天气感知 开关
    CMD_SKIN_SELECT_BASE = 4000,  // + index into AppState::skins.skins
    CMD_SKIN_DELETE_BASE = 5000,
    CMD_SKIN_RANGE = 900
};
constexpr const wchar_t* DRESSING_ROOM_CLASS = L"TamaDressingRoomClass";
constexpr int IDC_DRESSING_CHOOSE = 11;

// ==================== 设置面板（气泡对话 / AI 桥）====================
constexpr const wchar_t* SETTINGS_PANEL_CLASS = L"TamaSettingsPanelClass";
enum : int {
    IDC_SP_BUBBLE_ON = 301,   // 气泡总开关
    IDC_SP_STYLE,             // 气泡样式 0 卡片 1 极简 2 暗色
    IDC_SP_FONT,              // 字号 小 / 中 / 大
    IDC_SP_HOLD,              // 停留 短 / 标准 / 长
    IDC_SP_STATUS,            // 状态变化气泡
    IDC_SP_DETAIL,            // 状态气泡里的工具 / 文件详情
    IDC_SP_KEYS,              // 按键 / 摸猫碎碎念气泡
    IDC_SP_TEST,              // 立即弹一条测试气泡
    IDC_SP_AI_ON,             // 随 Tama 启动自动运行 AI 桥
    IDC_SP_AI_URL,            // 接口地址
    IDC_SP_AI_MODEL,          // 模型
    IDC_SP_AI_KEY,            // API Key
    IDC_SP_AI_STYLE,          // 人设风格预设
    IDC_SP_AI_SAVE,           // 保存并应用
    IDC_SP_AI_OPEN,           // 打开 ai.json
    IDC_SP_AI_ONCE,           // 立即让 AI 说一句
    IDC_SP_CLOSE,
    IDC_SP_HINT               // status hint
};

struct AppState {
    HWND hwnd = nullptr;
    HWND menuOwnerHwnd = nullptr; // Non-NOACTIVATE helper window so TrackPopupMenu from tray NEVER fails!
    HICON trayIcon = nullptr;
    NOTIFYICONDATAW nid = {};

    CatSettings settings;
    InputEngine input;
    CatPhysics physics;
    tama_life::Engine life;          // 生活层：时间 / 天气 / 击键 → 饥饿 / 情绪 / 自发说话
    SkinLibrary skins;
    HWND dressingRoom = nullptr;    // 「换装间」 import window (nullptr when closed)
    HWND settingsPanel = nullptr;   // 「设置面板」气泡 / AI 配置窗口 (nullptr when closed)
    tama_remind::Engine remind;      // 提醒引擎（第 1 层：纯本地定时）
    // ---- 漫步 / 环境感知（v0.10）----
    // ---- 重力落地（v0.11）----
    bool falling = false;
    double fallVel = 0.0;
    int fallX = 0;
    int fallGroundY = 0;
    int fallBounces = 0;

    bool wandering = false;
    double wanderStart = 0.0;
    double wanderDur = 1.6;
    POINT wanderFrom = {};
    POINT wanderTo = {};
    float walkX = 0.0f;              // v0.12 行走浮点位置游标：避免整数 lround 把 <0.5px 的
    float walkY = 0.0f;              // 单帧位移舍成 0，导致距离冻结、wandering 永不复位
    double lastWanderCheck = 0.0;
    double nextAutoWander = 0.0;
    double lastBatteryWarn = 0.0;
    double lastPowerPoll = 0.0;
    int    batteryPercent = 100;
    bool   batteryCharging = true;
    std::wstring dressingStatusText;  // status line of 换装间; kind 0 neutral, 1 success, 2 error
    int dressingStatusKind = 0;
    float dressingScale = 1.0f;       // DPI scale of the 换装间 layout (design units are 96-dpi pixels)

    bool isVisible = true;
    bool hiddenByFullscreen = false;
    bool isDragging = false;
    int activeResizeCorner = -1; // -1 = none, 0=TL, 1=TR, 2=BL, 3=BR
    POINT resizeAnchorScreenPt = {};
    bool rButtonDown = false;
    bool pendingMenuAfterAlt = false;
    POINT pendingMenuPt = {};
    POINT dragStartCursor = {};
    POINT dragStartWinOrigin = {};
    bool hasLastHover = false;
    Pt lastHoverCanvas = {};

    // Reusable 32-bit premultiplied DIB backing buffer
    HDC memDC = nullptr;
    HBITMAP dibBmp = nullptr;
    HBITMAP oldBmp = nullptr;
    void* dibBits = nullptr;
    int bufW = 0;
    int bufH = 0;

    double lastTickTime = 0.0;
    bool demoActive = false;
    double demoStartTime = 0.0;
    int demoStepIdx = 0;

    std::wstring availableUpdateVersion;
    std::wstring availableUpdateUrl;
    bool isUpdating = false;

    // Robustness against games, Win+L, sleep and display changes
    double nextFrameTime = 0.0;
    double lastRenderTime = 0.0;
    double nextHousekeepingTime = 0.0;
    double pendingTopmostTime = 0.0;
    int ulwFailures = 0;
    bool isElevated = false;
    bool foregroundBlocksKeys = false;   // foreground app runs as admin -> Windows (UIPI) hides its keys from us
    double lastBlockedForegroundTime = 0.0;
    double blockedForegroundSince = 0.0;
    bool warnedElevatedForeground = false;
    HWINEVENTHOOK foregroundHook = nullptr;
    bool sessionNotifyRegistered = false;

    void destroyBuffer() {
        if (memDC && oldBmp) SelectObject(memDC, oldBmp);
        if (dibBmp) DeleteObject(dibBmp);
        if (memDC) DeleteDC(memDC);
        memDC = nullptr; dibBmp = nullptr; oldBmp = nullptr; dibBits = nullptr;
        bufW = 0; bufH = 0;
    }

    void ensureBuffer(int w, int h) {
        if (w == bufW && h == bufH && memDC && dibBits) return;
        destroyBuffer();

        HDC screenDC = GetDC(nullptr);
        memDC = CreateCompatibleDC(screenDC);
        ReleaseDC(nullptr, screenDC);

        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h; // top-down 32bpp DIB
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        dibBmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &dibBits, nullptr, 0);
        if (dibBmp) {
            oldBmp = (HBITMAP)SelectObject(memDC, dibBmp);
            bufW = w;
            bufH = h;
        }
    }
};

AppState* g_app = nullptr;

HICON createCatTrayIcon();

// MARK: - Windows Auto-Start (HKCU\Software\Microsoft\Windows\CurrentVersion\Run)

std::wstring getCurrentExeQuotedPath() {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0]) - 1));
    if (len == 0) return L"";
    return L"\"" + std::wstring(buf, len) + L"\"";
}

bool isAutoStartEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, size = 0;
    bool exists = (RegQueryValueExW(hKey, L"Tama", nullptr, &type, nullptr, &size) == ERROR_SUCCESS && size > 0);
    RegCloseKey(hKey);
    return exists;
}

bool setAutoStartEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    bool ok = false;
    if (enable) {
        std::wstring cmd = getCurrentExeQuotedPath();
        if (!cmd.empty()) {
            ok = (RegSetValueExW(hKey, L"Tama", 0, REG_SZ, (const BYTE*)cmd.c_str(), (DWORD)((cmd.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS);
        }
    } else {
        LSTATUS st = RegDeleteValueW(hKey, L"Tama");
        ok = (st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(hKey);
    return ok;
}

void showTrayBalloon(AppState& app, const wchar_t* title, const wchar_t* body) {
    NOTIFYICONDATAW b = app.nid;
    b.uFlags = NIF_INFO;
    b.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    wcsncpy_s(b.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(b.szInfo, body, _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &b);
}

// MARK: - Elevation (UIPI) helpers
//
// Many games (and launchers such as WeGame / anti-cheat clients) run as administrator. Windows'
// User Interface Privilege Isolation then refuses to deliver that window's keystrokes to normal
// programs — Raw Input, GetAsyncKeyState and low-level hooks all go silent — while mouse movement
// is still visible. That is exactly the "cat only sees the mouse in games" report. The only fix
// is for Tama to run at the same level, so we detect it and offer an admin relaunch.

bool isCurrentProcessElevated() {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    TOKEN_ELEVATION te = {};
    DWORD sz = 0;
    bool elevated = GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &sz) && te.TokenIsElevated != 0;
    CloseHandle(tok);
    return elevated;
}

bool isProcessElevatedOrProtected(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED; // protected / anti-cheat processes
    bool elevated = false;
    HANDLE tok = nullptr;
    if (OpenProcessToken(h, TOKEN_QUERY, &tok)) {
        TOKEN_ELEVATION te = {};
        DWORD sz = 0;
        if (GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &sz)) elevated = te.TokenIsElevated != 0;
        CloseHandle(tok);
    } else {
        elevated = (GetLastError() == ERROR_ACCESS_DENIED);
    }
    CloseHandle(h);
    return elevated;
}

bool commandLineHasFlag(const wchar_t* flag) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return false;
    bool found = false;
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], flag) == 0) { found = true; break; }
    }
    LocalFree(argv);
    return found;
}

/// Starts a new elevated copy of this exe (UAC prompt). Returns false if the user declined.
bool relaunchSelfElevated(const wchar_t* params) {
    wchar_t exe[MAX_PATH * 2] = {};
    if (GetModuleFileNameW(nullptr, exe, (DWORD)(sizeof(exe) / sizeof(exe[0]) - 1)) == 0) return false;
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = exe;
    sei.lpParameters = params;
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
}

/// True when the foreground window covers its whole monitor (WPS PPT slideshow, fullscreen video, games).
bool isForegroundFullscreen(HWND selfHwnd) {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == selfHwnd || fg == GetDesktopWindow() || fg == GetShellWindow()) return false;
    wchar_t cls[64] = {};
    GetClassNameW(fg, cls, 63);
    if (wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Progman") == 0 ||
        wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0) return false;
    RECT wr = {};
    if (!GetWindowRect(fg, &wr)) return false;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) return false;
    return wr.left <= mi.rcMonitor.left + 2 && wr.top <= mi.rcMonitor.top + 2 &&
           wr.right >= mi.rcMonitor.right - 2 && wr.bottom >= mi.rcMonitor.bottom - 2;
}

bool hasVisibleWindowAbove(HWND hwnd) {
    if (!hwnd) return false;
    HWND prev = GetWindow(hwnd, GW_HWNDPREV);
    int steps = 0;
    while (prev && steps++ < 16) {
        if (IsWindowVisible(prev)) {
            RECT r = {};
            if (GetWindowRect(prev, &r) && (r.right - r.left) > 4 && (r.bottom - r.top) > 4) {
                return true;
            }
        }
        prev = GetWindow(prev, GW_HWNDPREV);
    }
    return false;
}

// MARK: - Auto Update Checker (GitHub Releases via WinHTTP)

struct UpdateCheckResult {
    bool ok = false;              // 至少成功查询到自有仓库
    bool manual = false;
    bool hasUpdate = false;       // 自有仓库有更新
    std::wstring latestTag;
    std::wstring releaseUrl;      // 固定值（不采用响应里的 url）
    bool upstreamOk = false;      // 上游查询成功
    bool upstreamHasNew = false;  // 上游比基线新
    std::wstring upstreamTag;
};

std::string extractJsonStringField(const std::string& json, const char* fieldName) {
    std::string key = std::string("\"") + fieldName + "\"";
    size_t pos = json.find(key);
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos + key.size());
    if (pos == std::string::npos) return "";
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return "";
    size_t end = json.find('"', pos + 1);
    if (end == std::string::npos) return "";
    return json.substr(pos + 1, end - pos - 1);
}

bool isSemVerNewer(const std::wstring& lhs, const std::wstring& rhs) {
    auto parse = [](const std::wstring& v) {
        std::vector<int> parts;
        size_t i = 0;
        while (i < v.size() && (v[i] == L'v' || v[i] == L'V' || v[i] == L' ')) i++;
        int cur = 0; bool inNum = false;
        for (; i < v.size(); ++i) {
            if (v[i] >= L'0' && v[i] <= L'9') {
                cur = cur * 10 + (v[i] - L'0');
                inNum = true;
            } else if (v[i] == L'.') {
                parts.push_back(inNum ? cur : 0);
                cur = 0; inNum = false;
            } else {
                break;
            }
        }
        if (inNum) parts.push_back(cur);
        return parts;
    };
    auto a = parse(lhs);
    auto b = parse(rhs);
    size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        int va = i < a.size() ? a[i] : 0;
        int vb = i < b.size() ? b[i] : 0;
        if (va != vb) return va > vb;
    }
    return false;
}

/// "1.3.3" -> 10303. Stored as a window property so a newly launched (newer) build can tell
/// which version is already running. Builds up to 1.3.2 never set it, which reads back as 0.
int versionToNumber(const std::wstring& v) {
    int parts[3] = { 0, 0, 0 };
    int idx = 0;
    for (wchar_t c : v) {
        if (c >= L'0' && c <= L'9') parts[idx] = parts[idx] * 10 + (c - L'0');
        else if (c == L'.') { if (++idx >= 3) break; }
    }
    return parts[0] * 10000 + parts[1] * 100 + parts[2];
}

std::wstring currentExePath() {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0]) - 1));
    return std::wstring(buf, len);
}

std::string extractVersionFromHtml(const std::string& html) {
    auto parseVerAt = [&](size_t pos) -> std::string {
        if (pos >= html.size() || (html[pos] != 'v' && html[pos] != 'V')) return "";
        size_t i = pos + 1;
        int dots = 0;
        std::string ver = "v";
        while (i < html.size()) {
            char c = html[i];
            if (c >= '0' && c <= '9') {
                ver.push_back(c);
            } else if (c == '.') {
                dots++;
                ver.push_back(c);
            } else {
                break;
            }
            i++;
        }
        return (dots >= 2 && ver.size() > 5) ? ver : "";
    };

    const char* marker = "\xE5\xB7\xB2\xE5\x8F\x91\xE5\xB8\x83"; // "已发布" in UTF-8
    size_t mPos = html.find(marker);
    if (mPos != std::string::npos) {
        size_t searchStart = (mPos > 32) ? (mPos - 32) : 0;
        for (size_t i = mPos; i > searchStart; --i) {
            if (html[i - 1] == 'v' || html[i - 1] == 'V') {
                std::string v = parseVerAt(i - 1);
                if (!v.empty()) return v;
            }
        }
    }

    const char* verPrefix = "\xE7\x89\x88\xE6\x9C\xAC "; // "版本 " in UTF-8
    size_t vPos = html.find(verPrefix);
    if (vPos != std::string::npos) {
        std::string v = parseVerAt(vPos + 7);
        if (!v.empty()) return v;
    }
    return "";
}

std::string fetchWorkBuddyPath(HINTERNET hConnect, LPCWSTR path) {
    std::string body;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (hRequest) {
        std::wstring headers = std::wstring(L"User-Agent: Tama/") + APP_VERSION + L"\r\nAccept: application/vnd.github+json\r\n";
    if (WinHttpSendRequest(hRequest, headers.c_str(), (DWORD)headers.size(), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr)) {
            DWORD statusCode = 0, statusSize = sizeof(statusCode);
            WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
            if (statusCode >= 200 && statusCode < 300) {
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                    std::vector<char> buf(avail);
                    DWORD readBytes = 0;
                    if (WinHttpReadData(hRequest, buf.data(), avail, &readBytes) && readBytes > 0) {
                        body.append(buf.data(), readBytes);
                    } else {
                        break;
                    }
                }
            }
        }
        WinHttpCloseHandle(hRequest);
    }
    return body;
}

/// 最近一次更新的 HTTP 状态码（诊断用）
static int g_lastUpdateHttpStatus = -1;

/// 有界 HTTPS 读取（上限 UPDATE_MAX_BODY，避免被超大响应拖住）
std::string fetchHttpsBodyBounded(HINTERNET hConnect, LPCWSTR path, size_t maxBytes) {
    std::string body;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hRequest) return body;
    if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD status = 0; DWORD sz = sizeof(status);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        g_lastUpdateHttpStatus = (int)status;
        if (status == 200) {
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                if (body.size() + avail > maxBytes) { body.resize(maxBytes); break; }
                std::vector<char> buf(avail);
                DWORD read = 0;
                if (!WinHttpReadData(hRequest, buf.data(), avail, &read) || read == 0) break;
                body.append(buf.data(), read);
            }
        }
    }
    WinHttpCloseHandle(hRequest);
    return body;
}

/// tag 清洗：只保留版本号安全字符（防注入/防奇怪字符进入界面与 URL）
std::wstring sanitizeTag(const std::string& in) {
    std::wstring out;
    for (char c : in) {
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            c == '.' || c == '-' || c == '_' || c == '+') {
            out.push_back((wchar_t)c);
        }
        if (out.size() >= 32) break;
    }
    return out;
}

/// 查询 GitHub Releases 最新 tag（仅 api.github.com，HTTPS，响应上限 64KB）
bool queryLatestReleaseTag(HINTERNET hSession, const wchar_t* repo, std::wstring& tagOut, bool& reachable) {
    reachable = false;
    // 走 github.com/releases/latest 的 302 跳转拿 tag：不消耗 API 配额，也不需要 token。
    // 只有 HTTPS + 固定 host（github.com），响应体丢弃，仅取最终 URL。
    HINTERNET hConnect = WinHttpConnect(hSession, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) return false;
    std::wstring path = std::wstring(L"/") + repo + L"/releases/latest";
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    bool got = false;
    if (hRequest) {
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
        std::wstring headers = std::wstring(L"User-Agent: Tama/") + APP_VERSION + L"\r\n";
        if (WinHttpSendRequest(hRequest, headers.c_str(), (DWORD)headers.size(), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr)) {
            DWORD status = 0, sz = sizeof(status);
            WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
            g_lastUpdateHttpStatus = (int)status;
            wchar_t urlBuf[1024] = {0};
            DWORD urlLen = sizeof(urlBuf);
            if (WinHttpQueryOption(hRequest, WINHTTP_OPTION_URL, urlBuf, &urlLen)) {
                reachable = true;
                std::wstring finalUrl(urlBuf);
                size_t tagPos = finalUrl.find(L"/tag/");
                std::wstring seg;
                if (tagPos != std::wstring::npos) {
                    seg = finalUrl.substr(tagPos + 5);
                } else {
                    size_t slash = finalUrl.find_last_of(L'/');
                    if (slash != std::wstring::npos) seg = finalUrl.substr(slash + 1);
                }
                std::string narrow;
                for (wchar_t c : seg) if (c < 128) narrow.push_back((char)c);
                tagOut = sanitizeTag(narrow);
                got = !tagOut.empty();
            }
        }
        WinHttpCloseHandle(hRequest);
    }
    WinHttpCloseHandle(hConnect);
    return got;
}


HINTERNET openWinHttpSession(const std::wstring& ua) {
    // Windows 8.1+ supports AUTOMATIC_PROXY; Windows 7 requires DEFAULT_PROXY.
    HINTERNET hSession = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        hSession = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (hSession) {
        // Enable TLS 1.2 explicitly for Windows 7 SP1 (KB3140245) compatibility
        DWORD protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1;
        WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof(protos));
    }
    return hSession;
}

void enableBestDpiAwareness() {
    // 1. Windows 10 1703+: Per-Monitor V2 DPI Awareness (dynamically loaded so Win7/8 won't fail to launch)
    if (HMODULE hUser32 = GetModuleHandleW(L"user32.dll")) {
        using SetDpiCtxFn = BOOL(WINAPI*)(HANDLE);
        auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(hUser32, "SetProcessDpiAwarenessContext"));
        if (fn && fn(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)))) {
            return;
        }
    }
    // 2. Windows 8.1+: Per-Monitor DPI Awareness via shcore.dll
    if (HMODULE hShcore = LoadLibraryW(L"shcore.dll")) {
        using SetDpiAwareFn = HRESULT(WINAPI*)(int);
        auto fn = reinterpret_cast<SetDpiAwareFn>(GetProcAddress(hShcore, "SetProcessDpiAwareness"));
        bool ok = (fn && SUCCEEDED(fn(2)));
        FreeLibrary(hShcore);
        if (ok) return;
    }
    // 3. Windows Vista / 7: System DPI Awareness
    if (HMODULE hUser32 = GetModuleHandleW(L"user32.dll")) {
        using SetSysDpiFn = BOOL(WINAPI*)();
        auto fn = reinterpret_cast<SetSysDpiFn>(GetProcAddress(hUser32, "SetProcessDPIAware"));
        if (fn) fn();
    }
}

struct UpdateCheckThreadParams {
    HWND notifyHwnd;
    bool manual;
    int delayMs;
};

DWORD WINAPI updateCheckThreadProc(LPVOID param) {
    auto* p = static_cast<UpdateCheckThreadParams*>(param);
    HWND notifyHwnd = p->notifyHwnd;
    bool manual = p->manual;
    int delayMs = p->delayMs;
    delete p;

    if (delayMs > 0) Sleep((DWORD)delayMs);
    auto* res = new UpdateCheckResult();
    res->manual = manual;
    res->releaseUrl = OWN_RELEASES_URL;   // 固定页面，绝不采用响应里的 URL

    std::wstring ua = std::wstring(L"Tama/") + APP_VERSION;
    HINTERNET hSession = openWinHttpSession(ua);
    if (hSession) {
        WinHttpSetTimeouts(hSession, 8000, 8000, 8000, 8000);

        std::wstring ownTag; bool ownReachable = false;
        if (queryLatestReleaseTag(hSession, OWN_REPO, ownTag, ownReachable) && !ownTag.empty()) {
            res->ok = true;
            res->latestTag = ownTag;
            res->hasUpdate = isSemVerNewer(ownTag, APP_VERSION);
        }

        std::wstring upTag; bool upReachable = false;
        if (queryLatestReleaseTag(hSession, UPSTREAM_REPO, upTag, upReachable) && !upTag.empty()) {
            res->upstreamOk = true;
            res->upstreamTag = upTag;
            res->upstreamHasNew = isSemVerNewer(upTag, UPSTREAM_BASELINE);
        }
        WinHttpCloseHandle(hSession);
    }

    if (!PostMessageW(notifyHwnd, WM_UPDATE_CHECK_DONE, 0, reinterpret_cast<LPARAM>(res))) {
        delete res;
    }
    return 0;
}

/// ---- DSH 状态桥 v2 ----
/// 读取本地状态文件：%APPDATA%\Tama\state.json（其次 exe 同目录 state.json）。
/// v1 兼容：仅 "state" 一个键，thinking | working | done | error | idle，其余字段忽略。
/// v2 可选扩展（全部可缺省，缺省即退回 v1 行为，永不崩溃）：
///   "tool":    当前工具名（Bash / Edit / Read ...），触发时进气泡
///   "detail":  具体动作短文本（命令名 / 文件名），优先于 tool 进气泡
///   "sessions":[] 多会话并行，元素 {"name":"...","state":"thinking|working|..."}
///   "todos":[]    待办，元素 {"text":"正文","due":"2026-11-30T18:00:00" 或 "18:00"}
///   "sleep":   true/false 睡觉开关
///   "balance": {"tier":0..5} 余额档位（5=金袋叮当 0=分文不剩）
struct DshStatus {
    int state = -1;                                     // 0=思考 1=干活 2=完成 3=出错 -1=空闲
    std::wstring label;                                 // 气泡文案（detail 优先，其次 tool；都空=内置泛化文案）
    std::wstring detail;                                // 具体动作短文本（命令名 / 文件路径），气泡一级文案
    std::wstring tool;                                  // 工具名（Read/Edit/Bash…），气泡二级文案
    int sessions = 0;                                   // 会话总数
    int activeSessions = 0;                             // 非空闲会话数
    bool sleep = false;                                 // 睡觉
    int balanceTier = -1;                               // 余额档位，-1=未提供
    std::wstring saying;                                // 碎碎念（LLM / 脚本写入的一句话）
    std::vector<std::pair<std::wstring, long long>> todos;  // 正文 + 到期时间戳（0=无到期）
};

namespace dsh_json {

inline std::wstring utf8ToW(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

// 取 "key": "value" 的字符串值；start 为搜索起点
inline std::string str(const std::string& t, const char* key, size_t start = 0) {
    std::string pat = std::string("\"") + key + "\"";
    size_t k = t.find(pat, start);
    if (k == std::string::npos) return std::string();
    size_t colon = t.find(':', k + pat.size());
    if (colon == std::string::npos) return std::string();
    size_t q1 = t.find('"', colon);
    if (q1 == std::string::npos) return std::string();
    for (size_t i = colon + 1; i < q1; ++i) {
        if (!isspace((unsigned char)t[i])) return std::string();   // 值不是字符串
    }
    std::string out;
    size_t i = q1 + 1;
    while (i < t.size() && t[i] != '"') {
        if (t[i] == '\\' && i + 1 < t.size()) { out.push_back(t[i + 1]); i += 2; continue; }
        out.push_back(t[i]); ++i;
    }
    return out;
}

inline bool boolean(const std::string& t, const char* key, bool def) {
    std::string pat = std::string("\"") + key + "\"";
    size_t k = t.find(pat);
    if (k == std::string::npos) return def;
    size_t colon = t.find(':', k + pat.size());
    if (colon == std::string::npos) return def;
    size_t i = colon + 1;
    while (i < t.size() && isspace((unsigned char)t[i])) ++i;
    return t.compare(i, 4, "true") == 0;
}

inline int integer(const std::string& t, const char* key, int def, size_t start = 0) {
    std::string pat = std::string("\"") + key + "\"";
    size_t k = t.find(pat, start);
    if (k == std::string::npos) return def;
    size_t colon = t.find(':', k + pat.size());
    if (colon == std::string::npos) return def;
    size_t i = colon + 1;
    while (i < t.size() && isspace((unsigned char)t[i])) ++i;
    if (i >= t.size()) return def;
    char* end = nullptr;
    long v = strtol(t.c_str() + i, &end, 10);
    if (end == t.c_str() + i) return def;
    return (int)v;
}

// 取 "key": [ {...}, {...} ] 里每个对象的原始片段
inline std::vector<std::string> objects(const std::string& t, const char* key) {
    std::vector<std::string> out;
    std::string pat = std::string("\"") + key + "\"";
    size_t k = t.find(pat);
    if (k == std::string::npos) return out;
    size_t lb = t.find('[', k);
    if (lb == std::string::npos) return out;
    size_t i = lb + 1;
    while (i < t.size()) {
        while (i < t.size() && t[i] != '{' && t[i] != ']') ++i;
        if (i >= t.size() || t[i] == ']') break;
        size_t s = i;
        int depth = 0;
        for (; i < t.size(); ++i) {
            if (t[i] == '{') ++depth;
            else if (t[i] == '}') { --depth; if (depth == 0) { ++i; break; } }
        }
        out.push_back(t.substr(s, i - s));
        if (out.size() >= 64) break;
    }
    return out;
}

// "2026-11-30T18:00:00" / "2026-11-30 18:00" / "18:00" → 本地时间戳，失败返回 0
inline long long dueTime(const std::string& due) {
    if (due.empty()) return 0;
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0;
    if (sscanf(due.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) >= 5 ||
        sscanf(due.c_str(), "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &se) >= 5) {
        struct tm tmv;
        memset(&tmv, 0, sizeof(tmv));
        tmv.tm_year = y - 1900; tmv.tm_mon = mo - 1; tmv.tm_mday = d;
        tmv.tm_hour = h; tmv.tm_min = mi; tmv.tm_sec = se; tmv.tm_isdst = -1;
        time_t tt = mktime(&tmv);
        return (tt == (time_t)-1) ? 0 : (long long)tt;
    }
    if (sscanf(due.c_str(), "%d:%d", &h, &mi) == 2) {
        time_t now = time(nullptr);
        struct tm lt;
        localtime_s(&lt, &now);
        lt.tm_hour = h; lt.tm_min = mi; lt.tm_sec = 0; lt.tm_isdst = -1;
        time_t tt = mktime(&lt);
        return (tt == (time_t)-1) ? 0 : (long long)tt;
    }
    return 0;
}

}  // namespace dsh_json

/// 读状态文件并解析为 DshStatus；返回 false 表示没有可用的状态文件/无法解析 state
// DSH 桥排障日志：设置 KC_STATE_LOG=1 时写入 dist/state-v2.log
void dshLog(const char* fmt, ...) {
    static FILE* f = nullptr;
    if (!f) f = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\state-v2.log", "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fflush(f);
}

bool readDshStatus(DshStatus& out) {
    static std::wstring pathA, pathB;
    static bool inited = false;
    if (!inited) {
        inited = true;
        wchar_t appdata[MAX_PATH] = {0};
        if (GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH) > 0) pathA = std::wstring(appdata) + L"\\Tama\\state.json";
        wchar_t exe[MAX_PATH] = {0};
        if (GetModuleFileNameW(nullptr, exe, MAX_PATH)) {
            std::wstring p(exe);
            size_t slash = p.find_last_of(L"\\");
            if (slash != std::wstring::npos) pathB = p.substr(0, slash) + L"\\state.json";
        }
    }
    const std::wstring* cand[2] = { &pathA, &pathB };
    for (int i = 0; i < 2; ++i) {
        const std::wstring& p = *cand[i];
        if (p.empty()) continue;
        HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        char buf[8192] = {0};
        DWORD read = 0;
        ReadFile(h, buf, sizeof(buf) - 1, &read, nullptr);
        CloseHandle(h);
        std::string text(buf, read);

        const std::string stateVal = dsh_json::str(text, "state");
        if (stateVal.empty()) return false;   // 没有 state 键：按无状态处理

        if (stateVal == "thinking") out.state = 0;
        else if (stateVal == "working") out.state = 1;
        else if (stateVal == "done") out.state = 2;
        else if (stateVal == "error") out.state = 3;
        else out.state = -1;                  // idle / 未知

        // 气泡文案：detail 优先，其次 tool；都空则留空（用内置泛化文案）
        std::string detail = dsh_json::str(text, "detail");
        std::string tool = dsh_json::str(text, "tool");
        if (!detail.empty()) {
            std::wstring w = dsh_json::utf8ToW(detail);
            if (w.size() > 64) { w.resize(63); w += L"…"; }
            out.detail = w;
        }
        if (!tool.empty()) {
            std::wstring w = dsh_json::utf8ToW(tool);
            if (w.size() > 32) { w.resize(31); w += L"…"; }
            out.tool = w;
        }
        std::string shown = detail.empty() ? tool : detail;
        if (!shown.empty()) {
            std::wstring w = dsh_json::utf8ToW(shown);
            if (w.size() > 24) { w.resize(23); w += L"…"; }
            out.label = w;
        }

        // 多会话并行
        std::vector<std::string> ses = dsh_json::objects(text, "sessions");
        out.sessions = (int)ses.size();
        for (size_t i = 0; i < ses.size(); ++i) {
            std::string ss = dsh_json::str(ses[i], "state");
            if (!ss.empty() && ss != "idle" && ss != "sleeping" && ss != "done") ++out.activeSessions;
            else if (ss == "done" && out.state == 1) ++out.activeSessions;
        }

        // 待办
        std::vector<std::string> todos = dsh_json::objects(text, "todos");
        for (size_t i = 0; i < todos.size(); ++i) {
            std::string txt = dsh_json::str(todos[i], "text");
            if (txt.empty()) continue;
            std::wstring w = dsh_json::utf8ToW(txt);
            if (w.size() > 20) { w.resize(19); w += L"…"; }
            out.todos.push_back(std::make_pair(w, dsh_json::dueTime(dsh_json::str(todos[i], "due"))));
        }

        // 碎碎念：由外部（LLM / 脚本）写入，"saying" 变化时念一次
        std::string sayUtf8 = dsh_json::str(text, "saying");
        if (!sayUtf8.empty()) {
            std::wstring w = dsh_json::utf8ToW(sayUtf8);
            if (w.size() > 40) { w.resize(39); w += L"…"; }
            out.saying = w;
        }

        out.sleep = dsh_json::boolean(text, "sleep", false);

        size_t balPos = text.find("\"balance\"");
        if (balPos != std::string::npos) {
            out.balanceTier = dsh_json::integer(text, "tier", -1, balPos);
        }
        return true;
    }
    return false;
}

/// v1 兼容入口：只取状态码
int readDshState() {
    DshStatus st;
    if (!readDshStatus(st)) return -1;
    return st.state;
}

void startAsyncUpdateCheck(HWND notifyHwnd, bool manual, int delayMs = 0) {
    if (!notifyHwnd) return;
    // 自动检查节流：6h 内不重复（手动检查不受限）。时间戳只存在本机注册表。
    if (!manual) {
        DWORD last = 0;
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Tama", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            DWORD sz = sizeof(last), type = 0;
            RegQueryValueExW(hKey, L"LastUpdateCheck", nullptr, &type, (LPBYTE)&last, &sz);
            RegCloseKey(hKey);
        }
        DWORD now = (DWORD)time(nullptr);
        if (last != 0 && now > last && (now - last) < UPDATE_AUTO_INTERVAL_SEC) return;
    }
    auto* params = new UpdateCheckThreadParams{ notifyHwnd, manual, delayMs };
    HANDLE hThread = CreateThread(nullptr, 0, updateCheckThreadProc, params, 0, nullptr);
    if (hThread) {
        CloseHandle(hThread);
    } else {
        delete params;
        return;
    }
    if (!manual) {
        HKEY hKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Tama", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
            DWORD stamp = (DWORD)time(nullptr);
            RegSetValueExW(hKey, L"LastUpdateCheck", 0, REG_DWORD, (const BYTE*)&stamp, sizeof(stamp));
            RegCloseKey(hKey);
        }
    }
}

struct UpdateDownloadResult {
    bool ok = false;
    std::wstring batPath;
};

DWORD WINAPI updateDownloadThreadProc(LPVOID param) {
    HWND notifyHwnd = reinterpret_cast<HWND>(param);
    auto* res = new UpdateDownloadResult();
    std::string exeBytes;

    std::wstring ua = std::wstring(L"Tama/") + APP_VERSION;
    HINTERNET hSession = openWinHttpSession(ua);
        if (hSession) {
            WinHttpSetTimeouts(hSession, 10000, 10000, 30000, 60000);
            HINTERNET hConnect = WinHttpConnect(hSession, L"disabled.invalid", INTERNET_DEFAULT_HTTPS_PORT, 0);
            if (hConnect) {
                exeBytes = fetchWorkBuddyPath(hConnect, UPDATE_WIN_EXE_PATH);
                WinHttpCloseHandle(hConnect);
            }
            WinHttpCloseHandle(hSession);
        }

        if (exeBytes.size() > 50000 && exeBytes[0] == 'M' && exeBytes[1] == 'Z') {
            wchar_t curExe[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, curExe, MAX_PATH);
            wchar_t tempDir[MAX_PATH] = {};
            GetTempPathW(MAX_PATH, tempDir);

            // Keep a real .exe extension so the fallback below can launch it directly.
            std::wstring curExeStr(curExe);
            std::wstring newExePath = (curExeStr.size() > 4 && _wcsicmp(curExeStr.c_str() + curExeStr.size() - 4, L".exe") == 0)
                ? curExeStr.substr(0, curExeStr.size() - 4) + L".update.exe"
                : curExeStr + L".update.exe";
            HANDLE hNew = CreateFileW(newExePath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hNew == INVALID_HANDLE_VALUE) {
                newExePath = std::wstring(tempDir) + L"Tama_update.exe";
                hNew = CreateFileW(newExePath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            }
            if (hNew != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                BOOL okWrite = WriteFile(hNew, exeBytes.data(), (DWORD)exeBytes.size(), &written, nullptr);
                CloseHandle(hNew);
                if (okWrite && written == (DWORD)exeBytes.size()) {
                    std::wstring batPath = std::wstring(tempDir) + L"kurocat_update.bat";
                    DWORD pid = GetCurrentProcessId();
                    std::string batUtf8 = "@echo off\r\n:wait\r\n"
                        "tasklist /FI \"PID eq " + std::to_string(pid) + "\" 2>nul | find \"" + std::to_string(pid) + "\" >nul\r\n"
                        "if not errorlevel 1 (\r\n"
                        "  ping -n 2 127.0.0.1 >nul\r\n"
                        "  goto wait\r\n"
                        ")\r\n";

                    auto wideToUtf8 = [](const std::wstring& w) -> std::string {
                        if (w.empty()) return "";
                        int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
                        std::string s(n, '\0');
                        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
                        return s;
                    };
                    // Use local ANSI codepage for cmd.exe .bat compatibility
                    auto wideToAcp = [](const std::wstring& w) -> std::string {
                        if (w.empty()) return "";
                        int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
                        std::string s(n, '\0');
                        WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
                        return s;
                    };
                    (void)wideToUtf8;
                    std::string srcAcp = wideToAcp(newExePath);
                    std::string dstAcp = wideToAcp(curExe);

                    // Per-user fallback location (no admin rights needed) for when the old exe cannot be
                    // overwritten (read-only folder, antivirus lock...). Previously the move failed silently,
                    // the OLD exe was restarted and users kept being told a new version was available.
                    wchar_t localAppData[MAX_PATH] = {};
                    GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
                    std::wstring fallbackDirW = localAppData[0] ? (std::wstring(localAppData) + L"\\Programs\\Tama")
                                                                : (std::wstring(tempDir) + L"Tama");
                    std::string fbDirAcp = wideToAcp(fallbackDirW);
                    std::string fbExeAcp = fbDirAcp + "\\Tama.exe";

                    batUtf8 += "set /a tries=0\r\n"
                               ":retry\r\n"
                               "move /y \"" + srcAcp + "\" \"" + dstAcp + "\" >nul 2>&1\r\n"
                               "if not errorlevel 1 goto launch\r\n"
                               "set /a tries+=1\r\n"
                               "if %tries% lss 15 (\r\n"
                               "  ping -n 2 127.0.0.1 >nul\r\n"
                               "  goto retry\r\n"
                               ")\r\n"
                               "if not exist \"" + fbDirAcp + "\" mkdir \"" + fbDirAcp + "\"\r\n"
                               "copy /y \"" + srcAcp + "\" \"" + fbExeAcp + "\" >nul 2>&1\r\n"
                               "if errorlevel 1 goto launch\r\n"
                               "del /q \"" + srcAcp + "\" >nul 2>&1\r\n"
                               "start \"\" \"" + fbExeAcp + "\"\r\n"
                               "goto done\r\n"
                               ":launch\r\n"
                               "start \"\" \"" + dstAcp + "\"\r\n"
                               ":done\r\n"
                               "del \"%~f0\"\r\n";

                    HANDLE hBat = CreateFileW(batPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                    if (hBat != INVALID_HANDLE_VALUE) {
                        DWORD bw = 0;
                        BOOL okBat = WriteFile(hBat, batUtf8.data(), (DWORD)batUtf8.size(), &bw, nullptr);
                        CloseHandle(hBat);
                        if (okBat && bw == (DWORD)batUtf8.size()) {
                            res->ok = true;
                            res->batPath = batPath;
                        }
                    }
                }
            }
        }

        if (!PostMessageW(notifyHwnd, WM_UPDATE_DOWNLOAD_DONE, 0, reinterpret_cast<LPARAM>(res))) {
            delete res;
        }
    return 0;
}

void startInAppUpdate(AppState& app) {
    // 安全红线：本分支不在应用内下载/替换/执行任何远端文件。
    // 「更新」= 打开固定的 GitHub Release 页面，由用户自行决定是否下载。
    (void)app;
    ShellExecuteW(nullptr, L"open", OWN_RELEASES_URL, nullptr, nullptr, SW_SHOWNORMAL);
}

void registerTrayIcon(AppState& app) {
    if (!app.trayIcon) app.trayIcon = createCatTrayIcon();
    app.nid = {};
    app.nid.cbSize = sizeof(app.nid);
    app.nid.hWnd = app.menuOwnerHwnd ? app.menuOwnerHwnd : app.hwnd;
    app.nid.uID = 1;
    app.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    app.nid.uCallbackMessage = WM_TRAYICON;
    app.nid.hIcon = app.trayIcon;
    wcscpy_s(app.nid.szTip, L"Tama \u9ED1\u732B\u952E\u76D8\u684C\u5BA0 (\u53F3\u952E/\u5DE6\u952E\u6253\u5F00\u83DC\u5355)");
    Shell_NotifyIconW(NIM_ADD, &app.nid);
}

HICON createCatTrayIcon() {
    using namespace Gdiplus;
    constexpr int sz = 32;
    Bitmap bmp(sz, sz, PixelFormat32bppPARGB);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.Clear(Color(0, 0, 0, 0));

    SolidBrush black(Color(255, 22, 22, 26));
    PointF lEar[3] = { {4, 15}, {6, 3}, {14, 11} };
    PointF rEar[3] = { {28, 15}, {26, 3}, {18, 11} };
    g.FillPolygon(&black, lEar, 3);
    g.FillPolygon(&black, rEar, 3);
    g.FillEllipse(&black, 4.0f, 8.0f, 24.0f, 21.0f);

    SolidBrush lime(Color(255, 201, 242, 64));
    g.FillEllipse(&lime, 8.5f, 14.5f, 6.0f, 5.2f);
    g.FillEllipse(&lime, 17.5f, 14.5f, 6.0f, 5.2f);
    g.FillEllipse(&black, 10.7f, 15.2f, 1.8f, 3.8f);
    g.FillEllipse(&black, 19.7f, 15.2f, 1.8f, 3.8f);

    HICON hIcon = nullptr;
    bmp.GetHICON(&hIcon);
    return hIcon;
}

void computeDefaultOrigin(int w, int h, int& outX, int& outY) {
    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    outX = work.right - w - 24;
    outY = work.bottom - h - 12;
}

void applyWindowScaleAndPosition(AppState& app, bool anchorBottomCenter, bool persist = true) {
    int newW = (int)std::round(CatPhysics::CanvasWidth * app.settings.scale);
    int newH = (int)std::round(CatPhysics::CanvasHeight * app.settings.scale);

    int x = app.settings.posX;
    int y = app.settings.posY;
    if (anchorBottomCenter && app.hwnd) {
        RECT r = {};
        GetWindowRect(app.hwnd, &r);
        int oldMidX = (r.left + r.right) / 2;
        int oldBotY = r.bottom;
        x = oldMidX - newW / 2;
        y = oldBotY - newH;
    } else if (x == -99999 || y == -99999) {
        computeDefaultOrigin(newW, newH, x, y);
    }

    // Clamp onto virtual desktop so saved off-monitor coords never get lost
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (x + newW < vx + 40 || x > vx + vw - 40 || y + newH < vy + 40 || y > vy + vh - 40) {
        computeDefaultOrigin(newW, newH, x, y);
    }
    // 保证窗口完整落在虚拟桌面内：右/下边缘溢出会让猫被屏幕边框裁掉
    if (x + newW > vx + vw) x = vx + vw - newW;
    if (y + newH > vy + vh) y = vy + vh - newH;
    if (x < vx) x = vx;
    if (y < vy) y = vy;

    HWND insertAfter = app.settings.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST;
    SetWindowPos(app.hwnd, insertAfter, x, y, newW, newH, SWP_NOACTIVATE);
    if (persist) {
        app.settings.posX = x;
        app.settings.posY = y;
        app.settings.saveToRegistry();
    }
}

/// Puts the cat back on top of other topmost windows (borderless/fullscreen games that make
/// themselves topmost after launching used to bury the cat, which looked like it "vanished").
void assertTopmost(AppState& app) {
    // 节流：频繁 force-topmost 会让分层窗口闪一下（用户观感就是「闪退」）
    {
        static double lastForceTopmost = 0.0;
        double tn = nowSeconds();
        if (tn - lastForceTopmost < 0.5) return;
        lastForceTopmost = tn;
    }
    if (!app.hwnd || !app.isVisible || app.hiddenByFullscreen || !app.settings.alwaysOnTop) return;
    if (app.settings.obsCaptureMode > 0 && app.settings.obsHideDesktop) return;
    if (app.dressingRoom && IsWindowVisible(app.dressingRoom)) return;
    SetWindowPos(app.hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
}

/// Full self-repair after Win+L unlock, sleep/resume, display-mode changes (games switching
/// resolution) or a rendering stall: clears stuck keys, re-registers Raw Input, rebuilds the
/// layered-window buffer, restarts the frame timer and re-places the window on a visible monitor
/// WITHOUT overwriting the user's saved position.
void applyOBSMode(AppState& app);

void recoverAfterSystemEvent(AppState& app) {
    if (!app.hwnd) return;
    double now = nowSeconds();
    app.input.resetAllState();
    app.input.registerRawInput(app.hwnd);
    app.input.installKeyboardHook();
    if (app.settings.obsCaptureMode > 0 && app.settings.obsHideDesktop) {
        applyOBSMode(app);
    }
    app.input.lastMouseMoveTime = now; // wake the cat up so it visibly greets the user again
    app.destroyBuffer();
    app.ulwFailures = 0;
    app.isDragging = false;
    app.lastTickTime = now;
    app.nextFrameTime = 0.0;
    app.lastRenderTime = now;
    KillTimer(app.hwnd, TIMER_RENDER);
    SetTimer(app.hwnd, TIMER_RENDER, 16, nullptr);
    if (app.isVisible && !app.hiddenByFullscreen) ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
    applyWindowScaleAndPosition(app, false, false);
    app.pendingTopmostTime = now + 1.5; // some games re-assert topmost shortly after a mode switch
}

/// Twice per second: watchdog, fullscreen auto-hide, topmost re-assert, and UIPI detection.
void housekeeping(AppState& app) {
    double now = nowSeconds();
    if (now < app.nextHousekeepingTime) return;
    app.nextHousekeepingTime = now + 0.5;
    if (!app.hwnd) return;

    bool fullscreenFg = isForegroundFullscreen(app.hwnd);
    bool obsBg = (app.settings.obsCaptureMode > 0 && app.settings.obsHideDesktop);

    // Fullscreen auto-hide (PPT slideshow, fullscreen video, games)
    if (app.isVisible && app.settings.autoHideFullscreen && !obsBg) {
        if (fullscreenFg) {
            if (!app.hiddenByFullscreen) {
                app.hiddenByFullscreen = true;
                ShowWindow(app.hwnd, SW_HIDE);
            }
        } else if (app.hiddenByFullscreen) {
            app.hiddenByFullscreen = false;
            ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
            app.lastTickTime = now;
            app.lastRenderTime = now;
            assertTopmost(app);
            app.physics.walkBlend.value = 0.0f;   // 隐藏期间步态冻结，恢复时复位避免"瞬移式"迈腿
            app.physics.walkBlend.velocity = 0.0f;
            app.physics.gaitPhase = 0.0f;
            app.physics.setWalkState(false, 0.0f, 0);
        }
    } else if (app.hiddenByFullscreen) {
        app.hiddenByFullscreen = false;
        if (app.isVisible) {
            ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
            app.lastTickTime = now;
            app.lastRenderTime = now;
            assertTopmost(app);
        }
    }

    const bool effectivelyVisible = app.isVisible && !app.hiddenByFullscreen;

    // Rendering stalled for >2s while visible (e.g. the layered window lost its surface): self-heal.
    if (effectivelyVisible && app.lastRenderTime > 0.0 && now - app.lastRenderTime > 2.0) {
        recoverAfterSystemEvent(app);
        return;
    }
    if (effectivelyVisible && !IsWindowVisible(app.hwnd)) ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);

    if (effectivelyVisible && !obsBg && app.settings.alwaysOnTop) {
        if (app.pendingTopmostTime > 0.0 && now >= app.pendingTopmostTime) {
            app.pendingTopmostTime = 0.0;
            assertTopmost(app);
        } else if (fullscreenFg || hasVisibleWindowAbove(app.hwnd)) {
            assertTopmost(app);
        }
    }

    // Some fullscreen/DirectInput games reset or starve Raw Input when taking focus;
    // periodically re-register RIDEV_INPUTSINK while a fullscreen app is active and no raw keys arrive.
    if (fullscreenFg && app.input.secondsSinceRawKeyboard(now) > 3.0) {
        app.input.registerRawInput(app.hwnd);
        if (!app.input.kbHook_) app.input.installKeyboardHook();
    }

    // Detect admin-level apps (WPS Office/PPT, games, admin terminals) whose keystrokes Windows withholds (UIPI).
    app.foregroundBlocksKeys = false;
    if (!app.isElevated) {
        HWND fg = GetForegroundWindow();
        DWORD pid = 0;
        if (fg) GetWindowThreadProcessId(fg, &pid);
        if (pid && pid != GetCurrentProcessId() && isProcessElevatedOrProtected(pid)) {
            app.foregroundBlocksKeys = true;
            app.lastBlockedForegroundTime = now;
            if (app.blockedForegroundSince <= 0.0) app.blockedForegroundSince = now;
            if (!app.warnedElevatedForeground && (fullscreenFg || (now - app.blockedForegroundSince >= 1.0))) {
                app.warnedElevatedForeground = true;
                showTrayBalloon(app,
                    L"Tama 听不到当前窗口的键盘",
                    L"当前软件（如 WPS / 游戏）以管理员权限运行，Windows 会拦截它的键盘输入。右键小猫或托盘图标 →「以管理员身份重新启动」即可恢复。");
            }
        } else {
            app.blockedForegroundSince = 0.0;
        }
    }
}

void quitApp(AppState& app) {
    app.input.uninstallKeyboardHook();
    // Destroying the overlay runs the normal WM_DESTROY cleanup (tray icon, hotkey...) and quits.
    if (app.hwnd && IsWindow(app.hwnd)) DestroyWindow(app.hwnd);
    else PostQuitMessage(0);
}

void setClickThrough(HWND hwnd, bool transparent) {
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    bool isTrans = (ex & WS_EX_TRANSPARENT) != 0;
    if (isTrans != transparent) {
        if (transparent) ex |= WS_EX_TRANSPARENT;
        else ex &= ~WS_EX_TRANSPARENT;
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
    }
}

void applyOBSMode(AppState& app) {
    if (!app.hwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE);
    bool wantToolWindow = (app.settings.obsCaptureMode == 0);
    bool isToolWindow = (ex & WS_EX_TOOLWINDOW) != 0;
    if (wantToolWindow != isToolWindow) {
        if (wantToolWindow) ex |= WS_EX_TOOLWINDOW;
        else ex &= ~WS_EX_TOOLWINDOW;
        bool wasVis = app.isVisible && !app.hiddenByFullscreen;
        if (wasVis) ShowWindow(app.hwnd, SW_HIDE);
        SetWindowLongPtrW(app.hwnd, GWL_EXSTYLE, ex);
        SetWindowPos(app.hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        if (wasVis) ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
    }
    bool hideDesk = (app.settings.obsCaptureMode > 0 && app.settings.obsHideDesktop);
    if (hideDesk) {
        // Move off-monitor & remove topmost so desktop stays clean while OBS WGC captures live frames!
        int offX = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) + 120;
        int offY = GetSystemMetrics(SM_YVIRTUALSCREEN) + 40;
        SetWindowPos(app.hwnd, HWND_BOTTOM, offX, offY, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    } else {
        applyWindowScaleAndPosition(app, false);
    }
}

// MARK: - Skins (built-in coats + imported .kurocat files)

const SkinSpec& activeSkin(const AppState& app) {
    if (!app.settings.customSkin.empty())
        if (const SkinSpec* s = app.skins.find(app.settings.customSkin)) return *s;
    return builtInSkin(app.settings.coatTheme);
}

void allowDropsWhenElevated(HWND hwnd) {
    // An elevated Tama would otherwise never see files dragged from the (non-elevated) Explorer.
    ChangeWindowMessageFilterEx(hwnd, WM_DROPFILES, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, 0x0049 /* WM_COPYGLOBALDATA */, MSGFLT_ALLOW, nullptr);
}

void setDressingStatus(AppState& app, const std::wstring& text, int kind) {
    app.dressingStatusText = text;
    app.dressingStatusKind = kind;
    if (app.dressingRoom) InvalidateRect(app.dressingRoom, nullptr, FALSE);
}

void refreshDressingRoom(AppState& app) {
    if (app.dressingRoom) InvalidateRect(app.dressingRoom, nullptr, FALSE);
}

// Imports one file; on success switches to it. Errors are shown in Chinese.
bool importSkinFile(AppState& app, const std::wstring& path) {
    std::string id, error;
    std::wstring base = path.substr(path.find_last_of(L"\\/") == std::wstring::npos ? 0 : path.find_last_of(L"\\/") + 1);
    if (!app.skins.importFile(path, id, error)) {
        // With 换装间 open the red status line explains it in place; a dialog is only for drops onto the cat.
        if (app.dressingRoom) {
            setDressingStatus(app, L"没能导入「" + base + L"」：" + utf8ToWide(error), 2);
        } else {
            std::wstring msg = L"「" + base + L"」：" + utf8ToWide(error);
            MessageBoxW(app.menuOwnerHwnd, msg.c_str(), L"无法导入这个皮肤", MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
        }
        return false;
    }
    app.settings.customSkin = id;
    app.settings.saveToRegistry();
    const SkinSpec* s = app.skins.find(id);
    std::wstring msg = L"✓ 已换上「" + (s ? utf8ToWide(s->name) : std::wstring(L"新皮肤")) + L"」";
    if (s && !s->author.empty()) msg += L"（作者：" + utf8ToWide(s->author) + L"）";
    setDressingStatus(app, msg, 1);
    if (!app.dressingRoom) showTrayBalloon(app, L"Tama 换装间", msg.c_str());
    return true;
}

void importDroppedFiles(AppState& app, HDROP drop) {
    UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    std::vector<std::wstring> files;
    for (UINT i = 0; i < count && i < 16; ++i) {
        UINT len = DragQueryFileW(drop, i, nullptr, 0);
        std::wstring f(len + 1, L'\0');
        DragQueryFileW(drop, i, &f[0], len + 1);
        f.resize(len);
        files.push_back(f);
    }
    DragFinish(drop);
    for (const auto& f : files) importSkinFile(app, f);
}

void chooseSkinFile(AppState& app) {
    // comdlg32 is loaded on demand so the build keeps its existing link libraries.
    typedef BOOL (WINAPI *GetOpenFileNameFn)(LPOPENFILENAMEW);
    HMODULE dlg = LoadLibraryW(L"comdlg32.dll");
    auto getOpen = dlg ? (GetOpenFileNameFn)(void*)GetProcAddress(dlg, "GetOpenFileNameW") : nullptr;
    if (!getOpen) {
        if (dlg) FreeLibrary(dlg);
        MessageBoxW(app.dressingRoom, L"无法打开文件选择框，请直接把 .kurocat 文件拖进来。", L"Tama 换装间", MB_OK | MB_ICONWARNING);
        return;
    }
    wchar_t file[MAX_PATH * 4] = {0};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = app.dressingRoom;
    ofn.lpstrFilter = L"Tama 皮肤 (*.kurocat)\0*.kurocat\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = (DWORD)(sizeof(file) / sizeof(file[0]));
    ofn.lpstrTitle = L"选择 .kurocat 皮肤文件";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER;
    BOOL ok = getOpen(&ofn);
    FreeLibrary(dlg);
    if (ok) importSkinFile(app, file);
}

// MARK: 「换装间」 window — GDI+ painted: live preview of the worn skin, dashed drop zone, pill button.
// Layout in 96-dpi design units, scaled by AppState::dressingScale.
namespace dressing {
constexpr float W = 444, H = 472;
const Gdiplus::RectF previewRect(22, 22, 150, 134);
const Gdiplus::RectF dropRect(22, 172, 400, 150);
const Gdiplus::RectF buttonRect(147, 338, 150, 40);

Gdiplus::FontFamily* family() {
    static Gdiplus::FontFamily* fam = nullptr;
    if (!fam) {
        for (const wchar_t* name : {L"Microsoft YaHei UI", L"Microsoft YaHei", L"Segoe UI"}) {
            auto* f = new Gdiplus::FontFamily(name);
            if (f->GetLastStatus() == Gdiplus::Ok) { fam = f; break; }
            delete f;
        }
        if (!fam) fam = Gdiplus::FontFamily::GenericSansSerif()->Clone();
    }
    return fam;
}
void roundRect(Gdiplus::GraphicsPath& p, const Gdiplus::RectF& r, float rad) {
    float d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}
void text(Gdiplus::Graphics& g, const std::wstring& s, float size, int style, Gdiplus::Color c, const Gdiplus::RectF& box,
          Gdiplus::StringAlignment align = Gdiplus::StringAlignmentNear, bool ellipsis = false) {
    Gdiplus::Font font(family(), size, style, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(c);
    Gdiplus::StringFormat fmt;
    fmt.SetAlignment(align);
    if (ellipsis) { fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter); fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap); }
    g.DrawString(s.c_str(), (INT)s.size(), &font, box, &fmt, &brush);
}
void paw(Gdiplus::Graphics& g, float cx, float cy, Gdiplus::Color c) {
    Gdiplus::SolidBrush b(c);
    g.FillEllipse(&b, cx - 9.5f, cy + 6 - 7.8f, 19.0f, 15.6f);
    const float toes[4][2] = {{-10.5f, -5.5f}, {-3.8f, -11.5f}, {3.8f, -11.5f}, {10.5f, -5.5f}};
    for (const auto& t : toes) g.FillEllipse(&b, cx + t[0] - 3.7f, cy + t[1] - 4.4f, 7.4f, 8.8f);
}

void paint(AppState& app, HWND hwnd, HDC hdc) {
    using namespace Gdiplus;
    RECT rc; GetClientRect(hwnd, &rc);
    int cw = std::max(1, (int)rc.right), ch = std::max(1, (int)rc.bottom);
    Bitmap back(cw, ch, PixelFormat32bppPARGB);
    Graphics g(&back);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.Clear(Color(255, 251, 247, 240));
    g.ScaleTransform(app.dressingScale, app.dressingScale);

    // Live preview of the skin being worn
    GraphicsPath card; roundRect(card, previewRect, 18);
    SolidBrush cardBrush(Color(255, 243, 233, 220));
    g.FillPath(&cardBrush, &card);
    {
        GraphicsState st = g.Save();
        g.SetClip(&card, CombineModeIntersect);
        g.TranslateTransform(previewRect.X, previewRect.Y);
        g.ScaleTransform(previewRect.Width / 290.0f, previewRect.Height / 260.0f);
        g.TranslateTransform(-40.0f, -36.0f);
        static CatPhysics pose;   // a calm sitting pose
        pose.time = 0.7f;
        CatSettings settings = app.settings;
        settings.showKeyLegends = false;
        settings.isEditMode = false;
        settings.flipHorizontal = false;
        CatRenderer::draw(g, pose, settings, activeSkin(app));
        g.Restore(st);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    }

    const SkinSpec& skin = activeSkin(app);
    const Color ink(255, 59, 47, 42), brown(255, 90, 74, 64), muted(255, 168, 153, 141), orange(255, 232, 150, 78);
    text(g, L"换装间", 21, FontStyleBold, ink, RectF(190, 22, 240, 30));
    text(g, L"正在穿", 11.5f, FontStyleRegular, muted, RectF(191, 58, 230, 18));
    text(g, utf8ToWide(skin.name), 15, FontStyleBold, brown, RectF(190, 74, 236, 22), StringAlignmentNear, true);
    if (!skin.author.empty()) text(g, L"作者 " + utf8ToWide(skin.author), 11.5f, FontStyleRegular, muted, RectF(191, 97, 232, 18), StringAlignmentNear, true);
    text(g, L"导入皮肤工坊做好的 .kurocat 文件，\n小猫会立刻换上新毛色。", 11.5f, FontStyleRegular, muted, RectF(191, 120, 236, 40));

    // Drop zone
    GraphicsPath zone; roundRect(zone, dropRect, 16);
    SolidBrush zoneBrush(Color(255, 255, 253, 249));
    g.FillPath(&zoneBrush, &zone);
    Pen dash(Color(255, 227, 195, 160), 2.0f);
    REAL pattern[2] = {3.5f, 2.5f};
    dash.SetDashPattern(pattern, 2);
    g.DrawPath(&dash, &zone);
    float cx = dropRect.X + dropRect.Width / 2, cy = dropRect.Y + dropRect.Height / 2;
    paw(g, cx, cy - 26, Color(230, 232, 150, 78));
    text(g, L"把 .kurocat 皮肤拖到这里", 15, FontStyleBold, brown, RectF(dropRect.X, cy + 2, dropRect.Width, 24), StringAlignmentCenter);
    text(g, L"也可以直接拖到桌面上的小猫身上 · 点这里选择文件", 11.5f, FontStyleRegular, Color(255, 160, 143, 130),
         RectF(dropRect.X, cy + 28, dropRect.Width, 20), StringAlignmentCenter);

    // Status + footer
    Color statusColor = app.dressingStatusKind == 1 ? Color(255, 62, 142, 90)
                      : app.dressingStatusKind == 2 ? Color(255, 194, 73, 59) : Color(255, 138, 123, 112);
    text(g, app.dressingStatusText, 12.5f, app.dressingStatusKind ? FontStyleBold : FontStyleRegular, statusColor,
         RectF(22, 390, 400, 42), StringAlignmentCenter);
    text(g, L"皮肤独立保存在 %APPDATA%\\Tama\\skins（软件更新会自动保留）  ·  右键小猫 → 猫咪皮肤 可切换或备份", 10.0f, FontStyleRegular,
         Color(255, 179, 166, 155), RectF(18, 434, 408, 34), StringAlignmentCenter);
    (void)orange;

    Graphics screen(hdc);
    screen.DrawImage(&back, 0, 0, cw, ch);
}

void paintButton(AppState& app, const DRAWITEMSTRUCT* di) {
    using namespace Gdiplus;
    int w = di->rcItem.right - di->rcItem.left, h = di->rcItem.bottom - di->rcItem.top;
    Bitmap back(std::max(1, w), std::max(1, h), PixelFormat32bppPARGB);
    Graphics g(&back);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.Clear(Color(255, 251, 247, 240));
    float k = app.dressingScale;
    bool pressed = (di->itemState & ODS_SELECTED) != 0;
    GraphicsPath pill; roundRect(pill, RectF(1, 1, w - 2.0f, h - 2.0f), (h - 2.0f) / 2);
    SolidBrush fill(pressed ? Color(255, 215, 132, 62) : Color(255, 232, 150, 78));
    g.FillPath(&fill, &pill);
    Font font(family(), 14.5f * k, FontStyleBold, UnitPixel);
    SolidBrush white(Color(255, 255, 255, 255));
    StringFormat fmt; fmt.SetAlignment(StringAlignmentCenter); fmt.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(L"选择文件…", -1, &font, RectF(0, 0, (REAL)w, (REAL)h), &fmt, &white);
    if (di->itemState & ODS_FOCUS) {
        Pen ring(Color(120, 232, 150, 78), 2.0f);
        g.DrawPath(&ring, &pill);
    }
    Graphics screen(di->hDC);
    screen.DrawImage(&back, di->rcItem.left, di->rcItem.top, w, h);
}

bool inDrop(AppState& app, LPARAM lParam) {
    float x = (short)LOWORD(lParam) / app.dressingScale, y = (short)HIWORD(lParam) / app.dressingScale;
    return x >= dropRect.X && x <= dropRect.X + dropRect.Width && y >= dropRect.Y && y <= dropRect.Y + dropRect.Height;
}
} // namespace dressing

LRESULT CALLBACK dressingRoomProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppState* app = g_app;
    switch (msg) {
        case WM_DROPFILES:
            if (app) importDroppedFiles(*app, (HDROP)wParam);
            else DragFinish((HDROP)wParam);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wParam) == IDC_DRESSING_CHOOSE && app) chooseSkinFile(*app);
            return 0;
        case WM_DRAWITEM:
            if (app && wParam == IDC_DRESSING_CHOOSE) { dressing::paintButton(*app, (const DRAWITEMSTRUCT*)lParam); return TRUE; }
            break;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (app) dressing::paint(*app, hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SETCURSOR:
            if (app && LOWORD(lParam) == HTCLIENT) {
                POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
                if (dressing::inDrop(*app, MAKELPARAM(pt.x, pt.y))) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
            }
            break;
        case WM_LBUTTONUP:
            if (app && dressing::inDrop(*app, lParam)) chooseSkinFile(*app);
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (app && app->dressingRoom == hwnd) app->dressingRoom = nullptr;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ==================== 设置面板：气泡 / AI 桥 ====================
static const wchar_t* spTrW(bool en, const wchar_t* zh, const wchar_t* eng) { return en ? eng : zh; }

static std::string spUtf8FromWide(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static std::wstring spWideFromUtf8(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static std::wstring spExeDir() {
    wchar_t buf[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n == 0) return L".";
    std::wstring p(buf, n);
    size_t slash = p.find_last_of(L"\\/");
    return (slash == std::wstring::npos) ? std::wstring(L".") : p.substr(0, slash);
}

static std::wstring spAiConfigPath() {
    wchar_t appdata[MAX_PATH] = {0};
    if (GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH) == 0) return std::wstring();
    std::wstring dir = std::wstring(appdata) + L"\\Tama";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\ai.json";
}

struct AiBridgeConfig {
    std::wstring baseUrl = L"https://api.deepseek.com/v1";
    std::wstring model   = L"deepseek-chat";
    std::wstring apiKey;
    std::wstring style   = L"\u7B80\u6D01";
};

static std::wstring spJsonEscape(const std::wstring& s) {
    std::wstring out;
    for (wchar_t c : s) {
        if (c == L'"' || c == L'\\') { out.push_back(L'\\'); out.push_back(c); }
        else if (c == L'\n') out += L"\\n";
        else if (c == L'\r' || c == L'\t') continue;
        else out.push_back(c);
    }
    return out;
}

static std::wstring spJsonField(const std::wstring& json, const wchar_t* key) {
    std::wstring pat = std::wstring(L"\"") + key + L"\"";
    size_t p = json.find(pat);
    if (p == std::wstring::npos) return std::wstring();
    p = json.find(L':', p + pat.size());
    if (p == std::wstring::npos) return std::wstring();
    p = json.find(L'"', p);
    if (p == std::wstring::npos) return std::wstring();
    std::wstring out;
    for (size_t i = p + 1; i < json.size(); ++i) {
        wchar_t c = json[i];
        if (c == L'\\' && i + 1 < json.size()) {
            wchar_t nx = json[++i];
            out.push_back(nx == L'n' ? L'\n' : (nx == L't' ? L'\t' : nx));
            continue;
        }
        if (c == L'"') break;
        out.push_back(c);
    }
    return out;
}

static AiBridgeConfig readAiBridgeConfig() {
    AiBridgeConfig cfg;
    std::wstring path = spAiConfigPath();
    if (path.empty()) return cfg;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return cfg;
    std::string raw;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got > 0) raw.append(buf, got);
    CloseHandle(h);
    std::wstring json = spWideFromUtf8(raw);
    std::wstring u = spJsonField(json, L"base_url");   if (!u.empty()) cfg.baseUrl = u;
    std::wstring m = spJsonField(json, L"model");      if (!m.empty()) cfg.model   = m;
    cfg.apiKey = spJsonField(json, L"api_key");
    std::wstring st = spJsonField(json, L"style");     if (!st.empty()) cfg.style  = st;
    return cfg;
}

static bool writeAiBridgeConfig(const AiBridgeConfig& cfg) {
    std::wstring path = spAiConfigPath();
    if (path.empty()) return false;
    std::wstring json =
        L"{\n"
        L"  \"base_url\": \"" + spJsonEscape(cfg.baseUrl) + L"\",\n"
        L"  \"model\": \""    + spJsonEscape(cfg.model)   + L"\",\n"
        L"  \"api_key\": \""  + spJsonEscape(cfg.apiKey)  + L"\",\n"
        L"  \"style\": \""    + spJsonEscape(cfg.style)   + L"\"\n"
        L"}\n";
    std::string u8 = spUtf8FromWide(json);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    BOOL ok = WriteFile(h, u8.data(), (DWORD)u8.size(), &wrote, nullptr);
    CloseHandle(h);
    return ok && wrote == u8.size();
}

static std::wstring findAiBridgeScript() {
    std::wstring dir = spExeDir();
    const std::wstring cands[3] = {
        dir + L"\\tools\\tama-ai.py",
        dir + L"\\..\\tools\\tama-ai.py",
        dir + L"\\..\\..\\tools\\tama-ai.py"
    };
    for (int i = 0; i < 3; ++i) {
        if (GetFileAttributesW(cands[i].c_str()) != INVALID_FILE_ATTRIBUTES) return cands[i];
    }
    return std::wstring();
}

/// 启动 tools/tama-ai.py：once=true 只生成一句，false 进常驻轮询
static bool launchAiBridge(bool once) {
    std::wstring script = findAiBridgeScript();
    if (script.empty()) {
        MessageBoxW(nullptr,
            L"\u6CA1\u627E\u5230 tools\\tama-ai.py\u3002\n\u8BF7\u786E\u8BA4 tama.exe \u65C1\u8FB9\u6709 tools \u6587\u4EF6\u5939\u3002",
            L"AI \u6865", MB_OK | MB_ICONWARNING | MB_TOPMOST);
        return false;
    }
    std::wstring args = L"\"" + script + L"\" " + (once ? L"--once" : L"--loop 15");
    const wchar_t* runners[2] = { L"pythonw.exe", L"python.exe" };
    for (int i = 0; i < 2; ++i) {
        std::wstring cmd = std::wstring(L"\"") + runners[i] + L"\" " + args;
        std::wstring mutableCmd = cmd;
        STARTUPINFOW si = {};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi = {};
        if (CreateProcessW(nullptr, &mutableCmd[0], nullptr, nullptr, FALSE,
                           CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return true;
        }
    }
    MessageBoxW(nullptr,
        L"\u542F\u52A8 Python \u5931\u8D25\u3002\nAI \u6865\u9760 Python 3 \u8FD0\u884C\uFF0C\u8BF7\u786E\u8BA4 pythonw \u5DF2\u5728 PATH \u91CC\u3002",
        L"AI \u6865", MB_OK | MB_ICONWARNING | MB_TOPMOST);
    return false;
}

static LRESULT CALLBACK settingsPanelProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

/// 从控件回写到 settings 并立即生效（气泡改动立刻可见）
static void spApplyBubble(HWND hwnd, AppState& app) {
    CatSettings& s = app.settings;
    s.bubbleEnabled    = IsDlgButtonChecked(hwnd, IDC_SP_BUBBLE_ON) == BST_CHECKED;
    s.bubbleShowStatus = IsDlgButtonChecked(hwnd, IDC_SP_STATUS) == BST_CHECKED;
    s.bubbleShowDetail = IsDlgButtonChecked(hwnd, IDC_SP_DETAIL) == BST_CHECKED;
    s.bubbleShowKeys   = IsDlgButtonChecked(hwnd, IDC_SP_KEYS) == BST_CHECKED;
    LRESULT st = SendDlgItemMessageW(hwnd, IDC_SP_STYLE, CB_GETCURSEL, 0, 0);
    if (st != CB_ERR) s.bubbleStyleMode = (int)st;
    LRESULT fo = SendDlgItemMessageW(hwnd, IDC_SP_FONT, CB_GETCURSEL, 0, 0);
    if (fo != CB_ERR) s.bubbleFontSizeMode = (int)fo;
    LRESULT ho = SendDlgItemMessageW(hwnd, IDC_SP_HOLD, CB_GETCURSEL, 0, 0);
    if (ho != CB_ERR) s.bubbleHoldMode = (int)ho;
    s.saveToRegistry();
    app.physics.applyBubbleSettings(s);
}

// ==================== \u8BBE\u7F6E\u9762\u677F\u89C6\u89C9\u5C42 ====================
struct SpSkin {
    HFONT  fontBody  = nullptr;
    HFONT  fontTitle = nullptr;
    HFONT  fontBig   = nullptr;
    HFONT  fontSmall = nullptr;
    HBRUSH brBg      = nullptr;
    HBRUSH brCard    = nullptr;
    HBRUSH brFill    = nullptr;
    float  scale     = 1.0f;
};

static SpSkin* spSkin(HWND h) { return (SpSkin*)(LONG_PTR)GetWindowLongPtrW(h, GWLP_USERDATA); }

static const COLORREF SP_BG     = RGB(245, 246, 248);
static const COLORREF SP_CARD   = RGB(255, 255, 255);
static const COLORREF SP_LINE   = RGB(231, 233, 239);
static const COLORREF SP_TEXT   = RGB(31, 36, 48);
static const COLORREF SP_LABEL  = RGB(62, 69, 86);
static const COLORREF SP_SUB    = RGB(139, 146, 163);
static const COLORREF SP_ACCENT = RGB(47, 107, 255);
static const COLORREF SP_ACC_DN = RGB(28, 74, 198);
static const COLORREF SP_FILL   = RGB(244, 245, 248);
static const COLORREF SP_FIELD  = RGB(225, 229, 236);
static const COLORREF SP_BTN_BD = RGB(214, 219, 228);
static const COLORREF SP_OK     = RGB(46, 158, 91);
static const COLORREF SP_VIOLET = RGB(124, 92, 255);

static void spRoundFill(HDC dc, RECT r, int rad, COLORREF fill, COLORREF border) {
    if (rad < 1) rad = 1;
    HBRUSH b = CreateSolidBrush(fill);
    HPEN   p = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, b);
    HGDIOBJ op = SelectObject(dc, p);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad * 2, rad * 2);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(p);
}

static void spDText(HDC dc, const wchar_t* t, RECT r, HFONT f, COLORREF c, UINT fmt) {
    if (!f || !t) return;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    HGDIOBJ o = SelectObject(dc, f);
    DrawTextW(dc, t, -1, &r, fmt | DT_NOPREFIX);
    SelectObject(dc, o);
}

static void spHLine(HDC dc, int x1, int x2, int y, COLORREF c) {
    HPEN p = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ o = SelectObject(dc, p);
    MoveToEx(dc, x1, y, nullptr);
    LineTo(dc, x2 + 1, y);
    SelectObject(dc, o);
    DeleteObject(p);
}

static void showSettingsPanel(AppState& app) {
    if (app.settingsPanel) {
        ShowWindow(app.settingsPanel, SW_SHOWNORMAL);
        SetForegroundWindow(app.settingsPanel);
        return;
    }
    HINSTANCE inst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_DROPSHADOW;
        wc.lpfnWndProc   = settingsPanelProc;
        wc.hInstance     = inst;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = SETTINGS_PANEL_CLASS;
        registered = RegisterClassExW(&wc) != 0;
    }
    HDC screen = GetDC(nullptr);
    float k = GetDeviceCaps(screen, LOGPIXELSY) / 96.0f;
    ReleaseDC(nullptr, screen);
    RECT desired = {0, 0, (LONG)(660.0f * k), (LONG)(810.0f * k)};
    AdjustWindowRectEx(&desired, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE,
                       WS_EX_TOPMOST | WS_EX_TOOLWINDOW);
    int w = desired.right - desired.left;
    int h = desired.bottom - desired.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    HWND win = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, SETTINGS_PANEL_CLASS,
                               app.settings.isEnglish ? L"Tama Settings" : L"Tama \u8BBE\u7F6E",
                               WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
                               x, y, w, h, nullptr, nullptr, inst, &app);
    if (!win) return;
    app.settingsPanel = win;
    ShowWindow(win, SW_SHOWNORMAL);
    UpdateWindow(win);
}

static LRESULT CALLBACK settingsPanelProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppState* app = g_app;
    switch (msg) {
        case WM_CREATE: {
            AppState* st = (AppState*)((CREATESTRUCTW*)lParam)->lpCreateParams;
            if (!st) return -1;
            const bool en = st->settings.isEnglish;
            HDC screen = GetDC(nullptr);
            float k = GetDeviceCaps(screen, LOGPIXELSY) / 96.0f;
            ReleaseDC(nullptr, screen);

            SpSkin* sk = new SpSkin();
            sk->scale     = k;
            sk->fontBody  = CreateFontW(-(int)(13 * k), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                        CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            sk->fontTitle = CreateFontW(-(int)(14 * k), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                        CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            sk->fontBig   = CreateFontW(-(int)(21 * k), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                        CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            sk->fontSmall = CreateFontW(-(int)(12 * k), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                        CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            sk->brBg   = CreateSolidBrush(SP_BG);
            sk->brCard = CreateSolidBrush(SP_CARD);
            sk->brFill = CreateSolidBrush(SP_FILL);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)sk);

            auto S = [k](int v) { return (int)(v * k); };
            auto label = [&](const wchar_t* txt, int x, int y, int w, int h) {
                HWND c = CreateWindowExW(0, L"STATIC", txt, WS_CHILD | WS_VISIBLE | SS_LEFT,
                                         S(x), S(y), S(w), S(h), hwnd, nullptr, nullptr, nullptr);
                SendMessageW(c, WM_SETFONT, (WPARAM)sk->fontBody, TRUE);
                return c;
            };
            auto check = [&](const wchar_t* txt, int id, int x, int y, int w) {
                HWND c = CreateWindowExW(0, L"BUTTON", txt,
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                         S(x), S(y), S(w), S(26), hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
                SendMessageW(c, WM_SETFONT, (WPARAM)sk->fontBody, TRUE);
                return c;
            };
            auto btn = [&](const wchar_t* txt, int id, int x, int y, int w, int h) {
                HWND c = CreateWindowExW(0, L"BUTTON", txt,
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                         S(x), S(y), S(w), S(h), hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
                SendMessageW(c, WM_SETFONT, (WPARAM)sk->fontBody, TRUE);
                return c;
            };
            auto combo = [&](int id, int x, int y, int w) {
                HWND c = CreateWindowExW(0, L"COMBOBOX", L"",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                                         S(x), S(y), S(w), S(240), hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
                SendMessageW(c, WM_SETFONT, (WPARAM)sk->fontBody, TRUE);
                return c;
            };
            auto edit = [&](int id, int x, int y, int w, int h, bool password) {
                HWND c = CreateWindowExW(0, L"EDIT", L"",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL |
                                             (password ? ES_PASSWORD : 0),
                                         S(x), S(y), S(w), S(h), hwnd, (HMENU)(INT_PTR)id, nullptr, nullptr);
                SendMessageW(c, WM_SETFONT, (WPARAM)sk->fontBody, TRUE);
                SendMessageW(c, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                             MAKELPARAM(S(10), S(10)));
                return c;
            };

            // ---- \u6C14\u6CE1\u7EC4 ----
            check(spTrW(en, L"\u542F\u7528\u6C14\u6CE1", L"Enable bubbles"), IDC_SP_BUBBLE_ON, 44, 132, 360);

            label(spTrW(en, L"\u6837\u5F0F", L"Style"), 44, 190, 120, 22);
            HWND cbStyle = combo(IDC_SP_STYLE, 390, 186, 226);
            SendMessageW(cbStyle, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u5361\u7247\uFF08\u9ED8\u8BA4\uFF09", L"Card (default)"));
            SendMessageW(cbStyle, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u6781\u7B80\uFF08\u65E0\u5E95\u8272\uFF09", L"Minimal (no fill)"));
            SendMessageW(cbStyle, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u6697\u8272", L"Dark"));
            SendMessageW(cbStyle, CB_SETCURSEL, (WPARAM)st->settings.bubbleStyleMode, 0);

            label(spTrW(en, L"\u5B57\u53F7", L"Font size"), 44, 224, 120, 22);
            HWND cbFont = combo(IDC_SP_FONT, 390, 220, 226);
            SendMessageW(cbFont, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u5C0F", L"Small"));
            SendMessageW(cbFont, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u4E2D\uFF08\u9ED8\u8BA4\uFF09", L"Medium (default)"));
            SendMessageW(cbFont, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u5927", L"Large"));
            SendMessageW(cbFont, CB_SETCURSEL, (WPARAM)st->settings.bubbleFontSizeMode, 0);

            label(spTrW(en, L"\u505C\u7559\u65F6\u957F", L"Hold time"), 44, 258, 120, 22);
            HWND cbHold = combo(IDC_SP_HOLD, 390, 254, 226);
            SendMessageW(cbHold, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u77ED", L"Short"));
            SendMessageW(cbHold, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u6807\u51C6\uFF08\u9ED8\u8BA4\uFF09", L"Normal (default)"));
            SendMessageW(cbHold, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u957F", L"Long"));
            SendMessageW(cbHold, CB_SETCURSEL, (WPARAM)st->settings.bubbleHoldMode, 0);

            check(spTrW(en, L"\u72B6\u6001\u53D8\u5316\u65F6\u5F39\u6C14\u6CE1", L"Bubble on state change"), IDC_SP_STATUS, 44, 302, 460);
            check(spTrW(en, L"\u6C14\u6CE1\u91CC\u5E26\u5DE5\u5177 / \u6587\u4EF6\u540D", L"Show tool / file names in bubble"),
                  IDC_SP_DETAIL, 64, 332, 460);
            check(spTrW(en, L"\u6309\u952E / \u6478\u732B\u788E\u788E\u5FF5", L"Key & petting chatter"), IDC_SP_KEYS, 44, 362, 460);
            btn(spTrW(en, L"\u9884\u89C8\u6C14\u6CE1", L"Preview bubble"), IDC_SP_TEST, 462, 386, 158, 32);

            if (st->settings.bubbleEnabled)    CheckDlgButton(hwnd, IDC_SP_BUBBLE_ON, BST_CHECKED);
            if (st->settings.bubbleShowStatus) CheckDlgButton(hwnd, IDC_SP_STATUS, BST_CHECKED);
            if (st->settings.bubbleShowDetail) CheckDlgButton(hwnd, IDC_SP_DETAIL, BST_CHECKED);
            if (st->settings.bubbleShowKeys)   CheckDlgButton(hwnd, IDC_SP_KEYS, BST_CHECKED);

            // ---- AI \u6865\u7EC4 ----
            check(spTrW(en, L"\u968F Tama \u542F\u52A8\u81EA\u52A8\u8FD0\u884C AI \u6865", L"Auto-run AI bridge with Tama"),
                  IDC_SP_AI_ON, 44, 500, 460);
            if (st->settings.aiBridgeEnabled) CheckDlgButton(hwnd, IDC_SP_AI_ON, BST_CHECKED);

            AiBridgeConfig cfg = readAiBridgeConfig();
            label(spTrW(en, L"\u63A5\u53E3\u5730\u5740", L"Base URL"), 44, 548, 100, 22);
            edit(IDC_SP_AI_URL, 148, 546, 472, 28, false);
            SetDlgItemTextW(hwnd, IDC_SP_AI_URL, cfg.baseUrl.c_str());

            label(spTrW(en, L"\u6A21\u578B", L"Model"), 44, 588, 100, 22);
            edit(IDC_SP_AI_MODEL, 148, 586, 472, 28, false);
            SetDlgItemTextW(hwnd, IDC_SP_AI_MODEL, cfg.model.c_str());

            label(L"API Key", 44, 628, 100, 22);
            edit(IDC_SP_AI_KEY, 148, 626, 472, 28, true);
            SetDlgItemTextW(hwnd, IDC_SP_AI_KEY, cfg.apiKey.c_str());

            label(spTrW(en, L"\u4EBA\u8BBE", L"Persona"), 44, 668, 100, 22);
            HWND cbAi = combo(IDC_SP_AI_STYLE, 148, 662, 226);
            SendMessageW(cbAi, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u7B80\u6D01", L"Concise"));
            SendMessageW(cbAi, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u6BD2\u820C", L"Snarky"));
            SendMessageW(cbAi, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u6E29\u67D4", L"Gentle"));
            SendMessageW(cbAi, CB_ADDSTRING, 0, (LPARAM)spTrW(en, L"\u5DE5\u4F5C\u72C2", L"Workaholic"));
            {
                int sel = 0;
                if (cfg.style == L"\u6BD2\u820C") sel = 1;
                else if (cfg.style == L"\u6E29\u67D4") sel = 2;
                else if (cfg.style == L"\u5DE5\u4F5C\u72C2") sel = 3;
                SendMessageW(cbAi, CB_SETCURSEL, (WPARAM)sel, 0);
            }

            btn(spTrW(en, L"\u6253\u5F00 ai.json", L"Open ai.json"), IDC_SP_AI_OPEN, 44, 700, 150, 32);
            btn(spTrW(en, L"\u8BA9 AI \u73B0\u5728\u8BF4\u4E00\u53E5", L"Say it now"), IDC_SP_AI_ONCE, 204, 700, 190, 32);

            // ---- \u5E95\u90E8\u64CD\u4F5C\u680F ----
            HFONT hintFont = sk->fontSmall;
            HWND hint = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                        S(20), S(778), S(340), S(22), hwnd,
                                        (HMENU)(INT_PTR)IDC_SP_HINT, nullptr, nullptr);
            SendMessageW(hint, WM_SETFONT, (WPARAM)hintFont, TRUE);
            btn(spTrW(en, L"\u5173\u95ED", L"Close"), IDC_SP_CLOSE, 382, 772, 88, 34);
            btn(spTrW(en, L"\u4FDD\u5B58\u5E76\u5E94\u7528", L"Save & apply"), IDC_SP_AI_SAVE, 478, 772, 158, 34);

            (void)edit; (void)label; (void)check; (void)btn; (void)combo;
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            SpSkin* sk = spSkin(hwnd);
            if (sk) {
                RECT rc;
                GetClientRect(hwnd, &rc);
                if (rc.right > 0 && rc.bottom > 0) {
                    const bool en = g_app ? g_app->settings.isEnglish : false;
                    HDC mem = CreateCompatibleDC(dc);
                    HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
                    HGDIOBJ oldBmp = SelectObject(mem, bmp);
                    auto X = [sk](int v) { return (int)(v * sk->scale); };
                    FillRect(mem, &rc, sk->brBg);

                    RECT rTitle = {X(24), X(12), X(636), X(44)};
                    spDText(mem, spTrW(en, L"\u6C14\u6CE1\u4E0E AI", L"Bubbles & AI"), rTitle, sk->fontBig,
                            SP_TEXT, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
                    RECT rSub = {X(24), X(48), X(636), X(68)};
                    spDText(mem, spTrW(en, L"\u8C03\u6574 Tama \u8BF4\u8BDD\u7684\u6837\u5B50\uFF0C\u6216\u8005\u628A\u6587\u6848\u4EA4\u7ED9 AI",
                                       L"Tune how Tama talks, or hand the copy to AI"),
                            rSub, sk->fontSmall, SP_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

                    RECT c1  = {X(20), X(84), X(640), X(430)};
                    RECT c1s = c1; OffsetRect(&c1s, 0, X(3));
                    spRoundFill(mem, c1s, X(12), RGB(233, 235, 240), RGB(233, 235, 240));
                    spRoundFill(mem, c1, X(12), SP_CARD, SP_LINE);

                    RECT c2  = {X(20), X(446), X(640), X(748)};
                    RECT c2s = c2; OffsetRect(&c2s, 0, X(3));
                    spRoundFill(mem, c2s, X(12), RGB(233, 235, 240), RGB(233, 235, 240));
                    spRoundFill(mem, c2, X(12), SP_CARD, SP_LINE);

                    RECT a1 = {X(34), X(100), X(37), X(118)};
                    spRoundFill(mem, a1, X(2), SP_ACCENT, SP_ACCENT);
                    RECT t1 = {X(48), X(96), X(320), X(122)};
                    spDText(mem, spTrW(en, L"\u6C14\u6CE1", L"Bubbles"), t1, sk->fontTitle, SP_TEXT,
                            DT_LEFT | DT_SINGLELINE | DT_VCENTER);
                    RECT d1 = {X(320), X(98), X(616), X(122)};
                    spDText(mem, spTrW(en, L"\u5173\u6389\u540E Tama \u4E0D\u518D\u5F39\u51FA\u4EFB\u4F55\u6C14\u6CE1", L"Off means no bubbles at all"),
                            d1, sk->fontSmall, SP_SUB, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
                    spHLine(mem, X(44), X(616), X(294), SP_LINE);

                    RECT note = {X(48), X(158), X(600), X(180)};
                    spDText(mem, spTrW(en, L"\u6C14\u6CE1\u5728 Tama \u5934\u9876\u5F39\u51FA\uFF0C\u957F\u53E5\u4F1A\u81EA\u52A8\u6362\u884C",
                                       L"Bubbles pop above Tama, long lines wrap automatically"),
                            note, sk->fontSmall, SP_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

                    RECT a2 = {X(34), X(462), X(37), X(480)};
                    spRoundFill(mem, a2, X(2), SP_VIOLET, SP_VIOLET);
                    RECT t2 = {X(48), X(458), X(320), X(484)};
                    spDText(mem, spTrW(en, L"AI \u6865", L"AI bridge"), t2, sk->fontTitle, SP_TEXT,
                            DT_LEFT | DT_SINGLELINE | DT_VCENTER);
                    RECT d2 = {X(320), X(460), X(616), X(484)};
                    spDText(mem, spTrW(en, L"\u53EF\u9009 \u00B7 \u9700\u8981 pythonw \u5728 PATH \u4E2D", L"Optional \u00B7 needs pythonw in PATH"),
                            d2, sk->fontSmall, SP_SUB, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
                    RECT note2 = {X(48), X(528), X(600), X(548)};
                    spDText(mem, spTrW(en, L"\u586B\u597D\u63A5\u53E3\u540E\uFF0C\u6C14\u6CE1\u6587\u6848\u7531 AI \u751F\u6210\uFF1BKey \u53EA\u5B58\u5728\u672C\u673A ai.json",
                                       L"Once configured, AI writes the bubble copy; the key stays in local ai.json"),
                            note2, sk->fontSmall, SP_SUB, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

                    RECT f1 = {X(144), X(542), X(624), X(578)};
                    spRoundFill(mem, f1, X(8), SP_FILL, SP_FIELD);
                    RECT f2 = {X(144), X(582), X(624), X(618)};
                    spRoundFill(mem, f2, X(8), SP_FILL, SP_FIELD);
                    RECT f3 = {X(144), X(622), X(624), X(658)};
                    spRoundFill(mem, f3, X(8), SP_FILL, SP_FIELD);

                    spHLine(mem, X(20), X(640), X(758), SP_LINE);

                    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
                    SelectObject(mem, oldBmp);
                    DeleteObject(bmp);
                    DeleteDC(mem);
                }
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            SpSkin* sk = spSkin(hwnd);
            if (!sk) break;
            HDC dc = (HDC)wParam;
            HWND ctl = (HWND)lParam;
            if (GetDlgCtrlID(ctl) == IDC_SP_HINT) {
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, SP_OK);
                return (LRESULT)sk->brBg;
            }
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, SP_LABEL);
            return (LRESULT)sk->brCard;
        }
        case WM_CTLCOLORBTN: {
            SpSkin* sk = spSkin(hwnd);
            if (!sk) break;
            SetBkMode((HDC)wParam, TRANSPARENT);
            SetBkColor((HDC)wParam, SP_CARD);
            SetTextColor((HDC)wParam, SP_TEXT);
            return (LRESULT)sk->brCard;
        }
        case WM_CTLCOLOREDIT: {
            SpSkin* sk = spSkin(hwnd);
            if (!sk) break;
            SetBkColor((HDC)wParam, SP_FILL);
            SetTextColor((HDC)wParam, SP_TEXT);
            return (LRESULT)sk->brFill;
        }
        case WM_DRAWITEM: {
            LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lParam;
            if (!dis || dis->CtlType != ODT_BUTTON) break;
            SpSkin* sk = spSkin(hwnd);
            if (!sk) break;
            const int  id      = (int)dis->CtlID;
            const bool primary = (id == IDC_SP_AI_SAVE);
            const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
            const bool onCard  = (id == IDC_SP_AI_OPEN || id == IDC_SP_AI_ONCE ||
                                  id == IDC_SP_TEST);
            RECT r = dis->rcItem;
            HDC dc = dis->hDC;
            const int rad = (int)(8 * sk->scale);
            HBRUSH outer = CreateSolidBrush(onCard ? SP_CARD : SP_BG);
            FillRect(dc, &r, outer);
            DeleteObject(outer);
            COLORREF fill   = primary ? (pressed ? SP_ACC_DN : SP_ACCENT)
                                      : (pressed ? RGB(240, 242, 246) : SP_CARD);
            COLORREF border = primary ? (pressed ? SP_ACC_DN : SP_ACCENT) : SP_BTN_BD;
            spRoundFill(dc, r, rad, fill, border);
            wchar_t txt[256] = {0};
            GetWindowTextW(dis->hwndItem, txt, 256);
            spDText(dc, txt, r, sk->fontBody, primary ? SP_CARD : SP_LABEL,
                    DT_CENTER | DT_SINGLELINE | DT_VCENTER);
            if (dis->itemState & ODS_FOCUS) {
                RECT fr = r;
                InflateRect(&fr, -(int)(4 * sk->scale), -(int)(4 * sk->scale));
                HPEN p = CreatePen(PS_SOLID, 1, primary ? RGB(180, 205, 255) : SP_BTN_BD);
                HGDIOBJ op = SelectObject(dc, p);
                HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
                RoundRect(dc, fr.left, fr.top, fr.right, fr.bottom,
                          (int)(6 * sk->scale) * 2, (int)(6 * sk->scale) * 2);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(p);
            }
            return TRUE;
        }
        case WM_COMMAND: {
            if (!app) break;
            const bool en = app->settings.isEnglish;
            const int id = LOWORD(wParam);
            auto hint = [&](const wchar_t* t) {
                SetDlgItemTextW(hwnd, IDC_SP_HINT, t);
            };
            switch (id) {
                case IDC_SP_BUBBLE_ON:
                case IDC_SP_STATUS:
                case IDC_SP_DETAIL:
                case IDC_SP_KEYS:
                case IDC_SP_STYLE:
                case IDC_SP_FONT:
                case IDC_SP_HOLD:
                    spApplyBubble(hwnd, *app);
                    hint(spTrW(en, L"\u5DF2\u5E94\u7528\uFF0C\u6C14\u6CE1\u8BBE\u7F6E\u7ACB\u5373\u751F\u6548", L"Applied \u2014 takes effect right away"));
                    return 0;
                case IDC_SP_TEST:
                    spApplyBubble(hwnd, *app);
                    app->physics.triggerSay(
                        en ? L"Bubble preview: a longer sentence to check auto line wrapping and spacing."
                           : L"\u6C14\u6CE1\u9884\u89C8\uFF1A\u8FD9\u662F\u4E00\u6761\u6BD4\u8F83\u957F\u7684\u53E5\u5B50\uFF0C\u7528\u6765\u770B\u770B\u6362\u884C\u3001\u7559\u767D\u548C\u5C16\u89D2\u662F\u5426\u90FD\u6B63\u5E38\uFF0C\u987A\u4FBF\u786E\u8BA4\u5B57\u53F7\u4E0E\u505C\u7559\u65F6\u957F\u3002");
                    hint(spTrW(en, L"\u5DF2\u5F39\u51FA\u9884\u89C8\u6C14\u6CE1", L"Preview bubble popped"));
                    return 0;
                case IDC_SP_AI_ON: {
                    app->settings.aiBridgeEnabled =
                        IsDlgButtonChecked(hwnd, IDC_SP_AI_ON) == BST_CHECKED;
                    app->settings.saveToRegistry();
                    if (app->settings.aiBridgeEnabled) launchAiBridge(false);
                    hint(app->settings.aiBridgeEnabled
                             ? spTrW(en, L"AI \u6865\u5DF2\u5F00\u542F", L"AI bridge enabled")
                             : spTrW(en, L"AI \u6865\u5DF2\u5173\u95ED", L"AI bridge disabled"));
                    return 0;
                }
                case IDC_SP_AI_SAVE:
                case IDC_SP_AI_ONCE: {
                    AiBridgeConfig cfg;
                    wchar_t buf[2048];
                    GetDlgItemTextW(hwnd, IDC_SP_AI_URL, buf, 2048);   cfg.baseUrl = buf;
                    GetDlgItemTextW(hwnd, IDC_SP_AI_MODEL, buf, 2048); cfg.model = buf;
                    GetDlgItemTextW(hwnd, IDC_SP_AI_KEY, buf, 2048);   cfg.apiKey = buf;
                    LRESULT sel = SendDlgItemMessageW(hwnd, IDC_SP_AI_STYLE, CB_GETCURSEL, 0, 0);
                    const wchar_t* styles[4] = {L"\u7B80\u6D01", L"\u6BD2\u820C", L"\u6E29\u67D4", L"\u5DE5\u4F5C\u72C2"};
                    const wchar_t* stylesEn[4] = {L"Concise", L"Snarky", L"Gentle", L"Workaholic"};
                    int si = (sel == CB_ERR) ? 0 : (int)sel;
                    if (si < 0 || si > 3) si = 0;
                    cfg.style = styles[si];
                    app->settings.aiStylePreset = si;
                    if (!writeAiBridgeConfig(cfg)) {
                        MessageBoxW(hwnd, spTrW(en, L"ai.json \u5199\u5165\u5931\u8D25\uFF0C\u8BF7\u68C0\u67E5 %APPDATA%\\Tama \u76EE\u5F55\u6743\u9650\u3002",
                                                L"Could not write ai.json. Check %APPDATA%\\Tama permissions."),
                                    spTrW(en, L"\u4FDD\u5B58\u5931\u8D25", L"Save failed"), MB_ICONWARNING | MB_OK);
                        return 0;
                    }
                    app->settings.saveToRegistry();
                    if (id == IDC_SP_AI_ONCE) {
                        app->physics.triggerSay(
                            spTrW(en, L"Asked the AI, one moment...", L"Asked the AI, one moment..."));
                        launchAiBridge(true);
                        hint(spTrW(en, L"\u5DF2\u8BF7\u6C42 AI\uFF0C\u7A0D\u7B49\u7247\u523B", L"Asked the AI, one moment"));
                    } else {
                        std::wstring path = spAiConfigPath();
                        hint(spTrW(en, L"\u5DF2\u4FDD\u5B58\u5230 ai.json \u5E76\u5E94\u7528", L"Saved to ai.json and applied"));
                        (void)path;
                    }
                    (void)stylesEn;
                    return 0;
                }
                case IDC_SP_AI_OPEN: {
                    std::wstring path = spAiConfigPath();
                    if (path.empty()) return 0;
                    ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    hint(spTrW(en, L"\u5DF2\u7528\u9ED8\u8BA4\u7A0B\u5E8F\u6253\u5F00 ai.json", L"Opened ai.json"));
                    return 0;
                }
                case IDC_SP_CLOSE:
                    DestroyWindow(hwnd);
                    return 0;
                default:
                    break;
            }
            break;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY: {
            SpSkin* sk = spSkin(hwnd);
            if (sk) {
                if (sk->fontBody)  DeleteObject(sk->fontBody);
                if (sk->fontTitle) DeleteObject(sk->fontTitle);
                if (sk->fontBig)   DeleteObject(sk->fontBig);
                if (sk->fontSmall) DeleteObject(sk->fontSmall);
                if (sk->brBg)      DeleteObject(sk->brBg);
                if (sk->brCard)    DeleteObject(sk->brCard);
                if (sk->brFill)    DeleteObject(sk->brFill);
                delete sk;
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            }
            if (app && app->settingsPanel == hwnd) app->settingsPanel = nullptr;
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}


void showDressingRoom(AppState& app) {
    if (app.dressingRoom) { refreshDressingRoom(app); ShowWindow(app.dressingRoom, SW_SHOWNORMAL); SetForegroundWindow(app.dressingRoom); return; }
    HINSTANCE inst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = dressingRoomProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;   // fully painted in WM_PAINT
        wc.lpszClassName = DRESSING_ROOM_CLASS;
        registered = RegisterClassExW(&wc) != 0;
    }
    HDC screen = GetDC(nullptr);
    app.dressingScale = GetDeviceCaps(screen, LOGPIXELSY) / 96.0f;
    ReleaseDC(nullptr, screen);
    float k = app.dressingScale;
    auto px = [&](float v) { return (int)std::lround(v * k); };
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, exStyle = WS_EX_TOPMOST | WS_EX_ACCEPTFILES;
    RECT rc = {0, 0, px(dressing::W), px(dressing::H)};
    AdjustWindowRectEx(&rc, style, FALSE, exStyle);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    HWND win = CreateWindowExW(exStyle, DRESSING_ROOM_CLASS, L"换装间", style,
        (work.left + work.right - w) / 2, (work.top + work.bottom - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
    if (!win) return;
    app.dressingRoom = win;
    allowDropsWhenElevated(win);
    DragAcceptFiles(win, TRUE);
    const Gdiplus::RectF& b = dressing::buttonRect;
    CreateWindowExW(0, L"BUTTON", L"选择文件…", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                    px(b.X), px(b.Y), px(b.Width), px(b.Height), win, (HMENU)(INT_PTR)IDC_DRESSING_CHOOSE, inst, nullptr);
    setDressingStatus(app, L"支持拖入多个文件；坏掉的文件会告诉你哪里不对。", 0);
    ShowWindow(win, SW_SHOWNORMAL);
    SetForegroundWindow(win);
}

void confirmDeleteSkin(AppState& app, const std::string& id) {
    const SkinSpec* s = app.skins.find(id);
    if (!s) return;
    std::wstring q = L"删除皮肤「" + utf8ToWide(s->name) + L"」？\n\n会从皮肤文件夹里删除这个文件，删除后需要重新导入。";
    if (MessageBoxW(app.menuOwnerHwnd, q.c_str(), L"Tama", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST | MB_SETFOREGROUND | MB_DEFBUTTON2) != IDYES) return;
    std::string removing = id;
    if (!app.skins.remove(removing)) {
        MessageBoxW(app.menuOwnerHwnd, (L"无法删除 " + SkinLibrary::dir() + L"\\" + utf8ToWide(removing) + L".kurocat").c_str(),
                    L"删除失败", MB_OK | MB_ICONWARNING | MB_TOPMOST);
        return;
    }
    if (app.settings.customSkin == removing) { app.settings.customSkin.clear(); app.settings.saveToRegistry(); }
    refreshDressingRoom(app);
}

void moveWindowRandomly(AppState& app);   // 漫步：随机移动窗口

void showContextMenu(AppState& app, POINT screenPt) {
    HMENU menu = CreatePopupMenu();
    HMENU appearanceMenu = CreatePopupMenu();   // 外观：键帽/键位图例/跑马灯/键盘配色/瞳色/数位板
    HMENU windowMenu = CreatePopupMenu();       // 窗口：显示隐藏 / 穿透 / 置顶 / 全屏自动隐藏
    HMENU systemMenu = CreatePopupMenu();       // 系统：自启 / 管理员 / OBS / 更新
    HMENU coatMenu = CreatePopupMenu();        // 皮肤：内置毛色 + 导入皮肤 + 工坊/文件夹
    HMENU remindersMenu = CreatePopupMenu();   // 提醒：休息 / 喝水 / 久坐 / 免打扰
    bool en = app.settings.isEnglish;
    auto tr = [&](const wchar_t* zh, const wchar_t* eng) -> const wchar_t* { return en ? eng : zh; };

    // Status & live stats header
    std::wstring statusStr = app.input.isRawInputRegistered
        ? tr(L"\u25CF \u786C\u4EF6\u7EA7\u5168\u72B6\u6001\u76D1\u542C\u4E2D (Raw Input \u6E38\u620F/\u6253\u5B57)",
             L"\u25CF Hardware Input Active (Raw Input)")
        : tr(L"\u26A0 Raw Input \u672A\u542F\u52A8", L"\u26A0 Raw Input Inactive");
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, statusStr.c_str());
    if (!app.isElevated && app.lastBlockedForegroundTime > 0.0 && nowSeconds() - app.lastBlockedForegroundTime < 600.0) {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0,
            tr(L"\u26A0 \u521A\u624D\u7684\u5E94\u7528\uFF08\u5982 WPS / \u6E38\u620F\uFF09\u4EE5\u7BA1\u7406\u5458\u6743\u9650\u8FD0\u884C\uFF0C\u952E\u76D8\u88AB Windows \u62E6\u622A\u4E86",
               L"\u26A0 Foreground admin app (e.g. WPS / game) blocked keyboard input"));
    }

    std::wstring stats = en
        ? (L"Today " + std::to_wstring(app.input.totalKeystrokesToday)
            + L"  \u00B7  KPM " + std::to_wstring(app.input.currentKPM())
            + L"  \u00B7  Pets " + std::to_wstring(app.physics.totalPetSessions))
        : (L"\u4ECA\u65E5\u51FB\u952E " + std::to_wstring(app.input.totalKeystrokesToday)
            + L"  \u00B7  KPM " + std::to_wstring(app.input.currentKPM())
            + L"  \u00B7  \u6478\u732B " + std::to_wstring(app.physics.totalPetSessions) + L" \u6B21");
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, stats.c_str());

    AppendMenuW(windowMenu, MF_STRING, CMD_TOGGLE_VISIBLE, app.isVisible ? tr(L"\u9690\u85CF\u684C\u5BA0", L"Hide Pet") : tr(L"\u663E\u793A\u684C\u5BA0", L"Show Pet"));
    AppendMenuW(windowMenu, MF_STRING | (app.settings.fullClickThrough ? MF_CHECKED : 0), CMD_TOGGLE_CLICKTHROUGH,
        tr(L"\u5B8C\u5168\u9F20\u6807\u7A7F\u900F (Ctrl+Alt+Shift+P / \u6309\u4F4FAlt\u53EF\u53F3\u952E)",
           L"Full Click-Through (Ctrl+Alt+Shift+P / Hold Alt)"));
    AppendMenuW(windowMenu, MF_STRING | (app.settings.alwaysOnTop ? MF_CHECKED : 0), CMD_TOGGLE_TOPMOST, tr(L"\u7A97\u53E3\u7F6E\u9876\u663E\u793A", L"Always On Top"));
    AppendMenuW(windowMenu, MF_STRING | (app.settings.autoHideFullscreen ? MF_CHECKED : 0), CMD_TOGGLE_AUTOHIDE_FS,
        tr(L"\u5168\u5C4F\u5E94\u7528\u65F6\u81EA\u52A8\u9690\u85CF\uFF08PPT / \u89C6\u9891 / \u6E38\u620F\uFF09",
           L"Auto-Hide in Fullscreen Apps (PPT / Video / Games)"));
    AppendMenuW(systemMenu, MF_STRING | (isAutoStartEnabled() ? MF_CHECKED : 0), CMD_TOGGLE_AUTOSTART, tr(L"\u5F00\u673A\u81EA\u52A8\u542F\u52A8", L"Launch at Startup"));
    if (app.isElevated) {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0,
            tr(L"\u2713 \u5DF2\u4EE5\u7BA1\u7406\u5458\u8EAB\u4EFD\u8FD0\u884C\uFF08WPS / \u7BA1\u7406\u5458\u6743\u9650\u6E38\u620F\u7684\u952E\u76D8\u90FD\u80FD\u76D1\u542C\uFF09",
               L"\u2713 Running as Administrator (captures keys in WPS / admin games)"));
    } else {
        AppendMenuW(systemMenu, MF_STRING, CMD_RELAUNCH_ADMIN,
            tr(L"\u4EE5\u7BA1\u7406\u5458\u8EAB\u4EFD\u91CD\u65B0\u542F\u52A8\uFF08WPS / \u6E38\u620F\u91CC\u952E\u76D8\u6CA1\u53CD\u5E94\u65F6\u70B9\u8FD9\u91CC\uFF09",
               L"Restart as Administrator (fix no keyboard input in WPS / games)"));
    }
    AppendMenuW(systemMenu, MF_STRING | (app.settings.runAsAdmin ? MF_CHECKED : 0), CMD_TOGGLE_RUN_AS_ADMIN, tr(L"\u6BCF\u6B21\u542F\u52A8\u90FD\u4EE5\u7BA1\u7406\u5458\u8EAB\u4EFD\u8FD0\u884C", L"Always Run as Administrator"));

    AppendMenuW(appearanceMenu, MF_STRING | (app.settings.showKeyBadges ? MF_CHECKED : 0), CMD_TOGGLE_BADGES, tr(L"\u663E\u793A\u6309\u952E\u6C14\u6CE1 ([S] [W] [\u21E7])", L"Show Key & Click Badges"));
    AppendMenuW(appearanceMenu, MF_STRING | (app.settings.soundEnabled ? MF_CHECKED : 0), CMD_TOGGLE_SOUND, tr(L"\u8F7B\u97F3\u6548\uFF08\u6309\u952E\u300C\u54D2\u300D/ \u547C\u565C\uFF09", L"Soft sounds (key click / purr)"));
    AppendMenuW(appearanceMenu, MF_STRING | (app.settings.showKeyLegends ? MF_CHECKED : 0), CMD_TOGGLE_KEY_LEGENDS, tr(L"\u663E\u793A\u952E\u76D8\u5B57\u7B26", L"Show Keycap Legends"));
    AppendMenuW(appearanceMenu, MF_STRING | (app.settings.keyboardMarquee ? MF_CHECKED : 0), CMD_TOGGLE_MARQUEE, tr(L"\u952E\u76D8\u8DD1\u9A6C\u706F\u6D41\u5149", L"Keyboard RGB Marquee"));

    // OBS Live Capture Mode submenu
    HMENU obsMenu = CreatePopupMenu();
    AppendMenuW(obsMenu, MF_STRING | (app.settings.obsCaptureMode == 0 ? MF_CHECKED : 0), CMD_OBS_OFF, tr(L"\u5173\u95ED\uFF08\u6B63\u5E38\u684C\u9762\u60AC\u6D6E\uFF09", L"Off (Normal Overlay)"));
    AppendMenuW(obsMenu, MF_STRING | (app.settings.obsCaptureMode == 1 ? MF_CHECKED : 0), CMD_OBS_TRANSPARENT, tr(L"OBS \u900F\u660E\u7A97\u53E3\u6355\u83B7", L"OBS Transparent Window Capture"));
    AppendMenuW(obsMenu, MF_STRING | (app.settings.obsCaptureMode == 2 ? MF_CHECKED : 0), CMD_OBS_GREENSCREEN, tr(L"OBS \u7EFF\u5E55\u6A21\u5F0F (#00FF00)", L"OBS Green Screen (#00FF00)"));
    AppendMenuW(obsMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(obsMenu, MF_STRING | (app.settings.obsHideDesktop ? MF_CHECKED : 0) | (app.settings.obsCaptureMode == 0 ? MF_GRAYED : 0),
        CMD_TOGGLE_OBS_HIDE, tr(L"\u540E\u53F0\u6355\u83B7\uFF08\u9690\u85CF\u684C\u9762\u5C0F\u732B\uFF0COBS\u4ECD\u6B63\u5E38\u6355\u83B7\uFF09", L"Background Capture (Hide on Desktop)"));
    AppendMenuW(systemMenu, MF_POPUP, (UINT_PTR)obsMenu, tr(L"\U0001F4FA \u76F4\u64AD\u6355\u83B7\u6A21\u5F0F (OBS)", L"\U0001F4FA OBS Live Capture Mode"));

    // Interactive resize & flip mode (replaces static scale submenu; also triggered by double-clicking cat)
    AppendMenuW(appearanceMenu, MF_STRING | (app.settings.isEditMode ? MF_CHECKED : 0), CMD_TOGGLE_EDIT,
        app.settings.isEditMode
            ? tr(L"\u2713 \u5B8C\u6210\u8C03\u6574\u5927\u5C0F\u4E0E\u65B9\u5411", L"\u2713 Finish Resize & Flip")
            : tr(L"\u8C03\u6574\u5927\u5C0F\u4E0E\u65B9\u5411 (\u53CC\u51FB\u5C0F\u732B)", L"Resize & Flip (Double-Click Cat)"));

    // Cat Coat Skin submenu
    // 内置毛色勾选：仅在没有自定义皮肤时按 coatTheme 判定
    auto coatCheck = [&](CatCoatTheme t) -> UINT {
        return (app.settings.customSkin.empty() && app.settings.coatTheme == t) ? MF_CHECKED : 0;
    };
    AppendMenuW(coatMenu, MF_STRING | coatCheck(CatCoatTheme::ClassicBlack), CMD_COAT_BLACK, tr(L"\u7ECF\u5178\u5C0F\u9ED1\u732B (\u539F\u7248)", L"Classic Black Cat"));
    AppendMenuW(coatMenu, MF_STRING | coatCheck(CatCoatTheme::Siamese), CMD_COAT_SIAMESE, tr(L"\u6316\u7164\u66B9\u7F57\u732B", L"Siamese Cat"));
    AppendMenuW(coatMenu, MF_STRING | coatCheck(CatCoatTheme::Shorthair), CMD_COAT_SHORTHAIR, tr(L"\u7F8E\u77ED\uFF08\u94F6\u864E\u6591\u52A0\u767D\uFF09", L"Silver Tabby Shorthair"));
    AppendMenuW(coatMenu, MF_STRING | coatCheck(CatCoatTheme::OrangeWhite), CMD_COAT_ORANGE_WHITE, tr(L"\u6A58\u767D\u732B", L"Orange & White Cat"));
    AppendMenuW(coatMenu, MF_STRING | coatCheck(CatCoatTheme::Dazed), CMD_COAT_DAZED, tr(L"\u5446\u732B", L"Dazed Cat"));
    AppendMenuW(coatMenu, MF_STRING | coatCheck(CatCoatTheme::Tabby), CMD_COAT_TABBY, tr(L"\u72F8\u82B1\u732B", L"Tabby Cat"));
    size_t listed = std::min<size_t>(app.skins.skins.size(), CMD_SKIN_RANGE);
    if (listed) AppendMenuW(coatMenu, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < listed; ++i) {
        const SkinSpec& s = app.skins.skins[i];
        AppendMenuW(coatMenu, MF_STRING | (app.settings.customSkin == s.id ? MF_CHECKED : 0), CMD_SKIN_SELECT_BASE + (UINT)i, utf8ToWide(s.name).c_str());
    }
    AppendMenuW(coatMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(coatMenu, MF_STRING, CMD_IMPORT_SKIN, tr(L"\u5BFC\u5165\u76AE\u80A4\u2026", L"Import Skin..."));
    AppendMenuW(coatMenu, MF_STRING, CMD_OPEN_WORKSHOP, tr(L"\u6253\u5F00\u76AE\u80A4\u5DE5\u574A\uFF08\u5236\u4F5C\u76AE\u80A4\uFF09\u2026", L"Open Skin Workshop..."));
    AppendMenuW(coatMenu, MF_STRING, CMD_OPEN_SKINS_DIR, tr(L"\u6253\u5F00\u76AE\u80A4\u6587\u4EF6\u5939\uFF08\u5907\u4EFD\uFF09", L"Open Skins Folder (Backup)"));
    if (listed) {
        HMENU deleteMenu = CreatePopupMenu();
        for (size_t i = 0; i < listed; ++i) AppendMenuW(deleteMenu, MF_STRING, CMD_SKIN_DELETE_BASE + (UINT)i, utf8ToWide(app.skins.skins[i].name).c_str());
        AppendMenuW(coatMenu, MF_POPUP, (UINT_PTR)deleteMenu, tr(L"\u5220\u9664\u76AE\u80A4", L"Delete Skin"));
    }
    {
        bool en = app.settings.isEnglish;
        auto tr2 = [&](const wchar_t* zh, const wchar_t* eng) -> const wchar_t* { return en ? eng : zh; };
        AppendMenuW(remindersMenu, MF_STRING | (app.settings.remindRestEnabled ? MF_CHECKED : 0), CMD_REMIND_REST_TOGGLE,
                    tr2(L"\u4F11\u606F\u63D0\u9192\uFF08\u957F\u65F6\u95F4\u6253\u5B57\uFF09", L"Rest reminder (long typing)"));
        HMENU restInt = CreatePopupMenu();
        AppendMenuW(restInt, MF_STRING | (app.settings.remindRestMinutes == 25 ? MF_CHECKED : 0), CMD_REMIND_REST_25, L"25 \u5206\u949F");
        AppendMenuW(restInt, MF_STRING | (app.settings.remindRestMinutes == 45 ? MF_CHECKED : 0), CMD_REMIND_REST_45, L"45 \u5206\u949F");
        AppendMenuW(restInt, MF_STRING | (app.settings.remindRestMinutes == 60 ? MF_CHECKED : 0), CMD_REMIND_REST_60, L"60 \u5206\u949F");
        AppendMenuW(restInt, MF_STRING | (app.settings.remindRestMinutes == 90 ? MF_CHECKED : 0), CMD_REMIND_REST_90, L"90 \u5206\u949F");
        AppendMenuW(remindersMenu, MF_POPUP, (UINT_PTR)restInt, tr2(L"\u4F11\u606F\u95F4\u9694", L"Rest interval"));
        AppendMenuW(remindersMenu, MF_STRING | (app.settings.remindWaterEnabled ? MF_CHECKED : 0), CMD_REMIND_WATER_TOGGLE,
                    tr2(L"\u559D\u6C34\u63D0\u9192", L"Water reminder"));
        HMENU waterInt = CreatePopupMenu();
        AppendMenuW(waterInt, MF_STRING | (app.settings.remindWaterMinutes == 30 ? MF_CHECKED : 0), CMD_REMIND_WATER_30, L"30 \u5206\u949F");
        AppendMenuW(waterInt, MF_STRING | (app.settings.remindWaterMinutes == 60 ? MF_CHECKED : 0), CMD_REMIND_WATER_60, L"60 \u5206\u949F");
        AppendMenuW(waterInt, MF_STRING | (app.settings.remindWaterMinutes == 90 ? MF_CHECKED : 0), CMD_REMIND_WATER_90, L"90 \u5206\u949F");
        AppendMenuW(remindersMenu, MF_POPUP, (UINT_PTR)waterInt, tr2(L"\u559D\u6C34\u95F4\u9694", L"Water interval"));
        AppendMenuW(remindersMenu, MF_STRING | (app.settings.remindSitEnabled ? MF_CHECKED : 0), CMD_REMIND_SIT_TOGGLE,
                    tr2(L"\u4E45\u5750\u63D0\u9192", L"Sit reminder"));
        AppendMenuW(remindersMenu, MF_SEPARATOR, 0, nullptr);
        bool inDnd = app.remind.inDnd(nowSeconds());
        AppendMenuW(remindersMenu, MF_STRING | (inDnd ? MF_CHECKED : 0), CMD_REMIND_DND,
                    tr2(L"\u514D\u6253\u6270 1 \u5C0F\u65F6", L"Do not disturb 1h"));
        AppendMenuW(remindersMenu, MF_STRING, CMD_REMIND_TEST, tr2(L"\u7ACB\u5373\u6D4B\u8BD5\u63D0\u9192", L"Test reminder now"));
        AppendMenuW(remindersMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(remindersMenu, MF_STRING, CMD_FEED_TREAT, tr2(L"\u5582\u5C0F\u9C7C\u5E72", L"Feed a treat"));
        AppendMenuW(remindersMenu, MF_STRING, CMD_FEED_KIBBLE, tr2(L"\u5582\u4E00\u888B\u732B\u7CAE", L"Feed a bag of kibble"));
        AppendMenuW(remindersMenu, MF_STRING, CMD_LIFE_STATUS, tr2(L"\u770B\u770B\u5B83\u73B0\u5728\u600E\u4E48\u6837", L"Check its status"));
        AppendMenuW(remindersMenu, MF_STRING | (app.settings.lifeTalkEnabled ? MF_CHECKED : 0), CMD_LIFE_TALK_TOGGLE, tr2(L"\u81EA\u5DF1\u627E\u8BDD\u8BF4", L"Chat on its own"));
        AppendMenuW(remindersMenu, MF_STRING | (app.settings.weatherSenseEnabled ? MF_CHECKED : 0), CMD_LIFE_WEATHER_TOGGLE, tr2(L"\u5929\u6C14\u611F\u77E5", L"Weather sensing"));
        AppendMenuW(remindersMenu, MF_STRING | (app.settings.wanderEnabled ? MF_CHECKED : 0), CMD_TOGGLE_WANDER, tr2(L"\u95F2\u65F6\u81EA\u5DF1\u6E9C\u8FBE", L"Wander when idle"));
        AppendMenuW(remindersMenu, MF_STRING, CMD_WANDER_NOW, tr2(L"\u8BA9\u5B83\u901B\u901B", L"Wander somewhere"));
    }
    // ---- 气泡对话 & AI 桥（可设计入口）----
    HMENU bubbleMenu = CreatePopupMenu();
    AppendMenuW(bubbleMenu, MF_STRING | (app.settings.bubbleEnabled ? MF_CHECKED : 0),
                CMD_BUBBLE_TOGGLE, tr(L"\u542F\u7528\u5BF9\u8BDD\u6C14\u6CE1", L"Enable chat bubbles"));
    HMENU bubbleStyleMenu = CreatePopupMenu();
    AppendMenuW(bubbleStyleMenu, MF_STRING | (app.settings.bubbleStyleMode == 0 ? MF_CHECKED : 0),
                CMD_BUBBLE_STYLE_0, tr(L"\u5361\u7247\uFF08\u9ED8\u8BA4\uFF09", L"Card (default)"));
    AppendMenuW(bubbleStyleMenu, MF_STRING | (app.settings.bubbleStyleMode == 1 ? MF_CHECKED : 0),
                CMD_BUBBLE_STYLE_1, tr(L"\u6781\u7B80\uFF08\u53EA\u7559\u5B57\uFF09", L"Minimal"));
    AppendMenuW(bubbleStyleMenu, MF_STRING | (app.settings.bubbleStyleMode == 2 ? MF_CHECKED : 0),
                CMD_BUBBLE_STYLE_2, tr(L"\u6697\u8272", L"Dark"));
    AppendMenuW(bubbleMenu, MF_POPUP, (UINT_PTR)bubbleStyleMenu, tr(L"\u6C14\u6CE1\u6837\u5F0F", L"Bubble style"));
    HMENU bubbleFontMenu = CreatePopupMenu();
    AppendMenuW(bubbleFontMenu, MF_STRING | (app.settings.bubbleFontSizeMode == 0 ? MF_CHECKED : 0),
                CMD_BUBBLE_FONT_S, tr(L"\u5C0F", L"Small"));
    AppendMenuW(bubbleFontMenu, MF_STRING | (app.settings.bubbleFontSizeMode == 1 ? MF_CHECKED : 0),
                CMD_BUBBLE_FONT_M, tr(L"\u4E2D\uFF08\u9ED8\u8BA4\uFF09", L"Medium"));
    AppendMenuW(bubbleFontMenu, MF_STRING | (app.settings.bubbleFontSizeMode == 2 ? MF_CHECKED : 0),
                CMD_BUBBLE_FONT_L, tr(L"\u5927", L"Large"));
    AppendMenuW(bubbleMenu, MF_POPUP, (UINT_PTR)bubbleFontMenu, tr(L"\u5B57\u53F7", L"Font size"));
    HMENU bubbleHoldMenu = CreatePopupMenu();
    AppendMenuW(bubbleHoldMenu, MF_STRING | (app.settings.bubbleHoldMode == 0 ? MF_CHECKED : 0),
                CMD_BUBBLE_HOLD_S, tr(L"\u77ED", L"Short"));
    AppendMenuW(bubbleHoldMenu, MF_STRING | (app.settings.bubbleHoldMode == 1 ? MF_CHECKED : 0),
                CMD_BUBBLE_HOLD_N, tr(L"\u6807\u51C6\uFF08\u9ED8\u8BA4\uFF09", L"Normal"));
    AppendMenuW(bubbleHoldMenu, MF_STRING | (app.settings.bubbleHoldMode == 2 ? MF_CHECKED : 0),
                CMD_BUBBLE_HOLD_L, tr(L"\u957F", L"Long"));
    AppendMenuW(bubbleMenu, MF_POPUP, (UINT_PTR)bubbleHoldMenu, tr(L"\u505C\u7559\u65F6\u957F", L"Hold time"));
    AppendMenuW(bubbleMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(bubbleMenu, MF_STRING | (app.settings.bubbleShowStatus ? MF_CHECKED : 0),
                CMD_BUBBLE_STATUS_TOGGLE, tr(L"\u72B6\u6001\u53D8\u5316\u65F6\u5F39\u6C14\u6CE1", L"Bubble on state change"));
    AppendMenuW(bubbleMenu, MF_STRING | (app.settings.bubbleShowDetail ? MF_CHECKED : 0),
                CMD_BUBBLE_DETAIL_TOGGLE, tr(L"\u5E26\u5DE5\u5177 / \u6587\u4EF6\u540D", L"Show tool / file detail"));
    AppendMenuW(bubbleMenu, MF_STRING | (app.settings.bubbleShowKeys ? MF_CHECKED : 0),
                CMD_BUBBLE_KEYS_TOGGLE, tr(L"\u6309\u952E / \u6478\u732B\u788E\u788E\u5FF5", L"Key & petting chatter"));
    AppendMenuW(bubbleMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(bubbleMenu, MF_STRING, CMD_BUBBLE_TEST_SAY, tr(L"\u5F39\u4E00\u6761\u770B\u770B", L"Preview bubble"));
    AppendMenuW(bubbleMenu, MF_STRING | (app.settings.aiBridgeEnabled ? MF_CHECKED : 0),
                CMD_AI_BRIDGE_TOGGLE, tr(L"\u968F\u542F\u52A8\u8FD0\u884C AI \u6865", L"Auto-run AI bridge"));
    AppendMenuW(bubbleMenu, MF_STRING, CMD_AI_ONCE, tr(L"\u8BA9 AI \u73B0\u5728\u8BF4\u4E00\u53E5", L"Ask AI now"));
    AppendMenuW(bubbleMenu, MF_STRING, CMD_AI_OPEN_CONFIG, tr(L"\u6253\u5F00 ai.json", L"Open ai.json"));
    AppendMenuW(bubbleMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(bubbleMenu, MF_STRING, CMD_OPEN_SETTINGS_PANEL, tr(L"\u2699 \u8BBE\u7F6E\u9762\u677F\u2026", L"\u2699 Settings panel\u2026"));
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)bubbleMenu, tr(L"\U0001F4AC \u6C14\u6CE1\u4E0E AI", L"\U0001F4AC Bubble & AI"));

    AppendMenuW(menu, MF_POPUP, (UINT_PTR)coatMenu, tr(L"\u732B\u54AA\u76AE\u80A4", L"Cat Skin"));
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)appearanceMenu, tr(L"\U0001F3A8 \u5916\u89C2", L"\U0001F3A8 Appearance"));
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)windowMenu, tr(L"\U0001F5A5 \u7A97\u53E3", L"\U0001F5A5 Window"));
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)systemMenu, tr(L"\u2699 \u7CFB\u7EDF", L"\u2699 System"));
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)remindersMenu, tr(L"\u23F0 \u63D0\u9192", L"\u23F0 Reminders"));

    // Keyboard Theme submenu
    HMENU kbMenu = CreatePopupMenu();
    AppendMenuW(kbMenu, MF_STRING | (app.settings.keyboardTheme == KeyboardTheme::ClassicMilk ? MF_CHECKED : 0), CMD_KB_MILK, tr(L"\u7ECF\u5178\u5976\u767D\u6696\u9EC4 (\u539F\u7248)", L"Classic Milk White"));
    AppendMenuW(kbMenu, MF_STRING | (app.settings.keyboardTheme == KeyboardTheme::MidnightHacker ? MF_CHECKED : 0), CMD_KB_HACKER, tr(L"\u6697\u591C\u6781\u5BA2\u9ED1", L"Midnight Hacker Black"));
    AppendMenuW(kbMenu, MF_STRING | (app.settings.keyboardTheme == KeyboardTheme::RetroCream ? MF_CHECKED : 0), CMD_KB_RETRO, tr(L"\u590D\u53E4\u5976\u6CB9\u7070", L"Retro Cream Gray"));
    AppendMenuW(appearanceMenu, MF_POPUP, (UINT_PTR)kbMenu, tr(L"\u952E\u76D8\u914D\u8272", L"Keyboard Theme"));

    // Eye Color submenu
    HMENU eyeMenu = CreatePopupMenu();
    AppendMenuW(eyeMenu, MF_STRING | (app.settings.eyeTheme == EyeColorTheme::NeonChartreuse ? MF_CHECKED : 0), CMD_EYE_LIME, tr(L"\u7ECF\u5178\u8367\u5149\u9EC4\u7EFF (\u539F\u7248)", L"Neon Chartreuse"));
    AppendMenuW(eyeMenu, MF_STRING | (app.settings.eyeTheme == EyeColorTheme::SiameseBlue ? MF_CHECKED : 0), CMD_EYE_BLUE, tr(L"\u66B9\u7F57\u5B9D\u77F3\u84DD", L"Siamese Ice Blue"));
    AppendMenuW(eyeMenu, MF_STRING | (app.settings.eyeTheme == EyeColorTheme::WarmAmber ? MF_CHECKED : 0), CMD_EYE_AMBER, tr(L"\u7425\u73C0\u91D1\u77B3", L"Warm Amber"));
    AppendMenuW(eyeMenu, MF_STRING | (app.settings.eyeTheme == EyeColorTheme::IceCyan ? MF_CHECKED : 0), CMD_EYE_CYAN, tr(L"\u51B0\u6676\u6D45\u84DD", L"Ice Cyan"));
    AppendMenuW(eyeMenu, MF_STRING | (app.settings.eyeTheme == EyeColorTheme::SoftAmber ? MF_CHECKED : 0), CMD_EYE_SOFT_AMBER, tr(L"\u67D4\u548C\u7425\u73C0", L"Soft Amber"));
    AppendMenuW(eyeMenu, MF_STRING | (app.settings.eyeTheme == EyeColorTheme::ReferenceHazel ? MF_CHECKED : 0), CMD_EYE_REFERENCE_HAZEL, tr(L"\u6DE1\u91D1\u9752\u7EFF", L"Golden Hazel"));
    AppendMenuW(eyeMenu, MF_STRING | (app.settings.eyeTheme == EyeColorTheme::OliveGold ? MF_CHECKED : 0), CMD_EYE_OLIVE_GOLD, tr(L"\u6A44\u6984\u91D1", L"Olive Gold"));
    AppendMenuW(appearanceMenu, MF_POPUP, (UINT_PTR)eyeMenu, tr(L"\u77B3\u8272\u5207\u6362", L"Eye Color"));

    // Drawing Tablet & Stylus submenu
    HMENU tabMenu = CreatePopupMenu();
    AppendMenuW(tabMenu, MF_STRING | (app.settings.tabletMode == 0 ? MF_CHECKED : 0), CMD_TABLET_AUTO, tr(L"\u81EA\u52A8\u68C0\u6D4B\uFF08\u8FDE\u63A5\u6570\u4F4D\u677F\u65F6\u81EA\u52A8\u5207\u6362\uFF09", L"Auto-Detect (Switch When Connected)"));
    AppendMenuW(tabMenu, MF_STRING | (app.settings.tabletMode == 1 ? MF_CHECKED : 0), CMD_TABLET_ON,   tr(L"\u59CB\u7EC8\u663E\u793A\u6570\u4F4D\u677F\u4E0E\u89E6\u63A7\u7B14", L"Always Show Tablet & Stylus"));
    AppendMenuW(tabMenu, MF_STRING | (app.settings.tabletMode == 2 ? MF_CHECKED : 0), CMD_TABLET_OFF,  tr(L"\u59CB\u7EC8\u663E\u793A\u9F20\u6807", L"Always Show Mouse"));
    AppendMenuW(appearanceMenu, MF_POPUP, (UINT_PTR)tabMenu, tr(L"\U0001F3A8 \u6570\u4F4D\u677F\u4E0E\u89E6\u63A7\u7B14", L"\U0001F3A8 Drawing Tablet & Stylus"));

    // Language submenu
    HMENU langMenu = CreatePopupMenu();
    AppendMenuW(langMenu, MF_STRING | (!app.settings.isEnglish ? MF_CHECKED : 0), CMD_LANG_ZH, L"\u7B80\u4F53\u4E2D\u6587");
    AppendMenuW(langMenu, MF_STRING | (app.settings.isEnglish ? MF_CHECKED : 0), CMD_LANG_EN, L"English");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)langMenu, L"\U0001F310 \u8BED\u8A00 / Language");

    if (!app.availableUpdateVersion.empty()) {
        std::wstring upTxt = app.isUpdating
            ? (std::wstring(tr(L"\u23F3 \u6B63\u5728\u4E0B\u8F7D\u66F4\u65B0 ", L"\u23F3 Downloading update ")) + app.availableUpdateVersion + L"...")
            : (std::wstring(tr(L"\U0001F195 \u53D1\u73B0\u65B0\u7248\u672C ", L"\U0001F195 Update Available ")) + app.availableUpdateVersion);
        AppendMenuW(systemMenu, MF_STRING | (app.isUpdating ? MF_GRAYED : 0), CMD_OPEN_UPDATE, upTxt.c_str());
    } else {
        std::wstring chkTxt = std::wstring(tr(L"\u68C0\u67E5\u66F4\u65B0 (\u5F53\u524D v", L"Check for Updates (v")) + APP_VERSION + L")";
        AppendMenuW(systemMenu, MF_STRING, CMD_CHECK_UPDATE, chkTxt.c_str());
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_QUIT, tr(L"\u9000\u51FA Tama", L"Quit Tama"));

    HWND menuOwner = app.menuOwnerHwnd ? app.menuOwnerHwnd : app.hwnd;
    SetForegroundWindow(menuOwner);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screenPt.x, screenPt.y, 0, menuOwner, nullptr);
    PostMessageW(menuOwner, WM_NULL, 0, 0);
    DestroyMenu(menu);

    switch (cmd) {
        case CMD_TOGGLE_VISIBLE:
            app.isVisible = !app.isVisible;
            app.hiddenByFullscreen = false;
            ShowWindow(app.hwnd, app.isVisible ? SW_SHOWNOACTIVATE : SW_HIDE);
            break;
        case CMD_TOGGLE_CLICKTHROUGH:
            app.settings.fullClickThrough = !app.settings.fullClickThrough;
            app.settings.saveToRegistry();
            if (app.settings.fullClickThrough) {
                showTrayBalloon(app,
                    L"Tama \u5DF2\u5F00\u542F\u5B8C\u5168\u9F20\u6807\u7A7F\u900F",
                    L"\u53D6\u6D88\u65B9\u5F0F\uFF1A\u6309 Ctrl+Alt+Shift+P\uFF0C\u6216\u6309\u4F4F Alt \u952E\u53F3\u952E\u5C0F\u732B\uFF0C\u6216\u70B9\u53F3\u4E0B\u89D2\u6258\u76D8\u5C0F\u732B\u56FE\u6807\uFF0C\u6216\u518D\u6B21\u53CC\u51FB Tama.exe");
            }
            break;
        case CMD_TOGGLE_TOPMOST:
            app.settings.alwaysOnTop = !app.settings.alwaysOnTop;
            applyWindowScaleAndPosition(app, false);
            break;
        case CMD_TOGGLE_AUTOHIDE_FS:
            app.settings.autoHideFullscreen = !app.settings.autoHideFullscreen;
            app.settings.saveToRegistry();
            if (!app.settings.autoHideFullscreen && app.hiddenByFullscreen) {
                app.hiddenByFullscreen = false;
                if (app.isVisible) {
                    ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
                    assertTopmost(app);
                }
            }
            app.nextHousekeepingTime = 0.0;
            break;
        case CMD_TOGGLE_AUTOSTART:
            setAutoStartEnabled(!isAutoStartEnabled());
            break;
        case CMD_OPEN_SETTINGS_PANEL:
            showSettingsPanel(app);
            break;
        case CMD_BUBBLE_TOGGLE:
            app.settings.bubbleEnabled = !app.settings.bubbleEnabled;
            app.settings.saveToRegistry();
            app.physics.applyBubbleSettings(app.settings);
            showTrayBalloon(app, L"Tama \u6C14\u6CE1",
                            app.settings.bubbleEnabled ? L"\u5DF2\u5F00\u542F\u5BF9\u8BDD\u6C14\u6CE1"
                                                       : L"\u5DF2\u5173\u95ED\u5BF9\u8BDD\u6C14\u6CE1");
            break;
        case CMD_BUBBLE_STYLE_0:
        case CMD_BUBBLE_STYLE_1:
        case CMD_BUBBLE_STYLE_2:
            app.settings.bubbleStyleMode = (cmd == CMD_BUBBLE_STYLE_0) ? 0
                                         : (cmd == CMD_BUBBLE_STYLE_1 ? 1 : 2);
            app.settings.saveToRegistry();
            app.physics.applyBubbleSettings(app.settings);
            break;
        case CMD_BUBBLE_FONT_S:
        case CMD_BUBBLE_FONT_M:
        case CMD_BUBBLE_FONT_L:
            app.settings.bubbleFontSizeMode = (cmd == CMD_BUBBLE_FONT_S) ? 0
                                            : (cmd == CMD_BUBBLE_FONT_M ? 1 : 2);
            app.settings.saveToRegistry();
            app.physics.applyBubbleSettings(app.settings);
            break;
        case CMD_BUBBLE_HOLD_S:
        case CMD_BUBBLE_HOLD_N:
        case CMD_BUBBLE_HOLD_L:
            app.settings.bubbleHoldMode = (cmd == CMD_BUBBLE_HOLD_S) ? 0
                                        : (cmd == CMD_BUBBLE_HOLD_N ? 1 : 2);
            app.settings.saveToRegistry();
            app.physics.applyBubbleSettings(app.settings);
            break;
        case CMD_BUBBLE_STATUS_TOGGLE:
            app.settings.bubbleShowStatus = !app.settings.bubbleShowStatus;
            app.settings.saveToRegistry();
            app.physics.applyBubbleSettings(app.settings);
            break;
        case CMD_BUBBLE_DETAIL_TOGGLE:
            app.settings.bubbleShowDetail = !app.settings.bubbleShowDetail;
            app.settings.saveToRegistry();
            app.physics.applyBubbleSettings(app.settings);
            break;
        case CMD_BUBBLE_KEYS_TOGGLE:
            app.settings.bubbleShowKeys = !app.settings.bubbleShowKeys;
            app.settings.saveToRegistry();
            app.physics.applyBubbleSettings(app.settings);
            break;
        case CMD_BUBBLE_TEST_SAY:
            app.physics.applyBubbleSettings(app.settings);
            app.physics.triggerSay(
                app.settings.isEnglish
                    ? L"Bubble preview: a longer sentence to check auto line wrapping and hold time."
                    : L"\u6C14\u6CE1\u9884\u89C8\uFF1A\u8FD9\u662F\u4E00\u6761\u6BD4\u8F83\u957F\u7684\u6D4B\u8BD5\u53E5\u5B50\uFF0C\u770B\u770B\u81EA\u52A8\u6362\u884C\u548C\u505C\u7559\u65F6\u95F4\u662F\u4E0D\u662F\u5408\u9002\u3002");
            break;
        case CMD_AI_BRIDGE_TOGGLE:
            app.settings.aiBridgeEnabled = !app.settings.aiBridgeEnabled;
            app.settings.saveToRegistry();
            if (app.settings.aiBridgeEnabled) launchAiBridge(false);
            break;
        case CMD_AI_ONCE:
            launchAiBridge(true);
            break;
        case CMD_AI_OPEN_CONFIG: {
            std::wstring aiPath = spAiConfigPath();
            if (!aiPath.empty()) {
                if (GetFileAttributesW(aiPath.c_str()) == INVALID_FILE_ATTRIBUTES) writeAiBridgeConfig(readAiBridgeConfig());
                ShellExecuteW(nullptr, L"open", aiPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            break;
        }
        case CMD_TOGGLE_BADGES:
            app.settings.showKeyBadges = !app.settings.showKeyBadges;
            app.settings.saveToRegistry();
            break;
        case CMD_TOGGLE_MOUSE_BADGES:
            app.settings.showMouseBadges = !app.settings.showMouseBadges;
            app.settings.saveToRegistry();
            break;
        case CMD_TOGGLE_KEY_LEGENDS:
            app.settings.showKeyLegends = !app.settings.showKeyLegends;
            app.settings.saveToRegistry();
            break;
        case CMD_TOGGLE_FOOT:
            app.settings.footEasterEgg = !app.settings.footEasterEgg;
            app.settings.saveToRegistry();
            break;
        case CMD_TOGGLE_TAIL:
            app.settings.tailEasterEgg = !app.settings.tailEasterEgg;
            app.settings.saveToRegistry();
            break;
        case CMD_TOGGLE_MARQUEE:
            app.settings.keyboardMarquee = !app.settings.keyboardMarquee;
            app.settings.saveToRegistry();
            break;
        case CMD_TOGGLE_PET:
            app.settings.petInteraction = !app.settings.petInteraction;
            app.settings.saveToRegistry();
            break;
        case CMD_OBS_OFF:
            app.settings.obsCaptureMode = 0;
            app.settings.obsHideDesktop = false;
            app.settings.saveToRegistry();
            applyOBSMode(app);
            break;
        case CMD_OBS_TRANSPARENT:
            app.settings.obsCaptureMode = 1;
            app.settings.saveToRegistry();
            applyOBSMode(app);
            break;
        case CMD_OBS_GREENSCREEN:
            app.settings.obsCaptureMode = 2;
            app.settings.saveToRegistry();
            applyOBSMode(app);
            break;
        case CMD_TOGGLE_OBS_HIDE:
            app.settings.obsHideDesktop = !app.settings.obsHideDesktop;
            app.settings.saveToRegistry();
            applyOBSMode(app);
            break;
        case CMD_TOGGLE_EDIT:
            app.settings.isEditMode = !app.settings.isEditMode;
            break;
        case CMD_LANG_ZH:
            app.settings.isEnglish = false;
            app.settings.saveToRegistry();
            break;
        case CMD_LANG_EN:
            app.settings.isEnglish = true;
            app.settings.saveToRegistry();
            break;
        case CMD_TABLET_AUTO:
            app.settings.tabletMode = 0;
            app.settings.saveToRegistry();
            break;
        case CMD_TABLET_ON:
            app.settings.tabletMode = 1;
            app.settings.saveToRegistry();
            break;
        case CMD_TABLET_OFF:
            app.settings.tabletMode = 2;
            app.settings.saveToRegistry();
            break;
        case CMD_IMPORT_SKIN:
            showDressingRoom(app);
            break;
        case CMD_OPEN_WORKSHOP:
            ShellExecuteW(nullptr, L"open", L"https://chanke17.github.io/Tama-Workshop/", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case CMD_OPEN_SKINS_DIR:
            SkinLibrary::ensureDir();
            ShellExecuteW(nullptr, L"open", SkinLibrary::dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case CMD_COAT_BLACK:
            app.settings.customSkin.clear();
            app.settings.coatTheme = CatCoatTheme::ClassicBlack;
            app.settings.eyeTheme = EyeColorTheme::NeonChartreuse;
            app.settings.saveToRegistry();
            break;
        case CMD_COAT_SIAMESE:
            app.settings.customSkin.clear();
            app.settings.coatTheme = CatCoatTheme::Siamese;
            app.settings.eyeTheme = EyeColorTheme::SiameseBlue;
            app.settings.saveToRegistry();
            break;
        case CMD_COAT_TABBY:
            app.settings.customSkin.clear();
            app.settings.coatTheme = CatCoatTheme::Tabby;
            app.settings.eyeTheme = EyeColorTheme::OliveGold;
            app.settings.saveToRegistry();
            break;
        case CMD_COAT_SHORTHAIR:
        case CMD_COAT_ORANGE_WHITE:
            app.settings.customSkin.clear();
            app.settings.coatTheme = cmd == CMD_COAT_SHORTHAIR ? CatCoatTheme::Shorthair : CatCoatTheme::OrangeWhite;
            app.settings.eyeTheme = cmd == CMD_COAT_SHORTHAIR ? EyeColorTheme::ReferenceHazel : EyeColorTheme::WarmAmber;
            app.settings.saveToRegistry();
            break;
        case CMD_COAT_DAZED:
            app.settings.customSkin.clear();
            app.settings.coatTheme = CatCoatTheme::Dazed;
            app.settings.eyeTheme = EyeColorTheme::SoftAmber;
            app.settings.saveToRegistry();
            break;
        case CMD_EYE_SOFT_AMBER: app.settings.eyeTheme = EyeColorTheme::SoftAmber; app.settings.saveToRegistry(); break;
        case CMD_EYE_REFERENCE_HAZEL: app.settings.eyeTheme = EyeColorTheme::ReferenceHazel; app.settings.saveToRegistry(); break;
        case CMD_EYE_OLIVE_GOLD: app.settings.eyeTheme = EyeColorTheme::OliveGold; app.settings.saveToRegistry(); break;
        case CMD_KB_MILK:   app.settings.keyboardTheme = KeyboardTheme::ClassicMilk; app.settings.saveToRegistry(); break;
        case CMD_KB_HACKER: app.settings.keyboardTheme = KeyboardTheme::MidnightHacker; app.settings.saveToRegistry(); break;
        case CMD_KB_RETRO:  app.settings.keyboardTheme = KeyboardTheme::RetroCream; app.settings.saveToRegistry(); break;
        case CMD_EYE_LIME:  app.settings.eyeTheme = EyeColorTheme::NeonChartreuse; app.settings.saveToRegistry(); break;
        case CMD_EYE_BLUE:  app.settings.eyeTheme = EyeColorTheme::SiameseBlue; app.settings.saveToRegistry(); break;
        case CMD_EYE_AMBER: app.settings.eyeTheme = EyeColorTheme::WarmAmber; app.settings.saveToRegistry(); break;
        case CMD_EYE_CYAN:  app.settings.eyeTheme = EyeColorTheme::IceCyan; app.settings.saveToRegistry(); break;
        case CMD_SCALE_65:  app.settings.scale = 0.65f; applyWindowScaleAndPosition(app, true); break;
        case CMD_SCALE_85:  app.settings.scale = 0.85f; applyWindowScaleAndPosition(app, true); break;
        case CMD_SCALE_100: app.settings.scale = 1.00f; applyWindowScaleAndPosition(app, true); break;
        case CMD_SCALE_125: app.settings.scale = 1.25f; applyWindowScaleAndPosition(app, true); break;
        case CMD_SCALE_150: app.settings.scale = 1.50f; applyWindowScaleAndPosition(app, true); break;
        case CMD_DEMO_BURST:
            app.demoActive = true;
            app.demoStartTime = nowSeconds();
            app.demoStepIdx = 0;
            break;
        case CMD_RESET_POS:
            app.settings.posX = -99999;
            app.settings.posY = -99999;
            applyWindowScaleAndPosition(app, false);
            break;
        case CMD_REMIND_REST_TOGGLE:
            app.settings.remindRestEnabled = !app.settings.remindRestEnabled;
            app.settings.saveToRegistry();
            break;
        case CMD_REMIND_REST_25: app.settings.remindRestMinutes = 25; app.settings.saveToRegistry(); break;
        case CMD_REMIND_REST_45: app.settings.remindRestMinutes = 45; app.settings.saveToRegistry(); break;
        case CMD_REMIND_REST_60: app.settings.remindRestMinutes = 60; app.settings.saveToRegistry(); break;
        case CMD_REMIND_REST_90: app.settings.remindRestMinutes = 90; app.settings.saveToRegistry(); break;
        case CMD_REMIND_WATER_TOGGLE:
            app.settings.remindWaterEnabled = !app.settings.remindWaterEnabled;
            app.settings.saveToRegistry();
            app.remind.nextWaterTime = 0.0;
            break;
        case CMD_REMIND_WATER_30: app.settings.remindWaterMinutes = 30; app.settings.saveToRegistry(); app.remind.nextWaterTime = 0.0; break;
        case CMD_REMIND_WATER_60: app.settings.remindWaterMinutes = 60; app.settings.saveToRegistry(); app.remind.nextWaterTime = 0.0; break;
        case CMD_REMIND_WATER_90: app.settings.remindWaterMinutes = 90; app.settings.saveToRegistry(); app.remind.nextWaterTime = 0.0; break;
        case CMD_REMIND_SIT_TOGGLE:
            app.settings.remindSitEnabled = !app.settings.remindSitEnabled;
            app.settings.saveToRegistry();
            break;
        case CMD_REMIND_DND:
            if (app.remind.inDnd(nowSeconds())) app.remind.cancelDnd();
            else app.remind.startDnd(nowSeconds(), 3600.0);
            break;
        case CMD_TOGGLE_SOUND:
            app.settings.soundEnabled = !app.settings.soundEnabled;
            app.settings.saveToRegistry();
            if (app.settings.soundEnabled) tama_sound::play(tama_sound::clickWav());
            break;
        case CMD_FEED_TREAT:
            app.physics.feed();
            app.physics.addPawPrint({ 150.0f, 268.0f });
            app.life.onFed(nowSeconds());
            showTrayBalloon(app, L"Tama", app.settings.isEnglish ? L"*nom nom*" : L"小鱼干真好吃\uFF5E");
            break;
        case CMD_FEED_KIBBLE:
            app.physics.feed();
            app.physics.addPawPrint({ 150.0f, 268.0f });
            app.physics.addPawPrint({ 182.0f, 281.0f });
            app.life.onFed(nowSeconds());
            showTrayBalloon(app, L"Tama", app.settings.isEnglish ? L"*crunch crunch*" : L"\u732B\u7CAE\u8FD8\u884C\uFF0C\u4E0B\u6B21\u591A\u6765\u70B9");
            break;
        case CMD_LIFE_STATUS: {
            app.life.syncEnergy(app.physics);
            std::wstring st = app.life.statusLine(app.settings.isEnglish);
            app.physics.triggerSay(st);
            showTrayBalloon(app, L"Tama", st.c_str());
            break;
        }
        case CMD_LIFE_TALK_TOGGLE:
            app.settings.lifeTalkEnabled = !app.settings.lifeTalkEnabled;
            app.settings.saveToRegistry();
            app.physics.triggerSay(app.settings.lifeTalkEnabled
                ? (app.settings.isEnglish ? L"Alright, I will talk more." : L"\u884C\uFF0C\u6211\u4EE5\u540E\u81EA\u5DF1\u627E\u8BDD\u8BF4")
                : (app.settings.isEnglish ? L"Fine, I will keep quiet." : L"\u597D\uFF0C\u6211\u95ED\u5634"));
            break;
        case CMD_LIFE_WEATHER_TOGGLE:
            app.settings.weatherSenseEnabled = !app.settings.weatherSenseEnabled;
            app.settings.saveToRegistry();
            app.life.nextPoll = app.settings.weatherSenseEnabled ? 0.0 : (nowSeconds() + 1.0e9);
            app.physics.triggerSay(app.settings.weatherSenseEnabled
                ? (app.settings.isEnglish ? L"Weather sensing on." : L"\u884C\uFF0C\u6211\u5F00\u59CB\u770B\u5929\u6C14\u4E86")
                : (app.settings.isEnglish ? L"Weather sensing off." : L"\u5929\u6C14\u5C31\u4E0D\u770B\u4E86"));
            break;
        case CMD_TOGGLE_WANDER:
            app.settings.wanderEnabled = !app.settings.wanderEnabled;
            app.settings.saveToRegistry();
            app.nextAutoWander = 0.0;
            break;
        case CMD_WANDER_NOW:
            moveWindowRandomly(app);
            break;
        case CMD_REMIND_TEST:
            app.physics.triggerReminder(3, app.settings);
            showTrayBalloon(app, app.settings.isEnglish ? L"Tama reminder" : L"Tama \u63D0\u9192",
                            app.settings.isEnglish ? L"This is what a reminder looks like." : L"\u63D0\u9192\u957F\u8FD9\u4E2A\u6837\u5B50\u3002");
            break;
        case CMD_CHECK_UPDATE:
            if (app.menuOwnerHwnd) startAsyncUpdateCheck(app.menuOwnerHwnd, true, 0);
            break;
        case CMD_OPEN_UPDATE: {
            startInAppUpdate(app);
            break;
        }
        case CMD_RELAUNCH_ADMIN:
            // The elevated copy starts with --takeover and waits for this one to exit.
            if (relaunchSelfElevated(L"--takeover --no-elevate")) quitApp(app);
            break;
        case CMD_TOGGLE_RUN_AS_ADMIN:
            app.settings.runAsAdmin = !app.settings.runAsAdmin;
            app.settings.saveToRegistry();
            if (app.settings.runAsAdmin && !app.isElevated && relaunchSelfElevated(L"--takeover --no-elevate")) {
                quitApp(app);
            }
            break;
        case CMD_QUIT:
            quitApp(app);
            break;
        default:
            if (cmd >= CMD_SKIN_SELECT_BASE && cmd < CMD_SKIN_SELECT_BASE + CMD_SKIN_RANGE && cmd - CMD_SKIN_SELECT_BASE < app.skins.skins.size()) {
                app.settings.customSkin = app.skins.skins[cmd - CMD_SKIN_SELECT_BASE].id;
                app.settings.saveToRegistry();
            } else if (cmd >= CMD_SKIN_DELETE_BASE && cmd < CMD_SKIN_DELETE_BASE + CMD_SKIN_RANGE && cmd - CMD_SKIN_DELETE_BASE < app.skins.skins.size()) {
                confirmDeleteSkin(app, app.skins.skins[cmd - CMD_SKIN_DELETE_BASE].id);
            }
            break;
    }
    refreshDressingRoom(app);   // keep the 换装间 preview in sync with menu skin switches
}

bool physicsLooksSane(const CatPhysics& p) {
    const float vals[] = {
        p.leftPaw.x.value, p.leftPaw.y.value, p.rightPaw.x.value, p.rightPaw.y.value,
        p.hindFoot.x.value, p.hindFoot.y.value, p.bodyShiftX.value, p.bodyTilt.value,
        p.bodySquash.value, p.headTilt.value, p.headYaw.value, p.headPitch.value,
        p.headOffsetY.value, p.eyeGaze.x.value, p.eyeGaze.y.value, p.pupilScale.value,
        p.huntIntensity.value, p.mouseOffset.x.value, p.mouseOffset.y.value, p.time
    };
    for (float v : vals) {
        if (!std::isfinite(v) || std::fabs(v) > 1.0e6f) return false;
    }
    return true;
}

/// 随机挑一个屏幕位置，平滑移动过去（漫步）
void moveWindowRandomly(AppState& app) {
    if (getenv("KC_WANDER_LOG")) {
        FILE* mf = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\wander.log", "a");
        if (mf) { fprintf(mf, "MOVE called\n"); fclose(mf); }
    }
    if (!app.hwnd || app.wandering || app.isDragging || app.falling || app.activeResizeCorner >= 0 || app.hiddenByFullscreen) return;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    RECT wr{};
    GetWindowRect(app.hwnd, &wr);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int minX = (int)work.left, maxX = std::max((int)work.left, (int)work.right - ww);
    int minY = (int)work.top, maxY = std::max((int)work.top, (int)work.bottom - wh);   // 贴地行走
    int baseX = wr.left, baseY = wr.top;
    // 朝向屏幕中心走：贴边时不会原地打转
    int centerX = (minX + maxX) / 2;
    int dir = (baseX > centerX) ? -1 : 1;
    int dist = 140 + (int)(rand() % 160);            // 140~300px，保证能看出来在走
    int tx = std::clamp(baseX + dir * dist, minX, maxX);
    if (std::abs(tx - baseX) < 100) {                // 到头了就往反方向走
        tx = std::clamp(baseX - dir * dist, minX, maxX);
    }
    int ty = std::clamp(baseY + (int)(rand() % 17) - 8, minY, maxY);   // 贴地行走：Y 仅小幅起伏
    app.wandering = true;
    app.wanderStart = nowSeconds();
    app.wanderDur = 2.2;                             // 慢一点，像走过去而不是瞬移
    app.wanderFrom = { wr.left, wr.top };
    app.wanderTo = { tx, ty };
    app.walkX = (float)wr.left;                      // 浮点游标与真实窗口位置对齐
    app.walkY = (float)wr.top;
    if (getenv("KC_WANDER_LOG")) {
        FILE* tf = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\wander.log", "a");
        if (tf) { fprintf(tf, "TARGET from=(%d,%d) to=(%d,%d) dur=%.1f start=%.1f\n", wr.left, wr.top, tx, ty, app.wanderDur, app.wanderStart); fclose(tf); }
    }
    if (getenv("KC_WANDER_LOG")) {
        FILE* tf = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\wander.log", "a");
        if (tf) { fprintf(tf, "TARGET from=(%d,%d) to=(%d,%d) dur=%.1f\n", wr.left, wr.top, tx, ty, app.wanderDur); fclose(tf); }
    }
    app.physics.sleepiness = 0.0f;
    app.physics.energy = std::max(0.35f, app.physics.energy - 0.01f);
}
void tickAndRender(AppState& app) {
    if (!app.isVisible || app.hiddenByFullscreen || !app.hwnd) return;

    double now = nowSeconds();
    app.lastRenderTime = now;
    float dt = (float)(now - app.lastTickTime);
    app.lastTickTime = now;
    if (dt <= 0.0f || dt > 0.2f) dt = 1.0f / 60.0f;

    // Optional menu demo typing burst
    if (app.demoActive) {
        static const PhysicalKey demoKeys[] = {
            PhysicalKey::W, PhysicalKey::A, PhysicalKey::S, PhysicalKey::D,
            PhysicalKey::F, PhysicalKey::J, PhysicalKey::O, PhysicalKey::E,
            PhysicalKey::Space, PhysicalKey::LeftShift
        };
        int targetIdx = (int)((now - app.demoStartTime) / 0.13);
        while (app.demoStepIdx <= targetIdx && app.demoStepIdx < 10) {
            app.physics.triggerKeyDown(demoKeys[app.demoStepIdx], app.settings);
            app.demoStepIdx++;
        }
        if (app.demoStepIdx >= 10) app.demoActive = false;
    }

    RECT wr = {};
    GetWindowRect(app.hwnd, &wr);
    int w = std::max(1, (int)(wr.right - wr.left));
    int h = std::max(1, (int)(wr.bottom - wr.top));

#ifdef KC_DEMO_DRAG
    // 仅录制演示用：周期性地"抓起后颈并左右甩动"，验证 2D 摆动物理
    {
        static double demoDragStart = 0.0;
        double now = nowSeconds();
        if (demoDragStart <= 0.0) demoDragStart = now;
        double t = now - demoDragStart;
        double phase = std::fmod(t, 7.0);
        if (phase < 6.0) {
            float dx = (float)std::sin((float)t * 3.1f) * 9.0f;
            float dy = (float)std::cos((float)t * 2.3f) * 6.0f;
            app.physics.setDragging(true, dx, dy);
        } else {
            app.physics.setDragging(false);
        }
        {
            static double nextLog = 0.0;
            if (now > nextLog) {
                nextLog = now + 0.2;
                static FILE* lf = nullptr;
                if (!lf) lf = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\drag-physics.log", "a");
                if (lf) {
                    fprintf(lf, "t=%.2f scruff=%.3f swingX=%.3f swingY=%.3f tail=%.3f\n",
                            t, app.physics.scruffDrag.value, app.physics.scruffSwing.value,
                            app.physics.scruffSwingY.value, app.physics.scruffTailSwing.value);
                    fflush(lf);
                }
            }
        }
    }
#endif

#ifdef KC_DEMO_BADGES
    // 仅录制演示用：每 0.55s 模拟一次按键/点击，让键帽持续出现
    {
        static double nextDemo = 0.0;
        static int step = 0;
        double t = nowSeconds();
        if (t > nextDemo) {
            nextDemo = t + 0.55;
            static const PhysicalKey seq[] = { PhysicalKey::A, PhysicalKey::B, PhysicalKey::Enter, PhysicalKey::Space };
            bool shift = (step % 4) == 0;
            app.physics.setModifierState(false, shift, false, false);
            app.physics.triggerKeyDown(seq[step % 4], app.settings);
            if (step % 5 == 4) app.physics.triggerMouseClick(0, true, app.settings);
            if (step % 7 == 6) app.physics.triggerWheel(120, app.settings);
            ++step;
        }
    }
#endif
    // ---- DSH 状态联动 v2：每 150ms 读一次本地状态文件（多会话并行 / 工具文案 / 待办 / 睡觉 / 余额档位）----
    {
        static double nextPoll = 0.0;
        static double nextTodoPoll = 0.0;
        static int lastState = -2;
        static int lastSessions = -1;
        static std::wstring lastLabel;
        static bool lastSleep = false;
        static int lastBalanceTier = -2;
        static std::wstring lastSaying;
        static std::vector<std::wstring> firedTodos;
        double t = nowSeconds();
        if (t > nextPoll) {
            nextPoll = t + 0.15;
            DshStatus st;
            if (!readDshStatus(st)) st = DshStatus();

            bool changed = (st.state != lastState) || (st.activeSessions != lastSessions) ||
                           (st.label != lastLabel) || (st.sleep != lastSleep);
            if (changed) {
                lastState = st.state;
                lastSessions = st.activeSessions;
                lastLabel = st.label;
                lastSleep = st.sleep;
                app.physics.triggerDshStateV2(st.state, st.detail, st.tool, st.activeSessions, st.sleep, app.settings);
            }
            g_dshSleep = st.sleep;
            if (st.sleep && app.physics.sleepiness < 0.96f) app.physics.sleepiness = 0.96f;

            if (!st.saying.empty() && st.saying != lastSaying) {
                lastSaying = st.saying;
                if (getenv("KC_STATE_LOG")) dshLog("%llu say_len=%d\n", (unsigned long long)GetTickCount64(), (int)st.saying.size());
                app.physics.triggerSay(st.saying);
            }

            if (st.balanceTier >= 0 && st.balanceTier != lastBalanceTier) {
                lastBalanceTier = st.balanceTier;
                if (getenv("KC_STATE_LOG")) dshLog("%llu balance tier=%d\n", (unsigned long long)GetTickCount64(), st.balanceTier);
                app.physics.triggerBalanceTier(st.balanceTier, app.settings);
            }

            // 待办到期：每 0.5s 判一次，同一条只弹一次
            if (t > nextTodoPoll) {
                nextTodoPoll = t + 0.5;
                long long nowT = (long long)time(nullptr);
                for (size_t i = 0; i < st.todos.size(); ++i) {
                    const std::wstring& txt = st.todos[i].first;
                    long long due = st.todos[i].second;
                    if (due <= 0 || nowT < due) continue;
                    bool fired = false;
                    for (size_t j = 0; j < firedTodos.size(); ++j) {
                        if (firedTodos[j] == txt) { fired = true; break; }
                    }
                    if (fired) continue;
                    if (firedTodos.size() > 32) firedTodos.erase(firedTodos.begin());
                    firedTodos.push_back(txt);
                    if (getenv("KC_STATE_LOG")) dshLog("%llu todo level=%d len=%d late=%lld\n", (unsigned long long)GetTickCount64(), (nowT - due >= 86400) ? 2 : 1, (int)txt.size(), (long long)(nowT - due));
                    app.physics.triggerTodo(txt, (nowT - due >= 86400) ? 2 : 1);
                }
            }
        }
    }

#ifdef KC_DEMO_STRESS
    {
        static double nextKeyS = 0.0, nextMiscS = 0.0;
        double ns = nowSeconds();
        if (ns > nextKeyS) {
            nextKeyS = ns + 0.04;
            static const PhysicalKey seqS[] = { PhysicalKey::A, PhysicalKey::B, PhysicalKey::C, PhysicalKey::Enter, PhysicalKey::Escape };
            app.physics.triggerKeyDown(seqS[(int)(ns * 25) % 5], app.settings);
        }
        if (ns > nextMiscS) {
            nextMiscS = ns + 6.0;
            app.physics.feed();
            app.physics.addPawPrint({ 160.0f, 270.0f });
            moveWindowRandomly(app);
        }
    }
#endif

#ifdef KC_DEMO_FALL
    {
        static int stageF = 0;
        static double t0f = 0.0;
        double nf = nowSeconds();
        if (t0f <= 0.0) t0f = nf;
        double elf = nf - t0f;
        if (stageF == 0 && elf > 1.5) {
            stageF = 1;
            RECT wf{}; GetWindowRect(app.hwnd, &wf);
            RECT wk{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wk, 0);
            int upY = std::max((int)wk.top, (int)wf.top - 320);
            SetWindowPos(app.hwnd, nullptr, wf.left, upY, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            app.settings.posY = upY;
            app.falling = true; app.fallVel = 0.0; app.fallBounces = 0;
            if (getenv("KC_FALL_LOG")) {
                FILE* f2 = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\fall-debug.log", "a");
                if (f2) { fprintf(f2, "START from y=%d upY=%d ground=%d\n", (int)wf.top, upY, (int)wk.bottom - (int)(wf.bottom - wf.top)); fclose(f2); }
            }
            app.fallX = wf.left;
            app.fallGroundY = (int)wk.bottom - (int)(wf.bottom - wf.top);
        }
    }
#endif

#ifdef KC_DEMO_INTERACT
    {
        static int stage = 0;
        static double t0i = 0.0;
        double ni = nowSeconds();
        if (t0i <= 0.0) t0i = ni;
        double el = ni - t0i;
        if (stage == 0 && el > 3.0) { stage = 1; app.physics.feed(); app.physics.addPawPrint({ 150.0f, 268.0f }); app.physics.addPawPrint({ 180.0f, 282.0f }); }
        if (stage == 1 && el > 7.0) { stage = 2; moveWindowRandomly(app); }
    }
#endif

#ifdef KC_REMIND_TEST_HOOK
    {
        static bool firedRemind = false;
        static double remindT0 = 0.0;
        double rn = nowSeconds();
        if (remindT0 <= 0.0) remindT0 = rn;
        if (!firedRemind && rn - remindT0 > 3.0) { firedRemind = true; app.physics.triggerReminder(0, app.settings); }
    }
#endif
    // ---- 提醒引擎（第 1 层：纯本地定时，不联网）----
    {
        double rnow = nowSeconds();
        auto& r = app.remind;
        const bool dnd = r.inDnd(rnow);
        // 记录最近活动时间
        if (rnow - app.input.lastKeyActivityTime < 2.0) r.lastActivityTime = app.input.lastKeyActivityTime;
        // 1) 连续打字 → 休息提醒
        if (app.settings.remindRestEnabled && !dnd) {
            bool typingNow = (rnow - app.input.lastKeyActivityTime) < 25.0;
            if (typingNow) {
                if (r.typingSessionStart <= 0.0) r.typingSessionStart = rnow;
                if (rnow - r.typingSessionStart >= (double)app.settings.remindRestMinutes * 60.0) {
                    app.physics.triggerReminder(0, app.settings);
                    showTrayBalloon(app, app.settings.isEnglish ? L"Tama" : L"Tama \u63D0\u9192",
                                    app.settings.isEnglish ? L"You've been typing a while. Take a break."
                                                           : L"\u8FDE\u7EED\u6253\u5B57\u5F88\u4E45\u4E86\uFF0C\u8D77\u6765\u4F11\u606F\u4E00\u4E0B\u5427\u3002");
                    r.typingSessionStart = rnow;
                    r.startDnd(rnow, 300.0);
                }
            } else {
                r.typingSessionStart = 0.0;
            }
        }
        // 2) 喝水提醒
        if (app.settings.remindWaterEnabled && !dnd) {
            if (r.nextWaterTime <= 0.0) r.nextWaterTime = rnow + (double)app.settings.remindWaterMinutes * 60.0;
            if (rnow >= r.nextWaterTime) {
                app.physics.triggerReminder(1, app.settings);
                showTrayBalloon(app, L"Tama \u63D0\u9192", L"\u8BE5\u559D\u6C34\u4E86\u3002");
                r.nextWaterTime = rnow + (double)app.settings.remindWaterMinutes * 60.0;
            }
        }
        // 3) 久坐提醒（长时间没有任何输入）
        if (app.settings.remindSitEnabled && !dnd && r.lastActivityTime > 0.0) {
            if (rnow - r.lastActivityTime >= (double)app.settings.remindSitMinutes * 60.0) {
                app.physics.triggerReminder(2, app.settings);
                showTrayBalloon(app, L"Tama \u63D0\u9192", L"\u5750\u592A\u4E45\u4E86\uFF0C\u52A8\u4E00\u4E0B\u3002");
                r.lastActivityTime = rnow;
                r.startDnd(rnow, 600.0);
            }
        }
    }

    // ---- 抚摸呼噜（v0.11）----
    if (app.settings.soundEnabled && app.physics.petHeadIntensity > 0.30f) {
        static double lastPurr = 0.0;
        double pn = nowSeconds();
        if (pn - lastPurr > 4.0) { lastPurr = pn; tama_sound::play(tama_sound::purrWav()); }
    }


    // ---- 漫步动画 / 电量 / 夜间（v0.10）----
    {
        double enow = nowSeconds();
        // 1) 四足行走：dt 驱动的位移（巡航 34 画布单位/秒），起步 0.2s 加速、到位前减速
        if (app.wandering) {
            RECT wnow{}; GetWindowRect(app.hwnd, &wnow);
            // v0.12 修复「走几步就卡死」：
            //   旧实现 remX/remY 取整数窗口坐标，且 slow = min(1, dist/(34*winScale)) 让 speedPx
            //   退化成 ≈dist/秒；当单帧位移 <0.5px 时 lround 把它舍成 0，位移与 dist 双双冻结，
            //   dist 永远降不到 1.5px 吸附阈值，wandering 永不复位（日志表现为持续 wandering=1）。
            //   现改为：浮点游标 walkX/walkY 累积位移 + 减速下限 + 浮点到位判定 + 超时兜底。
            float remX = (float)app.wanderTo.x - app.walkX;
            float remY = (float)app.wanderTo.y - app.walkY;
            float dist = std::sqrt(remX * remX + remY * remY);
            float winScale = std::max(0.2f, (float)w / CatPhysics::CanvasWidth);
            const float cruise = 34.0f;                                            // 巡航速度（画布单位/秒）
            float ramp = std::min(1.0f, (float)(enow - app.wanderStart) / 0.20f);  // 起步行加速
            // 到位前减速：最低保留 22% 速度（约 7.5 画布单位/秒），保证减速段始终有非零位移
            float slow = std::clamp(dist / (34.0f * winScale), 0.22f, 1.0f);
            float speedPx = cruise * winScale * std::min(ramp, slow);
            float stepLen = speedPx * (float)dt;                                   // 本帧期望位移（像素）
            double elapsed = enow - app.wanderStart;
            // 浮点到位判定：剩余 <=1.5px，或本帧位移已覆盖剩余距离，或 12s 超时强制收尾
            bool arrived = (dist <= 1.5f) || (stepLen >= dist) || (elapsed > 12.0);
            if (arrived) {
                app.walkX = (float)app.wanderTo.x;
                app.walkY = (float)app.wanderTo.y;
                SetWindowPos(app.hwnd, nullptr, app.wanderTo.x, app.wanderTo.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                app.settings.posX = app.wanderTo.x;
                app.settings.posY = app.wanderTo.y;
                app.wandering = false;
                app.physics.setWalkState(false, 0.0f, 0);
                app.physics.addPawPrint({ 200.0f, 300.0f });
                if (getenv("KC_WANDER_LOG")) {
                    FILE* sf3 = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\wander.log", "a");
                    if (sf3) { fprintf(sf3, "ARRIVE at=(%d,%d) dist=%.2f elapsed=%.2f timeout=%d\n", app.wanderTo.x, app.wanderTo.y, dist, elapsed, (elapsed > 12.0) ? 1 : 0); fclose(sf3); }
                }
            } else {
                app.walkX += remX / dist * stepLen;
                app.walkY += remY / dist * stepLen;
                int nx = (int)std::lround(app.walkX);
                int ny = (int)std::lround(app.walkY);
                SetWindowPos(app.hwnd, nullptr, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                app.settings.posX = nx;
                app.settings.posY = ny;
                int dirX = (remX > 1.0f) ? 1 : ((remX < -1.0f) ? -1 : 0);
                app.physics.setWalkState(true, speedPx / winScale, dirX);   // 步频与速度挂钩
                if (getenv("KC_WANDER_LOG")) {
                    FILE* sf2 = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\wander.log", "a");
                    if (sf2) { fprintf(sf2, "STEP cur=(%d,%d) fx=%.2f fy=%.2f to=(%d,%d) dist=%.1f speed=%.1f\n", (int)wnow.left, (int)wnow.top, app.walkX, app.walkY, app.wanderTo.x, app.wanderTo.y, dist, speedPx); fclose(sf2); }
                }
                static int stepCount = 0;
                if (++stepCount % 26 == 0) app.physics.addPawPrint({ 120.0f + (float)(rand() % 120), 296.0f });
            }
        } else {
            app.physics.setWalkState(false, 0.0f, 0);
        }
        // 2) 空闲后自己溜达（默认开启；KC_WANDER_QUICK=1 时切换到秒级便于测试）
            if (getenv("KC_WANDER_LOG")) {
                FILE* wf = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\wander.log", "a");
                if (wf) { fprintf(wf, "enow=%.1f keyIdle=%.1f mouseIdle=%.1f wander=%d falling=%d en=%d next=%.1f\n",
                    enow, enow - app.input.lastKeyActivityTime, enow - app.input.lastMouseMoveTime,
                    app.wandering ? 1 : 0, app.falling ? 1 : 0, app.settings.wanderEnabled ? 1 : 0, app.nextAutoWander); fclose(wf); }
            }
        if (enow - app.lastWanderCheck > 5.0) {
            app.lastWanderCheck = enow;
            static const bool quick = getenv("KC_WANDER_QUICK") != nullptr;
            const double idleNeed = quick ? 4.0 : 120.0;
            bool idle = (enow - app.input.lastKeyActivityTime > idleNeed) &&
                        (enow - app.input.lastMouseMoveTime > (quick ? 4.0 : 45.0)) &&
                        !app.isDragging && !app.falling && app.physics.deskBlend.value < 0.5f;  // 工作台摊开时锁死不溜达
            if (app.settings.wanderEnabled && idle && !app.wandering && app.nextAutoWander <= 0.0) {
                app.nextAutoWander = enow + (quick ? 3.0 : (180.0 + (double)(rand() % 180)));
            }
            if (app.nextAutoWander > 0.0 && enow >= app.nextAutoWander) {
                app.nextAutoWander = 0.0;
                moveWindowRandomly(app);
            }
        }
        // 3) 电量（每 30 秒查一次）：低于 20% 且未充电 → 提醒一次 / 精力掉得更快
        if (enow - app.lastPowerPoll > 30.0) {
            app.lastPowerPoll = enow;
            SYSTEM_POWER_STATUS ps{};
            if (GetSystemPowerStatus(&ps) && ps.BatteryFlag != 128) {
                app.batteryPercent = (int)ps.BatteryLifePercent;
                app.batteryCharging = ps.ACLineStatus == 1;
                if (!app.batteryCharging && app.batteryPercent <= 20 && enow - app.lastBatteryWarn > 600.0) {
                    app.lastBatteryWarn = enow;
                    app.physics.triggerReminder(2, app.settings);
                    showTrayBalloon(app, L"Tama", app.settings.isEnglish ? L"Battery is low." : L"\u7535\u6C60\u5FEB\u6CA1\u7535\u4E86\u3002");
                }
            }
        }
        // 4) 夜间（23:00-6:00）更容易犯困
        {
            SYSTEMTIME st{};
            GetLocalTime(&st);
            bool night = (st.wHour >= 23 || st.wHour < 6);
            if (night && !app.isDragging) {
                app.physics.sleepiness = std::min(0.85f, app.physics.sleepiness + dt * 0.25f);
            }
        }
    }

    g_lastActivity = "physics.step";
    // DSH 睡眠态：外部 state.json 声明 sleep=true 时每帧钉住 sleepiness，避免自然衰减醒来
    if (g_dshSleep) app.physics.sleepiness = std::max(app.physics.sleepiness, 0.96f);
    app.physics.step(dt, wr, app.input, app.settings);
    // 生活层：把时间 / 天气 / 击键量 / 饥饿转成自发台词（只说话，不改动姿态）
    app.life.tick(nowSeconds(), (double)dt, app.physics, app.settings);
    if (!physicsLooksSane(app.physics)) {
        // A single non-finite value would otherwise make every later frame draw nothing (the cat
        // "vanishes" until restart). Rebuild the pose but keep the session statistics.
        int pets = app.physics.totalPetSessions;
        app.physics = CatPhysics();
        app.physics.totalPetSessions = pets;
    }

    // Smart Click-Through + Petting Detection
    // 行走本帧刚移动过窗口时，wr 仍是本帧早先读到的旧矩形，命中测试/穿透判定会滞后一帧，
    // 这里刷新一次实际窗口矩形再判断。
    if (!app.isDragging && app.activeResizeCorner < 0) {
        GetWindowRect(app.hwnd, &wr);
        POINT cur = {};
        GetCursorPos(&cur);
        if (PtInRect(&wr, cur)) {
            Pt rawCp = {
                (float)(cur.x - wr.left) / (float)w * CatPhysics::CanvasWidth,
                (float)(cur.y - wr.top)  / (float)h * CatPhysics::CanvasHeight
            };
            if (app.settings.isEditMode) {
                int editHit = CatRenderer::hitTestEditOverlay(rawCp);
                setClickThrough(app.hwnd, editHit < 0);
                app.hasLastHover = false;
            } else {
                bool walkFlipHit = app.physics.walkBlend.value >= 0.05f && app.physics.walkFacingLeft;
                bool effFlipHit = (app.settings.flipHorizontal != walkFlipHit);
                Pt cp = effFlipHit ? Pt{ CatPhysics::CanvasWidth - rawCp.x, rawCp.y } : rawCp;
                CatHitZone zone = CatRenderer::hitTest(cp, app.physics, activeSkin(app));
                app.physics.updateTailHover(&cp);
                if (zone == CatHitZone::Head) {
                    if (app.hasLastHover) {
                        float d = std::hypot(cp.x - app.lastHoverCanvas.x, cp.y - app.lastHoverCanvas.y);
                        if (d > 1.2f && d < 80.0f) {
                            app.physics.registerPetStroke(cp, d, true, app.settings);
                        }
                    }
                    app.lastHoverCanvas = cp;
                    app.hasLastHover = true;
                } else {
                    app.hasLastHover = false;
                }
                // Holding Alt temporarily unlocks click-through so user can ALWAYS right-click or drag the cat!
                bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
                bool clickThrough = (app.settings.fullClickThrough && !altHeld) || (zone == CatHitZone::None);
                setClickThrough(app.hwnd, clickThrough);
            }
        } else {
            app.hasLastHover = false;
            app.physics.updateTailHover(nullptr);
            setClickThrough(app.hwnd, true);
        }
    }

    if (app.pendingMenuAfterAlt && (GetAsyncKeyState(VK_MENU) & 0x8000) == 0) {
        app.pendingMenuAfterAlt = false;
        POINT pt = app.pendingMenuPt;
        showContextMenu(app, pt);
    }

    // Render 32-bit Premultiplied ARGB frame directly into DIB and present via UpdateLayeredWindow
    app.ensureBuffer(w, h);
    if (!app.memDC || !app.dibBits) return;

    Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(app.dibBits));
    Gdiplus::Graphics g(&bmp);
    g.Clear(app.settings.obsCaptureMode == 2 ? Gdiplus::Color(255, 0, 255, 0) : Gdiplus::Color(0, 0, 0, 0));
    g.ScaleTransform((float)w / CatPhysics::CanvasWidth, (float)h / CatPhysics::CanvasHeight);
    g_lastActivity = "renderer.draw";
    CatRenderer::draw(g, app.physics, app.settings, activeSkin(app));

    // 呈现前重新读取窗口位置：漫步/下落可能在本帧中途移动过窗口，
    // 用 tick 开头捕获的矩形会让 UpdateLayeredWindow 把窗口覆盖回旧位置。
    RECT wrNow;
    GetWindowRect(app.hwnd, &wrNow);
    POINT ptDst = { wrNow.left, wrNow.top };
    SIZE szWnd = { w, h };
    POINT ptSrc = { 0, 0 };
    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;

    HDC screenDC = GetDC(nullptr);
    BOOL presented = UpdateLayeredWindow(app.hwnd, screenDC, &ptDst, &szWnd, app.memDC, &ptSrc, 0, &blend, ULW_ALPHA);
    ReleaseDC(nullptr, screenDC);
    if (presented) {
        app.ulwFailures = 0;
    } else if (++app.ulwFailures > 30) {
        // Surface lost (typically after Win+L / display reconnect): rebuild the DIB next frame.
        app.ulwFailures = 0;
        app.destroyBuffer();
    }
}

/// 自适应帧间隔（移植上游 v1.5.x 思路）：活跃 60Hz、空闲 20Hz、睡眠 10Hz、隐藏 4Hz。
/// 空闲时把一整核的 40% 降下来，是纯收益的性能改动。
double desiredFrameInterval(const AppState& app, double now) {
    if (!app.isVisible || app.hiddenByFullscreen) return 0.25;   // 4 Hz
    const bool active =
        !app.input.activeKeys.empty() ||
        app.input.leftMouseDown || app.input.rightMouseDown || app.input.otherMouseDown ||
        app.isDragging || app.activeResizeCorner >= 0 || app.demoActive ||
        app.pendingMenuAfterAlt ||
        (now - app.input.lastKeyActivityTime < 1.5) ||
        (now - app.input.lastMouseMoveTime < 1.5) ||
        app.physics.petHeadIntensity > 0.05f ||
        app.physics.petBodyIntensity > 0.05f ||
        app.physics.scruffDrag.value > 0.02f ||
        app.wandering || app.physics.walkBlend.value > 0.01f;
    if (active) return FRAME_INTERVAL;                       // 60 Hz
    if (app.physics.sleepiness > 0.5f) return 0.10;          // 10 Hz（睡着）
    return 0.05;                                             // 20 Hz（醒着但空闲）
}

/// Renders at most once per FRAME_INTERVAL; called from both the main loop and WM_TIMER (the latter
/// keeps the cat alive while a menu / message box runs its own modal loop).
void renderIfDue(AppState& app) {
    double now = nowSeconds();
    if (now < app.nextFrameTime) return;
    // 自适应帧间隔：活跃 60Hz / 空闲 20Hz / 睡眠 10Hz / 隐藏 4Hz
    double interval = desiredFrameInterval(app, now);
    app.nextFrameTime = (now - app.nextFrameTime < interval) ? app.nextFrameTime + interval : now + interval;
    tickAndRender(app);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppState* app = g_app;
    switch (msg) {
        case WM_INPUT:
            if (app) app->input.handleRawInput(lParam);
            return 0;

        case WM_TIMER:
            if (wParam == TIMER_RENDER && app) renderIfDue(*app);
            return 0;

        case WM_WTSSESSION_CHANGE:
            if (app && hwnd == app->hwnd) {
                switch (wParam) {
                    case WTS_SESSION_LOCK:
                    case WTS_CONSOLE_DISCONNECT:
                    case WTS_REMOTE_DISCONNECT:
                        // Win+L: the key-ups for Win and L go to the secure desktop, never to us.
                        app->input.resetAllState();
                        break;
                    case WTS_SESSION_UNLOCK:
                    case WTS_SESSION_LOGON:
                    case WTS_CONSOLE_CONNECT:
                    case WTS_REMOTE_CONNECT:
                        recoverAfterSystemEvent(*app);
                        break;
                    default:
                        break;
                }
            }
            return 0;

        case WM_POWERBROADCAST:
            if (app && hwnd == app->hwnd &&
                (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND)) {
                recoverAfterSystemEvent(*app);
            }
            return TRUE;

        case WM_DISPLAYCHANGE:
            // Fullscreen games often switch resolution; the cat could end up off-screen or with a
            // stale surface. Re-place it (without touching the saved position) and rebuild the buffer.
            if (app && hwnd == app->hwnd) recoverAfterSystemEvent(*app);
            return 0;

        case WM_REQUEST_QUIT:
            if (app) quitApp(*app);
            return 0;

        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;

        case WM_LBUTTONDBLCLK:
            if (app && hwnd == app->hwnd) {
                app->settings.isEditMode = !app->settings.isEditMode;
            }
            return 0;

        case WM_LBUTTONDOWN: {
            bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            if (app && hwnd == app->hwnd && (app->settings.isEditMode || !app->settings.fullClickThrough || altHeld)) {
                RECT wr = {};
                GetWindowRect(hwnd, &wr);
                int w = std::max(1, (int)(wr.right - wr.left));
                int h = std::max(1, (int)(wr.bottom - wr.top));
                POINT cur = {};
                GetCursorPos(&cur);
                if (app->settings.isEditMode) {
                    Pt rawCp = {
                        (float)(cur.x - wr.left) / (float)w * CatPhysics::CanvasWidth,
                        (float)(cur.y - wr.top)  / (float)h * CatPhysics::CanvasHeight
                    };
                    int hit = CatRenderer::hitTestEditOverlay(rawCp);
                    if (hit == 10) {
                        app->settings.flipHorizontal = !app->settings.flipHorizontal;
                        app->settings.saveToRegistry();
                        return 0;
                    }
                    if (hit == 11) {
                        app->settings.isEditMode = false;
                        return 0;
                    }
                    if (hit >= 0 && hit <= 3) {
                        app->activeResizeCorner = hit;
                        // Windows screen Y is top-down: anchor opposite corner
                        if (hit == 0) app->resizeAnchorScreenPt = { wr.right, wr.bottom };
                        else if (hit == 1) app->resizeAnchorScreenPt = { wr.left, wr.bottom };
                        else if (hit == 2) app->resizeAnchorScreenPt = { wr.right, wr.top };
                        else app->resizeAnchorScreenPt = { wr.left, wr.top };
                        SetCapture(hwnd);
                        return 0;
                    }
                }
                app->isDragging = true;
                app->dragStartCursor = cur;
                app->dragStartWinOrigin = { wr.left, wr.top };
                app->physics.setDragging(true, 0.0f);
                SetCapture(hwnd);
            }
            return 0;
        }

        case WM_MOUSEMOVE:
            if (app && app->activeResizeCorner >= 0) {
                POINT cur = {};
                GetCursorPos(&cur);
                float dx = std::fabs((float)(cur.x - app->resizeAnchorScreenPt.x));
                float dy = std::fabs((float)(cur.y - app->resizeAnchorScreenPt.y));
                float newScale = std::clamp(std::max(dx / CatPhysics::CanvasWidth, dy / CatPhysics::CanvasHeight), 0.45f, 2.50f);
                int nw = (int)std::round(CatPhysics::CanvasWidth * newScale);
                int nh = (int)std::round(CatPhysics::CanvasHeight * newScale);
                int nx = (app->activeResizeCorner == 0 || app->activeResizeCorner == 2)
                    ? (app->resizeAnchorScreenPt.x - nw) : app->resizeAnchorScreenPt.x;
                int ny = (app->activeResizeCorner == 0 || app->activeResizeCorner == 1)
                    ? (app->resizeAnchorScreenPt.y - nh) : app->resizeAnchorScreenPt.y;
                app->settings.scale = newScale;
                SetWindowPos(hwnd, nullptr, nx, ny, nw, nh, SWP_NOZORDER | SWP_NOACTIVATE);
                return 0;
            }
            if (app && app->isDragging) {
                POINT cur = {};
                GetCursorPos(&cur);
                RECT wr = {};
                GetWindowRect(hwnd, &wr);
                int nx = app->dragStartWinOrigin.x + (cur.x - app->dragStartCursor.x);
                int ny = app->dragStartWinOrigin.y + (cur.y - app->dragStartCursor.y);
                float stepDx = (float)(nx - wr.left);
                float stepDy = (float)(ny - wr.top);
                app->physics.setDragging(true, ((app->settings.flipHorizontal != (app->physics.walkBlend.value >= 0.05f && app->physics.walkFacingLeft)) ? -stepDx : stepDx), stepDy);
                SetWindowPos(hwnd, nullptr, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;

        case WM_LBUTTONUP:
            if (app && app->activeResizeCorner >= 0) {
                app->activeResizeCorner = -1;
                ReleaseCapture();
                RECT wr = {};
                GetWindowRect(hwnd, &wr);
                app->settings.posX = wr.left;
                app->settings.posY = wr.top;
                app->settings.saveToRegistry();
                return 0;
            }
            if (app && app->isDragging) {
                app->isDragging = false;
            app->physics.setDragging(false);
                ReleaseCapture();
                RECT wr = {};
                GetWindowRect(hwnd, &wr);
                app->settings.posX = wr.left;
                app->settings.posY = wr.top;
                app->settings.saveToRegistry();
            }
            return 0;

        case WM_RBUTTONDOWN:
            if (app && hwnd == app->hwnd) {
                bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
                if (!app->settings.fullClickThrough || altHeld) {
                    app->rButtonDown = true;
                }
            }
            return 0;

        case WM_RBUTTONUP:
            if (app && hwnd == app->hwnd && app->rButtonDown) {
                app->rButtonDown = false;
                POINT pt = {};
                GetCursorPos(&pt);
                if ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0) {
                    // Defer opening the popup menu until Alt is released; otherwise
                    // Windows' TrackPopupMenu modal loop cancels the menu on WM_SYSKEYUP(VK_MENU).
                    app->pendingMenuAfterAlt = true;
                    app->pendingMenuPt = pt;
                } else {
                    showContextMenu(*app, pt);
                }
            }
            return 0;

        case WM_CANCELMODE:
        case WM_CAPTURECHANGED:
            if (app && hwnd == app->hwnd) {
                app->rButtonDown = false;
            }
            return 0;

        case WM_TRAYICON:
            if (app && (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP || lParam == WM_CONTEXTMENU)) {
                POINT pt = {};
                GetCursorPos(&pt);
                showContextMenu(*app, pt);
            }
            return 0;

        case WM_HOTKEY:
            if (app && wParam == HOTKEY_CLICKTHROUGH_ID) {
                app->settings.fullClickThrough = !app->settings.fullClickThrough;
                app->settings.saveToRegistry();
                if (app->settings.fullClickThrough) {
                    showTrayBalloon(*app,
                        L"Tama \u5DF2\u5F00\u542F\u5B8C\u5168\u9F20\u6807\u7A7F\u900F",
                        L"\u518D\u6B21\u6309 Ctrl+Alt+Shift+P \u6216\u6309\u4F4F Alt \u53F3\u952E\u5C0F\u732B\u5373\u53EF\u53D6\u6D88");
                } else {
                    showTrayBalloon(*app,
                        L"Tama \u5DF2\u53D6\u6D88\u5B8C\u5168\u9F20\u6807\u7A7F\u900F",
                        L"\u73B0\u5728\u53EF\u4EE5\u6B63\u5E38\u62D6\u52A8\u3001\u6478\u5934\u548C\u53F3\u952E\u6253\u5F00\u83DC\u5355\u4E86");
                }
            }
            return 0;

        case WM_WAKE_EXISTING:
            if (app) {
                // Re-launching Tama.exe unlocks click-through, restores visibility & opens settings menu!
                if (app->settings.fullClickThrough) {
                    app->settings.fullClickThrough = false;
                    app->settings.saveToRegistry();
                }
                if (!app->isVisible) {
                    app->isVisible = true;
                    ShowWindow(app->hwnd, SW_SHOWNOACTIVATE);
                }
                POINT pt = {};
                GetCursorPos(&pt);
                showContextMenu(*app, pt);
            }
            return 0;

        case WM_UPDATE_CHECK_DONE: {
            auto* res = reinterpret_cast<UpdateCheckResult*>(lParam);
            if (res) {
                if (app && res->hasUpdate) {
                    app->availableUpdateVersion = res->latestTag;
                    app->availableUpdateUrl = OWN_RELEASES_URL;
                    std::wstring msg = L"\u53D1\u73B0 Tama \u65B0\u7248\u672C v" + res->latestTag
                        + L"\uFF08\u5F53\u524D v" + APP_VERSION + L"\uFF09";
                    if (res->upstreamHasNew) {
                        msg += L"\n\n\u4E0A\u6E38 KuroCat \u4E5F\u5DF2\u66F4\u65B0\u5230 v" + res->upstreamTag
                            + L"\uFF08\u672C\u9879\u76EE\u79FB\u690D\u57FA\u7EBF " + UPSTREAM_BASELINE + L"\uFF0C\u4EC5\u4F9B\u77E5\u6089\uFF0C\u4E0D\u4F1A\u81EA\u52A8\u5B89\u88C5\uFF09";
                    }
                    msg += L"\n\n\u662F\u5426\u6253\u5F00 GitHub \u4E0B\u8F7D\u9875\uFF1F\n\uFF08\u672C\u8F6F\u4EF6\u4E0D\u4F1A\u81EA\u52A8\u4E0B\u8F7D\u6216\u6267\u884C\u4EFB\u4F55\u6587\u4EF6\uFF09";
                    if (MessageBoxW(nullptr, msg.c_str(), L"Tama \u66F4\u65B0\u63D0\u9192",
                                    MB_YESNO | MB_ICONINFORMATION | MB_TOPMOST) == IDYES) {
                        ShellExecuteW(nullptr, L"open", OWN_RELEASES_URL, nullptr, nullptr, SW_SHOWNORMAL);
                    }
                } else if (res->manual) {
                    if (res->ok) {
                        std::wstring msg = std::wstring(L"\u5F53\u524D\u5DF2\u662F\u6700\u65B0\u7248\u672C v") + APP_VERSION;
                        if (res->upstreamHasNew) {
                            msg += L"\n\n\u4E0A\u6E38 KuroCat \u6709\u65B0\u7248\u672C\uFF1A" + res->upstreamTag;
                        }
                        MessageBoxW(nullptr, msg.c_str(), L"Tama \u68C0\u67E5\u66F4\u65B0", MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
                    } else {
                        MessageBoxW(nullptr, L"\u65E0\u6CD5\u8FDE\u63A5\u5230\u66F4\u65B0\u670D\u52A1\u5668\uFF08\u5DF2\u9759\u9ED8\u5931\u8D25\uFF0C\u4E0D\u5F71\u54CD\u4F7F\u7528\uFF09\uFF0C\u8BF7\u7A0D\u540E\u91CD\u8BD5\u3002",
                                    L"Tama \u68C0\u67E5\u66F4\u65B0", MB_OK | MB_ICONWARNING | MB_TOPMOST);
                    }
                }
                delete res;
            }
            return 0;
        }

        case WM_UPDATE_DOWNLOAD_DONE: {
            auto* res = reinterpret_cast<UpdateDownloadResult*>(lParam);
            if (res) {
                if (app) app->isUpdating = false;
                if (res->ok && !res->batPath.empty()) {
                    ShellExecuteW(nullptr, L"open", res->batPath.c_str(), nullptr, nullptr, SW_HIDE);
                    PostQuitMessage(0);
                } else {
                    if (MessageBoxW(nullptr,
                                    L"\u81EA\u52A8\u4E0B\u8F7D\u6216\u66FF\u6362\u5B89\u88C5\u5305\u5931\u8D25\uFF0C\u662F\u5426\u6253\u5F00\u4E0B\u8F7D\u9875\u624B\u52A8\u4E0B\u8F7D\uFF1F",
                                    L"Tama \u81EA\u52A8\u66F4\u65B0", MB_YESNO | MB_ICONWARNING | MB_TOPMOST) == IDYES) {
                        const wchar_t* url = (app && !app->availableUpdateUrl.empty())
                            ? app->availableUpdateUrl.c_str()
                            : UPDATE_PAGE_URL;
                        ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
                    }
                }
                delete res;
            }
            return 0;
        }

        case WM_DROPFILES:
            // A .kurocat dropped onto the cat is imported and worn right away.
            if (app) importDroppedFiles(*app, (HDROP)wParam);
            else DragFinish((HDROP)wParam);
            return 0;

        case WM_DESTROY:
            if (hwnd == (app ? app->hwnd : nullptr)) {
                KillTimer(hwnd, TIMER_RENDER);
                if (app) {
                    if (app->sessionNotifyRegistered) {
                        WTSUnRegisterSessionNotification(hwnd);
                        app->sessionNotifyRegistered = false;
                    }
                    if (app->foregroundHook) {
                        UnhookWinEvent(app->foregroundHook);
                        app->foregroundHook = nullptr;
                    }
                    if (app->menuOwnerHwnd) {
                        UnregisterHotKey(app->menuOwnerHwnd, HOTKEY_CLICKTHROUGH_ID);
                        RemovePropW(app->menuOwnerHwnd, VERSION_PROP);
                        DestroyWindow(app->menuOwnerHwnd);
                        app->menuOwnerHwnd = nullptr;
                    }
                    Shell_NotifyIconW(NIM_DELETE, &app->nid);
                    if (app->trayIcon) DestroyIcon(app->trayIcon);
                    if (app->dressingRoom) DestroyWindow(app->dressingRoom);
                    app->destroyBuffer();
                }
                PostQuitMessage(0);
            }
            return 0;
    }
    if (g_msgTaskbarCreated != 0 && msg == g_msgTaskbarCreated && app && hwnd == app->menuOwnerHwnd) {
        registerTrayIcon(*app);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void CALLBACK onForegroundChanged(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    // A game just came to the front: many make themselves topmost right after showing, so
    // re-assert our own topmost state shortly afterwards instead of staying buried ("vanished").
    if (g_app) g_app->pendingTopmostTime = nowSeconds() + 0.4;
}

/// Asks the already-running Tama to exit and waits for it. Builds <= 1.3.2 do not know
/// WM_REQUEST_QUIT, but they shut down cleanly when their overlay window receives WM_CLOSE.
bool shutDownRunningInstance(HWND owner, DWORD timeoutMs) {
    DWORD pid = 0;
    if (owner) GetWindowThreadProcessId(owner, &pid);
    HANDLE hProc = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
    if (owner) PostMessageW(owner, WM_REQUEST_QUIT, 0, 0);
    if (HWND overlay = FindWindowW(OVERLAY_CLASS, nullptr)) PostMessageW(overlay, WM_CLOSE, 0, 0);
    bool gone = false;
    if (hProc) {
        gone = (WaitForSingleObject(hProc, timeoutMs) == WAIT_OBJECT_0);
        CloseHandle(hProc);
    } else {
        for (DWORD waited = 0; waited <= timeoutMs; waited += 100) {
            if (!FindWindowW(TRAY_OWNER_CLASS, nullptr) && !FindWindowW(OVERLAY_CLASS, nullptr)) { gone = true; break; }
            Sleep(100);
        }
    }
    return gone;
}

} // namespace


/// 诊断入口：--check-update 同步执行一次检查并写日志（不弹窗、不下载、不执行任何文件）
int runUpdateCheckCli() {
    auto* res = new UpdateCheckResult();
    std::wstring ua = std::wstring(L"Tama/") + APP_VERSION;
    HINTERNET hSession = openWinHttpSession(ua);
    if (hSession) {
        WinHttpSetTimeouts(hSession, 8000, 8000, 8000, 8000);
        std::wstring ownTag; bool ownReach = false;
        if (queryLatestReleaseTag(hSession, OWN_REPO, ownTag, ownReach) && !ownTag.empty()) {
            res->ok = true;
            res->latestTag = ownTag;
            res->hasUpdate = isSemVerNewer(ownTag, APP_VERSION);
        }
        std::wstring upTag; bool upReach = false;
        if (queryLatestReleaseTag(hSession, UPSTREAM_REPO, upTag, upReach) && !upTag.empty()) {
            res->upstreamOk = true;
            res->upstreamTag = upTag;
            res->upstreamHasNew = isSemVerNewer(upTag, UPSTREAM_BASELINE);
        }
        WinHttpCloseHandle(hSession);
    }
    wchar_t exe[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    size_t slash = dir.find_last_of(L"\\");
    std::wstring logPath = (slash == std::wstring::npos ? std::wstring(L".") : dir.substr(0, slash)) + L"\\update-check.log";
    FILE* f = _wfopen(logPath.c_str(), L"w");
    if (f) {
        fprintf(f, "appVersion=%ls\n", APP_VERSION);
        fprintf(f, "ownRepo=%ls ok=%d latest=%ls hasUpdate=%d\n", OWN_REPO, res->ok ? 1 : 0, res->latestTag.c_str(), res->hasUpdate ? 1 : 0);
        fprintf(f, "upstream=%ls ok=%d latest=%ls newerThanBaseline=%d baseline=%ls\n", UPSTREAM_REPO, res->upstreamOk ? 1 : 0, res->upstreamTag.c_str(), res->upstreamHasNew ? 1 : 0, UPSTREAM_BASELINE);
        fprintf(f, "httpStatus=%d\n", g_lastUpdateHttpStatus);
        fprintf(f, "downloadUrl(openOnly)=%ls\n", OWN_RELEASES_URL);
        fclose(f);
    }
    delete res;
    return 0;
}

/// 崩溃记录：把未处理异常写进 exe 同目录 crash.log（用于判断「闪退」到底是崩了还是只是不显示）
LONG WINAPI tamaCrashHandler(EXCEPTION_POINTERS* info) {
    HMODULE base = GetModuleHandleW(nullptr);
    uintptr_t off = (uintptr_t)info->ExceptionRecord->ExceptionAddress - (uintptr_t)base;
    wchar_t exe[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring p(exe);
    size_t slash = p.find_last_of(L"\\");
    if (slash != std::wstring::npos) p = p.substr(0, slash);
    p += L"\\crash.log";
    FILE* f = _wfopen(p.c_str(), L"a");
    if (f) {
        SYSTEMTIME st{}; GetLocalTime(&st);
        fprintf(f, "[%04d-%02d-%02d %02d:%02d:%02d] code=0x%08lX base=%p off=0x%llX activity=%s\n",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                (unsigned long)info->ExceptionRecord->ExceptionCode,
                (void*)info->ExceptionRecord->ExceptionAddress, (void*)base, (unsigned long long)off, g_lastActivity);
        fclose(f);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    SetUnhandledExceptionFilter(tamaCrashHandler);
    // 诊断入口：--check-update 同步跑一次更新检查并写日志后退出（不建窗口、不下载、不执行任何文件）
    if (commandLineHasFlag(L"--check-update")) {
        return runUpdateCheckCli();
    }

    // Enable best available DPI awareness (Per-Monitor V2 on Win10/11, Per-Monitor on Win8.1, System DPI on Win7)
    enableBestDpiAwareness();

    const int myVersion = versionToNumber(APP_VERSION);
    const bool forceTakeover = commandLineHasFlag(L"--takeover");   // admin relaunch
    const bool noElevate = commandLineHasFlag(L"--no-elevate");
    const wchar_t* kMutexName = L"Local\\Tama_SingleInstance";

    // Single-instance guard. Re-launching the SAME version wakes the existing cat (cancels full
    // click-through and pops the menu so users never get stuck). Launching a NEWER version (e.g. a
    // freshly downloaded exe while the old one still sits in the tray or autostarts from another
    // folder) now replaces the old process instead of silently waking it — previously the old
    // version kept running and kept reporting "new version available".
    HANDLE hMutex = CreateMutexW(nullptr, FALSE, kMutexName);
    DWORD mutexErr = GetLastError();
    bool alreadyRunning = (hMutex && mutexErr == ERROR_ALREADY_EXISTS) || (!hMutex && mutexErr == ERROR_ACCESS_DENIED);
    if (alreadyRunning) {
        HWND owner = FindWindowW(TRAY_OWNER_CLASS, nullptr);
        if (!owner && forceTakeover) {
            // The instance we replace is already shutting down; give it a moment to disappear.
            for (int i = 0; i < 50 && FindWindowW(OVERLAY_CLASS, nullptr); ++i) Sleep(100);
        } else if (!owner) {
            if (hMutex) CloseHandle(hMutex);
            return 0;
        }
        if (owner) {
            int runningVersion = (int)(INT_PTR)GetPropW(owner, VERSION_PROP);
            bool replace = forceTakeover || runningVersion < myVersion;
            if (!replace || !shutDownRunningInstance(owner, 6000)) {
                PostMessageW(owner, WM_WAKE_EXISTING, 0, 0);
                if (hMutex) CloseHandle(hMutex);
                return 0;
            }
        }
        if (!hMutex) hMutex = CreateMutexW(nullptr, FALSE, kMutexName);
    }

    AppState app;
    g_app = &app;
    app.settings.loadFromRegistry();
    app.physics.applyBubbleSettings(app.settings);
    app.life.reset(nowSeconds());
    const bool wanderTest = commandLineHasFlag(L"--wander-test");
    app.skins.reload();
    app.isElevated = isCurrentProcessElevated();

    // "Always run as administrator": hand over to an elevated copy (one UAC prompt). If the user
    // declines, simply carry on non-elevated.
    if (app.settings.runAsAdmin && !app.isElevated && !noElevate) {
        if (hMutex) { CloseHandle(hMutex); hMutex = nullptr; }
        if (relaunchSelfElevated(L"--takeover --no-elevate")) {
            g_app = nullptr;
            return 0;
        }
        hMutex = CreateMutexW(nullptr, FALSE, kMutexName);
    }

    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    if (getenv("KC_DUMP_SOUND")) {
        auto dump = [](const std::vector<BYTE>& w, const char* path) {
            FILE* f = fopen(path, "wb");
            if (f) { fwrite(w.data(), 1, w.size(), f); fclose(f); }
        };
        dump(tama_sound::clickWav(), "D:\\kaifa\\work\\kurocat-own\\dist\\click.wav");
        dump(tama_sound::purrWav(), "D:\\kaifa\\work\\kurocat-own\\dist\\purr.wav");
    }

    Gdiplus::GdiplusStartupInput gdipInput;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipInput, nullptr);

    // Refresh auto-start exe path if user enabled auto-start and moved Tama.exe
    if (isAutoStartEnabled()) {
        setAutoStartEnabled(true);
    }

    g_lastActivity = "input.keydown";
    app.input.onKeyDown = [&](PhysicalKey k) {
        const auto& held = app.input.activeKeys;
        app.physics.setModifierState(held.count(PhysicalKey::LeftControl) > 0 || held.count(PhysicalKey::RightControl) > 0,
                                      held.count(PhysicalKey::LeftShift) > 0 || held.count(PhysicalKey::RightShift) > 0,
                                      held.count(PhysicalKey::LeftOption) > 0 || held.count(PhysicalKey::RightOption) > 0,
                                      held.count(PhysicalKey::LeftCommand) > 0 || held.count(PhysicalKey::RightCommand) > 0);
        app.physics.triggerKeyDown(k, app.settings);
        app.life.onKeystroke(nowSeconds(), app.physics);
        if (app.settings.soundEnabled) {
            static double lastClick = 0.0;
            double cn = nowSeconds();
            if (cn - lastClick > 0.028) { lastClick = cn; tama_sound::play(tama_sound::clickWav()); }
        }
    };
    app.input.onMouseClick = [&](int btn, bool down) { app.physics.triggerMouseClick(btn, down, app.settings); };
    app.input.onWheel = [&](int delta) { app.physics.triggerWheel(delta, app.settings); };

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = OVERLAY_CLASS;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    // Dedicated hidden tray/menu owner window (NO WS_EX_NOACTIVATE / WS_EX_TRANSPARENT)
    WNDCLASSEXW trayWc = {};
    trayWc.cbSize = sizeof(trayWc);
    trayWc.lpfnWndProc = wndProc;
    trayWc.hInstance = hInst;
    trayWc.lpszClassName = TRAY_OWNER_CLASS;
    RegisterClassExW(&trayWc);

    app.menuOwnerHwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        trayWc.lpszClassName,
        L"TamaTray",
        WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, hInst, nullptr
    );
    if (app.menuOwnerHwnd) {
        SetPropW(app.menuOwnerHwnd, VERSION_PROP, (HANDLE)(INT_PTR)myVersion);
        // When elevated, UIPI would drop messages from the (non-elevated) taskbar and from a
        // re-launched Tama. Explicitly allow the few messages we rely on.
        const UINT allowed[] = { WM_TRAYICON, WM_WAKE_EXISTING, WM_REQUEST_QUIT };
        for (UINT m : allowed) ChangeWindowMessageFilterEx(app.menuOwnerHwnd, m, MSGFLT_ALLOW, nullptr);
        if (g_msgTaskbarCreated) ChangeWindowMessageFilterEx(app.menuOwnerHwnd, g_msgTaskbarCreated, MSGFLT_ALLOW, nullptr);
    }

    int initW = (int)std::round(CatPhysics::CanvasWidth * app.settings.scale);
    int initH = (int)std::round(CatPhysics::CanvasHeight * app.settings.scale);
    int initX = 0, initY = 0;
    if (app.settings.posX != -99999 && app.settings.posY != -99999) {
        initX = app.settings.posX; initY = app.settings.posY;
    } else {
        computeDefaultOrigin(initW, initH, initX, initY);
    }

    DWORD exStyle = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT
                  | (app.settings.obsCaptureMode == 0 ? WS_EX_TOOLWINDOW : 0)
                  | (app.settings.alwaysOnTop ? WS_EX_TOPMOST : 0);

    app.hwnd = CreateWindowExW(
        exStyle,
        wc.lpszClassName,
        L"Tama",
        WS_POPUP,
        initX, initY, initW, initH,
        nullptr, nullptr, hInst, nullptr
    );
    if (!app.hwnd) {
        if (app.menuOwnerHwnd) DestroyWindow(app.menuOwnerHwnd);
        Gdiplus::GdiplusShutdown(gdipToken);
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    applyWindowScaleAndPosition(app, false);
    DragAcceptFiles(app.hwnd, TRUE);   // drop a .kurocat onto the cat to wear it
    allowDropsWhenElevated(app.hwnd);
    app.input.registerRawInput(app.hwnd);
    app.input.installKeyboardHook();
    if (app.settings.obsCaptureMode > 0 && app.settings.obsHideDesktop) {
        applyOBSMode(app);
    }
    registerTrayIcon(app);

    // Win+L / fast-user-switch notifications (see recoverAfterSystemEvent)
    app.sessionNotifyRegistered = WTSRegisterSessionNotification(app.hwnd, NOTIFY_FOR_THIS_SESSION) != FALSE;
    // Foreground changes (games launching) -> re-assert topmost
    app.foregroundHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                         onForegroundChanged, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    // Global shortcut Ctrl+Alt+Shift+P to toggle full click-through anytime!
    if (app.menuOwnerHwnd) {
        RegisterHotKey(app.menuOwnerHwnd, HOTKEY_CLICKTHROUGH_ID, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'P');
        startAsyncUpdateCheck(app.menuOwnerHwnd, false, 2500);
    }

    ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
    if (app.settings.aiBridgeEnabled) launchAiBridge(false);
    app.lastTickTime = nowSeconds();
    tickAndRender(app);
    app.nextFrameTime = nowSeconds() + FRAME_INTERVAL;
    SetTimer(app.hwnd, TIMER_RENDER, 16, nullptr);

    // Frame loop. WM_TIMER is only generated when the queue is empty, so a 1000-8000 Hz gaming mouse
    // (one WM_INPUT per report) could starve it and freeze the cat. Here frames are driven by time:
    // drain messages for at most ~10 ms, then render if a frame is due. WM_TIMER still calls
    // renderIfDue() so the cat keeps animating inside menus / message boxes (their own modal loops).
    MSG msg = {};
    int exitCode = 0;
    bool running = true;
    while (running) {
        double now = nowSeconds();
        double intervalNow = desiredFrameInterval(app, now);
        double waitSec = (app.isVisible && !app.hiddenByFullscreen) ? std::max(0.0, app.nextFrameTime - now) : 0.25;
        if (waitSec > intervalNow) waitSec = intervalNow;   // 不睡过头
        if (waitSec > 0.0) {
            MsgWaitForMultipleObjectsEx(0, nullptr, (DWORD)(waitSec * 1000.0), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        double drainUntil = nowSeconds() + 0.010;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                exitCode = (int)msg.wParam;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (nowSeconds() > drainUntil) break;
        }
        if (!running) break;
        if (wanderTest) {
            static double lastTestWander = 0.0;
            static FILE* wtf = nullptr;
            if (!wtf) wtf = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\wander-test.log", "w");
            double wn2 = nowSeconds();
            RECT wr2{}; GetWindowRect(app.hwnd, &wr2);
            if (wtf) { fprintf(wtf, "t=%.1f rect=(%d,%d) wandering=%d\n", wn2, (int)wr2.left, (int)wr2.top, app.wandering ? 1 : 0); fflush(wtf); }
            if (wn2 - lastTestWander > 3.0) { lastTestWander = wn2; moveWindowRandomly(app); }
        }
        renderIfDue(app);
        housekeeping(app);
    }

    g_app = nullptr;
    Gdiplus::GdiplusShutdown(gdipToken);
    if (hMutex) CloseHandle(hMutex);
    return exitCode;
}
void moveWindowRandomly(AppState& app);


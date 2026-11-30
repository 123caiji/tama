#pragma once
// CatLife.hpp — Tama 的生活层：把「时间 / 天气 / 键盘输入量」变成可感知的状态，
// 驱动饥饿、吃猫粮、不忿/生气、天气闲聊等自发台词。
//
// 设计约束（与 CatPhysics 保持一致）：
//   * 纯本地、零依赖：不引入 JSON 库，天气用 WinHTTP 抓 https 后做最小字段解析；
//   * 台词全部内置，且带「最近说过就避开」的去重窗口，避免来来回回就那几句；
//   * 所有对外说话都走 CatPhysics::triggerSay()，不绕过气泡/设置开关。
//
// 依赖：必须在本文件中假定 CatPhysics / CatSettings 已定义（main.cpp 里在 CatPhysics.hpp 之后 include）。

#ifndef TAMA_LIFE_HPP
#define TAMA_LIFE_HPP

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <deque>
#include <initializer_list>
#include <string>
#include <vector>

namespace tama_life {

// ---------------------------------------------------------------- 天气

enum WxKind {
    WX_UNKNOWN = 0,
    WX_CLEAR,
    WX_CLOUD,
    WX_RAIN,
    WX_SNOW,
    WX_THUNDER,
    WX_FOG
};

struct Weather {
    bool   valid  = false;
    WxKind kind   = WX_UNKNOWN;
    int    tempC  = 0;
    bool   isDay  = true;
};

// ---- 极简 HTTPS GET（只取 body，够解析用）----
inline bool lifeHttpGet(const wchar_t* host, const wchar_t* path, std::string& out, DWORD timeoutMs = 6000) {
    out.clear();
    HINTERNET session = WinHttpOpen(L"curl/8.0 (Tama)", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpSetTimeouts(session, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs);
    DWORD protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof(protos));
    HINTERNET conn = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!conn) { WinHttpCloseHandle(session); return false; }
    HINTERNET req = WinHttpOpenRequest(conn, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    bool ok = false;
    if (req) {
        if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(req, nullptr)) {
            DWORD status = 0, sz = sizeof(status);
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
            if (status == 200) {
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(req, &avail) && avail > 0 && out.size() < 512 * 1024) {
                    std::string buf(avail, '\0');
                    DWORD read = 0;
                    if (!WinHttpReadData(req, &buf[0], avail, &read) || read == 0) break;
                    out.append(buf.data(), read);
                }
                ok = !out.empty();
            }
        }
        WinHttpCloseHandle(req);
    }
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return ok;
}

// ---- JSON 里的整数 / 浮点取字段（只处理 "key": value 这一种形态）----
inline bool lifeJsonNumber(const std::string& s, const char* key, double& out) {
    std::string pat = std::string("\"") + key + "\"";
    size_t p = s.find(pat);
    if (p == std::string::npos) return false;
    p = s.find(':', p + pat.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
    bool quoted = (p < s.size() && s[p] == '"');
    if (quoted) ++p;
    char* end = nullptr;
    double v = strtod(s.c_str() + p, &end);
    if (end == s.c_str() + p) return false;
    out = v;
    return true;
}

inline WxKind lifeWxFromWttr(int code) {
    // WWO weather code
    if (code == 113) return WX_CLEAR;
    if (code == 116 || code == 119) return WX_CLOUD;
    if (code == 122 || code == 143 || code == 248 || code == 260) return WX_CLOUD;
    if (code == 200 || code == 386 || code == 389 || code == 392 || code == 395) return WX_THUNDER;
    if (code == 179 || code == 182 || code == 185 || code == 227 || code == 230 ||
        code == 320 || code == 323 || code == 326 || code == 329 || code == 332 ||
        code == 335 || code == 338 || code == 350 || code == 368 || code == 371 ||
        code == 374 || code == 377)
        return WX_SNOW;
    if (code >= 176 && code <= 359) return WX_RAIN;
    return WX_CLOUD;
}

inline WxKind lifeWxFromOpenMeteo(int code) {
    if (code == 0) return WX_CLEAR;
    if (code == 1 || code == 2) return WX_CLEAR;
    if (code == 3) return WX_CLOUD;
    if (code == 45 || code == 48) return WX_FOG;
    if (code >= 51 && code <= 67) return WX_RAIN;
    if (code >= 71 && code <= 77) return WX_SNOW;
    if (code >= 80 && code <= 82) return WX_RAIN;
    if (code == 85 || code == 86) return WX_SNOW;
    if (code >= 95 && code <= 99) return WX_THUNDER;
    return WX_CLOUD;
}

// 先按出口 IP 自动定位（wttr.in），拿不到再退回固定坐标（open-meteo）
inline Weather lifeFetchWeather() {
    Weather w;
    std::string body;
    if (lifeHttpGet(L"wttr.in", L"/?format=j1", body)) {
        double code = -1, temp = 0;
        if (lifeJsonNumber(body, "weatherCode", code) && lifeJsonNumber(body, "temp_C", temp)) {
            w.valid = true;
            w.kind  = lifeWxFromWttr((int)code);
            w.tempC = (int)std::lround(temp);
            if (body.find("\"isdaytime\": \"no\"") != std::string::npos) w.isDay = false;
            return w;
        }
    }
    body.clear();
    if (lifeHttpGet(L"api.open-meteo.com",
                    L"/v1/forecast?latitude=39.90&longitude=116.40&current_weather=true", body)) {
        double code = -1, temp = 0;
        if (lifeJsonNumber(body, "weathercode", code) && lifeJsonNumber(body, "temperature", temp)) {
            w.valid = true;
            w.kind  = lifeWxFromOpenMeteo((int)code);
            w.tempC = (int)std::lround(temp);
            double isDay = 1;
            if (lifeJsonNumber(body, "is_day", isDay)) w.isDay = isDay > 0.5;
        }
    }
    return w;
}

// ---------------------------------------------------------------- 生活引擎

struct Engine {
    // ---- 节奏 ----
    double clock         = 0.0;    // 单调秒（nowSeconds 同源）
    double nextTalk      = 0.0;    // 下一次自发说话
    double lastTalk      = -1e9;

    // ---- 键盘 ----
    std::deque<double> keyTimes;   // 近 60 秒击键时刻
    double lastKeyAt     = -1e9;
    double typingSince   = -1.0;   // 本轮连续打字起点
    double lastSitSay    = -1e9;
    int    totalKeys     = 0;

    // ---- 饥饿 / 猫粮 ----
    bool   hungryNotified = false;
    bool   starvingNotified = false;
    double lastFedAt      = -1e9;
    double lastHungrySay  = -1e9;
    int    feedCount      = 0;

    // ---- 情绪 ----
    float  sulk = 0.0f;            // 不忿 0..1
    double lastSulkSay   = -1e9;
    int    clickCount    = 0;
    double lastClickAt   = -1e9;

    // ---- 天气（跨线程只共享原子量，不引入锁依赖）----
    std::atomic<bool> wxValid{false};
    std::atomic<int>  wxKind{0};
    std::atomic<int>  wxTemp{0};
    std::atomic<bool> wxBusy{false};
    std::atomic<bool> wxFresh{false};
    double nextPoll      = 0.0;
    double lastWxSay     = -1e9;
    bool   weatherEnabled = true;
    bool   talkEnabled    = true;

    // ---- 台词去重 ----
    std::deque<std::wstring> recent;
    int saidCount = 0;

    // ---- 可选调试日志：仅当环境变量 KC_LIFE_LOG 指向文件时才写，正常使用零开销 ----
    FILE* logFile  = nullptr;
    bool  logTried = false;
    void logLine(const char* fmt, ...) {
        if (!logTried) {
            logTried = true;
            const char* p = std::getenv("KC_LIFE_LOG");
            if (p && *p) logFile = std::fopen(p, "a");
        }
        if (!logFile) return;
        SYSTEMTIME st{};
        GetLocalTime(&st);
        std::fprintf(logFile, "[%02d:%02d:%02d] ", (int)st.wHour, (int)st.wMinute, (int)st.wSecond);
        va_list ap;
        va_start(ap, fmt);
        std::vfprintf(logFile, fmt, ap);
        va_end(ap);
        std::fputc('\n', logFile);
        std::fflush(logFile);
    }

    void reset(double now) {
        clock       = now;
        nextTalk    = now + 4.0;      // 启动几秒后先打个招呼
        nextPoll    = now + 1.0;      // 天气尽快抓一次
        lastKeyAt   = now;
        typingSince = -1.0;
        hungryNotified = false;
        starvingNotified = false;
        sulk = 0.0f;
    }

    // ------------------------------------------------ 台词选择（避开最近说过的）
    std::wstring pick(std::initializer_list<const wchar_t*> items) {
        std::vector<std::wstring> pool;
        for (const wchar_t* s : items) {
            if (!s) continue;
            std::wstring t(s);
            bool used = false;
            for (const auto& r : recent)
                if (r == t) { used = true; break; }
            if (!used) pool.push_back(t);
        }
        if (pool.empty()) {
            for (const wchar_t* s : items) if (s) pool.push_back(std::wstring(s));
            recent.clear();
        }
        if (pool.empty()) return std::wstring();
        size_t i = (size_t)(rand() % (int)pool.size());
        return pool[i];
    }

    void say(CatPhysics& ph, const std::wstring& text, double now) {
        if (text.empty()) return;
        {
            char u8[1024] = {0};
            int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), u8, 1023, nullptr, nullptr);
            if (n > 0) u8[n] = 0;
            logLine("say(%d): %s", (int)text.size(), u8);
        }
        ph.triggerSay(text);
        lastTalk = now;
        ++saidCount;
        recent.push_back(text);
        while (recent.size() > 16) recent.pop_front();
    }

    // ------------------------------------------------ 时间段
    static int hourOfDay() {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        return (int)st.wHour;
    }
    static bool isWeekend() {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        return st.wDayOfWeek == 0 || st.wDayOfWeek == 6;
    }

    std::wstring timeLine() {
        int h = hourOfDay();
        if (h >= 5 && h < 9)
            return pick({L"早上好，今天先干最难的那件事",
                         L"早，咖啡喝了吗",
                         L"清晨脑子最清楚，别浪费在群里",
                         L"这个点起来，算你有出息",
                         L"早上第一件事：把昨天没关的窗口关了"});
        if (h >= 9 && h < 12)
            return pick({L"上午效率最高，别刷手机了",
                         L"这段代码一看就快出事了",
                         L"先把主要的写完，再折腾细节",
                         L"手速还行，保持住",
                         L"上午别开会，开了就没了"});
        if (h >= 12 && h < 14)
            return pick({L"中午了，饭别拖",
                         L"吃完眯二十分钟，下午能顶两个人",
                         L"午饭不吃的下午会很难熬",
                         L"这会儿还在敲，食堂都没人了"});
        if (h >= 14 && h < 18)
            return pick({L"下午三点是最困的时候，起来走两步",
                         L"这个点喝口水比改代码有用",
                         L"腰不酸吗，站起来伸一下",
                         L"下午适合干杂活，不适合想架构"});
        if (h >= 18 && h < 20)
            return pick({L"天黑了，今天差不多可以收了",
                         L"收个尾，剩下的 bug 明天再想",
                         L"该吃饭了，别拿咖啡当饭"});
        if (h >= 20 && h < 23)
            return pick({L"晚上还敲，是真爱",
                         L"早点收工，我在桌上等你",
                         L"这个点写的代码，最好写个注释给明天的自己",
                         L"夜里安静，适合清 TODO"});
        return pick({L"几点了还不睡，明天你会恨现在的自己",
                     L"深夜写的代码，明天的你自己都看不懂",
                     L"再不睡我就要趴键盘上了",
                     L"这个点了，能明天做的都别现在做",
                     L"熬夜一时爽，编译火葬场"});
    }

    // ------------------------------------------------ 天气台词
    std::wstring weatherLine(const Weather& w) {
        if (!w.valid) return std::wstring();
        wchar_t buf[128];
        switch (w.kind) {
            case WX_RAIN:
                return pick({L"外面在下雨，出门记得带伞",
                             L"雨声挺配打字的",
                             L"下雨路滑，走慢点",
                             L"这天气最适合窝着写代码"});
            case WX_THUNDER:
                return pick({L"外面打雷了，别乱拔插头",
                             L"雷雨天，机房那边最好看一眼",
                             L"打雷了，笔记先保存一下"});
            case WX_SNOW:
                return pick({L"下雪了，窗户上都是白点",
                             L"这种天适合窝着，不适合出门",
                             L"雪天路滑，回去早点"});
            case WX_FOG:
                return pick({L"外面起雾了，开车慢点", L"雾大，能见度不高，别急"});
            case WX_CLEAR:
                if (w.tempC >= 33) {
                    swprintf(buf, 128, L"外面 %d 度，出去就是受罪", w.tempC);
                    return std::wstring(buf);
                }
                if (w.tempC <= 0) {
                    swprintf(buf, 128, L"外面 %d 度，出门记得加衣服", w.tempC);
                    return std::wstring(buf);
                }
                return pick({L"外面晴，晒晒太阳挺好",
                             L"天晴了，心情也该跟着晴",
                             L"这天气适合出去吃个饭"});
            case WX_CLOUD:
                if (w.tempC <= 0) {
                    swprintf(buf, 128, L"外面 %d 度，冷得有点过分", w.tempC);
                    return std::wstring(buf);
                }
                return pick({L"外面阴着，说不上好也说不上坏",
                             L"天灰灰的，适合干活不适合出门"});
            default:
                break;
        }
        return std::wstring();
    }

    // ------------------------------------------------ 外部事件
    void onKeystroke(double now, CatPhysics& ph) {
        clock = now;
        // 很久没动之后的第一下：先打个招呼
        if (now - lastKeyAt > 900.0) {
            if (talkEnabled && now - lastTalk > 60.0) {
                say(ph, pick({L"回来了，刚才去哪儿了",
                              L"半天没动静，我以为你走了",
                              L"终于动了，键盘都快长灰",
                              L"还以为你把我忘了"}), now);
            }
            typingSince = now;
        }
        lastKeyAt = now;
        if (typingSince < 0.0) typingSince = now;
        keyTimes.push_back(now);
        while (!keyTimes.empty() && now - keyTimes.front() > 60.0) keyTimes.pop_front();
        ++totalKeys;

        // 打字消耗精力（比自然衰减快，但不至于一下就饿）
        ph.energy = std::max(0.0f, ph.energy - 0.000035f);
    }

    void onClick(double now) {
        clock = now;
        ++clickCount;
        lastClickAt = now;
    }

    void onFed(double now) {
        clock = now;
        lastFedAt = now;
        ++feedCount;
        hungryNotified = false;
        starvingNotified = false;
        sulk = std::max(0.0f, sulk - 0.6f);
    }

    // ------------------------------------------------ 天气线程
    static DWORD WINAPI wxThreadProc(LPVOID self) {
        Engine* e = (Engine*)self;
        Weather w = lifeFetchWeather();
        e->logLine("weather fetch: valid=%d kind=%d temp=%d", (int)w.valid, (int)w.kind, (int)w.tempC);
        if (w.valid) {
            e->wxKind = (int)w.kind;
            e->wxTemp = w.tempC;
            e->wxValid = true;
            e->wxFresh = true;
        }
        e->wxBusy = false;
        return 0;
    }

    void pollWeatherIfDue(double now) {
        if (!weatherEnabled) return;
        if (now < nextPoll) return;
        if (wxBusy.load()) return;
        nextPoll = now + 1800.0;   // 半小时一次
        wxBusy = true;
        HANDLE h = CreateThread(nullptr, 0, &Engine::wxThreadProc, this, 0, nullptr);
        if (h) CloseHandle(h);
        else wxBusy = false;       // 起不来就别卡住
    }

    // ------------------------------------------------ 每帧
    void tick(double now, double dt, CatPhysics& ph, const CatSettings& s) {
        clock = now;
        energySnapshot = ph.energy;
        talkEnabled    = s.lifeTalkEnabled;
        weatherEnabled = s.weatherSenseEnabled;
        static bool energyInitTried = false;
        if (!energyInitTried) {
            energyInitTried = true;
            const char* e0 = std::getenv("KC_LIFE_ENERGY");   // 调试钩子：指定初始精力，便于验证饥饿台词
            if (e0 && *e0) {
                double v0 = std::atof(e0);
                if (v0 >= 0.0 && v0 <= 1.0) ph.energy = (float)v0;
            }
        }
        static double lastDiag = -1.0e9;
        if (now - lastDiag > 5.0) {
            lastDiag = now;
            logLine("tick: energy=%.2f kpm=%d sulk=%.2f talk=%d nextTalkIn=%.1f",
                    ph.energy, (int)keyTimes.size(), sulk, (int)talkEnabled, nextTalk - now);
        }
        if (!talkEnabled) return;
        if (!s.bubbleEnabled) return;

        pollWeatherIfDue(now);
        static bool keysInitTried = false;
        if (!keysInitTried) {
            keysInitTried = true;
            const char* kn = std::getenv("KC_LIFE_KEYS");     // 调试钩子：注入击键量，便于验证不忿台词
            if (kn && *kn) {
                int n0 = std::atoi(kn);
                for (int i = 0; i < n0 && i < 900; ++i) keyTimes.push_back(now);
            }
        }
        while (!keyTimes.empty() && now - keyTimes.front() > 60.0) keyTimes.pop_front();

        const float energy = std::clamp(ph.energy, 0.0f, 1.0f);
        if (ph.sleepiness > 0.88f) return;   // 睡着了不吵

        // --- 狂敲 → 不忿
        const int kpm = (int)keyTimes.size();
        bool fedRecently = (now - lastFedAt) < 90.0;
        if (kpm >= 240) sulk = std::min(1.0f, sulk + (float)dt * (energy < 0.3f ? 0.55f : 0.34f));
        else           sulk = std::max(0.0f, sulk - (float)dt * 0.22f);

        if (sulk > 0.62f && now - lastSulkSay > 150.0) {
            lastSulkSay = now;
            sulk = 0.3f;
            say(ph, pick({L"慢点敲，键盘要散架了",
                          L"急什么，越急越出 bug",
                          L"手劲这么大，键盘欠你钱？",
                          L"轻点，我耳朵疼",
                          L"这个速度，是在跟谁吵架",
                          L"敲这么快，脑子跟上了吗",
                          L"再这么敲我就去键盘上躺着了"}), now);
            return;
        }

        // --- 饿：两级提醒
        if (energy < 0.30f && !hungryNotified && now - lastHungrySay > 240.0) {
            hungryNotified = true;
            lastHungrySay = now;
            say(ph, pick({L"我碗空了，你看着办",
                          L"再不给点吃的，我就趴平了",
                          L"有点饿，能来袋猫粮吗",
                          L"你看我一眼，是不是该喂了",
                          L"饿着的时候效率都不高，你也是",
                          L"碗都见底了，你在等我啃空气？"}), now);
            return;
        }
        if (energy < 0.12f && !starvingNotified) {
            starvingNotified = true;
            say(ph, pick({L"真的饿了，说话都没力气",
                          L"行吧，我躺平了，等你良心发现",
                          L"没力气踩键盘了"}), now);
            return;
        }
        if (energy > 0.55f) { hungryNotified = false; starvingNotified = false; }

        // --- 刚被喂过
        if (fedRecently && feedCount > 0 && now - lastFedAt < 6.0 && now - lastTalk > 3.0) {
            say(ph, pick({L"这顿可以，谢谢你",
                          L"吃饱了，继续盯你干活",
                          L"猫粮和小鱼干我都收",
                          L"满意，尾巴都翘起来了",
                          L"吃饱就想睡，别拦我"}), now);
            return;
        }

        // --- 天气：新数据到手，隔一阵说一次
        if (wxFresh.exchange(false)) {
            Weather w;
            w.valid = wxValid.load();
            w.kind  = (WxKind)wxKind.load();
            w.tempC = wxTemp.load();
            if (w.valid && now - lastWxSay > 1800.0 && (rand() % 100) < 70) {
                std::wstring line = weatherLine(w);
                if (!line.empty()) {
                    lastWxSay = now;
                    say(ph, line, now);
                    return;
                }
            }
        }

        // --- 久坐 / 连续打字
        if (typingSince > 0.0 && now - typingSince > 1500.0 && now - lastSitSay > 1500.0 && kpm > 20) {
            lastSitSay = now;
            typingSince = now;
            say(ph, pick({L"敲了这么久，脖子不酸吗",
                          L"起来拉伸一下，三十秒就够",
                          L"你已经连着坐很久了",
                          L"休息不是偷懒，是续航",
                          L"站起来，我看你走两步"}), now);
            return;
        }
        if (typingSince > 0.0 && now - lastKeyAt > 300.0) typingSince = -1.0;

        // --- 到点自发说话
        if (now < nextTalk) return;

        int roll = rand() % 100;
        std::wstring line;
        if (roll < 45) {
            line = timeLine();
        } else if (roll < 70) {
            line = pick({L"这个 bug 你盯了挺久了",
                         L"先跑一遍看看，别硬猜",
                         L"要不要把日志打开看看",
                         L"注释写了吗",
                         L"这段能更简单点",
                         L"提交前记得看一眼 diff",
                         L"改完先编译，别一次改十个文件",
                         L"分支切对了吗",
                         L"变量名起成这样，三个月后你还认识吗",
                         L"复制粘贴之前先想一秒",
                         L"报错信息读完了吗，第一条通常就是答案",
                         L"能跑就别乱动了，真别动",
                         L"这个函数是不是太长了",
                         L"先把能复现的步骤写下来",
                         L"你改的是这里，坏的是别处",
                         L"提交信息写清楚点，别写 fix",
                         L"本地跑通不代表线上跑通",
                         L"删代码比写代码更需要勇气",
                         L"这块我看你翻来覆去改了三遍",
                         L"想不清楚就先睡，醒了就想清楚了"});
        } else if (roll < 88) {
            line = pick({L"喝口水",
                         L"眼睛离屏幕远点",
                         L"手别一直挂着，放下来松松",
                         L"我在这儿，有事喊我",
                         L"桌面比脸还干净",
                         L"安静得有点可疑",
                         L"摸会儿鱼不丢人",
                         L"坐太久了吧，起来晃两分钟",
                         L"脖子别前伸，看着像要进屏幕",
                         L"歌单循环到第几遍了",
                         L"窗口开这么多，你眼睛几个屏啊",
                         L"记得眨眼，人不是靠盯屏活的",
                         L"桌上有没有能吃的东西，我是说真的",
                         L"深呼吸一次，别叹气",
                         L"这一小时你一句话没说",
                         L"杯子空了，去接水"});
        } else {
            line = isWeekend() ? pick({L"周末还开电脑，敬业",
                                       L"周末就别想着优化了",
                                       L"今天是休息日，你确定要开这个项目？",
                                       L"周末修 bug，周一还得修一遍",
                                       L"关掉吧，我在桌面待着也一样",
                                       L"休息日也想代码，你是真的爱"})
                               : pick({L"今天还有一堆事，先干最难的那件",
                                       L"别一次开八个窗口",
                                       L"任务列表清一下，会舒服很多",
                                       L"先把最烦的那件事解决，剩下的都轻",
                                       L"今天要不先定一个小目标，能交付的那种",
                                       L"会议多的话就别硬挤深活了"});
        logLine("pick: roll=%d len=%d", roll, (int)line.size());
        if (!line.empty()) say(ph, line, now);
        nextTalk = now + 60.0 + (double)(rand() % 120) + (energy < 0.35f ? -20.0 : 0.0);
        if (nextTalk < now + 40.0) nextTalk = now + 40.0;
    }

    // ------------------------------------------------ 状态摘要（托盘菜单/气泡用）
    std::wstring statusLine(bool en) const {
        int kpm = (int)keyTimes.size();
        int hungerPct = (int)std::lround((1.0f - std::clamp(energySnapshot, 0.0f, 1.0f)) * 100.0f);
        wchar_t buf[256];
        if (en) {
            swprintf(buf, 256, L"keystrokes %d/min | hunger %d%% | mood %s", kpm, hungerPct,
                     sulk > 0.55f ? L"grumpy" : (hungerPct > 70 ? L"hungry" : L"calm"));
        } else {
            swprintf(buf, 256, L"击键 %d/分 · 饿度 %d%% · 心情 %s", kpm, hungerPct,
                     sulk > 0.55f ? L"不忿" : (hungerPct > 70 ? L"饿" : L"平静"));
        }
        std::wstring out(buf);
        Weather w;
        w.valid = wxValid.load();
        w.kind  = (WxKind)wxKind.load();
        w.tempC = wxTemp.load();
        if (w.valid) {
            const wchar_t* kindZh[] = {L"未知", L"晴", L"多云", L"雨", L"雪", L"雷", L"雾"};
            const wchar_t* kindEn[] = {L"unknown", L"clear", L"cloudy", L"rain", L"snow", L"storm", L"fog"};
            swprintf(buf, 256, en ? L" | weather %s %dC" : L" | 天气 %s %d℃",
                     en ? kindEn[w.kind] : kindZh[w.kind], w.tempC);
            out += buf;
        }
        return out;
    }

    void syncEnergy(const CatPhysics& ph) { energySnapshot = ph.energy; }

    float energySnapshot = 1.0f;
};

}  // namespace tama_life

#endif  // TAMA_LIFE_HPP

#pragma once
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <string>
#include <vector>
#include <unordered_map>
#include <random>
#include <algorithm>
#include "KeyMap.hpp"
#include "InputEngine.hpp"

enum class CatCoatTheme : int {
    ClassicBlack = 0,
    Siamese = 1,
    Shorthair = 2,
    OrangeWhite = 3,
    Dazed = 4,
    Tabby = 5
};

enum class KeyboardTheme : int {
    ClassicMilk = 0,
    MidnightHacker = 1,
    RetroCream = 2
};

enum class EyeColorTheme : int {
    NeonChartreuse = 0,
    SiameseBlue = 1,
    WarmAmber = 2,
    IceCyan = 3,
    SoftAmber = 4,
    ReferenceHazel = 5,
    OliveGold = 6
};

struct CatSettings {
    bool showKeyBadges = true;
    bool showMouseBadges = true;
    bool showKeyLegends = true;
    bool footEasterEgg = true;
    bool tailEasterEgg = true;
    bool keyboardMarquee = true;
    int obsCaptureMode = 0; // 0 = off, 1 = OBS transparent window capture, 2 = OBS green screen (#00FF00)
    bool obsHideDesktop = false;
    bool autoHideFullscreen = false;
    int tabletMode = 0; // 0 = auto-detect tablet/stylus, 1 = always tablet, 2 = always mouse
    bool flipHorizontal = false;
    bool isEnglish = false;
    bool isEditMode = false; // runtime-only interactive resize & flip box
    bool petInteraction = true;
    bool fullClickThrough = false;
    bool alwaysOnTop = true;
    bool runAsAdmin = false; // relaunch elevated so keys typed into admin-level apps/games are visible (UIPI)
    float scale = 1.0f;
    CatCoatTheme coatTheme = CatCoatTheme::ClassicBlack;
    KeyboardTheme keyboardTheme = KeyboardTheme::ClassicMilk;
    EyeColorTheme eyeTheme = EyeColorTheme::NeonChartreuse;
    // Content id (16 hex chars) of the imported .kurocat skin in use; empty = the built-in coatTheme.
    std::string customSkin;
    int posX = -99999;
    int posY = -99999;

    // ---- 提醒（第 1 层：纯本地定时）----
    bool remindRestEnabled = true;    // 长时间打字 → 提醒休息
    int  remindRestMinutes = 45;      // 连续打字多久提醒
    bool remindWaterEnabled = false;  // 喝水提醒
    int  remindWaterMinutes = 60;     // 喝水间隔
    bool wanderEnabled = true;       // 空闲时自己溜达（默认关，避免被误认为闪退）
    bool soundEnabled = true;         // 轻音效（按键「哒」/ 呼噜），音量很低
    bool remindSitEnabled = true;     // 久坐提醒（无输入也算在座）
    int  remindSitMinutes = 60;

    // ---- 气泡对话（设置面板可调）----
    bool bubbleEnabled      = true;  // 气泡总开关
    int  bubbleStyleMode    = 0;     // 0 卡片 1 极简（无底色）2 暗色
    int  bubbleFontSizeMode = 1;     // 0 小 1 中 2 大
    int  bubbleHoldMode     = 1;     // 0 短 1 标准 2 长
    bool bubbleShowStatus   = true;  // 状态变化时弹气泡
    bool bubbleShowDetail   = true;  // 状态气泡里显示工具 / 文件详情
    bool bubbleShowKeys     = true;  // 按键 / 摸猫碎碎念气泡
    // ---- 外部 AI 桥（设置面板可配；密钥落在 %APPDATA%\Tama\ai.json，不进注册表/仓库）----
    bool aiBridgeEnabled    = false; // 随 Tama 启动自动运行 AI 桥
    int  aiStylePreset      = 0;     // 0 简洁 1 毒舌 2 温柔 3 工作狂
    // ---- 生活层（时间 / 天气 / 键盘输入量 → 饥饿 / 情绪 / 自发说话）----
    bool lifeTalkEnabled     = true; // 允许它按环境自己找话说
    bool weatherSenseEnabled = true; // 读取天气（联网失败时静默跳过）

    void loadFromRegistry() {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Tama", 0, KEY_READ, &hKey) != ERROR_SUCCESS) return;
        auto readDword = [&](const wchar_t* name, DWORD defVal) -> DWORD {
            DWORD val = defVal, sz = sizeof(val);
            if (RegQueryValueExW(hKey, name, nullptr, nullptr, (LPBYTE)&val, &sz) == ERROR_SUCCESS) return val;
            return defVal;
        };
        showKeyBadges    = readDword(L"ShowKeyBadges", 1) != 0;
        showMouseBadges  = readDword(L"ShowMouseBadges", 1) != 0;
        showKeyLegends   = readDword(L"ShowKeyLegends", 1) != 0;
        footEasterEgg    = readDword(L"FootEasterEgg", 1) != 0;
        tailEasterEgg    = readDword(L"TailEasterEgg", 1) != 0;
        keyboardMarquee  = readDword(L"KeyboardMarquee", 1) != 0;
        obsCaptureMode   = std::clamp((int)readDword(L"OBSCaptureMode", 0), 0, 2);
        obsHideDesktop   = readDword(L"OBSHideDesktop", 0) != 0;
        autoHideFullscreen = readDword(L"AutoHideFullscreen", 0) != 0;
        tabletMode       = std::clamp((int)readDword(L"TabletMode", 0), 0, 2);
        flipHorizontal   = readDword(L"FlipHorizontal", 0) != 0;
        isEnglish        = readDword(L"LanguageEnglish", 0) != 0;
        petInteraction   = readDword(L"PetInteraction", 1) != 0;
        fullClickThrough = readDword(L"FullClickThrough", 0) != 0;
        alwaysOnTop      = readDword(L"AlwaysOnTop", 1) != 0;
        runAsAdmin       = readDword(L"RunAsAdmin", 0) != 0;
        scale            = std::clamp((float)readDword(L"ScalePct", 100) / 100.0f, 0.5f, 2.0f);
        coatTheme        = (CatCoatTheme)std::clamp((int)readDword(L"CoatTheme", 0), 0, static_cast<int>(CatCoatTheme::Tabby));
        keyboardTheme    = (KeyboardTheme)std::clamp((int)readDword(L"KeyboardTheme", 0), 0, 2);
        eyeTheme         = (EyeColorTheme)std::clamp((int)readDword(L"EyeTheme", 0), 0, (int)EyeColorTheme::OliveGold);
        {
            wchar_t buf[32] = {0};
            DWORD type = 0, sz = sizeof(buf) - sizeof(wchar_t);
            customSkin.clear();
            if (RegQueryValueExW(hKey, L"CustomSkin", nullptr, &type, (LPBYTE)buf, &sz) == ERROR_SUCCESS && type == REG_SZ) {
                for (int i = 0; buf[i] && i < 16; ++i) {
                    wchar_t c = buf[i];
                    if (!((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f'))) { customSkin.clear(); break; }
                    customSkin += (char)c;
                }
                if (customSkin.size() != 16) customSkin.clear();
            }
        }
        remindRestEnabled  = readDword(L"RemindRest", 1) != 0;
    remindRestMinutes  = std::clamp((int)readDword(L"RemindRestMin", 45), 5, 240);
    remindWaterEnabled = readDword(L"RemindWater", 0) != 0;
    remindWaterMinutes = std::clamp((int)readDword(L"RemindWaterMin", 60), 5, 240);
    wanderEnabled     = readDword(L"WanderEnabled", 1) != 0;
    soundEnabled       = readDword(L"SoundEnabled", 1) != 0;
    remindSitEnabled   = readDword(L"RemindSit", 1) != 0;
    remindSitMinutes   = std::clamp((int)readDword(L"RemindSitMin", 60), 5, 240);
    bubbleEnabled      = readDword(L"BubbleEnabled", 1) != 0;
    bubbleStyleMode    = std::clamp((int)readDword(L"BubbleStyle", 0), 0, 2);
    bubbleFontSizeMode = std::clamp((int)readDword(L"BubbleFont", 1), 0, 2);
    bubbleHoldMode     = std::clamp((int)readDword(L"BubbleHold", 1), 0, 2);
    bubbleShowStatus   = readDword(L"BubbleStatus", 1) != 0;
    bubbleShowDetail   = readDword(L"BubbleDetail", 1) != 0;
    bubbleShowKeys     = readDword(L"BubbleKeys", 1) != 0;
    aiBridgeEnabled    = readDword(L"AiBridge", 0) != 0;
    aiStylePreset      = std::clamp((int)readDword(L"AiStyle", 0), 0, 3);
    lifeTalkEnabled     = readDword(L"LifeTalk", 1) != 0;
    weatherSenseEnabled = readDword(L"WeatherSense", 1) != 0;
    DWORD hasPos     = readDword(L"HasPos", 0);
        if (hasPos) {
            posX = (int)readDword(L"PosX", 0);
            posY = (int)readDword(L"PosY", 0);
        }
        RegCloseKey(hKey);
    }

    void saveToRegistry() const {
        HKEY hKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Tama", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) return;
        auto writeDword = [&](const wchar_t* name, DWORD val) {
            RegSetValueExW(hKey, name, 0, REG_DWORD, (const BYTE*)&val, sizeof(val));
        };
        writeDword(L"ShowKeyBadges", showKeyBadges ? 1 : 0);
        writeDword(L"ShowMouseBadges", showMouseBadges ? 1 : 0);
        writeDword(L"ShowKeyLegends", showKeyLegends ? 1 : 0);
        writeDword(L"FootEasterEgg", footEasterEgg ? 1 : 0);
        writeDword(L"TailEasterEgg", tailEasterEgg ? 1 : 0);
        writeDword(L"KeyboardMarquee", keyboardMarquee ? 1 : 0);
        writeDword(L"OBSCaptureMode", (DWORD)obsCaptureMode);
        writeDword(L"OBSHideDesktop", obsHideDesktop ? 1 : 0);
        writeDword(L"AutoHideFullscreen", autoHideFullscreen ? 1 : 0);
        writeDword(L"TabletMode", (DWORD)tabletMode);
        writeDword(L"FlipHorizontal", flipHorizontal ? 1 : 0);
        writeDword(L"LanguageEnglish", isEnglish ? 1 : 0);
        writeDword(L"PetInteraction", petInteraction ? 1 : 0);
        writeDword(L"FullClickThrough", fullClickThrough ? 1 : 0);
        writeDword(L"AlwaysOnTop", alwaysOnTop ? 1 : 0);
        writeDword(L"RunAsAdmin", runAsAdmin ? 1 : 0);
        writeDword(L"ScalePct", (DWORD)(scale * 100.0f + 0.5f));
        writeDword(L"CoatTheme", (DWORD)coatTheme);
        writeDword(L"KeyboardTheme", (DWORD)keyboardTheme);
        writeDword(L"EyeTheme", (DWORD)eyeTheme);
        {
            std::wstring id(customSkin.begin(), customSkin.end());
            RegSetValueExW(hKey, L"CustomSkin", 0, REG_SZ, (const BYTE*)id.c_str(), (DWORD)((id.size() + 1) * sizeof(wchar_t)));
        }
        // 提醒 / 音效 / 气泡 / AI 开关与窗口位置无关：原先被误放进 HasPos 分支里，
        // 首次运行（还没有保存过位置）时这些设置写不进去，这里移出来一并保存。
        writeDword(L"RemindRest", remindRestEnabled ? 1 : 0);
        writeDword(L"RemindRestMin", (DWORD)remindRestMinutes);
        writeDword(L"RemindWater", remindWaterEnabled ? 1 : 0);
        writeDword(L"RemindWaterMin", (DWORD)remindWaterMinutes);
        writeDword(L"WanderEnabled", wanderEnabled ? 1 : 0);
        writeDword(L"SoundEnabled", soundEnabled ? 1 : 0);
        writeDword(L"RemindSit", remindSitEnabled ? 1 : 0);
        writeDword(L"RemindSitMin", (DWORD)remindSitMinutes);
        writeDword(L"BubbleEnabled", bubbleEnabled ? 1 : 0);
        writeDword(L"BubbleStyle", (DWORD)bubbleStyleMode);
        writeDword(L"BubbleFont", (DWORD)bubbleFontSizeMode);
        writeDword(L"BubbleHold", (DWORD)bubbleHoldMode);
        writeDword(L"BubbleStatus", bubbleShowStatus ? 1 : 0);
        writeDword(L"BubbleDetail", bubbleShowDetail ? 1 : 0);
        writeDword(L"BubbleKeys", bubbleShowKeys ? 1 : 0);
        writeDword(L"AiBridge", aiBridgeEnabled ? 1 : 0);
        writeDword(L"AiStyle", (DWORD)aiStylePreset);
        writeDword(L"LifeTalk", lifeTalkEnabled ? 1 : 0);
        writeDword(L"WeatherSense", weatherSenseEnabled ? 1 : 0);
        if (posX != -99999 && posY != -99999) {
            writeDword(L"HasPos", 1);
            writeDword(L"PosX", (DWORD)posX);
            writeDword(L"PosY", (DWORD)posY);
        }
        RegCloseKey(hKey);
    }
};

struct Spring1D {
    float value = 0.0f;
    float velocity = 0.0f;
    float target = 0.0f;

    explicit Spring1D(float v = 0.0f) : value(v), velocity(0.0f), target(v) {}

    void step(float dt, float stiffness = 260.0f, float damping = 22.0f) {
        float force = (target - value) * stiffness;
        float damp = velocity * damping;
        velocity += (force - damp) * dt;
        value += velocity * dt;
    }
};

struct Spring2D {
    Spring1D x;
    Spring1D y;

    explicit Spring2D(Pt p = {0.0f, 0.0f}) : x(p.x), y(p.y) {}
    Pt point() const { return { x.value, y.value }; }
    void setTarget(Pt p) { x.target = p.x; y.target = p.y; }
    void step(float dt, float stiffness = 340.0f, float damping = 25.0f) {
        x.step(dt, stiffness, damping);
        y.step(dt, stiffness, damping);
    }
};

struct FloatingKeycap {
    std::wstring label;
    Pt position;
    Pt velocity;
    float age = 0.0f;
    float lifetime = 1.25f;
    float rotation = 0.0f;
    // 0=键盘键 1=鼠标左 2=鼠标右 3=鼠标中 4=滚轮（决定键帽配色）
    int kind = 0;
};

// ---- 对话气泡（借 dsh-pet 的 bubble-hold 语义，Tama 原生重写，非复制）----
// 与键帽 FloatingKeycap 分工：键帽=按键/点击的瞬时反馈；气泡=一句话对话（可换行、可停留、会排队）
struct PetBubble {
    std::wstring text;
    Pt    anchor   = { 180.0f, 96.0f };   // 尾巴尖角指向的画布坐标
    float age      = 0.0f;
    float lifetime = 3.2f;                // 总存在时长（含淡入淡出）
    int   style    = 0;                   // 0=陈述 1=碎碎念(小声) 2=状态 3=警报
    int   stateKind = -1;                 // 状态气泡的 0=思考 1=干活 2=完成 3=出错，用于左侧色点
    float fontSize = 13.5f;
    float maxWidth = 200.0f;
};

struct PurrSparkle {
    Pt position;
    Pt velocity;
    float age = 0.0f;
    float lifetime = 0.9f;
    bool isSleepZ = false;
};

class CatPhysics {
public:
    static constexpr float CanvasWidth  = 360.0f;
    static constexpr float CanvasHeight = 320.0f;
    static constexpr Pt SeatAnchor      = { 184.0f, 226.0f };
    static constexpr Pt LeftPawRest     = { 164.0f, 235.0f };
    static constexpr Pt RightPawRest    = { 204.0f, 235.0f };
    static constexpr Pt HindFootRest    = { 214.0f, 234.0f };
    static constexpr Pt MouseBaseCenter = { 78.0f, 258.0f };

    // ---- 四足姿态 walkPose（P1）：正面视角下把躯干抬起、四条腿等长落地 ----
    // 全部以 walkBlend 为闸：wb==0 时无任何影响（坐姿像素级不变）
    static constexpr float WalkSeatDY      = -12.0f;    // seat 不再上移：躯干下沉贴近地面，避免"人站起身 + 长腿"的观感
    static constexpr float WalkGroundY     = 247.0f;  // 四足统一落地点
    static constexpr float WalkShoulderDY  = 17.0f;   // 前肩相对 walk seat：肩落在躯干下缘内侧，腿长收敛
    static constexpr float WalkHipDY       = 7.0f;    // 后髋相对 walk seat：与肩同高，后腿不再被拉成长杆
    static constexpr float WalkFootReachF  = 10.0f;   // 前爪 Rest 下探（235 → 245）
    static constexpr float WalkFootReachH  = 8.0f;    // 后爪 Rest 下探（237 → 245）
    static constexpr float WalkHindSplay   = 7.0f;    // 后爪外摆量（原 20 会造成夸张劈叉）
    static constexpr float WalkHeadDY      = -14.0f;  // 头部随躯干上移量（略低于躯干，形成低头走路）

    Spring2D leftPaw{LeftPawRest};
    Spring2D rightPaw{RightPawRest};
    Spring2D hindFoot{HindFootRest};
    Spring1D hindFootActive{0.0f};

    // ---- 四足行走步态（v0.12）----
    static constexpr Pt BackLeftPawRest  = { 158.0f, 237.0f };
    static constexpr Pt BackRightPawRest = { 210.0f, 238.0f };
    Spring2D backLeftPaw{BackLeftPawRest};
    Spring2D backRightPaw{BackRightPawRest};
    Spring1D walkBlend{0.0f};
    Spring1D deskBlend{0.0f};      // 工作台（键盘+鼠标+桌面垫）摊开权重：0=收起 / 1=摊开
    float deskIdleSec_ = 999.0f;  // 真实键鼠输入静默计时（秒）：启动即视为长期静默，工作台默认收起      // 行走权重：走动 1 / 静止 0
    float gaitPhase = 0.0f;        // 步态相位（弧度）
    float walkBob = 0.0f;          // 行走时身体上下起伏（画布单位）
    float walkSpeedCanvas = 0.0f;  // 当前行走速度（画布单位/秒）
    int   walkDirX = 0;            // +1 向右 / -1 向左 / 0 停
    bool  walking = false;         // 由 main 每帧写入
    bool  walkFacingLeft = false;  // 行走朝向（渲染/命中/拖拽共用）

    /// 由 main 每帧写入行走状态；从静止进入行走时重置相位，避免恢复后瞬移。
    void setWalkState(bool active, float canvasSpeedPerSec, int dirX) {
        if (active && !walking) gaitPhase = 0.0f;
        walking = active;
        walkSpeedCanvas = active ? std::max(0.0f, canvasSpeedPerSec) : 0.0f;
        walkDirX = active ? dirX : 0;
        if (active && dirX != 0) walkFacingLeft = (dirX < 0);
    }
    Spring2D tailTip{{275.0f, 196.0f}};
    Spring1D tailTyping{0.0f};
    Spring2D tailFlick{{0.0f, 0.0f}};
    Spring1D tailCurl{0.0f};
    Spring1D tailAgility{0.0f};
    float tailFlickHold = 0.0f;
    float tailFlickCooldown = 0.0f;
    // Keyboard marquee: normalized position (0..1) of the light head, plus its speed boost.
    float marqueePhase = 0.0f;
    Spring1D marqueeBoost{0.0f};

    Spring1D bodyShiftX{0.0f};
    Spring1D bodyTilt{0.0f};
    Spring1D bodySquash{1.0f};
    Spring1D bodyRoll{0.0f};      // 四足行走的左右重心转移（弧度，±0.052 ≈ ±3°）
    Spring1D headTilt{0.0f};
    Spring1D headYaw{0.0f};
    Spring1D headPitch{0.0f};
    Spring1D headOffsetY{0.0f};
    Spring1D earFold{0.0f};
    Spring1D earTwitch{0.0f};

    Spring2D eyeGaze{{0.0f, 0.0f}};
    Spring1D pupilScale{1.0f};
    Spring1D huntIntensity{0.0f};
    Spring1D scruffDrag{0.0f};
    Spring1D scruffSwing{0.0f};    // 水平摆动
    Spring1D scruffSwingY{0.0f};   // 垂直摆动（上提/下坠）
    Spring1D scruffTailSwing{0.0f};// 尾巴滞后摆动
    Spring1D lieIntensity{0.0f};
    Spring1D angerIntensity{0.0f};
    Spring1D dizzyIntensity{0.0f};
    float dizzyPhase = 0.0f;
    bool isScruffDragging_ = false;
    float scruffDragDx_ = 0.0f;
    float scruffDragDy_ = 0.0f;
    float scruffDragAccumX_ = 0.0f;
    float scruffDragAccumY_ = 0.0f;
    float scruffHoldTime = 0.0f;
    float scruffDropTimer = 0.0f;
public:
    float scruffStartle = 0.0f;   // 0..1：被拎起瞬间的瞪眼强度（渲染用）
    // ---- 养成与彩蛋（v0.10）----
    float energy = 1.0f;            // 0..1 精力：累/饿时降低
    float feedFlash = 0.0f;         // 喂食闪光（0..1 衰减）
    float specialKick = 0.0f;       // 彩蛋额外弹跳（0..1 衰减）
    int   lastSpecialKey = -1;      // 0=Enter 1=Esc 2=Delete
    struct PawPrint { Pt pos; float age = 0.0f; float rot = 0.0f; };
    std::vector<PawPrint> pawPrints;

    void addPawPrint(Pt p) {
        pawPrints.push_back({ p, 0.0f, randRange(-0.5f, 0.5f) });
        if (pawPrints.size() > 12) pawPrints.erase(pawPrints.begin());
    }
    void feed() { energy = std::min(1.0f, energy + 0.45f); feedFlash = 1.0f; sleepiness = 0.0f; }

    float fastMouseDuration_ = 0.0f;
    float dizzyTimer_ = 0.0f;
    Spring2D mouseOffset{{0.0f, 0.0f}};
    Spring1D mousePressLeft{0.0f};
    Spring1D mousePressRight{0.0f};

    static Pt tabletQuadPoint(float u, float v) {
        constexpr Pt tl = { 18.0f, 235.0f }, tr = { 94.0f, 240.0f };
        constexpr Pt bl = { 13.0f, 284.0f }, br = { 91.0f, 289.0f };
        float topX = tl.x + (tr.x - tl.x) * u, topY = tl.y + (tr.y - tl.y) * u;
        float botX = bl.x + (br.x - bl.x) * u, botY = bl.y + (br.y - bl.y) * u;
        return { topX + (botX - topX) * v, topY + (botY - topY) * v };
    }

    struct TabletStrokePoint { Pt point; float age = 0.0f; };
    bool isTabletActive = false;
    Spring2D tabletNib{{60.0f, 261.0f}};
    Spring1D tabletPenPress{0.0f};
    Spring1D tabletPenTilt{0.0f};
    std::vector<TabletStrokePoint> tabletTrail;

    bool leftPawOnMouse = false;
    bool leftPawTyping = false;
    bool rightPawTyping = false;

    std::unordered_map<PhysicalKey, float> keyGlow;
    bool modCtrl_ = false, modShift_ = false, modAlt_ = false, modWin_ = false;
    std::vector<FloatingKeycap> floatingKeycaps;
    std::vector<PetBubble>      bubbles;   // 对话气泡（最多同时 3 条，超出顶掉最旧）
    std::vector<PurrSparkle> sparkles;

    /// 气泡运行时偏好：由 main 在启动时和设置面板改动后调用 applyBubbleSettings() 同步，
    /// spawnBubble 内部按这里生效（CatPhysics 不保存整份 CatSettings，避免耦合）
    struct BubblePrefs {
        bool  enabled    = true;   // 总开关
        bool  showStatus = true;   // 状态变化气泡
        bool  showKeys   = true;   // 按键 / 摸猫碎碎念气泡
        bool  showDetail = true;   // 状态气泡里带工具名 / 文件详情
        float fontScale  = 1.0f;   // 字号系数 0.86 / 1.0 / 1.16
        float holdScale  = 1.0f;   // 停留系数 0.70 / 1.0 / 1.35
    } bubblePrefs;

    void applyBubbleSettings(const CatSettings& s) {
        bubblePrefs.enabled    = s.bubbleEnabled;
        bubblePrefs.showStatus = s.bubbleShowStatus;
        bubblePrefs.showKeys   = s.bubbleShowKeys;
        bubblePrefs.showDetail = s.bubbleShowDetail;
        bubblePrefs.fontScale  = (s.bubbleFontSizeMode == 0) ? 0.86f : (s.bubbleFontSizeMode == 2 ? 1.16f : 1.0f);
        bubblePrefs.holdScale  = (s.bubbleHoldMode == 0) ? 0.70f : (s.bubbleHoldMode == 2 ? 1.35f : 1.0f);
        if (!bubblePrefs.enabled) bubbles.clear();
    }

    float time = 0.0f;
    float tailPhase = 0.0f;

    float petHeadIntensity = 0.0f;
    float petBodyIntensity = 0.0f;
    int totalPetSessions = 0;
    float sleepiness = 0.0f;
    float yawnAmount = 0.0f;
    float yawnTimer_ = 0.0f;
    bool isYawning_ = false;
    bool hasYawnedThisIdle_ = false;

    float effectiveEyeClosure() const {
        float petClose = std::max(petHeadIntensity, petBodyIntensity * 0.62f);
        float sleepClose = std::max(sleepiness * 0.92f, yawnAmount * 0.96f);
        return std::min(1.0f, std::max(blinkProgress_, std::max(petClose, sleepClose)));
    }

    bool isHappyClosedEyes() const { return petHeadIntensity > 0.45f; }
    bool isBlissfulSquint() const { return petBodyIntensity > 0.35f && !isHappyClosedEyes(); }

    void triggerKeyDown(PhysicalKey key, const CatSettings& settings) {
        double now = nowSeconds();
        deskIdleSec_ = 0.0f;   // 真实按键：工作台立即摊开
        PhysicalKey vk = visualKeyOf(key);
        keyGlow[vk] = 1.0f;

        Pt pt = KeyboardLayout::canvasPointForKey(vk);
        hasLastTypedPoint_ = true;
        lastTypedPoint_ = pt;

        if (prefersViewerLeftPaw(key)) {
            recentLeftKey_ = vk;
            recentLeftTime_ = now;
            leftPaw.y.velocity -= 180.0f;
        } else {
            recentRightKey_ = vk;
            recentRightTime_ = now;
            rightPaw.y.velocity -= 180.0f;
        }

        bodySquash.velocity -= 1.3f;
        earTwitch.velocity += (prefersViewerLeftPaw(key) ? -3.8f : 3.8f);
        headTilt.velocity += (prefersViewerLeftPaw(key) ? -1.4f : 1.4f);
        pupilScale.target = 1.16f;
        sleepiness = 0.0f;

        if (settings.showKeyBadges) {
            // 修饰键本身不弹键帽（否则 Ctrl/Shift 会刷屏），只留下发光
            if (!isModifierKey(key)) {
                std::wstring label = keyBadgeLabel(key);
                std::wstring prefix = heldModifierPrefix(key);
                if (!prefix.empty()) label = prefix + L"+" + label;
                spawnFloatingKeycap(label, pt, now, 0);
            }
        }
    }

    /// 修饰键：只发光，不弹键帽
    static bool isModifierKey(PhysicalKey k) {
        switch (k) {
            case PhysicalKey::LeftShift:
            case PhysicalKey::RightShift:
            case PhysicalKey::LeftControl:
            case PhysicalKey::RightControl:
            case PhysicalKey::LeftOption:
            case PhysicalKey::RightOption:
            case PhysicalKey::LeftCommand:
            case PhysicalKey::RightCommand:
                return true;
            default:
                return false;
        }
    }

    /// 由宿主每帧/每次按键前同步修饰键状态（CatPhysics 不直接持有 InputEngine）
    void setModifierState(bool ctrl, bool shift, bool alt, bool win) {
        modCtrl_ = ctrl;
        modShift_ = shift;
        modAlt_ = alt;
        modWin_ = win;
    }

    /// 当前按住的修饰键前缀（用于组合键合并成一颗键帽，如 Ctrl+Shift+）
    std::wstring heldModifierPrefix(PhysicalKey current) const {
        if (isModifierKey(current)) return std::wstring();
        std::wstring p;
        if (modCtrl_) p += L"Ctrl";
        if (modShift_) { if (!p.empty()) p += L"+"; p += L"Shift"; }
        if (modAlt_) { if (!p.empty()) p += L"+"; p += L"Alt"; }
        if (modWin_) { if (!p.empty()) p += L"+"; p += L"Win"; }
        return p;
    }


    /// 提醒反应：kind 0=休息 1=喝水 2=久坐 3=测试
    void triggerReminder(int kind, const CatSettings& settings) {
        sleepiness = 0.0f;
        earTwitch.velocity += (kind == 0 ? 3.4f : -3.0f);
        headTilt.velocity += (kind == 0 ? -1.2f : 1.2f);
        bodySquash.velocity -= (kind == 0 ? 1.6f : 0.8f);
        tailCurl.velocity += 1.4f;
        pupilScale.target = 1.14f;

        const wchar_t* zh[] = { L"该休息了", L"喝口水吧", L"起来活动下", L"测试提醒" };
        const wchar_t* en[] = { L"take a break", L"drink water", L"stand up", L"test reminder" };
        int k = (kind < 0 || kind > 3) ? 3 : kind;
        std::wstring label = settings.isEnglish ? en[k] : zh[k];
        Pt pt = { CanvasWidth * 0.5f, 118.0f };
        spawnFloatingKeycap(label, pt, nowSeconds(), 6 + k);
    }

    /// DSH 状态联动：0=思考 1=干活 2=完成 3=出错（-1=无状态，回到普通模式）
    void triggerDshState(int state, const CatSettings& settings) {
        if (getenv("KC_STATE_LOG")) {
            static FILE* lf = nullptr;
            if (!lf) lf = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\state-hit.log", "a");
            if (lf) { fprintf(lf, "%llu state=%d\n", (unsigned long long)GetTickCount64(), state); fflush(lf); }
        }
        if (state < 0) {
            pupilScale.target = 1.0f;
            return;
        }
        sleepiness = 0.0f;
        switch (state) {
            case 0: pupilScale.target = 1.06f; headTilt.target = 0.10f; break;   // 思考：微微歪头
            case 1: pupilScale.target = 1.12f; bodySquash.velocity -= 0.9f; break; // 干活：抖一下
            case 2: pupilScale.target = 1.18f; earTwitch.velocity += 3.2f; break;  // 完成：耳朵抖
            case 3: pupilScale.target = 0.92f; earTwitch.velocity -= 3.0f; break;  // 出错：耳朵垂
            default: break;
        }
        if (!settings.showKeyBadges) return;
        static const wchar_t* textsZh[] = { L"思考中…", L"干活中…", L"完成!", L"出错了" };
        static const wchar_t* textsEn[] = { L"thinking", L"working", L"done", L"error" };
        const wchar_t* label = settings.isEnglish ? textsEn[state] : textsZh[state];
        Pt pt = { CanvasWidth * 0.5f, 92.0f };
        spawnFloatingKeycap(label, pt, nowSeconds(), 5 + state);
    }

    /// 碎碎念：把外部（LLM / 脚本）写入的一句话念成气泡，不改变身体状态
    void triggerSay(const std::wstring& text) {
        if (text.empty()) return;
        pupilScale.target = 1.08f;
        earTwitch.velocity += 0.8f;
        Pt pt = { CanvasWidth * 0.5f, 96.0f };
        spawnBubble(text, 1, -1, pt);   // style 1 = 小声碎碎念（小字号、窄气泡、停留更短）
    }

    /// 待办提醒：text 为待办正文（已裁剪），level 2=逾期 1=临期
    void triggerTodo(const std::wstring& text, int level) {
        sleepiness = 0.0f;
        earTwitch.velocity += (level >= 2 ? -3.6f : 2.8f);
        bodySquash.velocity -= (level >= 2 ? 1.6f : 0.9f);
        tailCurl.velocity += 1.6f;
        pupilScale.target = 1.12f;
        Pt pt = { CanvasWidth * 0.5f, 118.0f };
        spawnBubble(text, 3, level >= 2 ? 3 : -1, pt);   // style 3 = 警报气泡
    }

    /// 余额档位反应：tier 0=分文不剩 … 5=金袋叮当（六档，借鉴 dsh-pet）
    void triggerBalanceTier(int tier, const CatSettings& settings) {
        int t = tier < 0 ? 0 : (tier > 5 ? 5 : tier);
        switch (t) {
            case 5: earTwitch.velocity += 0.9f; pupilScale.target = 1.10f; break;
            case 4: pupilScale.target = 1.04f; break;
            case 3: headTilt.target = -0.06f; pupilScale.target = 1.00f; break;
            case 2: earTwitch.velocity -= 1.2f; pupilScale.target = 0.96f; break;
            case 1: earTwitch.velocity -= 2.2f; tailCurl.velocity -= 0.8f; break;
            default: earTwitch.velocity -= 3.0f; tailCurl.velocity += 1.4f; pupilScale.target = 0.90f; break;
        }
        if (!settings.showKeyBadges) return;
        static const wchar_t* zh[] = { L"分文不剩", L"袋空如洗", L"数金皱眉", L"尚有余粮", L"钱袋如常", L"金袋叮当" };
        static const wchar_t* en[] = { L"broke", L"empty", L"counting", L"ok", L"fine", L"rich" };
        const wchar_t* label = settings.isEnglish ? en[t] : zh[t];
        Pt pt = { CanvasWidth * 0.5f, 100.0f };
        spawnFloatingKeycap(label, pt, nowSeconds(), 30 + t);
    }

    /// DSH 状态联动 v2：state 0=思考 1=干活 2=完成 3=出错 -1=空闲
    /// 文案走四级回退：detail（路径取文件名）→ tool 友好名 → 状态泛化句；sessions>1 进入并行档；sleep 为真则睡
    void triggerDshStateV2(int state, const std::wstring& detail, const std::wstring& tool, int sessions, bool sleep, const CatSettings& settings) {
        if (getenv("KC_STATE_LOG")) {
            static FILE* lf2 = nullptr;
            if (!lf2) lf2 = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\state-v2.log", "a");
            if (lf2) {
                char du[96] = {0}, tu[96] = {0};
                WideCharToMultiByte(CP_UTF8, 0, detail.c_str(), -1, du, 95, nullptr, nullptr);
                WideCharToMultiByte(CP_UTF8, 0, tool.c_str(), -1, tu, 95, nullptr, nullptr);
                fprintf(lf2, "%llu v2 state=%d ses=%d sleep=%d detail_len=%d tool=%s badges=%d\n",
                        (unsigned long long)GetTickCount64(), state, sessions, sleep ? 1 : 0,
                        (int)detail.size(), tu[0] ? tu : "-", settings.showKeyBadges ? 1 : 0);
                fflush(lf2);
            }
        }
        if (sleep) {
            if (sleepiness < 0.96f) sleepiness = 0.96f;
            pupilScale.target = 0.80f;
            earTwitch.velocity -= 0.4f;
            return;
        }
        if (state < 0 && sessions <= 0) {
            pupilScale.target = 1.0f;
            return;
        }
        sleepiness = 0.0f;
        switch (state) {
            case 0: pupilScale.target = 1.06f; headTilt.target = 0.10f; break;
            case 1: pupilScale.target = 1.12f; bodySquash.velocity -= 0.9f; break;
            case 2: pupilScale.target = 1.18f; earTwitch.velocity += 3.2f; break;
            case 3: pupilScale.target = 0.92f; earTwitch.velocity -= 3.0f; break;
            default: pupilScale.target = 1.0f; break;
        }
        // 并行档：多会话并行时耳朵/尾巴更活跃（借鉴 clawd-on-desk jugglingTiers）
        if (sessions > 1) {
            float boost = (float)((sessions > 4 ? 4 : sessions) - 1);
            earTwitch.velocity += 0.9f * boost;
            tailCurl.velocity += 0.5f * boost;
            pupilScale.target += 0.02f * boost;
        }
        if (!settings.showKeyBadges) return;
        // 设置面板关掉「显示工具/文件详情」时，只留状态内置文案
        const std::wstring effDetail = bubblePrefs.showDetail ? detail : std::wstring();
        const std::wstring effTool   = bubblePrefs.showDetail ? tool   : std::wstring();
        std::wstring text = bubbleCompose(state, effDetail, effTool, settings.isEnglish);
        if (text.empty()) return;
        if (sessions > 1) text = std::to_wstring(sessions) + L"× " + text;
        Pt pt = { CanvasWidth * 0.5f, 92.0f };
        spawnBubble(text, state == 3 ? 3 : 2, state, pt);   // style 2=状态样式，出错走警报样式
    }

    /// 滚轮：在鼠标位置弹一颗方向键帽
    void triggerWheel(int delta, const CatSettings& settings) {
        sleepiness = 0.0f;
        pupilScale.target = 1.08f;
        if (!settings.showKeyBadges) return;
        double now = nowSeconds();
        std::wstring lbl = settings.isEnglish ? (delta > 0 ? L"Wheel Up" : L"Wheel Dn")
                                              : (delta > 0 ? L"滚轮 ↑" : L"滚轮 ↓");
        Pt pt = { MouseBaseCenter.x + mouseOffset.point().x, MouseBaseCenter.y + mouseOffset.point().y - 10.0f };
        spawnFloatingKeycap(lbl, pt, now, 4);
    }

    void triggerMouseClick(int button, bool isDown, const CatSettings& settings) {
        sleepiness = 0.0f;
        deskIdleSec_ = 0.0f;   // 真实鼠标操作：工作台立即摊开
        if (isDown) {
            double now = nowSeconds();
            if (button == 0) {
                mousePressLeft.target = 1.0f;
                leftPaw.y.velocity += 130.0f;
            } else {
                mousePressRight.target = 1.0f;
                leftPaw.y.velocity += 110.0f;
            }
            pupilScale.target = 1.12f;
            earTwitch.velocity -= 2.2f;
            if (settings.showKeyBadges) {
                std::wstring lbl = settings.isEnglish
                    ? (button == 0 ? L"LMB" : (button == 1 ? L"RMB" : L"MMB"))
                    : ((button == 0) ? L"\u5DE6\u952E" : (button == 1 ? L"\u53F3\u952E" : L"\u4E2D\u952E"));
                Pt pt = { MouseBaseCenter.x + mouseOffset.point().x, MouseBaseCenter.y + mouseOffset.point().y - 6.0f };
                spawnFloatingKeycap(lbl, pt, now, button == 0 ? 1 : (button == 1 ? 2 : 3));
            }
        } else {
            if (button == 0) mousePressLeft.target = 0.0f;
            else mousePressRight.target = 0.0f;
        }
    }

    /// 后颈拖拽：抓起来时按帧累计鼠标位移，松手时给身体一个软弹（2D 摆动）
    void setDragging(bool dragging, float dragDx = 0.0f, float dragDy = 0.0f) {
        bool wasDragging = isScruffDragging_;
        isScruffDragging_ = dragging;
        if (dragging) {
            if (!wasDragging) {
                scruffHoldTime = 0.0f;
                scruffDropTimer = 0.0f;
                scruffDragAccumX_ = 0.0f;
                scruffDragAccumY_ = 0.0f;
            }
            scruffDragAccumX_ += dragDx;
            scruffDragAccumY_ += dragDy;
            sleepiness = 0.0f;
            dizzyTimer_ = 0.0f;
            fastMouseDuration_ = 0.0f;
        } else {
            scruffDragDx_ = 0.0f;
            scruffDragDy_ = 0.0f;
            scruffDragAccumX_ = 0.0f;
            scruffDragAccumY_ = 0.0f;
            if (wasDragging) scruffDropTimer = 0.16f;
            bodySquash.velocity -= 2.4f;
            headOffsetY.velocity += 78.0f;   // 落地瞬间头轻弹一下（对齐上游手感）
        }
    }

    void updateTailHover(const Pt* cp) {
        if (!cp || tailTyping.value >= 0.25f) return;
        float seatX = SeatAnchor.x + bodyShiftX.value;
        float seatY = SeatAnchor.y;
        float hunt = std::clamp(huntIntensity.value, 0.0f, 1.0f);
        float agility = std::clamp(tailAgility.value, 0.0f, 1.0f);
        float wag1 = std::sin(tailPhase) * (8.0f + hunt * 5.5f + agility * 4.0f);
        float wag2 = std::cos(tailPhase * 1.3f) * (6.0f + hunt * 4.5f + agility * 3.5f);
        float huntDrop = hunt * 14.0f;
        Pt flick = tailFlick.point();
        float curl = tailCurl.value;

        Pt root{seatX + 34.0f, seatY - 6.0f};
        Pt c1{seatX + 64.0f + flick.x * 0.25f, seatY + 2.0f + wag1 * 0.35f + huntDrop * 0.4f + flick.y * 0.22f + curl * 0.35f};
        Pt c2{seatX + 66.0f + wag2 * 0.4f + flick.x * 0.65f - curl * 0.45f, seatY - 26.0f + wag1 * 0.7f + huntDrop + flick.y * 0.60f - curl * 0.55f};
        Pt tip{seatX + 91.0f + wag2 * 0.5f + flick.x, seatY - 30.0f + wag1 * 0.85f + huntDrop + flick.y};

        float bestDist = 1e9f;
        Pt bestPt = tip;
        for (float t : {0.35f, 0.58f, 0.80f, 1.0f}) {
            float u = 1.0f - t;
            Pt pt{
                u*u*u*root.x + 3*u*u*t*c1.x + 3*u*t*t*c2.x + t*t*t*tip.x,
                u*u*u*root.y + 3*u*u*t*c1.y + 3*u*t*t*c2.y + t*t*t*tip.y
            };
            float d = std::hypot(pt.x - cp->x, pt.y - cp->y);
            if (d < bestDist) {
                bestDist = d;
                bestPt = pt;
            }
        }

        if (bestDist < 24.0f) {
            float ax = bestPt.x - cp->x;
            float ay = bestPt.y - cp->y;
            float len = std::hypot(ax, ay);
            if (len < 1.0f) { ax = 0.35f; ay = -0.94f; }
            else { ax /= len; ay /= len; }
            float tx = std::clamp(ax * 32.0f + (ax >= 0.0f ? 6.0f : -4.0f), -24.0f, 36.0f);
            float ty = std::clamp(ay * 40.0f + (ay < 0.0f ? -8.0f : 6.0f), -44.0f, 38.0f);
            tailFlick.setTarget({tx, ty});
            tailCurl.target = (ay >= 0.0f) ? -18.0f : 20.0f;
            if (tailFlickCooldown <= 0.0f) {
                tailFlick.x.velocity += ax * 240.0f;
                tailFlick.y.velocity += ay * 280.0f;
                tailCurl.velocity += (ay >= 0.0f) ? -150.0f : 170.0f;
                earTwitch.velocity += 1.4f;
                tailFlickCooldown = 0.16f;
            }
            tailFlickHold = 0.30f;
            tailAgility.target = 1.0f;
            sleepiness = std::max(0.0f, sleepiness - 0.15f);
        }
    }

    void registerPetStroke(Pt canvasPoint, float delta, bool isHead, const CatSettings& settings) {
        if (!settings.petInteraction) return;
        double now = nowSeconds();
        lastPetTime_ = now;
        sleepiness = 0.0f;

        float energy = std::min(delta / 26.0f, 0.35f);
        if (isHead) {
            petHeadIntensity = std::min(1.0f, petHeadIntensity + energy + 0.08f);
            petBodyIntensity = std::max(petBodyIntensity, petHeadIntensity * 0.6f);
        } else {
            petBodyIntensity = std::min(1.0f, petBodyIntensity + energy + 0.07f);
        }

        petStrokeAccum_ += delta;
        if (!isCurrentlyPetting_ && petStrokeAccum_ > 45.0f) {
            isCurrentlyPetting_ = true;
            totalPetSessions++;
        }

        float dx = (canvasPoint.x - SeatAnchor.x) / 60.0f;
        headTilt.target = std::clamp(dx * 0.16f, -0.18f, 0.18f);
        headOffsetY.velocity += 18.0f;
    }

    void step(float rawDt, const RECT& windowRect, InputEngine& engine, const CatSettings& settings) {
        float dt = std::min(rawDt, 1.0f / 25.0f);
        time += dt;
        engine.pollMouse(dt);

        double now = nowSeconds();
        const auto& activeKeys = engine.activeKeys;
        const auto& orderedKeys = engine.pressedOrder;

        // 1. Petting decay & sparkles
        if (now - lastPetTime_ > 0.28) {
            petHeadIntensity = std::max(0.0f, petHeadIntensity - dt * 1.4f);
            petBodyIntensity = std::max(0.0f, petBodyIntensity - dt * 1.2f);
            if (petHeadIntensity < 0.05f && petBodyIntensity < 0.05f) {
                isCurrentlyPetting_ = false;
                petStrokeAccum_ = 0.0f;
            }
        } else if (petHeadIntensity > 0.55f || petBodyIntensity > 0.55f) {
            petSparkleCooldown_ -= dt;
            if (petSparkleCooldown_ <= 0.0f) {
                petSparkleCooldown_ = 0.42f;
                sparkles.push_back({
                    { SeatAnchor.x + randRange(-44.0f, 44.0f), 88.0f + randRange(-14.0f, 18.0f) },
                    { randRange(-10.0f, 10.0f), -24.0f },
                    0.0f, 0.9f, false
                });
            }
        }

        // 2. Sleepy idle detection (+ cute yawn right before drifting off to sleep!)
        double lastAny = std::max(engine.lastKeyActivityTime, std::max(engine.lastMouseMoveTime, lastPetTime_));
        double idleSec = lastAny > 0.0 ? (now - lastAny) : 0.0;
        if (activeKeys.empty() && idleSec > 42.0 && !isYawning_ && !hasYawnedThisIdle_) {
            isYawning_ = true;
            hasYawnedThisIdle_ = true;
            yawnTimer_ = 0.0f;
        }
        if (!activeKeys.empty() || idleSec < 5.0) {
            isYawning_ = false;
            hasYawnedThisIdle_ = false;
            yawnAmount = std::max(0.0f, yawnAmount - dt * 6.0f);
        } else if (isYawning_) {
            yawnTimer_ += dt;
            if (yawnTimer_ < 0.65f) {
                float u = yawnTimer_ / 0.65f;
                yawnAmount = u * u * (3.0f - 2.0f * u);
            } else if (yawnTimer_ < 1.55f) {
                yawnAmount = 1.0f;
            } else if (yawnTimer_ < 2.35f) {
                float u = (2.35f - yawnTimer_) / 0.80f;
                yawnAmount = u * u * (3.0f - 2.0f * u);
            } else {
                yawnAmount = 0.0f;
                isYawning_ = false;
            }
        } else {
            yawnAmount = std::max(0.0f, yawnAmount - dt * 4.0f);
        }
        if (activeKeys.empty() && idleSec > 45.0) {
            float targetSleep = std::min(1.0f, (float)((idleSec - 45.0) / 35.0));
            sleepiness += (targetSleep - sleepiness) * dt * 1.5f;
            if (sleepiness > 0.8f) {
                sleepZCooldown_ -= dt;
                if (sleepZCooldown_ <= 0.0f) {
                    sleepZCooldown_ = 2.6f;
                    sparkles.push_back({ { SeatAnchor.x + 42.0f, 100.0f }, { 12.0f, -18.0f }, 0.0f, 1.1f, true });
                }
            }
        } else {
            sleepiness = std::max(0.0f, sleepiness - dt * 5.0f);
        }

        // 2b. Fast Mouse Movement -> Hunting Mode (big round boba pupils + low crouch!)
        // Sustained > 10s of rapid mouse shaking -> Dizzy spiral eyes & slump beside keyboard!
        float mouseSpeed = std::hypot(engine.mouseVelocity.x, engine.mouseVelocity.y);
        if (!isScruffDragging_ && dizzyTimer_ <= 0.0f && mouseSpeed > 1500.0f && petHeadIntensity < 0.25f && petBodyIntensity < 0.25f) {
            float boost = std::min(1.0f, (mouseSpeed - 1500.0f) / 1800.0f);
            huntIntensity.target = std::min(1.0f, huntIntensity.target + (0.40f + boost * 1.25f) * dt);
            sleepiness = 0.0f;
        } else {
            huntIntensity.target = std::max(0.0f, huntIntensity.target - dt * 1.15f);
        }
        huntIntensity.step(dt, 85.0f, 16.0f);
        float hunt = std::clamp(huntIntensity.value, 0.0f, 1.0f);

        if (!isScruffDragging_ && dizzyTimer_ <= 0.0f && hunt > 0.42f) {
            fastMouseDuration_ += dt;
            if (fastMouseDuration_ >= 10.0f) {
                dizzyTimer_ = 6.0f;
                fastMouseDuration_ = 0.0f;
                huntIntensity.target = 0.0f;
                sleepiness = 0.0f;
            }
        } else if (dizzyTimer_ <= 0.0f) {
            fastMouseDuration_ = std::max(0.0f, fastMouseDuration_ - dt * 1.5f);
        }
        if (dizzyTimer_ > 0.0f) {
            dizzyTimer_ = std::max(0.0f, dizzyTimer_ - dt);
            dizzyIntensity.target = 1.0f;
            dizzyPhase += dt * 7.5f;
        } else if (fastMouseDuration_ > 6.8f) {
            // Stage 2 (6.8s -> 10.0s): Pre-dizzy warning — stars appear first, then spiral eyes & upright wobble!
            float pre = std::min(1.0f, (fastMouseDuration_ - 6.8f) / 3.2f);
            dizzyIntensity.target = pre * 0.48f;
            dizzyPhase += dt * 7.5f;
        } else {
            dizzyIntensity.target = 0.0f;
        }
        dizzyIntensity.step(dt, 75.0f, 14.0f);
        float dizzy = std::clamp(dizzyIntensity.value, 0.0f, 1.0f);

        scruffDrag.target = isScruffDragging_ ? 1.0f : 0.0f;
        if (isScruffDragging_) {
            scruffHoldTime += dt;
            scruffDropTimer = 0.0f;
            // 把本帧累计位移折算成平滑的瞬时速度
            float instDx = scruffDragAccumX_ * (dt * 60.0f);
            float instDy = scruffDragAccumY_ * (dt * 60.0f);
            scruffDragAccumX_ = 0.0f;
            scruffDragAccumY_ = 0.0f;
            scruffDragDx_ = scruffDragDx_ * 0.52f + instDx * 0.85f;
            scruffDragDy_ = scruffDragDy_ * 0.52f + instDy * 0.85f;
        } else {
            scruffDropTimer = std::max(0.0f, scruffDropTimer - dt);
            if (scruffDrag.value < 0.02f) scruffHoldTime = 0.0f;
            scruffDragDx_ *= 0.80f;
            scruffDragDy_ *= 0.80f;
        }
        // 悬空摆动：水平/垂直方向都按拖动速度甩，尾巴慢一拍
        scruffSwing.target  = isScruffDragging_ ? 0.92f * std::tanh(scruffDragDx_ / 18.0f) : 0.0f;
        scruffSwingY.target = isScruffDragging_ ? 0.78f * std::tanh(-scruffDragDy_ / 18.0f) : 0.0f;
        scruffTailSwing.target = isScruffDragging_ ? 1.22f * std::tanh(scruffDragDx_ / 16.0f) : 0.0f;
        scruffDrag.step(dt, 190.0f, 17.0f);
        scruffSwing.step(dt, 92.0f, 7.4f);
        scruffSwingY.step(dt, 108.0f, 8.4f);
        scruffTailSwing.step(dt, 58.0f, 5.2f);
        float scruff = std::clamp(scruffDrag.value, 0.0f, 1.0f);

        // 养成：精力随时间缓慢下降（打字/走动消耗更快），喂食恢复
        {
            float drain = dt * (0.0016f + (isScruffDragging_ ? 0.004f : 0.0f));
            energy = std::max(0.0f, energy - drain);
            feedFlash = std::max(0.0f, feedFlash - dt * 1.6f);
            specialKick = std::max(0.0f, specialKick - dt * 2.2f);
            for (auto& pp : pawPrints) pp.age += dt;
            pawPrints.erase(std::remove_if(pawPrints.begin(), pawPrints.end(),
                                           [](const PawPrint& p) { return p.age > 6.0f; }), pawPrints.end());
        }

        if (scruff > 0.3f) pupilScale.target = std::max(pupilScale.target, 1.10f + 0.18f * scruffStartle);
        // 刚被拎起 / 刚落地时的瞪眼（对齐作者的 startle）
        if (isScruffDragging_) {
            if (scruffHoldTime < 0.14f) scruffStartle = 1.0f;
            else scruffStartle = std::max(0.0f, 1.0f - (scruffHoldTime - 0.14f) / 0.08f);
        } else {
            scruffStartle = (scruffDropTimer > 0.01f) ? std::min(1.0f, scruffDropTimer / 0.12f) : 0.0f;
        }

        lieIntensity.target = (!isScruffDragging_ && dizzyTimer_ <= 0.0f && sleepiness > 0.65f)
            ? std::min(1.0f, (sleepiness - 0.65f) / 0.30f) : 0.0f;
        lieIntensity.step(dt, 55.0f, 14.0f);
        float lie = std::clamp(lieIntensity.value, 0.0f, 1.0f);

        float kpmVal = (float)engine.currentKPM();
        angerIntensity.target = (!isScruffDragging_ && dizzyTimer_ <= 0.0f && kpmVal >= 240.0f)
            ? std::min(1.0f, (kpmVal - 240.0f) / 140.0f) : 0.0f;
        angerIntensity.step(dt, 70.0f, 14.0f);
        float anger = std::clamp(angerIntensity.value, 0.0f, 1.0f);

        // 3. Limb assignment (Left Paw, Right Paw, 3-Key Hind Foot!)
        constexpr double tapHoldWindow = 0.14;
        bool mouseRecent = (now - engine.lastMouseMoveTime < 2.2) || engine.leftMouseDown || engine.rightMouseDown;
        bool mouseActivelyUsed = (now - engine.lastMouseMoveTime < 0.75) || engine.leftMouseDown || engine.rightMouseDown;

        std::vector<PhysicalKey> leftCands, rightCands;
        for (PhysicalKey k : orderedKeys) {
            if (prefersViewerLeftPaw(k)) leftCands.push_back(k);
            else rightCands.push_back(k);
        }

        PhysicalKey leftKey = leftCands.empty() ? PhysicalKey::None : leftCands.back();
        PhysicalKey rightKey = rightCands.empty() ? PhysicalKey::None : rightCands.back();
        PhysicalKey footKey = PhysicalKey::None;

        if (leftKey == PhysicalKey::None && rightCands.size() >= 2 && !mouseActivelyUsed) {
            auto sorted = rightCands;
            std::sort(sorted.begin(), sorted.end(), [](PhysicalKey a, PhysicalKey b) {
                return KeyboardLayout::canvasPointForKey(a).x < KeyboardLayout::canvasPointForKey(b).x;
            });
            leftKey = sorted.front();
            rightKey = sorted.back();
        } else if (rightKey == PhysicalKey::None && leftCands.size() >= 2) {
            auto sorted = leftCands;
            std::sort(sorted.begin(), sorted.end(), [](PhysicalKey a, PhysicalKey b) {
                return KeyboardLayout::canvasPointForKey(a).x < KeyboardLayout::canvasPointForKey(b).x;
            });
            leftKey = sorted.front();
            rightKey = sorted.back();
        }

        if (settings.footEasterEgg) {
            if (orderedKeys.size() >= 3) {
                for (PhysicalKey k : orderedKeys) {
                    if (k != leftKey && k != rightKey) { footKey = k; break; }
                }
            } else if (mouseActivelyUsed && leftKey == PhysicalKey::None && rightCands.size() >= 2) {
                for (PhysicalKey k : rightCands) {
                    if (k != rightKey) { footKey = k; break; }
                }
            }
        }

        if (leftKey == PhysicalKey::None && recentLeftKey_ != PhysicalKey::None && now - recentLeftTime_ < tapHoldWindow) {
            leftKey = recentLeftKey_;
        }
        if (rightKey == PhysicalKey::None && recentRightKey_ != PhysicalKey::None && now - recentRightTime_ < tapHoldWindow) {
            rightKey = recentRightKey_;
        }

        // Subtle mini-mouse movement
        mouseOffset.setTarget({
            std::clamp(engine.mouseVelocity.x * 0.0045f, -5.5f, 5.5f),
            std::clamp(engine.mouseVelocity.y * 0.0045f, -4.5f, 4.5f)
        });
        mouseOffset.step(dt, 120.0f, 16.0f);
        mousePressLeft.step(dt, 400.0f, 24.0f);
        mousePressRight.step(dt, 400.0f, 24.0f);

        Pt liveMouse = { MouseBaseCenter.x + mouseOffset.point().x, MouseBaseCenter.y + mouseOffset.point().y };

        isTabletActive = (settings.tabletMode == 1) || (settings.tabletMode == 0 && engine.isTabletConnected());
        if (isTabletActive) {
            RECT monRect = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
            HMONITOR hm = MonitorFromPoint(engine.lastCursorPos, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi = {}; mi.cbSize = sizeof(mi);
            if (hm && GetMonitorInfoW(hm, &mi)) monRect = mi.rcMonitor;
            float mw = std::max(1.0f, (float)(monRect.right - monRect.left));
            float mh = std::max(1.0f, (float)(monRect.bottom - monRect.top));
            float nx = std::clamp((float)(engine.lastCursorPos.x - monRect.left) / mw, 0.0f, 1.0f);
            float ny = std::clamp((float)(engine.lastCursorPos.y - monRect.top) / mh, 0.0f, 1.0f);
            tabletNib.setTarget(tabletQuadPoint(0.25f + nx * 0.64f, 0.16f + ny * 0.68f));
            tabletNib.step(dt, 240.0f, 20.0f);
            tabletPenPress.target = engine.leftMouseDown ? 0.88f : 0.0f;
            tabletPenPress.step(dt, 360.0f, 22.0f);
            tabletPenTilt.target = std::clamp(engine.mouseVelocity.x * 0.00018f, -0.22f, 0.22f);
            tabletPenTilt.step(dt, 120.0f, 14.0f);
        } else {
            tabletPenPress.target = 0.0f;
            tabletPenPress.step(dt, 300.0f, 22.0f);
        }
        for (int i = (int)tabletTrail.size() - 1; i >= 0; --i) {
            tabletTrail[i].age += dt;
            if (tabletTrail[i].age >= 0.72f) tabletTrail.erase(tabletTrail.begin() + i);
        }

        if (scruff > 0.24f) {
            // 悬空姿态：身体被提起来，四条爪子自然下垂并随摆动晃（对齐上游的垂爪手感）
            float scruffS = scruff * scruff * (3.0f - 2.0f * scruff);
            float liftSeatY = SeatAnchor.y - scruffS * 44.0f;
            float lSway = scruffSwing.value * 24.0f + std::sin(time * 7.6f) * 3.0f;
            float lBob = std::cos(time * 7.6f) * 2.2f;
            float rSway = scruffSwing.value * 24.0f + std::sin(time * 7.6f + 2.1f) * 3.0f;
            float rBob = std::cos(time * 7.6f + 2.1f) * 2.2f;
            leftPaw.setTarget({ SeatAnchor.x + bodyShiftX.value - 20.0f + lSway, liftSeatY + 24.0f + lBob });
            rightPaw.setTarget({ SeatAnchor.x + bodyShiftX.value + 16.0f + rSway, liftSeatY + 24.0f + rBob });
            hindFoot.setTarget({ SeatAnchor.x + bodyShiftX.value + 6.0f + scruffSwing.value * 18.0f, liftSeatY + 34.0f });
            hindFootActive.target = 0.9f;
            leftPawTyping = true;    // 让渲染器走"伸出的腿"分支（不是坐姿并腿）
            rightPawTyping = true;
            leftPawOnMouse = false;
        } else if (dizzy > 0.35f) {
            leftPaw.setTarget(LeftPawRest);
            rightPaw.setTarget(RightPawRest);
            hindFoot.setTarget(HindFootRest);
            hindFootActive.target = 0.0f;
            leftPawTyping = false;
            rightPawTyping = false;
            leftPawOnMouse = false;
        } else if (lie > 0.45f) {
            leftPaw.setTarget(LeftPawRest);
            rightPaw.setTarget(RightPawRest);
            hindFoot.setTarget(HindFootRest);
            hindFootActive.target = 0.0f;
            leftPawTyping = false;
            rightPawTyping = false;
            leftPawOnMouse = false;
        } else {
            if (leftKey != PhysicalKey::None) {
                leftPaw.setTarget(KeyboardLayout::canvasPointForKey(leftKey));
                leftPawTyping = true;
                leftPawOnMouse = false;
            } else if (mouseRecent && sleepiness < 0.3f) {
                if (isTabletActive) {
                    Pt nib = tabletNib.point();
                    leftPaw.setTarget({ nib.x + 6.0f, nib.y - 7.0f });
                    if (engine.leftMouseDown) {
                        if (tabletTrail.empty() || std::hypot(nib.x - tabletTrail.back().point.x, nib.y - tabletTrail.back().point.y) >= 1.8f) {
                            tabletTrail.push_back({ nib, 0.0f });
                            if (tabletTrail.size() > 28) tabletTrail.erase(tabletTrail.begin());
                        }
                    }
                } else {
                    leftPaw.setTarget({ liveMouse.x + 2.0f, liveMouse.y - 3.0f });
                }
                leftPawTyping = false;
                leftPawOnMouse = true;
            } else {
                leftPaw.setTarget(LeftPawRest);
                leftPawTyping = false;
                leftPawOnMouse = false;
            }

            if (rightKey != PhysicalKey::None) {
                rightPaw.setTarget(KeyboardLayout::canvasPointForKey(rightKey));
                rightPawTyping = true;
            } else {
                rightPaw.setTarget(RightPawRest);
                rightPawTyping = false;
            }

            if (footKey != PhysicalKey::None) {
                hindFoot.setTarget(KeyboardLayout::canvasPointForKey(footKey));
                hindFootActive.target = 1.0f;
            } else {
                hindFoot.setTarget(HindFootRest);
                hindFootActive.target = 0.0f;
            }
        }

        // Count held physical keys, never key-repeat events or mouse buttons.
        tailTyping.target = (settings.tailEasterEgg && activeKeys.size() == 4) ? 1.0f : 0.0f;
        tailTyping.step(dt, 180.0f, 24.0f);
        // Marquee chase across the keyboard deck: a steady sweep that speeds up while
        // several keys are held, so a chord visibly "fan out" the light.
        if (settings.keyboardMarquee) {
            marqueeBoost.target = std::clamp(((float)activeKeys.size() - 2.0f) / 5.0f, 0.0f, 1.0f);
            marqueeBoost.step(dt, 90.0f, 20.0f);
            marqueePhase = std::fmod(marqueePhase + dt * (0.42f + 0.40f * marqueeBoost.value), 1.0f);
        }
        PhysicalKey tailKey = PhysicalKey::None;
        if (tailTyping.target > 0.0f) {
            for (PhysicalKey k : orderedKeys) {
                if (k != leftKey && k != rightKey && k != footKey) { tailKey = k; break; }
            }
        }
        Pt tip = tailKey != PhysicalKey::None ? KeyboardLayout::canvasPointForKey(tailKey) : Pt{275.0f, 196.0f};
        tip.y -= tailTyping.target * (1.0f + std::sin(time * 18.0f)) * 3.0f;
        tailTip.setTarget(tip);
        tailTip.step(dt, 280.0f, 26.0f);

        tailFlickHold = std::max(0.0f, tailFlickHold - dt);
        tailFlickCooldown = std::max(0.0f, tailFlickCooldown - dt);
        if (tailFlickHold <= 0.0f) {
            tailFlick.setTarget({0.0f, 0.0f});
            tailCurl.target = 0.0f;
            tailAgility.target = 0.0f;
        }
        tailFlick.step(dt, 150.0f, 12.0f);
        tailCurl.step(dt, 135.0f, 10.5f);
        tailAgility.step(dt, 40.0f, 10.0f);

        // ---- 工作台摊开/收起：真实键鼠输入即就地摊开，静默 8s 变暗、45s 收起，四足行走强制收起 ----
    deskIdleSec_ += dt;
    {
        float deskTarget = (deskIdleSec_ > 45.0f) ? 0.0f : (deskIdleSec_ > 8.0f ? 0.55f : 1.0f);
        if (walking) deskTarget = 0.0f;
        deskBlend.target = deskTarget;
        deskBlend.step(dt, 55.0f, 13.0f);   // 约 0.35s 到位
    }

    // ---- 行走步态：对角小跑（LF+RH 同相 / RF+LH 反相），用 walkBlend 在静/动目标之上插值 ----
        {
            float gate = (walking && scruff <= 0.24f && dizzy <= 0.35f && lie <= 0.45f) ? 1.0f : 0.0f;
            walkBlend.target = gate;
            walkBlend.step(dt, 200.0f, 22.0f);
            float wb = std::clamp(walkBlend.value, 0.0f, 1.0f);
            float freq = std::clamp(1.35f + walkSpeedCanvas * 0.020f, 1.85f, 2.40f);  // 步频 1.85~2.40Hz：小碎步快频，步幅小才像猫小跑
            if (gate > 0.5f) {
                gaitPhase = std::fmod(gaitPhase + dt * freq * 6.2831853f, 6.2831853f);
            }
            walkBob = wb * std::sin(gaitPhase * 2.0f + 0.6f) * 1.7f;   // 躯干随步频轻微起伏（小跑颠动感）
            // 四足重心左右转移：与步频同步的 ±3° 滚转，wb=0 时归零
            bodyRoll.target = wb * std::sin(gaitPhase) * 0.052f;
            if (wb > 0.002f) {
                const float kPi     = 3.14159265f;
                const float kDuty   = 0.62f;   // 支撑相占整周期比例（trot 60% 左右最稳）
                const float liftF   = 6.5f;    // 前爪抬腿高度（向上为负）
                const float liftH   = 5.5f;    // 后爪抬腿高度
                // 步幅按真实速度反推：支撑相内脚掌必须恰好以体速后移，否则就是滑步/踩空。
                // 步幅上限收紧到 4.5：步幅一大腿就被拉长成"高跷"，正面视角靠快频小步出速度。
                float halfStride = std::clamp(walkSpeedCanvas / freq * kDuty * 0.5f, 2.0f, 6.0f);
                auto gaitPoint = [&](Pt rest, float phase, float lift) {
                    float c = std::fmod(phase, 6.2831853f);
                    if (c < 0.0f) c += 6.2831853f;
                    float u = c / 6.2831853f;
                    float dx, dy;
                    if (u < kDuty) {                       // 支撑相：脚掌贴地，由前向后
                        float s = u / kDuty;
                        dx = halfStride * (1.0f - 2.0f * s);
                        dy = 0.0f;
                    } else {                               // 摆动相：抬脚离地，由后向前
                        float s = (u - kDuty) / (1.0f - kDuty);
                        float e = s * s * (3.0f - 2.0f * s);
                        dx = -halfStride + 2.0f * halfStride * e;
                        dy = -lift * std::sin(kPi * s);
                    }
                    return Pt{ rest.x + dx * wb, rest.y + dy * wb };
                };
                // 四足落地点：脚掌 Rest 随 walkBlend 下探到统一地平面 WalkGroundY（wb=0 时与坐姿完全一致）
                // 后爪同时外摆，跟外扩后的后髋对齐，避免腿斜成劈叉
                Pt fRestL = { LeftPawRest.x,       LeftPawRest.y       + wb * WalkFootReachF };
                Pt fRestR = { RightPawRest.x,      RightPawRest.y      + wb * WalkFootReachF };
                Pt hRestL = { BackLeftPawRest.x  - wb * WalkHindSplay, BackLeftPawRest.y  + wb * WalkFootReachH };
                Pt hRestR = { BackRightPawRest.x + wb * WalkHindSplay, BackRightPawRest.y + wb * WalkFootReachH };
                // 行走时左前爪若正在鼠标/数位笔跟随，不要用步态点覆盖它的 target，
                // 否则行走期间的鼠标反馈会被步态顶掉（键盘键入态同理）。
                if (!leftPawTyping && !leftPawOnMouse) leftPaw.setTarget(gaitPoint(fRestL, gaitPhase, liftF));
                if (!rightPawTyping) rightPaw.setTarget(gaitPoint(fRestR, gaitPhase + kPi, liftF));
                backLeftPaw.setTarget(gaitPoint(hRestL, gaitPhase + kPi, liftH));
                backRightPaw.setTarget(gaitPoint(hRestR, gaitPhase, liftH));
            } else {
                backLeftPaw.setTarget(BackLeftPawRest);
                backRightPaw.setTarget(BackRightPawRest);
            }
            backLeftPaw.step(dt, 620.0f, 34.0f);
            backRightPaw.step(dt, 620.0f, 34.0f);
        }

        leftPaw.step(dt, 360.0f, 24.0f);
        rightPaw.step(dt, 360.0f, 24.0f);
        hindFoot.step(dt, 320.0f, 22.0f);
        hindFootActive.step(dt, 260.0f, 22.0f);

        // 4. Body lean, squash & ear motion
        float targetShiftX = 0.0f, targetBodyTilt = 0.0f;
        // 行走时不再施加“按在鼠标上”的固定左倾（-10px / -0.075 弧度），交给步态 bob；
        // 否则边走边动鼠标时身体会一直歪着。
        if (leftPawOnMouse && !rightPawTyping && walkBlend.value < 0.30f) {
            targetShiftX = -10.0f;
            targetBodyTilt = -0.075f;
        } else if (leftPawOnMouse && rightPawTyping) {
            targetShiftX = -3.0f;
            targetBodyTilt = (rightPaw.point().x - 196.0f) * 0.0008f;
        } else if (leftPawTyping || rightPawTyping) {
            float avgX = ((leftPawTyping ? leftPaw.point().x : 184.0f) + (rightPawTyping ? rightPaw.point().x : 184.0f)) * 0.5f;
            targetShiftX = (avgX - 184.0f) * 0.14f;
            targetBodyTilt = (avgX - 184.0f) * 0.0011f;
        }
        bodyShiftX.target = std::clamp(targetShiftX, -16.0f, 16.0f);
        bodyTilt.target = std::clamp(targetBodyTilt, -0.12f, 0.12f) + scruffSwing.value * scruff;
        // 行走时躯干下沉压扁（低伏四足），并按步频做轻微纵向浮动，避免“直立行走”的观感
        float wbSq = std::clamp(walkBlend.value, 0.0f, 1.0f);
        bodySquash.target = 1.0f - hunt * 0.11f + scruff * 0.16f - wbSq * 0.16f
            + wbSq * std::sin(gaitPhase * 2.0f + 0.6f) * 0.018f;
        headOffsetY.target = ((leftPawTyping || rightPawTyping) ? 3.5f : (sleepiness * 5.0f + hunt * 10.5f))
            - scruff * 10.0f;
        earFold.target = std::max(petHeadIntensity * 0.7f, petBodyIntensity * 0.45f) + sleepiness * 0.25f - hunt * 0.18f
            + scruff * 0.35f + anger * 0.45f + dizzy * 0.35f;
        earTwitch.target = 0.0f;

        bodyShiftX.step(dt, 140.0f, 18.0f);
        bodyTilt.step(dt, 140.0f, 18.0f);
        bodyRoll.step(dt, 150.0f, 19.0f);
        bodySquash.step(dt, 280.0f, 18.0f);
        headOffsetY.step(dt, 180.0f, 19.0f);
        earFold.step(dt, 120.0f, 16.0f);
        earTwitch.step(dt, 320.0f, 16.0f);

        // 5. 2.5D Head Turning (Yaw + Pitch) & Eye Tracking (Windows screen Y is top-down!)
        bool typingRecently = !activeKeys.empty() || (now - engine.lastKeyActivityTime < 0.65);
        bool mouseMovedRecently = (now - engine.lastMouseMoveTime < 1.2);
        Pt eyeOrigin = { SeatAnchor.x + bodyShiftX.value, 124.0f + headOffsetY.value };

        float winW = std::max(1.0f, (float)(windowRect.right - windowRect.left));
        float winScale = std::max(0.2f, winW / CanvasWidth);
        float headScreenX = (float)windowRect.left + eyeOrigin.x * winScale;
        float headScreenY = (float)windowRect.top  + eyeOrigin.y * winScale;

        float curDx = ((float)engine.lastCursorPos.x - headScreenX) / 290.0f;
        float curDy = ((float)engine.lastCursorPos.y - headScreenY) / 260.0f;
        float curMag = std::hypot(curDx, curDy);
        float clampedCur = std::min(1.0f, curMag);
        float cursorNX = curMag > 0.001f ? (curDx / curMag) * clampedCur : 0.0f;
        float cursorNY = curMag > 0.001f ? (curDy / curMag) * clampedCur : 0.0f;

        float lookX = cursorNX, lookY = cursorNY;
        if (typingRecently && !mouseMovedRecently && hasLastTypedPoint_) {
            lookX = std::clamp((lastTypedPoint_.x - eyeOrigin.x) / 95.0f, -0.85f, 0.85f);
            lookY = std::clamp((lastTypedPoint_.y - eyeOrigin.y) / 125.0f, -0.3f, 0.92f);
        } else if (typingRecently && mouseMovedRecently && hasLastTypedPoint_) {
            float kdx = std::clamp((lastTypedPoint_.x - eyeOrigin.x) / 95.0f, -0.85f, 0.85f);
            lookX = cursorNX * 0.72f + kdx * 0.28f;
            lookY = cursorNY * 0.72f + 0.25f;
        }

        if (sleepiness > 0.45f) {
            headYaw.target = 0.0f;
            headPitch.target = 0.45f * sleepiness;
        } else {
            headYaw.target = std::clamp(lookX, -1.0f, 1.0f);
            headPitch.target = std::clamp(lookY, -1.0f, 1.0f);
        }
        float headStiff = 88.0f + hunt * 75.0f;
        float headDamp  = 14.5f + hunt * 4.5f;
        headYaw.step(dt, headStiff, headDamp);
        headPitch.step(dt, headStiff, headDamp);

        if (now - lastPetTime_ > 0.28) {
            headTilt.target = bodyTilt.target * 0.45f + headYaw.value * (0.11f + hunt * 0.05f) - headYaw.value * headPitch.value * 0.04f + lie * 0.12f;
        }
        headTilt.step(dt, 130.0f, 16.0f);

        eyeGaze.setTarget({ lookX * 0.88f, lookY * 0.85f });
        eyeGaze.step(dt, 210.0f + hunt * 80.0f, 21.0f);

        if (hindFootActive.value > 0.3f) {
            pupilScale.target = 1.24f;
        } else if (now - engine.lastKeyActivityTime > 0.45 && now - engine.lastMouseClickTime > 0.45) {
            pupilScale.target = 1.0f;
        }
        pupilScale.step(dt, 150.0f, 18.0f);

        // 6. Blinking (no blinking during locked-on hunting!)
        if (isBlinking_) {
            blinkTimer_ += dt;
            constexpr float blinkDur = 0.14f;
            if (blinkTimer_ >= blinkDur) {
                isBlinking_ = false;
                blinkProgress_ = 0.0f;
                nextBlinkTime_ = time + randRange(2.6f, 5.6f);
            } else {
                blinkProgress_ = std::sin((blinkTimer_ / blinkDur) * 3.14159265f);
            }
        } else if (time >= nextBlinkTime_ && sleepiness < 0.5f && petHeadIntensity < 0.3f && hunt < 0.35f) {
            isBlinking_ = true;
            blinkTimer_ = 0.0f;
        }

        // 7. Tail wag speed
        float kpmBoost = std::min(2.4f, (float)engine.currentKPM() / 160.0f);
        float petBoost = std::max(petHeadIntensity, petBodyIntensity) * 1.4f;
        float agilityBoost = std::clamp(tailAgility.value, 0.0f, 1.0f) * 3.2f;
        float tailSpeed = 1.85f + kpmBoost + petBoost + hunt * 2.8f + anger * 3.5f + agilityBoost - sleepiness * 1.1f + std::clamp(walkBlend.value, 0.0f, 1.0f) * 1.5f;
        tailPhase += dt * tailSpeed;

        // 8. Keycap glow decay
        std::unordered_set<PhysicalKey> visualActive;
        for (PhysicalKey k : activeKeys) visualActive.insert(visualKeyOf(k));
        for (auto it = keyGlow.begin(); it != keyGlow.end(); ) {
            if (visualActive.count(it->first)) {
                it->second = 1.0f;
                ++it;
            } else {
                it->second -= dt * 4.5f;
                if (it->second <= 0.01f) it = keyGlow.erase(it);
                else ++it;
            }
        }
        for (PhysicalKey vk : visualActive) keyGlow[vk] = 1.0f;

        // 9. Floating keycaps
        for (int i = (int)floatingKeycaps.size() - 1; i >= 0; --i) {
            auto& b = floatingKeycaps[i];
            b.age += dt;
            b.position.x += b.velocity.x * dt;
            b.position.y += b.velocity.y * dt;
            b.velocity.x *= (1.0f - dt * 2.4f);
            b.velocity.y *= (1.0f - dt * 1.6f);
            if (b.age >= b.lifetime) floatingKeycaps.erase(floatingKeycaps.begin() + i);
        }

        // 9.b 对话气泡：原地停留，只推进时间，不做漂移（要读完一句话）
        for (int i = (int)bubbles.size() - 1; i >= 0; --i) {
            if (bubbles[i].age >= bubbles[i].lifetime) bubbles.erase(bubbles.begin() + i);
            else bubbles[i].age += dt;
        }

        // 10. Sparkles / Sleep Z
        for (int i = (int)sparkles.size() - 1; i >= 0; --i) {
            auto& sp = sparkles[i];
            sp.age += dt;
            sp.position.x += sp.velocity.x * dt;
            sp.position.y += sp.velocity.y * dt;
            if (sp.age >= sp.lifetime) sparkles.erase(sparkles.begin() + i);
        }
    }

private:
    float nextBlinkTime_ = 3.2f;
    float blinkProgress_ = 0.0f;
    bool isBlinking_ = false;
    float blinkTimer_ = 0.0f;

    float petStrokeAccum_ = 0.0f;
    double lastPetTime_ = 0.0;
    bool isCurrentlyPetting_ = false;
    float petSparkleCooldown_ = 0.0f;
    float sleepZCooldown_ = 0.0f;

    PhysicalKey recentLeftKey_ = PhysicalKey::None;
    double recentLeftTime_ = 0.0;
    PhysicalKey recentRightKey_ = PhysicalKey::None;
    double recentRightTime_ = 0.0;
    bool hasLastTypedPoint_ = false;
    Pt lastTypedPoint_ = { 184.0f, 260.0f };

    int badgeCascade_ = 0;
    double lastBadgeTime_ = 0.0;

    static float randRange(float a, float b) {
        static thread_local std::mt19937 rng{ std::random_device{}() };
        std::uniform_real_distribution<float> dist(a, b);
        return dist(rng);
    }

    // MARK: - 气泡文案四级回退（借 dsh-pet 的思路：命令走命令名、路径留文件名、无匹配退回泛化）

    /// 路径只留文件名：C:\a\b\report.md → report.md
    static std::wstring bubbleBasename(const std::wstring& s) {
        size_t slash = s.find_last_of(L"\\/");
        return (slash == std::wstring::npos) ? s : s.substr(slash + 1);
    }

    /// 截到 n 个字符，超出补省略号
    static std::wstring bubbleClip(const std::wstring& s, size_t n) {
        if (s.size() <= n) return s;
        std::wstring w = s.substr(0, n - 1);
        w += L"…";
        return w;
    }

    /// 工具名 → 人话；英文模式直接给原工具名（更准），中文模式查表未命中则回退原名
    static std::wstring bubbleToolLabel(const std::wstring& tool, bool en) {
        if (tool.empty()) return std::wstring();
        if (en) return bubbleClip(tool, 24);
        static const wchar_t* keys[] = { L"read", L"edit", L"write", L"bash", L"shell", L"grep", L"glob",
                                         L"ls", L"webfetch", L"fetch", L"websearch", L"search", L"task",
                                         L"todo", L"test", L"build", L"git", L"mcp", L"skill" };
        static const wchar_t* vals[] = { L"读文件", L"改代码", L"写文件", L"跑命令", L"跑命令", L"搜代码", L"找文件",
                                         L"看目录", L"取网页", L"取网页", L"查资料", L"查资料", L"派任务",
                                         L"记待办", L"跑测试", L"编译中", L"提交", L"调工具", L"用技能" };
        std::wstring low = tool;
        for (size_t i = 0; i < low.size(); ++i)
            if (low[i] >= L'A' && low[i] <= L'Z') low[i] = (wchar_t)(low[i] - L'A' + L'a');
        for (int i = 0; i < 19; ++i)
            if (low.rfind(keys[i], 0) == 0) return vals[i];
        return bubbleClip(tool, 24);
    }

    /// 状态泛化句（最后一级兜底）
    static std::wstring bubbleStateText(int state, bool en) {
        static const wchar_t* zh[] = { L"思考中…", L"干活中…", L"完成!", L"出错了", L"发呆中…" };
        static const wchar_t* enx[] = { L"thinking", L"working", L"done", L"error", L"idle" };
        int i = (state >= 0 && state <= 3) ? state : 4;
        return en ? enx[i] : zh[i];
    }

    /// 四级回退：detail（含路径取文件名）→ tool 友好名 → 状态泛化句
    static std::wstring bubbleCompose(int state, const std::wstring& detail, const std::wstring& tool, bool en) {
        std::wstring d = detail;
        if (!d.empty()) {
            // 只有「整条就是一个路径」才削成文件名；带说明的长句保留原样，否则会把"在哪儿做"削没了
            bool hasSlash = (d.find(L"\\") != std::wstring::npos || d.find(L"/") != std::wstring::npos);
            bool hasSpace = (d.find(L' ') != std::wstring::npos);
            if (hasSlash && !hasSpace) d = bubbleBasename(d);
            if (!d.empty()) return bubbleClip(d, 60);   // 气泡自身会断行，这里只防超长
        }
        std::wstring t = bubbleToolLabel(tool, en);
        if (!t.empty()) return t;
        return bubbleStateText(state, en);
    }

    /// 弹一条对话气泡。停留时长按字数估（dsh-pet: delayMs=max(0,durationMs)，尾巴 1500ms，上限 9000ms）
    /// style: 0=陈述 1=碎碎念 2=状态 3=警报
    void spawnBubble(const std::wstring& text, int style, int stateKind, Pt anchor) {
        if (text.empty()) return;
        // 设置面板里的开关：总开关 / 状态气泡 / 按键碎碎念
        if (!bubblePrefs.enabled) return;
        if (style == 2 && !bubblePrefs.showStatus) return;
        if (style == 1 && !bubblePrefs.showKeys) return;
        // 去重：同文本仍在早期（<1.2s）不重复弹，避免状态抖动刷屏
        for (size_t i = 0; i < bubbles.size(); ++i)
            if (bubbles[i].text == text && bubbles[i].age < 1.2f) return;
        // 同锚点顶替：同位置旧气泡直接进淡出尾巴，防止叠字
        for (size_t i = 0; i < bubbles.size(); ++i) {
            if (fabsf(bubbles[i].anchor.y - anchor.y) < 8.0f) {
                float tail = bubbles[i].lifetime * 0.80f;
                if (bubbles[i].age < tail) bubbles[i].age = tail;
            }
        }
        PetBubble nb;
        nb.text       = text;
        nb.anchor     = anchor;
        nb.style      = style;
        nb.stateKind  = stateKind;
        nb.fontSize   = ((style == 1) ? 11.8f : 13.5f) * bubblePrefs.fontScale;
        nb.maxWidth   = ((style == 1) ? 162.0f : 236.0f) * bubblePrefs.fontScale;
        float holdMs  = 1500.0f + 130.0f * (float)text.size();
        if (style == 1) holdMs *= 0.82f;   // 碎碎念更短，说完就散
        if (style == 2) holdMs *= 0.90f;   // 状态气泡不赖着
        if (holdMs > 9000.0f) holdMs = 9000.0f;
        if (holdMs < 1600.0f) holdMs = 1600.0f;
        holdMs *= bubblePrefs.holdScale;   // 设置面板「停留时长：短 / 标准 / 长」
        if (holdMs > 30000.0f) holdMs = 30000.0f;
        if (holdMs < 900.0f) holdMs = 900.0f;
        nb.lifetime   = holdMs / 1000.0f;
        bubbles.push_back(nb);
        while (bubbles.size() > 3) bubbles.erase(bubbles.begin());
    }

    void spawnFloatingKeycap(const std::wstring& label, Pt pt, double now, int kind = 0) {
        if (getenv("KC_BADGE_LOG")) {
            FILE* lf = fopen("D:\\kaifa\\work\\kurocat-own\\dist\\badge-spawn.log", "a");
            if (lf) {
                char u8[128] = {0};
                WideCharToMultiByte(CP_UTF8, 0, label.c_str(), -1, u8, 127, nullptr, nullptr);
                fprintf(lf, "%.3f kind=%d label=%s\n", now, kind, u8);
                fclose(lf);
            }
        }
        if (label.empty()) return;
        if (now - lastBadgeTime_ < 0.38) badgeCascade_ = (badgeCascade_ + 1) % 6;
        else badgeCascade_ = 0;
        lastBadgeTime_ = now;

        static const float spread[6] = { -10.0f, 14.0f, -22.0f, 26.0f, 2.0f, 36.0f };
        float dx = spread[badgeCascade_] + randRange(-3.0f, 3.0f);
        float startX = std::clamp(pt.x + dx * 0.45f, 55.0f, 315.0f);
        float startY = pt.y - 26.0f - (float)(badgeCascade_ % 2) * 8.0f;

        // 组合键用更长存活时间，读起来更从容
        float life = label.size() > 3 ? 1.55f : 1.25f;
        floatingKeycaps.push_back({
            label,
            { startX, startY },
            { dx * 0.65f, -36.0f - randRange(0.0f, 14.0f) },
            0.0f, life, randRange(-0.07f, 0.07f), kind
        });
        if (floatingKeycaps.size() > 16) {
            floatingKeycaps.erase(floatingKeycaps.begin(), floatingKeycaps.begin() + (floatingKeycaps.size() - 16));
        }
    }
};

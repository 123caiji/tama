#pragma once
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cmath>
#include <cstring>
#include <vector>
#include <algorithm>
#include "CatPhysics.hpp"
#include "TabbyCoat.hpp"
#include "../../shared/CoatPatterns.hpp"
#include "../../shared/SkinSpec.hpp"

enum class CatHitZone {
    None,
    Head,
    Body
};

// The six built-in coats expressed as SkinSpecs, using the exact 8-bit colours the GDI+ renderer always
// used, so built-ins render exactly as before. (skins/*.kurocat are the portable templates of these coats.)
inline const SkinSpec& builtInSkin(CatCoatTheme coat) {
    static const std::vector<SkinSpec> skins = [] {
        auto c8 = [](int r, int g, int b, int a = 255) { return SkinColor::rgba(r / 255.0, g / 255.0, b / 255.0, a / 255.0); };
        const SkinColor black = c8(22, 22, 24);
        const SkinColor milk = c8(0xF2, 0xEE, 0xE4);
        auto tailRings = [&](int r, int g, int b) {
            std::vector<SkinMark> rings;
            for (float x : {50.0f, 78.0f}) {
                SkinMark m;
                m.space = SkinSpace::Tail; m.stroke = true; m.width = 3.5f; m.color = c8(r, g, b, 128);
                m.points = {{x, 8.0f}, {x, -8.0f}};
                rings.push_back(m);
            }
            return rings;
        };
        std::vector<SkinSpec> v(6);
        SkinSpec& k = v[0];
        k.id = "builtin:0"; k.name = "经典小黑猫"; k.builtIn = true;
        k.palette.body = k.palette.legs = k.palette.paws = k.palette.earOuter = k.palette.tail = black;
        k.palette.whiskers = c8(224, 230, 235, 174); k.palette.crease = c8(209, 235, 227, 194);

        SkinSpec& s = v[1];
        s.id = "builtin:1"; s.name = "挖煤暹罗猫"; s.builtIn = true; s.shape.build = SkinBuild::Sleek;
        const SkinColor point = c8(53, 38, 31);
        s.palette.body = c8(246, 239, 228);
        s.palette.bodyShade = c8(234, 219, 200);
        s.palette.points = s.palette.paws = s.palette.earOuter = s.palette.tail = s.palette.legs = point;
        s.palette.pointsMid = c8(106, 80, 65);
        s.palette.earInner = c8(93, 70, 58);
        s.palette.outline = c8(173, 150, 128, 107);
        s.palette.crease = c8(141, 120, 103, 138);
        s.palette.whiskers = c8(122, 99, 83, 158);
        s.palette.nose = c8(36, 23, 20, 242);
        s.palette.mouth = c8(199, 168, 143, 140);

        SkinSpec& h = v[2];
        h.id = "builtin:2"; h.name = "美短（银虎斑加白）"; h.builtIn = true;
        h.palette.body = h.palette.legs = h.palette.earOuter = h.palette.tail = c8(0xC2, 0xC5, 0xC1);
        h.palette.belly = h.palette.paws = milk;
        h.palette.stripes = c8(0x55, 0x59, 0x5A);
        h.palette.whiskers = c8(0x8D, 0x81, 0x70, 174); h.palette.crease = c8(0x8B, 0x81, 0x71, 153);
        h.headSurface = SkinHeadSurface::Plane; h.shape.pawStagger = 0;
        h.marks = skinMarksFromCoat(shorthairMarks());
        for (auto& m : tailRings(0x55, 0x59, 0x5A)) h.marks.push_back(m);

        SkinSpec& o = v[3];
        o.id = "builtin:3"; o.name = "橘白猫"; o.builtIn = true;
        o.palette.body = milk;
        o.palette.legs = o.palette.earOuter = o.palette.tail = c8(0xD8, 0xAA, 0x73);
        o.palette.belly = o.palette.paws = milk;
        o.palette.stripes = c8(0xA5, 0x75, 0x43);
        o.palette.whiskers = c8(0x8D, 0x81, 0x70, 174); o.palette.crease = c8(0x8B, 0x81, 0x71, 153);
        o.headSurface = SkinHeadSurface::Dome; o.shape.pawStagger = 0;
        o.marks = skinMarksFromCoat(orangeWhiteMarks());
        for (auto& m : tailRings(0xA5, 0x75, 0x43)) o.marks.push_back(m);

        SkinSpec& d = v[4];
        d.id = "builtin:4"; d.name = "呆猫"; d.builtIn = true;
        d.palette.body = c8(0x4E, 0x57, 0x92);
        d.palette.legs = c8(0xE3, 0xC9, 0x9F);
        d.palette.paws = c8(0xFF, 0xF1, 0xCD);
        d.palette.earOuter = c8(0x55, 0x5F, 0x9B);
        d.palette.tail = c8(0x28, 0x31, 0x57);
        d.palette.whiskers = c8(0x8D, 0x81, 0x70, 174); d.palette.crease = c8(0x7C, 0x86, 0xBC, 155);

        SkinSpec& t = v[5];
        t.id = "builtin:5"; t.name = "狸花猫"; t.builtIn = true;
        t.palette.body = c8(202, 180, 149);
        t.palette.legs = c8(174, 152, 123);
        t.palette.paws = c8(239, 231, 213);
        t.palette.earOuter = c8(103, 86, 66);
        t.palette.tail = c8(163, 143, 117);
        t.palette.whiskers = c8(104, 85, 65, 174); t.palette.crease = c8(104, 85, 65, 255);

        for (SkinSpec& b : v) b.idleLegsTinted = false;
        return v;
    }();
    int i = std::clamp((int)coat, 0, static_cast<int>(CatCoatTheme::Tabby));
    return skins[(size_t)i];
}

class CatRenderer {
public:
    static constexpr float RadToDeg = 57.2957795f;

    static CatHitZone hitTest(Pt p, const CatPhysics& physics, const SkinSpec& skin) {
        const SkinShape& shape = skin.shape;
        float cx = CatPhysics::SeatAnchor.x + physics.bodyShiftX.value;
        float breath = std::sin(physics.time * 2.1f) * 1.6f;
        Pt headCenter = { cx + physics.bodyTilt.value * 36.0f + physics.headYaw.value * 7.5f,
                          126.0f + buildOf(skin).headLift + physics.headOffsetY.value + physics.headPitch.value * 4.8f + breath * 1.1f };

        // Petting zones follow the reshaped head (size + cheeks) and body (width), plus Dazed Cat hood proportions.
        bool dazed = isDazed(skin);
        float hdx = (p.x - headCenter.x) / ((dazed ? 47.0f : 44.0f) * shape.headScale * shape.cheekFullness);
        float hdy = (p.y - headCenter.y - (dazed ? 3.0f : 0.0f)) / ((dazed ? 40.0f : 38.0f) * shape.headScale);
        if (hdx * hdx + hdy * hdy <= 1.0f) return CatHitZone::Head;

        float bdx = (p.x - cx) / (58.0f * shape.bodyWidth);
        float bdy = (p.y - 196.0f) / 56.0f;
        if (bdx * bdx + bdy * bdy <= 1.0f) return CatHitZone::Body;

        if (p.x >= 58.0f && p.x <= 294.0f && p.y >= 232.0f && p.y <= 296.0f) return CatHitZone::Body;
        return CatHitZone::None;
    }

    /// Edit-mode hit test in unflipped 360x320 canvas coordinates:
    /// 0..3 = corner resize handles, 10 = flip button, 11 = done button, 12 = inside edit box, -1 = outside.
    static int hitTestEditOverlay(Pt p) {
        if (p.x >= 92.0f && p.x <= 178.0f && p.y >= 10.0f && p.y <= 38.0f) return 10;
        if (p.x >= 182.0f && p.x <= 268.0f && p.y >= 10.0f && p.y <= 38.0f) return 11;
        constexpr Pt corners[4] = { {10.0f, 10.0f}, {350.0f, 10.0f}, {10.0f, 310.0f}, {350.0f, 310.0f} };
        for (int i = 0; i < 4; ++i) {
            if (std::hypot(p.x - corners[i].x, p.y - corners[i].y) <= 18.0f) return i;
        }
        if (p.x >= 6.0f && p.x <= 354.0f && p.y >= 6.0f && p.y <= 314.0f) return 12;
        return -1;
    }

    // ===================== 侧视四足行走（真猫轮廓） =====================
    // 正视骨架无法表达四足步态，行走时改用侧视剪影：低伏水平躯干 + 四条短腿 + 上翘尾。
    static void quadLegStroke(Gdiplus::Graphics& g, float rootX, float rootY, float footX, float footY,
                              float rootW, float footW, Gdiplus::Color c, float kneeDir) {
        using namespace Gdiplus;
        float kneeX = rootX + (footX - rootX) * 0.30f + 8.0f * kneeDir;
        float kneeY = rootY + (footY - rootY) * 0.50f;
        Pen up(c, rootW), lo(c, footW);
        up.SetStartCap(LineCapRound); up.SetEndCap(LineCapRound);
        lo.SetStartCap(LineCapRound); lo.SetEndCap(LineCapRound);
        GraphicsPath upper;
        upper.AddBezier(rootX, rootY, rootX + 4.5f * kneeDir, rootY + (kneeY - rootY) * 0.40f,
                        kneeX - 2.5f * kneeDir, kneeY - 4.0f, kneeX, kneeY);
        GraphicsPath lower;
        lower.AddBezier(kneeX, kneeY, kneeX - 2.0f * kneeDir, kneeY + 7.5f, footX + 2.0f * kneeDir, footY - 8.5f, footX, footY);
        g.DrawPath(&up, &upper);
        g.DrawPath(&lo, &lower);
        SolidBrush paw(c);
        g.FillEllipse(&paw, footX - footW * 0.72f, footY - footW * 0.52f, footW * 1.45f, footW * 1.0f);
    }

    static void drawQuadrupedSide(Gdiplus::Graphics& g, float anchorX, float groundY,
                                  const CatPhysics& physics, const SkinSpec& skin, float w) {
        using namespace Gdiplus;
        auto WA = [&](const Color& c) {
            return Color((BYTE)std::clamp(c.GetA() * w, 0.0f, 255.0f), c.GetR(), c.GetG(), c.GetB());
        };
        Color base = col(skin.palette.body);
        bool dark = base.GetR() + base.GetG() + base.GetB() < 210;
        Color nearLimb = WA(shadeCol(base, dark ? 1.75f : 0.86f));
        Color farLimbRaw = shadeCol(base, dark ? 0.42f : 1.35f);
        Color farLimb  = Color((BYTE)std::clamp(235.0f * w, 0.0f, 255.0f),
                               farLimbRaw.GetR(), farLimbRaw.GetG(), farLimbRaw.GetB());
        Color tailCol = WA(col(skin.palette.tail));
        Color bodyCol = WA(base);

        const float bob = physics.walkBob;
        const float cx = anchorX + std::sin(physics.gaitPhase * 2.0f) * 1.3f;

        // 正视四足站立比例（对照参考图：总高≈150px，腿≈30%，躯干≈33%，头+耳≈37%）
        const float hipY   = groundY - 63.0f + bob * 0.30f;
        const float bodyCY = groundY - 74.0f + bob * 0.55f;
        const float bodyRX = 31.0f, bodyRY = 19.0f;
        const float headCY = groundY - 116.0f + bob * 0.85f;
        const float headR  = 20.0f;

        float cyc = physics.gaitPhase / 6.2831853f;
        cyc -= std::floor(cyc);

        auto legAt = [&](float phase, float rx, float reach, Color c, float rw, float fw, float kneeDir) {
            float s = phase - std::floor(phase);
            const float duty = 0.58f;
            float dx, lift;
            if (s < duty) {
                float u = s / duty;
                dx = reach * (1.0f - 2.0f * u);
                lift = 0.0f;
            } else {
                float u = (s - duty) / (1.0f - duty);
                float e = u * u * (3.0f - 2.0f * u);
                dx = -reach + 2.0f * reach * e;
                lift = 10.0f * std::sin(3.14159265f * u);
            }
            quadLegStroke(g, rx, hipY, rx + dx, groundY - lift, rw, fw, c, kneeDir);
        };

        // 远侧（后腿，内侧一对，先画形成层次）
        legAt(cyc,       cx - 11.0f,  9.0f, farLimb,  7.0f, 6.0f, -1.0f);
        legAt(cyc + 0.5f, cx + 11.0f,  9.0f, farLimb,  7.0f, 6.0f,  1.0f);

        // 尾巴：自躯干一侧向后上方翘起
        {
            Pen tp(tailCol, 11.0f);
            tp.SetStartCap(LineCapRound); tp.SetEndCap(LineCapRound);
            GraphicsPath tail;
            float wag = std::sin(physics.gaitPhase * 0.5f) * 3.0f;
            float tx0 = cx - bodyRX + 4.0f, ty0 = bodyCY + 6.0f;
            tail.AddBezier(tx0, ty0,
                           tx0 - 12.0f, ty0 + 14.0f + wag * 0.4f,
                           tx0 - 20.0f, groundY - 30.0f + wag,
                           tx0 - 24.0f, groundY - 12.0f + wag);
            g.DrawPath(&tp, &tail);
        }

        // 躯干：竖椭圆（略上宽下窄）
        {
            SolidBrush bb(bodyCol);
            g.FillEllipse(&bb, cx - bodyRX, bodyCY - bodyRY, bodyRX * 2.0f, bodyRY * 2.0f);
            g.FillEllipse(&bb, cx - bodyRX * 0.86f, bodyCY + bodyRY * 0.25f, bodyRX * 1.72f, bodyRY * 1.30f);
        }

        // 头 + 双耳 + 眼 + 鼻（正视）
        {
            float earTwitch = std::sin(physics.time * 3.1f) * 1.1f;
            SolidBrush eb(bodyCol);
            PointF earL[3] = { PointF(cx - 18.0f, headCY - 8.0f),
                               PointF(cx - 25.0f, headCY - 40.0f + earTwitch),
                               PointF(cx - 2.0f,  headCY - 17.0f) };
            PointF earR[3] = { PointF(cx + 2.0f,  headCY - 17.0f),
                               PointF(cx + 25.0f, headCY - 40.0f + earTwitch),
                               PointF(cx + 18.0f, headCY - 8.0f) };
            g.FillPolygon(&eb, earL, 3);
            g.FillPolygon(&eb, earR, 3);
            g.FillEllipse(&eb, cx - headR, headCY - headR, headR * 2.0f, headR * 2.0f);
            Color eyeBase = col(skin.palette.iris);
            // 虹膜过暗时提亮到可见的黄绿，避免黑猫皮肤下眼睛消失
            int irR = eyeBase.GetR(), irG = eyeBase.GetG(), irB = eyeBase.GetB();
            if (irR + irG + irB < 300) { irR = 208; irG = 214; irB = 122; }
            SolidBrush eye(Color((BYTE)std::clamp(250.0f * w, 0.0f, 255.0f), (BYTE)irR, (BYTE)irG, (BYTE)irB));
            g.FillEllipse(&eye, cx - 13.0f, headCY - 6.0f, 8.0f, 10.0f);
            g.FillEllipse(&eye, cx + 5.0f,  headCY - 6.0f, 8.0f, 10.0f);
            // 竖瞳
            SolidBrush pupil(Color((BYTE)std::clamp(235.0f * w, 0.0f, 255.0f), 24, 26, 20));
            g.FillEllipse(&pupil, cx - 10.0f, headCY - 5.0f, 2.6f, 8.0f);
            g.FillEllipse(&pupil, cx + 7.5f,  headCY - 5.0f, 2.6f, 8.0f);
            // 眼睛高光
            SolidBrush hl(Color((BYTE)std::clamp(200.0f * w, 0.0f, 255.0f), 250, 250, 245));
            g.FillEllipse(&hl, cx - 11.5f, headCY - 4.5f, 3.2f, 3.6f);
            g.FillEllipse(&hl, cx + 6.5f,  headCY - 4.5f, 3.2f, 3.6f);
            // 白色胡须（左右各两根，向外下方展开）
            {
                Color wc((BYTE)std::clamp(210.0f * w, 0.0f, 255.0f), 238, 238, 232);
                Pen wp(wc, 1.6f);
                wp.SetStartCap(LineCapRound); wp.SetEndCap(LineCapRound);
                GraphicsPath ws;
                float wy = headCY + 11.0f;
                ws.AddLine(cx - 6.0f, wy, cx - 24.0f, wy - 3.0f);
                ws.AddLine(cx - 6.0f, wy + 4.0f, cx - 23.0f, wy + 8.0f);
                ws.AddLine(cx + 6.0f, wy, cx + 24.0f, wy - 3.0f);
                ws.AddLine(cx + 6.0f, wy + 4.0f, cx + 23.0f, wy + 8.0f);
                g.DrawPath(&wp, &ws);
            }
            Color noseC = col(skin.palette.nose);
            SolidBrush nose(Color((BYTE)std::clamp(230.0f * w, 0.0f, 255.0f), noseC.GetR(), noseC.GetG(), noseC.GetB()));
            PointF np[3] = { PointF(cx - 4.0f, headCY + 9.0f), PointF(cx + 4.0f, headCY + 9.0f), PointF(cx, headCY + 14.0f) };
            g.FillPolygon(&nose, np, 3);
        }

        // 近侧（前腿，外侧一对，最后画）
        legAt(cyc + 0.5f, cx - 23.0f, 11.0f, nearLimb,  8.5f, 7.0f, -1.0f);
        legAt(cyc,        cx + 23.0f, 11.0f, nearLimb,  8.5f, 7.0f,  1.0f);
    }

    static void draw(Gdiplus::Graphics& g, const CatPhysics& physics, const CatSettings& settings, const SkinSpec& skin) {
        using namespace Gdiplus;
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

        GraphicsState flipState = g.Save();
        // 行走时按移动方向额外翻转一次：用户镜像设置与行走朝向取异或
        bool walkFlip = physics.walkBlend.value >= 0.05f && physics.walkFacingLeft;
        if (settings.flipHorizontal != walkFlip) {
            g.TranslateTransform(CatPhysics::CanvasWidth, 0.0f);
            g.ScaleTransform(-1.0f, 1.0f);
        }

        float breath = std::sin(physics.time * 2.1f) * 1.6f;
        float poseW = std::clamp(physics.walkBlend.value, 0.0f, 1.0f);   // 四足姿态总闸：0=坐姿
        float seatX = CatPhysics::SeatAnchor.x + physics.bodyShiftX.value;
        float scruff = std::clamp(physics.scruffDrag.value, 0.0f, 1.0f);
        float lie = std::clamp(physics.lieIntensity.value, 0.0f, 1.0f);
        float dizzy = std::clamp(physics.dizzyIntensity.value, 0.0f, 1.0f);
        float lieS = lie * lie * (3.0f - 2.0f * lie);
        float dizzyFallRaw = std::clamp((dizzy - 0.50f) / 0.50f, 0.0f, 1.0f);
        float dizzyFall = dizzyFallRaw * dizzyFallRaw * (3.0f - 2.0f * dizzyFallRaw);
        float preWobble = std::clamp((dizzy - 0.12f) / 0.38f, 0.0f, 1.0f) * (1.0f - dizzyFall);

        // 后颈悬空：起吊高度用 smoothstep，避免线性生硬（对齐上游手感）
        float scruffS = scruff * scruff * (3.0f - 2.0f * scruff);
        float seatY = CatPhysics::SeatAnchor.y - scruffS * 44.0f + lieS * 10.0f + physics.scruffSwingY.value * 6.0f + physics.walkBob
                    + poseW * CatPhysics::WalkSeatDY;
        float fallAngle = -dizzyFall * 1.46f + std::sin(physics.time * 9.5f) * 0.16f * preWobble;
        float fallShiftX = dizzyFall * 56.0f;
        float fallShiftY = dizzyFall * 20.0f;

        Pt headCenter = {
            seatX + physics.bodyTilt.value * 36.0f + physics.headYaw.value * 7.5f - lieS * 4.0f,
            126.0f + buildOf(skin).headLift + physics.headOffsetY.value + physics.headPitch.value * 4.8f + breath * 1.1f - scruff * 22.0f + lieS * 60.0f
                  + poseW * CatPhysics::WalkHeadDY
        };

        // 1. Mini White Mouse OR Graphics Tablet (when drawing tablet/stylus is connected!)
        // 被拎起来时，桌上的鼠标/键盘随悬空度淡出（对齐上游「离开桌面」的观感）
        float scruffDeskFade = 1.0f - std::clamp(scruffS / 0.48f, 0.0f, 1.0f);
        scruffDeskFade = scruffDeskFade * scruffDeskFade * (3.0f - 2.0f * scruffDeskFade);
        // 工作台总闸：只随真实键鼠输入摊开，四足行走/被拎起时收起
        float deskAlpha = std::clamp(physics.deskBlend.value, 0.0f, 1.0f) * scruffDeskFade * (1.0f - poseW);

        // 落座软阴影：工作台收起时给猫一个落地着力点，避免悬空观感（摊开时由键盘/桌面垫承担）
        {
            float shade = 1.0f - std::clamp(physics.deskBlend.value, 0.0f, 1.0f);
            shade *= (1.0f - scruffS);
            if (shade > 0.02f) {
                Gdiplus::SolidBrush seatShadow(Gdiplus::Color((BYTE)std::clamp(46.0f * shade, 0.0f, 255.0f), 0, 0, 0));
                g.FillEllipse(&seatShadow, seatX - 33.0f, 247.0f, 66.0f, 9.0f);
                Gdiplus::SolidBrush seatShadow2(Gdiplus::Color((BYTE)std::clamp(26.0f * shade, 0.0f, 255.0f), 0, 0, 0));
                g.FillEllipse(&seatShadow2, seatX - 21.0f, 249.0f, 42.0f, 5.0f);
            }
        }

        if (physics.isTabletActive) {
            drawWithLayerAlpha(g, deskAlpha, [&](Gdiplus::Graphics& lg) { drawTablet(lg, physics, settings.keyboardTheme, settings.eyeTheme); });
            if (!physics.leftPawOnMouse || scruff > 0.25f || dizzy > 0.35f || lie > 0.45f) {
                drawParkedStylus(g, settings.keyboardTheme, settings.eyeTheme);
            }
        } else {
            drawWithLayerAlpha(g, deskAlpha, [&](Gdiplus::Graphics& lg) { Gdiplus::GraphicsState dsk = lg.Save(); lg.TranslateTransform(0.0f, scruffS * 28.0f); drawMouse(lg, physics, settings.keyboardTheme); lg.Restore(dsk); });
        }

        // 2. Mini 65% Mechanical Keyboard (facing cat) + Backlit Glow
        drawWithLayerAlpha(g, deskAlpha, [&](Gdiplus::Graphics& lg) { Gdiplus::GraphicsState dsk = lg.Save(); lg.TranslateTransform(0.0f, scruffS * 28.0f); drawKeyboard(lg, physics, settings.keyboardTheme, settings.eyeTheme, settings.showKeyLegends, settings.keyboardMarquee); lg.Restore(dsk); });

        // 行走：完全照搬「被提起」悬吊造型（同一绘制链路），仅用步态相位驱动四肢跨步
        if (poseW >= 0.50f && scruff < 0.02f) {
            GraphicsState walkState = g.Save();
            // 悬吊造型本身是侧向（头在 x=112、尾在 x=270），朝向必须由行走方向决定：
            // 外层已按 (flipHorizontal != walkFlip) 镜像过一次，这里按需再镜像，使「左走头朝左、右走头朝右」
            const float cShape = 196.0f;                                  // 悬吊造型的视觉中心
            const float aSeat   = CatPhysics::SeatAnchor.x;               // 落座锚点
            const float wCanvas = CatPhysics::CanvasWidth;
            bool outerFlip = (settings.flipHorizontal != walkFlip);
            bool secondFlip = (outerFlip == walkFlip);
            // 平移量按「外层是否已镜像 × 是否再镜像」四种组合反解，保证造型视觉中心落在落座锚点上
            const float mirrorSpan = 2.0f * cShape - wCanvas;               // 二次镜像与外层镜像中心之差
            float walkDx;
            if (!outerFlip) walkDx = secondFlip ? (2.0f * cShape - cShape - aSeat) : (aSeat - cShape);
            else            walkDx = secondFlip ? (aSeat - cShape + mirrorSpan) : ((wCanvas - cShape) - aSeat);
            if (secondFlip) {
                g.TranslateTransform(2.0f * cShape, 0.0f);
                g.ScaleTransform(-1.0f, 1.0f);
            }
            g.TranslateTransform(walkDx, 247.0f - 228.0f + physics.walkBob);
            drawNativeScruffDragCat(g, physics, skin, settings.eyeTheme, 1.0f, physics.gaitPhase);
            g.Restore(walkState);
            g.Restore(flipState);
            return;
        }

        // 悬空：直接使用从上游 v1.4.3 移植的专用悬空姿态（拱背 / 四爪下垂 / 垂尾 / 瞪眼）
        if (scruff > 0.02f) {
            drawNativeScruffDragCat(g, physics, skin, settings.eyeTheme, scruff);
            g.Restore(flipState);
            return;
        }

        // 悬空拉伸 + 掉落姿态：先 Save，再统一变换，最后 Restore
        GraphicsState hangState = g.Save();
        // 四足行走的左右重心转移（绕 seat 旋转 ±3°，wb=0 时不生效）
        if (poseW > 0.01f) {
            g.TranslateTransform(seatX, seatY);
            g.RotateTransform(physics.bodyRoll.value * RadToDeg);
            g.TranslateTransform(-seatX, -seatY);
        }
        if (scruff > 0.02f) {
            float stretch = 1.0f + scruffS * 0.10f;
            g.TranslateTransform(seatX, seatY);
            g.ScaleTransform(1.0f - scruffS * 0.03f, stretch);
            g.RotateTransform(physics.scruffSwing.value * 3.5f * scruffS);
            g.TranslateTransform(-seatX, -seatY);
        }
        if (dizzy > 0.01f) {
            g.TranslateTransform(seatX + fallShiftX, seatY + fallShiftY);
            g.RotateTransform(fallAngle * RadToDeg);
            g.TranslateTransform(-seatX, -seatY);
        }
        if (dizzy > 0.01f) {
            g.TranslateTransform(seatX + fallShiftX, seatY + fallShiftY);
            g.RotateTransform(fallAngle * RadToDeg);
            g.TranslateTransform(-seatX, -seatY);
        }

        if (isDazed(skin)) drawDazedSword(g, seatX, seatY, physics);
        bool drawBlackRim = isClassicBlack(skin);
        bool tailInFront = (physics.tailTyping.value >= 0.5f) || (lieS >= 0.45f);
        if (drawBlackRim) {
            if (!tailInFront) drawTail(g, seatX, seatY, physics, skin, true);
            drawEarsLayer(g, headCenter, physics, skin, true);
            drawUnifiedSilhouette(g, seatX, seatY, headCenter, breath, physics, skin, true);
        }
        // 3. Tail (behind body unless 4-key tail typing or curled up asleep)
        if (!tailInFront) drawTail(g, seatX, seatY, physics, skin);

        // 4. 3D-Projected Ears (behind crown silhouette)
        drawEarsLayer(g, headCenter, physics, skin);

        // 5. Unified C1-Continuous Silhouette (+ regions, colour-point mask, marks)
        drawUnifiedSilhouette(g, seatX, seatY, headCenter, breath, physics, skin);

        // 6. Hind Foot (3rd simultaneous key easter egg!)
        // 行走时让位给步态后腿，否则会同时出现三只后脚。
        if (physics.hindFootActive.value > 0.03f && physics.walkBlend.value < 0.05f) {
            drawHindFoot(g, seatX, seatY, physics, skin);
        }

        // 6b. 行走后腿（两节关节，由步态驱动；静止时仍用躯干底部椭圆）
        // 四足接地阴影：四只爪各投一块径向软影，抬脚越小越淡，消除"悬空面条腿"
        if (poseW > 0.05f) {
            auto footShadow = [&](Pt p, float restY, float rx) {
                float lift = std::clamp((restY - p.y) / 7.0f, 0.0f, 1.0f);
                drawContactShadow(g, p.x, CatPhysics::WalkGroundY - 0.5f, rx * (1.0f - 0.26f * lift),
                                  poseW * (0.82f - 0.58f * lift));
            };
            footShadow(physics.backLeftPaw.point(), CatPhysics::BackLeftPawRest.y, 10.0f);
            footShadow(physics.backRightPaw.point(), CatPhysics::BackRightPawRest.y, 10.0f);
            footShadow(physics.leftPaw.point(), CatPhysics::LeftPawRest.y, 9.0f);
            footShadow(physics.rightPaw.point(), CatPhysics::RightPawRest.y, 9.0f);
        }
        if (physics.walkBlend.value >= 0.05f) {
            drawHindLegsWalking(g, seatX, seatY, physics, skin);
        }

        // 7. 2.5D Eyes & Whiskers (+ optional nose/mouth, yawn, angry vein)
        drawHeadFeatures(g, headCenter, physics, settings.eyeTheme, skin);

        // 7b. Skin stickers anchored to head / neck / tail tip
        if (!skin.decorations.empty()) drawDecorations(g, seatX, seatY, headCenter, physics, skin);

        // 8. Front Paws (Idle Sitting & Dynamic Reaching)
        drawFrontPaws(g, seatX, seatY, breath, physics, skin);

        // 8b. Held Stylus gripped cleanly in the cat's paw when drawing on the graphics tablet!
        if (physics.isTabletActive && physics.leftPawOnMouse && scruff <= 0.25f && dizzy <= 0.35f && lie <= 0.45f) {
            drawHeldStylus(g, physics, settings.keyboardTheme, settings.eyeTheme);
        }

        if (tailInFront) {
            if (drawBlackRim) drawTail(g, seatX, seatY, physics, skin, true);
            drawTail(g, seatX, seatY, physics, skin);
        }

        g.Restore(hangState);   // 结束悬空拉伸变换（fallState 已在此之前恢复）


        // Upright orbiting golden dizzy stars floating right above the head (appear FIRST before falling!)
        if (dizzy > 0.10f) {
            float relX = headCenter.x - seatX;
            float relY = headCenter.y - seatY;
            float worldHeadX = seatX + fallShiftX + relX * std::cos(fallAngle) - relY * std::sin(fallAngle);
            float worldHeadY = seatY + fallShiftY + relX * std::sin(fallAngle) + relY * std::cos(fallAngle);
            float dAlpha = std::min(1.0f, (dizzy - 0.10f) / 0.22f);
            float starLift = 42.0f + dizzyFall * 10.0f;
            GraphicsState ss = g.Save();
            g.TranslateTransform(worldHeadX, worldHeadY - starLift);
            SolidBrush sb(Color((BYTE)(245 * dAlpha), 255, 220, 56));
            for (int i = 0; i < 3; ++i) {
                float ang = physics.dizzyPhase * 0.85f + (float)i * (6.283185f / 3.0f);
                float sx = std::cos(ang) * 26.0f;
                float sy = std::sin(ang) * 6.5f;
                float r = 4.4f * (0.75f + 0.25f * std::sin(ang));
                PointF pts[8];
                float rot = physics.dizzyPhase + (float)i;
                for (int k = 0; k < 8; ++k) {
                    float rad = (k % 2 == 0) ? r : r * 0.42f;
                    float a = rot + (float)k * 0.785398f;
                    pts[k] = PointF(sx + std::cos(a) * rad, sy + std::sin(a) * rad);
                }
                g.FillPolygon(&sb, pts, 8);
            }
            g.Restore(ss);
        }

        // 9. Floating Keycap Badges (keyboard + mouse clicks)
        if (!physics.floatingKeycaps.empty()) {
            if (physics.deskBlend.value > 0.6f) drawFloatingKeycaps(g, physics);
        }

        // 9.b 对话气泡（压在键帽之上，长句停留、自动断行；不跟工作台摊开门控，随时可见）
        if (!physics.bubbles.empty()) drawPetBubbles(g, physics, settings);

        // 10. Subtle Petting Sparkles & Sleep Z
        // 恶作剧：地面上淡出的黑色小爪印
        drawPawPrints(g, physics);
        drawSparkles(g, physics, settings.eyeTheme);

        g.Restore(flipState);

        if (settings.isEditMode) {
            drawEditOverlay(g, settings.isEnglish, settings.scale);
        }
    }

    static void drawEditOverlay(Gdiplus::Graphics& g, bool isEnglish, float scale) {
        using namespace Gdiplus;
        GraphicsPath boxPath;
        addRoundedRect(boxPath, 10.0f, 10.0f, 340.0f, 300.0f, 12.0f);
        SolidBrush tint(Color(18, 41, 143, 250));
        g.FillPath(&tint, &boxPath);

        Pen dashPen(Color(235, 51, 158, 255), 1.8f);
        REAL dashes[2] = { 4.0f, 2.5f };
        dashPen.SetDashPattern(dashes, 2);
        g.DrawPath(&dashPen, &boxPath);

        constexpr Pt corners[4] = { {10.0f, 10.0f}, {350.0f, 10.0f}, {10.0f, 310.0f}, {350.0f, 310.0f} };
        SolidBrush whiteBrush(Color(255, 255, 255, 255));
        Pen handlePen(Color(255, 36, 133, 245), 2.0f);
        for (const auto& c : corners) {
            g.FillEllipse(&whiteBrush, c.x - 6.5f, c.y - 6.5f, 13.0f, 13.0f);
            g.DrawEllipse(&handlePen, c.x - 6.5f, c.y - 6.5f, 13.0f, 13.0f);
        }

        FontFamily ff(L"Segoe UI");
        Font btnFont(&ff, 10.0f, FontStyleBold, UnitPixel);
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        sf.SetLineAlignment(StringAlignmentCenter);

        auto drawBtn = [&](float x, float y, float w, float h, const wchar_t* txt, bool primary) {
            GraphicsPath bp;
            addRoundedRect(bp, x, y, w, h, 11.0f);
            SolidBrush fill(primary ? Color(242, 41, 138, 245) : Color(224, 36, 38, 48));
            Pen rim(Color(72, 255, 255, 255), 0.9f);
            g.FillPath(&fill, &bp);
            g.DrawPath(&rim, &bp);
            g.DrawString(txt, -1, &btnFont, RectF(x, y, w, h), &sf, &whiteBrush);
        };

        drawBtn(94.0f, 12.0f, 82.0f, 24.0f, isEnglish ? L"\u21C4 Flip" : L"\u21C4 \u7FFB\u8F6C", false);
        drawBtn(184.0f, 12.0f, 82.0f, 24.0f, isEnglish ? L"\u2713 Done" : L"\u2713 \u5B8C\u6210", true);

        wchar_t buf[16] = {};
        swprintf_s(buf, L"%.0f%%", scale * 100.0f);
        GraphicsPath sp;
        addRoundedRect(sp, 158.0f, 290.0f, 44.0f, 16.0f, 6.0f);
        SolidBrush spBg(Color(210, 30, 33, 41));
        Font spFont(&ff, 9.5f, FontStyleBold, UnitPixel);
        g.FillPath(&spBg, &sp);
        g.DrawString(buf, -1, &spFont, RectF(158.0f, 290.0f, 44.0f, 16.0f), &sf, &whiteBrush);
    }

private:
    static Gdiplus::Color catBlack(BYTE a = 255)      { return Gdiplus::Color(a, 22, 22, 24); }
    static constexpr float BlackOutlineW = 1.6f;
    static Gdiplus::Color blackOutline(BYTE a = 240)  { return Gdiplus::Color(a, 255, 255, 255); }
    static Gdiplus::Color rgb(unsigned int hex, BYTE a = 255) { return Gdiplus::Color(a, (hex >> 16) & 255, (hex >> 8) & 255, hex & 255); }

    static bool isBuiltInCoat(const SkinSpec& skin, const char* builtinId) { return skin.builtIn && skin.id == builtinId; }
    static bool isClassicBlack(const SkinSpec& skin) { return isBuiltInCoat(skin, "builtin:0"); }
    static bool isSiamese(const SkinSpec& skin)      { return isBuiltInCoat(skin, "builtin:1"); }
    static bool isShorthair(const SkinSpec& skin)    { return isBuiltInCoat(skin, "builtin:2"); }
    static bool isOrangeWhite(const SkinSpec& skin)  { return isBuiltInCoat(skin, "builtin:3"); }
    static bool isDazed(const SkinSpec& skin)        { return isBuiltInCoat(skin, "builtin:4"); }
    static bool isTabby(const SkinSpec& skin)        { return isBuiltInCoat(skin, "builtin:5"); }
    static bool isPatternedBuiltIn(const SkinSpec& skin) { return isShorthair(skin) || isOrangeWhite(skin); }

    // Base skeleton per SkinBuild; SkinShape multipliers are applied on top (all exact no-ops at 1).
    struct Build {
        float headLift;
        float cheekHalfW, crownCtrlW, crownBaseY, cheekY, cheekCtrlTopY, neckPinchX, neckCtrlY;
        float hipHalfW, waistCtrlW, waistCtrlY, botOuterW, botInnerW, botHalfW;
        float earFold, earLen, earInX, earInY, earOutX, earOutY, earTipX, earTipY, earTipSpread;
        float tailWidth;
        float hindLeftX, hindW, hindRightX, hindLeftY, hindLeftH, hindStaggerY, hindStaggerH;
        float idleTopDY, idleTopX, idleBotX, shoulderX, limbStartW, limbEndW;
        bool sleekEyes;
    };
    static const Build& buildOf(const SkinSpec& skin) {
        static const Build standard = { 0.0f,
            42.5f, 26.0f, -30.0f, 5.0f, -14.0f, 2.5f, 24.0f,
            49.0f, 51.5f, -48.0f, 47.0f, 36.0f, 24.0f,
            0.06f, 32.0f, 9.0f, -16.0f, 35.0f, -5.0f, 24.5f, -20.0f, 3.8f,
            11.0f,
            -35.0f, 17.0f, 18.0f, 3.0f, 11.0f, 4.5f, 12.5f,
            30.0f, 18.0f, 16.0f, 20.0f, 19.0f, 13.5f,
            false };
        static const Build sleek = { -3.0f,
            42.5f, 25.0f, -29.5f, 6.5f, -13.0f, 6.5f, 27.5f,
            44.5f, 41.0f, -50.0f, 42.0f, 32.0f, 22.0f,
            0.14f, 29.5f, 10.0f, -16.5f, 35.5f, -4.5f, 25.0f, -18.5f, 4.2f,
            9.5f,
            -31.0f, 15.5f, 15.5f, 3.5f, 12.0f, 4.5f, 12.5f,
            31.0f, 16.5f, 15.0f, 18.5f, 17.0f, 12.5f,
            true };
        return skin.shape.build == SkinBuild::Sleek ? sleek : standard;
    }

    // Scale v around c by k; returns v untouched when k == 1 so default shapes stay bit-identical.
    static float around(float v, float c, float k) { return k == 1.0f ? v : c + (v - c) * k; }

    static BYTE byteOf(double v) { return (BYTE)std::lround(std::clamp(v, 0.0, 1.0) * 255.0); }
    static Gdiplus::Color col(const SkinColor& c) { return Gdiplus::Color(byteOf(c.a), byteOf(c.r), byteOf(c.g), byteOf(c.b)); }
    static Gdiplus::Color withAlpha(const SkinColor& c, BYTE a) { return Gdiplus::Color(a, byteOf(c.r), byteOf(c.g), byteOf(c.b)); }
    // Legacy crease strokes ask for an absolute alpha `a`: opaque-ish creases (like the black cat's mint,
    // alpha >= 0.75) use it as-is, translucent ones scale it by their own alpha (the patterned coats' 0.60)
    // — exactly what the pre-SkinSpec creaseColor(coat, a) produced.
    static Gdiplus::Color creaseWith(const SkinColor& c, BYTE a) { return withAlpha(c, c.a >= 0.75 ? a : (BYTE)(a * (float)c.a)); }

    // Head-local point -> canvas, on the skin's head surface (dome / plane) or flat skull space.
    static Gdiplus::PointF headPoint(SkinPoint p, bool skull, const SkinSpec& skin, Pt head, const CatPhysics& physics, bool whiteSurface = false) {
        float radius = std::max(0.0f, 1.0f - (p.x * p.x) / (46.0f * 46.0f) - (p.y * p.y) / (40.0f * 40.0f));
        float surface = whiteSurface ? (radius * radius * (3.0f - 2.0f * radius)) : std::sqrt(radius);
        float depthVal = skin.headSurface == SkinHeadSurface::Dome ? 29.6f * surface : 27.5f;
        Pt q = skull ? Pt{p.x, p.y} : projectHead3D(p.x, p.y, depthVal, physics.headYaw.value * 0.50f, physics.headPitch.value * 0.36f);
        float hs = skin.shape.headScale;
        q.x *= hs; q.y *= hs;
        float c = std::cos(physics.headTilt.value), s = std::sin(physics.headTilt.value);
        return { head.x + q.x * c - q.y * s, head.y + q.x * s + q.y * c };
    }
    static Gdiplus::PointF bodyPoint(SkinPoint p, const SkinSpec& skin, float seatX, float seatY, const CatPhysics& physics) {
        float bw = skin.shape.bodyWidth;
        float lie = std::clamp(physics.lieIntensity.value, 0.0f, 1.0f);
        float lieS = lie * lie * (3.0f - 2.0f * lie);
        float sy = physics.bodySquash.value * (1.0f - lieS * 0.42f);
        float sx = (1.0f + (1.0f - physics.bodySquash.value) * 0.55f) * (1.0f + lieS * 0.03f);
        float c = std::cos(physics.bodyTilt.value), s = std::sin(physics.bodyTilt.value);
        return {seatX+p.x*bw*sx*c-p.y*sy*s, seatY+p.x*bw*sx*s+p.y*sy*c};
    }
    static Gdiplus::PointF coatMarkPoint(CoatPoint p, bool headSurface, bool skull, CatCoatTheme coat, float seatX, float seatY, Pt head, const CatPhysics& physics, bool whiteSurface = false) {
        if (headSurface) {
            float radius = std::max(0.0f, 1.0f - p.x*p.x/(46.0f*46.0f) - p.y*p.y/(40.0f*40.0f));
            float surface = whiteSurface ? radius*radius*(3.0f - 2.0f*radius) : std::sqrt(radius);
            float depth = coat == CatCoatTheme::OrangeWhite ? 29.6f*surface : 27.5f;
            Pt q = skull ? Pt{p.x,p.y} : projectHead3D(p.x,p.y,depth,physics.headYaw.value*0.50f,physics.headPitch.value*0.36f);
            float c = std::cos(physics.headTilt.value), s = std::sin(physics.headTilt.value);
            return {head.x + q.x*c - q.y*s, head.y + q.x*s + q.y*c};
        }
        float lie = std::clamp(physics.lieIntensity.value, 0.0f, 1.0f);
        float lieS = lie * lie * (3.0f - 2.0f * lie);
        float sy = physics.bodySquash.value * (1.0f - lieS * 0.42f);
        float sx = (1.0f + (1.0f - physics.bodySquash.value) * 0.55f) * (1.0f + lieS * 0.03f);
        float c = std::cos(physics.bodyTilt.value), s = std::sin(physics.bodyTilt.value);
        return {seatX+p.x*sx*c-p.y*sy*s, seatY+p.x*sx*s+p.y*sy*c};
    }
    static void drawCoatMarks(Gdiplus::Graphics& g, float seatX, float seatY, Pt head, const CatPhysics& physics, CatCoatTheme coat) {
        using namespace Gdiplus;
        const auto& marks = coat == CatCoatTheme::Shorthair ? shorthairMarks() : orangeWhiteMarks();
        const CoatMark* bib = nullptr;
        for (const auto& mark : marks) if (mark.head && !mark.skull && mark.rgb == 0xF2EEE4) {
            for (const auto& p : mark.points) if (std::abs(p.x) > 46) { bib = &mark; break; }
            if (bib) break;
        }
        float overlap = std::min(1.0f, std::abs(physics.headYaw.value) * std::max(0.0f, physics.headPitch.value));
        float coverage = overlap * overlap * (3.0f - 2.0f * overlap);
        for (const auto& mark : marks) {
            if (mark.clipToBib && coverage == 0) continue;
            GraphicsState saved = g.Save();
            if (mark.clipToBib && bib) {
                std::vector<PointF> clipPoints;
                for (const auto& p : bib->points) clipPoints.push_back(coatMarkPoint(p, true, false, coat, seatX, seatY, head, physics, true));
                GraphicsPath clip; clip.AddPolygon(clipPoints.data(), (INT)clipPoints.size()); g.SetClip(&clip, CombineModeIntersect);
            }
            std::vector<PointF> points;
            for (auto p : mark.points) {
                if (mark.clipToBib) {
                    float rim = std::min(1.0f, std::max(0.0f, (p.y - 20.0f) / 6.0f));
                    p.x *= 1.0f - 0.5f * rim * (1.0f - coverage);
                    if (p.y > 20.0f) p.y = 20.0f + (p.y - 20.0f) * (0.75f + 0.25f * coverage);
                }
                points.push_back(coatMarkPoint(p, mark.head, mark.skull, coat, seatX, seatY, head, physics, mark.rgb == 0xF2EEE4));
            }
            GraphicsPath path;
            Color color = rgb(mark.rgb, (BYTE)(mark.alpha * 255));
            if (mark.width == 0) { path.AddPolygon(points.data(), (INT)points.size()); SolidBrush brush(color); g.FillPath(&brush, &path); }
            else { path.AddLines(points.data(), (INT)points.size()); Pen pen(color, mark.width); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound); pen.SetLineJoin(LineJoinRound); g.DrawPath(&pen, &path); }
            g.Restore(saved);
        }
    }
    template <class Map>
    static std::vector<Gdiplus::PointF> mapPoints(const std::vector<SkinPoint>& pts, Map map) {
        std::vector<Gdiplus::PointF> out;
        out.reserve(pts.size());
        for (const SkinPoint& p : pts) out.push_back(map(p));
        return out;
    }
    // Strokes get round caps, except tail-space strokes (bands around the tail) which are cut flat.
    template <class Map>
    static void drawMark(Gdiplus::Graphics& g, const SkinMark& mark, Map map, bool roundCaps = true) {
        using namespace Gdiplus;
        std::vector<PointF> points = mapPoints(mark.points, map);
        GraphicsPath path;
        Color color = col(mark.color);
        if (!mark.stroke) { path.AddPolygon(points.data(), (INT)points.size()); SolidBrush brush(color); g.FillPath(&brush, &path); }
        else if (!roundCaps) {
            Pen pen(color, mark.width);
            if (points.size() == 2) g.DrawLine(&pen, points[0].X, points[0].Y, points[1].X, points[1].Y);
            else { pen.SetLineJoin(LineJoinRound); g.DrawLines(&pen, points.data(), (INT)points.size()); }
        }
        else { path.AddLines(points.data(), (INT)points.size()); Pen pen(color, mark.width); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound); pen.SetLineJoin(LineJoinRound); g.DrawPath(&pen, &path); }
    }
    template <class Map>
    static void drawRegion(Gdiplus::Graphics& g, const SkinRegion& region, Map map) {
        using namespace Gdiplus;
        std::vector<PointF> points = mapPoints(region.flat, map);
        SolidBrush brush(col(region.fill));
        g.FillPolygon(&brush, points.data(), (INT)points.size(), FillModeWinding);
    }
    // The head (above) or body (below) side of the jaw line, following the head like head marks do.
    static void jawSide(Gdiplus::GraphicsPath& path, bool headSide, const SkinSpec& skin, Pt head, const CatPhysics& physics) {
        std::vector<Gdiplus::PointF> pts = mapPoints(skinJawSide(headSide, skin.shape.cheekFullness),
            [&](SkinPoint p) { return headPoint(p, false, skin, head, physics); });
        path.AddPolygon(pts.data(), (INT)pts.size());
    }

    static Gdiplus::Color eyePrimary(EyeColorTheme t, BYTE a = 255) {
        switch (t) {
            case EyeColorTheme::NeonChartreuse: return Gdiplus::Color(a, 201, 242, 64);
            case EyeColorTheme::SiameseBlue:    return Gdiplus::Color(a, 176, 218, 242);
            case EyeColorTheme::WarmAmber:      return Gdiplus::Color(a, 250, 194, 56);
            case EyeColorTheme::IceCyan:        return Gdiplus::Color(a, 115, 235, 245);
            case EyeColorTheme::ReferenceHazel: return Gdiplus::Color(a, 218, 178, 87);
            case EyeColorTheme::OliveGold:      return Gdiplus::Color(a, 191, 179, 102);
            case EyeColorTheme::SoftAmber: return Gdiplus::Color(a, 217, 173, 85);
        }
        return Gdiplus::Color(a, 201, 242, 64);
    }

    static Gdiplus::Color blendColor(Gdiplus::Color a, Gdiplus::Color b, float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        auto lerp = [t](BYTE x, BYTE y) -> BYTE { return (BYTE)std::clamp((int)(x + (y - x) * t + 0.5f), 0, 255); };
        return Gdiplus::Color(lerp(a.GetA(), b.GetA()), lerp(a.GetR(), b.GetR()), lerp(a.GetG(), b.GetG()), lerp(a.GetB(), b.GetB()));
    }

    // Hue wheel helper for the keyboard marquee (one full hue cycle per sweep).
    static Gdiplus::Color hsvColor(float h, float s, float v, BYTE a = 255) {
        h = h - std::floor(h);
        float c = v * s;
        float x = c * (1.0f - std::fabs(std::fmod(h * 6.0f, 2.0f) - 1.0f));
        float m = v - c;
        float r = 0.0f, g = 0.0f, b = 0.0f;
        switch ((int)(h * 6.0f) % 6) {
            case 0: r = c; g = x; break;
            case 1: r = x; g = c; break;
            case 2: g = c; b = x; break;
            case 3: g = x; b = c; break;
            case 4: r = x; b = c; break;
            default: r = c; b = x; break;
        }
        return Gdiplus::Color(a, (BYTE)((r + m) * 255.0f), (BYTE)((g + m) * 255.0f), (BYTE)((b + m) * 255.0f));
    }

    static void addRoundedRect(Gdiplus::GraphicsPath& p, float x, float y, float w, float h, float r) {
        float d = std::min(r * 2.0f, std::min(w, h));
        if (d <= 0.5f) {
            p.AddRectangle(Gdiplus::RectF(x, y, w, h));
            return;
        }
        p.AddArc(x, y, d, d, 180.0f, 90.0f);
        p.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
        p.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
        p.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
        p.CloseFigure();
    }

    static void addQuadPoly(Gdiplus::GraphicsPath& p, Pt tl, Pt tr, Pt br, Pt bl) {
        Gdiplus::PointF pts[4] = { {tl.x, tl.y}, {tr.x, tr.y}, {br.x, br.y}, {bl.x, bl.y} };
        p.AddPolygon(pts, 4);
    }

    static void addQuadBezier(Gdiplus::GraphicsPath& p, Pt p0, Pt ctrl, Pt p2) {
        // Convert quadratic Bezier (p0, ctrl, p2) -> exact cubic Bezier for GDI+
        Gdiplus::PointF c1(p0.x + (2.0f / 3.0f) * (ctrl.x - p0.x), p0.y + (2.0f / 3.0f) * (ctrl.y - p0.y));
        Gdiplus::PointF c2(p2.x + (2.0f / 3.0f) * (ctrl.x - p2.x), p2.y + (2.0f / 3.0f) * (ctrl.y - p2.y));
        p.AddBezier(Gdiplus::PointF(p0.x, p0.y), c1, c2, Gdiplus::PointF(p2.x, p2.y));
    }

    static Pt projectHead3D(float x, float y, float z, float yawRad, float pitchRad) {
        float cy = std::cos(yawRad), sy = std::sin(yawRad);
        float x1 = x * cy + z * sy;
        float z1 = -x * sy + z * cy;
        float cp = std::cos(pitchRad), sp = std::sin(pitchRad);
        float y2 = y * cp + z1 * sp;
        return { x1, y2 };
    }

    static Pt quadPoint(Pt p0, Pt p1, Pt p2, float t) {
        float mt = 1.0f - t;
        return { mt * mt * p0.x + 2.0f * mt * t * p1.x + t * t * p2.x,
                 mt * mt * p0.y + 2.0f * mt * t * p1.y + t * t * p2.y };
    }

    static Pt quadTangent(Pt p0, Pt p1, Pt p2, float t) {
        float mt = 1.0f - t;
        return { 2.0f * mt * (p1.x - p0.x) + 2.0f * t * (p2.x - p1.x),
                 2.0f * mt * (p1.y - p0.y) + 2.0f * t * (p2.y - p1.y) };
    }

    // MARK: - Mini White Mouse (180° facing the cat)

    static void drawMouse(Gdiplus::Graphics& g, const CatPhysics& physics, KeyboardTheme theme) {
        using namespace Gdiplus;
        Pt center = { CatPhysics::MouseBaseCenter.x + physics.mouseOffset.point().x,
                      CatPhysics::MouseBaseCenter.y + physics.mouseOffset.point().y };
        float pressShift = std::max(physics.mousePressLeft.value, physics.mousePressRight.value) * 1.6f;

        GraphicsState st = g.Save();
        g.TranslateTransform(center.x, center.y + pressShift);
        g.RotateTransform(0.22f * RadToDeg);

        SolidBrush shadowBrush(Color(60, 0, 0, 0));
        g.FillEllipse(&shadowBrush, -13.5f, -9.5f, 27.0f, 31.0f);

        Color bodyCol, borderCol, wheelCol;
        if (theme == KeyboardTheme::MidnightHacker) {
            bodyCol = Color(255, 51, 54, 61); borderCol = Color(255, 20, 20, 26); wheelCol = Color(255, 199, 242, 64);
        } else if (theme == KeyboardTheme::RetroCream) {
            bodyCol = Color(255, 227, 222, 209); borderCol = Color(255, 51, 48, 46); wheelCol = Color(255, 224, 107, 61);
        } else {
            bodyCol = Color(255, 244, 242, 236); borderCol = Color(255, 36, 36, 41); wheelCol = Color(255, 245, 176, 41);
        }

        SolidBrush bodyBrush(bodyCol);
        g.FillEllipse(&bodyBrush, -13.5f, -16.5f, 27.0f, 33.0f);

        if (physics.mousePressLeft.value > 0.05f || physics.mousePressRight.value > 0.05f) {
            GraphicsPath clipPath;
            clipPath.AddEllipse(-13.5f, -16.5f, 27.0f, 33.0f);
            GraphicsState cs = g.Save();
            g.SetClip(&clipPath);
            if (physics.mousePressLeft.value > 0.05f) {
                SolidBrush hb(Color((BYTE)(96 * physics.mousePressLeft.value), 201, 242, 64));
                g.FillRectangle(&hb, 0.0f, 0.0f, 14.0f, 17.0f);
            }
            if (physics.mousePressRight.value > 0.05f) {
                SolidBrush hb(Color((BYTE)(96 * physics.mousePressRight.value), 201, 242, 64));
                g.FillRectangle(&hb, -14.0f, 0.0f, 14.0f, 17.0f);
            }
            g.Restore(cs);
        }

        // Front button split seam pointing away from cat (bottom)
        Pen seamPen(Color(82, borderCol.GetR(), borderCol.GetG(), borderCol.GetB()), 1.05f);
        g.DrawLine(&seamPen, 0.0f, 16.0f, 0.0f, 1.5f);

        // Amber scroll wheel on front (bottom) half
        GraphicsPath wheelPath;
        addRoundedRect(wheelPath, -1.9f, 2.5f, 3.8f, 8.5f, 1.9f);
        SolidBrush wheelBrush(wheelCol);
        g.FillPath(&wheelBrush, &wheelPath);

        Pen borderPen(borderCol, 1.7f);
        g.DrawEllipse(&borderPen, -13.5f, -16.5f, 27.0f, 33.0f);
        g.Restore(st);
    }

    // MARK: - Mini 2.5D Graphics Tablet & Stylus

    static void drawTablet(Gdiplus::Graphics& g, const CatPhysics& physics, KeyboardTheme theme, EyeColorTheme eyeTheme) {
        using namespace Gdiplus;
        Pt tl = CatPhysics::tabletQuadPoint(0.0f, 0.0f);
        Pt tr = CatPhysics::tabletQuadPoint(1.0f, 0.0f);
        Pt bl = CatPhysics::tabletQuadPoint(0.0f, 1.0f);
        Pt br = CatPhysics::tabletQuadPoint(1.0f, 1.0f);
        constexpr float depth = 3.6f;

        Color baseCol, bodyCol, padCol, keyCol, accentCol;
        if (theme == KeyboardTheme::MidnightHacker) {
            baseCol = Color(255, 13, 13, 18); bodyCol = Color(255, 28, 31, 38);
            padCol = Color(255, 41, 43, 54); keyCol = Color(255, 61, 64, 77); accentCol = Color(255, 199, 242, 64);
        } else if (theme == KeyboardTheme::RetroCream) {
            baseCol = Color(255, 56, 54, 48); bodyCol = Color(255, 84, 79, 71);
            padCol = Color(255, 107, 99, 89); keyCol = Color(255, 138, 128, 115); accentCol = Color(255, 224, 107, 61);
        } else {
            baseCol = Color(255, 26, 26, 31); bodyCol = Color(255, 43, 46, 54);
            padCol = Color(255, 59, 61, 71); keyCol = Color(255, 77, 82, 94); accentCol = Color(255, 245, 176, 41);
        }

        // Drop shadow
        {
            GraphicsPath sp;
            addQuadPoly(sp, {tl.x, tl.y + depth + 2.0f}, {tr.x, tr.y + depth + 2.0f},
                            {br.x, br.y + depth + 2.6f}, {bl.x, bl.y + depth + 2.6f});
            SolidBrush sb(Color(56, 0, 0, 0));
            Pen spen(Color(56, 0, 0, 0), 3.0f); spen.SetLineJoin(LineJoinRound);
            g.FillPath(&sb, &sp); g.DrawPath(&spen, &sp);
        }
        // Lower 3D slab
        {
            GraphicsPath lp;
            addQuadPoly(lp, {tl.x, tl.y + depth}, {tr.x, tr.y + depth}, {br.x, br.y + depth}, {bl.x, bl.y + depth});
            SolidBrush bb(baseCol);
            Pen bp(baseCol, 2.5f); bp.SetLineJoin(LineJoinRound);
            g.FillPath(&bb, &lp); g.DrawPath(&bp, &lp);
        }
        // Top body
        GraphicsPath topPath;
        addQuadPoly(topPath, tl, tr, br, bl);
        {
            SolidBrush tb(bodyCol);
            Pen tp(bodyCol, 2.0f); tp.SetLineJoin(LineJoinRound);
            g.FillPath(&tb, &topPath); g.DrawPath(&tp, &topPath);
            Pen rim(Color(36, 255, 255, 255), 0.9f); rim.SetLineJoin(LineJoinRound);
            g.DrawPath(&rim, &topPath);
        }
        // Recessed active drawing pad
        Pt pTL = CatPhysics::tabletQuadPoint(0.21f, 0.11f);
        Pt pTR = CatPhysics::tabletQuadPoint(0.94f, 0.11f);
        Pt pBR = CatPhysics::tabletQuadPoint(0.94f, 0.89f);
        Pt pBL = CatPhysics::tabletQuadPoint(0.21f, 0.89f);
        GraphicsPath padPath;
        addQuadPoly(padPath, pTL, pTR, pBR, pBL);
        {
            SolidBrush pb(padCol);
            g.FillPath(&pb, &padPath);
        }
        // Corner L-brackets
        {
            Pen cp(Color(88, 255, 255, 255), 0.95f);
            cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound);
            const float corners[4][4] = {
                {0.24f, 0.15f,  0.07f,  0.11f},
                {0.91f, 0.15f, -0.07f,  0.11f},
                {0.24f, 0.85f,  0.07f, -0.11f},
                {0.91f, 0.85f, -0.07f, -0.11f}
            };
            for (const auto& c : corners) {
                Pt pt = CatPhysics::tabletQuadPoint(c[0], c[1]);
                Pt ph = CatPhysics::tabletQuadPoint(c[0] + c[2], c[1]);
                Pt pv = CatPhysics::tabletQuadPoint(c[0], c[1] + c[3]);
                g.DrawLine(&cp, ph.x, ph.y, pt.x, pt.y);
                g.DrawLine(&cp, pt.x, pt.y, pv.x, pv.y);
            }
        }
        // Status LED + 4 ExpressKeys
        Color eyeCol = eyePrimary(eyeTheme);
        Color ledCol = physics.tabletPenPress.value > 0.15f ? eyeCol : accentCol;
        Pt ledPt = CatPhysics::tabletQuadPoint(0.105f, 0.14f);
        {
            SolidBrush glow(Color(95, ledCol.GetR(), ledCol.GetG(), ledCol.GetB()));
            g.FillEllipse(&glow, ledPt.x - 3.6f, ledPt.y - 3.6f, 7.2f, 7.2f);
            SolidBrush lb(ledCol);
            g.FillEllipse(&lb, ledPt.x - 1.35f, ledPt.y - 1.35f, 2.7f, 2.7f);
        }
        {
            SolidBrush kb(keyCol);
            for (float kv : { 0.28f, 0.44f, 0.60f, 0.76f }) {
                GraphicsPath kp;
                addQuadPoly(kp,
                    CatPhysics::tabletQuadPoint(0.06f, kv - 0.05f),
                    CatPhysics::tabletQuadPoint(0.15f, kv - 0.05f),
                    CatPhysics::tabletQuadPoint(0.15f, kv + 0.05f),
                    CatPhysics::tabletQuadPoint(0.06f, kv + 0.05f));
                g.FillPath(&kb, &kp);
            }
        }
        // Live fading ink trail
        if (physics.tabletTrail.size() >= 2) {
            GraphicsState cs = g.Save();
            g.SetClip(&padPath, CombineModeIntersect);
            for (size_t i = 1; i < physics.tabletTrail.size(); ++i) {
                const auto& a = physics.tabletTrail[i - 1];
                const auto& b = physics.tabletTrail[i];
                if (std::hypot(b.point.x - a.point.x, b.point.y - a.point.y) > 22.0f) continue;
                float life = std::max(0.0f, 1.0f - b.age / 0.72f);
                if (life <= 0.01f) continue;
                Pen ink(Color((BYTE)(life * 224.0f), eyeCol.GetR(), eyeCol.GetG(), eyeCol.GetB()), 1.2f + life * 1.4f);
                ink.SetStartCap(LineCapRound); ink.SetEndCap(LineCapRound);
                g.DrawLine(&ink, a.point.x, a.point.y, b.point.x, b.point.y);
            }
            g.Restore(cs);
        }
        // Nib contact glow
        if (physics.leftPawOnMouse && physics.tabletPenPress.value > 0.08f) {
            Pt nib = physics.tabletNib.point();
            float r = 7.0f + physics.tabletPenPress.value * 3.5f;
            GraphicsPath gp;
            gp.AddEllipse(nib.x - r, nib.y - r, r * 2.0f, r * 2.0f);
            PathGradientBrush pgb(&gp);
            pgb.SetCenterColor(Color((BYTE)(115 * physics.tabletPenPress.value), eyeCol.GetR(), eyeCol.GetG(), eyeCol.GetB()));
            Color surr[1] = { Color(0, eyeCol.GetR(), eyeCol.GetG(), eyeCol.GetB()) };
            INT cnt = 1; pgb.SetSurroundColors(surr, &cnt);
            g.FillPath(&pgb, &gp);
        }
    }

    static void drawStylusBody(Gdiplus::Graphics& g, float len, KeyboardTheme theme, EyeColorTheme eyeTheme, float pressed) {
        using namespace Gdiplus;
        Color barrelCol, gripCol, ringCol;
        if (theme == KeyboardTheme::MidnightHacker) {
            barrelCol = Color(255, 33, 36, 43); gripCol = Color(255, 56, 61, 74); ringCol = Color(255, 199, 242, 64);
        } else if (theme == KeyboardTheme::RetroCream) {
            barrelCol = Color(255, 71, 66, 61); gripCol = Color(255, 107, 99, 89); ringCol = Color(255, 224, 107, 61);
        } else {
            barrelCol = Color(255, 46, 48, 59); gripCol = Color(255, 71, 77, 89); ringCol = Color(255, 245, 176, 41);
        }
        GraphicsPath penPath;
        penPath.AddLine(0.0f, 0.0f, 7.5f, -2.4f);
        penPath.AddLine(7.5f, -2.4f, len - 3.0f, -2.6f);
        addQuadBezier(penPath, { len - 3.0f, -2.6f }, { len, -2.4f }, { len, 0.0f });
        addQuadBezier(penPath, { len, 0.0f }, { len, 2.4f }, { len - 3.0f, 2.6f });
        penPath.AddLine(len - 3.0f, 2.6f, 7.5f, 2.4f);
        penPath.CloseFigure();

        Pen halo(Color(204, 245, 245, 245), 1.6f);
        halo.SetLineJoin(LineJoinRound);
        g.DrawPath(&halo, &penPath);
        SolidBrush bb(barrelCol);
        g.FillPath(&bb, &penPath);

        GraphicsState cs = g.Save();
        g.SetClip(&penPath, CombineModeIntersect);
        SolidBrush gb(gripCol);
        g.FillRectangle(&gb, 7.5f, -3.0f, 11.5f, 6.0f);
        SolidBrush rb(ringCol);
        g.FillRectangle(&rb, 19.0f, -3.0f, 2.4f, 6.0f);
        Color nibCol = pressed > 0.15f ? eyePrimary(eyeTheme) : Color(255, 240, 240, 240);
        SolidBrush nb(nibCol);
        g.FillRectangle(&nb, -0.5f, -1.5f, 3.4f, 3.0f);
        SolidBrush sh(Color(60, 255, 255, 255));
        g.FillRectangle(&sh, 8.0f, -1.9f, std::max(1.0f, len - 12.0f), 1.1f);
        g.Restore(cs);

        GraphicsPath btn;
        addRoundedRect(btn, 11.0f, -3.1f, 6.0f, 1.4f, 0.7f);
        SolidBrush btnB(Color(230, 199, 199, 199));
        g.FillPath(&btnB, &btn);
    }

    static void drawParkedStylus(Gdiplus::Graphics& g, KeyboardTheme theme, EyeColorTheme eyeTheme) {
        using namespace Gdiplus;
        Pt nib = CatPhysics::tabletQuadPoint(0.88f, -0.02f);
        Pt tail = CatPhysics::tabletQuadPoint(0.18f, -0.02f);
        float ang = std::atan2(tail.y - nib.y, tail.x - nib.x) * RadToDeg;
        float len = std::hypot(tail.x - nib.x, tail.y - nib.y);

        GraphicsState st = g.Save();
        g.TranslateTransform(nib.x, nib.y + 2.2f);
        g.RotateTransform(ang);
        SolidBrush sb(Color(56, 0, 0, 0));
        g.FillRectangle(&sb, 2.0f, -2.0f, len - 4.0f, 4.5f);
        g.Restore(st);

        st = g.Save();
        g.TranslateTransform(nib.x, nib.y);
        g.RotateTransform(ang);
        drawStylusBody(g, len, theme, eyeTheme, 0.0f);
        g.Restore(st);
    }

    static void drawHeldStylus(Gdiplus::Graphics& g, const CatPhysics& physics, KeyboardTheme theme, EyeColorTheme eyeTheme) {
        using namespace Gdiplus;
        Pt lPos = physics.leftPaw.point();
        float press = std::clamp(physics.tabletPenPress.value, 0.0f, 1.0f);
        Pt nib = { lPos.x - 5.5f, lPos.y + 7.0f + press * 1.4f };
        float angleDeg = (-2.18f + physics.tabletPenTilt.value) * RadToDeg;

        GraphicsState st = g.Save();
        g.TranslateTransform(nib.x, nib.y);
        g.RotateTransform(angleDeg);
        drawStylusBody(g, 35.0f, theme, eyeTheme, press);
        g.Restore(st);
    }

    // MARK: - Mini 65% Mechanical Keyboard (180° facing the cat)

    static std::wstring keycapLegend(PhysicalKey k) {
        switch (k) {
            case PhysicalKey::Escape: return L"ESC";
            case PhysicalKey::Tab: return L"\u21E5";
            case PhysicalKey::CapsLock: return L"\u21EA";
            case PhysicalKey::LeftShift:
            case PhysicalKey::RightShift: return L"\u21E7";
            case PhysicalKey::LeftControl:
            case PhysicalKey::RightControl: return L"Ctrl";
            case PhysicalKey::LeftOption:
            case PhysicalKey::RightOption: return L"Alt";
            case PhysicalKey::LeftCommand:
            case PhysicalKey::RightCommand: return L"Win";
            case PhysicalKey::Backspace: return L"\u232B";
            case PhysicalKey::Enter: return L"\u21B5";
            case PhysicalKey::Space: return L"";
            default: return keyBadgeLabel(k);
        }
    }

    static void drawKeyboard(Gdiplus::Graphics& g, const CatPhysics& physics, KeyboardTheme theme, EyeColorTheme eyeTheme, bool showLegends, bool marquee) {
        using namespace Gdiplus;
        Pt tl = KeyboardLayout::screenQuadPoint(-0.012f, -0.04f);
        Pt tr = KeyboardLayout::screenQuadPoint(1.012f, -0.04f);
        Pt bl = KeyboardLayout::screenQuadPoint(-0.016f, 1.04f);
        Pt br = KeyboardLayout::screenQuadPoint(1.016f, 1.04f);
        constexpr float depth = 4.5f;

        // Shadow
        {
            GraphicsPath sp;
            addQuadPoly(sp, {tl.x, tl.y + depth + 2}, {tr.x, tr.y + depth + 2},
                            {br.x, br.y + depth + 3}, {bl.x, bl.y + depth + 3});
            SolidBrush sb(Color(56, 0, 0, 0));
            g.FillPath(&sb, &sp);
        }

        Color baseCol, deckCol, keyCol, borderCol, accentCol;
        if (theme == KeyboardTheme::MidnightHacker) {
            baseCol = Color(255, 15, 15, 20); deckCol = Color(255, 26, 28, 33);
            keyCol = Color(255, 54, 56, 64); borderCol = Color(242, 28, 28, 33); accentCol = Color(255, 196, 240, 64);
        } else if (theme == KeyboardTheme::RetroCream) {
            baseCol = Color(255, 64, 61, 56); deckCol = Color(255, 97, 92, 84);
            keyCol = Color(255, 230, 224, 209); borderCol = Color(216, 173, 166, 153); accentCol = Color(255, 224, 107, 61);
        } else {
            baseCol = Color(255, 26, 26, 31); deckCol = Color(255, 36, 36, 41);
            keyCol = Color(255, 247, 246, 240); borderCol = Color(190, 199, 196, 189); accentCol = Color(255, 247, 179, 41);
        }

        {
            GraphicsPath lp;
            addQuadPoly(lp, {tl.x, tl.y + depth}, {tr.x, tr.y + depth}, {br.x, br.y + depth}, {bl.x, bl.y + depth});
            SolidBrush bb(baseCol);
            Pen bp(baseCol, 2.5f); bp.SetLineJoin(LineJoinRound);
            g.FillPath(&bb, &lp);
            g.DrawPath(&bp, &lp);
        }
        GraphicsPath deckPath;
        addQuadPoly(deckPath, tl, tr, br, bl);
        {
            SolidBrush db(deckCol);
            Pen dp(deckCol, 2.0f); dp.SetLineJoin(LineJoinRound);
            g.FillPath(&db, &deckPath);
            g.DrawPath(&dp, &deckPath);
        }

        // MARK: - Marquee backlight
        // A comet of light sweeps diagonally under the keycaps: bright head, long fading tail.
        Color glowCol = eyePrimary(eyeTheme, 215);
        float mqHead = physics.marqueePhase - std::floor(physics.marqueePhase);
        // One full hue cycle per sweep, so the deck reads as RGB backlight rather than paint.
        Color mqCol = hsvColor(mqHead + 0.52f, 0.55f, 1.0f);
        auto mqWave = [mqHead, marquee](float t) {
            if (!marquee) return 0.0f;
            float d = mqHead - t;
            if (d < 0.0f) d += 1.0f;
            return std::exp(-d / 0.125f);
        };
        float bandDx = br.x - tl.x, bandDy = br.y - tl.y;
        float bandLen2 = bandDx * bandDx + bandDy * bandDy;
        if (marquee) {
            GraphicsState mqState = g.Save();
            g.SetClip(&deckPath);
            const int kN = 24;
            Color mqColors[kN];
            REAL mqPos[kN];
            for (int i = 0; i < kN; ++i) {
                float t = (float)i / (float)(kN - 1);
                mqPos[i] = t;
                mqColors[i] = Color((BYTE)std::clamp(mqWave(t) * 200.0f, 0.0f, 255.0f),
                                    mqCol.GetR(), mqCol.GetG(), mqCol.GetB());
            }
            LinearGradientBrush band(PointF(tl.x, tl.y), PointF(br.x, br.y), Color(0, 0, 0, 0), Color(0, 0, 0, 0));
            band.SetInterpolationColors(mqColors, mqPos, kN);
            g.FillPath(&band, &deckPath);

            // White-hot lamp at the head of the comet, clipped to the deck.
            Pt head = { tl.x + bandDx * mqHead, tl.y + bandDy * mqHead };
            float hr = 44.0f;
            GraphicsPath hp;
            hp.AddEllipse(head.x - hr, head.y - hr, hr * 2.0f, hr * 2.0f);
            PathGradientBrush hb(&hp);
            hb.SetCenterPoint(PointF(head.x, head.y));
            hb.SetCenterColor(Color(150, 240, 252, 255));
            Color hSurr[1] = { Color(0, mqCol.GetR(), mqCol.GetG(), mqCol.GetB()) };
            INT hCnt = 1;
            hb.SetSurroundColors(hSurr, &hCnt);
            g.FillPath(&hb, &hp);
            g.Restore(mqState);
        }

        constexpr float padU = 0.0028f;
        constexpr float padV = 0.014f;
        Pen keyBorderPen(borderCol, 0.65f);
        FontFamily kbFF(L"Segoe UI");
        StringFormat kbSF;
        kbSF.SetAlignment(StringAlignmentCenter);
        kbSF.SetLineAlignment(StringAlignmentCenter);

        for (const auto& cap : KeyboardLayout::keycaps()) {
            float glow = 0.0f;
            auto it = physics.keyGlow.find(cap.key);
            if (it != physics.keyGlow.end()) glow = it->second;

            // 180° rotated to face the cat
            float su0 = (1.0f - (cap.xUnits + cap.widthUnits)) + padU;
            float su1 = (1.0f - cap.xUnits) - padU;
            float sv0 = (1.0f - (cap.row + 1) / 5.0f) + padV;
            float sv1 = (1.0f - cap.row / 5.0f) - padV;

            float dy = glow * 1.9f;
            Pt kTL = KeyboardLayout::screenQuadPoint(su0, sv0); kTL.y += dy;
            Pt kTR = KeyboardLayout::screenQuadPoint(su1, sv0); kTR.y += dy;
            Pt kBR = KeyboardLayout::screenQuadPoint(su1, sv1); kBR.y += dy;
            Pt kBL = KeyboardLayout::screenQuadPoint(su0, sv1); kBL.y += dy;

            // Where this keycap sits along the marquee axis, and how bright the comet makes it.
            float kcx = (kTL.x + kTR.x + kBR.x + kBL.x) * 0.25f;
            float kcy = (kTL.y + kTR.y + kBR.y + kBL.y) * 0.25f;
            float kt = std::clamp(((kcx - tl.x) * bandDx + (kcy - tl.y) * bandDy) / bandLen2, 0.0f, 1.0f);
            float mq = mqWave(kt);

            GraphicsPath kp;
            addQuadPoly(kp, kTL, kTR, kBR, kBL);
            Color fill = cap.isAmberAccent ? accentCol : keyCol;
            if (mq > 0.015f) {
                // Head of the comet reads hot (near white), the trailing keys stay saturated.
                Color lit = blendColor(mqCol, Color(255, 255, 255, 255), mq * mq * 0.5f);
                fill = blendColor(fill, lit, std::clamp(mq * 0.88f, 0.0f, 0.9f));
            }
            if (glow > 0.02f) fill = blendColor(fill, glowCol, glow * 0.55f);

            SolidBrush kb(fill);
            g.FillPath(&kb, &kp);
            if (mq > 0.10f) {
                Pen litPen(Color((BYTE)std::clamp(mq * 215.0f, 0.0f, 215.0f),
                                 mqCol.GetR(), mqCol.GetG(), mqCol.GetB()), 1.0f);
                g.DrawPath(&litPen, &kp);
            } else {
                g.DrawPath(&keyBorderPen, &kp);
            }

            // Under-key bloom where the beam is hottest, so the light spills between caps.
            if (mq > 0.45f) {
                float bloom = (mq - 0.45f) / 0.55f;
                float br2 = 15.0f;
                GraphicsPath bp;
                bp.AddEllipse(kcx - br2, kcy - br2 * 0.7f, br2 * 2.0f, br2 * 1.4f);
                PathGradientBrush pb(&bp);
                pb.SetCenterPoint(PointF(kcx, kcy));
                pb.SetCenterColor(Color((BYTE)std::clamp(bloom * 135.0f, 0.0f, 135.0f),
                                        mqCol.GetR(), mqCol.GetG(), mqCol.GetB()));
                Color bSurr[1] = { Color(0, mqCol.GetR(), mqCol.GetG(), mqCol.GetB()) };
                INT bCnt = 1;
                pb.SetSurroundColors(bSurr, &bCnt);
                g.FillPath(&pb, &bp);
            }

            if (showLegends) {
                bool isSpace = (cap.key == PhysicalKey::Space);
                std::wstring legend = isSpace ? std::wstring(L"space") : keycapLegend(cap.key);
                if (!legend.empty()) {
                    float cx = (kTL.x + kTR.x + kBR.x + kBL.x) * 0.25f;
                    float cy = (kTL.y + kTR.y + kBR.y + kBL.y) * 0.25f;
                    if (isSpace) {
                        // The spacebar sits right under the cat: its legs hide the middle, and an
                        // unlabeled visible end looked like an odd blank patch beside the cat.
                        // Label the end that stays visible instead.
                        Pt sp = KeyboardLayout::screenQuadPoint(su0 + (su1 - su0) * 0.82f, (sv0 + sv1) * 0.5f);
                        cx = sp.x;
                        cy = sp.y + dy;
                    }
                    Color txtCol = (cap.isAmberAccent || theme != KeyboardTheme::MidnightHacker)
                        ? Color(198, 36, 36, 41)
                        : Color(210, 224, 230, 235);
                    SolidBrush tb(txtCol);
                    float fSz = legend.size() <= 1 ? 5.2f : 3.9f;
                    Font kf(&kbFF, fSz, FontStyleBold, UnitPixel);
                    GraphicsState ks = g.Save();
                    g.TranslateTransform(cx, cy);
                    // The keyboard is laid out 180° to face the cat, so the legends must be too
                    // (upside-down to the viewer, upright from the cat's seat). +3° follows the deck slope.
                    g.RotateTransform(180.0f + 3.0f);
                    g.DrawString(legend.c_str(), -1, &kf, RectF(-14.0f, -7.0f, 28.0f, 14.0f), &kbSF, &tb);
                    g.Restore(ks);
                }
            }
        }

        // Radiant backlit glow halos over pressed keys
        for (const auto& kv : physics.keyGlow) {
            if (kv.second <= 0.05f) continue;
            Pt c = KeyboardLayout::canvasPointForKey(kv.first);
            float r = 17.0f + kv.second * 6.0f;
            GraphicsPath gp;
            gp.AddEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);
            PathGradientBrush pgb(&gp);
            pgb.SetCenterColor(Color((BYTE)(92 * kv.second), glowCol.GetR(), glowCol.GetG(), glowCol.GetB()));
            Color surr[1] = { Color(0, glowCol.GetR(), glowCol.GetG(), glowCol.GetB()) };
            INT cnt = 1;
            pgb.SetSurroundColors(surr, &cnt);
            g.FillPath(&pgb, &gp);
        }
    }

    // MARK: - Tail

    struct TailCurve {
        Gdiplus::PointF root, c1, c2, tip;
        float thickness;
        // Tail space: x = 0 (root) .. 100 (tip) along the curve, y = offset along the left-hand normal.
        Gdiplus::PointF at(SkinPoint p) const {
            float t = std::clamp(p.x / 100.0f, 0.0f, 1.0f);
            float u=1-t;
            float x=u*u*u*root.X+3*u*u*t*c1.X+3*u*t*t*c2.X+t*t*t*tip.X;
            float y=u*u*u*root.Y+3*u*u*t*c1.Y+3*u*t*t*c2.Y+t*t*t*tip.Y;
            float dx=3*u*u*(c1.X-root.X)+6*u*t*(c2.X-c1.X)+3*t*t*(tip.X-c2.X);
            float dy=3*u*u*(c1.Y-root.Y)+6*u*t*(c2.Y-c1.Y)+3*t*t*(tip.Y-c2.Y);
            float len=std::max(0.001f,std::hypot(dx,dy)),n=p.y*thickness;
            return Gdiplus::PointF(x+-dy/len*n,y+dx/len*n);
        }
    };
    /// 把一段绘制渲染到离屏位图，再以 alpha 合成回主画布（用于悬空时桌面淡出）
    static void drawWithLayerAlpha(Gdiplus::Graphics& g, float alpha, const std::function<void(Gdiplus::Graphics&)>& fn) {
        using namespace Gdiplus;
        if (alpha >= 0.995f) { fn(g); return; }
        if (alpha <= 0.005f) return;
        const int W = (int)CatPhysics::CanvasWidth, H = (int)CatPhysics::CanvasHeight;
        Bitmap layer(W, H, PixelFormat32bppARGB);
        {
            Graphics lg(&layer);
            lg.SetSmoothingMode(SmoothingModeAntiAlias);
            lg.SetPixelOffsetMode(PixelOffsetModeHighQuality);
            lg.SetTextRenderingHint(TextRenderingHintAntiAlias);
            lg.Clear(Color(0, 0, 0, 0));
            fn(lg);
        }
        ColorMatrix cm = {
            1, 0, 0, 0, 0,
            0, 1, 0, 0, 0,
            0, 0, 1, 0, 0,
            0, 0, 0, alpha, 0,
            0, 0, 0, 0, 1
        };
        ImageAttributes ia;
        ia.SetColorMatrix(&cm, ColorMatrixFlagsDefault, ColorAdjustTypeBitmap);
        g.DrawImage(&layer, RectF(0, 0, (REAL)W, (REAL)H), 0, 0, W, H, UnitPixel, &ia);
    }

    static TailCurve tailCurve(float seatX, float seatY, const CatPhysics& physics, const SkinSpec& skin) {
        using namespace Gdiplus;
        float p = physics.tailPhase;
        float hunt = std::clamp(physics.huntIntensity.value, 0.0f, 1.0f);
        float agility = std::clamp(physics.tailAgility.value, 0.0f, 1.0f);
        float wag1 = std::sin(p) * (8.0f + hunt * 5.5f + agility * 4.0f);
        float wag2 = std::cos(p * 1.3f) * (6.0f + hunt * 4.5f + agility * 3.5f);
        float huntDrop = hunt * 14.0f;
        float bw = skin.shape.bodyWidth, tl = skin.shape.tailLength;
        float shift = bw == 1.0f ? 0.0f : 34.0f * bw - 34.0f; // tail root stays on the (wider/narrower) hip

        float reach = std::clamp(physics.tailTyping.value, 0.0f, 1.0f);
        float lie = std::clamp(physics.lieIntensity.value, 0.0f, 1.0f);
        float lieS = lie * lie * (3.0f - 2.0f * lie);
        float flickScale = (1.0f - reach) * (1.0f - lieS);
        Pt flick = physics.tailFlick.point();
        float fx = flick.x * flickScale;
        float fy = flick.y * flickScale;
        float curl = physics.tailCurl.value * flickScale;

        TailCurve c;
        c.root = PointF(seatX + 34.0f + shift, seatY - 6.0f);
        c.c1 = PointF(seatX + 64.0f + shift + fx * 0.25f, seatY + 2.0f + wag1 * 0.35f + huntDrop * 0.4f + fy * 0.22f + curl * 0.35f);
        c.c2 = PointF(seatX + 66.0f + wag2 * 0.4f + shift + fx * 0.65f - curl * 0.45f, seatY - 26.0f + wag1 * 0.7f + huntDrop + fy * 0.60f - curl * 0.55f);
        c.tip = PointF(seatX + 91.0f + wag2 * 0.5f + shift + fx, seatY - 30.0f + wag1 * 0.85f + huntDrop + fy);
        for (PointF* q : {&c.c1, &c.c2, &c.tip}) { q->X = around(q->X, c.root.X, tl); q->Y = around(q->Y, c.root.Y, tl); }

        Pt target = physics.tailTip.point();
        c.c1.X += 12.0f * reach;
        c.c1.Y -= 18.0f * reach;
        c.c2.X += (target.x + 24.0f - c.c2.X) * reach;
        c.c2.Y += (target.y - 30.0f - c.c2.Y) * reach;
        c.tip.X += (target.x - c.tip.X) * reach;
        c.tip.Y += (target.y - c.tip.Y) * reach;

        // 四足行走：尾巴整体上扬并略向后收，避免长尾横拖地面被读成第五条腿
        {
            float wbT = std::clamp(physics.walkBlend.value, 0.0f, 1.0f);
            if (wbT > 0.01f) {
                c.root.Y -= 4.0f * wbT;
                c.c1.Y  += 6.0f * wbT;
                c.c2.Y  -= 16.0f * wbT;
                c.tip.Y -= 30.0f * wbT;
                c.tip.X -= 6.0f * wbT;
            }
        }

        // 后颈悬空：尾巴失去支撑自然下垂，随摆动左右甩（对齐上游的 limp droop）
        {
            float scr = std::clamp(physics.scruffDrag.value, 0.0f, 1.0f);
            float scrS = scr * scr * (3.0f - 2.0f * scr);
            if (scrS > 0.001f) {
                float sw = physics.scruffTailSwing.value;
                PointF dRoot(c.root.X, c.root.Y);
                PointF dC1(dRoot.X + 12.0f + sw * 6.0f, dRoot.Y + 26.0f);
                PointF dC2(dRoot.X + 8.0f + sw * 16.0f, dRoot.Y + 54.0f);
                PointF dTip(dRoot.X - 2.0f + sw * 26.0f, dRoot.Y + 76.0f);
                auto mix = [&](PointF a, PointF b) { return PointF(a.X + (b.X - a.X) * scrS, a.Y + (b.Y - a.Y) * scrS); };
                c.c1 = mix(c.c1, dC1);
                c.c2 = mix(c.c2, dC2);
                c.tip = mix(c.tip, dTip);
            }
        }
        // When curling up to sleep, tail sweeps smoothly around the front to wrap cozily around the cat ball!
        float sleepWag = std::sin(p * 0.6f) * 2.0f;
        c.root.X += (seatX + 40.0f + shift - c.root.X) * lieS;
        c.root.Y += (seatY - 2.0f - c.root.Y) * lieS;
        c.c1.X += (seatX + 54.0f + shift - c.c1.X) * lieS;
        c.c1.Y += (seatY + 13.0f - c.c1.Y) * lieS;
        c.c2.X += (seatX + 14.0f - c.c2.X) * lieS;
        c.c2.Y += (seatY + 17.0f - c.c2.Y) * lieS;
        c.tip.X += (seatX - 28.0f - c.tip.X) * lieS;
        c.tip.Y += (seatY + 8.0f + sleepWag - c.tip.Y) * lieS;

        c.thickness = skin.shape.tailThickness;
        return c;
    }

    // 锥形尾巴：沿三次贝塞尔取样，半宽随 t 收细，得到有体积、会收尖的尾巴（等宽 Pen 画出来是"水管"，太生硬）
    static Gdiplus::PointF tailBez(const TailCurve& c, float t) {
        float u = 1 - t;
        float a = u*u*u, b = 3*u*u*t, d = 3*u*t*t, e = t*t*t;
        return Gdiplus::PointF(a*c.root.X + b*c.c1.X + d*c.c2.X + e*c.tip.X,
                               a*c.root.Y + b*c.c1.Y + d*c.c2.Y + e*c.tip.Y);
    }

    static void buildTailTaperPath(Gdiplus::GraphicsPath& p, const TailCurve& c, float width, float grow) {
        using namespace Gdiplus;
        constexpr int N = 24;
        std::vector<PointF> L, R;
        L.reserve(N + 1); R.reserve(N + 1);
        for (int i = 0; i <= N; ++i) {
            float t = (float)i / (float)N;
            PointF pt = tailBez(c, t);
            PointF pPrev = tailBez(c, std::max(0.0f, t - 0.01f));
            PointF pNext = tailBez(c, std::min(1.0f, t + 0.01f));
            float tx = pNext.X - pPrev.X, ty = pNext.Y - pPrev.Y;
            float len = std::max(0.001f, std::hypot(tx, ty));
            float nx = -ty / len, ny = tx / len;
            float hw = (width * 0.5f + grow) * (1.0f - 0.46f * t * t);
            L.push_back(PointF(pt.X + nx * hw, pt.Y + ny * hw));
            R.push_back(PointF(pt.X - nx * hw, pt.Y - ny * hw));
        }
        std::vector<PointF> Rrev(R.rbegin(), R.rend());
        p.StartFigure();
        p.AddLines(L.data(), (INT)L.size());
        p.AddLine(L.back(), Rrev.front());
        p.AddLines(Rrev.data(), (INT)Rrev.size());
        p.CloseFigure();
    }

    static void drawTail(Gdiplus::Graphics& g, float seatX, float seatY, const CatPhysics& physics, const SkinSpec& skin, bool outlineOnly = false) {
        using namespace Gdiplus;
        TailCurve c = tailCurve(seatX, seatY, physics, skin);
        // 四足时尾巴根部向躯干内部收一点，避免整条尾巴像棍子插在身体外侧
        {
            float wbr = std::clamp(physics.walkBlend.value, 0.0f, 1.0f);
            if (wbr > 0.02f) {
                float k = 0.30f * wbr;
                c.root.X += (seatX - c.root.X) * k;
                c.root.Y += (seatY - 10.0f - c.root.Y) * k;
                c.c1.X   += (seatX - c.c1.X) * (k * 0.35f);
                c.c1.Y   += (seatY - 10.0f - c.c1.Y) * (k * 0.35f);
            }
        }
        // 后颈悬空时尾巴绕根部滞后摆动：直接旋转贝塞尔控制点（避免 Graphics 状态泄漏）
        {
            float ang = physics.scruffTailSwing.value * 9.0f * (3.14159265f / 180.0f);
            if (std::abs(ang) > 0.001f) {
                float cs = std::cos(ang), sn = std::sin(ang);
                float rx = c.root.X, ry = c.root.Y;
                auto rot = [&](Gdiplus::PointF p) -> Gdiplus::PointF {
                    float dx = p.X - rx, dy = p.Y - ry;
                    return Gdiplus::PointF(rx + dx * cs - dy * sn, ry + dx * sn + dy * cs);
                };
                c.c1 = rot(c.c1); c.c2 = rot(c.c2); c.tip = rot(c.tip);
            }
        }
        float width = isDazed(skin) ? 13.0f : (buildOf(skin).tailWidth * skin.shape.tailThickness);

        // 四足行走时尾巴改为锥形实体（坐姿仍走原等宽笔划，保证 walkBlend==0 像素级不变）
        float wbq = std::clamp(physics.walkBlend.value, 0.0f, 1.0f);
        bool taperTail = wbq > 0.45f && !skin.hasPartArt(SkinSpace::Tail)
                         && !isTabby(skin) && !isDazed(skin);

        if (outlineOnly) {
            if (taperTail) {
                GraphicsPath tp;
                buildTailTaperPath(tp, c, width, BlackOutlineW * 2.0f);
                SolidBrush ink(blackOutline());
                g.FillPath(&ink, &tp);
                return;
            }
            Pen outPen(blackOutline(), width + BlackOutlineW * 2.0f);
            outPen.SetStartCap(LineCapRound); outPen.SetEndCap(LineCapRound); outPen.SetLineJoin(LineJoinRound);
            g.DrawBezier(&outPen, c.root, c.c1, c.c2, c.tip);
            return;
        }

        Pen tailPen(col(skin.palette.tail), width);
        tailPen.SetStartCap(LineCapRound);
        tailPen.SetEndCap(LineCapRound);
        tailPen.SetLineJoin(LineJoinRound);
        if (isTabby(skin)) {
            tabby::drawTail(g, tailPen, c.root, c.c1, c.c2, c.tip);
            return;
        }
        if (taperTail) {
            GraphicsPath tp;
            buildTailTaperPath(tp, c, width, 0.0f);
            Color tc = col(skin.palette.tail);
            LinearGradientBrush tg(c.root, c.tip, tc, shadeCol(tc, 0.80f));
            g.FillPath(&tg, &tp);
            // 上缘一条柔光，尾巴才有圆柱体积
            GraphicsState tsSt = g.Save();
            g.SetClip(&tp);
            Pen sheen(Color((BYTE)(wbq * 74.0f), 255, 250, 240), width * 0.30f);
            sheen.SetStartCap(LineCapRound); sheen.SetEndCap(LineCapRound);
            PointF h0 = tailBez(c, 0.10f), h1 = tailBez(c, 0.45f), h2 = tailBez(c, 0.80f);
            g.DrawBezier(&sheen, PointF(h0.X - 2.0f, h0.Y - width * 0.30f),
                         PointF(h1.X - 2.5f, h1.Y - width * 0.26f),
                         PointF(h2.X - 1.5f, h2.Y - width * 0.18f),
                         PointF(h2.X, h2.Y - width * 0.14f));
            g.Restore(tsSt);
            // 皮肤自带尾尖色时，用沿轴渐变补上尾尖段，锥形不丢尾尖配色
            if (skin.palette.tailTip.set) {
                GraphicsState ttSt = g.Save();
                g.SetClip(&tp);
                Color tt = col(skin.palette.tailTip);
                Color tt0(0, tt.GetR(), tt.GetG(), tt.GetB());
                LinearGradientBrush tgb(tailBez(c, 0.62f), c.tip, tt0, tt);
                g.FillPath(&tgb, &tp);
                g.Restore(ttSt);
            }
        } else {
            g.DrawBezier(&tailPen, c.root, c.c1, c.c2, c.tip);
        }

        float lie = std::clamp(physics.lieIntensity.value, 0.0f, 1.0f);
        float lieS = lie * lie * (3.0f - 2.0f * lie);
        if (lieS > 0.35f) {
            float rAlpha = std::min(1.0f, (lieS - 0.35f) / 0.45f) * 0.72f;
            Color rc = col(skin.palette.crease);
            Pen rimPen(Color((BYTE)(rc.GetA() * rAlpha), rc.GetR(), rc.GetG(), rc.GetB()), 1.45f);
            rimPen.SetStartCap(LineCapRound); rimPen.SetEndCap(LineCapRound);
            g.DrawBezier(&rimPen,
                PointF(c.root.X - 4.0f, c.root.Y - 3.0f),
                PointF(c.c1.X - 6.0f, c.c1.Y - 5.5f),
                PointF(c.c2.X, c.c2.Y - 5.5f),
                PointF(c.tip.X + 2.0f, c.tip.Y - 4.5f));
        }
        if (skin.hasPartArt(SkinSpace::Tail) || skin.palette.tailTip.set) {
            GraphicsState state = g.Save();
            GraphicsPath outline; outline.AddBezier(c.root,c.c1,c.c2,c.tip); outline.Widen(&tailPen);
            g.SetClip(&outline, CombineModeIntersect);
            auto map = [&](SkinPoint p) { return c.at(p); };
            for (const SkinRegion& r : skin.regions) if (r.space == SkinSpace::Tail) drawRegion(g, r, map);
            if (skin.palette.tailTip.set) {
                // Last 22% of the tail: de Casteljau split at t = 0.78, stroked with the tail width.
                const float t = 0.78f, u = 1 - t;
                PointF a(u*c.root.X+t*c.c1.X, u*c.root.Y+t*c.c1.Y), b(u*c.c1.X+t*c.c2.X, u*c.c1.Y+t*c.c2.Y), q(u*c.c2.X+t*c.tip.X, u*c.c2.Y+t*c.tip.Y);
                PointF d(u*a.X+t*b.X, u*a.Y+t*b.Y), e(u*b.X+t*q.X, u*b.Y+t*q.Y);
                PointF s(u*d.X+t*e.X, u*d.Y+t*e.Y);
                Pen tipPen(col(skin.palette.tailTip), width + 2.0f);
                tipPen.SetStartCap(LineCapRound); tipPen.SetEndCap(LineCapRound);
                g.DrawBezier(&tipPen, s, e, q, c.tip);
            }
            for (const SkinMark& m : skin.marks) if (m.space == SkinSpace::Tail) drawMark(g, m, map, false);
            g.Restore(state);
        }
    }

    // MARK: - 3D-Projected Ears

    static void drawEarsLayer(Gdiplus::Graphics& g, Pt center, const CatPhysics& physics, const SkinSpec& skin, bool outlineOnly = false) {
        using namespace Gdiplus;
        GraphicsState st = g.Save();
        g.TranslateTransform(center.x, center.y);
        g.RotateTransform(physics.headTilt.value * RadToDeg);
        if (skin.shape.headScale != 1.0f) g.ScaleTransform(skin.shape.headScale, skin.shape.headScale);

        float yawRad = physics.headYaw.value * 0.50f;
        float pitchRad = physics.headPitch.value * 0.36f;
        float fold = physics.earFold.value;
        float twitch = physics.earTwitch.value * 0.045f;

        drawEar3D(g, true, yawRad, pitchRad, fold, twitch, skin, outlineOnly);
        drawEar3D(g, false, yawRad, pitchRad, fold, -twitch, skin, outlineOnly);
        g.Restore(st);
    }

    static void drawEar3D(Gdiplus::Graphics& g, bool isLeft, float yawRad, float pitchRad, float fold, float twitch, const SkinSpec& skin, bool outlineOnly = false) {
        using namespace Gdiplus;
        const Build& bd = buildOf(skin);
        float sign = isLeft ? -1.0f : 1.0f;
        if (isDazed(skin)) {
            if (!outlineOnly) drawDazedEar(g, sign, yawRad, pitchRad, fold, twitch);
            return;
        }
        float foldAngle = sign * (bd.earFold + fold * 0.34f) + twitch;
        float earLen = bd.earLen;
        float tipDx = std::sin(foldAngle) * earLen;
        float tipDy = -std::cos(foldAngle) * earLen;

        Pt innerBase = projectHead3D(sign * bd.earInX, bd.earInY, 0.0f, yawRad, pitchRad);
        Pt outerBase = projectHead3D(sign * bd.earOutX, bd.earOutY, -2.0f, yawRad, pitchRad);
        Pt tip3D     = projectHead3D(sign * bd.earTipX + tipDx, bd.earTipY + tipDy, -3.0f, yawRad, pitchRad);
        float es = skin.shape.earSize;
        if (es != 1.0f) { // grow / shrink around the middle of the ear base
            Pt m = { (innerBase.x + outerBase.x) * 0.5f, (innerBase.y + outerBase.y) * 0.5f };
            innerBase = { around(innerBase.x, m.x, es), around(innerBase.y, m.y, es) };
            outerBase = { around(outerBase.x, m.x, es), around(outerBase.y, m.y, es) };
            tip3D = { around(tip3D.x, m.x, es), around(tip3D.y, m.y, es) };
        }

        float ep = skin.shape.earPointiness;
        float tipSpread = bd.earTipSpread / ep;
        Pt tipL = { tip3D.x - sign * tipSpread, tip3D.y + 2.8f };
        Pt tipR = { tip3D.x + sign * tipSpread, tip3D.y + 3.2f };

        GraphicsPath ear;
        addQuadBezier(ear, innerBase, { (innerBase.x + tipL.x) * 0.5f - sign * 1.5f, (innerBase.y + tipL.y) * 0.5f - 2.0f }, tipL);
        addQuadBezier(ear, tipL, { tip3D.x, tip3D.y - 2.2f * ep }, tipR);
        addQuadBezier(ear, tipR, { (outerBase.x + tipR.x) * 0.5f + sign * 2.5f, (outerBase.y + tipR.y) * 0.5f - 2.0f }, outerBase);
        ear.CloseFigure();

        if (isTabby(skin)) {
            if (outlineOnly) return;
            LinearGradientBrush fur(PointF(tip3D.x, tip3D.y - 2), PointF(outerBase.x, outerBase.y + 2),
                                    tabby::dark(), tabby::oat());
            fur.SetWrapMode(WrapModeTileFlipXY);
            g.FillPath(&fur, &ear);
            auto earPoint = [&](float width, float height) {
                float x = innerBase.x + (outerBase.x - innerBase.x) * width;
                float y = innerBase.y + (outerBase.y - innerBase.y) * width;
                return PointF(x + (tip3D.x - x) * height, y + (tip3D.y - y) * height);
            };
            SolidBrush lining(Color(185, 151, 128));
            tabby::shape(g, earPoint, lining, {.29f, .1f},
                         {{.2f, .37f, .38f, .67f, .48f, .75f},
                          {.60f, .63f, .77f, .26f, .76f, .1f},
                          {.68f, .16f, .44f, .18f, .29f, .1f}});
            return;
        }
        if (outlineOnly) {
            Pen outPen(blackOutline(), BlackOutlineW * 2.0f);
            outPen.SetLineJoin(LineJoinRound); outPen.SetStartCap(LineCapRound); outPen.SetEndCap(LineCapRound);
            g.DrawPath(&outPen, &ear);
            return;
        }
        SolidBrush b(col(skin.palette.earOuter));
        g.FillPath(&b, &ear);

        if (skin.palette.earInner.set) {
            Pt inI  = { innerBase.x + (tip3D.x - innerBase.x) * 0.24f + sign * 3.0f, innerBase.y + (tip3D.y - innerBase.y) * 0.16f };
            Pt outI = { outerBase.x + (tip3D.x - outerBase.x) * 0.20f - sign * 3.8f, outerBase.y + (tip3D.y - outerBase.y) * 0.18f };
            Pt tipI = { (innerBase.x + outerBase.x) * 0.16f + tip3D.x * 0.68f, (innerBase.y + outerBase.y) * 0.14f + tip3D.y * 0.72f + 2.5f };
            GraphicsPath inner;
            addQuadBezier(inner, inI, { (inI.x + tipI.x) * 0.5f - sign * 0.8f, (inI.y + tipI.y) * 0.5f }, tipI);
            addQuadBezier(inner, tipI, { (outI.x + tipI.x) * 0.5f + sign * 1.2f, (outI.y + tipI.y) * 0.5f }, outI);
            inner.CloseFigure();
            SolidBrush ib(col(skin.palette.earInner));
            g.FillPath(&ib, &inner);
        }

        SkinSpace space = isLeft ? SkinSpace::LeftEar : SkinSpace::RightEar;
        if (skin.hasPartArt(space)) {
            // Ear space: (-50,0) inner base, (50,0) outer base, (0,-100) tip; mirrored per ear.
            Pt m = { (innerBase.x + outerBase.x) * 0.5f, (innerBase.y + outerBase.y) * 0.5f };
            auto map = [&](SkinPoint p) {
                float u = p.x / 100.0f, v = -p.y / 100.0f;
                return PointF(m.x + u * (outerBase.x - innerBase.x) + v * (tip3D.x - m.x), m.y + u * (outerBase.y - innerBase.y) + v * (tip3D.y - m.y));
            };
            GraphicsState cs = g.Save();
            g.SetClip(&ear, CombineModeIntersect);
            for (const SkinRegion& r : skin.regions) if (r.space == space) drawRegion(g, r, map);
            for (const SkinMark& mk : skin.marks) if (mk.space == space) drawMark(g, mk, map);
            g.Restore(cs);
        }
    }

    static void drawDazedEar(Gdiplus::Graphics& g, float sign, float yawRad, float pitchRad, float fold, float twitch) {
        using namespace Gdiplus;
        float foldAngle = sign * fold * 0.34f + twitch;
        float tipDx = std::sin(foldAngle) * 37.0f;
        float tipDy = (1.0f - std::cos(foldAngle)) * 37.0f;
        auto project = [&](float x, float y, float tipWeight) {
            Pt point = projectHead3D(sign * x + tipDx * tipWeight, y + tipDy * tipWeight, -3.0f * tipWeight, yawRad, pitchRad);
            return PointF(point.x, point.y);
        };

        PointF innerBase = project(5.0f, -25.0f, 0.0f);
        PointF tip = project(40.0f, -63.0f, 1.0f);
        PointF outerBase = project(42.5f, -5.0f, 0.0f);
        GraphicsPath ear;
        ear.AddBezier(innerBase, project(13.0f, -46.0f, 0.30f), project(31.0f, -62.0f, 0.90f), tip);
        ear.AddBezier(tip, project(54.0f, -66.0f, 0.95f), project(57.0f, -34.0f, 0.40f), outerBase);
        ear.CloseFigure();

        LinearGradientBrush fabric(tip, outerBase, rgb(0x777FBD), rgb(0x4D5892));
        fabric.SetWrapMode(WrapModeTileFlipXY);
        g.FillPath(&fabric, &ear);
    }

    // MARK: - Unified C1-Continuous Cat Silhouette (+ regions, colour-point mask, marks)

    static void drawUnifiedSilhouette(Gdiplus::Graphics& g, float seatX, float seatY, Pt headCenter, float breath, const CatPhysics& physics, const SkinSpec& skin, bool outlineOnly = false) {
        using namespace Gdiplus;
        if (isDazed(skin)) {
            if (!outlineOnly) drawDazedSilhouette(g, seatX, seatY, headCenter, physics);
            return;
        }
        const Build& bd = buildOf(skin);
        const SkinPalette& pal = skin.palette;
        float yaw = physics.headYaw.value;
        float pitch = physics.headPitch.value;
        float hTilt = physics.headTilt.value;
        float bTilt = physics.bodyTilt.value;
        float hs = skin.shape.headScale, bw = skin.shape.bodyWidth;

        float cH = std::cos(hTilt), sH = std::sin(hTilt);
        auto H = [&](float lx, float ly) -> PointF {
            lx *= hs; ly *= hs;
            return PointF(headCenter.x + lx * cH - ly * sH, headCenter.y + lx * sH + ly * cH);
        };

        float cB = std::cos(bTilt), sB = std::sin(bTilt);
        float lie = std::clamp(physics.lieIntensity.value, 0.0f, 1.0f);
        float lieS = lie * lie * (3.0f - 2.0f * lie);
        float sy = physics.bodySquash.value * (1.0f - lieS * 0.42f);
        float sx = (1.0f + (1.0f - physics.bodySquash.value) * 0.55f) * (1.0f + lieS * 0.03f);
        auto B = [&](float lx, float ly) -> PointF {
            float rx = lx * bw * sx, ry = ly * sy;
            return PointF(seatX + rx * cB - ry * sB, seatY + rx * sB + ry * cB);
        };

        float cheekShift = yaw * 3.0f;
        float crownDrop = pitch * 2.0f;
        float cheekHalfW = bd.cheekHalfW * skin.shape.cheekFullness;
        float crownCtrlW = bd.crownCtrlW;
        float crownBaseY = bd.crownBaseY;
        float cheekY = bd.cheekY;
        float cheekCtrlTopY = bd.cheekCtrlTopY;
        float neckPinchX = bd.neckPinchX;
        float neckCtrlY = bd.neckCtrlY;
        float hipHalfW = bd.hipHalfW;
        float waistCtrlW = bd.waistCtrlW;
        float waistCtrlY = bd.waistCtrlY;
        float botOuterW = bd.botOuterW;
        float botInnerW = bd.botInnerW;
        float botHalfW = bd.botHalfW;
        float leftCheekX = -cheekHalfW + cheekShift * 0.4f;
        float rightCheekX = cheekHalfW + cheekShift * 0.4f;

        PointF crown  = H(cheekShift * 0.2f, crownBaseY + crownDrop);
        PointF rCheek = H(rightCheekX, cheekY);
        PointF rHip   = B(hipHalfW, -14.0f);
        PointF rBot   = B(botHalfW, 12.0f);
        PointF lBot   = B(-botHalfW, 12.0f);
        PointF lHip   = B(-hipHalfW, -14.0f);
        PointF lCheek = H(leftCheekX, cheekY);

        GraphicsPath path;
        path.AddBezier(crown, H(crownCtrlW + cheekShift * 0.3f, crownBaseY + crownDrop), H(rightCheekX + 1.5f, cheekCtrlTopY), rCheek);
        path.AddBezier(rCheek, H(rightCheekX - neckPinchX, neckCtrlY), B(waistCtrlW, waistCtrlY + breath * 0.5f), rHip);
        path.AddBezier(rHip, B(botOuterW, 5.0f), B(botInnerW, 12.0f), rBot);
        path.AddLine(rBot, lBot);
        path.AddBezier(lBot, B(-botInnerW, 12.0f), B(-botOuterW, 5.0f), lHip);
        path.AddBezier(lHip, B(-waistCtrlW, waistCtrlY + breath * 0.5f), H(leftCheekX + neckPinchX, neckCtrlY), lCheek);
        path.AddBezier(lCheek, H(leftCheekX - 1.5f, cheekCtrlTopY), H(-crownCtrlW + cheekShift * 0.3f, crownBaseY + crownDrop), crown);
        path.CloseFigure();

        float stagger = skin.shape.pawStagger;
        float hindW = bd.hindW;
        float leftHindX = bw == 1.0f ? bd.hindLeftX : (bd.hindLeftX + hindW * 0.5f) * bw - hindW * 0.5f;
        float rightHindX = bw == 1.0f ? bd.hindRightX : (bd.hindRightX + hindW * 0.5f) * bw - hindW * 0.5f;
        float leftHindY = bd.hindLeftY;
        float leftHindH = bd.hindLeftH;
        float rightHindY = bd.hindLeftY + (bd.hindStaggerY - bd.hindLeftY) * stagger;
        float rightHindH = bd.hindLeftH + (bd.hindStaggerH - bd.hindLeftH) * stagger;
        bool rightTucked = physics.hindFootActive.value < 0.35f;

        if (outlineOnly) {
            Pen outPen(blackOutline(), BlackOutlineW * 2.0f);
            outPen.SetLineJoin(LineJoinRound); outPen.SetStartCap(LineCapRound); outPen.SetEndCap(LineCapRound);
            g.DrawPath(&outPen, &path);
            GraphicsState ps = g.Save();
            g.TranslateTransform(seatX, seatY);
            g.RotateTransform(bTilt * RadToDeg);
            g.ScaleTransform(sx, sy);
            g.DrawEllipse(&outPen, leftHindX, leftHindY, hindW, leftHindH);
            if (rightTucked) {
                g.DrawEllipse(&outPen, rightHindX, rightHindY, hindW, rightHindH);
            }
            g.Restore(ps);
            return;
        }

        if (isTabby(skin)) {
            auto face = [&](float x, float y) {
                float depth = std::clamp(29.f - .012f * x * x - .22f * std::abs(y + 2.f), 3.f, 28.f);
                Pt projected = projectHead3D(x, y, depth, yaw * .50f, pitch * .36f);
                return H(projected.x, projected.y);
            };
            tabby::drawBody(g, path, face, B, physics);
        } else if (isPatternedBuiltIn(skin)) {
            SolidBrush b(col(pal.body));
            g.FillPath(&b, &path);
            if (isOrangeWhite(skin)) {
                GraphicsPath join;
                join.AddBezier(lCheek, H(leftCheekX - 1.5f, cheekCtrlTopY), H(-crownCtrlW + cheekShift * 0.3f, crownBaseY + crownDrop), crown);
                join.AddBezier(crown, H(crownCtrlW + cheekShift * 0.3f, crownBaseY + crownDrop), H(rightCheekX + 1.5f, cheekCtrlTopY), rCheek);
                Pen fur(col(pal.earOuter), 1.0f); fur.SetStartCap(LineCapRound); fur.SetEndCap(LineCapRound);
                g.DrawPath(&fur, &join);
            }
            GraphicsState cs = g.Save();
            g.SetClip(&path, CombineModeIntersect);
            drawCoatMarks(g, seatX, seatY, headCenter, physics, isShorthair(skin) ? CatCoatTheme::Shorthair : CatCoatTheme::OrangeWhite);
            g.Restore(cs);
        } else {
            bool hasRegions = false, hasMarks = false;
            for (const SkinRegion& r : skin.regions) hasRegions |= r.space == SkinSpace::Head || r.space == SkinSpace::Skull || r.space == SkinSpace::Body;
            for (const SkinMark& m : skin.marks) hasMarks |= m.space == SkinSpace::Head || m.space == SkinSpace::Skull || m.space == SkinSpace::Body;
            auto headMap = [&](SkinPoint p) { return headPoint(p, false, skin, headCenter, physics); };
            auto skullMap = [&](SkinPoint p) { return headPoint(p, true, skin, headCenter, physics); };
            auto bodyMap = [&](SkinPoint p) { return bodyPoint(p, skin, seatX, seatY, physics); };

            if (!pal.bodyShade.set) {
                SolidBrush b(col(pal.body));
                g.FillPath(&b, &path);
            }
            if (pal.bodyShade.set || skin.colorpoint() || hasRegions || hasMarks) {
                GraphicsState cs = g.Save();
                g.SetClip(&path, CombineModeIntersect);

                if (pal.bodyShade.set) {
                    Color top = col(pal.body), bottom = col(pal.bodyShade);
                    LinearGradientBrush bodyGrad(PointF(seatX, headCenter.y - 54.0f), PointF(seatX, seatY + 38.0f), top, bottom);
                    bodyGrad.SetWrapMode(WrapModeTileFlipXY);
                    Color bodyCols[4] = { top, top, bottom, bottom };
                    REAL bodyPos[4] = { 0.0f, 0.22f, 0.80f, 1.0f };
                    bodyGrad.SetInterpolationColors(bodyCols, bodyPos, 4);
                    g.FillPath(&bodyGrad, &path);
                }

                // Curve regions: head/skull above the jaw line, body below it.
                for (const SkinRegion& r : skin.regions) {
                    if (r.space != SkinSpace::Head && r.space != SkinSpace::Skull && r.space != SkinSpace::Body) continue;
                    GraphicsState rs = g.Save();
                    GraphicsPath side;
                    jawSide(side, r.space != SkinSpace::Body, skin, headCenter, physics);
                    g.SetClip(&side, CombineModeIntersect);
                    if (r.space == SkinSpace::Body) drawRegion(g, r, bodyMap);
                    else if (r.space == SkinSpace::Skull) drawRegion(g, r, skullMap);
                    else drawRegion(g, r, headMap);
                    g.Restore(rs);
                }

                if (skin.colorpoint()) {
                    // 2.5D Rotating Seal-Point "挖煤" Face Mask!
                    const SkinColor& point = pal.points;
                    const SkinColor& mid = pal.pointsMid;
                    float yawRad = yaw * 0.50f;
                    float pitchRad = pitch * 0.36f;
                    Pt maskC = projectHead3D(0.0f, 3.0f, 27.0f, yawRad, pitchRad);
                    float maskSX = std::max(0.76f, std::cos(yawRad * 0.7f)) * 1.24f;
                    float maskSY = std::max(0.82f, std::cos(pitchRad * 0.7f)) * 0.88f;

                    GraphicsState ms = g.Save();
                    g.TranslateTransform(headCenter.x, headCenter.y);
                    g.RotateTransform(hTilt * RadToDeg);
                    if (hs != 1.0f) g.ScaleTransform(hs, hs);
                    g.TranslateTransform(maskC.x, maskC.y);
                    g.ScaleTransform(maskSX, maskSY);

                    GraphicsPath maskEllipse;
                    maskEllipse.AddEllipse(-31.5f, -31.5f, 63.0f, 63.0f);
                    PathGradientBrush maskBrush(&maskEllipse);
                    Color cols[4] = { withAlpha(mid, 0), withAlpha(mid, 158), withAlpha(point, 235), withAlpha(point, 255) };
                    REAL pos[4] = { 0.0f, 0.26f, 0.58f, 1.0f };
                    maskBrush.SetInterpolationColors(cols, pos, 4);
                    g.FillPath(&maskBrush, &maskEllipse);
                    g.Restore(ms);

                    Pt muzC = projectHead3D(0.0f, 7.5f, 28.0f, yawRad, pitchRad);
                    GraphicsState ms2 = g.Save();
                    g.TranslateTransform(headCenter.x, headCenter.y);
                    g.RotateTransform(hTilt * RadToDeg);
                    if (hs != 1.0f) g.ScaleTransform(hs, hs);
                    g.TranslateTransform(muzC.x, muzC.y);
                    g.ScaleTransform(std::max(0.76f, std::cos(yawRad * 0.7f)) * 1.04f, std::max(0.82f, std::cos(pitchRad * 0.7f)) * 0.76f);
                    GraphicsPath muzEllipse;
                    muzEllipse.AddEllipse(-19.5f, -19.5f, 39.0f, 39.0f);
                    PathGradientBrush muzBrush(&muzEllipse);
                    Color mCols[3] = { withAlpha(point, 0), withAlpha(point, 216), withAlpha(point, 255) };
                    REAL mPos[3] = { 0.0f, 0.50f, 1.0f };
                    muzBrush.SetInterpolationColors(mCols, mPos, 3);
                    g.FillPath(&muzBrush, &muzEllipse);
                    g.Restore(ms2);
                }

                for (const SkinMark& m : skin.marks) {
                    if (m.space == SkinSpace::Body) drawMark(g, m, bodyMap);
                    else if (m.space == SkinSpace::Skull) drawMark(g, m, skullMap);
                    else if (m.space == SkinSpace::Head) drawMark(g, m, headMap);
                }
                g.Restore(cs);
            }
            if (pal.outline.set) {
                // Ultra-soft plush rim (the Siamese cream body)
                Pen outPen(col(pal.outline), 1.0f);
                g.DrawPath(&outPen, &path);
            }
        }

        // 行走时后腿由 drawHindLegsWalking 单独绘制，这里提前退出以免出现四条腿重叠
        if (physics.walkBlend.value >= 0.05f) return;

        // Tucked hind paws at bottom
        GraphicsState ps = g.Save();
        g.TranslateTransform(seatX, seatY);
        g.RotateTransform(bTilt * RadToDeg);
        g.ScaleTransform(sx, sy);

        SolidBrush pawBrush(col(pal.paws));
        g.FillEllipse(&pawBrush, leftHindX, leftHindY, hindW, leftHindH);
        if (rightTucked) {
            g.FillEllipse(&pawBrush, rightHindX, rightHindY, hindW, rightHindH);
        }

        Pen rimPen(skin.colorpoint() ? withAlpha(pal.body, 140) : (isClassicBlack(skin) ? blackOutline(0) : creaseWith(pal.crease, 148)), 1.3f);
        rimPen.SetStartCap(LineCapRound); rimPen.SetEndCap(LineCapRound);
        g.DrawArc(&rimPen, leftHindX + hindW * 0.5f - 7.5f, leftHindY + leftHindH * 0.5f - 7.5f, 15.0f, 15.0f, 15.0f, 150.0f);
        if (rightTucked) {
            g.DrawArc(&rimPen, rightHindX + hindW * 0.5f - 7.5f, rightHindY + rightHindH * 0.5f - 7.5f, 15.0f, 15.0f, 15.0f, 150.0f);
        }
        if (pal.pawPads.set) {
            SolidBrush pad(col(pal.pawPads));
            for (int side = 0; side < (rightTucked ? 2 : 1); ++side) {
                float cx = (side ? rightHindX : leftHindX) + hindW * 0.5f;
                float cy = side ? rightHindY + rightHindH * 0.5f : leftHindY + leftHindH * 0.5f;
                g.FillEllipse(&pad, cx - 2.7f, cy + 1.6f - 1.9f, 5.4f, 3.8f);
                for (float tx : {-3.4f, 0.0f, 3.4f}) {
                    float ty = cy - 1.7f - (tx == 0.0f ? 0.8f : 0.0f);
                    g.FillEllipse(&pad, cx + tx - 1.25f, ty - 1.1f, 2.5f, 2.2f);
                }
            }
        }
        g.Restore(ps);
    }

    static void drawDazedPaw(Gdiplus::Graphics& g, Gdiplus::RectF bounds) {
        using namespace Gdiplus;
        LinearGradientBrush fur(bounds, rgb(0xFFF1CD), rgb(0xCCAC7F), LinearGradientModeVertical);
        fur.SetWrapMode(WrapModeTileFlipXY);
        g.FillEllipse(&fur, bounds);
        Pen edge(rgb(0x7E634A, 170), 0.9f);
        g.DrawEllipse(&edge, bounds);
    }

    static void drawDazedSword(Gdiplus::Graphics& g, float seatX, float seatY, const CatPhysics& physics) {
        using namespace Gdiplus;
        GraphicsState state = g.Save();
        g.TranslateTransform(seatX, seatY + (1.0f - physics.bodySquash.value) * 36.0f);
        g.RotateTransform(physics.bodyTilt.value * RadToDeg);

        GraphicsPath blade;
        blade.AddBezier(38.0f, -96.0f, 7.0f, -61.0f, -31.0f, -33.0f, -65.0f, -38.0f);
        blade.AddBezier(-65.0f, -38.0f, -62.0f, -24.0f, -51.0f, -21.0f, -37.0f, -25.0f);
        blade.AddBezier(-37.0f, -25.0f, -5.0f, -33.0f, 27.0f, -60.0f, 50.0f, -84.0f);
        blade.CloseFigure();
        LinearGradientBrush steel(PointF(-46.0f, -51.0f), PointF(-29.0f, -22.0f), rgb(0x8395B0), rgb(0xDDE7F2));
        steel.SetWrapMode(WrapModeTileFlipXY);
        Pen outline(rgb(0x232638), 3.6f);
        outline.SetLineJoin(LineJoinRound);
        g.FillPath(&steel, &blade);
        g.DrawPath(&outline, &blade);
        Pen bevel(rgb(0xF3F7FB), 2.1f);
        bevel.SetStartCap(LineCapRound);
        g.DrawBezier(&bevel, -59.0f, -33.5f, -34.0f, -24.0f, 12.0f, -53.0f, 43.0f, -87.0f);

        g.TranslateTransform(44.0f, -90.0f);
        g.RotateTransform(44.0f);
        GraphicsPath grip;
        addRoundedRect(grip, -7.5f, -32.0f, 15.0f, 32.0f, 3.6f);
        SolidBrush wrap(rgb(0x58617D));
        g.FillPath(&wrap, &grip);
        GraphicsPath bindings;
        SolidBrush tape(rgb(0xB5BED0));
        for (float y : {-27.0f, -19.0f, -11.0f}) {
            addQuadPoly(bindings, {-7.5f, y - 2.0f}, {7.5f, y + 1.0f}, {7.5f, y + 4.3f}, {-7.5f, y + 1.3f});
        }
        g.FillPath(&tape, &bindings);
        g.DrawPath(&outline, &grip);

        GraphicsPath guard;
        addRoundedRect(guard, -13.5f, -3.8f, 27.0f, 7.6f, 2.5f);
        SolidBrush brass(rgb(0xE2C58B));
        g.FillPath(&brass, &guard);
        g.DrawPath(&outline, &guard);
        g.Restore(state);
    }

    static void drawDazedSilhouette(Gdiplus::Graphics& g, float seatX, float seatY, Pt head, const CatPhysics& physics) {
        using namespace Gdiplus;
        GraphicsState body = g.Save();
        g.TranslateTransform(seatX, seatY);
        g.RotateTransform(physics.bodyTilt.value * RadToDeg);
        float squash = physics.bodySquash.value;
        g.ScaleTransform(1.0f + (1.0f - squash) * 0.55f, squash);

        drawDazedPaw(g, RectF(-34.0f, -2.0f, 19.0f, 18.0f));
        if (physics.hindFootActive.value < 0.35f) {
            drawDazedPaw(g, RectF(15.0f, -2.0f, 19.0f, 18.0f));
        }

        GraphicsPath belly;
        belly.AddBezier(-42.0f, -19.0f, -46.0f, -5.0f, -41.0f, 11.5f, 0.0f, 11.5f);
        belly.AddBezier(0.0f, 11.5f, 41.0f, 11.5f, 46.0f, -5.0f, 42.0f, -19.0f);
        belly.CloseFigure();
        LinearGradientBrush bellyFur(PointF(0.0f, -16.0f), PointF(0.0f, 12.0f), rgb(0xF4DFB8), rgb(0xC8A77A));
        bellyFur.SetWrapMode(WrapModeTileFlipXY);
        g.FillPath(&bellyFur, &belly);

        GraphicsPath tunic;
        tunic.AddBezier(-21.0f, -65.0f, -34.0f, -56.0f, -44.0f, -35.0f, -44.0f, -17.0f);
        tunic.AddBezier(-44.0f, -17.0f, -37.0f, -2.0f, 37.0f, -2.0f, 44.0f, -17.0f);
        tunic.AddBezier(44.0f, -17.0f, 44.0f, -35.0f, 34.0f, -56.0f, 21.0f, -65.0f);
        tunic.CloseFigure();
        LinearGradientBrush cloth(PointF(-16.0f, -65.0f), PointF(12.0f, -5.0f), rgb(0x555F9B), rgb(0x252E58));
        cloth.SetWrapMode(WrapModeTileFlipXY);
        g.FillPath(&cloth, &tunic);
        Pen hem(rgb(0x7C86BC, 155), 1.1f);
        g.DrawBezier(&hem, -39.0f, -15.0f, -28.0f, -6.0f, 28.0f, -6.0f, 39.0f, -15.0f);
        g.Restore(body);

        GraphicsState hoodState = g.Save();
        g.TranslateTransform(head.x, head.y);
        g.RotateTransform(physics.headTilt.value * RadToDeg);

        GraphicsPath hood;
        hood.AddBezier(0.0f, -33.0f, 28.0f, -35.0f, 48.0f, -16.0f, 48.0f, 9.0f);
        hood.AddBezier(48.0f, 9.0f, 48.0f, 32.0f, 25.0f, 41.0f, 0.0f, 41.0f);
        hood.AddBezier(0.0f, 41.0f, -25.0f, 41.0f, -48.0f, 32.0f, -48.0f, 9.0f);
        hood.AddBezier(-48.0f, 9.0f, -48.0f, -16.0f, -28.0f, -35.0f, 0.0f, -33.0f);
        hood.CloseFigure();
        LinearGradientBrush fabric(PointF(-16.0f, -35.0f), PointF(15.0f, 42.0f), rgb(0x6871B4), rgb(0x2F386D));
        fabric.SetWrapMode(WrapModeTileFlipXY);
        g.FillPath(&fabric, &hood);
        g.Restore(hoodState);
    }

    // MARK: - 3rd Key Hind Foot

    static void drawHindFoot(Gdiplus::Graphics& g, float seatX, float seatY, const CatPhysics& physics, const SkinSpec& skin) {
        Pt hip = { seatX + 26.0f * skin.shape.bodyWidth, seatY + 2.0f };
        Pt target = physics.hindFoot.point();
        Pt mid = { (hip.x + target.x) * 0.5f + 10.0f, (hip.y + target.y) * 0.5f - 8.0f };
        drawLimb(g, hip, mid, target, 15.0f, 12.0f, true, 0.85f * physics.hindFootActive.value, skin);
    }

    // MARK: - 2.5D Eyes & Whiskers

    static void drawHeadFeatures(Gdiplus::Graphics& g, Pt center, const CatPhysics& physics, EyeColorTheme eyeTheme, const SkinSpec& skin, float startle = 0.0f, float wide = 0.0f)  {
        using namespace Gdiplus;
        GraphicsState st = g.Save();
        g.TranslateTransform(center.x, center.y);
        g.RotateTransform(physics.headTilt.value * RadToDeg);
        if (skin.shape.headScale != 1.0f) g.ScaleTransform(skin.shape.headScale, skin.shape.headScale);

        float yawRad = physics.headYaw.value * 0.50f;
        float pitchRad = physics.headPitch.value * 0.36f;

        if (isDazed(skin)) {
            drawDazedFace(g, physics, eyeTheme, yawRad, pitchRad, skin);
            g.Restore(st);
            return;
        }

        drawEye3D(g, true, yawRad, pitchRad, physics, eyeTheme, skin);
        drawEye3D(g, false, yawRad, pitchRad, physics, eyeTheme, skin);
        if (skin.palette.nose.set) {
            Pt nose = projectHead3D(0.0f, 8.2f, 29.0f, yawRad, pitchRad);
            GraphicsPath np;
            addQuadBezier(np, { nose.x - 2.3f, nose.y - 1.1f }, { nose.x, nose.y - 1.6f }, { nose.x + 2.3f, nose.y - 1.1f });
            addQuadBezier(np, { nose.x + 2.3f, nose.y - 1.1f }, { nose.x + 1.8f, nose.y + 0.6f }, { nose.x, nose.y + 1.5f });
            addQuadBezier(np, { nose.x, nose.y + 1.5f }, { nose.x - 1.8f, nose.y + 0.6f }, { nose.x - 2.3f, nose.y - 1.1f });
            np.CloseFigure();
            SolidBrush nb(col(skin.palette.nose));
            g.FillPath(&nb, &np);
        }
        if (skin.palette.mouth.set && physics.yawnAmount < 0.15f) {
            Pt mL   = projectHead3D(-4.2f, 12.2f, 28.4f, yawRad, pitchRad);
            Pt mM   = projectHead3D(0.0f, 11.2f, 28.8f, yawRad, pitchRad);
            Pt mR   = projectHead3D(4.2f, 12.2f, 28.4f, yawRad, pitchRad);
            GraphicsPath mp;
            addQuadBezier(mp, mL, { (mL.x + mM.x) * 0.5f, mL.y + 1.6f }, mM);
            addQuadBezier(mp, mM, { (mM.x + mR.x) * 0.5f, mR.y + 1.6f }, mR);
            Pen mpen(col(skin.palette.mouth), 1.05f);
            mpen.SetStartCap(LineCapRound); mpen.SetEndCap(LineCapRound);
            g.DrawPath(&mpen, &mp);
        }
        if (isPatternedBuiltIn(skin)) drawPatternedMuzzle(g, yawRad, pitchRad);
        if (physics.yawnAmount > 0.03f) {
            float yawn = std::clamp(physics.yawnAmount, 0.0f, 1.0f);
            Pt mouthCenter = projectHead3D(0.0f, 16.2f + yawn * 2.2f, 30.2f, yawRad, pitchRad);
            drawYawnMouth(g, mouthCenter, yawn, skin);
        }
        drawWhiskers3D(g, yawRad, pitchRad, physics, skin);

        float anger = std::clamp(physics.angerIntensity.value, 0.0f, 1.0f);
        if (anger > 0.25f) {
            float aAlpha = std::min(1.0f, (anger - 0.25f) / 0.35f);
            float pulse = 1.0f + std::sin(physics.time * 14.0f) * 0.10f;
            Pt pt = projectHead3D(28.0f, -22.0f, 24.0f, yawRad, pitchRad);
            GraphicsState as = g.Save();
            g.TranslateTransform(pt.x, pt.y);
            g.ScaleTransform(pulse, pulse);
            Pen ap(Color((BYTE)(242 * aAlpha), 245, 56, 72), 2.0f);
            ap.SetStartCap(LineCapRound); ap.SetEndCap(LineCapRound);
            float d = 2.4f, r = 6.2f;
            float dirs[4][2] = { {-1,-1}, {1,-1}, {-1,1}, {1,1} };
            for (auto& dir : dirs) {
                GraphicsPath vp;
                addQuadBezier(vp, { dir[0]*r, dir[1]*d }, { dir[0]*d, dir[1]*d }, { dir[0]*d, dir[1]*r });
                g.DrawPath(&ap, &vp);
            }
            g.Restore(as);
        }
        g.Restore(st);
    }

    static void drawDazedFace(Gdiplus::Graphics& g, const CatPhysics& physics, EyeColorTheme eyeTheme, float yawRad, float pitchRad, const SkinSpec& skin) {
        using namespace Gdiplus;
        Pt face = projectHead3D(0.0f, 4.0f, 22.0f, yawRad * 0.72f, pitchRad * 0.78f);
        g.TranslateTransform(face.x, face.y);
        g.ScaleTransform(std::cos(yawRad), std::cos(pitchRad));

        GraphicsPath opening;
        opening.AddBezier(0.0f, -22.0f, 17.0f, -23.0f, 32.0f, -9.0f, 32.0f, 8.0f);
        opening.AddBezier(32.0f, 8.0f, 32.0f, 22.0f, 17.0f, 27.5f, 0.0f, 27.5f);
        opening.AddBezier(0.0f, 27.5f, -17.0f, 27.5f, -32.0f, 22.0f, -32.0f, 8.0f);
        opening.AddBezier(-32.0f, 8.0f, -32.0f, -9.0f, -17.0f, -23.0f, 0.0f, -22.0f);
        opening.CloseFigure();
        LinearGradientBrush fur(PointF(-7.0f, -23.0f), PointF(8.0f, 29.0f), rgb(0xFFF4D4), rgb(0xDDBF91));
        fur.SetWrapMode(WrapModeTileFlipXY);
        g.FillPath(&fur, &opening);
        Pen binding(rgb(0x34355D), 1.9f);
        g.DrawPath(&binding, &opening);

        GraphicsPath colorPoint;
        colorPoint.AddEllipse(-21.0f, -8.0f, 42.0f, 34.0f);
        PathGradientBrush pointFur(&colorPoint);
        pointFur.SetCenterPoint(PointF(0.0f, 11.0f));
        Color tones[] = {rgb(0x8D5B44, 0), rgb(0x8D5B44, 5), rgb(0x8D5B44, 155), rgb(0x8D5B44, 220)};
        REAL stops[] = {0.0f, 0.17f, 0.38f, 1.0f};
        pointFur.SetInterpolationColors(tones, stops, 4);
        g.FillPath(&pointFur, &colorPoint);

        SolidBrush cheeks(rgb(0xCF8173, 94));
        g.FillEllipse(&cheeks, -23.0f, 10.0f, 9.0f, 4.0f);
        g.FillEllipse(&cheeks, 14.0f, 10.0f, 9.0f, 4.0f);

        Color ink = rgb(0x282333);
        Pen expression(ink, 1.7f);
        expression.SetStartCap(LineCapRound);
        expression.SetEndCap(LineCapRound);
        expression.SetLineJoin(LineJoinRound);
        if (physics.yawnAmount > 0.03f) {
            float yawn = std::clamp(physics.yawnAmount, 0.0f, 1.0f);
            GraphicsState mouthState = g.Save();
            // Keep the opening inside the hood and in the same plane as the rest of the face.
            g.TranslateTransform(0.0f, 17.5f + yawn * 2.0f);
            g.ScaleTransform(1.0f, 0.75f);
            drawYawnMouth(g, {0.0f, 0.0f}, yawn, skin);
            g.Restore(mouthState);
        } else {
            GraphicsPath mouth;
            mouth.AddBezier(-6.5f, 12.0f, -5.9f, 17.0f, -1.8f, 17.5f, 0.0f, 13.4f);
            mouth.AddBezier(0.0f, 13.4f, 1.8f, 17.5f, 5.9f, 17.0f, 6.5f, 12.0f);
            g.DrawPath(&expression, &mouth);
        }
        SolidBrush nose(ink);
        g.FillEllipse(&nose, -1.9f, 10.1f, 3.8f, 2.8f);

        bool happy = physics.isHappyClosedEyes();
        bool squint = physics.isBlissfulSquint();
        if (happy || squint) {
            for (float x : {-11.8f, 11.8f}) {
                GraphicsPath lid;
                addQuadBezier(lid, {x - 7.2f, 2.0f}, {x, happy ? 7.0f : 4.0f}, {x + 7.2f, 2.0f});
                g.DrawPath(&expression, &lid);
            }
            return;
        }

        float open = 1.0f - std::clamp(physics.effectiveEyeClosure(), 0.0f, 1.0f);
        if (open <= 0.025f) return;
        float hunt = std::clamp(physics.huntIntensity.value, 0.0f, 1.0f);
        Pt gaze = physics.eyeGaze.point();
        float gazeX = std::clamp(gaze.x, -1.0f, 1.0f) * (1.35f - hunt * 0.65f);
        float gazeY = std::clamp(gaze.y, -1.0f, 1.0f) * (1.1f - hunt * 0.55f);
        float radius = 8.5f + hunt * 1.0f;
        float pupilRadius = 6.25f + hunt * 1.35f;
        SolidBrush eyeRim(ink);
        SolidBrush iris(blendColor(rgb(0xFFF8E5), eyePrimary(eyeTheme), 0.20f));
        SolidBrush pupil(rgb(0x191825));
        SolidBrush glint(rgb(0xFFF9EA));
        for (float x : {-11.8f, 11.8f}) {
            GraphicsState eye = g.Save();
            g.TranslateTransform(x, 1.0f);
            g.ScaleTransform(1.0f, open);
            g.FillEllipse(&eyeRim, -radius, -radius, 2.0f * radius, 2.0f * radius);
            float irisRadius = radius - 1.25f;
            g.FillEllipse(&iris, -irisRadius, -irisRadius, 2.0f * irisRadius, 2.0f * irisRadius);
            g.FillEllipse(&pupil, gazeX - pupilRadius, gazeY - pupilRadius, 2.0f * pupilRadius, 2.0f * pupilRadius);
            if (hunt > 0.25f) {
                float shine = 1.1f + hunt * 0.6f;
                g.FillEllipse(&glint, gazeX - 3.4f, gazeY - 4.2f, 2.0f * shine, 2.0f * shine);
            }
            g.Restore(eye);
        }
    }

    static void drawYawnMouth(Gdiplus::Graphics& g, Pt center, float y, const SkinSpec& skin) {
        using namespace Gdiplus;
        float rx = 3.2f + y * 5.8f;
        float ry = 1.6f + y * 7.4f;

        GraphicsState st = g.Save();
        g.TranslateTransform(center.x, center.y);

        GraphicsPath mouth;
        mouth.AddBezier(0.0f, -ry * 0.92f, rx * 0.68f, -ry * 0.92f, rx * 1.05f, -ry * 0.42f, rx, ry * 0.08f);
        mouth.AddBezier(rx, ry * 0.08f, rx * 0.95f, ry * 0.72f, rx * 0.50f, ry, 0.0f, ry);
        mouth.AddBezier(0.0f, ry, -rx * 0.50f, ry, -rx * 0.95f, ry * 0.72f, -rx, ry * 0.08f);
        mouth.AddBezier(-rx, ry * 0.08f, -rx * 1.05f, -ry * 0.42f, -rx * 0.68f, -ry * 0.92f, 0.0f, -ry * 0.92f);
        mouth.CloseFigure();

        SolidBrush bgBrush(Color(250, 199, 48, 64));
        g.FillPath(&bgBrush, &mouth);

        GraphicsState cs = g.Save();
        g.SetClip(&mouth, CombineModeIntersect);

        SolidBrush shadowBrush(Color(140, 140, 26, 41));
        g.FillEllipse(&shadowBrush, -rx * 0.65f, -ry * 0.72f, rx * 1.30f, ry * 0.92f);

        if (y > 0.22f) {
            float tAlpha = std::min(1.0f, (y - 0.22f) / 0.35f);
            SolidBrush tongueBrush(Color((BYTE)(235 * tAlpha), 242, 122, 140));
            GraphicsPath tongue;
            addQuadBezier(tongue, { -rx * 0.62f, ry * 0.55f }, { -rx * 0.32f, ry * 0.16f }, { 0.0f, ry * 0.36f });
            addQuadBezier(tongue, { 0.0f, ry * 0.36f }, { rx * 0.32f, ry * 0.16f }, { rx * 0.62f, ry * 0.55f });
            addQuadBezier(tongue, { rx * 0.62f, ry * 0.55f }, { 0.0f, ry * 1.25f }, { -rx * 0.62f, ry * 0.55f });
            tongue.CloseFigure();
            g.FillPath(&tongueBrush, &tongue);
        }

        if (y > 0.28f) {
            float fScale = std::min(1.0f, (y - 0.28f) / 0.32f);
            SolidBrush fangBrush(Color(250, 255, 252, 245));
            float uBaseY = -ry * 0.80f;
            float uLen = (2.6f + y * 2.2f) * fScale;
            float uHW = (1.15f + y * 0.55f) * fScale;
            for (float sign : { -1.0f, 1.0f }) {
                float fx = sign * rx * 0.46f;
                PointF pts[3] = { { fx - uHW, uBaseY - 0.8f }, { fx + uHW, uBaseY - 0.8f }, { fx - sign * 0.25f, uBaseY + uLen } };
                g.FillPolygon(&fangBrush, pts, 3);
            }
            float lBaseY = ry * 0.84f;
            float lLen = (1.6f + y * 1.3f) * fScale;
            float lHW = (0.85f + y * 0.35f) * fScale;
            for (float sign : { -1.0f, 1.0f }) {
                float fx = sign * rx * 0.36f;
                PointF pts[3] = { { fx - lHW, lBaseY + 0.8f }, { fx + lHW, lBaseY + 0.8f }, { fx - sign * 0.15f, lBaseY - lLen } };
                g.FillPolygon(&fangBrush, pts, 3);
            }
        }
        g.Restore(cs);

        bool darkRim = skin.colorpoint() || (!isDazed(skin) && skin.palette.body.luminance() < 0.25);
        Pen rimPen(darkRim ? Color(216, 107, 20, 31) : Color(184, 143, 56, 66), 1.0f);
        g.DrawPath(&rimPen, &mouth);
        g.Restore(st);
    }

    static void drawPatternedMuzzle(Gdiplus::Graphics& g, float yawRad, float pitchRad) {
        using namespace Gdiplus;
        const Pt local[] = {{-2.90f, 8.50f}, {-1.80f, 8.10f}, {1.80f, 8.10f}, {2.90f, 8.50f}, {3.20f, 8.90f}, {0.80f, 12.10f}, {0.00f, 12.30f}, {-0.80f, 12.10f}, {-3.20f, 8.90f}, {-2.90f, 8.50f}, {-5.90f, 14.40f}, {-4.70f, 18.00f}, {-1.40f, 18.00f}, {0.00f, 14.30f}, {1.40f, 18.00f}, {4.70f, 18.00f}, {5.90f, 14.40f}, {0.00f, 12.00f}};
        Pt p[18];
        for (int i=0;i<18;++i) p[i]=projectHead3D(local[i].x,local[i].y,30.0f,yawRad,pitchRad);
        GraphicsPath nose;
        nose.AddBezier(p[0].x,p[0].y,p[1].x,p[1].y,p[2].x,p[2].y,p[3].x,p[3].y);
        nose.AddBezier(p[3].x,p[3].y,p[4].x,p[4].y,p[5].x,p[5].y,p[6].x,p[6].y);
        nose.AddBezier(p[6].x,p[6].y,p[7].x,p[7].y,p[8].x,p[8].y,p[9].x,p[9].y);
        nose.CloseFigure(); SolidBrush ink(Color(255,217,143,155)); g.FillPath(&ink,&nose);
        GraphicsPath mouth;
        mouth.AddLine(p[17].x,p[17].y,p[13].x,p[13].y); mouth.StartFigure();
        mouth.AddBezier(p[10].x,p[10].y,p[11].x,p[11].y,p[12].x,p[12].y,p[13].x,p[13].y);
        mouth.AddBezier(p[13].x,p[13].y,p[14].x,p[14].y,p[15].x,p[15].y,p[16].x,p[16].y);
        Pen pen(Color(199,139,140,134),1.15f); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound); pen.SetLineJoin(LineJoinRound); g.DrawPath(&pen,&mouth);
    }

    static void drawEye3D(Gdiplus::Graphics& g, bool isLeft, float yawRad, float pitchRad, const CatPhysics& physics, EyeColorTheme eyeTheme, const SkinSpec& skin) {
        using namespace Gdiplus;
        float sign = isLeft ? -1.0f : 1.0f;
        bool customIris = skin.palette.iris.set; // a skin's iris overrides the eye-colour menu
        Color eyeCol = customIris ? col(skin.palette.iris) : eyePrimary(eyeTheme);
        Pt proj = projectHead3D(sign * 17.2f, -2.0f, 27.5f, yawRad, pitchRad);

        float eyeNormal = yawRad + sign * 0.34f;
        float foreX = std::clamp(std::cos(eyeNormal) / std::cos(0.34f), 0.64f, 1.06f);
        float foreY = std::clamp(std::cos(pitchRad * 0.85f), 0.78f, 1.03f);

        GraphicsState st = g.Save();
        g.TranslateTransform(proj.x, proj.y);
        g.ScaleTransform(foreX, foreY);

        // Mode 1: Happy closed glowing curved line eyes (petting head!)
        // Mode 0: Dizzy spinning spiral eyes (@ @) after 10s of rapid mouse shaking
        float dizzy = std::clamp(physics.dizzyIntensity.value, 0.0f, 1.0f);
        if (dizzy > 0.28f) {
            SolidBrush bg(Color(242, 250, 250, 245));
            g.FillEllipse(&bg, -11.5f, -11.0f, 23.0f, 22.0f);
            Pen sp(Color(242, 36, 36, 46), 1.85f);
            sp.SetStartCap(LineCapRound); sp.SetEndCap(LineCapRound);
            PointF pts[43];
            float spin = physics.dizzyPhase * (isLeft ? 1.0f : -1.0f);
            for (int i = 0; i <= 42; ++i) {
                float t = (float)i / 42.0f;
                float theta = spin + t * 3.1415926f * 5.2f;
                float rad = 1.0f + t * 8.6f;
                pts[i] = PointF(std::cos(theta) * rad, std::sin(theta) * rad);
            }
            g.DrawLines(&sp, pts, 43);
            g.Restore(st);
            return;
        }

        if (physics.isHappyClosedEyes()) {
            GraphicsPath hp;
            addQuadBezier(hp, {-11.5f, 1.0f}, {sign * 1.5f, 3.4f}, {11.5f, 1.0f});
            Pen p(isTabby(skin) ? tabby::dark() : eyeCol, 2.6f);
            p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
            g.DrawPath(&p, &hp);
            g.Restore(st);
            return;
        }

        // Mode 2: Blissful half-squint glowing slits (petting body!)
        if (physics.isBlissfulSquint()) {
            GraphicsPath sp;
            addQuadBezier(sp, {-11.5f, -0.5f}, {0.0f, 0.6f}, {11.5f, -0.5f});
            addQuadBezier(sp, {11.5f, -0.5f}, {0.0f, 4.8f}, {-11.5f, -0.5f});
            sp.CloseFigure();
            SolidBrush sb(isTabby(skin) ? tabby::dark() : eyeCol);
            g.FillPath(&sb, &sp);
            g.Restore(st);
            return;
        }

        float hunt = std::clamp(physics.huntIntensity.value, 0.0f, 1.0f);
        g.RotateTransform(sign * (0.06f * (1.0f - hunt * 0.6f)) * RadToDeg);

        bool siameseBlue = !customIris && eyeTheme == EyeColorTheme::SiameseBlue;
        bool isSiameseEye = buildOf(skin).sleekEyes && siameseBlue;
        float rx = isSiameseEye ? (11.4f + hunt * 1.3f) : (12.0f + hunt * 1.1f);
        float ry = isSiameseEye ? (9.8f + hunt * 2.0f) : (10.8f + hunt * 1.8f);

        GraphicsPath eyeClip;
        eyeClip.AddEllipse(-rx, -ry, rx * 2.0f, ry * 2.0f);
        GraphicsState cs = g.Save();
        g.SetClip(&eyeClip, CombineModeIntersect);
        // Leave covered pixels untouched so the underlying face remains seamless.
        float closure = std::clamp(physics.effectiveEyeClosure(), 0.0f, 1.0f);
        if (closure >= 1.0f) {
            g.Restore(cs);
            g.Restore(st);
            return;
        }
        RectF opening(-rx - 2.0f, -ry + 2.0f * ry * closure,
                      2.0f * rx + 4.0f, 2.0f * ry * (1.0f - closure));
        if (closure > 0.0f) g.SetClip(opening, CombineModeIntersect);

        SolidBrush irisBrush(eyeCol);
        g.FillRectangle(&irisBrush, -rx - 1.0f, -ry - 1.0f, rx * 2.0f + 2.0f, ry * 2.0f + 2.0f);
        if (siameseBlue) {
            LinearGradientBrush irisGrad(PointF(0.0f, -ry - 1.0f), PointF(0.0f, ry + 1.0f), Color(255, 143, 196, 230), Color(255, 219, 241, 252));
            irisGrad.SetWrapMode(WrapModeTileFlipXY);
            Color iCols[3] = { Color(255, 143, 196, 230), Color(255, 181, 222, 245), Color(255, 219, 241, 252) };
            REAL iPos[3] = { 0.0f, 0.55f, 1.0f };
            irisGrad.SetInterpolationColors(iCols, iPos, 3);
            g.FillRectangle(&irisGrad, -rx - 1.0f, -ry - 1.0f, rx * 2.0f + 2.0f, ry * 2.0f + 2.0f);
        }

        if (!customIris && eyeTheme == EyeColorTheme::OliveGold) {
            LinearGradientBrush iris(PointF(0, -ry - 1), PointF(0, ry + 1),
                                     blendColor(eyeCol, tabby::brown(), .39f),
                                     blendColor(eyeCol, Color(250, 237, 189), .31f));
            g.FillRectangle(&iris, -rx - 1.f, -ry - 1.f, 2 * rx + 2, 2 * ry + 2);
            Pen eyeRim(tabby::dark(), 1.5f);
            g.DrawEllipse(&eyeRim, -rx + .4f, -ry + .4f, 2 * rx - .8f, 2 * ry - .8f);
        }

        // Pupil morphs smoothly from vertical slit -> HUGE round black boba pupil!
        Pt gaze = physics.eyeGaze.point();
        float px = gaze.x * (4.2f - hunt * 1.2f);
        float py = gaze.y * (3.6f - hunt * 1.0f);
        float pScale = physics.pupilScale.value;
        float normalW = 5.0f * pScale;
        float normalH = 13.5f * std::min(1.12f, pScale);
        float huntDiam = 18.8f;
        float pupilW = normalW + (huntDiam - normalW) * hunt;
        float pupilH = normalH + (huntDiam - normalH) * hunt;

        // Reference iris colors, blended only in a narrow ring around the moving pupil.
        if (!customIris && eyeTheme == EyeColorTheme::ReferenceHazel) {
            for (int i = 0; i <= 24; ++i) {
                float t = i / 24.0f, mix = t*t*(3-2*t), rim = (1-t)*2.2f;
                SolidBrush ring(Color(255, (BYTE)std::lround(218-77*mix),
                    (BYTE)std::lround(178-33*mix), (BYTE)std::lround(87+41*mix)));
                g.FillEllipse(&ring, px-pupilW*0.5f-rim, py-pupilH*0.5f-rim,
                    pupilW+2*rim, pupilH+2*rim);
            }
        }
        SolidBrush pupilBrush(catBlack());
        g.FillEllipse(&pupilBrush, px - pupilW * 0.5f, py - pupilH * 0.5f, pupilW, pupilH);

        // Tiny crisp white sparkle glint as boba hunting pupils dilate (and delicate catchlight on Siamese blue eyes!)
        if (hunt > 0.25f) {
            BYTE ga = (BYTE)(std::min(1.0f, (hunt - 0.25f) / 0.55f) * 235.0f);
            float gr = 2.1f + hunt * 0.9f;
            SolidBrush gb(Color(ga, 255, 255, 255));
            g.FillEllipse(&gb, px - pupilW * 0.22f - gr * 0.5f, py - pupilH * 0.22f - gr * 0.5f, gr * 2.0f, gr * 2.0f);
        } else if (siameseBlue) {
            float gr = 1.65f;
            SolidBrush gb(Color(220, 255, 255, 255));
            g.FillEllipse(&gb, px - 2.9f - gr, py - 3.6f - gr, gr * 2.0f, gr * 2.0f);
        }

        g.Restore(cs);

        // Angry furrowed V-brow slant over eyes when typing super fast
        float anger = std::clamp(physics.angerIntensity.value, 0.0f, 1.0f);
        if (anger > 0.08f) {
            float drop = anger * 8.2f;
            PointF browPts[4] = {
                PointF(-rx - 2.0f, -ry - 2.0f),
                PointF( rx + 2.0f, -ry - 2.0f),
                PointF( rx + 2.0f, -ry + (isLeft ? drop : 1.0f)),
                PointF(-rx - 2.0f, -ry + (isLeft ? 1.0f : drop))
            };
            Color browCol = skin.colorpoint() ? col(skin.palette.points)
                          : (isDazed(skin) ? rgb(0x4E5792)
                          : (isTabby(skin) ? tabby::brown() : col(skin.palette.body)));
            SolidBrush browBrush(browCol);
            g.FillPolygon(&browBrush, browPts, 4);
        }

        g.Restore(st);
    }

    static void drawWhiskers3D(Gdiplus::Graphics& g, float yawRad, float pitchRad, const CatPhysics& physics, const SkinSpec& skin) {
        using namespace Gdiplus;
        float wiggle = std::sin(physics.time * 4.5f) * (std::max(physics.petHeadIntensity, physics.petBodyIntensity) * 1.2f);
        Pen pen(col(skin.palette.whiskers), 1.05f);
        pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);

        const float rows[3][3] = {
            { 10.5f, 36.5f, 8.8f + wiggle },
            { 14.2f, 37.8f, 14.2f + wiggle * 0.5f },
            { 18.0f, 35.5f, 19.6f - wiggle * 0.4f }
        };

        for (float sign : {-1.0f, 1.0f}) {
            for (int i = 0; i < 3; ++i) {
                Pt p0 = projectHead3D(sign * 24.0f, rows[i][0], 23.0f, yawRad, pitchRad);
                Pt p2 = projectHead3D(sign * rows[i][1], rows[i][2], 14.0f, yawRad, pitchRad);
                Pt ctrl = { (p0.x + p2.x) * 0.5f, (p0.y + p2.y) * 0.5f - 0.8f };
                GraphicsPath wp;
                addQuadBezier(wp, p0, ctrl, p2);
                g.DrawPath(&pen, &wp);
            }
        }
    }

    // MARK: - Decorations (anchored PNG stickers)

    // Minimal read-only IStream over the decoded PNG bytes (avoids linking shlwapi/ole32 just for this).
    class MemoryStream : public IStream {
    public:
        explicit MemoryStream(const std::vector<uint8_t>& bytes) : data_(bytes) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
            static const GUID unknown = {0x00000000, 0x0000, 0x0000, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
            static const GUID stream = {0x0000000c, 0x0000, 0x0000, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
            static const GUID sequential = {0x0c733a30, 0x2a1c, 0x11ce, {0xad, 0xe5, 0x00, 0xaa, 0x00, 0x44, 0x77, 0x3d}};
            if (!out) return E_POINTER;
            if (std::memcmp(&riid, &unknown, sizeof(GUID)) == 0 || std::memcmp(&riid, &stream, sizeof(GUID)) == 0 ||
                std::memcmp(&riid, &sequential, sizeof(GUID)) == 0) { *out = this; AddRef(); return S_OK; }
            *out = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
        ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (r == 0) delete this; return r; }
        HRESULT STDMETHODCALLTYPE Read(void* pv, ULONG cb, ULONG* read) override {
            size_t n = std::min<size_t>(cb, data_.size() - std::min(pos_, data_.size()));
            if (n) std::memcpy(pv, data_.data() + pos_, n);
            pos_ += n;
            if (read) *read = (ULONG)n;
            return n == cb ? S_OK : S_FALSE;
        }
        HRESULT STDMETHODCALLTYPE Write(const void*, ULONG, ULONG*) override { return STG_E_ACCESSDENIED; }
        HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER move, DWORD origin, ULARGE_INTEGER* newPos) override {
            long long base = origin == STREAM_SEEK_SET ? 0 : origin == STREAM_SEEK_CUR ? (long long)pos_ : (long long)data_.size();
            long long p = base + move.QuadPart;
            if (p < 0) return STG_E_INVALIDFUNCTION;
            pos_ = (size_t)p;
            if (newPos) newPos->QuadPart = (ULONGLONG)pos_;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
        HRESULT STDMETHODCALLTYPE CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_NOTIMPL; }
        HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return S_OK; }
        HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
        HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
        HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
        HRESULT STDMETHODCALLTYPE Stat(STATSTG* st, DWORD) override {
            if (!st) return E_POINTER;
            std::memset(st, 0, sizeof(STATSTG));
            st->type = STGTY_STREAM;
            st->cbSize.QuadPart = (ULONGLONG)data_.size();
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE Clone(IStream**) override { return E_NOTIMPL; }
    private:
        virtual ~MemoryStream() = default;
        const std::vector<uint8_t>& data_;
        size_t pos_ = 0;
        ULONG refs_ = 1;
    };

    static Gdiplus::Bitmap* decorationBitmap(const SkinDecoration& d) {
        using namespace Gdiplus;
        if (!d.nativeImage) {
            Bitmap* copy = nullptr;
            MemoryStream* stream = new MemoryStream(d.png);
            {
                Bitmap decoded(stream);
                if (decoded.GetLastStatus() == Ok && decoded.GetWidth() > 0) {
                    // Copy into a standalone 32bpp bitmap so nothing keeps referencing the stream.
                    copy = new Bitmap((INT)decoded.GetWidth(), (INT)decoded.GetHeight(), PixelFormat32bppPARGB);
                    Graphics cg(copy);
                    cg.DrawImage(&decoded, 0, 0, (INT)decoded.GetWidth(), (INT)decoded.GetHeight());
                }
            }
            stream->Release();
            // An undecodable PNG is remembered as an empty bitmap so it is not retried every frame.
            d.nativeImage = std::shared_ptr<void>(copy ? (void*)copy : (void*)new Bitmap(1, 1, PixelFormat32bppPARGB),
                                                  [](void* p) { delete (Bitmap*)p; });
            if (!copy) return nullptr;
        }
        Bitmap* bmp = (Bitmap*)d.nativeImage.get();
        return bmp->GetWidth() > 1 || d.pixelWidth == 1 ? bmp : nullptr;
    }

    static void drawDecorations(Gdiplus::Graphics& g, float seatX, float seatY, Pt head, const CatPhysics& physics, const SkinSpec& skin, const Pt* neckOverride = nullptr, const Pt* tailTipOverride = nullptr) {
        using namespace Gdiplus;
        float yawRad = physics.headYaw.value * 0.50f, pitchRad = physics.headPitch.value * 0.36f;
        for (const SkinDecoration& d : skin.decorations) {
            Bitmap* img = decorationBitmap(d);
            if (!img) continue;
            PointF at;
            float rot = 0, kx = 1, ky = 1;
            switch (d.anchor) {
                case SkinAnchorPoint::HeadTop:
                case SkinAnchorPoint::Face: {
                    float baseY = d.anchor == SkinAnchorPoint::HeadTop ? -30.0f : 4.0f;
                    at = headPoint({d.offsetX, baseY + d.offsetY}, false, skin, head, physics);
                    rot = physics.headTilt.value;
                    kx = std::max(0.55f, std::cos(yawRad)) * skin.shape.headScale;
                    ky = std::max(0.70f, std::cos(pitchRad)) * skin.shape.headScale;
                    break;
                }
                case SkinAnchorPoint::Neck:
                    at = bodyPoint({d.offsetX, -64.0f + d.offsetY}, skin, seatX, seatY, physics);
                    rot = physics.bodyTilt.value;
                    break;
                case SkinAnchorPoint::TailTip: {
                    TailCurve c = tailCurve(seatX, seatY, physics, skin);
                    float tang = physics.scruffTailSwing.value * 9.0f * (3.14159265f / 180.0f);
                    if (std::abs(tang) > 0.001f) {
                        float cs = std::cos(tang), sn = std::sin(tang);
                        float rx = c.root.X, ry = c.root.Y;
                        float dx = c.tip.X - rx, dy = c.tip.Y - ry;
                        c.tip = Gdiplus::PointF(rx + dx * cs - dy * sn, ry + dx * sn + dy * cs);
                    }
                    at = PointF(c.tip.X + d.offsetX, c.tip.Y + d.offsetY);
                    break;
                }
            }
            float scale = 0.5f * d.scale; // stickers are authored at 2x: 1 image px = 0.5 canvas units
            float w = (float)img->GetWidth(), h = (float)img->GetHeight();
            GraphicsState st = g.Save();
            g.TranslateTransform(at.X, at.Y);
            g.RotateTransform(rot * RadToDeg + d.rotation);
            g.ScaleTransform(scale * kx, scale * ky);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(img, RectF(-w * 0.5f, -h * 0.5f, w, h));
            g.Restore(st);
        }
    }

    // MARK: - Walk Pose Polish

    static Gdiplus::Color shadeCol(const Gdiplus::Color& c, float k) {
        auto ch = [k](BYTE v) { return (BYTE)std::clamp((int)std::lround(v * k), 0, 255); };
        return Gdiplus::Color(c.GetA(), ch(c.GetR()), ch(c.GetG()), ch(c.GetB()));
    }

    static Gdiplus::Color alphaCol(const Gdiplus::Color& c, int a) {
        return Gdiplus::Color((BYTE)std::clamp(a, 0, 255), c.GetR(), c.GetG(), c.GetB());
    }

    // 四足脚掌轮廓：掌背圆弧 + 底部三趾起伏，替代单椭圆（消除"面条腿 + 圆球"的剪贴画感）
    static void buildPawFootPath(Gdiplus::GraphicsPath& paw, float cx, float cy, float r) {
        using namespace Gdiplus;
        float w = r * 2.30f, h = r * 1.72f;
        float hs = w * 0.5f, hh = h * 0.5f;
        paw.AddBezier(PointF(cx - hs, cy + hh * 0.06f), PointF(cx - hs * 0.97f, cy - hh * 0.80f),
                      PointF(cx - hs * 0.44f, cy - hh), PointF(cx, cy - hh));
        paw.AddBezier(PointF(cx, cy - hh), PointF(cx + hs * 0.44f, cy - hh),
                      PointF(cx + hs * 0.97f, cy - hh * 0.80f), PointF(cx + hs, cy + hh * 0.06f));
        paw.AddBezier(PointF(cx + hs, cy + hh * 0.06f), PointF(cx + hs * 0.98f, cy + hh * 0.66f),
                      PointF(cx + hs * 0.66f, cy + hh), PointF(cx + hs * 0.30f, cy + hh));
        paw.AddBezier(PointF(cx + hs * 0.30f, cy + hh), PointF(cx + hs * 0.14f, cy + hh * 0.90f),
                      PointF(cx + hs * 0.10f, cy + hh * 0.74f), PointF(cx, cy + hh * 0.74f));
        paw.AddBezier(PointF(cx, cy + hh * 0.74f), PointF(cx - hs * 0.10f, cy + hh * 0.74f),
                      PointF(cx - hs * 0.14f, cy + hh * 0.90f), PointF(cx - hs * 0.30f, cy + hh));
        paw.AddBezier(PointF(cx - hs * 0.30f, cy + hh), PointF(cx - hs * 0.66f, cy + hh),
                      PointF(cx - hs * 0.98f, cy + hh * 0.66f), PointF(cx - hs, cy + hh * 0.06f));
        paw.CloseFigure();
    }

    // 爪面细节：脚背高光 + 两条趾缝
    static void drawPawFootDetail(Gdiplus::Graphics& g, float cx, float cy, float r, const SkinSpec& skin, float shadeK = 1.0f) {
        using namespace Gdiplus;
        float w = r * 2.30f, h = r * 1.72f;
        float hs = w * 0.5f, hh = h * 0.5f;
        GraphicsPath cover;
        buildPawFootPath(cover, cx, cy, r);
        GraphicsState st = g.Save();
        g.SetClip(&cover);
        Color pawCol = shadeCol(col(skin.palette.paws), shadeK);
        LinearGradientBrush grad(PointF(cx, cy - hh), PointF(cx, cy + hh), pawCol, shadeCol(pawCol, 0.86f));
        g.FillPath(&grad, &cover);
        SolidBrush hi(Color((BYTE)std::clamp((int)(58 * shadeK), 0, 255), 255, 255, 255));
        g.FillEllipse(&hi, cx - hs * 0.56f, cy - hh * 0.74f, hs * 1.10f, hh * 0.74f);
        // 三条趾缝 + 趾端小趾垫（写在 clip 内）：爪从"黑柱子"变成看得出脚趾的爪
        Pen toe(alphaCol(col(skin.palette.crease), (int)(150 * shadeK)), 1.2f);
        toe.SetStartCap(LineCapRound); toe.SetEndCap(LineCapRound);
        g.DrawLine(&toe, PointF(cx - hs * 0.26f, cy + hh * 0.20f), PointF(cx - hs * 0.32f, cy + hh * 0.84f));
        g.DrawLine(&toe, PointF(cx + hs * 0.26f, cy + hh * 0.20f), PointF(cx + hs * 0.32f, cy + hh * 0.84f));
        g.DrawLine(&toe, PointF(cx, cy + hh * 0.06f), PointF(cx, cy + hh * 0.66f));
        SolidBrush toePad(alphaCol(col(skin.palette.crease), (int)(110 * shadeK)));
        for (int i = -1; i <= 1; ++i) {
            float ox = cx + hs * 0.58f * (float)i;
            float oy = cy + hh * 0.60f + (i == 0 ? hh * 0.04f : 0.0f);
            g.FillEllipse(&toePad, ox - r * 0.17f, oy - r * 0.13f, r * 0.34f, r * 0.26f);
        }
        g.Restore(st);
    }

    // 脚掌接地软阴影：径向渐变，抬脚时缩小变淡
    static void drawContactShadow(Gdiplus::Graphics& g, float cx, float cy, float rx, float strength) {
        using namespace Gdiplus;
        if (strength <= 0.02f) return;
        float ry = rx * 0.36f;
        GraphicsPath p;
        p.AddEllipse(cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
        PathGradientBrush br(&p);
        br.SetCenterPoint(PointF(cx, cy));
        br.SetCenterColor(Color((BYTE)std::clamp(52.0f * strength, 0.0f, 255.0f), 0, 0, 0));
        Color surround[1] = { Color(0, 0, 0, 0) };
        int cnt = 1;
        br.SetSurroundColors(surround, &cnt);
        g.FillPath(&br, &p);
    }

    // 腿根过渡：肩/髋与躯干交界处压一层柔光，避免腿像硬贴上去
    static void drawLimbRootShade(Gdiplus::Graphics& g, Pt root, float r) {
        using namespace Gdiplus;
        GraphicsPath p;
        p.AddEllipse(root.x - r, root.y - r, r * 2.0f, r * 2.0f);
        PathGradientBrush br(&p);
        br.SetCenterPoint(PointF(root.x, root.y));
        br.SetCenterColor(Color(46, 18, 14, 12));
        Color surround[1] = { Color(0, 18, 14, 12) };
        int cnt = 1;
        br.SetSurroundColors(surround, &cnt);
        g.FillPath(&br, &p);
    }

    // 腿根焊点：在腿根与躯干交界补一层体色软垫（中心实、边缘透明），
    // 让腿看着是"从躯干里长出来"，而不是贴在身外的独立色块
    static void drawLimbSocket(Gdiplus::Graphics& g, Pt root, Pt toward, float r, const SkinSpec& skin, float amount) {
        using namespace Gdiplus;
        float a = std::clamp(amount, 0.0f, 1.0f);
        if (a <= 0.03f || r <= 0.5f) return;
        float cx = root.x + (toward.x - root.x) * 0.30f;
        float cy = root.y + (toward.y - root.y) * 0.30f;
        GraphicsPath p;
        p.AddEllipse(cx - r, cy - r * 0.95f, r * 2.0f, r * 1.9f);
        PathGradientBrush br(&p);
        br.SetCenterPoint(PointF(cx, cy));
        Color body = col(skin.palette.body);
        br.SetCenterColor(Color((BYTE)std::clamp(255.0f * a, 0.0f, 255.0f), body.GetR(), body.GetG(), body.GetB()));
        Color surround[1] = { Color(0, body.GetR(), body.GetG(), body.GetB()) };
        int cnt = 1;
        br.SetSurroundColors(surround, &cnt);
        g.FillPath(&br, &p);
    }

    // MARK: - Front Paws

    // 行走后腿：臀点 → 膝 → 脚掌，两节关节由步态目标点驱动（drawLimb 复用前腿的锥形肢体绘制）
    static void drawHindLegsWalking(Gdiplus::Graphics& g, float seatX, float seatY, const CatPhysics& physics, const SkinSpec& skin) {
        const Build& bd = buildOf(skin);
        float bw = skin.shape.bodyWidth;
        float hindW = bd.hindW;
        float stagger = skin.shape.pawStagger;
        float leftHindX = bw == 1.0f ? bd.hindLeftX : (bd.hindLeftX + hindW * 0.5f) * bw - hindW * 0.5f;
        float rightHindX = bw == 1.0f ? bd.hindRightX : (bd.hindRightX + hindW * 0.5f) * bw - hindW * 0.5f;
        float rightHindY = bd.hindLeftY + (bd.hindStaggerY - bd.hindLeftY) * stagger;

        float tilt = physics.bodyTilt.value;
        float c = std::cos(tilt), sn = std::sin(tilt);
        float sxs = 1.0f + (1.0f - physics.bodySquash.value) * 0.55f;
        float sys = physics.bodySquash.value;
        auto hip = [&](float lx, float ly) {
            return Pt{ seatX + lx * sxs * c - ly * sys * sn, seatY + lx * sxs * sn + ly * sys * c };
        };
        float whp = std::clamp(physics.walkBlend.value, 0.0f, 1.0f);
        float outK = 1.0f + whp * 0.14f;                          // 后髋外扩收到 14%：扩太多会变成身外悬空的"第五肢"，且腿被拉斜显长
        float lLy = bd.hindLeftY + 1.0f, rLy = rightHindY + 1.0f;
        float lLyW = lLy + whp * (CatPhysics::WalkHipDY - lLy);   // 髋位下移到躯干底部附近
        float rLyW = rLy + whp * (CatPhysics::WalkHipDY - rLy);
        Pt lHip = hip((leftHindX + hindW * 0.5f) * outK, lLyW);
        Pt rHip = hip((rightHindX + hindW * 0.5f) * outK, rLyW);

        // 行走时腿宽几乎不变细：正面视角腿一细就成了"高跷"，猫的腿应该是短粗小柱
        float startW = bd.limbStartW * 1.16f * (1.0f + 0.02f * whp);
        float endW = bd.limbEndW * 1.04f;
        // 后腿本来就短，抬脚时让膝盖额外上收一点，四条腿才不会只剩前腿在动
        auto kneeOf = [](Pt h, Pt p, float lift) { return Pt{ (h.x + p.x) * 0.5f + 7.0f + 2.5f * lift, (h.y + p.y) * 0.5f - 8.0f - 6.5f * lift }; };
        Pt lPaw = physics.backLeftPaw.point();
        Pt rPaw = physics.backRightPaw.point();
        float lLiftH = std::clamp((CatPhysics::BackLeftPawRest.y - lPaw.y) / 6.0f, 0.0f, 1.0f);
        float rLiftH = std::clamp((CatPhysics::BackRightPawRest.y - rPaw.y) / 6.0f, 0.0f, 1.0f);
        drawLimb(g, lHip, kneeOf(lHip, lPaw, lLiftH), lPaw, startW, endW, false, 0.78f, skin, true,
                 0.94f, 0.74f, whp);
        if (whp > 0.05f) drawLimbSocket(g, lHip, Pt{ seatX, seatY - 6.0f }, startW * 0.68f, skin, whp * 0.96f);
        drawLimb(g, rHip, kneeOf(rHip, rPaw, rLiftH), rPaw, startW, endW, true, 0.78f, skin, true,
                 0.94f, 0.74f, whp);
        if (whp > 0.05f) drawLimbSocket(g, rHip, Pt{ seatX, seatY - 6.0f }, startW * 0.68f, skin, whp * 0.96f);
        // 髋部与躯干交界处的柔化暗部（行走时腿根不再像硬贴上去）
        if (whp > 0.05f) {
            drawLimbRootShade(g, lHip, startW * 0.52f);
            drawLimbRootShade(g, rHip, startW * 0.52f);
        }
    }

    static void drawFrontPaws(Gdiplus::Graphics& g, float seatX, float seatY, float breath, const CatPhysics& physics, const SkinSpec& skin) {
        Pt lPos = physics.leftPaw.point();
        Pt rPos = physics.rightPaw.point();

        float lDist = std::hypot(lPos.x - CatPhysics::LeftPawRest.x, lPos.y - CatPhysics::LeftPawRest.y);
        float rDist = std::hypot(rPos.x - CatPhysics::RightPawRest.x, rPos.y - CatPhysics::RightPawRest.y);

        const Build& bd = buildOf(skin);
        float bw = skin.shape.bodyWidth;
        float headLift = bd.headLift;
        float lie = std::clamp(physics.lieIntensity.value, 0.0f, 1.0f);
        float lieS = lie * lie * (3.0f - 2.0f * lie);
        float idleTopY = (seatY - bd.idleTopDY) + lieS * 24.0f;
        float idleTopX = bd.idleTopX * bw - lieS * 5.0f;
        float idleBotX = bd.idleBotX * bw - lieS * 4.5f;
        float idleBotY = seatY + 12.0f - lieS * 4.0f;
        float shX = bd.shoulderX * bw;
        float wbp = std::clamp(physics.walkBlend.value, 0.0f, 1.0f);
        float limbStartW = bd.limbStartW * 1.14f * (1.0f + 0.02f * wbp);   // 行走时基本保持原粗度，避免"高跷腿"
        float limbEndW = bd.limbEndW * 1.05f;
        // 肩位：坐姿 -58（长杆腿）→ 四足 WalkShoulderDY（躯干底部附近，腿长落到 ~30）
        float shDY = -58.0f + wbp * (CatPhysics::WalkShoulderDY + 58.0f);

        auto shoulder = [&](float x) -> Pt {
            float sy=physics.bodySquash.value*(1.0f-lieS*0.42f), sx=(1+(1-physics.bodySquash.value)*0.55f)*(1.0f+lieS*0.03f);
            float c=std::cos(physics.bodyTilt.value), s=std::sin(physics.bodyTilt.value);
            float floor=126+headLift+physics.headOffsetY.value+physics.headPitch.value*4.8f+breath*1.1f+42;
            float inX = x * (1.0f - 0.32f * wbp);      // 四足时腿根向中线内收，避免整条腿悬在躯干轮廓外
            float dy = shDY - 11.0f * wbp;             // 并略上抬，保证起点落在躯干内部
            return {seatX+inX*sx*c-dy*sy*s, std::max(seatY+inX*sx*s+dy*sy*c,floor)};
        };
        Pt leftShoulder=shoulder(-shX), rightShoulder=shoulder(shX);

        if (lDist < 6.0f && !physics.leftPawOnMouse && !physics.leftPawTyping && physics.walkBlend.value < 0.05f) {
            if (lieS < 0.78f) drawIdleFrontLeg(g, { seatX - idleTopX, idleTopY }, { seatX - idleBotX, idleBotY }, true, skin);
        } else {
            // 抬脚时把膝盖往上收、往前带：前腿很长，只让脚掌上下缩会像竖杆在抖，膝盖跟着折才像迈步
            float lLift = std::clamp((CatPhysics::LeftPawRest.y - lPos.y) / 7.0f, 0.0f, 1.0f) * physics.walkBlend.value;
            Pt mid = { (leftShoulder.x + lPos.x) * 0.5f + (physics.leftPawOnMouse ? -6.0f : 6.0f) + 5.0f * lLift,
                       (leftShoulder.y + lPos.y) * 0.5f - 9.0f - 11.0f * lLift };
            drawLimb(g, leftShoulder, mid, lPos, limbStartW, limbEndW, false, 0.78f, skin, true,
                     0.97f, 0.84f, wbp);
            if (wbp > 0.05f) drawLimbSocket(g, leftShoulder, Pt{ seatX, seatY - 8.0f }, limbStartW * 0.66f, skin, wbp * 0.96f);
        }

        if (rDist < 6.0f && !physics.rightPawTyping && physics.walkBlend.value < 0.05f) {
            if (lieS < 0.78f) drawIdleFrontLeg(g, { seatX + idleTopX, idleTopY }, { seatX + idleBotX, idleBotY }, false, skin);
        } else {
            float rLift = std::clamp((CatPhysics::RightPawRest.y - rPos.y) / 7.0f, 0.0f, 1.0f) * physics.walkBlend.value;
            Pt mid = { (rightShoulder.x + rPos.x) * 0.5f - 6.0f - 5.0f * rLift, (rightShoulder.y + rPos.y) * 0.5f - 9.0f - 11.0f * rLift };
            drawLimb(g, rightShoulder, mid, rPos, limbStartW, limbEndW, true, 0.78f, skin, true,
                     1.0f, 0.84f, wbp);
            if (wbp > 0.05f) drawLimbSocket(g, rightShoulder, Pt{ seatX, seatY - 8.0f }, limbStartW * 0.66f, skin, wbp * 0.96f);
        }
        // 肩部与躯干交界处的柔化暗部（与后腿同一处理，四条腿的层次统一）
        if (wbp > 0.05f) {
            drawLimbRootShade(g, leftShoulder, limbStartW * 0.50f);
            drawLimbRootShade(g, rightShoulder, limbStartW * 0.50f);
        }
    }

    static void drawIdleFrontLeg(Gdiplus::Graphics& g, Pt top, Pt bottom, bool isLeft, const SkinSpec& skin) {
        using namespace Gdiplus;
        const SkinPalette& pal = skin.palette;
        float sign = isLeft ? -1.0f : 1.0f;
        if (isDazed(skin)) {
            Pt shoulder = {top.x + sign * 4.0f, top.y - 10.0f};
            Pt elbow = {top.x + sign * 11.0f, top.y + 1.0f};
            Pt paw = {top.x + sign * 10.0f, top.y + 15.0f};
            drawLimb(g, shoulder, elbow, paw, 19.0f, 14.0f, !isLeft, 0.78f, skin, true);
            return;
        }

        if (skin.colorpoint()) {
            GraphicsPath lp;
            addRoundedRect(lp, bottom.x - 7.5f, top.y, 15.0f, bottom.y - top.y + 5.0f, 6.5f);
            float pad = 10.0f;
            float span = std::max(1.0f, (bottom.y + 5.0f) - top.y);
            float total = span + pad * 2.0f;
            LinearGradientBrush grad(PointF(bottom.x, top.y - pad), PointF(bottom.x, bottom.y + 5.0f + pad), withAlpha(pal.body, 0), withAlpha(pal.points, 255));
            grad.SetWrapMode(WrapModeTileFlipXY);
            Color cols[5] = { withAlpha(pal.body, 0), withAlpha(pal.body, 0), withAlpha(pal.pointsMid, 190), withAlpha(pal.points, 255), withAlpha(pal.points, 255) };
            REAL pos[5] = { 0.0f, pad / total, (pad + span * 0.50f) / total, (pad + span * 0.82f) / total, 1.0f };
            grad.SetInterpolationColors(cols, pos, 5);
            g.FillPath(&grad, &lp);
        } else {
            // Smooth shoulder-fade leg fill so palette.legs shows cleanly on idle sitting legs too
            // ("idleLegs": "legs"; the built-in coats use "chest" and keep their approved look)
            if (skin.idleLegsTinted) {
                GraphicsPath legShape;
                addQuadBezier(legShape, { top.x + sign * 8.5f, top.y }, { top.x + sign * 9.5f, (top.y + bottom.y) * 0.5f }, { bottom.x + sign * 7.5f, bottom.y - 1.0f });
                addQuadBezier(legShape, { bottom.x + sign * 7.5f, bottom.y - 1.0f }, { bottom.x + sign * 7.0f, bottom.y + 5.2f }, { bottom.x + sign * 0.8f, bottom.y + 5.2f });
                addQuadBezier(legShape, { bottom.x + sign * 0.8f, bottom.y + 5.2f }, { bottom.x - sign * 6.2f, bottom.y + 5.2f }, { bottom.x - sign * 6.0f, bottom.y - 1.0f });
                addQuadBezier(legShape, { bottom.x - sign * 6.0f, bottom.y - 1.0f }, { top.x - sign * 6.5f, (top.y + bottom.y) * 0.5f }, { top.x - sign * 7.0f, top.y + 4.0f });
                legShape.CloseFigure();
                float pad = 10.0f;
                float span = std::max(1.0f, (bottom.y + 5.0f) - top.y);
                float total = span + pad * 2.0f;
                LinearGradientBrush legGrad(PointF(bottom.x, top.y - pad), PointF(bottom.x, bottom.y + 5.0f + pad), withAlpha(pal.legs, 0), col(pal.legs));
                legGrad.SetWrapMode(WrapModeTileFlipXY);
                Color legCols[4] = { withAlpha(pal.legs, 0), withAlpha(pal.legs, 0), col(pal.legs), col(pal.legs) };
                REAL legPos[4] = { 0.0f, (pad + span * 0.04f) / total, (pad + span * 0.32f) / total, 1.0f };
                legGrad.SetInterpolationColors(legCols, legPos, 4);
                g.FillPath(&legGrad, &legShape);
            }

            if (isClassicBlack(skin)) {
                Pen outPen(blackOutline(), BlackOutlineW * 1.8f);
                outPen.SetStartCap(LineCapRound); outPen.SetEndCap(LineCapRound);
                g.DrawArc(&outPen, bottom.x - 7.2f, bottom.y - 8.7f, 14.4f, 14.4f, 10.0f, 160.0f);
            }

            SolidBrush cuff(col(pal.paws));
            g.FillRectangle(&cuff, bottom.x-7.5f, bottom.y-13.0f, 15.0f, 13.0f);
            g.FillEllipse(&cuff, bottom.x-7.5f, bottom.y-5.0f, 15.0f, 10.0f);
        }
        Pen p(isClassicBlack(skin) ? blackOutline(190) : col(pal.crease), 1.45f);
        p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);

        GraphicsPath p1;
        addQuadBezier(p1, { top.x + sign * 8.5f, top.y }, { top.x + sign * 9.5f, (top.y + bottom.y) * 0.5f }, { bottom.x + sign * 7.5f, bottom.y - 1.0f });
        g.DrawPath(&p, &p1);

        GraphicsPath p2;
        addQuadBezier(p2, { top.x - sign * 7.0f, top.y + 4.0f }, { top.x - sign * 6.5f, (top.y + bottom.y) * 0.5f }, { bottom.x - sign * 6.0f, bottom.y - 1.0f });
        g.DrawPath(&p, &p2);
    }

    static void drawDazedArm(Gdiplus::Graphics& g, Gdiplus::GraphicsPath& arm, const std::vector<Gdiplus::PointF>& left,
        const std::vector<Gdiplus::PointF>& right, Gdiplus::RectF paw) {
        using namespace Gdiplus;
        SolidBrush cloth(rgb(0x465189));
        g.FillPath(&cloth, &arm);

        constexpr float sleeveLength = 15.0f;
        float distance = 0.0f;
        for (size_t i = 1; i < left.size(); ++i) {
            float dx = (left[i].X + right[i].X - left[i - 1].X - right[i - 1].X) * 0.5f;
            float dy = (left[i].Y + right[i].Y - left[i - 1].Y - right[i - 1].Y) * 0.5f;
            float segment = std::hypot(dx, dy);
            // End the cuff at the same distance from the shoulder as the arm reaches.
            if (distance + segment < sleeveLength && i < left.size() - 1) {
                distance += segment;
                continue;
            }

            float t = std::clamp((sleeveLength - distance) / std::max(segment, 0.001f), 0.0f, 1.0f);
            auto interpolate = [](PointF from, PointF to, float fraction) {
                return PointF(from.X + (to.X - from.X) * fraction, from.Y + (to.Y - from.Y) * fraction);
            };
            PointF leftCuff = interpolate(left[i - 1], left[i], t);
            PointF rightCuff = interpolate(right[i - 1], right[i], t);
            PointF leftLip = interpolate(rightCuff, leftCuff, 1.23f);
            PointF rightLip = interpolate(leftCuff, rightCuff, 1.23f);
            auto offsetAlongArm = [dx, dy, segment](PointF point, float offset) {
                float scale = offset / std::max(segment, 0.001f);
                return PointF(point.X + dx * scale, point.Y + dy * scale);
            };
            PointF leftFront = offsetAlongArm(leftLip, 4.0f);
            PointF rightFront = offsetAlongArm(rightLip, 4.0f);
            GraphicsPath flare;
            flare.AddLine(offsetAlongArm(leftCuff, -8.0f), leftLip);
            flare.AddBezier(leftLip, leftFront, rightFront, rightLip);
            flare.AddLine(rightLip, offsetAlongArm(rightCuff, -8.0f));
            flare.CloseFigure();
            g.FillPath(&cloth, &flare);
            GraphicsPath opening;
            opening.AddBezier(leftLip, leftFront, rightFront, rightLip);
            opening.AddBezier(rightLip, offsetAlongArm(rightLip, -3.5f), offsetAlongArm(leftLip, -3.5f), leftLip);
            opening.CloseFigure();
            SolidBrush lining(rgb(0x252D54));
            g.FillPath(&lining, &opening);

            std::vector<PointF> forearm{leftCuff};
            forearm.insert(forearm.end(), left.begin() + i, left.end());
            for (size_t j = right.size(); j > i; --j) forearm.push_back(right[j - 1]);
            forearm.push_back(rightCuff);

            SolidBrush fur(rgb(0xE3C99F));
            g.FillPolygon(&fur, forearm.data(), static_cast<INT>(forearm.size()));
            drawDazedPaw(g, paw);
            Pen seam(rgb(0x8790C8), 1.25f);
            seam.SetStartCap(LineCapRound);
            seam.SetEndCap(LineCapRound);
            g.DrawBezier(&seam, leftLip, leftFront, rightFront, rightLip);
            break;
        }
    }

    static void drawLimb(Gdiplus::Graphics& g, Pt start, Pt ctrl, Pt end, float startW, float endW, bool outlineOnLeft,
        float outlineAlpha, const SkinSpec& skin, bool frontPaw = false,
        float shadeK = 1.0f, float waistK = 1.0f, float pawStyle = 0.0f) {
        using namespace Gdiplus;
        const SkinPalette& pal = skin.palette;
        constexpr int steps = 14;
        std::vector<PointF> leftEdge, rightEdge;
        leftEdge.reserve(steps + 1);
        rightEdge.reserve(steps + 1);

        for (int i = 0; i <= steps; ++i) {
            float t = (float)i / (float)steps;
            Pt p = quadPoint(start, ctrl, end, t);
            Pt tan = quadTangent(start, ctrl, end, t);
            float len = std::max(0.001f, std::hypot(tan.x, tan.y));
            float nx = -tan.y / len, ny = tan.x / len;
            float wNow = startW + (endW - startW) * t;
            wNow *= 1.0f - (1.0f - waistK) * std::sin(t * 3.14159265f);   // 中段收窄：膝盖/踝部有型，不再是等粗面条款
            float hw = wNow * 0.5f;
            leftEdge.push_back(PointF(p.x + nx * hw, p.y + ny * hw));
            rightEdge.push_back(PointF(p.x - nx * hw, p.y - ny * hw));
        }

        std::vector<PointF> poly = leftEdge;
        for (int i = steps; i >= 0; --i) poly.push_back(rightEdge[i]);

        GraphicsPath limbPath;
        limbPath.AddLines(poly.data(), (INT)poly.size());
        Pt tangent=quadTangent(start,ctrl,end,0);
        float length=std::max(0.001f,std::hypot(tangent.x,tangent.y));
        Pt cap = {start.x - tangent.x / length * startW * 0.5f, start.y - tangent.y / length * startW * 0.5f};
        addQuadBezier(limbPath, {rightEdge[0].X,rightEdge[0].Y}, cap, {leftEdge[0].X,leftEdge[0].Y});
        limbPath.CloseFigure();

        float pawR = endW * 0.62f;
        RectF pawRect(end.x - pawR, end.y - pawR * 0.85f, pawR * 2.0f, pawR * 1.7f);
        const SkinColor& lineCol = pal.outline.set ? pal.outline : pal.crease;

        if (isDazed(skin)) {
            pawRect.Inflate(pawR * 0.28f, pawR * 0.46f);
            if (frontPaw) {
                drawDazedArm(g, limbPath, leftEdge, rightEdge, pawRect);
            } else {
                SolidBrush fur(rgb(0xE3C99F));
                g.FillPath(&fur, &limbPath);
                drawDazedPaw(g, pawRect);
            }
            return;
        }

        if (isClassicBlack(skin)) {
            Pen outPen(blackOutline(), BlackOutlineW * 2.0f);
            outPen.SetStartCap(LineCapRound); outPen.SetEndCap(LineCapRound); outPen.SetLineJoin(LineJoinRound);
            if ((int)leftEdge.size() > 3) {
                g.DrawLines(&outPen, leftEdge.data() + 2, (INT)leftEdge.size() - 2);
                g.DrawLines(&outPen, rightEdge.data() + 2, (INT)rightEdge.size() - 2);
            }
            g.DrawEllipse(&outPen, pawRect);
        }
        if (isTabby(skin)) {
            tabby::drawLimb(g, limbPath, pawRect, start, ctrl, end, startW, endW);
        } else if (!skin.colorpoint()) {
            Color legs = col(pal.legs);
            SolidBrush b(legs);
            if (pal.belly.set && !pal.belly.sameAs(pal.legs)) {
                // White chest fading into the leg colour along the first 30% of the arm.
                Color chest = col(pal.belly);
                LinearGradientBrush gradient(PointF(start.x,start.y),PointF(end.x,end.y),chest,legs);
                gradient.SetWrapMode(WrapModeTileFlipXY);
                Color colors[3]={chest,legs,legs};
                REAL positions[3]={0,0.30f,1};gradient.SetInterpolationColors(colors,positions,3);
                g.FillPath(&gradient,&limbPath);
            } else g.FillPath(&b, &limbPath);
            if (pal.paws.sameAs(pal.legs)) g.FillEllipse(&b, pawRect);
            else {
                std::vector<PointF> points; int first = (int)(steps*0.72f);
                for (int i=first; i<=steps; ++i) points.push_back(leftEdge[i]);
                for (int i=steps; i>=first; --i) points.push_back(rightEdge[i]);
                SolidBrush cuff(col(pal.paws));
                g.FillPolygon(&cuff, points.data(), (INT)points.size()); g.FillEllipse(&cuff, pawRect);
            }
        } else {
            // Pad gradient endpoints beyond limb geometry + use WrapModeTileFlipXY so GDI+
            // NEVER wraps t < 0 shoulder corners around to t = 1.0 dark espresso!
            float dx = end.x - start.x, dy = end.y - start.y;
            float span = std::hypot(dx, dy);
            float ux = (span > 1.0f) ? (dx / span) : 0.0f;
            float uy = (span > 1.0f) ? (dy / span) : 1.0f;
            span = std::max(1.0f, span);
            float padStart = startW + 18.0f;
            float padEnd = endW + 18.0f;
            float total = padStart + span + padEnd;

            PointF gStart(start.x - ux * padStart, start.y - uy * padStart);
            PointF gEnd(end.x + ux * padEnd, end.y + uy * padEnd);

            LinearGradientBrush grad(gStart, gEnd, withAlpha(pal.body, 0), withAlpha(pal.points, 255));
            grad.SetWrapMode(WrapModeTileFlipXY);
            Color cols[6] = {
                withAlpha(pal.body, 0),
                withAlpha(pal.body, 0),
                withAlpha(pal.body, 255),
                withAlpha(pal.pointsMid, 255),
                withAlpha(pal.points, 255),
                withAlpha(pal.points, 255)
            };
            REAL pos[6] = {
                0.0f,
                padStart / total,
                (padStart + span * 0.16f) / total,
                (padStart + span * 0.48f) / total,
                (padStart + span) / total,
                1.0f
            };
            grad.SetInterpolationColors(cols, pos, 6);
            g.FillPath(&grad, &limbPath);

            SolidBrush pawBrush(col(pal.paws));
            g.FillEllipse(&pawBrush, pawRect);

            const auto& outerEdge = outlineOnLeft ? rightEdge : leftEdge;
            Pen op(withAlpha(lineCol, 184), 1.25f);
            op.SetStartCap(LineCapRound); op.SetEndCap(LineCapRound); op.SetLineJoin(LineJoinRound);
            g.DrawLines(&op, outerEdge.data() + 3, (INT)outerEdge.size() - 4);
        }

        // 远侧肢体的景深压暗（后腿/对侧腿），让四条腿有前后层次而不是同一平面的面包条
        if (shadeK < 0.999f) {
            GraphicsState shSt = g.Save();
            g.SetClip(&limbPath);
            SolidBrush veil(Color((BYTE)std::clamp((1.0f - shadeK) * 300.0f, 0.0f, 88.0f), 24, 19, 16));
            g.FillPath(&veil, &limbPath);
            g.Restore(shSt);
        }
        // 四足爪形覆盖：把椭圆脚掌升级成带三趾的爪（含脚背高光与趾缝），坐姿不受影响
        if (pawStyle > 0.5f && !isDazed(skin)) {
            drawPawFootDetail(g, end.x, end.y, pawR * 1.30f, skin, shadeK);
        }

        const auto& hiEdge = outlineOnLeft ? leftEdge : rightEdge;
        int startIdx = 2;
        int endIdx = (int)((hiEdge.size() - 1) * 0.68f);
        if (endIdx > startIdx && !isClassicBlack(skin)) {
            Color sc = skin.colorpoint()
                ? withAlpha(lineCol, (BYTE)(outlineAlpha * 199))
                : creaseWith(pal.crease, (BYTE)(outlineAlpha * 229));
            Pen hp(sc, 1.35f);
            hp.SetStartCap(LineCapRound); hp.SetEndCap(LineCapRound); hp.SetLineJoin(LineJoinRound);
            g.DrawLines(&hp, hiEdge.data() + startIdx, endIdx - startIdx + 1);
        }
    }

    // MARK: - Floating Mechanical Keycaps

    static void drawFloatingKeycaps(Gdiplus::Graphics& g, const CatPhysics& physics) {
        using namespace Gdiplus;
        static FontFamily ff(L"Segoe UI");
        static Font fSingle(&ff, 11.5f, FontStyleBold, UnitPixel);
        static Font fSmall(&ff, 9.2f, FontStyleBold, UnitPixel);
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        sf.SetLineAlignment(StringAlignmentCenter);

        for (const auto& b : physics.floatingKeycaps) {
            float prog = b.age / b.lifetime;
            float popScale = 1.0f;
            if (b.age < 0.09f) {
                popScale = 0.72f + 0.38f * std::sin((b.age / 0.09f) * 3.14159f * 0.65f);
            } else if (b.age < 0.18f) {
                popScale = 1.10f - 0.10f * ((b.age - 0.09f) / 0.09f);
            }

            float alphaF = prog < 0.62f ? 1.0f : std::max(0.0f, 1.0f - (prog - 0.62f) / 0.38f);
            BYTE a = (BYTE)(alphaF * 255.0f);
            if (a < 4) continue;

            // 宽度：单键窄、组合键宽（按字符数估算，避免每帧 MeasureString）
            size_t len = b.label.size();
            bool hasWide = !b.label.empty() && b.label[0] > 0x7F;
            float w;
            if (len <= 1) w = 24.0f;
            else if (len == 2) w = hasWide ? 36.0f : 32.0f;
            else w = (b.kind >= 6) ? std::clamp(30.0f + 12.0f * (float)len, 70.0f, 190.0f)
                                       : std::clamp(20.0f + 7.0f * (float)len, 40.0f, 86.0f);
            float h = 22.0f;
            float radius = 7.0f;

            // 键帽配色（0 键盘 / 1 左键 / 2 右键 / 3 中键 / 4 滚轮）
            BYTE faceR = 249, faceG = 248, faceB = 243;
            BYTE strokeR = 41, strokeG = 41, strokeB = 46;
            BYTE textR = 31, textG = 31, textB = 36;
            switch (b.kind) {
                case 1: faceR = 233; faceG = 246; faceB = 255; strokeR = 43; strokeG = 127; strokeB = 184; textR = 14; textG = 58; textB = 87; break;
                case 2: faceR = 255; faceG = 236; faceB = 236; strokeR = 184; strokeG = 61; strokeB = 61; textR = 90; textG = 22; textB = 22; break;
                case 3: faceR = 255; faceG = 246; faceB = 226; strokeR = 184; strokeG = 134; strokeB = 43; textR = 90; textG = 62; textB = 16; break;
                case 4: faceR = 234; faceG = 247; faceB = 242; strokeR = 46; strokeG = 158; strokeB = 126; textR = 14; textG = 74; textB = 56; break;
                case 6: faceR = 255; faceG = 244; faceB = 230; strokeR = 196; strokeG = 120; strokeB = 48; textR = 92; textG = 52; textB = 12; break;
                case 7: faceR = 232; faceG = 244; faceB = 255; strokeR = 60; strokeG = 120; strokeB = 196; textR = 14; textG = 44; textB = 92; break;
                case 8: faceR = 240; faceG = 240; faceB = 252; strokeR = 110; strokeG = 100; strokeB = 190; textR = 40; textG = 32; textB = 92; break;
                case 9: faceR = 255; faceG = 240; faceB = 240; strokeR = 190; strokeG = 80; strokeB = 80; textR = 92; textG = 24; textB = 24; break;
                default: break;
            }

            GraphicsState st = g.Save();
            g.TranslateTransform(b.position.x, b.position.y);
            g.RotateTransform(b.rotation * RadToDeg);
            g.ScaleTransform(popScale, popScale);

            // 按下位移：出生 0.10s 内从下方 1.6px 弹起
            float press = b.age < 0.10f ? (1.0f - b.age / 0.10f) * 1.6f : 0.0f;
            g.TranslateTransform(0.0f, press);

            // 软投影（两层，越大越淡）
            GraphicsPath shadowFar;
            addRoundedRect(shadowFar, -w * 0.5f - 0.8f, -h * 0.5f + 3.4f, w + 1.6f, h, radius + 0.8f);
            SolidBrush shFar(Color((BYTE)(a * 0.16f), 0, 0, 0));
            g.FillPath(&shFar, &shadowFar);
            GraphicsPath shadowNear;
            addRoundedRect(shadowNear, -w * 0.5f - 0.3f, -h * 0.5f + 1.8f, w + 0.6f, h, radius);
            SolidBrush shNear(Color((BYTE)(a * 0.26f), 0, 0, 0));
            g.FillPath(&shNear, &shadowNear);

            GraphicsPath facePath;
            addRoundedRect(facePath, -w * 0.5f, -h * 0.5f, w, h, radius);
            SolidBrush faceBrush(Color(a, faceR, faceG, faceB));
            Pen facePen(Color(a, strokeR, strokeG, strokeB), 1.2f);
            g.FillPath(&faceBrush, &facePath);
            g.DrawPath(&facePen, &facePath);

            // 顶部高光，让键帽有体积
            GraphicsPath gloss;
            addRoundedRect(gloss, -w * 0.5f + 1.6f, -h * 0.5f + 1.0f, w - 3.2f, h * 0.42f, radius * 0.6f);
            SolidBrush glossBrush(Color((BYTE)(a * 0.35f), 255, 255, 255));
            g.FillPath(&glossBrush, &gloss);

            Font& font = (len <= 1) ? fSingle : fSmall;
            static Font fRemind(&ff, 10.5f, FontStyleBold, UnitPixel);
            SolidBrush txtBrush(Color(a, textR, textG, textB));
            g.DrawString(b.label.c_str(), -1, &font, RectF(-w * 0.5f, -h * 0.5f + 0.6f, w, h), &sf, &txtBrush);

            g.Restore(st);
        }
    }

    // MARK: - 对话气泡（dsh-pet 的 bubble-hold 语义原生重写：停留时长按字数、末段淡出、排队不叠字）

    /// 单字符宽度估算：CJK/全角按 1em，ASCII 按 0.55em 左右（用于断行与卡片定宽）
    static float bubbleCharW(wchar_t c, float fs) {
        if (c >= 0x2E80) return fs * 1.02f;
        if (c == L' ')   return fs * 0.30f;
        if (c >= L'A' && c <= L'Z') return fs * 0.63f;
        return fs * 0.52f;
    }

    /// 画所有对话气泡：圆角卡片 + 底部尖角 + 自动断行；淡入 0.22s、末段淡出、同锚点向上错开
    static void drawPetBubbles(Gdiplus::Graphics& g, const CatPhysics& physics, const CatSettings& settings) {
        using namespace Gdiplus;
        if (physics.bubbles.empty()) return;
        // 设置面板「气泡样式」：0 卡片 1 极简（只留字，无底色） 2 暗色
        const int bubbleStyleMode = (settings.bubbleStyleMode < 0) ? 0 : (settings.bubbleStyleMode > 2 ? 2 : settings.bubbleStyleMode);
        const bool bubbleMinimal = (bubbleStyleMode == 1);
        const bool bubbleDark    = (bubbleStyleMode == 2);

        static FontFamily* ffB = nullptr;
        if (!ffB) {
            FontFamily probe(L"Microsoft YaHei UI");
            ffB = new FontFamily(probe.IsAvailable() ? L"Microsoft YaHei UI" : L"Microsoft YaHei");
        }

        TextRenderingHint oldHint = g.GetTextRenderingHint();
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);

        StringFormat sf;
        sf.SetAlignment(StringAlignmentNear);
        sf.SetLineAlignment(StringAlignmentCenter);
        sf.SetFormatFlags(StringFormatFlagsNoWrap);

        // 同锚点堆叠：(anchorY, 已占用高度)
        std::vector<std::pair<float, float>> stack;

        // 同一锚点区域只让最新一条带尖角，避免叠放时出现双尖角
        const size_t nBub = physics.bubbles.size();
        std::vector<bool> drawTail(nBub, true);
        for (size_t i = 0; i < nBub; ++i) {
            for (size_t j = i + 1; j < nBub; ++j) {
                if (std::fabs(physics.bubbles[j].anchor.y - physics.bubbles[i].anchor.y) < 8.0f) {
                    drawTail[i] = false;
                    break;
                }
            }
        }

        for (size_t bubIdx = 0; bubIdx < nBub; ++bubIdx) {
            const auto& b = physics.bubbles[bubIdx];
            if (b.lifetime <= 0.001f || b.age >= b.lifetime) continue;

            // 淡入 0.22s；末段淡出（占 22%，最短 0.40s / 最长 1.00s）
            float aIn = std::min(1.0f, b.age / 0.22f);
            float fadeSpan = std::max(0.40f, std::min(1.00f, b.lifetime * 0.22f));
            float aOut = 1.0f;
            if (b.age > b.lifetime - fadeSpan) aOut = std::max(0.0f, (b.lifetime - b.age) / fadeSpan);
            float alpha = std::min(aIn, aOut);
            BYTE a = (BYTE)(alpha * 255.0f);
            if (a < 4) continue;

            const float fs = b.fontSize;
            const float lineH = fs * 1.62f;
            const float padX = fs * 0.74f;
            const float padY = fs * 0.50f;
            const float radius = fs * 0.78f;

            // 断行：最多 4 行，超出以省略号收尾
            std::vector<std::wstring> lines;
            std::wstring cur;
            float curW = 0.0f;
            bool overflow = false;
            for (size_t i = 0; i < b.text.size(); ++i) {
                wchar_t c = b.text[i];
                float cw = bubbleCharW(c, fs);
                if (curW + cw > b.maxWidth && !cur.empty()) {
                    lines.push_back(cur);
                    cur.clear();
                    curW = 0.0f;
                    if (lines.size() == 4) { overflow = true; break; }
                }
                cur.push_back(c);
                curW += cw;
            }
            if (!overflow && !cur.empty()) lines.push_back(cur);
            if (lines.empty()) continue;
            if (overflow && lines.back().size() > 1) {
                std::wstring& last = lines.back();
                last.resize(last.size() - 1);
                last += L"…";
            }

            float textW = 0.0f;
            for (const auto& ln : lines) {
                float wsum = 0.0f;
                for (size_t i = 0; i < ln.size(); ++i) wsum += bubbleCharW(ln[i], fs);
                if (wsum > textW) textW = wsum;
            }
            textW += 2.0f;

            bool hasDot = (b.style >= 2) && b.stateKind >= 0;
            float dotW = hasDot ? fs * 0.92f : 0.0f;
            float bw = textW + padX * 2.0f + dotW;
            float bh = lineH * (float)lines.size() + padY * 2.0f;

            // 同锚点向上错开，避免多条气泡糊在一起
            float stackOff = 0.0f;
            for (size_t i = 0; i < stack.size(); ++i) {
                if (std::fabs(stack[i].first - b.anchor.y) < 8.0f) {
                    stackOff += stack[i].second + fs * 0.45f;
                    stack[i].second += bh + fs * 0.45f;
                }
            }
            bool stacked = stackOff > 0.0f;
            if (!stacked) stack.push_back(std::make_pair(b.anchor.y, bh + fs * 0.45f));

            float tailH = fs * 0.54f;
            float cx = std::clamp(b.anchor.x, 10.0f + bw * 0.5f, CatPhysics::CanvasWidth - 10.0f - bw * 0.5f);
            float bottom = b.anchor.y - tailH - stackOff;
            float left = cx - bw * 0.5f;
            float top = bottom - bh;
            if (top < 4.0f) { top = 4.0f; }

            // 配色
            BYTE bgR = 255, bgG = 255, bgB = 255, txR = 43, txG = 43, txB = 43;
            float bgA = 0.94f;
            if (b.style == 1) { bgA = 0.87f; txR = 74; txG = 74; txB = 74; }
            else if (b.style == 3) { bgR = 255; bgG = 247; bgB = 244; txR = 150; txG = 52; txB = 38; bgA = 0.96f; }
            else if (b.style == 2) { bgR = 253; bgG = 253; bgB = 251; txR = 40; txG = 40; txB = 44; }
            if (bubbleDark) {
                bgR = 32; bgG = 34; bgB = 40; bgA = 0.92f;
                txR = 236; txG = 237; txB = 242;
                if (b.style == 3) { txR = 255; txG = 182; txB = 168; }   // 警报色在暗底上提亮
            }
            if (bubbleMinimal) {   // 极简：不要底色，只留字
                txR = 38; txG = 38; txB = 42;
                if (b.style == 3) { txR = 176; txG = 52; txB = 38; }
            }

            SolidBrush tailBrush(Color((BYTE)(a * bgA), bgR, bgG, bgB));
            if (!bubbleMinimal) {
                // 软投影两层
                GraphicsPath shFar;
                addRoundedRect(shFar, left - 0.8f, top + 3.4f, bw + 1.6f, bh, radius + 0.8f);
                SolidBrush shFarBrush(Color((BYTE)(a * (bubbleDark ? 0.26f : 0.14f)), 0, 0, 0));
                g.FillPath(&shFarBrush, &shFar);
                GraphicsPath shNear;
                addRoundedRect(shNear, left - 0.3f, top + 1.8f, bw + 0.6f, bh, radius);
                SolidBrush shNearBrush(Color((BYTE)(a * (bubbleDark ? 0.34f : 0.22f)), 0, 0, 0));
                g.FillPath(&shNearBrush, &shNear);

                // 底部尖角（先画，随后卡片盖住根部，避免接缝）
                if (drawTail[bubIdx]) {
                    GraphicsPath tail;
                    PointF tp[3] = {
                        PointF(cx - fs * 0.52f, top + bh - 1.2f),
                        PointF(cx + fs * 0.52f, top + bh - 1.2f),
                        PointF(cx,                top + bh + tailH)
                    };
                    tail.AddPolygon(tp, 3);
                    g.FillPath(&tailBrush, &tail);
                }

                // 卡片主体
                GraphicsPath card;
                addRoundedRect(card, left, top, bw, bh, radius);
                g.FillPath(&tailBrush, &card);
                Pen cardPen(bubbleDark ? Color((BYTE)(a * 0.34f), 88, 94, 108)
                                       : Color((BYTE)(a * 0.30f), 104, 98, 88), 1.2f);
                g.DrawPath(&cardPen, &card);
            } else {
                // 极简样式：字直接压桌面，给一层很淡的白色光晕保证深色壁纸上也能看清
                GraphicsPath halo;
                addRoundedRect(halo, left + padX * 0.7f, top + padY * 0.8f, bw - padX * 1.4f, bh - padY * 1.6f, radius * 0.6f);
                SolidBrush haloBrush(Color((BYTE)(a * 0.35f), 255, 255, 255));
                g.FillPath(&haloBrush, &halo);
            }

            // 左侧状态点
            if (hasDot) {
                BYTE dr = 74, dg = 144, db = 226;
                if (b.stateKind == 1) { dr = 232; dg = 163; db = 61; }
                else if (b.stateKind == 2) { dr = 70; dg = 169; db = 122; }
                else if (b.stateKind == 3) { dr = 217; dg = 79; db = 61; }
                SolidBrush dot(Color(a, dr, dg, db));
                float r = fs * 0.24f;
                g.FillEllipse(&dot, left + padX * 0.72f, top + bh * 0.5f - r, r * 2.0f, r * 2.0f);
            }

            // 文本
            Font font(ffB, fs, (b.style == 1) ? FontStyleRegular : FontStyleRegular, UnitPixel);
            SolidBrush txt(Color(a, txR, txG, txB));
            for (size_t i = 0; i < lines.size(); ++i) {
                // 留一点横向余量：估算字宽略小于真实排版，否则行尾字会被裁掉
                RectF rc(left + padX + dotW, top + padY + lineH * (float)i, textW + fs * 0.6f, lineH);
                g.DrawString(lines[i].c_str(), -1, &font, rc, &sf, &txt);
            }
        }

        g.SetTextRenderingHint(oldHint);
    }

    // MARK: - Petting Sparkles & Sleep Z

    /// 淡出的爪印（恶作剧 / 走动留痕）
    static void drawPawPrints(Gdiplus::Graphics& g, const CatPhysics& physics) {
        using namespace Gdiplus;
        for (const auto& p : physics.pawPrints) {
            float t = std::clamp(p.age / 6.0f, 0.0f, 1.0f);
            BYTE a = (BYTE)((1.0f - t) * 110.0f);
            if (a < 6) continue;
            GraphicsState st = g.Save();
            g.TranslateTransform(p.pos.x, p.pos.y);
            g.RotateTransform(p.rot * 12.0f);
            SolidBrush pad(Color(a, 26, 24, 28));
            g.FillEllipse(&pad, -4.5f, -2.0f, 9.0f, 7.0f);
            g.FillEllipse(&pad, -6.5f, -7.0f, 3.6f, 3.6f);
            g.FillEllipse(&pad, -1.8f, -8.4f, 3.6f, 3.6f);
            g.FillEllipse(&pad, 3.0f, -7.0f, 3.6f, 3.6f);
            g.Restore(st);
        }
    }

    static void drawSparkles(Gdiplus::Graphics& g, const CatPhysics& physics, EyeColorTheme eyeTheme) {
        using namespace Gdiplus;
        Color baseCol = eyePrimary(eyeTheme);
        FontFamily ff(L"Segoe UI");

        for (const auto& sp : physics.sparkles) {
            float p = std::min(1.0f, sp.age / sp.lifetime);
            BYTE a = (BYTE)(std::sin(p * 3.14159f) * 215.0f);
            if (a < 4) continue;

            Color c(a, baseCol.GetR(), baseCol.GetG(), baseCol.GetB());
            if (sp.isSleepZ) {
                Font f(&ff, 11.0f + p * 3.0f, FontStyleBold, UnitPixel);
                SolidBrush sb(c);
                g.DrawString(L"z", -1, &f, PointF(sp.position.x, sp.position.y), &sb);
            } else {
                float r = 3.5f + p * 1.5f;
                GraphicsState st = g.Save();
                g.TranslateTransform(sp.position.x, sp.position.y);
                GraphicsPath star;
                addQuadBezier(star, {0, -r}, {0.8f, -0.8f}, {r, 0});
                addQuadBezier(star, {r, 0}, {0.8f, 0.8f}, {0, r});
                addQuadBezier(star, {0, r}, {-0.8f, 0.8f}, {-r, 0});
                addQuadBezier(star, {-r, 0}, {-0.8f, -0.8f}, {0, -r});
                star.CloseFigure();
                SolidBrush sb(c);
                g.FillPath(&sb, &star);
                g.Restore(st);
            }
        }
    }

    // ==== 从上游 v1.4.3 移植的悬空姿态辅助函数 ====
    static bool isClassicBlackRim(const SkinSpec& skin) {
        return skin.id == "builtin:0" || (!skin.colorpoint() && !skin.palette.outline.set && !skin.idleLegsTinted && skin.marks.empty() && skin.regions.empty() && skin.palette.body.luminance() < 0.12);
    }

    static float lerpF(float a, float b, float t) {
        return a + (b - a) * t;
    }

    static Pt lerpPt(Pt a, Pt b, float t) {
        return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
    }

    static void setRound(Gdiplus::Pen& p) {
        p.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        p.SetLineJoin(Gdiplus::LineJoinRound);
    }

    static bool& whiteOutlineEnabled() {
        static thread_local bool enabled = true;
        return enabled;
    }

    static float smoothstepf(float a, float b, float x) {
        if (b <= a) return x < a ? 0.0f : 1.0f;
        float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

static void fillClampedLinearGradient(
        Gdiplus::Graphics& g,
        const Gdiplus::GraphicsPath* path,
        const Gdiplus::RectF* rect,
        Gdiplus::PointF p0,
        Gdiplus::PointF p1,
        const Gdiplus::Color* cols,
        const Gdiplus::REAL* locs,
        INT count
    ) {
        using namespace Gdiplus;
        if (count <= 0) return;
        float dx = p1.X - p0.X;
        float dy = p1.Y - p0.Y;
        float span = std::hypot(dx, dy);
        if (span < 1.0f || count == 1) {
            SolidBrush sb(cols[count - 1]);
            if (path) g.FillPath(&sb, path);
            else if (rect && rect->Width > 0.0f && rect->Height > 0.0f) g.FillRectangle(&sb, *rect);
            return;
        }
        float ux = dx / span, uy = dy / span;
        constexpr float pad = 1200.0f;
        float total = span + 2.0f * pad;
        PointF gStart(p0.X - ux * pad, p0.Y - uy * pad);
        PointF gEnd(p1.X + ux * pad, p1.Y + uy * pad);

        std::vector<Color> extCols((size_t)count + 2);
        std::vector<REAL> extPos((size_t)count + 2);
        extCols[0] = cols[0];
        extPos[0] = 0.0f;
        for (INT i = 0; i < count; ++i) {
            extCols[(size_t)i + 1] = cols[i];
            float lp = (pad + span * std::clamp((float)locs[i], 0.0f, 1.0f)) / total;
            extPos[(size_t)i + 1] = std::clamp(lp, extPos[(size_t)i], 1.0f);
        }
        extCols[(size_t)count + 1] = cols[count - 1];
        extPos[(size_t)count + 1] = 1.0f;

        LinearGradientBrush brush(gStart, gEnd, extCols.front(), extCols.back());
        brush.SetWrapMode(WrapModeTileFlipXY);
        brush.SetInterpolationColors(extCols.data(), extPos.data(), count + 2);
        if (path) g.FillPath(&brush, path);
        else if (rect && rect->Width > 0.0f && rect->Height > 0.0f) g.FillRectangle(&brush, *rect);
    }

static bool isMilkMark(const SkinMark& mark) {
        return std::fabs(mark.color.r - 242.0 / 255.0) < 0.01 &&
               std::fabs(mark.color.g - 238.0 / 255.0) < 0.01 &&
               std::fabs(mark.color.b - 228.0 / 255.0) < 0.01;
    }


    static void drawNativeScruffDragCat(
        Gdiplus::Graphics& g,
        const CatPhysics& physics,
        const SkinSpec& skin,
        EyeColorTheme eyeTheme,
        float lift,
        float walkPhase = -1.0f
    ) {
        using namespace Gdiplus;
        float liftS = smoothstepf(0.0f, 1.0f, lift);
        // walkPhase >= 0：行走模式。完全复用本悬吊造型，仅用步态相位驱动四肢跨步
        bool walkMode = walkPhase >= 0.0f;
        float startle = 0.0f;
        if (walkMode) {
            startle = 0.0f;
        } else if (physics.isScruffDragging_) {
            if (physics.scruffHoldTime < 0.14f) {
                startle = 1.0f;
            } else {
                startle = std::max(0.0f, 1.0f - (physics.scruffHoldTime - 0.14f) / 0.08f);
            }
        } else {
            startle = (physics.scruffDropTimer > 0.01f) ? std::min(1.0f, physics.scruffDropTimer / 0.12f) : 1.0f;
        }
        // Lively 2D drag inertia: limbs & tail trail behind fast horizontal/vertical motion and rebound with soft overshoot!
        float swingH = std::clamp(physics.scruffSwing.value, -0.95f, 0.95f);
        float swingY = std::clamp(physics.scruffSwingY.value, -0.80f, 0.80f);
        float tailSwing = std::clamp(physics.scruffTailSwing.value, -1.25f, 1.25f);
        float idleSway = std::sin(physics.time * 4.2f) * 0.045f * (1.0f - startle);
        float limbSwing = walkMode ? (idleSway * 0.6f) : (swingH * (1.0f - startle * 0.32f) + idleSway);
        float upBillow = walkMode ? 0.0f : std::max(0.0f, -swingY);

        const SkinPalette& pal = skin.palette;
        const Build& bd = buildOf(skin);
        float hs = skin.shape.headScale;
        float bw = skin.shape.bodyWidth;
        bool isBlackRim = isClassicBlackRim(skin);
        Color limbInk = isBlackRim
            ? Color(87, 240, 240, 240)
            : (pal.outline.set ? col(pal.outline) : Color(71, 46, 38, 31));

        float baseShiftX = physics.bodyShiftX.value - swingH * 11.0f;
        float liftY = walkMode
            ? (std::sin(physics.time * 3.8f) * 1.1f)
            : (-liftS * 12.0f + swingY * 7.5f + std::sin(physics.time * 3.8f) * 2.0f * (1.0f - startle));
        // 行走模式比例定稿：躯干保持满体量（torsoK=1.00，不做垂直压缩），
        // 头部按 0.88 微缩并右移 10px、下压 8px 贴身，头身比与露腿段更接近真猫。
        const float torsoMidY = 148.0f;                  // 躯干压缩中轴 y
        const float torsoK   = walkMode ? 1.00f : 1.0f;  // 躯干垂直比例：1.00 = 原厚度
        const float headK    = walkMode ? 0.88f : 1.0f;  // 头部缩放
        const float headDX   = walkMode ? 10.0f : 0.0f;  // 头部水平偏移（正值向躯干）
        const float headDY   = walkMode ? 8.0f  : 0.0f;  // 头部垂直偏移（正值下压）
        auto bY = [&](float y) { return torsoMidY + (y - torsoMidY) * torsoK; };

        Pt headCenter = { 112.0f + baseShiftX + headDX, lerpF(140.0f, 160.0f, startle) + liftY + headDY };
        Pt backCenter = { 200.0f + baseShiftX, bY(lerpF(152.0f, 176.0f, startle)) + liftY };
        float cheekHalfW = bd.cheekHalfW * skin.shape.cheekFullness * hs * headK;
        float crownY = bd.crownBaseY * hs * headK;
        float cheekY = bd.cheekY * hs * headK;
        float chinY = 33.0f * hs * headK;

        auto rot = [](Pt pt, Pt pivot, float angle) -> Pt {
            float dx = pt.x - pivot.x, dy = pt.y - pivot.y;
            float c = std::cos(angle), s = std::sin(angle);
            return { pivot.x + dx * c - dy * s, pivot.y + dx * s + dy * c };
        };

        // 1. Smooth, plush dangling cat body: continuous gentle convex arch from upper nape to rump (no concave neck dent, BOTH ears clear!)
        Pt neckNape   = { headCenter.x + cheekHalfW * 0.36f, headCenter.y - 18.0f * hs * headK };
        Pt scruffPeak = { 184.0f + baseShiftX, bY(lerpF(108.0f, 134.0f, startle)) + liftY };
        Pt rumpRight  = { 270.0f + baseShiftX + (bw - 1.0f) * 10.0f, bY(lerpF(154.0f, 186.0f, startle)) + liftY };
        Pt bellyRight = { 242.0f + baseShiftX, bY(lerpF(188.0f, 212.0f, startle)) + liftY };
        Pt bellyLeft  = { 124.0f + baseShiftX, bY(lerpF(186.0f, 206.0f, startle)) + liftY };
        Pt chestLeft  = { 100.0f + baseShiftX, bY(lerpF(166.0f, 188.0f, startle)) + liftY };
        Pt neckFront  = { headCenter.x - cheekHalfW * 0.56f, headCenter.y + 10.0f * hs * headK };
        GraphicsPath backPath;
        {
            PointF p0(neckNape.x, neckNape.y);
            PointF p1(scruffPeak.x, scruffPeak.y);
            PointF p2(rumpRight.x, rumpRight.y);
            PointF p3(bellyRight.x, bellyRight.y);
            PointF p4(bellyLeft.x, bellyLeft.y);
            PointF p5(chestLeft.x, chestLeft.y);
            PointF p6(neckFront.x, neckFront.y);
            backPath.AddBezier(p0, PointF(headCenter.x + cheekHalfW * 0.86f, bY(lerpF(116.0f, 140.0f, startle)) + liftY), PointF(scruffPeak.x - 22.0f, scruffPeak.y - 1.0f), p1);
            backPath.AddBezier(p1, PointF(scruffPeak.x + 42.0f, scruffPeak.y + 2.0f), PointF(rumpRight.x + 2.0f, bY(lerpF(118.0f, 152.0f, startle)) + liftY), p2);
            backPath.AddBezier(p2, PointF(rumpRight.x - 2.0f, bY(lerpF(178.0f, 208.0f, startle)) + liftY), PointF(bellyRight.x + 22.0f, bellyRight.y), p3);
            backPath.AddBezier(p3, PointF(208.0f + baseShiftX, bY(lerpF(184.0f, 208.0f, startle)) + liftY), PointF(162.0f + baseShiftX, bY(lerpF(184.0f, 208.0f, startle)) + liftY), p4);
            backPath.AddBezier(p4, PointF(108.0f + baseShiftX, bY(lerpF(182.0f, 204.0f, startle)) + liftY), PointF(98.0f + baseShiftX, bY(lerpF(176.0f, 198.0f, startle)) + liftY), p5);
            backPath.AddBezier(p5, PointF(100.0f + baseShiftX, bY(lerpF(156.0f, 178.0f, startle)) + liftY), PointF(neckFront.x - 2.0f, neckFront.y + 10.0f), p6);
            backPath.CloseFigure();
        }

        // 2. Expressive drooping/whipping tail embedded firmly inside rump, trailing & billowing with 2D drag velocity!
        Pt tailPivot = { rumpRight.x - 10.0f, bY(lerpF(152.0f, 182.0f, startle)) + liftY };
        float tailLen = 84.0f * skin.shape.tailLength * (1.0f + swingY * 0.15f);
        float tailW = std::max(8.5f, bd.tailWidth * skin.shape.tailThickness * 1.12f);
        float rawTailAng = (tailSwing * (1.0f - startle * 0.25f) + idleSway * 1.4f) * 0.88f;
        float tailAng = std::clamp(rawTailAng, -1.12f, 0.56f);
        Pt tailRoot = tailPivot;
        Pt baseC1 = { tailPivot.x + 20.0f + upBillow * 10.0f, tailPivot.y + tailLen * 0.22f - upBillow * 12.0f };
        Pt baseC2 = { tailPivot.x + 23.0f + upBillow * 22.0f, tailPivot.y + tailLen * 0.66f - upBillow * 34.0f };
        Pt baseTip = { tailPivot.x + 16.0f + upBillow * 26.0f, tailPivot.y + tailLen - upBillow * 52.0f };
        Pt tailC1 = rot(baseC1, tailPivot, tailAng * 0.45f);
        Pt tailC2 = rot(baseC2, tailPivot, tailAng * 0.90f);
        Pt tailTip = rot(baseTip, tailPivot, tailAng * 1.24f);
        GraphicsPath tailCurvePath;
        tailCurvePath.AddBezier(PointF(tailRoot.x, tailRoot.y), PointF(tailC1.x, tailC1.y), PointF(tailC2.x, tailC2.y), PointF(tailTip.x, tailTip.y));

        // 3. Four deeply anchored, curved chubby paws that NEVER detach and trail fluidly with drag direction!
        struct DragLimb {
            Pt root, tip;
            float startW, endW, bendX;
            bool isBehindBody;
        };
        auto makeLimb = [&](Pt rootA, Pt tipA, Pt rootB, Pt tipB, float w0, float w1, float bendX, float swingScale, float splayDir, bool isBehindBody = false, float gaitOffset = 0.0f, float gaitAmp = 1.0f) -> DragLimb {
            Pt r = lerpPt(rootA, rootB, startle);
            Pt baseTip = lerpPt(tipA, tipB, startle);
            float lenFactor = 1.0f + swingY * 0.17f;
            Pt stretched = {
                r.x + (baseTip.x - r.x) * lenFactor,
                r.y + (baseTip.y - r.y) * lenFactor - upBillow * 7.0f
            };
            float ang = limbSwing * swingScale + upBillow * 0.24f * splayDir;
            float bendDrive = limbSwing;
            if (walkMode) {
                // 行走：对角小跑相位前后摆腿，抬脚时回收腿部形成真实跨步而非滑行
                float phase = std::sin(walkPhase + gaitOffset);
                float lift = std::max(0.0f, phase);
                float shrink = 1.0f - lift * 0.09f * gaitAmp;
                ang += phase * 0.34f * gaitAmp;
                stretched = { r.x + (stretched.x - r.x) * shrink, r.y + (stretched.y - r.y) * shrink };
                bendDrive = phase * 0.6f * gaitAmp;
            }
            Pt t = rot(stretched, r, ang);
            float dynBendX = bendX + bendDrive * 14.0f * swingScale;
            return { r, t, w0, w1, dynBendX, isBehindBody };
        };
        DragLimb backLeftLimb = makeLimb(
            { 220.0f + baseShiftX, bY(174.0f) + liftY }, { 216.0f + baseShiftX, 218.0f + liftY },
            { 204.0f + baseShiftX, bY(194.0f) + liftY }, { 196.0f + baseShiftX, 222.0f + liftY },
            15.5f, 12.5f, -2.0f, 0.66f, -0.25f, true, 3.14159265f, 0.95f
        );
        DragLimb backRightLimb = makeLimb(
            { 248.0f + baseShiftX, bY(166.0f) + liftY }, { 247.0f + baseShiftX, 224.0f + liftY },
            { 252.0f + baseShiftX, bY(188.0f) + liftY }, { 262.0f + baseShiftX, 226.0f + liftY },
            20.5f, 15.5f, 4.0f, 0.78f, 1.0f, false, 0.0f, 1.0f
        );
        DragLimb frontLeftLimb = makeLimb(
            { 112.0f + baseShiftX, bY(168.0f) + liftY }, { 105.0f + baseShiftX, 226.0f + liftY },
            { 112.0f + baseShiftX, bY(188.0f) + liftY }, { 98.0f + baseShiftX, 224.0f + liftY },
            19.5f, 15.0f, -3.5f, 0.72f, -1.0f, false, 0.0f, 1.05f
        );
        DragLimb frontRightLimb = makeLimb(
            { 144.0f + baseShiftX, bY(170.0f) + liftY }, { 142.0f + baseShiftX, 228.0f + liftY },
            { 150.0f + baseShiftX, bY(190.0f) + liftY }, { 162.0f + baseShiftX, 226.0f + liftY },
            20.0f, 15.5f, 3.0f, 0.76f, 0.35f, false, 3.14159265f, 1.05f
        );

        auto buildLimbPaths = [](const DragLimb& limb, GraphicsPath& closed, GraphicsPath& rim, GraphicsPath& ink) {
            float dx = limb.tip.x - limb.root.x, dy = limb.tip.y - limb.root.y;
            float len = std::max(1.0f, std::hypot(dx, dy));
            float ux = dx / len, uy = dy / len;
            float nx = -uy, ny = ux;
            float r0 = limb.startW * 0.5f, r1 = limb.endW * 0.5f;
            Pt p0L = { limb.root.x + nx * r0, limb.root.y + ny * r0 };
            Pt p0R = { limb.root.x - nx * r0, limb.root.y - ny * r0 };
            Pt p1L = { limb.tip.x + nx * r1, limb.tip.y + ny * r1 };
            Pt p1R = { limb.tip.x - nx * r1, limb.tip.y - ny * r1 };
            Pt midL = { (p0L.x + p1L.x) * 0.5f + limb.bendX * 0.5f + nx * 1.4f, (p0L.y + p1L.y) * 0.5f + ny * 1.4f };
            Pt midR = { (p0R.x + p1R.x) * 0.5f + limb.bendX * 0.5f - nx * 1.4f, (p0R.y + p1R.y) * 0.5f - ny * 1.4f };
            PointF pawC1(p1L.x + ux * r1 * 1.25f, p1L.y + uy * r1 * 1.25f);
            PointF pawC2(p1R.x + ux * r1 * 1.25f, p1R.y + uy * r1 * 1.25f);
            auto addRim = [&](GraphicsPath& gp) {
                addQuadBezier(gp, p0L, midL, p1L);
                gp.AddBezier(PointF(p1L.x, p1L.y), pawC1, pawC2, PointF(p1R.x, p1R.y));
                addQuadBezier(gp, p1R, midR, p0R);
            };
            addRim(rim);
            addRim(closed);
            closed.AddBezier(PointF(p0R.x, p0R.y),
                             PointF(p0R.x - ux * r0 * 0.85f, p0R.y - uy * r0 * 0.85f),
                             PointF(p0L.x - ux * r0 * 0.85f, p0L.y - uy * r0 * 0.85f),
                             PointF(p0L.x, p0L.y));
            closed.CloseFigure();

            constexpr float t0 = 0.26f;
            constexpr float omt = 1.0f - t0;
            Pt s0L = { omt * omt * p0L.x + 2.0f * omt * t0 * midL.x + t0 * t0 * p1L.x,
                       omt * omt * p0L.y + 2.0f * omt * t0 * midL.y + t0 * t0 * p1L.y };
            Pt scL = { omt * midL.x + t0 * p1L.x, omt * midL.y + t0 * p1L.y };
            Pt s0R = { omt * omt * p0R.x + 2.0f * omt * t0 * midR.x + t0 * t0 * p1R.x,
                       omt * omt * p0R.y + 2.0f * omt * t0 * midR.y + t0 * t0 * p1R.y };
            Pt scR = { omt * midR.x + t0 * p1R.x, omt * midR.y + t0 * p1R.y };
            addQuadBezier(ink, s0L, scL, p1L);
            ink.AddBezier(PointF(p1L.x, p1L.y), pawC1, pawC2, PointF(p1R.x, p1R.y));
            addQuadBezier(ink, p1R, scR, s0R);
        };

        // 4. Native KuroCat Head Path
        GraphicsPath headPath;
        {
            PointF top(headCenter.x, headCenter.y + crownY);
            PointF right(headCenter.x + cheekHalfW, headCenter.y + cheekY);
            PointF bot(headCenter.x, headCenter.y + chinY);
            PointF left(headCenter.x - cheekHalfW, headCenter.y + cheekY);
            headPath.AddBezier(top,   PointF(headCenter.x + bd.crownCtrlW * hs, headCenter.y + crownY), PointF(headCenter.x + cheekHalfW + 1.5f * hs, headCenter.y + bd.cheekCtrlTopY * hs), right);
            headPath.AddBezier(right, PointF(headCenter.x + cheekHalfW * 0.96f, headCenter.y + chinY * 0.86f), PointF(headCenter.x + cheekHalfW * 0.56f, headCenter.y + chinY), bot);
            headPath.AddBezier(bot,   PointF(headCenter.x - cheekHalfW * 0.56f, headCenter.y + chinY), PointF(headCenter.x - cheekHalfW * 0.96f, headCenter.y + chinY * 0.86f), left);
            headPath.AddBezier(left,  PointF(headCenter.x - cheekHalfW - 1.5f * hs, headCenter.y + bd.cheekCtrlTopY * hs), PointF(headCenter.x - bd.crownCtrlW * hs, headCenter.y + crownY), top);
            headPath.CloseFigure();
        }

        drawWithLayerAlpha(g, smoothstepf(0.0f, 0.22f, lift), [&](Graphics& lg) {
            GraphicsState pState = lg.Save();
            float bodyPendulum = std::clamp(swingH * 0.14f, -0.14f, 0.14f);
            if (std::fabs(bodyPendulum) > 0.001f) {
                lg.TranslateTransform(scruffPeak.x, scruffPeak.y);
                lg.RotateTransform(bodyPendulum * RadToDeg);
                lg.TranslateTransform(-scruffPeak.x, -scruffPeak.y);
            }

            auto colorDist3 = [](const SkinColor& a, const SkinColor& b) -> float {
                return std::fabs(a.r - b.r) + std::fabs(a.g - b.g) + std::fabs(a.b - b.b);
            };
            bool isBicolorWhiteFront = !skin.colorpoint()
                && colorDist3(pal.body, pal.earOuter) > 0.14f
                && colorDist3(pal.earOuter, pal.tail) < 0.05f
                && (!pal.belly.set || colorDist3(pal.body, pal.belly) < 0.04f);
            const SkinColor& dorsalColor = isBicolorWhiteFront ? pal.earOuter : pal.body;
            bool hasVentralBelly = isBicolorWhiteFront || (pal.belly.set && !pal.belly.sameAs(pal.body));
            const SkinColor& ventralBelly = isBicolorWhiteFront ? pal.body : pal.belly;

            auto drawDragLimb = [&](const DragLimb& limb) {
                GraphicsPath fillP, rimP, inkP;
                buildLimbPaths(limb, fillP, rimP, inkP);
                if (skin.colorpoint()) {
                    const SkinColor& midC = pal.pointsMid.set ? pal.pointsMid : pal.legs;
                    Color cols[4] = { col(pal.body), col(pal.body), col(midC), col(pal.paws) };
                    REAL locs[4] = { 0.0f, 0.22f, 0.54f, 0.88f };
                    fillClampedLinearGradient(lg, &fillP, nullptr, PointF(limb.root.x, limb.root.y), PointF(limb.tip.x, limb.tip.y), cols, locs, 4);
                } else if (!limb.isBehindBody && !pal.legs.sameAs(dorsalColor)) {
                    Color shCol = col(dorsalColor);
                    Color cols[4] = { shCol, shCol, col(pal.legs), col(pal.paws) };
                    REAL locs[4] = { 0.0f, 0.12f, 0.38f, 0.80f };
                    fillClampedLinearGradient(lg, &fillP, nullptr, PointF(limb.root.x, limb.root.y), PointF(limb.tip.x, limb.tip.y), cols, locs, 4);
                } else {
                    Color cols[2] = { col(pal.legs), col(pal.paws) };
                    REAL locs[2] = { 0.22f, 0.72f };
                    fillClampedLinearGradient(lg, &fillP, nullptr, PointF(limb.root.x, limb.root.y), PointF(limb.tip.x, limb.tip.y), cols, locs, 2);
                }

                Pen limbPen(limbInk, isBlackRim ? 1.15f : 1.2f);
                setRound(limbPen);
                lg.DrawPath(&limbPen, &inkP);

                float dx = limb.tip.x - limb.root.x, dy = limb.tip.y - limb.root.y;
                float len = std::max(1.0f, std::hypot(dx, dy));
                float ux = dx / len, uy = dy / len;
                float nx = -uy, ny = ux;
                for (float side : { -1.0f, 1.0f }) {
                    float ax = limb.tip.x + nx * side * 2.5f + ux * 1.6f;
                    float ay = limb.tip.y + ny * side * 2.5f + uy * 1.6f;
                    float bx = limb.tip.x + nx * side * 2.5f + ux * (limb.endW * 0.44f);
                    float by = limb.tip.y + ny * side * 2.5f + uy * (limb.endW * 0.44f);
                    lg.DrawLine(&limbPen, ax, ay, bx, by);
                }
            };

            // Pass 0 (ALL skins): unified sticker-style outer white silhouette rim painted FIRST
            const DragLimb* limbs[4] = { &backLeftLimb, &backRightLimb, &frontLeftLimb, &frontRightLimb };
            if (whiteOutlineEnabled()) {
                float whiteRimW = BlackOutlineW * 2.0f + (pal.outline.set ? 2.0f : 0.0f);
                Pen tailRimPen(blackOutline(), tailW + whiteRimW);
                setRound(tailRimPen);
                lg.DrawPath(&tailRimPen, &tailCurvePath);

                Pen rimPen(blackOutline(), whiteRimW);
                setRound(rimPen);
                for (const DragLimb* l : limbs) {
                    GraphicsPath fp, rp, ip;
                    buildLimbPaths(*l, fp, rp, ip);
                    lg.DrawPath(&rimPen, &rp);
                }
                lg.DrawPath(&rimPen, &backPath);
                drawEarsLayer(lg, headCenter, physics, skin, true);
                lg.DrawPath(&rimPen, &headPath);
            }

            if (pal.outline.set) {
                Pen tailOutPen(col(pal.outline), tailW + 2.4f);
                setRound(tailOutPen);
                lg.DrawPath(&tailOutPen, &tailCurvePath);
                Pen outPen(col(pal.outline), 2.4f);
                setRound(outPen);
                for (const DragLimb* l : limbs) {
                    GraphicsPath fp, rp, ip;
                    buildLimbPaths(*l, fp, rp, ip);
                    lg.DrawPath(&outPen, &rp);
                }
                lg.DrawPath(&outPen, &backPath);
                lg.DrawPath(&outPen, &headPath);
            }

            // 1. Limp drooping tail (drawn behind rump, arched slightly right so it's 100% visible!)
            {
                Pen tailPen(col(pal.tail), tailW);
                setRound(tailPen);
                if (isTabby(skin)) {
                    tabby::drawTail(lg, tailPen, PointF(tailRoot.x, tailRoot.y), PointF(tailC1.x, tailC1.y), PointF(tailC2.x, tailC2.y), PointF(tailTip.x, tailTip.y));
                } else {
                    lg.DrawPath(&tailPen, &tailCurvePath);
                    if (pal.stripes.set && !isBlackRim && !skin.colorpoint()) {
                        auto evalTailPt = [&](float t) -> PointF {
                            float u = 1.0f - t;
                            return PointF(
                                u*u*u*tailRoot.x + 3*u*u*t*tailC1.x + 3*u*t*t*tailC2.x + t*t*t*tailTip.x,
                                u*u*u*tailRoot.y + 3*u*u*t*tailC1.y + 3*u*t*t*tailC2.y + t*t*t*tailTip.y
                            );
                        };
                        Pen ringPen(withAlpha(pal.stripes, 107), tailW * 0.88f);
                        ringPen.SetStartCap(LineCapFlat); ringPen.SetEndCap(LineCapFlat);
                        for (float t0 : { 0.24f, 0.50f, 0.74f }) {
                            lg.DrawLine(&ringPen, evalTailPt(t0), evalTailPt(t0 + 0.09f));
                        }
                    }
                    if (pal.tailTip.set) {
                        Pen tipPen(col(pal.tailTip), tailW * 0.92f);
                        setRound(tipPen);
                        Pt tStart = lerpPt(tailC2, tailTip, 0.35f);
                        lg.DrawLine(&tipPen, tStart.x, tStart.y, tailTip.x, tailTip.y);
                    }
                    if (!isBlackRim && !pal.outline.set) {
                        GraphicsPath strokedTail;
                        strokedTail.AddBezier(PointF(tailRoot.x, tailRoot.y), PointF(tailC1.x, tailC1.y), PointF(tailC2.x, tailC2.y), PointF(tailTip.x, tailTip.y));
                        strokedTail.Widen(&tailPen);
                        Pen subtlePen(Color(41, 0, 0, 0), 1.0f);
                        setRound(subtlePen);
                        lg.DrawPath(&subtlePen, &strokedTail);
                    }
                }
            }

            // 2. Back-left inner leg peeking under belly
            drawDragLimb(backLeftLimb);

            // 3. Arched scruff-lifted neck & back body dome with native coat shading, regions & marks
            {
                SolidBrush bb(col(dorsalColor));
                lg.FillPath(&bb, &backPath);
                GraphicsState bs = lg.Save();
                lg.SetClip(&backPath, CombineModeIntersect);
                if (isTabby(skin)) {
                    Color tCols[3] = { tabby::brown(), tabby::oat(), tabby::brown() };
                    REAL tLocs[3] = { 0.0f, 0.45f, 1.0f };
                    fillClampedLinearGradient(lg, &backPath, nullptr, PointF(backCenter.x, scruffPeak.y), PointF(backCenter.x, bellyRight.y), tCols, tLocs, 3);
                    Pen stripePen(tabby::dark(), 5.5f);
                    setRound(stripePen);
                    for (int i = 0; i < 3; ++i) {
                        float ox = (float)i * 22.0f;
                        lg.DrawBezier(&stripePen,
                                      PointF(scruffPeak.x - 10.0f + ox, scruffPeak.y + 4.0f + (float)i * 6.0f),
                                      PointF(scruffPeak.x - 2.0f + ox, scruffPeak.y + 24.0f + (float)i * 6.0f),
                                      PointF(scruffPeak.x - 8.0f + ox, scruffPeak.y + 42.0f + (float)i * 6.0f),
                                      PointF(scruffPeak.x - 16.0f + ox, scruffPeak.y + 58.0f + (float)i * 6.0f));
                    }
                } else if (pal.bodyShade.set && !isBicolorWhiteFront) {
                    Color cols[2] = { col(dorsalColor), col(pal.bodyShade) };
                    REAL locs[2] = { 0.15f, 1.0f };
                    fillClampedLinearGradient(lg, &backPath, nullptr, PointF(backCenter.x, scruffPeak.y), PointF(backCenter.x, bellyRight.y), cols, locs, 2);
                }
                auto dragBodyMap = [&](SkinPoint pt) -> PointF {
                    return PointF(backCenter.x + pt.x * bw * 1.15f, backCenter.y + (pt.y + 44.0f) * 0.68f);
                };
                auto isFrontBellyBib = [&](const SkinColor& c, float minX, float maxX, bool hasPts) -> bool {
                    if (!hasPts || !hasVentralBelly) return false;
                    if (colorDist3(c, ventralBelly) >= 0.18f) return false;
                    float span = maxX - minX;
                    return minX < -8.0f && maxX > 8.0f && std::fabs(minX + maxX) < span * 0.35f;
                };
                auto isRedundantDorsalPatch = [&](const SkinColor& c) -> bool {
                    return isBicolorWhiteFront && colorDist3(c, dorsalColor) < 0.16f;
                };
                for (const SkinRegion& region : skin.regions) {
                    if (region.space != SkinSpace::Body) continue;
                    float minX = 1e9f, maxX = -1e9f;
                    for (const auto& a : region.anchors) { minX = std::min(minX, a.x); maxX = std::max(maxX, a.x); }
                    if (isFrontBellyBib(region.fill, minX, maxX, !region.anchors.empty()) || isRedundantDorsalPatch(region.fill)) continue;
                    drawRegion(lg, region, dragBodyMap);
                }
                for (const SkinMark& mark : skin.marks) {
                    if (mark.space != SkinSpace::Body) continue;
                    if (mark.width <= 0.01f && !mark.points.empty()) {
                        float minX = 1e9f, maxX = -1e9f;
                        for (const auto& pt : mark.points) { minX = std::min(minX, pt.x); maxX = std::max(maxX, pt.x); }
                        if (isFrontBellyBib(mark.color, minX, maxX, true) || isRedundantDorsalPatch(mark.color)) continue;
                    }
                    drawMark(lg, mark, dragBodyMap);
                }
                if (isBicolorWhiteFront && pal.stripes.set) {
                    Pen stPen(withAlpha(pal.stripes, 87), 4.6f);
                    setRound(stPen);
                    for (int i = 0; i < 3; ++i) {
                        float sx = scruffPeak.x + 8.0f + (float)i * 24.0f;
                        float sy = scruffPeak.y + 6.0f + (float)i * 7.0f;
                        GraphicsPath sp;
                        addQuadBezier(sp, {sx, sy - 6.0f}, {sx + 6.0f, sy + 14.0f}, {sx - 2.0f, sy + 30.0f});
                        lg.DrawPath(&stPen, &sp);
                    }
                }
                if (hasVentralBelly) {
                    float bellyLift = isBicolorWhiteFront ? -5.0f : 0.0f;
                    GraphicsPath bellyStrip;
                    PointF bTopL(chestLeft.x + 2.0f, lerpF(170.0f, 192.0f, startle) + liftY + bellyLift);
                    PointF bTopR(bellyRight.x + 12.0f, lerpF(176.0f, 198.0f, startle) + liftY + bellyLift + 2.0f);
                    bellyStrip.AddBezier(bTopL,
                                         PointF(150.0f + baseShiftX, lerpF(166.0f, 190.0f, startle) + liftY + bellyLift),
                                         PointF(208.0f + baseShiftX, lerpF(166.0f, 190.0f, startle) + liftY + bellyLift),
                                         bTopR);
                    bellyStrip.AddLine(bTopR, PointF(rumpRight.x + 4.0f, bellyRight.y + 18.0f));
                    bellyStrip.AddLine(PointF(rumpRight.x + 4.0f, bellyRight.y + 18.0f), PointF(chestLeft.x - 10.0f, bellyLeft.y + 18.0f));
                    bellyStrip.CloseFigure();
                    SolidBrush bellyB(withAlpha(ventralBelly, 245));
                    lg.FillPath(&bellyB, &bellyStrip);
                }
                lg.Restore(bs);
                if (!isBlackRim) {
                    Pen bp(pal.outline.set ? col(pal.outline) : Color(56, 46, 38, 31), pal.outline.set ? 1.5f : 1.05f);
                    setRound(bp);
                    lg.DrawPath(&bp, &backPath);
                }
            }

            // 4. Back-right hind leg + Front-left & Front-right chubby dangling paws
            drawDragLimb(backRightLimb);
            drawDragLimb(frontLeftLimb);
            drawDragLimb(frontRightLimb);

            // 5. Native 3D Ears of the cat (EXACT skin ear shape, size, inner ear color & ear markings!)
            drawEarsLayer(lg, headCenter, physics, skin);

            // 6. Native KuroCat Head in front with EXACT head coat, Siamese mask, regions & marks!
            {
                if (isTabby(skin)) {
                    auto tabbyFace = [&](float x, float y) -> PointF {
                        float depth = std::clamp(29.0f - 0.012f * x * x - 0.22f * std::fabs(y + 2.0f), 3.0f, 28.0f);
                        Pt projected = projectHead3D(x, y, depth, physics.headYaw.value * 0.50f, physics.headPitch.value * 0.36f);
                        float cH = std::cos(physics.headTilt.value), sH = std::sin(physics.headTilt.value);
                        float px = projected.x * hs, py = projected.y * hs;
                        return PointF(headCenter.x + px * cH - py * sH, headCenter.y + px * sH + py * cH);
                    };
                    auto tabbyBack = [&](float x, float y) -> PointF {
                        return PointF(backCenter.x + x * bw * 0.95f, backCenter.y + (y + 44.0f) * 0.72f);
                    };
                    tabby::drawBody(lg, headPath, tabbyFace, tabbyBack, physics);
                } else {
                    SolidBrush hb(col(pal.body));
                    lg.FillPath(&hb, &headPath);
                    GraphicsState hcs = lg.Save();
                    lg.SetClip(&headPath, CombineModeIntersect);

                    auto headMap = [&](SkinPoint p) { return headPoint(p, false, skin, headCenter, physics, false); };
                    auto headWhiteMap = [&](SkinPoint p) { return headPoint(p, false, skin, headCenter, physics, true); };
                    auto skullMap = [&](SkinPoint p) { return headPoint(p, true, skin, headCenter, physics, false); };

                    if (pal.bodyShade.set) {
                        Color cols[2] = { col(pal.body), col(pal.bodyShade) };
                        REAL locs[2] = { 0.20f, 1.0f };
                        fillClampedLinearGradient(lg, &headPath, nullptr, PointF(headCenter.x, headCenter.y - 32.0f), PointF(headCenter.x, headCenter.y + 34.0f), cols, locs, 2);
                    }
                    for (const SkinRegion& region : skin.regions) {
                        if (region.space == SkinSpace::Head) drawRegion(lg, region, headMap);
                        else if (region.space == SkinSpace::Skull) drawRegion(lg, region, skullMap);
                    }
                    if (pal.points.set) {
                        const SkinColor& point = pal.points;
                        const SkinColor& mid = pal.pointsMid.set ? pal.pointsMid : pal.points;
                        GraphicsState ms = lg.Save();
                        lg.TranslateTransform(headCenter.x, headCenter.y + 3.0f);
                        lg.ScaleTransform(1.22f * hs, 0.88f * hs);
                        GraphicsPath maskEllipse;
                        maskEllipse.AddEllipse(-31.0f, -31.0f, 62.0f, 62.0f);
                        PathGradientBrush maskBrush(&maskEllipse);
                        Color mCols[4] = { withAlpha(mid, 0), withAlpha(mid, 158), withAlpha(point, 235), withAlpha(point, 255) };
                        REAL mPos[4] = { 0.0f, 0.26f, 0.58f, 1.0f };
                        maskBrush.SetInterpolationColors(mCols, mPos, 4);
                        lg.FillPath(&maskBrush, &maskEllipse);
                        lg.Restore(ms);
                    }
                    for (const SkinMark& mark : skin.marks) {
                        if (mark.space == SkinSpace::Skull) drawMark(lg, mark, skullMap);
                        else if (mark.space == SkinSpace::Head) {
                            if (isMilkMark(mark)) drawMark(lg, mark, headWhiteMap);
                            else drawMark(lg, mark, headMap);
                        }
                    }
                    lg.Restore(hcs);
                }
            }

            // Delicate lower chin depth stroke ONLY (so head reads cleanly in front without cutting a hard ring through Classic Black!)
            {
                Pen chinPen(isBlackRim
                    ? Color(56, 255, 255, 255)
                    : (pal.outline.set ? col(pal.outline) : Color(51, 46, 38, 31)),
                    isBlackRim ? 1.15f : (pal.outline.set ? 1.5f : 1.0f));
                setRound(chinPen);
                lg.DrawBezier(&chinPen,
                              PointF(headCenter.x - cheekHalfW * 0.82f, headCenter.y + cheekY + 12.0f * hs),
                              PointF(headCenter.x - cheekHalfW * 0.45f, headCenter.y + chinY + 2.0f * hs),
                              PointF(headCenter.x + cheekHalfW * 0.45f, headCenter.y + chinY + 2.0f * hs),
                              PointF(headCenter.x + cheekHalfW * 0.82f, headCenter.y + cheekY + 12.0f * hs));
            }

            // 7. Native KuroCat Face Features: OWN authentic eyes (brief half-lidded startle -> wide pleading eyes with 2 catchlights), nose, mouth & whiskers!
            drawHeadFeatures(lg, headCenter, physics, eyeTheme, skin);

            // 8. Skin stickers / decorations stay anchored cleanly to the lifted cat's head, neck, and whipping tail tip!
            if (!skin.decorations.empty()) {
                Pt dragNeck = { headCenter.x + 2.0f, headCenter.y + chinY + 2.0f * hs };
                drawDecorations(lg, backCenter.x, backCenter.y + 30.0f, headCenter, physics, skin, &dragNeck, &tailTip);
            }
            lg.Restore(pState);
        });
    }

};
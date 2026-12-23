#include "cursor_renderer.h"
#include "core_logic.h"

#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace tc {

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct ThemePalette {
    Gdiplus::Color fillTop;
    Gdiplus::Color fillBottom;
    Gdiplus::Color border;
    Gdiplus::Color accent;
    Gdiplus::Color contrastHalo;
    Gdiplus::Color badgeBg;
    Gdiplus::Color badgeText;
    Gdiplus::Color ripple;
};

ThemePalette PaletteFor(CursorTheme theme, Hand hand, bool isPressed, bool forceClassicTint) {
    ThemePalette p;
    const bool isLeft = (hand == Hand::Left);

    if (theme == CursorTheme::Classic || forceClassicTint) {
        p.fillTop      = isPressed ? Gdiplus::Color(255, 226, 232, 240) : Gdiplus::Color(255, 255, 255, 255);
        p.fillBottom   = isPressed ? Gdiplus::Color(255, 203, 213, 225) : Gdiplus::Color(255, 241, 245, 249);
        p.border       = Gdiplus::Color(255, 17, 24, 39);
        p.accent       = isLeft ? Gdiplus::Color(255, 71, 85, 105) : Gdiplus::Color(255, 15, 23, 42);
        p.contrastHalo = Gdiplus::Color(225, 255, 255, 255);
        p.badgeBg      = Gdiplus::Color(235, 30, 41, 59);
        p.badgeText    = Gdiplus::Color(255, 255, 255, 255);
        p.ripple       = isLeft ? Gdiplus::Color(255, 100, 116, 139) : Gdiplus::Color(255, 30, 41, 59);
        return p;
    }

    if (theme == CursorTheme::Neon) {
        if (isLeft) {
            p.fillTop      = isPressed ? Gdiplus::Color(255, 255, 145, 205) : Gdiplus::Color(255, 255, 232, 246);
            p.fillBottom   = isPressed ? Gdiplus::Color(255, 236, 72, 153)  : Gdiplus::Color(255, 244, 114, 182);
            p.border       = Gdiplus::Color(255, 157, 23, 77);
            p.accent       = Gdiplus::Color(255, 236, 72, 153);
            p.contrastHalo = Gdiplus::Color(215, 255, 240, 248);
            p.badgeBg      = Gdiplus::Color(245, 190, 24, 93);
            p.badgeText    = Gdiplus::Color(255, 255, 255, 255);
            p.ripple       = Gdiplus::Color(255, 244, 63, 142);
        } else {
            p.fillTop      = isPressed ? Gdiplus::Color(255, 125, 249, 255) : Gdiplus::Color(255, 224, 252, 255);
            p.fillBottom   = isPressed ? Gdiplus::Color(255, 6, 182, 212)   : Gdiplus::Color(255, 34, 211, 238);
            p.border       = Gdiplus::Color(255, 14, 116, 144);
            p.accent       = Gdiplus::Color(255, 6, 182, 212);
            p.contrastHalo = Gdiplus::Color(215, 235, 252, 255);
            p.badgeBg      = Gdiplus::Color(245, 14, 116, 144);
            p.badgeText    = Gdiplus::Color(255, 255, 255, 255);
            p.ripple       = Gdiplus::Color(255, 6, 182, 212);
        }
        return p;
    }

    // Default: DualTint — crisp white core with unmistakable sky-blue (R) vs coral-red (L)
    if (isLeft) {
        p.fillTop      = isPressed ? Gdiplus::Color(255, 255, 224, 218) : Gdiplus::Color(255, 255, 255, 255);
        p.fillBottom   = isPressed ? Gdiplus::Color(255, 254, 190, 178) : Gdiplus::Color(255, 255, 241, 238);
        p.border       = Gdiplus::Color(255, 200, 50, 42);
        p.accent       = Gdiplus::Color(255, 239, 83, 64);
        p.contrastHalo = Gdiplus::Color(235, 255, 255, 255);
        p.badgeBg      = Gdiplus::Color(245, 217, 65, 50);
        p.badgeText    = Gdiplus::Color(255, 255, 255, 255);
        p.ripple       = Gdiplus::Color(255, 239, 83, 64);
    } else {
        p.fillTop      = isPressed ? Gdiplus::Color(255, 214, 237, 255) : Gdiplus::Color(255, 255, 255, 255);
        p.fillBottom   = isPressed ? Gdiplus::Color(255, 176, 220, 255) : Gdiplus::Color(255, 239, 248, 255);
        p.border       = Gdiplus::Color(255, 14, 108, 186);
        p.accent       = Gdiplus::Color(255, 14, 165, 233);
        p.contrastHalo = Gdiplus::Color(235, 255, 255, 255);
        p.badgeBg      = Gdiplus::Color(245, 2, 132, 199);
        p.badgeText    = Gdiplus::Color(255, 255, 255, 255);
        p.ripple       = Gdiplus::Color(255, 14, 165, 233);
    }
    return p;
}

void DrawRoundedRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    const float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void BuildArrowPoints(Gdiplus::PointF outPts[7], float tipX, float tipY, float s, bool mirrored) {
    static constexpr float kBase[7][2] = {
        {  0.0f,  0.0f },
        {  0.0f, 21.5f },
        {  5.1f, 16.5f },
        {  8.6f, 24.4f },
        { 11.8f, 22.9f },
        {  8.4f, 15.1f },
        { 15.1f, 15.1f },
    };
    const float dir = mirrored ? -1.0f : 1.0f;
    for (int i = 0; i < 7; ++i) {
        outPts[i].X = tipX + kBase[i][0] * s * dir;
        outPts[i].Y = tipY + kBase[i][1] * s;
    }
}

void DrawArrowShape(Gdiplus::Graphics& g, float tipX, float tipY, float s, bool mirrored, CursorTheme theme, const ThemePalette& pal, bool isPressed) {
    Gdiplus::PointF shadowPts[7];
    BuildArrowPoints(shadowPts, tipX + (mirrored ? -1.4f : 1.4f) * s, tipY + 2.0f * s, s, mirrored);
    Gdiplus::SolidBrush shadowBrush(Gdiplus::Color(68, 0, 0, 0));
    g.FillPolygon(&shadowBrush, shadowPts, 7);

    Gdiplus::PointF pts[7];
    BuildArrowPoints(pts, tipX, tipY, s, mirrored);
    if (theme == CursorTheme::Neon) {
        Gdiplus::Pen haloPen(Gdiplus::Color(92, pal.accent.GetR(), pal.accent.GetG(), pal.accent.GetB()), 4.2f * s);
        haloPen.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawPolygon(&haloPen, pts, 7);
    }

    Gdiplus::LinearGradientBrush bodyBrush(
        Gdiplus::PointF(tipX, tipY),
        Gdiplus::PointF(tipX, tipY + 24.0f * s),
        pal.fillTop, pal.fillBottom);
    g.FillPolygon(&bodyBrush, pts, 7);

    Gdiplus::Pen borderPen(pal.border, std::max(1.3f, 1.55f * s));
    borderPen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPolygon(&borderPen, pts, 7);

    Gdiplus::Pen sheenPen(
        Gdiplus::Color(isPressed ? 210 : 145, pal.accent.GetR(), pal.accent.GetG(), pal.accent.GetB()),
        std::max(1.0f, 1.15f * s));
    sheenPen.SetStartCap(Gdiplus::LineCapRound);
    sheenPen.SetEndCap(Gdiplus::LineCapRound);
    const float dir = mirrored ? -1.0f : 1.0f;
    g.DrawLine(&sheenPen, tipX + 2.2f * s * dir, tipY + 4.5f * s, tipX + 2.2f * s * dir, tipY + 15.8f * s);
}

void DrawIBeamShape(Gdiplus::Graphics& g, float cx, float cy, float s, const ThemePalette& pal, CursorTheme theme) {
    const float hh = 11.2f * s;
    const float sw = 4.6f * s;

    auto drawStroke = [&](const Gdiplus::Color& col, float w) {
        Gdiplus::Pen pen(col, w);
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        // Vertical stem
        g.DrawLine(&pen, cx, cy - hh, cx, cy + hh);
        // Top & bottom curved-feel serifs
        g.DrawLine(&pen, cx - sw, cy - hh, cx - 1.1f * s, cy - hh);
        g.DrawLine(&pen, cx + 1.1f * s, cy - hh, cx + sw, cy - hh);
        g.DrawLine(&pen, cx - sw, cy + hh, cx - 1.1f * s, cy + hh);
        g.DrawLine(&pen, cx + 1.1f * s, cy + hh, cx + sw, cy + hh);
    };

    // High-contrast outer rim so the colored I-beam is razor sharp on both light & dark editors
    if (theme == CursorTheme::Neon) {
        drawStroke(Gdiplus::Color(95, pal.accent.GetR(), pal.accent.GetG(), pal.accent.GetB()), 6.4f * s);
    }
    drawStroke(Gdiplus::Color(55, 0, 0, 0), 4.8f * s);
    drawStroke(pal.contrastHalo, 4.0f * s);
    drawStroke(pal.border, std::max(1.8f, 2.0f * s));
}

void DrawDoubleArrow(
    Gdiplus::Graphics& g,
    float cx,
    float cy,
    float s,
    float angleRad,
    float halfLen,
    const ThemePalette& pal,
    CursorTheme theme) {
    const float dx = std::cos(angleRad);
    const float dy = std::sin(angleRad);
    const float px = -dy;
    const float py = dx;

    const float head = 5.4f * s;
    const float hw   = 4.6f * s;
    const float sh   = 1.45f * s;

    const float tip1x = cx + dx * halfLen;
    const float tip1y = cy + dy * halfLen;
    const float base1x = cx + dx * (halfLen - head);
    const float base1y = cy + dy * (halfLen - head);

    const float tip2x = cx - dx * halfLen;
    const float tip2y = cy - dy * halfLen;
    const float base2x = cx - dx * (halfLen - head);
    const float base2y = cy - dy * (halfLen - head);

    Gdiplus::PointF pts[10] = {
        { tip1x, tip1y },
        { base1x + px * hw, base1y + py * hw },
        { base1x + px * sh, base1y + py * sh },
        { base2x + px * sh, base2y + py * sh },
        { base2x + px * hw, base2y + py * hw },
        { tip2x, tip2y },
        { base2x - px * hw, base2y - py * hw },
        { base2x - px * sh, base2y - py * sh },
        { base1x - px * sh, base1y - py * sh },
        { base1x - px * hw, base1y - py * hw },
    };

    // Drop shadow
    Gdiplus::PointF shPts[10];
    for (int i = 0; i < 10; ++i) {
        shPts[i] = { pts[i].X + 1.0f * s, pts[i].Y + 1.4f * s };
    }
    Gdiplus::SolidBrush shBr(Gdiplus::Color(65, 0, 0, 0));
    g.FillPolygon(&shBr, shPts, 10);

    if (theme == CursorTheme::Neon) {
        Gdiplus::Pen glow(Gdiplus::Color(92, pal.accent.GetR(), pal.accent.GetG(), pal.accent.GetB()), 4.0f * s);
        glow.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawPolygon(&glow, pts, 10);
    }

    Gdiplus::SolidBrush fillBr(pal.fillTop);
    g.FillPolygon(&fillBr, pts, 10);
    Gdiplus::Pen borderPen(pal.border, std::max(1.25f, 1.45f * s));
    borderPen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPolygon(&borderPen, pts, 10);
}

void DrawSizeAllShape(Gdiplus::Graphics& g, float cx, float cy, float s, const ThemePalette& pal, CursorTheme theme) {
    // Unified 4-way cross-arrow polygon (single crisp outline with zero overlapping center lines)
    const float L = 11.6f * s;  // Tip reach from center
    const float B = 6.3f * s;   // Arrowhead base distance from center
    const float W = 4.4f * s;   // Arrowhead half-width
    const float T = 1.55f * s;  // Stem half-thickness

    Gdiplus::PointF pts[24] = {
        // North
        { cx,     cy - L }, { cx + W, cy - B }, { cx + T, cy - B }, { cx + T, cy - T },
        // East
        { cx + B, cy - T }, { cx + B, cy - W }, { cx + L, cy     }, { cx + B, cy + W },
        { cx + B, cy + T }, { cx + T, cy + T },
        // South
        { cx + T, cy + B }, { cx + W, cy + B }, { cx,     cy + L }, { cx - W, cy + B },
        { cx - T, cy + B }, { cx - T, cy + T },
        // West
        { cx - B, cy + T }, { cx - B, cy + W }, { cx - L, cy     }, { cx - B, cy - W },
        { cx - B, cy - T }, { cx - T, cy - T },
        // Back to North
        { cx - T, cy - B }, { cx - W, cy - B },
    };
    constexpr int kCount = 24;

    Gdiplus::PointF shPts[kCount];
    for (int i = 0; i < kCount; ++i) {
        shPts[i] = { pts[i].X + 1.0f * s, pts[i].Y + 1.4f * s };
    }
    Gdiplus::SolidBrush shBr(Gdiplus::Color(65, 0, 0, 0));
    g.FillPolygon(&shBr, shPts, kCount);

    if (theme == CursorTheme::Neon) {
        Gdiplus::Pen glow(Gdiplus::Color(92, pal.accent.GetR(), pal.accent.GetG(), pal.accent.GetB()), 3.8f * s);
        glow.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawPolygon(&glow, pts, kCount);
    }

    Gdiplus::SolidBrush fillBr(pal.fillTop);
    g.FillPolygon(&fillBr, pts, kCount);
    Gdiplus::Pen borderPen(pal.border, std::max(1.25f, 1.45f * s));
    borderPen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPolygon(&borderPen, pts, kCount);

    Gdiplus::SolidBrush dotBr(pal.accent);
    const float dr = 1.45f * s;
    g.FillEllipse(&dotBr, cx - dr, cy - dr, dr * 2.0f, dr * 2.0f);
}

void DrawHandShape(Gdiplus::Graphics& g, float tipX, float tipY, float s, bool mirrored, const ThemePalette& pal, CursorTheme theme) {
    // Crisp pointing hand polygon with fingertip exactly at (0, 0)
    const float dir = mirrored ? -1.0f : 1.0f;
    auto pt = [&](float x, float y) {
        return Gdiplus::PointF(tipX + x * s * dir, tipY + y * s);
    };

    Gdiplus::GraphicsPath path;
    // Index finger pointing up
    path.AddLine(pt(-2.1f, 0.8f), pt(-2.1f, 12.2f));
    // Thumb tucked outward left
    path.AddLine(pt(-2.1f, 12.2f), pt(-5.4f, 10.6f));
    path.AddBezier(pt(-5.4f, 10.6f), pt(-7.2f, 10.5f), pt(-7.5f, 13.0f), pt(-5.9f, 14.7f));
    path.AddLine(pt(-5.9f, 14.7f), pt(-1.6f, 20.6f));
    // Wrist bottom
    path.AddBezier(pt(-1.6f, 20.6f), pt(-0.8f, 22.0f), pt(0.5f, 22.4f), pt(2.4f, 22.4f));
    path.AddLine(pt(2.4f, 22.4f), pt(7.6f, 22.4f));
    path.AddBezier(pt(7.6f, 22.4f), pt(9.8f, 22.4f), pt(10.8f, 20.2f), pt(10.8f, 17.5f));
    // Pinky -> Ring -> Middle knuckles
    path.AddLine(pt(10.8f, 17.5f), pt(10.8f, 11.4f));
    path.AddBezier(pt(10.8f, 11.4f), pt(10.8f, 9.6f), pt(8.5f, 9.4f), pt(8.2f, 10.8f));
    path.AddBezier(pt(8.2f, 10.8f), pt(8.0f, 8.6f), pt(5.3f, 8.3f), pt(5.1f, 9.9f));
    path.AddBezier(pt(5.1f, 9.9f), pt(4.9f, 7.6f), pt(2.1f, 7.3f), pt(2.1f, 9.2f));
    path.AddLine(pt(2.1f, 9.2f), pt(2.1f, 0.8f));
    path.AddBezier(pt(2.1f, 0.8f), pt(2.1f, -1.6f), pt(-2.1f, -1.6f), pt(-2.1f, 0.8f));
    path.CloseFigure();

    // Shadow
    Gdiplus::Matrix shM;
    shM.Translate((mirrored ? -1.2f : 1.2f) * s, 1.8f * s);
    Gdiplus::GraphicsPath shPath;
    shPath.AddPath(&path, FALSE);
    shPath.Transform(&shM);
    Gdiplus::SolidBrush shBr(Gdiplus::Color(65, 0, 0, 0));
    g.FillPath(&shBr, &shPath);

    if (theme == CursorTheme::Neon) {
        Gdiplus::Pen glow(Gdiplus::Color(90, pal.accent.GetR(), pal.accent.GetG(), pal.accent.GetB()), 3.8f * s);
        glow.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawPath(&glow, &path);
    }

    Gdiplus::LinearGradientBrush fillBr(
        Gdiplus::PointF(tipX, tipY), Gdiplus::PointF(tipX, tipY + 23.0f * s),
        pal.fillTop, pal.fillBottom);
    g.FillPath(&fillBr, &path);

    Gdiplus::Pen borderPen(pal.border, std::max(1.3f, 1.5f * s));
    borderPen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPath(&borderPen, &path);

    // Subtle finger separator lines
    Gdiplus::Pen detailPen(Gdiplus::Color(150, pal.accent.GetR(), pal.accent.GetG(), pal.accent.GetB()), std::max(0.9f, 1.0f * s));
    detailPen.SetStartCap(Gdiplus::LineCapRound);
    detailPen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawLine(&detailPen, pt(2.1f, 10.6f), pt(2.1f, 15.2f));
    g.DrawLine(&detailPen, pt(5.1f, 10.8f), pt(5.1f, 15.2f));
    g.DrawLine(&detailPen, pt(8.1f, 11.6f), pt(8.1f, 15.2f));
}

void DrawCrossShape(Gdiplus::Graphics& g, float cx, float cy, float s, const ThemePalette& pal) {
    const float r = 10.8f * s;
    const float gap = 2.2f * s;
    auto strokeCross = [&](const Gdiplus::Color& col, float w) {
        Gdiplus::Pen pen(col, w);
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        g.DrawLine(&pen, cx - r, cy, cx - gap, cy);
        g.DrawLine(&pen, cx + gap, cy, cx + r, cy);
        g.DrawLine(&pen, cx, cy - r, cx, cy - gap);
        g.DrawLine(&pen, cx, cy + gap, cx, cy + r);
    };
    strokeCross(pal.contrastHalo, 3.8f * s);
    strokeCross(pal.border, std::max(1.6f, 1.9f * s));
    Gdiplus::SolidBrush dot(pal.accent);
    g.FillEllipse(&dot, cx - 1.3f * s, cy - 1.3f * s, 2.6f * s, 2.6f * s);
}

void DrawSpinner(Gdiplus::Graphics& g, float cx, float cy, float radius, float strokeW, float angleDeg, const ThemePalette& pal) {
    Gdiplus::Pen track(Gdiplus::Color(85, pal.border.GetR(), pal.border.GetG(), pal.border.GetB()), strokeW);
    g.DrawEllipse(&track, cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

    Gdiplus::Pen arc(pal.accent, strokeW);
    arc.SetStartCap(Gdiplus::LineCapRound);
    arc.SetEndCap(Gdiplus::LineCapRound);
    g.DrawArc(&arc, cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, angleDeg, 250.0f);
}

void DrawNoShape(Gdiplus::Graphics& g, float cx, float cy, float s, const ThemePalette& pal) {
    const float r = 9.8f * s;
    Gdiplus::SolidBrush bg(Gdiplus::Color(220, 255, 255, 255));
    g.FillEllipse(&bg, cx - r, cy - r, r * 2.0f, r * 2.0f);

    Gdiplus::Pen rim(Gdiplus::Color(255, 220, 38, 38), std::max(2.1f, 2.4f * s));
    g.DrawEllipse(&rim, cx - r, cy - r, r * 2.0f, r * 2.0f);
    const float k = r * 0.69f;
    g.DrawLine(&rim, cx - k, cy - k, cx + k, cy + k);

    // Thin outer theme ring so Left vs Right stays recognizable
    Gdiplus::Pen outer(Gdiplus::Color(150, pal.accent.GetR(), pal.accent.GetG(), pal.accent.GetB()), std::max(1.0f, 1.1f * s));
    g.DrawEllipse(&outer, cx - r - 1.7f * s, cy - r - 1.7f * s, (r + 1.7f * s) * 2.0f, (r + 1.7f * s) * 2.0f);
}

void DrawUpArrowShape(Gdiplus::Graphics& g, float tipX, float tipY, float s, const ThemePalette& pal, CursorTheme theme) {
    Gdiplus::PointF pts[7] = {
        { tipX,             tipY },
        { tipX + 6.8f * s,  tipY + 8.6f * s },
        { tipX + 2.3f * s,  tipY + 8.6f * s },
        { tipX + 2.3f * s,  tipY + 21.5f * s },
        { tipX - 2.3f * s,  tipY + 21.5f * s },
        { tipX - 2.3f * s,  tipY + 8.6f * s },
        { tipX - 6.8f * s,  tipY + 8.6f * s },
    };
    if (theme == CursorTheme::Neon) {
        Gdiplus::Pen glow(Gdiplus::Color(90, pal.accent.GetR(), pal.accent.GetG(), pal.accent.GetB()), 3.8f * s);
        glow.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawPolygon(&glow, pts, 7);
    }
    Gdiplus::SolidBrush fill(pal.fillTop);
    g.FillPolygon(&fill, pts, 7);
    Gdiplus::Pen border(pal.border, std::max(1.3f, 1.5f * s));
    border.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPolygon(&border, pts, 7);
}

void DrawBadge(Gdiplus::Graphics& g, float bx, float by, float s, Hand hand, const ThemePalette& pal) {
    const float bw = 12.2f * s;
    const float bh = 11.2f * s;

    Gdiplus::GraphicsPath shadowPath;
    DrawRoundedRect(shadowPath, bx, by + 1.0f * s, bw, bh, 3.1f * s);
    Gdiplus::SolidBrush sh(Gdiplus::Color(60, 0, 0, 0));
    g.FillPath(&sh, &shadowPath);

    Gdiplus::GraphicsPath path;
    DrawRoundedRect(path, bx, by, bw, bh, 3.1f * s);
    Gdiplus::SolidBrush fill(pal.badgeBg);
    g.FillPath(&fill, &path);

    Gdiplus::FontFamily fam(L"Microsoft YaHei UI");
    Gdiplus::Font font(&fam, 7.4f * s, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBr(pal.badgeText);
    Gdiplus::StringFormat sf;
    sf.SetAlignment(Gdiplus::StringAlignmentCenter);
    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    const wchar_t* label = (hand == Hand::Left) ? L"L" : L"R";
    Gdiplus::RectF tr(bx, by - 0.2f * s, bw, bh);
    g.DrawString(label, 1, &font, tr, &sf, &textBr);
}

void DrawShapeInternal(Gdiplus::Graphics& g, float hotX, float hotY, const CursorRenderParams& params) {
    const float s = std::clamp(params.scale, 0.55f, 3.0f);
    const bool forceClassic = (!params.shapeTint && params.shape != CursorShape::Arrow && params.shape != CursorShape::AppStarting);
    const ThemePalette pal = PaletteFor(params.theme, params.hand, params.isPressed, forceClassic);

    // 1. Optional click ripple ring centered on hotspot
    if (params.rippleProgress >= 0.0f && params.rippleProgress <= 1.0f) {
        const float t = params.rippleProgress;
        const float eased = 1.0f - (1.0f - t) * (1.0f - t);
        const float maxR = (params.rippleBlocked ? 18.0f : 26.0f) * s;
        const float r = (4.0f * s) + eased * maxR;
        const BYTE alpha = static_cast<BYTE>(std::clamp((1.0f - t) * 215.0f, 0.0f, 255.0f));
        const ThemePalette rpPal = PaletteFor(params.theme, params.hand, false, false);

        Gdiplus::Color rc = params.rippleBlocked
            ? Gdiplus::Color(alpha, 245, 158, 11)
            : Gdiplus::Color(alpha, rpPal.ripple.GetR(), rpPal.ripple.GetG(), rpPal.ripple.GetB());

        const float penW = std::max(1.5f, (params.ripplePrimary ? 2.7f : 1.9f) * s * (1.0f - 0.35f * t));
        Gdiplus::Pen ripplePen(rc, penW);
        if (!params.ripplePrimary && !params.rippleBlocked) {
            float dash[2] = { 2.0f, 2.0f };
            ripplePen.SetDashPattern(dash, 2);
        }
        g.DrawEllipse(&ripplePen, hotX - r, hotY - r, r * 2.0f, r * 2.0f);

        if (params.ripplePrimary && !params.rippleBlocked && t < 0.7f) {
            const float fillAlpha = (1.0f - t / 0.7f) * 46.0f;
            Gdiplus::SolidBrush inner(Gdiplus::Color(static_cast<BYTE>(fillAlpha), rpPal.ripple.GetR(), rpPal.ripple.GetG(), rpPal.ripple.GetB()));
            g.FillEllipse(&inner, hotX - r * 0.78f, hotY - r * 0.78f, r * 1.56f, r * 1.56f);
        }
    }

    // 2. Shape geometry
    const float dir = params.mirrored ? -1.0f : 1.0f;
    switch (params.shape) {
    case CursorShape::Arrow:
        DrawArrowShape(g, hotX, hotY, s, params.mirrored, params.theme, pal, params.isPressed);
        break;
    case CursorShape::IBeam:
        DrawIBeamShape(g, hotX, hotY, s, pal, params.theme);
        break;
    case CursorShape::Hand:
        DrawHandShape(g, hotX, hotY, s, params.mirrored, pal, params.theme);
        break;
    case CursorShape::SizeWE:
        DrawDoubleArrow(g, hotX, hotY, s, 0.0f, 11.6f * s, pal, params.theme);
        break;
    case CursorShape::SizeNS:
        DrawDoubleArrow(g, hotX, hotY, s, kPi * 0.5f, 11.6f * s, pal, params.theme);
        break;
    case CursorShape::SizeNWSE:
        DrawDoubleArrow(g, hotX, hotY, s, kPi * 0.25f, 11.6f * s, pal, params.theme);
        break;
    case CursorShape::SizeNESW:
        DrawDoubleArrow(g, hotX, hotY, s, -kPi * 0.25f, 11.6f * s, pal, params.theme);
        break;
    case CursorShape::SizeAll:
        DrawSizeAllShape(g, hotX, hotY, s, pal, params.theme);
        break;
    case CursorShape::Cross:
        DrawCrossShape(g, hotX, hotY, s, pal);
        break;
    case CursorShape::Wait:
        DrawSpinner(g, hotX, hotY, 9.2f * s, std::max(2.3f, 2.7f * s), params.spinnerDeg, pal);
        break;
    case CursorShape::AppStarting:
        DrawArrowShape(g, hotX, hotY, s, params.mirrored, params.theme, pal, params.isPressed);
        DrawSpinner(g, hotX + 20.0f * s * dir, hotY + 7.5f * s, 4.9f * s, std::max(1.8f, 2.0f * s), params.spinnerDeg, pal);
        break;
    case CursorShape::No:
        DrawNoShape(g, hotX, hotY, s, pal);
        break;
    case CursorShape::UpArrow:
        DrawUpArrowShape(g, hotX, hotY, s, pal, params.theme);
        break;
    }

    // 3. Optional subtle L / R badge pill placed cleanly without obscuring the active target
    if (params.showBadge) {
        const ThemePalette badgePal = PaletteFor(params.theme, params.hand, false, false);
        const float bw = 12.2f * s;
        float bx = 0.0f;
        float by = 0.0f;
        if (params.shape == CursorShape::Arrow || params.shape == CursorShape::AppStarting) {
            const float gapX = 13.5f * s;
            bx = params.mirrored ? (hotX - gapX - bw) : (hotX + gapX);
            by = hotY + 21.8f * s;
        } else if (params.shape == CursorShape::Hand) {
            const float gapX = 12.5f * s;
            bx = params.mirrored ? (hotX - gapX - bw) : (hotX + gapX);
            by = hotY + 18.0f * s;
        } else if (params.shape == CursorShape::UpArrow) {
            const bool badgeOnLeft = (params.hand == Hand::Left);
            bx = badgeOnLeft ? (hotX - 10.0f * s - bw) : (hotX + 10.0f * s);
            by = hotY + 16.0f * s;
        } else {
            // Centered shapes (IBeam, Resize arrows, Cross, Wait, No): keep L on outer-left, R on outer-right
            const bool badgeOnLeft = (params.hand == Hand::Left);
            bx = badgeOnLeft ? (hotX - 9.0f * s - bw) : (hotX + 9.0f * s);
            by = hotY + 9.2f * s;
        }
        DrawBadge(g, bx, by, s, params.hand, badgePal);
    }
}

} // namespace

GdiplusSession::GdiplusSession() {
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token_, &input, nullptr) != Gdiplus::Ok) {
        token_ = 0;
    }
}

GdiplusSession::~GdiplusSession() {
    if (token_ != 0) {
        Gdiplus::GdiplusShutdown(token_);
        token_ = 0;
    }
}

int ComputeCursorCanvasSize(float combinedScale) {
    const int size = static_cast<int>(std::lround(92.0f * std::clamp(combinedScale, 0.8f, 3.0f)));
    const int even = (size + 1) & ~1;
    return std::clamp(even, 96, 256);
}

RenderedCursor RenderCursorToDIB(HDC memDC, int canvasSize, const CursorRenderParams& params) {
    RenderedCursor info;
    info.canvasSize = canvasSize;

    const int normalHotX = canvasSize / 2;
    const int hotY = canvasSize / 2;
    const bool directionalMirror = params.mirrored &&
        (params.shape == CursorShape::Arrow || params.shape == CursorShape::Hand || params.shape == CursorShape::AppStarting);

    info.hotspotX = directionalMirror
        ? DualMouseEngine::mirroredHotspotX(normalHotX, canvasSize)
        : normalHotX;
    info.hotspotY = hotY;

    HBITMAP hbm = static_cast<HBITMAP>(GetCurrentObject(memDC, OBJ_BITMAP));
    BITMAP bm{};
    if (!hbm || GetObjectW(hbm, sizeof(bm), &bm) == 0 || !bm.bmBits) {
        return info;
    }

    std::memset(bm.bmBits, 0, static_cast<size_t>(bm.bmWidthBytes) * static_cast<size_t>(bm.bmHeight));

    Gdiplus::Bitmap surface(
        canvasSize, canvasSize, bm.bmWidthBytes, PixelFormat32bppPARGB,
        static_cast<BYTE*>(bm.bmBits));
    Gdiplus::Graphics g(&surface);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

    CursorRenderParams effective = params;
    effective.mirrored = directionalMirror;
    DrawShapeInternal(g, static_cast<float>(info.hotspotX), static_cast<float>(info.hotspotY), effective);
    return info;
}

void DrawCursorShapeOnGraphics(void* gdiplusGraphicsPtr, float centerX, float centerY, const CursorRenderParams& params) {
    if (!gdiplusGraphicsPtr) return;
    auto* g = static_cast<Gdiplus::Graphics*>(gdiplusGraphicsPtr);
    const float s = std::clamp(params.scale, 0.55f, 3.0f);

    // Offset visual center nicely so tall shapes (Arrow, Hand, UpArrow) look centered inside preview cards.
    float hotX = centerX;
    float hotY = centerY;
    const bool directionalMirror = params.mirrored &&
        (params.shape == CursorShape::Arrow || params.shape == CursorShape::Hand || params.shape == CursorShape::AppStarting);

    if (params.shape == CursorShape::Arrow || params.shape == CursorShape::AppStarting) {
        hotX = centerX + (directionalMirror ? 5.5f : -5.5f) * s;
        hotY = centerY - 11.0f * s;
    } else if (params.shape == CursorShape::Hand) {
        hotX = centerX + (directionalMirror ? 2.5f : -2.5f) * s;
        hotY = centerY - 10.5f * s;
    } else if (params.shape == CursorShape::UpArrow) {
        hotY = centerY - 10.5f * s;
    }

    CursorRenderParams effective = params;
    effective.mirrored = directionalMirror;
    DrawShapeInternal(*g, hotX, hotY, effective);
}

HICON CreateTwinCursorAppIcon(int sizePx, int state) {
    const int s = std::clamp(sizePx, 16, 128);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = s;
    bmi.bmiHeader.biHeight = -s;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDC = GetDC(nullptr);
    HBITMAP colorBmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screenDC);
    if (!colorBmp || !bits) {
        return nullptr;
    }

    std::memset(bits, 0, static_cast<size_t>(s) * static_cast<size_t>(s) * 4u);

    {
        Gdiplus::Bitmap bmp(s, s, s * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

        Gdiplus::Color bg = (state == 1)
            ? Gdiplus::Color(255, 15, 23, 42)
            : (state == 2 ? Gdiplus::Color(255, 120, 53, 15) : Gdiplus::Color(255, 51, 65, 85));
        Gdiplus::GraphicsPath bgPath;
        DrawRoundedRect(bgPath, s * 0.04f, s * 0.04f, s * 0.92f, s * 0.92f, s * 0.24f);
        Gdiplus::SolidBrush bgBrush(bg);
        g.FillPath(&bgBrush, &bgPath);

        Gdiplus::Color leftBorder  = (state == 1) ? Gdiplus::Color(255, 248, 113, 113) : Gdiplus::Color(255, 203, 213, 225);
        Gdiplus::Color rightBorder = (state == 1) ? Gdiplus::Color(255, 56, 189, 248)  : Gdiplus::Color(255, 203, 213, 225);
        if (state == 2) {
            leftBorder  = Gdiplus::Color(255, 251, 191, 36);
            rightBorder = Gdiplus::Color(255, 253, 230, 138);
        }

        const float aScale = s / 42.0f;
        Gdiplus::PointF leftPts[7];
        BuildArrowPoints(leftPts, s * 0.44f, s * 0.24f, aScale, true);
        Gdiplus::SolidBrush whiteFill(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::Pen lPen(leftBorder, std::max(1.2f, s * 0.055f));
        lPen.SetLineJoin(Gdiplus::LineJoinRound);
        g.FillPolygon(&whiteFill, leftPts, 7);
        g.DrawPolygon(&lPen, leftPts, 7);

        Gdiplus::PointF rightPts[7];
        BuildArrowPoints(rightPts, s * 0.56f, s * 0.24f, aScale, false);
        Gdiplus::Pen rPen(rightBorder, std::max(1.2f, s * 0.055f));
        rPen.SetLineJoin(Gdiplus::LineJoinRound);
        g.FillPolygon(&whiteFill, rightPts, 7);
        g.DrawPolygon(&rPen, rightPts, 7);
    }

    HBITMAP maskBmp = CreateBitmap(s, s, 1, 1, nullptr);
    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmColor = colorBmp;
    ii.hbmMask = maskBmp;
    HICON icon = CreateIconIndirect(&ii);

    DeleteObject(colorBmp);
    DeleteObject(maskBmp);
    return icon;
}

} // namespace tc

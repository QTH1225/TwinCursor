#pragma once

#include "common.h"

namespace tc {

struct RenderedCursor {
    int canvasSize = 96;
    int hotspotX   = 48;
    int hotspotY   = 48;
};

struct CursorRenderParams {
    Hand        hand = Hand::Right;
    CursorShape shape = CursorShape::Arrow;
    bool        mirrored = false;
    CursorTheme theme = CursorTheme::DualTint;
    bool        shapeTint = true;   // Tint I-beam / Hand / Resize arrows with hand color
    float       scale = 1.25f;      // Combined cursorScale * (dpi / 96.0)
    bool        showBadge = true;
    bool        isPressed = false;
    float       spinnerDeg = 0.0f;  // Spinner rotation angle for Wait / AppStarting
    // Click ripple animation [0.0..1.0], < 0 means no ripple
    float       rippleProgress = -1.0f;
    bool        ripplePrimary = true;
    bool        rippleBlocked = false;
};

class GdiplusSession {
public:
    GdiplusSession();
    ~GdiplusSession();
    bool ok() const { return token_ != 0; }
private:
    ULONG_PTR token_ = 0;
};

// Renders any of the 13 anti-aliased premultiplied ARGB cursor shapes (+ optional ripple)
// into a top-down 32-bit DIB and returns exact canvasSize and hotspot coordinates.
RenderedCursor RenderCursorToDIB(
    HDC memDC,
    int canvasSize,
    const CursorRenderParams& params);

// Draws a centered cursor-shape preview directly onto an existing GDI+ Graphics canvas
// (used by the Settings UI Cursor States tab so previews match live overlays).
void DrawCursorShapeOnGraphics(
    void* gdiplusGraphicsPtr,
    float centerX,
    float centerY,
    const CursorRenderParams& params);

// Computes optimal canvas size (even, clamped 96..256) for the given combined scale.
int ComputeCursorCanvasSize(float combinedScale);

// Generates a crisp tray/app icon dynamically using GDI+.
// state: 0 = OFF (gray), 1 = ON (cyan + coral), 2 = Calibrating (amber).
HICON CreateTwinCursorAppIcon(int sizePx, int state);

} // namespace tc

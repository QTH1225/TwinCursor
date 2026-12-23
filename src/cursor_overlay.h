#pragma once

#include "common.h"
#include "cursor_renderer.h"

namespace tc {

struct RippleState {
    bool      active = false;
    bool      primary = true;
    bool      blocked = false;
    ULONGLONG startTick = 0;
};

struct OverlayWindowSlot {
    HWND        hwnd = nullptr;
    HDC         memDC = nullptr;
    HBITMAP     dib = nullptr;
    HBITMAP     oldBmp = nullptr;
    int         canvasSize = 0;
    int         hotspotX = 0;
    int         hotspotY = 0;
    int         x = 0;
    int         y = 0;
    bool        visible = false;
    bool        pressed = false;
    CursorShape shape = CursorShape::Arrow;
    RippleState ripple;
};

// Manages the two click-through topmost layered cursor windows (Left mirrored + Right normal),
// each with independent cursor shape state (e.g. Left can stay I-beam while Right is SizeWE).
class CursorOverlayManager {
public:
    CursorOverlayManager() = default;
    ~CursorOverlayManager();

    CursorOverlayManager(const CursorOverlayManager&) = delete;
    CursorOverlayManager& operator=(const CursorOverlayManager&) = delete;

    bool create(HINSTANCE hInst);
    void destroy();

    void applyConfig(const Config& cfg, int dpi);
    void setVisible(bool showRight, bool showLeft);
    void moveCursor(Hand hand, int x, int y, bool raiseTopmost);
    void setPressed(Hand hand, bool pressed);
    void setShape(Hand hand, CursorShape shape);
    void triggerRipple(const ClickVisualEvent& ev);

    // Advances ripple & spinner animations; returns true if more frames remain.
    bool tickAnimations();
    bool needsAnimationTimer() const;

    void ensureTopmost();

    CursorShape shapeOf(Hand hand) const { return (hand == Hand::Left) ? left_.shape : right_.shape; }

private:
    bool createSlot(HINSTANCE hInst, OverlayWindowSlot& slot);
    void destroySlot(OverlayWindowSlot& slot);
    void ensureSurface(OverlayWindowSlot& slot, int canvasSize);
    void redrawSlot(Hand hand, OverlayWindowSlot& slot);
    void repositionSlot(OverlayWindowSlot& slot, bool raiseTopmost);
    CursorShape effectiveShape(CursorShape raw) const;

    Config            cfg_;
    int               dpi_ = 96;
    float             spinnerDeg_ = 0.0f;
    OverlayWindowSlot right_;
    OverlayWindowSlot left_;
    bool              classRegistered_ = false;
};

} // namespace tc

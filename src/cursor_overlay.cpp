#include "cursor_overlay.h"

#include <algorithm>
#include <cmath>

namespace tc {

namespace {

constexpr wchar_t kOverlayClassName[] = L"TwinCursor_OverlayWnd";
constexpr ULONGLONG kRippleDurationMs = 260;

LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) {
        return HTTRANSPARENT;
    }
    if (msg == WM_MOUSEACTIVATE) {
        return MA_NOACTIVATE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool IsSpinningShape(CursorShape s) {
    return (s == CursorShape::Wait || s == CursorShape::AppStarting);
}

} // namespace

CursorOverlayManager::~CursorOverlayManager() {
    destroy();
}

bool CursorOverlayManager::create(HINSTANCE hInst) {
    if (!classRegistered_) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = OverlayWndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = kOverlayClassName;
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }
        classRegistered_ = true;
    }

    if (!createSlot(hInst, right_)) {
        return false;
    }
    if (!createSlot(hInst, left_)) {
        destroySlot(right_);
        return false;
    }
    return true;
}

bool CursorOverlayManager::createSlot(HINSTANCE hInst, OverlayWindowSlot& slot) {
    slot.hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kOverlayClassName,
        L"",
        WS_POPUP,
        0, 0, 96, 96,
        nullptr, nullptr, hInst, nullptr);
    if (!slot.hwnd) {
        return false;
    }
    HDC screenDC = GetDC(nullptr);
    slot.memDC = CreateCompatibleDC(screenDC);
    ReleaseDC(nullptr, screenDC);
    return slot.memDC != nullptr;
}

void CursorOverlayManager::destroySlot(OverlayWindowSlot& slot) {
    if (slot.memDC) {
        if (slot.oldBmp) {
            SelectObject(slot.memDC, slot.oldBmp);
            slot.oldBmp = nullptr;
        }
        DeleteDC(slot.memDC);
        slot.memDC = nullptr;
    }
    if (slot.dib) {
        DeleteObject(slot.dib);
        slot.dib = nullptr;
    }
    if (slot.hwnd) {
        DestroyWindow(slot.hwnd);
        slot.hwnd = nullptr;
    }
    slot.canvasSize = 0;
    slot.visible = false;
}

void CursorOverlayManager::destroy() {
    destroySlot(left_);
    destroySlot(right_);
}

void CursorOverlayManager::ensureSurface(OverlayWindowSlot& slot, int canvasSize) {
    if (slot.canvasSize == canvasSize && slot.dib) {
        return;
    }
    if (slot.oldBmp) {
        SelectObject(slot.memDC, slot.oldBmp);
        slot.oldBmp = nullptr;
    }
    if (slot.dib) {
        DeleteObject(slot.dib);
        slot.dib = nullptr;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = canvasSize;
    bmi.bmiHeader.biHeight = -canvasSize;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDC = GetDC(nullptr);
    slot.dib = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screenDC);
    if (slot.dib) {
        slot.oldBmp = static_cast<HBITMAP>(SelectObject(slot.memDC, slot.dib));
        slot.canvasSize = canvasSize;
    }
}

CursorShape CursorOverlayManager::effectiveShape(CursorShape raw) const {
    if (!cfg_.autoCursorShape) {
        return CursorShape::Arrow;
    }
    if (!cfg_.isShapeEnabled(raw)) {
        return CursorShape::Arrow;
    }
    return raw;
}

void CursorOverlayManager::redrawSlot(Hand hand, OverlayWindowSlot& slot) {
    if (!slot.hwnd || !slot.memDC) {
        return;
    }
    const float dpiScale = std::max(1.0f, static_cast<float>(dpi_) / 96.0f);
    const float combinedScale = dpiScale * std::clamp(cfg_.cursorScale, 1.0f, 2.5f);
    const int canvasSize = ComputeCursorCanvasSize(combinedScale);
    ensureSurface(slot, canvasSize);
    if (!slot.dib) {
        return;
    }

    CursorRenderParams rp;
    rp.hand = hand;
    rp.shape = effectiveShape(slot.shape);
    rp.mirrored = (hand == Hand::Left) && cfg_.mirrorLeftCursor;
    rp.theme = cfg_.theme;
    rp.shapeTint = cfg_.shapeTintEnabled;
    rp.scale = combinedScale;
    rp.showBadge = cfg_.showHandBadge;
    rp.isPressed = slot.pressed;
    rp.spinnerDeg = spinnerDeg_;

    if (slot.ripple.active && cfg_.showClickRipple) {
        const ULONGLONG elapsed = GetTickCount64() - slot.ripple.startTick;
        if (elapsed >= kRippleDurationMs) {
            slot.ripple.active = false;
            rp.rippleProgress = -1.0f;
        } else {
            rp.rippleProgress = static_cast<float>(elapsed) / static_cast<float>(kRippleDurationMs);
            rp.ripplePrimary = slot.ripple.primary;
            rp.rippleBlocked = slot.ripple.blocked;
        }
    } else {
        rp.rippleProgress = -1.0f;
    }

    const RenderedCursor rc = RenderCursorToDIB(slot.memDC, canvasSize, rp);
    slot.hotspotX = rc.hotspotX;
    slot.hotspotY = rc.hotspotY;

    POINT dstPt{ slot.x - slot.hotspotX, slot.y - slot.hotspotY };
    SIZE  sz{ canvasSize, canvasSize };
    POINT srcPt{ 0, 0 };
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;

    HDC screenDC = GetDC(nullptr);
    UpdateLayeredWindow(slot.hwnd, screenDC, &dstPt, &sz, slot.memDC, &srcPt, 0, &bf, ULW_ALPHA);
    ReleaseDC(nullptr, screenDC);
}

void CursorOverlayManager::repositionSlot(OverlayWindowSlot& slot, bool raiseTopmost) {
    if (!slot.hwnd || !slot.visible) {
        return;
    }
    const UINT flags = SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER |
        (raiseTopmost ? 0 : SWP_NOZORDER);
    SetWindowPos(
        slot.hwnd,
        HWND_TOPMOST,
        slot.x - slot.hotspotX,
        slot.y - slot.hotspotY,
        0, 0,
        flags);
}

void CursorOverlayManager::applyConfig(const Config& cfg, int dpi) {
    cfg_ = cfg;
    dpi_ = (dpi > 0) ? dpi : 96;
    redrawSlot(Hand::Right, right_);
    redrawSlot(Hand::Left, left_);
    repositionSlot(right_, false);
    repositionSlot(left_, false);
}

void CursorOverlayManager::setVisible(bool showRight, bool showLeft) {
    auto updateVis = [](OverlayWindowSlot& slot, bool show) {
        if (!slot.hwnd) return;
        if (slot.visible == show) return;
        slot.visible = show;
        ShowWindow(slot.hwnd, show ? SW_SHOWNOACTIVATE : SW_HIDE);
        if (show) {
            SetWindowPos(
                slot.hwnd, HWND_TOPMOST,
                slot.x - slot.hotspotX, slot.y - slot.hotspotY,
                0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        }
    };
    updateVis(right_, showRight);
    updateVis(left_, showLeft);
}

void CursorOverlayManager::moveCursor(Hand hand, int x, int y, bool raiseTopmost) {
    OverlayWindowSlot& slot = (hand == Hand::Left) ? left_ : right_;
    slot.x = x;
    slot.y = y;
    repositionSlot(slot, raiseTopmost);
}

void CursorOverlayManager::setPressed(Hand hand, bool pressed) {
    OverlayWindowSlot& slot = (hand == Hand::Left) ? left_ : right_;
    if (slot.pressed == pressed) {
        return;
    }
    slot.pressed = pressed;
    redrawSlot(hand, slot);
}

void CursorOverlayManager::setShape(Hand hand, CursorShape shape) {
    OverlayWindowSlot& slot = (hand == Hand::Left) ? left_ : right_;
    const CursorShape oldEff = effectiveShape(slot.shape);
    slot.shape = shape;
    const CursorShape newEff = effectiveShape(shape);
    if (oldEff != newEff) {
        redrawSlot(hand, slot);
        repositionSlot(slot, false);
    }
}

void CursorOverlayManager::triggerRipple(const ClickVisualEvent& ev) {
    OverlayWindowSlot& slot = (ev.hand == Hand::Left) ? left_ : right_;
    slot.x = ev.x;
    slot.y = ev.y;
    slot.ripple.active = true;
    slot.ripple.primary = ev.isPrimary;
    slot.ripple.blocked = ev.blockedByOtherDrag;
    slot.ripple.startTick = GetTickCount64();
    redrawSlot(ev.hand, slot);
    repositionSlot(slot, true);
}

bool CursorOverlayManager::needsAnimationTimer() const {
    return right_.ripple.active || left_.ripple.active ||
        (right_.visible && IsSpinningShape(effectiveShape(right_.shape))) ||
        (left_.visible  && IsSpinningShape(effectiveShape(left_.shape)));
}

bool CursorOverlayManager::tickAnimations() {
    spinnerDeg_ = std::fmod(spinnerDeg_ + 16.0f, 360.0f);
    if (right_.ripple.active || (right_.visible && IsSpinningShape(effectiveShape(right_.shape)))) {
        redrawSlot(Hand::Right, right_);
    }
    if (left_.ripple.active || (left_.visible && IsSpinningShape(effectiveShape(left_.shape)))) {
        redrawSlot(Hand::Left, left_);
    }
    return needsAnimationTimer();
}

void CursorOverlayManager::ensureTopmost() {
    repositionSlot(right_, true);
    repositionSlot(left_, true);
}

} // namespace tc

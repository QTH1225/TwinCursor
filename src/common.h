#pragma once

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef OEMRESOURCE
#define OEMRESOURCE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <array>
#include <cstdint>
#include <string>

namespace tc {

inline constexpr wchar_t kAppName[] = L"TwinCursor";
inline constexpr wchar_t kAppTitle[] = L"TwinCursor — 双手镜像双鼠标";
inline constexpr wchar_t kAppVersion[] = L"2.0.0";
inline constexpr wchar_t kSingleInstanceMutex[] = L"Local\\TwinCursor_SingleInstance_v1";
inline constexpr wchar_t kCleanExitEventPrefix[] = L"Local\\TwinCursor_CleanExit_";

// Unique tag written to MOUSEINPUT::dwExtraInfo so our WH_MOUSE_LL hook passes
// through events synthesized by TwinCursor while suppressing physical mice.
inline constexpr ULONG_PTR kMagicExtraInfo = 0x5457494EULL; // "TWIN"

// Custom window messages
inline constexpr UINT WM_TC_TRAY          = WM_APP + 1;
inline constexpr UINT WM_TC_STATE_CHANGED = WM_APP + 2;
inline constexpr UINT WM_TC_CALIB_UPDATE  = WM_APP + 3;
inline constexpr UINT WM_TC_CLICK_RIPPLE  = WM_APP + 4;
inline constexpr UINT WM_TC_ACTIVITY      = WM_APP + 5;
inline constexpr UINT WM_TC_DEVICES_CHG   = WM_APP + 6;
inline constexpr UINT WM_TC_SHAPE_CHECK   = WM_APP + 7;

// Global hotkey IDs
enum HotkeyId : int {
    kHotkeyToggleDual    = 101, // Ctrl + Alt + M
    kHotkeySwapHands     = 102, // Ctrl + Alt + S
    kHotkeyTogglePreview = 103, // Ctrl + Alt + L
    kHotkeyCalibrate     = 104, // Ctrl + Alt + C
    kHotkeyQuit          = 105, // Ctrl + Alt + Q
    kHotkeyCancelCalib   = 106, // Temporary Esc while calibrating
};

enum class CursorTheme : int {
    DualTint = 0, // Right: sky-blue accent, Left: coral accent
    Classic  = 1, // Both classic white with crisp dark border
    Neon     = 2, // Right: cyan glow, Left: magenta glow
};

enum class UiAppearance : int {
    Light = 1, // Crisp airy light UI
    Dark  = 2, // Deep slate dark UI
};

enum class UiLang : int {
    Zh = 0, // 简体中文
    En = 1, // English
};

enum class SimultaneousMode : int {
    Preempt     = 0, // Pressing on the other hand cleanly releases previous drag & clicks immediately
    QueueTap    = 1, // Queues a tap from the other hand and executes it right after drag ends
    ProtectDrag = 2, // Blocks the other hand while dragging (strict drag protection)
};

enum class CursorShape : int {
    Arrow       = 0,
    IBeam       = 1,
    Hand        = 2,
    SizeWE      = 3,
    SizeNS      = 4,
    SizeNWSE    = 5,
    SizeNESW    = 6,
    SizeAll     = 7,
    Cross       = 8,
    Wait        = 9,
    AppStarting = 10,
    No          = 11,
    UpArrow     = 12,
};

inline constexpr int kCursorShapeCount = 13;
inline constexpr uint32_t kAllShapesMask = (1u << kCursorShapeCount) - 1u;

inline const wchar_t* CursorShapeDisplayName(CursorShape s, bool en = false) {
    switch (s) {
    case CursorShape::Arrow:       return en ? L"Arrow"          : L"常规箭头";
    case CursorShape::IBeam:       return en ? L"I-Beam"         : L"文本输入 I";
    case CursorShape::Hand:        return en ? L"Hand Pointer"   : L"链接手型";
    case CursorShape::SizeWE:      return en ? L"Resize ↔"       : L"水平缩放 ↔";
    case CursorShape::SizeNS:      return en ? L"Resize ↕"       : L"垂直缩放 ↕";
    case CursorShape::SizeNWSE:    return en ? L"Resize ↖↘"      : L"对角缩放 ↖↘";
    case CursorShape::SizeNESW:    return en ? L"Resize ↗↙"      : L"对角缩放 ↗↙";
    case CursorShape::SizeAll:     return en ? L"Move ✥"         : L"四向移动 ✥";
    case CursorShape::Cross:       return en ? L"Crosshair +"    : L"十字准星 +";
    case CursorShape::Wait:        return en ? L"Wait"           : L"等待加载";
    case CursorShape::AppStarting: return en ? L"Working"        : L"后台忙碌";
    case CursorShape::No:          return en ? L"Prohibited ⊘"   : L"禁止 ⊘";
    case CursorShape::UpArrow:     return en ? L"Up Arrow ↑"     : L"向上箭头 ↑";
    }
    return en ? L"Arrow" : L"常规箭头";
}

enum class Hand : int {
    None  = 0,
    Right = 1,
    Left  = 2,
};

enum class CalibrationPhase : int {
    Idle      = 0,
    WaitRight = 1, // Bind Right mouse device
    WaitLeft  = 2, // Bind Left mouse device
};

// Virtual screen bounds (supports multi-monitor with negative coords)
struct VirtualRect {
    int left   = 0;
    int top    = 0;
    int width  = 1920;
    int height = 1080;

    int right() const { return left + width - 1; }
    int bottom() const { return top + height - 1; }
};

struct Config {
    bool enabled              = false;
    bool leftPreviewMode      = false; // Single-mouse test mode (acts as Left mirrored mouse)
    bool swapLeftButtons      = true;  // Left mouse physical Right = OS Left (primary)
    bool swapLeftSideButtons  = false; // Optional X1 <-> X2 swap on Left mouse
    bool mirrorLeftCursor     = true;  // Left cursor horizontally mirrored (top-right tip)
    bool enableAcceleration   = false; // OFF by default for exact 1:1 parity across BLE/2.4G polling rates
    bool sameParamsForBoth    = true;  // When true, Left and Right share exact same sensitivity
    bool showClickRipple      = true;  // Expanding ripple ring on click
    bool showHandBadge        = true;  // Subtle L / R badge near cursor tail
    bool unboundFollowsRight  = true;  // Extra mouse / touchpad controls Right cursor as safety net
    bool autoCursorShape      = true;  // Switch I-beam, resize arrows, hand, etc. automatically
    bool shapeTintEnabled     = true;  // Tint non-arrow shapes with Left coral / Right blue accent
    uint32_t shapeEnabledMask = kAllShapesMask; // Bit i = allow CursorShape(i)

    float sensitivity         = 1.25f; // Shared / Right sensitivity [0.4, 3.0]
    float leftSensitivity     = 1.25f; // Independent Left sensitivity when sameParamsForBoth == false
    float cursorScale         = 1.25f; // [1.0, 2.5]
    CursorTheme theme         = CursorTheme::DualTint;
    UiAppearance uiAppearance = UiAppearance::Light;
    UiLang uiLang             = UiLang::Zh;
    SimultaneousMode simultaneousMode = SimultaneousMode::Preempt;

    // Persisted Raw Input device interface paths (RIDI_DEVICENAME)
    std::wstring rightDevicePath;
    std::wstring leftDevicePath;

    bool isShapeEnabled(CursorShape s) const {
        const int idx = static_cast<int>(s);
        if (idx <= 0 || idx >= kCursorShapeCount) return true; // Arrow always enabled
        return (shapeEnabledMask & (1u << idx)) != 0;
    }

    void setShapeEnabled(CursorShape s, bool on) {
        const int idx = static_cast<int>(s);
        if (idx <= 0 || idx >= kCursorShapeCount) return; // Arrow stays enabled
        if (on) {
            shapeEnabledMask |= (1u << idx);
        } else {
            shapeEnabledMask &= ~(1u << idx);
        }
    }
};

struct DeviceEntry {
    HANDLE       handle = nullptr;
    std::wstring devicePath;
    std::wstring friendlyName;
    std::wstring vidPid;
    Hand         role = Hand::None;
    bool         isPrecisionTouchpad = false;
    bool         isBluetooth = false;
};

struct ClickVisualEvent {
    Hand hand = Hand::Right;
    int  x = 0;
    int  y = 0;
    bool isPrimary = true;    // True for logical primary (OS Left button)
    bool isSecondary = false; // True for logical secondary (OS Right button)
    bool blockedByOtherDrag = false;
};

struct CalibrationSnapshot {
    CalibrationPhase phase = CalibrationPhase::Idle;
    std::wstring     rightPath;
    std::wstring     leftPath;
    int              progressPct = 0; // 0..100 for current device motion detection
    bool             justCompleted = false;
};

// Logical OS mouse buttons bitmask (what TwinCursor tracks as emitted DOWN to Windows)
enum MouseButtonBit : uint32_t {
    kBtnNone   = 0,
    kBtnLeft   = 1u << 0,
    kBtnRight  = 1u << 1,
    kBtnMiddle = 1u << 2,
    kBtnX1     = 1u << 3,
    kBtnX2     = 1u << 4,
};

// Normalize Raw Input device paths for case-insensitive comparison.
inline std::wstring NormalizeDevicePath(std::wstring p) {
    for (auto& ch : p) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return p;
}

} // namespace tc

#pragma once

#include "common.h"
#include <cstdint>
#include <string>
#include <vector>

namespace tc {

// Raw Input-like event passed to the pure DualMouseEngine (decoupled from Win32 APIs).
struct RawMousePacket {
    std::wstring deviceKey;        // Normalized device path (empty for synthetic -> ignored)
    bool         isAbsolute = false;
    bool         isVirtualDesktop = false;
    int          lastX = 0;
    int          lastY = 0;
    uint16_t     buttonFlags = 0;  // Matches Win32 RI_MOUSE_* flags
    int16_t      wheelDelta = 0;   // Matches Win32 usButtonData signed short
    uint64_t     timestampUs = 0;  // Monotonic microseconds (0 = no throttling / default dt)
};

// Concrete OS actions emitted by DualMouseEngine for the platform layer to execute via SendInput.
enum class OsActionKind {
    MoveAbsolute,
    ButtonDown,
    ButtonUp,
    WheelVertical,
    WheelHorizontal,
};

struct OsAction {
    OsActionKind   kind = OsActionKind::MoveAbsolute;
    int            x = 0;
    int            y = 0;
    MouseButtonBit button = kBtnNone;
    int            wheelDelta = 0;
};

struct EngineOutput {
    std::vector<OsAction>         actions;
    std::vector<ClickVisualEvent> visualEvents;
    bool                          movedRight = false;
    bool                          movedLeft = false;
    bool                          calibChanged = false;
    CalibrationSnapshot           calib;
    Hand                          activeHand = Hand::None;
};

struct CursorState {
    double       x = 0.0;
    double       y = 0.0;
    uint32_t     physicalButtons = kBtnNone;
    uint32_t     acceptedButtons = kBtnNone; // Buttons actually allowed to emit to OS
    uint64_t     lastPacketUs = 0;
    double       smoothedVel = 0.0;          // Time-normalized counts/ms for polling-rate-invariant accel
    bool         hasVelSample = false;
    std::wstring lastDevice;
};

struct QueuedTap {
    bool           valid = false;
    Hand           hand = Hand::None;
    MouseButtonBit logicalBtn = kBtnNone;
    int            x = 0;
    int            y = 0;
    uint64_t       queuedAtUs = 0;
};

// Pure, deterministic state machine for dual-mouse tracking, button mirroring,
// polling-rate-invariant motion, simultaneous click arbitration, and coordinate mapping.
class DualMouseEngine {
public:
    DualMouseEngine();

    void setVirtualScreen(const VirtualRect& rect);
    const VirtualRect& virtualScreen() const { return screen_; }

    void applyConfig(const Config& cfg);
    const Config& config() const { return cfg_; }

    // Positions both cursors nicely on the screen (e.g. Left at 35%, Right at 65%).
    void resetCursorPositions(int currentOsX, int currentOsY, bool hasBothCursors);

    // Explicitly assign device paths.
    void setDevicePaths(const std::wstring& rightPath, const std::wstring& leftPath);
    void swapDeviceAssignments();

    // Calibration workflow (step 1: Right mouse, step 2: Left mouse).
    void startCalibration();
    void cancelCalibration();
    CalibrationPhase calibrationPhase() const { return calibPhase_; }

    // Determines which hand a normalized deviceKey belongs to.
    Hand classifyDevice(const std::wstring& normalizedPath) const;

    // Processes one raw mouse packet and returns OS actions + visual feedback.
    EngineOutput processPacket(const RawMousePacket& pkt);

    // Releases all currently held OS buttons (call on disable, device removal, or exit).
    std::vector<OsAction> releaseAllButtons();

    // Releases buttons owned by a specific disconnected device path.
    std::vector<OsAction> handleDeviceRemoved(const std::wstring& normalizedPath);

    // Coordinates rounded to nearest pixel and clamped inside virtualScreen.
    int cursorX(Hand hand) const;
    int cursorY(Hand hand) const;

    uint32_t emittedButtons() const { return emittedButtons_; }
    Hand dragOwner() const { return dragOwner_; }
    uint32_t physicalButtons(Hand hand) const { return stateOf(hand).physicalButtons; }

    // Exact pixel -> [0, 65535] virtual desktop mapping for SendInput.
    static int toAbsoluteCoord(int pixel, int origin, int span);

    // Exact mirrored hotspot X for a bitmap of width canvasWidth.
    static int mirroredHotspotX(int normalHotspotX, int canvasWidth);

private:
    const CursorState& stateOf(Hand hand) const;
    CursorState& stateOf(Hand hand);
    MouseButtonBit mapButton(Hand hand, MouseButtonBit physical) const;
    void applyMotionDelta(CursorState& st, Hand hand, int dx, int dy, uint64_t timestampUs);
    void clampCursor(CursorState& st) const;
    void handleCalibrationInput(const RawMousePacket& pkt, EngineOutput& out);
    void handleButtonTransition(Hand hand, MouseButtonBit physicalBtn, bool isDown, uint64_t timestampUs, EngineOutput& out);
    void releaseHandButtonsInternal(Hand hand, EngineOutput& out);
    void flushQueuedTapIfReady(uint64_t nowUs, EngineOutput& out);
    void emitOsButton(MouseButtonBit logicalBtn, bool isDown, EngineOutput& out);
    void ensureOsCursorAt(Hand hand, EngineOutput& out);
    void ensureHoverCursorAt(Hand hand, uint64_t timestampUs, EngineOutput& out);

    VirtualRect screen_;
    Config      cfg_;

    CursorState right_;
    CursorState left_;

    Hand      dragOwner_ = Hand::None;
    uint32_t  emittedButtons_ = kBtnNone;
    int       lastOsWarpX_ = -1000000;
    int       lastOsWarpY_ = -1000000;
    bool      hasWarped_ = false;
    uint64_t  lastHoverWarpUs_ = 0;
    QueuedTap queuedTap_;

    // Calibration tracking
    CalibrationPhase calibPhase_ = CalibrationPhase::Idle;
    std::wstring     calibRightCandidate_;
    std::wstring     calibLeftCandidate_;
    std::wstring     calibActiveKey_;
    int              calibAccumDist_ = 0;
};

} // namespace tc

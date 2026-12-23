#include "core_logic.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace tc {

namespace {

constexpr int      kCalibMotionThreshold = 45;
constexpr uint64_t kHoverWarpIntervalUs  = 8000;    // ~125Hz max hidden-OS hover warps (overlay stays full rate)
constexpr uint64_t kQueuedTapExpiryUs    = 1500000; // 1.5s expiry for queued simultaneous taps

// Raw Input button flags (matching winuser.h RI_MOUSE_* values)
constexpr uint16_t kRiLeftDown    = 0x0001;
constexpr uint16_t kRiLeftUp      = 0x0002;
constexpr uint16_t kRiRightDown   = 0x0004;
constexpr uint16_t kRiRightUp     = 0x0008;
constexpr uint16_t kRiMiddleDown  = 0x0010;
constexpr uint16_t kRiMiddleUp    = 0x0020;
constexpr uint16_t kRiBtn4Down    = 0x0040;
constexpr uint16_t kRiBtn4Up      = 0x0080;
constexpr uint16_t kRiBtn5Down    = 0x0100;
constexpr uint16_t kRiBtn5Up      = 0x0200;
constexpr uint16_t kRiWheel       = 0x0400;
constexpr uint16_t kRiHWheel      = 0x0800;

constexpr uint16_t kRiAnyBtnDown =
    kRiLeftDown | kRiRightDown | kRiMiddleDown | kRiBtn4Down | kRiBtn5Down;

constexpr MouseButtonBit kAllMouseButtons[] = {
    kBtnLeft, kBtnRight, kBtnMiddle, kBtnX1, kBtnX2
};

} // namespace

DualMouseEngine::DualMouseEngine() {
    right_.x = 1248.0;
    right_.y = 540.0;
    left_.x  = 672.0;
    left_.y  = 540.0;
}

void DualMouseEngine::setVirtualScreen(const VirtualRect& rect) {
    screen_.left   = rect.left;
    screen_.top    = rect.top;
    screen_.width  = std::max(1, rect.width);
    screen_.height = std::max(1, rect.height);
    clampCursor(right_);
    clampCursor(left_);
}

void DualMouseEngine::applyConfig(const Config& cfg) {
    cfg_ = cfg;
    cfg_.rightDevicePath = NormalizeDevicePath(cfg_.rightDevicePath);
    cfg_.leftDevicePath  = NormalizeDevicePath(cfg_.leftDevicePath);
    cfg_.sensitivity     = std::clamp(cfg_.sensitivity, 0.4f, 3.0f);
    cfg_.leftSensitivity = std::clamp(cfg_.leftSensitivity, 0.4f, 3.0f);
    if (cfg_.sameParamsForBoth) {
        cfg_.leftSensitivity = cfg_.sensitivity;
    }
    cfg_.cursorScale     = std::clamp(cfg_.cursorScale, 1.0f, 2.5f);
    if (cfg_.simultaneousMode != SimultaneousMode::QueueTap) {
        queuedTap_.valid = false;
    }
}

void DualMouseEngine::resetCursorPositions(int currentOsX, int currentOsY, bool hasBothCursors) {
    right_.lastPacketUs = 0;
    right_.smoothedVel  = 0.0;
    right_.hasVelSample = false;
    left_.lastPacketUs  = 0;
    left_.smoothedVel   = 0.0;
    left_.hasVelSample  = false;
    lastHoverWarpUs_    = 0;
    queuedTap_.valid    = false;

    if (cfg_.leftPreviewMode && !hasBothCursors) {
        left_.x = static_cast<double>(currentOsX);
        left_.y = static_cast<double>(currentOsY);
        clampCursor(left_);
        right_.x = static_cast<double>(screen_.left + screen_.width * 65 / 100);
        right_.y = static_cast<double>(screen_.top + screen_.height / 2);
        clampCursor(right_);
        hasWarped_ = false;
        return;
    }

    right_.x = static_cast<double>(currentOsX);
    right_.y = static_cast<double>(currentOsY);
    clampCursor(right_);

    int lx = screen_.left + screen_.width * 35 / 100;
    int ly = screen_.top + screen_.height / 2;
    if (std::abs(lx - currentOsX) < 120 && std::abs(ly - currentOsY) < 120) {
        lx = std::max(screen_.left + 80, currentOsX - 240);
    }
    left_.x = static_cast<double>(lx);
    left_.y = static_cast<double>(ly);
    clampCursor(left_);
    hasWarped_ = false;
}

void DualMouseEngine::setDevicePaths(const std::wstring& rightPath, const std::wstring& leftPath) {
    cfg_.rightDevicePath = NormalizeDevicePath(rightPath);
    cfg_.leftDevicePath  = NormalizeDevicePath(leftPath);
}

void DualMouseEngine::swapDeviceAssignments() {
    std::swap(cfg_.rightDevicePath, cfg_.leftDevicePath);
    std::swap(right_.x, left_.x);
    std::swap(right_.y, left_.y);
    right_.lastPacketUs = 0;
    right_.smoothedVel  = 0.0;
    right_.hasVelSample = false;
    left_.lastPacketUs  = 0;
    left_.smoothedVel   = 0.0;
    left_.hasVelSample  = false;
    hasWarped_ = false;
    queuedTap_.valid = false;
}

void DualMouseEngine::startCalibration() {
    calibPhase_ = CalibrationPhase::WaitRight;
    calibRightCandidate_.clear();
    calibLeftCandidate_.clear();
    calibActiveKey_.clear();
    calibAccumDist_ = 0;
    queuedTap_.valid = false;
}

void DualMouseEngine::cancelCalibration() {
    calibPhase_ = CalibrationPhase::Idle;
    calibRightCandidate_.clear();
    calibLeftCandidate_.clear();
    calibActiveKey_.clear();
    calibAccumDist_ = 0;
}

Hand DualMouseEngine::classifyDevice(const std::wstring& normalizedPath) const {
    if (normalizedPath.empty()) {
        return Hand::None;
    }
    if (cfg_.leftPreviewMode) {
        return Hand::Left;
    }
    if (!cfg_.leftDevicePath.empty() && normalizedPath == cfg_.leftDevicePath) {
        return Hand::Left;
    }
    if (!cfg_.rightDevicePath.empty() && normalizedPath == cfg_.rightDevicePath) {
        return Hand::Right;
    }
    if (cfg_.unboundFollowsRight) {
        return Hand::Right;
    }
    return Hand::None;
}

const CursorState& DualMouseEngine::stateOf(Hand hand) const {
    return (hand == Hand::Left) ? left_ : right_;
}

CursorState& DualMouseEngine::stateOf(Hand hand) {
    return (hand == Hand::Left) ? left_ : right_;
}

MouseButtonBit DualMouseEngine::mapButton(Hand hand, MouseButtonBit physical) const {
    if (hand != Hand::Left) {
        return physical;
    }

    if (cfg_.swapLeftButtons) {
        if (physical == kBtnLeft)  return kBtnRight;
        if (physical == kBtnRight) return kBtnLeft;
    }
    if (cfg_.swapLeftSideButtons) {
        if (physical == kBtnX1) return kBtnX2;
        if (physical == kBtnX2) return kBtnX1;
    }
    return physical;
}

void DualMouseEngine::clampCursor(CursorState& st) const {
    const double minX = static_cast<double>(screen_.left);
    const double minY = static_cast<double>(screen_.top);
    const double maxX = static_cast<double>(screen_.right());
    const double maxY = static_cast<double>(screen_.bottom());
    st.x = std::clamp(st.x, minX, maxX);
    st.y = std::clamp(st.y, minY, maxY);
}

void DualMouseEngine::applyMotionDelta(CursorState& st, Hand hand, int dx, int dy, uint64_t timestampUs) {
    if (dx == 0 && dy == 0) {
        return;
    }

    const float baseSens = (hand == Hand::Left && !cfg_.sameParamsForBoth)
        ? cfg_.leftSensitivity
        : cfg_.sensitivity;
    double gain = static_cast<double>(baseSens);

    if (cfg_.enableAcceleration) {
        // Time-normalized velocity (counts / ms) so 125Hz Bluetooth and 1000Hz 2.4G/USB mice
        // produce the EXACT same acceleration curve at equal physical hand speed.
        // Do NOT seed velocity from an arbitrary fake dt on the idle-wakeup packet (which would
        // unfairly penalize 1000Hz mice whose single-packet dx is 8x smaller than 125Hz mice).
        bool haveRealDt = false;
        double dtMs = 8.0;
        if (timestampUs > 0 && st.lastPacketUs > 0 && timestampUs > st.lastPacketUs) {
            const double rawDtMs = static_cast<double>(timestampUs - st.lastPacketUs) / 1000.0;
            if (rawDtMs <= 80.0) {
                dtMs = std::clamp(rawDtMs, 0.5, 40.0);
                haveRealDt = true;
            } else {
                st.hasVelSample = false;
            }
        }

        if (haveRealDt) {
            const double instVel = std::hypot(static_cast<double>(dx), static_cast<double>(dy)) / dtMs;
            if (!st.hasVelSample) {
                st.smoothedVel = instVel;
                st.hasVelSample = true;
            } else {
                const double alpha = 1.0 - std::exp(-dtMs / 16.0);
                st.smoothedVel += alpha * (instVel - st.smoothedVel);
            }

            const double v = st.smoothedVel;
            if (v <= 0.35) {
                gain *= 0.90;
            } else {
                const double boost = std::min(1.10, (v - 0.35) * 0.22);
                gain *= (0.90 + boost);
            }
        }
    }

    if (timestampUs > 0) {
        st.lastPacketUs = timestampUs;
    }

    st.x += static_cast<double>(dx) * gain;
    st.y += static_cast<double>(dy) * gain;
    clampCursor(st);
}

void DualMouseEngine::ensureOsCursorAt(Hand hand, EngineOutput& out) {
    const int x = cursorX(hand);
    const int y = cursorY(hand);
    if (!hasWarped_ || x != lastOsWarpX_ || y != lastOsWarpY_) {
        OsAction move;
        move.kind = OsActionKind::MoveAbsolute;
        move.x = x;
        move.y = y;
        out.actions.push_back(move);
        lastOsWarpX_ = x;
        lastOsWarpY_ = y;
        hasWarped_ = true;
    }
}

void DualMouseEngine::ensureHoverCursorAt(Hand hand, uint64_t timestampUs, EngineOutput& out) {
    if (dragOwner_ == hand || timestampUs == 0 || lastHoverWarpUs_ == 0 ||
        timestampUs < lastHoverWarpUs_ || (timestampUs - lastHoverWarpUs_) >= kHoverWarpIntervalUs) {
        ensureOsCursorAt(hand, out);
        if (timestampUs > 0) {
            lastHoverWarpUs_ = timestampUs;
        }
    }
}

void DualMouseEngine::emitOsButton(MouseButtonBit logicalBtn, bool isDown, EngineOutput& out) {
    if (logicalBtn == kBtnNone) {
        return;
    }
    if (isDown) {
        if ((emittedButtons_ & logicalBtn) != 0) {
            return; // Already held down at OS level
        }
        emittedButtons_ |= logicalBtn;
        OsAction act;
        act.kind = OsActionKind::ButtonDown;
        act.button = logicalBtn;
        act.x = lastOsWarpX_;
        act.y = lastOsWarpY_;
        out.actions.push_back(act);
    } else {
        if ((emittedButtons_ & logicalBtn) == 0) {
            return; // Not currently held down at OS level
        }
        emittedButtons_ &= ~logicalBtn;
        OsAction act;
        act.kind = OsActionKind::ButtonUp;
        act.button = logicalBtn;
        act.x = lastOsWarpX_;
        act.y = lastOsWarpY_;
        out.actions.push_back(act);
    }
}

void DualMouseEngine::releaseHandButtonsInternal(Hand hand, EngineOutput& out) {
    CursorState& st = stateOf(hand);
    for (MouseButtonBit phys : kAllMouseButtons) {
        if ((st.acceptedButtons & phys) != 0) {
            const MouseButtonBit logical = mapButton(hand, phys);
            emitOsButton(logical, false, out);
        }
    }
    st.acceptedButtons = kBtnNone;
    if (dragOwner_ == hand) {
        dragOwner_ = Hand::None;
    }
}

void DualMouseEngine::flushQueuedTapIfReady(uint64_t nowUs, EngineOutput& out) {
    if (!queuedTap_.valid || dragOwner_ != Hand::None) {
        return;
    }
    if (nowUs > 0 && queuedTap_.queuedAtUs > 0 && nowUs > queuedTap_.queuedAtUs &&
        (nowUs - queuedTap_.queuedAtUs) > kQueuedTapExpiryUs) {
        queuedTap_.valid = false;
        return;
    }

    const QueuedTap tap = queuedTap_;
    queuedTap_.valid = false;

    OsAction move;
    move.kind = OsActionKind::MoveAbsolute;
    move.x = tap.x;
    move.y = tap.y;
    out.actions.push_back(move);
    lastOsWarpX_ = tap.x;
    lastOsWarpY_ = tap.y;
    hasWarped_ = true;

    OsAction down;
    down.kind = OsActionKind::ButtonDown;
    down.button = tap.logicalBtn;
    down.x = tap.x;
    down.y = tap.y;
    out.actions.push_back(down);

    OsAction up;
    up.kind = OsActionKind::ButtonUp;
    up.button = tap.logicalBtn;
    up.x = tap.x;
    up.y = tap.y;
    out.actions.push_back(up);

    ClickVisualEvent vis;
    vis.hand = tap.hand;
    vis.x = tap.x;
    vis.y = tap.y;
    vis.isPrimary = (tap.logicalBtn == kBtnLeft);
    vis.isSecondary = (tap.logicalBtn == kBtnRight);
    out.visualEvents.push_back(vis);
}

void DualMouseEngine::handleButtonTransition(
    Hand hand,
    MouseButtonBit physicalBtn,
    bool isDown,
    uint64_t timestampUs,
    EngineOutput& out) {
    CursorState& st = stateOf(hand);

    if (isDown) {
        st.physicalButtons |= physicalBtn;

        if (dragOwner_ != Hand::None && dragOwner_ != hand) {
            if (cfg_.simultaneousMode == SimultaneousMode::Preempt) {
                // Cleanly release the previous hand's OS buttons and immediately execute this click.
                releaseHandButtonsInternal(dragOwner_, out);
            } else if (cfg_.simultaneousMode == SimultaneousMode::QueueTap) {
                // Queue a single tap to fire the moment the other hand releases.
                queuedTap_.valid = true;
                queuedTap_.hand = hand;
                queuedTap_.logicalBtn = mapButton(hand, physicalBtn);
                queuedTap_.x = cursorX(hand);
                queuedTap_.y = cursorY(hand);
                queuedTap_.queuedAtUs = timestampUs;

                ClickVisualEvent vis;
                vis.hand = hand;
                vis.x = cursorX(hand);
                vis.y = cursorY(hand);
                vis.blockedByOtherDrag = true;
                out.visualEvents.push_back(vis);
                return;
            } else {
                // ProtectDrag: suppress conflicting clicks while dragging.
                ClickVisualEvent vis;
                vis.hand = hand;
                vis.x = cursorX(hand);
                vis.y = cursorY(hand);
                vis.blockedByOtherDrag = true;
                out.visualEvents.push_back(vis);
                return;
            }
        }

        if (dragOwner_ == Hand::None) {
            dragOwner_ = hand;
        }

        st.acceptedButtons |= physicalBtn;
        ensureOsCursorAt(hand, out);

        const MouseButtonBit logicalBtn = mapButton(hand, physicalBtn);
        emitOsButton(logicalBtn, true, out);

        ClickVisualEvent vis;
        vis.hand = hand;
        vis.x = cursorX(hand);
        vis.y = cursorY(hand);
        vis.isPrimary = (logicalBtn == kBtnLeft);
        vis.isSecondary = (logicalBtn == kBtnRight);
        out.visualEvents.push_back(vis);
    } else {
        st.physicalButtons &= ~physicalBtn;
        if ((st.acceptedButtons & physicalBtn) != 0) {
            st.acceptedButtons &= ~physicalBtn;
            const MouseButtonBit logicalBtn = mapButton(hand, physicalBtn);
            emitOsButton(logicalBtn, false, out);
        }
        if (dragOwner_ == hand && st.acceptedButtons == kBtnNone) {
            dragOwner_ = Hand::None;
            flushQueuedTapIfReady(timestampUs, out);
        }
    }
}

void DualMouseEngine::handleCalibrationInput(const RawMousePacket& pkt, EngineOutput& out) {
    if (pkt.deviceKey.empty()) {
        return;
    }

    if (calibPhase_ == CalibrationPhase::WaitLeft && pkt.deviceKey == calibRightCandidate_) {
        return;
    }

    if (calibActiveKey_ != pkt.deviceKey) {
        calibActiveKey_ = pkt.deviceKey;
        calibAccumDist_ = 0;
    }

    const int dist = pkt.isAbsolute
        ? 0
        : (std::abs(pkt.lastX) + std::abs(pkt.lastY));
    calibAccumDist_ += dist;

    const bool clicked = (pkt.buttonFlags & kRiAnyBtnDown) != 0;
    const int pct = clicked
        ? 100
        : std::clamp(calibAccumDist_ * 100 / kCalibMotionThreshold, 0, 100);

    out.calibChanged = true;
    out.calib.phase = calibPhase_;
    out.calib.rightPath = calibRightCandidate_;
    out.calib.leftPath = calibLeftCandidate_;
    out.calib.progressPct = pct;

    if (clicked || calibAccumDist_ >= kCalibMotionThreshold) {
        if (calibPhase_ == CalibrationPhase::WaitRight) {
            calibRightCandidate_ = pkt.deviceKey;
            calibPhase_ = CalibrationPhase::WaitLeft;
            calibActiveKey_.clear();
            calibAccumDist_ = 0;
            out.calib.phase = CalibrationPhase::WaitLeft;
            out.calib.rightPath = calibRightCandidate_;
            out.calib.progressPct = 0;
        } else if (calibPhase_ == CalibrationPhase::WaitLeft) {
            calibLeftCandidate_ = pkt.deviceKey;
            cfg_.rightDevicePath = calibRightCandidate_;
            cfg_.leftDevicePath = calibLeftCandidate_;
            calibPhase_ = CalibrationPhase::Idle;
            calibActiveKey_.clear();
            calibAccumDist_ = 0;
            out.calib.phase = CalibrationPhase::Idle;
            out.calib.rightPath = cfg_.rightDevicePath;
            out.calib.leftPath = cfg_.leftDevicePath;
            out.calib.progressPct = 100;
            out.calib.justCompleted = true;
        }
    }
}

EngineOutput DualMouseEngine::processPacket(const RawMousePacket& pkt) {
    EngineOutput out;

    // Crucial safety invariant: ignore synthetic events (empty deviceKey / hDevice == NULL)
    if (pkt.deviceKey.empty()) {
        return out;
    }

    if (calibPhase_ != CalibrationPhase::Idle) {
        handleCalibrationInput(pkt, out);
        return out;
    }

    const Hand hand = classifyDevice(pkt.deviceKey);
    if (hand == Hand::None) {
        return out;
    }

    out.activeHand = hand;
    CursorState& st = stateOf(hand);
    st.lastDevice = pkt.deviceKey;

    const double prevX = st.x;
    const double prevY = st.y;

    // 1. Apply movement (relative or absolute touchpad/tablet report)
    if (pkt.isAbsolute) {
        if (pkt.lastX != 0 || pkt.lastY != 0) {
            const double normX = std::clamp(static_cast<double>(pkt.lastX) / 65535.0, 0.0, 1.0);
            const double normY = std::clamp(static_cast<double>(pkt.lastY) / 65535.0, 0.0, 1.0);
            if (pkt.isVirtualDesktop) {
                st.x = static_cast<double>(screen_.left) + normX * static_cast<double>(std::max(1, screen_.width - 1));
                st.y = static_cast<double>(screen_.top)  + normY * static_cast<double>(std::max(1, screen_.height - 1));
            } else {
                st.x = normX * static_cast<double>(std::max(1, screen_.width - 1));
                st.y = normY * static_cast<double>(std::max(1, screen_.height - 1));
            }
            clampCursor(st);
        }
    } else if (pkt.lastX != 0 || pkt.lastY != 0) {
        applyMotionDelta(st, hand, pkt.lastX, pkt.lastY, pkt.timestampUs);
    }

    const bool moved = (std::lround(st.x) != std::lround(prevX)) ||
                       (std::lround(st.y) != std::lround(prevY));
    if (moved) {
        if (hand == Hand::Right) out.movedRight = true;
        if (hand == Hand::Left)  out.movedLeft = true;

        if (dragOwner_ == hand) {
            // Dragging: always warp hidden OS cursor immediately with zero throttling.
            ensureOsCursorAt(hand, out);
        } else if (dragOwner_ == Hand::None) {
            // Pure hover: throttle SendInput warps (~125Hz) so 1000Hz mice never starve the queue.
            ensureHoverCursorAt(hand, pkt.timestampUs, out);
        }
    }

    // 2. Apply button transitions (always warp pixel-exact before click)
    const uint16_t f = pkt.buttonFlags;
    if (f & kRiLeftDown)   handleButtonTransition(hand, kBtnLeft,   true,  pkt.timestampUs, out);
    if (f & kRiLeftUp)     handleButtonTransition(hand, kBtnLeft,   false, pkt.timestampUs, out);
    if (f & kRiRightDown)  handleButtonTransition(hand, kBtnRight,  true,  pkt.timestampUs, out);
    if (f & kRiRightUp)    handleButtonTransition(hand, kBtnRight,  false, pkt.timestampUs, out);
    if (f & kRiMiddleDown) handleButtonTransition(hand, kBtnMiddle, true,  pkt.timestampUs, out);
    if (f & kRiMiddleUp)   handleButtonTransition(hand, kBtnMiddle, false, pkt.timestampUs, out);
    if (f & kRiBtn4Down)   handleButtonTransition(hand, kBtnX1,     true,  pkt.timestampUs, out);
    if (f & kRiBtn4Up)     handleButtonTransition(hand, kBtnX1,     false, pkt.timestampUs, out);
    if (f & kRiBtn5Down)   handleButtonTransition(hand, kBtnX2,     true,  pkt.timestampUs, out);
    if (f & kRiBtn5Up)     handleButtonTransition(hand, kBtnX2,     false, pkt.timestampUs, out);

    // 3. Apply scroll wheel events (targets whichever cursor scrolled if no active drag)
    if ((f & kRiWheel) || (f & kRiHWheel)) {
        if (dragOwner_ == Hand::None || dragOwner_ == hand) {
            ensureOsCursorAt(hand, out);
            if (f & kRiWheel) {
                OsAction w;
                w.kind = OsActionKind::WheelVertical;
                w.wheelDelta = pkt.wheelDelta;
                w.x = lastOsWarpX_;
                w.y = lastOsWarpY_;
                out.actions.push_back(w);
            }
            if (f & kRiHWheel) {
                OsAction hw;
                hw.kind = OsActionKind::WheelHorizontal;
                hw.wheelDelta = pkt.wheelDelta;
                hw.x = lastOsWarpX_;
                hw.y = lastOsWarpY_;
                out.actions.push_back(hw);
            }
        }
    }

    return out;
}

std::vector<OsAction> DualMouseEngine::releaseAllButtons() {
    std::vector<OsAction> acts;
    for (MouseButtonBit bit : kAllMouseButtons) {
        if ((emittedButtons_ & bit) != 0) {
            OsAction act;
            act.kind = OsActionKind::ButtonUp;
            act.button = bit;
            act.x = lastOsWarpX_;
            act.y = lastOsWarpY_;
            acts.push_back(act);
        }
    }
    emittedButtons_ = kBtnNone;
    right_.physicalButtons = kBtnNone;
    right_.acceptedButtons = kBtnNone;
    left_.physicalButtons  = kBtnNone;
    left_.acceptedButtons  = kBtnNone;
    dragOwner_ = Hand::None;
    queuedTap_.valid = false;
    return acts;
}

std::vector<OsAction> DualMouseEngine::handleDeviceRemoved(const std::wstring& normalizedPath) {
    std::vector<OsAction> acts;
    auto flushHand = [&](Hand hand) {
        CursorState& st = stateOf(hand);
        if (st.lastDevice != normalizedPath) {
            return;
        }
        for (MouseButtonBit phys : kAllMouseButtons) {
            if ((st.acceptedButtons & phys) != 0) {
                const MouseButtonBit logical = mapButton(hand, phys);
                if ((emittedButtons_ & logical) != 0) {
                    emittedButtons_ &= ~logical;
                    OsAction act;
                    act.kind = OsActionKind::ButtonUp;
                    act.button = logical;
                    act.x = lastOsWarpX_;
                    act.y = lastOsWarpY_;
                    acts.push_back(act);
                }
            }
        }
        st.physicalButtons = kBtnNone;
        st.acceptedButtons = kBtnNone;
        st.lastDevice.clear();
        if (dragOwner_ == hand) {
            dragOwner_ = Hand::None;
        }
        if (queuedTap_.valid && queuedTap_.hand == hand) {
            queuedTap_.valid = false;
        }
    };
    flushHand(Hand::Right);
    flushHand(Hand::Left);
    return acts;
}

int DualMouseEngine::cursorX(Hand hand) const {
    const CursorState& st = stateOf(hand);
    return std::clamp(static_cast<int>(std::lround(st.x)), screen_.left, screen_.right());
}

int DualMouseEngine::cursorY(Hand hand) const {
    const CursorState& st = stateOf(hand);
    return std::clamp(static_cast<int>(std::lround(st.y)), screen_.top, screen_.bottom());
}

int DualMouseEngine::toAbsoluteCoord(int pixel, int origin, int span) {
    if (span <= 1) {
        return 0;
    }
    const long long rel = std::clamp(static_cast<long long>(pixel - origin), 0LL, static_cast<long long>(span - 1));
    const long long mapped = (rel * 65536LL + 32768LL) / static_cast<long long>(span);
    return static_cast<int>(std::clamp(mapped, 0LL, 65535LL));
}

int DualMouseEngine::mirroredHotspotX(int normalHotspotX, int canvasWidth) {
    if (canvasWidth <= 1) {
        return 0;
    }
    return std::clamp(canvasWidth - 1 - normalHotspotX, 0, canvasWidth - 1);
}

} // namespace tc

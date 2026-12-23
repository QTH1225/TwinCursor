#include "core_logic.h"
#include "config_store.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failed = 0;
int g_passed = 0;

void Check(bool cond, const char* expr, int line) {
    if (cond) {
        ++g_passed;
    } else {
        ++g_failed;
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
    }
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

constexpr uint16_t kRiLeftDown   = 0x0001;
constexpr uint16_t kRiLeftUp     = 0x0002;
constexpr uint16_t kRiRightDown  = 0x0004;
constexpr uint16_t kRiRightUp    = 0x0008;
constexpr uint16_t kRiBtn4Down   = 0x0040;
constexpr uint16_t kRiBtn4Up     = 0x0080;
constexpr uint16_t kRiBtn5Down   = 0x0100;
constexpr uint16_t kRiBtn5Up     = 0x0200;
constexpr uint16_t kRiWheel      = 0x0400;

tc::Config BaseConfig() {
    tc::Config cfg;
    cfg.enabled = true;
    cfg.leftPreviewMode = false;
    cfg.swapLeftButtons = true;
    cfg.swapLeftSideButtons = false;
    cfg.mirrorLeftCursor = true;
    cfg.enableAcceleration = false;
    cfg.sensitivity = 1.0f;
    cfg.unboundFollowsRight = true;
    cfg.rightDevicePath = L"\\\\?\\hid#vid_046d&pid_right#1";
    cfg.leftDevicePath  = L"\\\\?\\hid#vid_046d&pid_left#2";
    return cfg;
}

void TestLeftButtonMirrorSwap() {
    tc::DualMouseEngine eng;
    eng.setVirtualScreen({ 0, 0, 1920, 1080 });
    eng.applyConfig(BaseConfig());
    eng.resetCursorPositions(1200, 500, true);

    // Left mouse physical RIGHT button DOWN -> must emit OS LEFT button DOWN (primary!)
    tc::RawMousePacket p1;
    p1.deviceKey = L"\\\\?\\hid#vid_046d&pid_left#2";
    p1.buttonFlags = kRiRightDown;
    auto o1 = eng.processPacket(p1);
    CHECK(o1.actions.size() == 2); // MoveAbsolute + ButtonDown
    CHECK(o1.actions[0].kind == tc::OsActionKind::MoveAbsolute);
    CHECK(o1.actions[1].kind == tc::OsActionKind::ButtonDown);
    CHECK(o1.actions[1].button == tc::kBtnLeft);
    CHECK(o1.visualEvents.size() == 1);
    CHECK(o1.visualEvents[0].hand == tc::Hand::Left);
    CHECK(o1.visualEvents[0].isPrimary == true);
    CHECK(o1.visualEvents[0].isSecondary == false);
    CHECK(eng.emittedButtons() == tc::kBtnLeft);

    // Left mouse physical RIGHT button UP -> OS LEFT button UP
    tc::RawMousePacket p2;
    p2.deviceKey = p1.deviceKey;
    p2.buttonFlags = kRiRightUp;
    auto o2 = eng.processPacket(p2);
    CHECK(o2.actions.size() == 1);
    CHECK(o2.actions[0].kind == tc::OsActionKind::ButtonUp);
    CHECK(o2.actions[0].button == tc::kBtnLeft);
    CHECK(eng.emittedButtons() == tc::kBtnNone);

    // Left mouse physical LEFT button DOWN -> OS RIGHT button DOWN (context menu!)
    tc::RawMousePacket p3;
    p3.deviceKey = p1.deviceKey;
    p3.buttonFlags = kRiLeftDown;
    auto o3 = eng.processPacket(p3);
    CHECK(o3.actions.size() == 1); // OS cursor is already at Left's position
    CHECK(o3.actions[0].kind == tc::OsActionKind::ButtonDown);
    CHECK(o3.actions[0].button == tc::kBtnRight);
    CHECK(o3.visualEvents[0].isSecondary == true);

    // Release
    tc::RawMousePacket p4;
    p4.deviceKey = p1.deviceKey;
    p4.buttonFlags = kRiLeftUp;
    auto o4 = eng.processPacket(p4);
    CHECK(o4.actions.size() == 1);
    CHECK(o4.actions[0].button == tc::kBtnRight);
    CHECK(eng.emittedButtons() == tc::kBtnNone);

    // Right mouse physical LEFT button DOWN -> still OS LEFT button DOWN (no swap!)
    tc::RawMousePacket p5;
    p5.deviceKey = L"\\\\?\\hid#vid_046d&pid_right#1";
    p5.buttonFlags = kRiLeftDown;
    auto o5 = eng.processPacket(p5);
    CHECK(o5.actions.size() == 2); // Warps from Left to Right + ButtonDown
    CHECK(o5.actions[0].kind == tc::OsActionKind::MoveAbsolute);
    CHECK(o5.actions[0].x == 1200);
    CHECK(o5.actions[1].button == tc::kBtnLeft);
    CHECK(o5.visualEvents[0].hand == tc::Hand::Right);
    CHECK(o5.visualEvents[0].isPrimary == true);
}

void TestLeftSideButtonSwapOption() {
    tc::DualMouseEngine eng;
    tc::Config cfg = BaseConfig();
    cfg.swapLeftSideButtons = true;
    eng.applyConfig(cfg);
    eng.resetCursorPositions(1000, 500, true);

    tc::RawMousePacket down;
    down.deviceKey = cfg.leftDevicePath;
    down.buttonFlags = kRiBtn4Down;
    auto o = eng.processPacket(down);
    CHECK(o.actions.back().kind == tc::OsActionKind::ButtonDown);
    CHECK(o.actions.back().button == tc::kBtnX2);

    tc::RawMousePacket up;
    up.deviceKey = cfg.leftDevicePath;
    up.buttonFlags = kRiBtn4Up;
    auto o2 = eng.processPacket(up);
    CHECK(o2.actions.back().kind == tc::OsActionKind::ButtonUp);
    CHECK(o2.actions.back().button == tc::kBtnX2);

    // Btn5 -> X1
    tc::RawMousePacket down5;
    down5.deviceKey = cfg.leftDevicePath;
    down5.buttonFlags = kRiBtn5Down;
    auto o3 = eng.processPacket(down5);
    CHECK(o3.actions.back().button == tc::kBtnX1);
}

void TestIndependentMovementAndDragArbitration() {
    tc::DualMouseEngine eng;
    eng.setVirtualScreen({ 0, 0, 1920, 1080 });
    tc::Config cfg = BaseConfig();
    cfg.simultaneousMode = tc::SimultaneousMode::ProtectDrag;
    eng.applyConfig(cfg);
    eng.resetCursorPositions(1400, 600, true);
    const int initLX = eng.cursorX(tc::Hand::Left);
    const int initLY = eng.cursorY(tc::Hand::Left);

    // Right starts dragging with Left button
    tc::RawMousePacket rDown;
    rDown.deviceKey = BaseConfig().rightDevicePath;
    rDown.buttonFlags = kRiLeftDown;
    eng.processPacket(rDown);
    CHECK(eng.dragOwner() == tc::Hand::Right);

    // While Right drags, Left moves: Left overlay moves, but OS cursor does NOT get hijacked!
    tc::RawMousePacket lMove;
    lMove.deviceKey = BaseConfig().leftDevicePath;
    lMove.lastX = 40;
    lMove.lastY = -20;
    auto oMove = eng.processPacket(lMove);
    CHECK(oMove.movedLeft == true);
    CHECK(oMove.movedRight == false);
    CHECK(oMove.actions.empty()); // Did not warp hidden OS cursor!
    CHECK(eng.cursorX(tc::Hand::Left) == initLX + 40);
    CHECK(eng.cursorY(tc::Hand::Left) == initLY - 20);
    CHECK(eng.cursorX(tc::Hand::Right) == 1400);

    // While Right drags, Left attempts to click -> blocked cleanly with visual flag, no OS click emitted
    tc::RawMousePacket lClick;
    lClick.deviceKey = BaseConfig().leftDevicePath;
    lClick.buttonFlags = kRiRightDown;
    auto oBlk = eng.processPacket(lClick);
    CHECK(oBlk.actions.empty());
    CHECK(oBlk.visualEvents.size() == 1);
    CHECK(oBlk.visualEvents[0].blockedByOtherDrag == true);
    CHECK(eng.emittedButtons() == tc::kBtnLeft); // Still only Right's drag

    // Left releases its blocked button -> no stray OS UP sent!
    tc::RawMousePacket lRel;
    lRel.deviceKey = BaseConfig().leftDevicePath;
    lRel.buttonFlags = kRiRightUp;
    auto oRel = eng.processPacket(lRel);
    CHECK(oRel.actions.empty());
    CHECK(eng.emittedButtons() == tc::kBtnLeft);

    // Right moves while dragging -> OS cursor follows Right
    tc::RawMousePacket rMove;
    rMove.deviceKey = BaseConfig().rightDevicePath;
    rMove.lastX = 50;
    rMove.lastY = 30;
    auto oR = eng.processPacket(rMove);
    CHECK(oR.actions.size() == 1);
    CHECK(oR.actions[0].kind == tc::OsActionKind::MoveAbsolute);
    CHECK(oR.actions[0].x == 1450);
    CHECK(oR.actions[0].y == 630);

    // Right releases -> dragOwner clears
    tc::RawMousePacket rUp;
    rUp.deviceKey = BaseConfig().rightDevicePath;
    rUp.buttonFlags = kRiLeftUp;
    eng.processPacket(rUp);
    CHECK(eng.dragOwner() == tc::Hand::None);
    CHECK(eng.emittedButtons() == tc::kBtnNone);
}

void TestSyntheticPacketIgnored() {
    tc::DualMouseEngine eng;
    eng.applyConfig(BaseConfig());
    eng.resetCursorPositions(500, 500, true);

    tc::RawMousePacket syn;
    syn.deviceKey = L""; // hDevice == NULL
    syn.lastX = 200;
    syn.buttonFlags = kRiLeftDown;
    auto out = eng.processPacket(syn);
    CHECK(out.actions.empty());
    CHECK(!out.movedLeft && !out.movedRight);
    CHECK(eng.cursorX(tc::Hand::Right) == 500);
}

void TestCalibrationWorkflow() {
    tc::DualMouseEngine eng;
    tc::Config cfg = BaseConfig();
    cfg.rightDevicePath.clear();
    cfg.leftDevicePath.clear();
    eng.applyConfig(cfg);
    eng.startCalibration();
    CHECK(eng.calibrationPhase() == tc::CalibrationPhase::WaitRight);

    // Small vibration doesn't complete step 1
    tc::RawMousePacket tiny;
    tiny.deviceKey = L"dev_a";
    tiny.lastX = 5;
    auto o1 = eng.processPacket(tiny);
    CHECK(o1.calibChanged);
    CHECK(eng.calibrationPhase() == tc::CalibrationPhase::WaitRight);

    // Larger movement binds Right = dev_a
    tc::RawMousePacket moveR;
    moveR.deviceKey = L"dev_a";
    moveR.lastX = 60;
    auto o2 = eng.processPacket(moveR);
    CHECK(o2.calibChanged);
    CHECK(eng.calibrationPhase() == tc::CalibrationPhase::WaitLeft);
    CHECK(o2.calib.rightPath == L"dev_a");

    // Moving dev_a again MUST be ignored in WaitLeft phase!
    tc::RawMousePacket moveAgain;
    moveAgain.deviceKey = L"dev_a";
    moveAgain.lastX = 200;
    moveAgain.buttonFlags = kRiLeftDown;
    eng.processPacket(moveAgain);
    CHECK(eng.calibrationPhase() == tc::CalibrationPhase::WaitLeft);

    // Clicking dev_b finishes step 2 -> Right = dev_a, Left = dev_b
    tc::RawMousePacket clickL;
    clickL.deviceKey = L"dev_b";
    clickL.buttonFlags = kRiRightDown;
    auto o3 = eng.processPacket(clickL);
    CHECK(o3.calib.justCompleted);
    CHECK(eng.calibrationPhase() == tc::CalibrationPhase::Idle);
    CHECK(eng.classifyDevice(L"dev_a") == tc::Hand::Right);
    CHECK(eng.classifyDevice(L"dev_b") == tc::Hand::Left);
}

void TestDeviceRemovalAndReleaseAll() {
    tc::DualMouseEngine eng;
    eng.applyConfig(BaseConfig());
    eng.resetCursorPositions(800, 400, true);

    tc::RawMousePacket down;
    down.deviceKey = BaseConfig().leftDevicePath;
    down.buttonFlags = kRiRightDown; // Emits OS kBtnLeft
    eng.processPacket(down);
    CHECK(eng.emittedButtons() == tc::kBtnLeft);

    auto rel = eng.handleDeviceRemoved(BaseConfig().leftDevicePath);
    CHECK(rel.size() == 1);
    CHECK(rel[0].kind == tc::OsActionKind::ButtonUp);
    CHECK(rel[0].button == tc::kBtnLeft);
    CHECK(eng.emittedButtons() == tc::kBtnNone);
    CHECK(eng.dragOwner() == tc::Hand::None);

    // Unplugging unrelated device does nothing
    auto rel2 = eng.handleDeviceRemoved(L"nonexistent");
    CHECK(rel2.empty());
}

void TestMultiMonitorClampingAndAbsoluteMath() {
    tc::DualMouseEngine eng;
    // Monitor left of primary (-1920..0) + primary (0..2560) => total width 4480
    eng.setVirtualScreen({ -1920, 0, 4480, 1440 });
    eng.applyConfig(BaseConfig());
    eng.resetCursorPositions(-1900, 10, true);

    tc::RawMousePacket pushOut;
    pushOut.deviceKey = BaseConfig().rightDevicePath;
    pushOut.lastX = -500;
    pushOut.lastY = -500;
    eng.processPacket(pushOut);
    CHECK(eng.cursorX(tc::Hand::Right) == -1920);
    CHECK(eng.cursorY(tc::Hand::Right) == 0);

    // Verify exact round-trip of pixel -> [0, 65535] mapping on many resolutions
    const int widths[] = { 800, 1280, 1920, 2560, 3840, 4480, 5760 };
    for (int w : widths) {
        const int origin = (w == 4480) ? -1920 : 0;
        for (int i = 0; i < w; i += 7) {
            const int px = origin + i;
            const int norm = tc::DualMouseEngine::toAbsoluteCoord(px, origin, w);
            CHECK(norm >= 0 && norm <= 65535);
            const int rtTrunc = origin + static_cast<int>((static_cast<long long>(norm) * w) / 65536LL);
            const int rtRound = origin + static_cast<int>(std::lround(static_cast<double>(norm) * (w - 1) / 65535.0));
            CHECK(rtTrunc == px);
            CHECK(rtRound == px);
        }
        // Check last pixel explicitly
        const int lastPx = origin + w - 1;
        const int normLast = tc::DualMouseEngine::toAbsoluteCoord(lastPx, origin, w);
        const int rtLastTrunc = origin + static_cast<int>((static_cast<long long>(normLast) * w) / 65536LL);
        const int rtLastRound = origin + static_cast<int>(std::lround(static_cast<double>(normLast) * (w - 1) / 65535.0));
        CHECK(rtLastTrunc == lastPx);
        CHECK(rtLastRound == lastPx);
    }
}

void TestMirroredHotspotAndWheelTargeting() {
    CHECK(tc::DualMouseEngine::mirroredHotspotX(0, 96) == 95);
    CHECK(tc::DualMouseEngine::mirroredHotspotX(48, 96) == 47);
    CHECK(tc::DualMouseEngine::mirroredHotspotX(10, 128) == 117);

    tc::DualMouseEngine eng;
    eng.setVirtualScreen({ 0, 0, 1920, 1080 });
    eng.applyConfig(BaseConfig());
    eng.resetCursorPositions(1500, 500, true);
    const int lx = eng.cursorX(tc::Hand::Left);

    // Scroll wheel on Left mouse warps OS cursor to Left first, then scrolls
    tc::RawMousePacket wheel;
    wheel.deviceKey = BaseConfig().leftDevicePath;
    wheel.buttonFlags = kRiWheel;
    wheel.wheelDelta = 120;
    auto o = eng.processPacket(wheel);
    CHECK(o.actions.size() == 2);
    CHECK(o.actions[0].kind == tc::OsActionKind::MoveAbsolute);
    CHECK(o.actions[0].x == lx);
    CHECK(o.actions[1].kind == tc::OsActionKind::WheelVertical);
    CHECK(o.actions[1].wheelDelta == 120);
}

void TestSingleMouseLeftPreviewAndSwapHands() {
    tc::DualMouseEngine eng;
    tc::Config cfg = BaseConfig();
    cfg.leftPreviewMode = true;
    eng.applyConfig(cfg);

    // Every physical device acts as Left hand in preview mode
    CHECK(eng.classifyDevice(L"any_mouse_device") == tc::Hand::Left);

    // Swap hands swaps device paths
    cfg.leftPreviewMode = false;
    eng.applyConfig(cfg);
    eng.swapDeviceAssignments();
    CHECK(eng.classifyDevice(cfg.rightDevicePath) == tc::Hand::Left);
    CHECK(eng.classifyDevice(cfg.leftDevicePath) == tc::Hand::Right);
}

void TestConfigRoundTrip() {
    wchar_t tmpDir[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmpDir);
    const std::wstring iniPath = std::wstring(tmpDir) + L"twincursor_unit_test.ini";
    DeleteFileW(iniPath.c_str());

    tc::Config out;
    out.swapLeftButtons = true;
    out.swapLeftSideButtons = true;
    out.mirrorLeftCursor = true;
    out.enableAcceleration = false;
    out.showClickRipple = true;
    out.showHandBadge = false;
    out.unboundFollowsRight = false;
    out.autoCursorShape = false;
    out.shapeTintEnabled = false;
    out.setShapeEnabled(tc::CursorShape::IBeam, false);
    out.setShapeEnabled(tc::CursorShape::Arrow, false); // Arrow must stay enabled!
    out.uiAppearance = tc::UiAppearance::Dark;
    out.uiLang = tc::UiLang::En;
    out.sensitivity = 1.75f;
    out.leftSensitivity = 1.75f;
    out.cursorScale = 1.5f;
    out.theme = tc::CursorTheme::Neon;
    out.rightDevicePath = L"\\\\?\\HID#VID_1234&PID_5678#RIGHT";
    out.leftDevicePath  = L"\\\\?\\HID#VID_ABCD&PID_EF01#LEFT";

    CHECK(tc::SaveConfig(iniPath, out));
    const tc::Config in = tc::LoadConfig(iniPath);
    CHECK(in.enabled == false); // Safety invariant: always starts disabled
    CHECK(in.swapLeftButtons == true);
    CHECK(in.swapLeftSideButtons == true);
    CHECK(in.mirrorLeftCursor == true);
    CHECK(in.enableAcceleration == false);
    CHECK(in.sameParamsForBoth == true);
    CHECK(in.simultaneousMode == tc::SimultaneousMode::Preempt);
    CHECK(in.showClickRipple == true);
    CHECK(in.showHandBadge == false);
    CHECK(in.unboundFollowsRight == false);
    CHECK(in.autoCursorShape == false);
    CHECK(in.shapeTintEnabled == false);
    CHECK(in.isShapeEnabled(tc::CursorShape::IBeam) == false);
    CHECK(in.isShapeEnabled(tc::CursorShape::SizeWE) == true);
    CHECK(in.isShapeEnabled(tc::CursorShape::Arrow) == true);
    CHECK(in.uiAppearance == tc::UiAppearance::Dark);
    CHECK(in.uiLang == tc::UiLang::En);
    CHECK(std::fabs(in.sensitivity - 1.75f) < 0.01f);
    CHECK(std::fabs(in.leftSensitivity - 1.75f) < 0.01f);
    CHECK(std::fabs(in.cursorScale - 1.5f) < 0.01f);
    CHECK(in.theme == tc::CursorTheme::Neon);
    CHECK(in.rightDevicePath == L"\\\\?\\hid#vid_1234&pid_5678#right");
    CHECK(in.leftDevicePath  == L"\\\\?\\hid#vid_abcd&pid_ef01#left");

    DeleteFileW(iniPath.c_str());
}

void TestPollingRateInvariance() {
    // Compare 125Hz Bluetooth mouse (10 packets * 16 counts over 80ms = 160 counts)
    // vs 1000Hz USB/2.4G mouse (80 packets * 2 counts over 80ms = 160 counts).
    for (bool accel : { false, true }) {
        tc::DualMouseEngine eng;
        tc::Config cfg = BaseConfig();
        cfg.sameParamsForBoth = true;
        cfg.enableAcceleration = accel;
        cfg.sensitivity = 1.3f;
        eng.setVirtualScreen({ 0, 0, 3840, 2160 });
        eng.applyConfig(cfg);
        eng.resetCursorPositions(500, 500, true);
        const int r0 = eng.cursorX(tc::Hand::Right);
        const int l0 = eng.cursorX(tc::Hand::Left);

        for (int i = 0; i < 10; ++i) {
            tc::RawMousePacket r;
            r.deviceKey = cfg.rightDevicePath;
            r.lastX = 16;
            r.timestampUs = 1000000ULL + static_cast<uint64_t>(i) * 8000ULL;
            eng.processPacket(r);
        }
        for (int i = 0; i < 80; ++i) {
            tc::RawMousePacket l;
            l.deviceKey = cfg.leftDevicePath;
            l.lastX = 2;
            l.timestampUs = 1000000ULL + static_cast<uint64_t>(i) * 1000ULL;
            eng.processPacket(l);
        }

        const int rDelta = eng.cursorX(tc::Hand::Right) - r0;
        const int lDelta = eng.cursorX(tc::Hand::Left) - l0;
        if (!accel) {
            CHECK(rDelta == lDelta); // Exact 1:1 parity across 125Hz BLE and 1000Hz 2.4G!
        } else {
            // Only the very first idle-wakeup packet lacks a prior timestamp; total must stay within 5%.
            CHECK(std::abs(rDelta - lDelta) <= std::max(5, rDelta / 20));
        }
    }
}

void TestSimultaneousPreemptAndQueueTap() {
    // 1. Preempt mode: pressing Left while Right is holding cleanly releases Right & clicks Left immediately
    {
        tc::DualMouseEngine eng;
        tc::Config cfg = BaseConfig();
        cfg.simultaneousMode = tc::SimultaneousMode::Preempt;
        eng.applyConfig(cfg);
        eng.resetCursorPositions(1200, 500, true);

        tc::RawMousePacket rDown;
        rDown.deviceKey = cfg.rightDevicePath;
        rDown.buttonFlags = kRiLeftDown;
        eng.processPacket(rDown);
        CHECK(eng.dragOwner() == tc::Hand::Right);

        tc::RawMousePacket lClick;
        lClick.deviceKey = cfg.leftDevicePath;
        lClick.buttonFlags = kRiRightDown; // Left primary
        auto o = eng.processPacket(lClick);
        CHECK(eng.dragOwner() == tc::Hand::Left);
        CHECK(o.actions.size() == 3); // ButtonUp(Right's Left) + MoveAbsolute(Left) + ButtonDown(Left)
        CHECK(o.actions[0].kind == tc::OsActionKind::ButtonUp);
        CHECK(o.actions[0].button == tc::kBtnLeft);
        CHECK(o.actions[1].kind == tc::OsActionKind::MoveAbsolute);
        CHECK(o.actions[2].kind == tc::OsActionKind::ButtonDown);
        CHECK(o.actions[2].button == tc::kBtnLeft);

        // Preempted Right releases later -> zero stray ButtonUp
        tc::RawMousePacket rUp;
        rUp.deviceKey = cfg.rightDevicePath;
        rUp.buttonFlags = kRiLeftUp;
        auto o2 = eng.processPacket(rUp);
        CHECK(o2.actions.empty());
        CHECK(eng.emittedButtons() == tc::kBtnLeft);

        tc::RawMousePacket lUp;
        lUp.deviceKey = cfg.leftDevicePath;
        lUp.buttonFlags = kRiRightUp;
        eng.processPacket(lUp);
        CHECK(eng.emittedButtons() == tc::kBtnNone);
        CHECK(eng.dragOwner() == tc::Hand::None);
    }

    // 2. QueueTap mode: Left tap during Right drag queues and fires immediately upon Right release
    {
        tc::DualMouseEngine eng;
        tc::Config cfg = BaseConfig();
        cfg.simultaneousMode = tc::SimultaneousMode::QueueTap;
        eng.applyConfig(cfg);
        eng.resetCursorPositions(1200, 500, true);
        const int lx = eng.cursorX(tc::Hand::Left);

        tc::RawMousePacket rDown;
        rDown.deviceKey = cfg.rightDevicePath;
        rDown.buttonFlags = kRiLeftDown;
        rDown.timestampUs = 100000ULL;
        eng.processPacket(rDown);

        tc::RawMousePacket lDown;
        lDown.deviceKey = cfg.leftDevicePath;
        lDown.buttonFlags = kRiRightDown;
        lDown.timestampUs = 120000ULL;
        auto q = eng.processPacket(lDown);
        CHECK(q.actions.empty());
        CHECK(q.visualEvents.size() == 1 && q.visualEvents[0].blockedByOtherDrag);

        tc::RawMousePacket rUp;
        rUp.deviceKey = cfg.rightDevicePath;
        rUp.buttonFlags = kRiLeftUp;
        rUp.timestampUs = 200000ULL;
        auto f = eng.processPacket(rUp);
        // Should release Right's Left button, then MoveAbsolute(lx) + ButtonDown(Left) + ButtonUp(Left)
        CHECK(f.actions.size() == 4);
        CHECK(f.actions[0].kind == tc::OsActionKind::ButtonUp);
        CHECK(f.actions[1].kind == tc::OsActionKind::MoveAbsolute);
        CHECK(f.actions[1].x == lx);
        CHECK(f.actions[2].kind == tc::OsActionKind::ButtonDown);
        CHECK(f.actions[3].kind == tc::OsActionKind::ButtonUp);
        CHECK(eng.emittedButtons() == tc::kBtnNone);
    }
}

void TestHoverWarpThrottle() {
    tc::DualMouseEngine eng;
    tc::Config cfg = BaseConfig();
    eng.applyConfig(cfg);
    eng.resetCursorPositions(500, 500, true);

    int warps = 0;
    // 20 packets at 1000Hz (20ms total) -> at most ~3 hover warps instead of 20
    for (int i = 0; i < 20; ++i) {
        tc::RawMousePacket p;
        p.deviceKey = cfg.leftDevicePath;
        p.lastX = 2;
        p.timestampUs = 500000ULL + static_cast<uint64_t>(i) * 1000ULL;
        auto o = eng.processPacket(p);
        for (const auto& a : o.actions) {
            if (a.kind == tc::OsActionKind::MoveAbsolute) ++warps;
        }
    }
    CHECK(warps <= 4);
    // Click right after throttled hover MUST immediately warp to exact latest pixel!
    const int latestLX = eng.cursorX(tc::Hand::Left);
    tc::RawMousePacket click;
    click.deviceKey = cfg.leftDevicePath;
    click.buttonFlags = kRiRightDown;
    click.timestampUs = 520500ULL;
    auto oc = eng.processPacket(click);
    CHECK(oc.actions.size() == 2);
    CHECK(oc.actions[0].kind == tc::OsActionKind::MoveAbsolute);
    CHECK(oc.actions[0].x == latestLX);
    CHECK(oc.actions[1].kind == tc::OsActionKind::ButtonDown);
}

void TestIndependentLeftSensitivityOverride() {
    tc::DualMouseEngine eng;
    tc::Config cfg = BaseConfig();
    cfg.sameParamsForBoth = false;
    cfg.sensitivity = 1.0f;
    cfg.leftSensitivity = 2.0f;
    eng.setVirtualScreen({ 0, 0, 3840, 2160 });
    eng.applyConfig(cfg);
    eng.resetCursorPositions(1000, 500, true);
    const int r0 = eng.cursorX(tc::Hand::Right);
    const int l0 = eng.cursorX(tc::Hand::Left);

    tc::RawMousePacket r, l;
    r.deviceKey = cfg.rightDevicePath; r.lastX = 50;
    l.deviceKey = cfg.leftDevicePath;  l.lastX = 50;
    eng.processPacket(r);
    eng.processPacket(l);
    CHECK((eng.cursorX(tc::Hand::Right) - r0) == 50);
    CHECK((eng.cursorX(tc::Hand::Left) - l0) == 100);
}

} // namespace

int main() {
    TestLeftButtonMirrorSwap();
    TestLeftSideButtonSwapOption();
    TestIndependentMovementAndDragArbitration();
    TestSyntheticPacketIgnored();
    TestCalibrationWorkflow();
    TestDeviceRemovalAndReleaseAll();
    TestMultiMonitorClampingAndAbsoluteMath();
    TestMirroredHotspotAndWheelTargeting();
    TestSingleMouseLeftPreviewAndSwapHands();
    TestConfigRoundTrip();
    TestPollingRateInvariance();
    TestSimultaneousPreemptAndQueueTap();
    TestHoverWarpThrottle();
    TestIndependentLeftSensitivityOverride();

    std::cout << "TwinCursor unit tests: " << g_passed << " passed, " << g_failed << " failed.\n";
    return (g_failed == 0) ? 0 : 1;
}

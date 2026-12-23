#include "input_thread.h"
#include "device_info.h"

#include <hidusage.h>
#include <algorithm>
#include <cstring>

namespace tc {

namespace {

constexpr wchar_t kInputWndClass[] = L"TwinCursor_RawInputWnd";
constexpr UINT WM_TC_APPLY_CMD = WM_APP + 50;

uint64_t NowMonotonicUs() {
    static const LARGE_INTEGER freq = []() {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (freq.QuadPart <= 0) {
        return GetTickCount64() * 1000ULL;
    }
    return static_cast<uint64_t>((now.QuadPart * 1000000LL) / freq.QuadPart);
}

VirtualRect QueryVirtualScreen() {
    VirtualRect r;
    r.left   = GetSystemMetrics(SM_XVIRTUALSCREEN);
    r.top    = GetSystemMetrics(SM_YVIRTUALSCREEN);
    r.width  = std::max(1, GetSystemMetrics(SM_CXVIRTUALSCREEN));
    r.height = std::max(1, GetSystemMetrics(SM_CYVIRTUALSCREEN));
    return r;
}

DWORD ButtonDownFlag(MouseButtonBit btn, DWORD& mouseData) {
    mouseData = 0;
    switch (btn) {
    case kBtnLeft:   return MOUSEEVENTF_LEFTDOWN;
    case kBtnRight:  return MOUSEEVENTF_RIGHTDOWN;
    case kBtnMiddle: return MOUSEEVENTF_MIDDLEDOWN;
    case kBtnX1:     mouseData = XBUTTON1; return MOUSEEVENTF_XDOWN;
    case kBtnX2:     mouseData = XBUTTON2; return MOUSEEVENTF_XDOWN;
    default:         return 0;
    }
}

DWORD ButtonUpFlag(MouseButtonBit btn, DWORD& mouseData) {
    mouseData = 0;
    switch (btn) {
    case kBtnLeft:   return MOUSEEVENTF_LEFTUP;
    case kBtnRight:  return MOUSEEVENTF_RIGHTUP;
    case kBtnMiddle: return MOUSEEVENTF_MIDDLEUP;
    case kBtnX1:     mouseData = XBUTTON1; return MOUSEEVENTF_XUP;
    case kBtnX2:     mouseData = XBUTTON2; return MOUSEEVENTF_XUP;
    default:         return 0;
    }
}

} // namespace

InputThread* InputThread::s_instance_ = nullptr;

InputThread::~InputThread() {
    stop();
}

bool InputThread::start(HINSTANCE hInst, HWND uiHwnd, const Config& initialCfg) {
    if (threadHandle_) {
        return true;
    }
    hInst_ = hInst;
    uiHwnd_ = uiHwnd;
    engine_.applyConfig(initialCfg);
    engine_.setVirtualScreen(QueryVirtualScreen());

    POINT pt{};
    GetCursorPos(&pt);
    engine_.resetCursorPositions(pt.x, pt.y, !initialCfg.leftPreviewMode);
    rightX_.store(engine_.cursorX(Hand::Right), std::memory_order_relaxed);
    rightY_.store(engine_.cursorY(Hand::Right), std::memory_order_relaxed);
    leftX_.store(engine_.cursorX(Hand::Left), std::memory_order_relaxed);
    leftY_.store(engine_.cursorY(Hand::Left), std::memory_order_relaxed);

    readyEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!readyEvent_) {
        return false;
    }
    startOk_.store(false, std::memory_order_release);

    s_instance_ = this;
    threadHandle_ = CreateThread(nullptr, 0, ThreadEntry, this, 0, &threadId_);
    if (!threadHandle_) {
        s_instance_ = nullptr;
        CloseHandle(readyEvent_);
        readyEvent_ = nullptr;
        return false;
    }

    WaitForSingleObject(readyEvent_, 5000);
    CloseHandle(readyEvent_);
    readyEvent_ = nullptr;

    if (!startOk_.load(std::memory_order_acquire)) {
        stop();
        return false;
    }
    return true;
}

void InputThread::stop() {
    suppressPhysical_.store(false, std::memory_order_release);
    if (threadHandle_) {
        PostThreadMessageW(threadId_, WM_QUIT, 0, 0);
        WaitForSingleObject(threadHandle_, 2500);
        CloseHandle(threadHandle_);
        threadHandle_ = nullptr;
    }
    s_instance_ = nullptr;
    threadId_ = 0;
    hookInstalled_.store(false, std::memory_order_release);
    enabled_.store(false, std::memory_order_release);
    calibrating_.store(false, std::memory_order_release);
}

DWORD WINAPI InputThread::ThreadEntry(LPVOID param) {
    return static_cast<InputThread*>(param)->threadMain();
}

bool InputThread::registerRawInput(HWND hwnd) {
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = HID_USAGE_PAGE_GENERIC;
    rid.usUsage = HID_USAGE_GENERIC_MOUSE;
    rid.dwFlags = RIDEV_INPUTSINK | RIDEV_DEVNOTIFY;
    rid.hwndTarget = hwnd;
    return RegisterRawInputDevices(&rid, 1, sizeof(rid)) != FALSE;
}

DWORD InputThread::threadMain() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HiddenWndProc;
    wc.hInstance = hInst_;
    wc.lpszClassName = kInputWndClass;
    RegisterClassExW(&wc);

    inputHwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kInputWndClass,
        L"TwinCursorInputSink",
        WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, hInst_, this);

    bool ok = (inputHwnd_ != nullptr) && registerRawInput(inputHwnd_);
    if (ok) {
        mouseHook_ = SetWindowsHookExW(WH_MOUSE_LL, LowLevelMouseProc, GetModuleHandleW(nullptr), 0);
        hookInstalled_.store(mouseHook_ != nullptr, std::memory_order_release);
        ok = (mouseHook_ != nullptr);
    }

    startOk_.store(ok, std::memory_order_release);
    if (readyEvent_) {
        SetEvent(readyEvent_);
    }

    if (ok) {
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_TC_APPLY_CMD) {
                applyPendingCommands();
                continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    // Always turn off suppression and release any held OS buttons before exiting thread.
    suppressPhysical_.store(false, std::memory_order_release);
    ensureButtonsReleased();

    if (mouseHook_) {
        UnhookWindowsHookEx(mouseHook_);
        mouseHook_ = nullptr;
    }
    hookInstalled_.store(false, std::memory_order_release);

    if (inputHwnd_) {
        RAWINPUTDEVICE rid{};
        rid.usUsagePage = HID_USAGE_PAGE_GENERIC;
        rid.usUsage = HID_USAGE_GENERIC_MOUSE;
        rid.dwFlags = RIDEV_REMOVE;
        rid.hwndTarget = nullptr;
        RegisterRawInputDevices(&rid, 1, sizeof(rid));

        DestroyWindow(inputHwnd_);
        inputHwnd_ = nullptr;
    }
    return 0;
}

LRESULT CALLBACK InputThread::HiddenWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    InputThread* self = nullptr;
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
        self = static_cast<InputThread*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<InputThread*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (!self) {
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    switch (msg) {
    case WM_INPUT:
        self->handleRawInput(reinterpret_cast<HRAWINPUT>(lp));
        return 0;
    case WM_INPUT_DEVICE_CHANGE:
        self->handleDeviceChange(wp, reinterpret_cast<HANDLE>(lp));
        return 0;
    case WM_DISPLAYCHANGE:
        self->syncVirtualScreen();
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

LRESULT CALLBACK InputThread::LowLevelMouseProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && s_instance_ &&
        s_instance_->suppressPhysical_.load(std::memory_order_acquire)) {
        const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
        // Never suppress TwinCursor's own synthetic input or injected events (remote desktop/accessibility).
        if (info->dwExtraInfo == kMagicExtraInfo || (info->flags & LLMHF_INJECTED) != 0) {
            return CallNextHookEx(nullptr, code, wp, lp);
        }
        switch (wp) {
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
        case WM_XBUTTONDOWN:
        case WM_XBUTTONUP:
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
            return 1;
        default:
            break;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

void InputThread::syncSuppressionFlag() {
    const bool suppress = enabled_.load(std::memory_order_acquire) &&
                          (engine_.calibrationPhase() == CalibrationPhase::Idle);
    suppressPhysical_.store(suppress, std::memory_order_release);
}

void InputThread::syncVirtualScreen() {
    engine_.setVirtualScreen(QueryVirtualScreen());
    rightX_.store(engine_.cursorX(Hand::Right), std::memory_order_relaxed);
    rightY_.store(engine_.cursorY(Hand::Right), std::memory_order_relaxed);
    leftX_.store(engine_.cursorX(Hand::Left), std::memory_order_relaxed);
    leftY_.store(engine_.cursorY(Hand::Left), std::memory_order_relaxed);
}

void InputThread::ensureButtonsReleased() {
    const auto rel = engine_.releaseAllButtons();
    if (!rel.empty()) {
        dispatchActions(rel);
    }
    rightPressed_.store(false, std::memory_order_relaxed);
    leftPressed_.store(false, std::memory_order_relaxed);
}

std::wstring InputThread::lookupDevicePath(HANDLE hDevice) {
    if (!hDevice) {
        return L"";
    }
    const auto it = handleCache_.find(hDevice);
    if (it != handleCache_.end()) {
        return it->second;
    }
    std::wstring path = GetRawDevicePath(hDevice);
    if (!path.empty()) {
        handleCache_[hDevice] = path;
    }
    return path;
}

void InputThread::handleDeviceChange(WPARAM eventCode, HANDLE hDevice) {
    if (eventCode == GIDC_REMOVAL) {
        const auto it = handleCache_.find(hDevice);
        if (it != handleCache_.end()) {
            const auto rel = engine_.handleDeviceRemoved(it->second);
            if (!rel.empty()) {
                dispatchActions(rel);
            }
            handleCache_.erase(it);
        }
    } else if (eventCode == GIDC_ARRIVAL) {
        handleCache_.erase(hDevice);
        (void)lookupDevicePath(hDevice);
    }
    if (uiHwnd_) {
        PostMessageW(uiHwnd_, WM_TC_DEVICES_CHG, 0, 0);
    }
}

void InputThread::handleRawInput(HRAWINPUT hRaw) {
    UINT size = 0;
    if (GetRawInputData(hRaw, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) != 0 || size == 0) {
        return;
    }

    BYTE stackBuf[128];
    std::vector<BYTE> heapBuf;
    BYTE* buf = stackBuf;
    if (size > sizeof(stackBuf)) {
        heapBuf.resize(size);
        buf = heapBuf.data();
    }

    if (GetRawInputData(hRaw, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) != size) {
        return;
    }

    const auto* raw = reinterpret_cast<const RAWINPUT*>(buf);
    if (raw->header.dwType != RIM_TYPEMOUSE) {
        return;
    }
    // Critical: Windows delivers synthetic SendInput packets with hDevice == nullptr.
    if (raw->header.hDevice == nullptr) {
        return;
    }

    const std::wstring devPath = lookupDevicePath(raw->header.hDevice);
    if (devPath.empty()) {
        return;
    }

    // Track live movement activity for the UI device list (lightweight).
    const RAWMOUSE& m = raw->data.mouse;
    if (m.lLastX != 0 || m.lLastY != 0 || m.usButtonFlags != 0) {
        std::lock_guard<std::mutex> lock(mutex_);
        deviceActivity_[devPath] = GetTickCount64();
    }

    const bool isCalib = (engine_.calibrationPhase() != CalibrationPhase::Idle);
    const bool isOn = enabled_.load(std::memory_order_acquire);
    if (!isCalib && !isOn) {
        return;
    }

    RawMousePacket pkt;
    pkt.deviceKey        = devPath;
    pkt.isAbsolute       = (m.usFlags & MOUSE_MOVE_ABSOLUTE) != 0;
    pkt.isVirtualDesktop = (m.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
    pkt.lastX            = static_cast<int>(m.lLastX);
    pkt.lastY            = static_cast<int>(m.lLastY);
    pkt.buttonFlags      = m.usButtonFlags;
    pkt.wheelDelta       = static_cast<int16_t>(m.usButtonData);
    pkt.timestampUs      = NowMonotonicUs();

    const EngineOutput out = engine_.processPacket(pkt);
    publishOutputs(out, devPath);
}

void InputThread::dispatchActions(const std::vector<OsAction>& actions) {
    if (actions.empty()) {
        return;
    }

    const VirtualRect vr = engine_.virtualScreen();
    std::vector<INPUT> inputs;
    inputs.reserve(actions.size());

    for (const OsAction& act : actions) {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwExtraInfo = kMagicExtraInfo;

        switch (act.kind) {
        case OsActionKind::MoveAbsolute:
            in.mi.dx = DualMouseEngine::toAbsoluteCoord(act.x, vr.left, vr.width);
            in.mi.dy = DualMouseEngine::toAbsoluteCoord(act.y, vr.top, vr.height);
            in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
            break;
        case OsActionKind::ButtonDown: {
            DWORD data = 0;
            const DWORD flag = ButtonDownFlag(act.button, data);
            if (!flag) continue;
            in.mi.dwFlags = flag;
            in.mi.mouseData = data;
            break;
        }
        case OsActionKind::ButtonUp: {
            DWORD data = 0;
            const DWORD flag = ButtonUpFlag(act.button, data);
            if (!flag) continue;
            in.mi.dwFlags = flag;
            in.mi.mouseData = data;
            break;
        }
        case OsActionKind::WheelVertical:
            in.mi.dwFlags = MOUSEEVENTF_WHEEL;
            in.mi.mouseData = static_cast<DWORD>(act.wheelDelta);
            break;
        case OsActionKind::WheelHorizontal:
            in.mi.dwFlags = MOUSEEVENTF_HWHEEL;
            in.mi.mouseData = static_cast<DWORD>(act.wheelDelta);
            break;
        }
        inputs.push_back(in);
    }

    if (!inputs.empty()) {
        SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    }
}

void InputThread::publishOutputs(const EngineOutput& out, const std::wstring& /*deviceKey*/) {
    if (!out.actions.empty()) {
        dispatchActions(out.actions);
    }

    const bool anyMove = out.movedRight || out.movedLeft;
    if (anyMove) {
        rightX_.store(engine_.cursorX(Hand::Right), std::memory_order_relaxed);
        rightY_.store(engine_.cursorY(Hand::Right), std::memory_order_relaxed);
        leftX_.store(engine_.cursorX(Hand::Left), std::memory_order_relaxed);
        leftY_.store(engine_.cursorY(Hand::Left), std::memory_order_relaxed);
        if (out.activeHand != Hand::None &&
            (engine_.dragOwner() == Hand::None || engine_.dragOwner() == out.activeHand)) {
            lastHoverHand_.store(out.activeHand, std::memory_order_release);
        }
    }
    rightPressed_.store(engine_.physicalButtons(Hand::Right) != kBtnNone, std::memory_order_relaxed);
    leftPressed_.store(engine_.physicalButtons(Hand::Left) != kBtnNone, std::memory_order_relaxed);

    if (anyMove && uiHwnd_) {
        if (!moveNotifyPending_.exchange(true, std::memory_order_acq_rel)) {
            PostMessageW(uiHwnd_, WM_TC_ACTIVITY, 0, 0);
        }
    }

    if (!out.visualEvents.empty()) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& ev : out.visualEvents) {
                visualQueue_.push_back(ev);
            }
        }
        if (uiHwnd_) {
            PostMessageW(uiHwnd_, WM_TC_CLICK_RIPPLE, 0, 0);
        }
    }

    if (out.calibChanged) {
        const bool finished = out.calib.justCompleted;
        if (finished) {
            calibrating_.store(false, std::memory_order_release);
            // Reset cursor positions cleanly if Dual-Mouse Mode is active after calibration.
            if (enabled_.load(std::memory_order_acquire)) {
                POINT pt{};
                GetCursorPos(&pt);
                engine_.resetCursorPositions(pt.x, pt.y, !engine_.config().leftPreviewMode);
                rightX_.store(engine_.cursorX(Hand::Right), std::memory_order_relaxed);
                rightY_.store(engine_.cursorY(Hand::Right), std::memory_order_relaxed);
                leftX_.store(engine_.cursorX(Hand::Left), std::memory_order_relaxed);
                leftY_.store(engine_.cursorY(Hand::Left), std::memory_order_relaxed);
            }
            syncSuppressionFlag();
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            latestCalib_ = out.calib;
            hasCalibUpdate_ = true;
        }
        if (uiHwnd_) {
            PostMessageW(uiHwnd_, WM_TC_CALIB_UPDATE, 0, 0);
        }
    }
}

void InputThread::applyPendingCommands() {
    Config cfgCopy;
    bool doCfg = false;
    bool doEnable = false;
    bool enableVal = false;
    bool doStartCalib = false;
    bool doCancelCalib = false;
    bool doSwap = false;
    bool doRefreshScreen = false;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (hasPendingConfig_) {
            cfgCopy = pendingConfig_;
            doCfg = true;
            hasPendingConfig_ = false;
        }
        if (hasPendingEnable_) {
            enableVal = pendingEnableVal_;
            doEnable = true;
            hasPendingEnable_ = false;
        }
        if (pendingStartCalib_) {
            doStartCalib = true;
            pendingStartCalib_ = false;
        }
        if (pendingCancelCalib_) {
            doCancelCalib = true;
            pendingCancelCalib_ = false;
        }
        if (pendingSwapHands_) {
            doSwap = true;
            pendingSwapHands_ = false;
        }
        if (pendingRefreshScreen_) {
            doRefreshScreen = true;
            pendingRefreshScreen_ = false;
        }
    }

    if (doRefreshScreen) {
        syncVirtualScreen();
    }

    if (doCfg) {
        const bool wasPreview = engine_.config().leftPreviewMode;
        engine_.applyConfig(cfgCopy);
        if (wasPreview != cfgCopy.leftPreviewMode && enabled_.load(std::memory_order_acquire)) {
            POINT pt{};
            GetCursorPos(&pt);
            engine_.resetCursorPositions(pt.x, pt.y, !cfgCopy.leftPreviewMode);
        }
        rightX_.store(engine_.cursorX(Hand::Right), std::memory_order_relaxed);
        rightY_.store(engine_.cursorY(Hand::Right), std::memory_order_relaxed);
        leftX_.store(engine_.cursorX(Hand::Left), std::memory_order_relaxed);
        leftY_.store(engine_.cursorY(Hand::Left), std::memory_order_relaxed);
    }

    if (doSwap) {
        ensureButtonsReleased();
        engine_.swapDeviceAssignments();
        rightX_.store(engine_.cursorX(Hand::Right), std::memory_order_relaxed);
        rightY_.store(engine_.cursorY(Hand::Right), std::memory_order_relaxed);
        leftX_.store(engine_.cursorX(Hand::Left), std::memory_order_relaxed);
        leftY_.store(engine_.cursorY(Hand::Left), std::memory_order_relaxed);
    }

    if (doStartCalib) {
        ensureButtonsReleased();
        engine_.startCalibration();
        calibrating_.store(true, std::memory_order_release);
        syncSuppressionFlag();
    }

    if (doCancelCalib) {
        engine_.cancelCalibration();
        calibrating_.store(false, std::memory_order_release);
        syncSuppressionFlag();
    }

    if (doEnable) {
        if (enableVal) {
            syncVirtualScreen();
            POINT pt{};
            GetCursorPos(&pt);
            engine_.resetCursorPositions(pt.x, pt.y, !engine_.config().leftPreviewMode);
            rightX_.store(engine_.cursorX(Hand::Right), std::memory_order_relaxed);
            rightY_.store(engine_.cursorY(Hand::Right), std::memory_order_relaxed);
            leftX_.store(engine_.cursorX(Hand::Left), std::memory_order_relaxed);
            leftY_.store(engine_.cursorY(Hand::Left), std::memory_order_relaxed);
            enabled_.store(true, std::memory_order_release);
        } else {
            suppressPhysical_.store(false, std::memory_order_release);
            enabled_.store(false, std::memory_order_release);
            ensureButtonsReleased();
        }
        syncSuppressionFlag();
    }
}

void InputThread::updateConfig(const Config& cfg) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingConfig_ = cfg;
        hasPendingConfig_ = true;
    }
    if (threadId_) PostThreadMessageW(threadId_, WM_TC_APPLY_CMD, 0, 0);
}

void InputThread::setEnabled(bool enabled) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingEnableVal_ = enabled;
        hasPendingEnable_ = true;
    }
    if (threadId_) PostThreadMessageW(threadId_, WM_TC_APPLY_CMD, 0, 0);
}

void InputThread::startCalibration() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingStartCalib_ = true;
    }
    if (threadId_) PostThreadMessageW(threadId_, WM_TC_APPLY_CMD, 0, 0);
}

void InputThread::cancelCalibration() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingCancelCalib_ = true;
    }
    if (threadId_) PostThreadMessageW(threadId_, WM_TC_APPLY_CMD, 0, 0);
}

void InputThread::swapHands() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingSwapHands_ = true;
    }
    if (threadId_) PostThreadMessageW(threadId_, WM_TC_APPLY_CMD, 0, 0);
}

void InputThread::refreshVirtualScreen() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingRefreshScreen_ = true;
    }
    if (threadId_) PostThreadMessageW(threadId_, WM_TC_APPLY_CMD, 0, 0);
}

SharedCursorSnapshot InputThread::snapshot() const {
    SharedCursorSnapshot s;
    s.rightX = rightX_.load(std::memory_order_relaxed);
    s.rightY = rightY_.load(std::memory_order_relaxed);
    s.leftX  = leftX_.load(std::memory_order_relaxed);
    s.leftY  = leftY_.load(std::memory_order_relaxed);
    s.rightPressed = rightPressed_.load(std::memory_order_relaxed);
    s.leftPressed  = leftPressed_.load(std::memory_order_relaxed);
    return s;
}

void InputThread::clearMoveNotifyFlag() {
    moveNotifyPending_.store(false, std::memory_order_release);
}

std::vector<ClickVisualEvent> InputThread::drainVisualEvents() {
    std::vector<ClickVisualEvent> copy;
    std::lock_guard<std::mutex> lock(mutex_);
    copy.swap(visualQueue_);
    return copy;
}

bool InputThread::popCalibrationSnapshot(CalibrationSnapshot& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!hasCalibUpdate_) {
        return false;
    }
    out = latestCalib_;
    hasCalibUpdate_ = false;
    return true;
}

std::unordered_map<std::wstring, ULONGLONG> InputThread::getDeviceActivitySnapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return deviceActivity_;
}

} // namespace tc

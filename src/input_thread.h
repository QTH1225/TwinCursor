#pragma once

#include "common.h"
#include "core_logic.h"
#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace tc {

struct SharedCursorSnapshot {
    int  rightX = 0;
    int  rightY = 0;
    int  leftX  = 0;
    int  leftY  = 0;
    bool rightPressed = false;
    bool leftPressed  = false;
};

// Dedicated high-priority thread running WH_MOUSE_LL + WM_INPUT (RIDEV_INPUTSINK)
// so mouse routing never stalls when the UI thread opens menus or repaints.
class InputThread {
public:
    InputThread() = default;
    ~InputThread();

    InputThread(const InputThread&) = delete;
    InputThread& operator=(const InputThread&) = delete;

    bool start(HINSTANCE hInst, HWND uiHwnd, const Config& initialCfg);
    void stop();

    // Thread-safe commands posted to the input thread
    void updateConfig(const Config& cfg);
    void setEnabled(bool enabled);
    void startCalibration();
    void cancelCalibration();
    void swapHands();
    void refreshVirtualScreen();

    // Lock-free cursor state snapshot for overlay rendering
    SharedCursorSnapshot snapshot() const;
    Hand lastHoverHand() const { return lastHoverHand_.load(std::memory_order_acquire); }
    void clearMoveNotifyFlag();

    // Drain queued click ripple visual events
    std::vector<ClickVisualEvent> drainVisualEvents();

    // Drain latest calibration snapshot if changed
    bool popCalibrationSnapshot(CalibrationSnapshot& out);

    // Recent device activity timestamp (GetTickCount64) keyed by normalized devicePath
    std::unordered_map<std::wstring, ULONGLONG> getDeviceActivitySnapshot() const;

    bool isHookInstalled() const { return hookInstalled_.load(std::memory_order_acquire); }
    bool isCalibrating() const { return calibrating_.load(std::memory_order_acquire); }
    bool isEnabled() const { return enabled_.load(std::memory_order_acquire); }

private:
    static DWORD WINAPI ThreadEntry(LPVOID param);
    static LRESULT CALLBACK HiddenWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK LowLevelMouseProc(int code, WPARAM wp, LPARAM lp);

    DWORD threadMain();
    bool registerRawInput(HWND hwnd);
    void handleRawInput(HRAWINPUT hRaw);
    void handleDeviceChange(WPARAM eventCode, HANDLE hDevice);
    void applyPendingCommands();
    void dispatchActions(const std::vector<OsAction>& actions);
    void publishOutputs(const EngineOutput& out, const std::wstring& deviceKey);
    void syncSuppressionFlag();
    void syncVirtualScreen();
    void ensureButtonsReleased();
    std::wstring lookupDevicePath(HANDLE hDevice);

    static InputThread* s_instance_;

    HINSTANCE hInst_ = nullptr;
    HWND      uiHwnd_ = nullptr;
    HWND      inputHwnd_ = nullptr;
    HHOOK     mouseHook_ = nullptr;
    HANDLE    threadHandle_ = nullptr;
    HANDLE    readyEvent_ = nullptr;
    DWORD     threadId_ = 0;

    std::atomic<bool> startOk_{ false };
    std::atomic<bool> hookInstalled_{ false };
    std::atomic<bool> enabled_{ false };
    std::atomic<bool> calibrating_{ false };
    std::atomic<bool> suppressPhysical_{ false };

    // Lock-free overlay snapshot
    std::atomic<int>  rightX_{ 0 };
    std::atomic<int>  rightY_{ 0 };
    std::atomic<int>  leftX_{ 0 };
    std::atomic<int>  leftY_{ 0 };
    std::atomic<bool> rightPressed_{ false };
    std::atomic<bool> leftPressed_{ false };
    std::atomic<Hand> lastHoverHand_{ Hand::Right };
    std::atomic<bool> moveNotifyPending_{ false };

    // Command & event mailboxes
    mutable std::mutex mutex_;
    Config             pendingConfig_;
    bool               hasPendingConfig_ = false;
    bool               hasPendingEnable_ = false;
    bool               pendingEnableVal_ = false;
    bool               pendingStartCalib_ = false;
    bool               pendingCancelCalib_ = false;
    bool               pendingSwapHands_ = false;
    bool               pendingRefreshScreen_ = false;

    std::vector<ClickVisualEvent>               visualQueue_;
    bool                                        hasCalibUpdate_ = false;
    CalibrationSnapshot                         latestCalib_;
    std::unordered_map<std::wstring, ULONGLONG> deviceActivity_;

    // Input-thread-owned state
    DualMouseEngine                         engine_;
    std::unordered_map<HANDLE, std::wstring> handleCache_;
};

} // namespace tc

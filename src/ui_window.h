#pragma once

#include "common.h"
#include "cursor_overlay.h"
#include "input_thread.h"
#include "system_cursor.h"
#include <vector>

namespace tc {

struct UiHitRegion {
    RECT rect{};
    int  action = 0;
    int  arg = 0;
};

class MainAppWindow {
public:
    MainAppWindow() = default;
    ~MainAppWindow();

    MainAppWindow(const MainAppWindow&) = delete;
    MainAppWindow& operator=(const MainAppWindow&) = delete;

    bool create(HINSTANCE hInst, bool startMinimized);
    int  runMessageLoop();

private:
    static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK CalibBannerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    LRESULT handleMessage(UINT msg, WPARAM wp, LPARAM lp);
    void paintPanel(HDC targetDC);
    void applyWindowThemeAttrs();
    bool resolveIsDark() const;

    void registerHotkeys();
    void unregisterHotkeys();
    void addTrayIcon();
    void updateTrayIcon();
    void removeTrayIcon();
    void showTrayBalloon(const wchar_t* title, const wchar_t* text);
    void showTrayMenu();

    void setDualMode(bool on);
    void toggleLeftPreview();
    void beginCalibration();
    void endCalibration(bool cancelled);
    void swapHands();
    void refreshDevicesList();
    void updateShapeDetection();
    void syncOverlayVisibilityAndPos(bool raiseTopmost);
    void saveCurrentConfig();
    void showCalibBanner(const CalibrationSnapshot& snap);
    void hideCalibBanner();
    void restartAsAdmin();
    bool isRunningAsAdmin() const;

    void handleUiAction(int action, int arg);
    void updateSliderFromX(int sliderAction, int mouseX);
    void requestRepaint();
    void syncAnimTimer();

    HINSTANCE hInst_ = nullptr;
    HWND      hwnd_ = nullptr;
    HWND      calibBanner_ = nullptr;

    int dpi_ = 96;
    int activeTab_ = 0; // 0=常规与手感, 1=光标与状态, 2=设备与快捷键
    int hoverAction_ = 0;
    int hoverArg_ = 0;
    int draggingSlider_ = 0; // 0=none, action id when dragging

    // Hit-test regions rebuilt cleanly on every paint pass (single source of truth)
    std::vector<UiHitRegion> hitRegions_;
    RECT sliderRightTrack_{};
    RECT sliderLeftTrack_{};

    // Icons
    HICON iconOff_ = nullptr;
    HICON iconOn_ = nullptr;
    HICON iconCalib_ = nullptr;
    HICON iconMainLg_ = nullptr;
    bool  trayAdded_ = false;
    bool  firstCloseTipShown_ = false;
    bool  quitting_ = false;
    bool  animTimerActive_ = false;
    int   failedHotkeys_ = 0;

    // Calibration banner state
    CalibrationSnapshot calibSnap_;

    // Subsystems
    Config                   cfg_;
    std::wstring             configPath_;
    SystemCursorGuard        cursorGuard_;
    CursorOverlayManager     overlays_;
    InputThread              inputThread_;
    std::vector<DeviceEntry> devices_;
    std::vector<bool>        deviceActiveCache_;
};

} // namespace tc

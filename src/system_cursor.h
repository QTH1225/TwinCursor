#pragma once

#include "common.h"

namespace tc {

// Hides standard Windows system cursors while TwinCursor renders mirrored overlays,
// captures the stock HCURSOR handles for live cursor-shape detection (I-beam, Hand,
// resize arrows, etc.), and guards restoration with a companion watchdog process.
class SystemCursorGuard {
public:
    SystemCursorGuard();
    ~SystemCursorGuard();

    SystemCursorGuard(const SystemCursorGuard&) = delete;
    SystemCursorGuard& operator=(const SystemCursorGuard&) = delete;

    // Replaces system cursors with transparent blank cursors and ensures watchdog is active.
    bool hide();

    // Always restores the user's configured Windows cursors via SPI_SETCURSORS.
    void restore();

    bool isHidden() const { return hidden_; }

    // Detects the active OS cursor shape (I-beam, Hand, SizeWE, etc.) using cached stock
    // handles + safe non-blocking WM_NCHITTEST fallback for window resize borders.
    CursorShape detectCurrentShape(int ptX, int ptY) const;

    // Entry point when invoked as: TwinCursor.exe --watchdog <parentPid>
    static int runWatchdog(DWORD parentPid);

    // Unconditionally restores Windows cursors (safe to call on startup, shutdown, or panic).
    static void forceRestoreSystemCursors();

private:
    void captureStockHandles();
    void ensureWatchdog();
    void stopWatchdogCleanly();

    bool    hidden_ = false;
    HANDLE  cleanExitEvent_ = nullptr;
    HANDLE  watchdogProcess_ = nullptr;
    HCURSOR stockHandles_[kCursorShapeCount]{};
};

} // namespace tc

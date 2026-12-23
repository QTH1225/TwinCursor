#include "common.h"
#include "cursor_renderer.h"
#include "system_cursor.h"
#include "ui_window.h"

#include <commctrl.h>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace {

void EnablePerMonitorV2Dpi() {
    using SetDpiCtxFn = BOOL (WINAPI*)(HANDLE);
    SetDpiCtxFn fn = nullptr;
    FARPROC raw = GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
    std::memcpy(&fn, &raw, sizeof(fn));
    if (fn) {
        fn(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)));
    }
}

void RestoreCursorsOnTerminate() {
    tc::SystemCursorGuard::forceRestoreSystemCursors();
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR cmdLine, int) {
    // 0. Emergency CLI rescue: TwinCursor.exe --restore
    if (cmdLine && wcsstr(cmdLine, L"--restore") != nullptr) {
        tc::SystemCursorGuard::forceRestoreSystemCursors();
        return 0;
    }

    // 1. Companion watchdog mode: TwinCursor.exe --watchdog <parentPid>
    if (cmdLine && wcsstr(cmdLine, L"--watchdog") != nullptr) {
        const wchar_t* p = wcsstr(cmdLine, L"--watchdog");
        p += wcslen(L"--watchdog");
        while (*p == L' ' || *p == L'\t') ++p;
        const DWORD parentPid = static_cast<DWORD>(wcstoul(p, nullptr, 10));
        return tc::SystemCursorGuard::runWatchdog(parentPid);
    }

    // 2. Single-instance guard
    HANDLE mutex = CreateMutexW(nullptr, TRUE, tc::kSingleInstanceMutex);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"TwinCursor_MainWnd", nullptr);
        if (existing) {
            ShowWindow(existing, SW_SHOWNORMAL);
            SetForegroundWindow(existing);
        }
        CloseHandle(mutex);
        return 0;
    }

    // Self-heal in case a prior session was forcibly terminated together with its watchdog.
    tc::SystemCursorGuard::forceRestoreSystemCursors();
    std::atexit(RestoreCursorsOnTerminate);
    EnablePerMonitorV2Dpi();

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    tc::GdiplusSession gdiplus;
    if (!gdiplus.ok()) {
        MessageBoxW(nullptr, L"GDI+ 初始化失败。", tc::kAppName, MB_ICONERROR | MB_OK);
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    const bool startMinimized = (cmdLine && wcsstr(cmdLine, L"--minimized") != nullptr);

    int exitCode = 0;
    {
        tc::MainAppWindow app;
        if (!app.create(hInst, startMinimized)) {
            exitCode = 1;
        } else {
            exitCode = app.runMessageLoop();
        }
    }

    tc::SystemCursorGuard::forceRestoreSystemCursors();
    if (mutex) CloseHandle(mutex);
    return exitCode;
}

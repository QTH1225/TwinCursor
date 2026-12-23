#include "system_cursor.h"

#include <cstdio>
#include <cstring>

namespace tc {

namespace {

constexpr DWORD kCursorIds[] = {
    OCR_NORMAL,
    OCR_IBEAM,
    OCR_WAIT,
    OCR_CROSS,
    OCR_UP,
    OCR_SIZENWSE,
    OCR_SIZENESW,
    OCR_SIZEWE,
    OCR_SIZENS,
    OCR_SIZEALL,
    OCR_NO,
    OCR_HAND,
    OCR_APPSTARTING,
};

struct StockSpec {
    CursorShape shape;
    LPCWSTR     resId;
};

const StockSpec kStockSpecs[kCursorShapeCount] = {
    { CursorShape::Arrow,       IDC_ARROW },
    { CursorShape::IBeam,       IDC_IBEAM },
    { CursorShape::Hand,        IDC_HAND },
    { CursorShape::SizeWE,      IDC_SIZEWE },
    { CursorShape::SizeNS,      IDC_SIZENS },
    { CursorShape::SizeNWSE,    IDC_SIZENWSE },
    { CursorShape::SizeNESW,    IDC_SIZENESW },
    { CursorShape::SizeAll,     IDC_SIZEALL },
    { CursorShape::Cross,       IDC_CROSS },
    { CursorShape::Wait,        IDC_WAIT },
    { CursorShape::AppStarting, IDC_APPSTARTING },
    { CursorShape::No,          IDC_NO },
    { CursorShape::UpArrow,     IDC_UPARROW },
};

HCURSOR CreateBlankCursor() {
    BYTE andMask[128];
    BYTE xorMask[128];
    std::memset(andMask, 0xFF, sizeof(andMask));
    std::memset(xorMask, 0x00, sizeof(xorMask));
    return CreateCursor(GetModuleHandleW(nullptr), 0, 0, 32, 32, andMask, xorMask);
}

std::wstring MakeCleanExitEventName(DWORD pid) {
    wchar_t buf[128] = {};
    swprintf_s(buf, L"%s%lu", kCleanExitEventPrefix, static_cast<unsigned long>(pid));
    return buf;
}

} // namespace

SystemCursorGuard::SystemCursorGuard() {
    captureStockHandles();
}

SystemCursorGuard::~SystemCursorGuard() {
    restore();
    stopWatchdogCleanly();
}

void SystemCursorGuard::captureStockHandles() {
    for (int i = 0; i < kCursorShapeCount; ++i) {
        stockHandles_[i] = LoadCursorW(nullptr, kStockSpecs[i].resId);
    }
}

void SystemCursorGuard::forceRestoreSystemCursors() {
    SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0);
}

void SystemCursorGuard::ensureWatchdog() {
    if (watchdogProcess_) {
        DWORD wait = WaitForSingleObject(watchdogProcess_, 0);
        if (wait == WAIT_TIMEOUT) {
            return;
        }
        CloseHandle(watchdogProcess_);
        watchdogProcess_ = nullptr;
    }

    const DWORD myPid = GetCurrentProcessId();
    const std::wstring evName = MakeCleanExitEventName(myPid);
    if (!cleanExitEvent_) {
        cleanExitEvent_ = CreateEventW(nullptr, TRUE, FALSE, evName.c_str());
    }
    if (cleanExitEvent_) {
        ResetEvent(cleanExitEvent_);
    }

    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) {
        return;
    }

    wchar_t cmdLine[MAX_PATH + 64] = {};
    swprintf_s(cmdLine, L"\"%s\" --watchdog %lu", exePath, static_cast<unsigned long>(myPid));

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(
            exePath, cmdLine, nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW | IDLE_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        watchdogProcess_ = pi.hProcess;
    }
}

void SystemCursorGuard::stopWatchdogCleanly() {
    if (cleanExitEvent_) {
        SetEvent(cleanExitEvent_);
        CloseHandle(cleanExitEvent_);
        cleanExitEvent_ = nullptr;
    }
    if (watchdogProcess_) {
        WaitForSingleObject(watchdogProcess_, 300);
        CloseHandle(watchdogProcess_);
        watchdogProcess_ = nullptr;
    }
}

bool SystemCursorGuard::hide() {
    if (hidden_) {
        return true;
    }

    captureStockHandles();
    ensureWatchdog();

    bool anyOk = false;
    for (DWORD id : kCursorIds) {
        HCURSOR blank = CreateBlankCursor();
        if (!blank) {
            continue;
        }
        if (SetSystemCursor(blank, id)) {
            anyOk = true;
        } else {
            DestroyCursor(blank);
        }
    }

    hidden_ = anyOk;
    return anyOk;
}

void SystemCursorGuard::restore() {
    // Always invoke SPI_SETCURSORS unconditionally so normal exit, toggles, or
    // recovery calls guarantee visible standard Windows cursors.
    forceRestoreSystemCursors();
    hidden_ = false;
}

CursorShape SystemCursorGuard::detectCurrentShape(int ptX, int ptY) const {
    CURSORINFO ci{};
    ci.cbSize = sizeof(ci);
    if (GetCursorInfo(&ci) && ci.hCursor != nullptr) {
        for (int i = 0; i < kCursorShapeCount; ++i) {
            if (stockHandles_[i] && ci.hCursor == stockHandles_[i]) {
                return kStockSpecs[i].shape;
            }
        }
    }

    // Safe non-blocking fallback for custom resize borders / edit controls.
    POINT pt{ ptX, ptY };
    HWND under = WindowFromPoint(pt);
    if (under) {
        DWORD_PTR hit = HTNOWHERE;
        const LPARAM lp = MAKELPARAM(ptX, ptY);
        if (SendMessageTimeoutW(under, WM_NCHITTEST, 0, lp, SMTO_ABORTIFHUNG | SMTO_BLOCK, 12, &hit)) {
            switch (static_cast<int>(hit)) {
            case HTLEFT:
            case HTRIGHT:       return CursorShape::SizeWE;
            case HTTOP:
            case HTBOTTOM:      return CursorShape::SizeNS;
            case HTTOPLEFT:
            case HTBOTTOMRIGHT: return CursorShape::SizeNWSE;
            case HTTOPRIGHT:
            case HTBOTTOMLEFT:  return CursorShape::SizeNESW;
            default:            break;
            }
        }
        wchar_t cls[64] = {};
        if (GetClassNameW(under, cls, 64) > 0) {
            if (_wcsicmp(cls, L"Edit") == 0 || _wcsicmp(cls, L"RichEdit20W") == 0 ||
                wcsstr(cls, L"RICHEDIT") != nullptr || wcsstr(cls, L"Scintilla") != nullptr) {
                return CursorShape::IBeam;
            }
        }
    }

    return CursorShape::Arrow;
}

int SystemCursorGuard::runWatchdog(DWORD parentPid) {
    HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, parentPid);
    if (!parent) {
        forceRestoreSystemCursors();
        return 0;
    }

    const std::wstring evName = MakeCleanExitEventName(parentPid);
    HANDLE cleanEv = OpenEventW(SYNCHRONIZE, FALSE, evName.c_str());

    if (cleanEv) {
        HANDLE waits[2] = { parent, cleanEv };
        const DWORD res = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
        if (res == WAIT_OBJECT_0) {
            forceRestoreSystemCursors();
        }
        CloseHandle(cleanEv);
    } else {
        WaitForSingleObject(parent, INFINITE);
        forceRestoreSystemCursors();
    }

    CloseHandle(parent);
    return 0;
}

} // namespace tc

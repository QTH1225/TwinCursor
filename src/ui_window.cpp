#include "ui_window.h"
#include "config_store.h"
#include "device_info.h"

#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace tc {

namespace {

constexpr wchar_t kMainWndClass[]   = L"TwinCursor_MainWnd";
constexpr wchar_t kBannerWndClass[] = L"TwinCursor_CalibBanner";
constexpr UINT    kTrayIconId       = 1;

constexpr UINT_PTR kTimerAnimId     = 1;
constexpr UINT_PTR kTimerTopmostId  = 2;
constexpr UINT_PTR kTimerDevPollId  = 3;
constexpr UINT_PTR kTimerShapeId    = 4;

// Logical client size at 96 DPI (scaled crisply by Per-Monitor V2 DPI)
constexpr int kLogicalWinW = 620;
constexpr int kLogicalWinH = 656;

enum UiAction : int {
    kActNone = 0,
    kActToggleDual,
    kActToggleAppearance,
    kActToggleLang,
    kActTab,
    kActCalibrate,
    kActSwapHands,
    kActPreview,
    kActSpeedPreset,
    kActToggleSameParams,
    kActSliderRightSens,
    kActSliderLeftSens,
    kActNudgeRight,
    kActNudgeLeft,
    kActToggleAccel,
    kActSimMode,
    kActToggleSwapLeftBtn,
    kActToggleSwapSideBtn,
    kActToggleUnboundRight,
    kActCursorTheme,
    kActCursorScale,
    kActToggleMirrorIcon,
    kActToggleBadge,
    kActToggleRipple,
    kActToggleAutoShape,
    kActToggleShapeTint,
    kActToggleShapeItem,
    kActRefreshDevices,
    kActRestartAdmin,
    kActRestoreCursor,
    kActExit,
};

enum TrayMenuCmd : int {
    kMenuOpen        = 2001,
    kMenuToggleDual  = 2002,
    kMenuCalibrate   = 2003,
    kMenuSwapHands   = 2004,
    kMenuPreview     = 2005,
    kMenuSwapLeftBtn = 2006,
    kMenuMirrorIcon  = 2007,
    kMenuAutoShape   = 2008,
    kMenuRipple      = 2009,
    kMenuBadge       = 2010,
    kMenuAppLight    = 2011,
    kMenuAppDark     = 2012,
    kMenuLangZh      = 2013,
    kMenuLangEn      = 2014,
    kMenuThemeDual   = 2015,
    kMenuThemeClass  = 2016,
    kMenuThemeNeon   = 2017,
    kMenuRestoreCur  = 2018,
    kMenuAdmin       = 2019,
    kMenuExit        = 2020,
};

inline const wchar_t* T(bool en, const wchar_t* zh, const wchar_t* enStr) {
    return en ? enStr : zh;
}

constexpr float kScaleOptions[4] = { 1.0f, 1.25f, 1.5f, 2.0f };
constexpr float kLeftRatioPresets[6] = { 1.0f, 0.5f, 0.75f, 1.25f, 1.5f, 2.0f };

int ScalePx(int px, int dpi) {
    return MulDiv(px, dpi, 96);
}

int QueryDpiForWindow(HWND hwnd) {
    using GetDpiForWindowFn = UINT (WINAPI*)(HWND);
    static GetDpiForWindowFn fn = []() {
        GetDpiForWindowFn p = nullptr;
        FARPROC raw = GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
        std::memcpy(&p, &raw, sizeof(p));
        return p;
    }();
    if (fn && hwnd) {
        const UINT d = fn(hwnd);
        if (d > 0) return static_cast<int>(d);
    }
    HDC dc = GetDC(hwnd);
    const int d = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(hwnd, dc);
    return d > 0 ? d : 96;
}

struct UiPalette {
    bool isDark = false;
    Gdiplus::Color bg;
    Gdiplus::Color headerBg;
    Gdiplus::Color cardBg;
    Gdiplus::Color cardHover;
    Gdiplus::Color cardBorder;
    Gdiplus::Color subtleBg;
    Gdiplus::Color textPrimary;
    Gdiplus::Color textMuted;
    Gdiplus::Color accentBlue;
    Gdiplus::Color accentBlueSoft;
    Gdiplus::Color accentCoral;
    Gdiplus::Color accentCoralSoft;
    Gdiplus::Color greenDot;
    Gdiplus::Color warnBg;
    Gdiplus::Color warnText;
    Gdiplus::Color toggleOff;
    Gdiplus::Color primaryBtnText;
    Gdiplus::Color dangerText;
    Gdiplus::Color dangerBg;
    Gdiplus::Color dangerBorder;
};

UiPalette MakeUiPalette(bool dark) {
    UiPalette p;
    p.isDark = dark;
    if (dark) {
        p.bg              = Gdiplus::Color(255, 13, 19, 33);   // #0D1321
        p.headerBg        = Gdiplus::Color(255, 18, 26, 44);   // #121A2C
        p.cardBg          = Gdiplus::Color(255, 24, 34, 54);   // #182236
        p.cardHover       = Gdiplus::Color(255, 33, 46, 72);   // #212E48
        p.cardBorder      = Gdiplus::Color(255, 44, 58, 84);   // #2C3A54
        p.subtleBg        = Gdiplus::Color(255, 15, 23, 40);   // #0F1728
        p.textPrimary     = Gdiplus::Color(255, 241, 245, 249);// #F1F5F9
        p.textMuted       = Gdiplus::Color(255, 148, 163, 184);// #94A3B8
        p.accentBlue      = Gdiplus::Color(255, 56, 189, 248); // #38BDF8
        p.accentBlueSoft  = Gdiplus::Color(255, 21, 52, 76);
        p.accentCoral     = Gdiplus::Color(255, 251, 113, 133);// #FB7185
        p.accentCoralSoft = Gdiplus::Color(255, 68, 30, 44);
        p.greenDot        = Gdiplus::Color(255, 52, 211, 153);
        p.warnBg          = Gdiplus::Color(255, 59, 41, 16);
        p.warnText        = Gdiplus::Color(255, 253, 224, 71);
        p.toggleOff       = Gdiplus::Color(255, 58, 72, 98);
        p.primaryBtnText  = Gdiplus::Color(255, 10, 15, 28);
        p.dangerText      = Gdiplus::Color(255, 253, 164, 175);
        p.dangerBg        = Gdiplus::Color(255, 56, 24, 34);
        p.dangerBorder    = Gdiplus::Color(255, 127, 45, 62);
    } else {
        p.bg              = Gdiplus::Color(255, 243, 246, 251);// #F3F6FB
        p.headerBg        = Gdiplus::Color(255, 255, 255, 255);// #FFFFFF
        p.cardBg          = Gdiplus::Color(255, 255, 255, 255);// #FFFFFF
        p.cardHover       = Gdiplus::Color(255, 241, 245, 249);// #F1F5F9
        p.cardBorder      = Gdiplus::Color(255, 222, 229, 238);// #DEE5EE
        p.subtleBg        = Gdiplus::Color(255, 237, 242, 248);// #EDF2F8
        p.textPrimary     = Gdiplus::Color(255, 15, 23, 42);   // #0F172A
        p.textMuted       = Gdiplus::Color(255, 100, 116, 139);// #64748B
        p.accentBlue      = Gdiplus::Color(255, 2, 132, 199);  // #0284C7
        p.accentBlueSoft  = Gdiplus::Color(255, 224, 242, 254);
        p.accentCoral     = Gdiplus::Color(255, 225, 79, 62);  // #E14F3E
        p.accentCoralSoft = Gdiplus::Color(255, 254, 234, 231);
        p.greenDot        = Gdiplus::Color(255, 16, 185, 129);
        p.warnBg          = Gdiplus::Color(255, 254, 243, 199);
        p.warnText        = Gdiplus::Color(255, 146, 64, 14);
        p.toggleOff       = Gdiplus::Color(255, 203, 213, 225);
        p.primaryBtnText  = Gdiplus::Color(255, 255, 255, 255);
        p.dangerText      = Gdiplus::Color(255, 185, 28, 28);
        p.dangerBg        = Gdiplus::Color(255, 254, 242, 242);
        p.dangerBorder    = Gdiplus::Color(255, 254, 202, 202);
    }
    return p;
}

void AddRoundRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    const float rad = std::min(r, std::min(w, h) * 0.5f);
    if (rad <= 0.1f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    const float d = rad * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void FillRoundRect(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, const Gdiplus::Color& fill) {
    Gdiplus::GraphicsPath p;
    AddRoundRect(p, x, y, w, h, r);
    Gdiplus::SolidBrush b(fill);
    g.FillPath(&b, &p);
}

void DrawRoundCard(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, const Gdiplus::Color& fill, const Gdiplus::Color& border, float strokeW = 1.0f) {
    Gdiplus::GraphicsPath p;
    AddRoundRect(p, x, y, w, h, r);
    Gdiplus::SolidBrush b(fill);
    g.FillPath(&b, &p);
    Gdiplus::Pen pen(border, strokeW);
    g.DrawPath(&pen, &p);
}

std::wstring FormatSens(float v) {
    wchar_t buf[32] = {};
    swprintf_s(buf, L"%.2fx", static_cast<double>(v));
    return buf;
}

RECT MakeRect(float x, float y, float w, float h) {
    RECT r;
    r.left   = static_cast<LONG>(std::lround(x));
    r.top    = static_cast<LONG>(std::lround(y));
    r.right  = static_cast<LONG>(std::lround(x + w));
    r.bottom = static_cast<LONG>(std::lround(y + h));
    return r;
}

bool PtInRectF(const RECT& r, int x, int y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

} // namespace

MainAppWindow::~MainAppWindow() {
    if (hwnd_) {
        KillTimer(hwnd_, kTimerAnimId);
        KillTimer(hwnd_, kTimerTopmostId);
        KillTimer(hwnd_, kTimerDevPollId);
        KillTimer(hwnd_, kTimerShapeId);
    }
    unregisterHotkeys();
    inputThread_.stop();
    cursorGuard_.restore();
    overlays_.destroy();
    removeTrayIcon();
    hideCalibBanner();

    if (iconOff_)    DestroyIcon(iconOff_);
    if (iconOn_)     DestroyIcon(iconOn_);
    if (iconCalib_)  DestroyIcon(iconCalib_);
    if (iconMainLg_) DestroyIcon(iconMainLg_);
}

bool MainAppWindow::resolveIsDark() const {
    return cfg_.uiAppearance == UiAppearance::Dark;
}

void MainAppWindow::applyWindowThemeAttrs() {
    if (!hwnd_) return;
    const BOOL dark = resolveIsDark() ? TRUE : FALSE;
    // DWMWA_USE_IMMERSIVE_DARK_MODE (20)
    DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
    // DWMWA_CAPTION_COLOR (35) matches header seamlessly on Windows 11
    COLORREF caption = dark ? RGB(18, 26, 44) : RGB(255, 255, 255);
    DwmSetWindowAttribute(hwnd_, 35, &caption, sizeof(caption));
    // DWMWA_WINDOW_CORNER_PREFERENCE (33) = DWMWCP_ROUND (2)
    DWORD corner = 2;
    DwmSetWindowAttribute(hwnd_, 33, &corner, sizeof(corner));
}

bool MainAppWindow::isRunningAsAdmin() const {
    BOOL admin = FALSE;
    SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
    PSID adminGroup = nullptr;
    if (AllocateAndInitializeSid(&ntAuth, 2, SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
        CheckTokenMembership(nullptr, adminGroup, &admin);
        FreeSid(adminGroup);
    }
    return admin != FALSE;
}

void MainAppWindow::restartAsAdmin() {
    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) return;
    setDualMode(false);
    saveCurrentConfig();
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.lpVerb = L"runas";
    sei.lpFile = exePath;
    sei.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&sei)) {
        quitting_ = true;
        DestroyWindow(hwnd_);
    }
}

bool MainAppWindow::create(HINSTANCE hInst, bool startMinimized) {
    hInst_ = hInst;
    configPath_ = GetConfigFilePath();
    cfg_ = LoadConfig(configPath_);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr; // Fully double-buffered GDI+ paint
    wc.lpszClassName = kMainWndClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    WNDCLASSEXW bc{};
    bc.cbSize = sizeof(bc);
    bc.lpfnWndProc = CalibBannerProc;
    bc.hInstance = hInst_;
    bc.lpszClassName = kBannerWndClass;
    RegisterClassExW(&bc);

    dpi_ = QueryDpiForWindow(nullptr);

    const int iconSm = ScalePx(16, dpi_);
    const int iconLg = ScalePx(32, dpi_);
    iconOff_    = CreateTwinCursorAppIcon(iconSm, 0);
    iconOn_     = CreateTwinCursorAppIcon(iconSm, 1);
    iconCalib_  = CreateTwinCursorAppIcon(iconSm, 2);
    iconMainLg_ = CreateTwinCursorAppIcon(iconLg, 1);

    const int winW = ScalePx(kLogicalWinW, dpi_);
    const int winH = ScalePx(kLogicalWinH, dpi_);
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

    RECT wr{ 0, 0, winW, winH };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    const int fullW = wr.right - wr.left;
    const int fullH = wr.bottom - wr.top;
    const int sx = (GetSystemMetrics(SM_CXSCREEN) - fullW) / 2;
    const int sy = (GetSystemMetrics(SM_CYSCREEN) - fullH) / 2;

    hwnd_ = CreateWindowExW(
        0, kMainWndClass,
        cfg_.uiLang == UiLang::En ? L"TwinCursor — Dual Mirrored Mice" : kAppTitle,
        style,
        sx, sy, fullW, fullH,
        nullptr, nullptr, hInst_, this);
    if (!hwnd_) return false;

    dpi_ = QueryDpiForWindow(hwnd_);
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(iconOn_));
    SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(iconMainLg_));
    applyWindowThemeAttrs();

    overlays_.create(hInst_);
    overlays_.applyConfig(cfg_, dpi_);

    if (!inputThread_.start(hInst_, hwnd_, cfg_)) {
        MessageBoxW(hwnd_, L"无法初始化 Raw Input 或全局鼠标钩子。", kAppName, MB_ICONERROR | MB_OK);
        return false;
    }

    registerHotkeys();
    addTrayIcon();
    refreshDevicesList();
    updateTrayIcon();

    SetTimer(hwnd_, kTimerDevPollId, 350, nullptr);

    if (!startMinimized) {
        ShowWindow(hwnd_, SW_SHOWNORMAL);
        UpdateWindow(hwnd_);
    } else {
        showTrayBalloon(L"TwinCursor v2.0 已就绪", L"按 Ctrl+Alt+M 开启双鼠标，右键托盘图标打开设置。");
    }
    return true;
}

void MainAppWindow::requestRepaint() {
    if (hwnd_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void MainAppWindow::syncAnimTimer() {
    const bool need = cfg_.enabled && calibSnap_.phase == CalibrationPhase::Idle && overlays_.needsAnimationTimer();
    if (need && !animTimerActive_) {
        SetTimer(hwnd_, kTimerAnimId, 16, nullptr);
        animTimerActive_ = true;
    } else if (!need && animTimerActive_) {
        KillTimer(hwnd_, kTimerAnimId);
        animTimerActive_ = false;
    }
}

void MainAppWindow::paintPanel(HDC targetDC) {
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const int W = rc.right - rc.left;
    const int H = rc.bottom - rc.top;
    if (W <= 0 || H <= 0) return;

    HDC memDC = CreateCompatibleDC(targetDC);
    HBITMAP memBmp = CreateCompatibleBitmap(targetDC, W, H);
    HBITMAP oldBmp = static_cast<HBITMAP>(SelectObject(memDC, memBmp));

    hitRegions_.clear();
    const float sc = static_cast<float>(dpi_) / 96.0f;
    auto px = [&](float v) { return v * sc; };

    const bool dark = resolveIsDark();
    const bool en = (cfg_.uiLang == UiLang::En);
    const UiPalette pal = MakeUiPalette(dark);

    {
        Gdiplus::Graphics g(memDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        // Background
        Gdiplus::SolidBrush bgBr(pal.bg);
        g.FillRectangle(&bgBr, 0, 0, W, H);

        // Fonts: Microsoft YaHei UI renders razor-sharp ClearType Chinese + crisp Latin numerals
        Gdiplus::FontFamily fam(L"Microsoft YaHei UI");
        Gdiplus::Font fTitle(&fam, px(18.0f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fVer(&fam, px(10.0f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fSub(&fam, px(11.5f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font fSec(&fam, px(12.5f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fBody(&fam, px(12.0f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font fBold(&fam, px(12.0f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fSmall(&fam, px(10.5f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font fSmallBold(&fam, px(10.5f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);

        Gdiplus::StringFormat sfLeft, sfCenter, sfRight;
        sfLeft.SetAlignment(Gdiplus::StringAlignmentNear);
        sfLeft.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        sfCenter.SetAlignment(Gdiplus::StringAlignmentCenter);
        sfCenter.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        sfRight.SetAlignment(Gdiplus::StringAlignmentFar);
        sfRight.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        Gdiplus::SolidBrush txtMain(pal.textPrimary);
        Gdiplus::SolidBrush txtMute(pal.textMuted);

        auto addHit = [&](float x, float y, float w, float h, int act, int arg = 0) {
            hitRegions_.push_back({ MakeRect(x, y, w, h), act, arg });
        };

        auto isHover = [&](int act, int arg = 0) {
            return hoverAction_ == act && hoverArg_ == arg;
        };

        auto drawPillBtn = [&](float x, float y, float w, float h, const wchar_t* text, int act, int arg, bool primary, bool activeAccent, bool coralAccent = false) {
            const bool hov = isHover(act, arg);
            Gdiplus::Color fill = pal.cardBg;
            Gdiplus::Color border = pal.cardBorder;
            Gdiplus::Color fg = pal.textPrimary;

            if (primary) {
                fill = activeAccent ? (coralAccent ? pal.accentCoral : pal.accentBlue) : pal.cardHover;
                if (activeAccent) {
                    border = fill;
                    fg = pal.primaryBtnText;
                }
                if (hov) {
                    fill = activeAccent
                        ? Gdiplus::Color(232, fill.GetR(), fill.GetG(), fill.GetB())
                        : pal.accentBlueSoft;
                }
            } else if (activeAccent) {
                fill = coralAccent ? pal.accentCoralSoft : pal.accentBlueSoft;
                border = coralAccent ? pal.accentCoral : pal.accentBlue;
                fg = coralAccent ? pal.accentCoral : pal.accentBlue;
            } else if (hov) {
                fill = pal.cardHover;
            }

            DrawRoundCard(g, x, y, w, h, px(8.0f), fill, border, 1.0f);
            Gdiplus::SolidBrush fgBr(fg);
            g.DrawString(text, -1, primary ? &fBold : &fBody, Gdiplus::RectF(x, y, w, h), &sfCenter, &fgBr);
            addHit(x, y, w, h, act, arg);
        };

        auto drawToggle = [&](float x, float y, float w, const wchar_t* label, bool on, int act, bool coral = false) {
            const float h = px(26.0f);
            const bool hov = isHover(act, 0);
            if (hov) {
                FillRoundRect(g, x - px(4.0f), y - px(1.0f), w + px(8.0f), h + px(2.0f), px(6.0f), pal.cardHover);
            }
            const float sw = px(38.0f);
            const float sh = px(20.0f);
            const float sx = x + w - sw;
            const float sy = y + (h - sh) * 0.5f;

            Gdiplus::Color track = on ? (coral ? pal.accentCoral : pal.accentBlue) : pal.toggleOff;
            FillRoundRect(g, sx, sy, sw, sh, sh * 0.5f, track);
            const float kr = sh - px(4.0f);
            const float kx = on ? (sx + sw - kr - px(2.0f)) : (sx + px(2.0f));
            Gdiplus::SolidBrush knob(Gdiplus::Color(255, 255, 255, 255));
            g.FillEllipse(&knob, kx, sy + px(2.0f), kr, kr);

            g.DrawString(label, -1, &fBody, Gdiplus::RectF(x, y, w - sw - px(10.0f), h), &sfLeft, &txtMain);
            addHit(x, y, w, h, act, 0);
        };

        auto drawSegmented = [&](float x, float y, float w, float h, const wchar_t* const* labels, int count, int selected, int act) {
            DrawRoundCard(g, x, y, w, h, px(8.0f), pal.subtleBg, pal.cardBorder, 1.0f);
            const float pad = px(3.0f);
            const float iw = (w - pad * 2.0f) / static_cast<float>(count);
            for (int i = 0; i < count; ++i) {
                const float ix = x + pad + iw * i;
                const bool sel = (i == selected);
                const bool hov = isHover(act, i);
                if (sel) {
                    DrawRoundCard(g, ix, y + pad, iw, h - pad * 2.0f, px(6.0f), pal.cardBg, pal.accentBlue, 1.0f);
                } else if (hov) {
                    FillRoundRect(g, ix, y + pad, iw, h - pad * 2.0f, px(6.0f), pal.cardHover);
                }
                Gdiplus::SolidBrush fg(sel ? pal.accentBlue : pal.textMuted);
                g.DrawString(labels[i], -1, sel ? &fBold : &fBody, Gdiplus::RectF(ix, y, iw, h), &sfCenter, &fg);
                addHit(ix, y, iw, h, act, i);
            }
        };

        auto drawSlider = [&](float x, float y, float w, const wchar_t* label, float val, bool enabled, bool coral, int act, int nudgeAct, RECT& outTrack) {
            g.DrawString(label, -1, &fBody, Gdiplus::RectF(x, y, px(108.0f), px(24.0f)), &sfLeft, enabled ? &txtMain : &txtMute);
            const float tx = x + px(112.0f);
            const float tw = w - px(236.0f);
            const float ty = y + px(10.0f);
            const float th = px(4.5f);
            outTrack = MakeRect(tx - px(8.0f), y, tw + px(16.0f), px(24.0f));

            const float ratio = std::clamp((val - 0.4f) / 2.6f, 0.0f, 1.0f);
            const float kx = tx + tw * ratio;

            FillRoundRect(g, tx, ty, tw, th, th * 0.5f, pal.toggleOff);
            Gdiplus::Color fillCol = enabled ? (coral ? pal.accentCoral : pal.accentBlue) : pal.textMuted;
            FillRoundRect(g, tx, ty, std::max(th, tw * ratio), th, th * 0.5f, fillCol);

            // Knob
            const float kr = px(enabled ? 7.5f : 6.0f);
            Gdiplus::SolidBrush kOuter(fillCol);
            Gdiplus::SolidBrush kInner(Gdiplus::Color(255, 255, 255, 255));
            g.FillEllipse(&kOuter, kx - kr, ty + th * 0.5f - kr, kr * 2.0f, kr * 2.0f);
            g.FillEllipse(&kInner, kx - kr * 0.52f, ty + th * 0.5f - kr * 0.52f, kr * 1.04f, kr * 1.04f);

            const std::wstring vs = FormatSens(val);
            Gdiplus::SolidBrush vBr(enabled ? (coral ? pal.accentCoral : pal.accentBlue) : pal.textMuted);
            g.DrawString(vs.c_str(), -1, &fBold, Gdiplus::RectF(tx + tw + px(8.0f), y, px(50.0f), px(24.0f)), &sfRight, &vBr);
            if (enabled) {
                addHit(tx - px(8.0f), y, tw + px(16.0f), px(24.0f), act, 0);
                // Crisp -/+ fine nudge buttons (±0.10x)
                const float bx = tx + tw + px(64.0f);
                const float bw = px(26.0f);
                drawPillBtn(bx, y + px(1.0f), bw, px(22.0f), L"−", nudgeAct, -1, false, false);
                drawPillBtn(bx + bw + px(4.0f), y + px(1.0f), bw, px(22.0f), L"+", nudgeAct, 1, false, false);
            }
        };

        // ---- TOP HERO HEADER ----
        const float hdrH = px(82.0f);
        Gdiplus::SolidBrush hdrBr(pal.headerBg);
        g.FillRectangle(&hdrBr, 0.0f, 0.0f, static_cast<float>(W), hdrH);
        // Subtle twin-color accent hairline along top edge
        Gdiplus::SolidBrush lTop(cfg_.enabled ? pal.accentCoral : pal.cardBorder);
        Gdiplus::SolidBrush rTop(cfg_.enabled ? pal.accentBlue : pal.cardBorder);
        g.FillRectangle(&lTop, 0.0f, 0.0f, W * 0.5f, px(3.0f));
        g.FillRectangle(&rTop, W * 0.5f, 0.0f, W * 0.5f, px(3.0f));
        Gdiplus::Pen hdrSep(pal.cardBorder, 1.0f);
        g.DrawLine(&hdrSep, 0.0f, hdrH, static_cast<float>(W), hdrH);

        // Brand miniature twin arrows
        DrawRoundCard(g, px(20.0f), px(18.0f), px(44.0f), px(44.0f), px(11.0f), Gdiplus::Color(255, 15, 23, 42), pal.cardBorder, 1.0f);
        CursorRenderParams lp, rp;
        lp.hand = Hand::Left; lp.shape = CursorShape::Arrow; lp.mirrored = true; lp.theme = cfg_.theme; lp.scale = px(0.68f); lp.showBadge = false;
        rp.hand = Hand::Right; rp.shape = CursorShape::Arrow; rp.mirrored = false; rp.theme = cfg_.theme; rp.scale = px(0.68f); rp.showBadge = false;
        DrawCursorShapeOnGraphics(&g, px(36.0f), px(40.0f), lp);
        DrawCursorShapeOnGraphics(&g, px(48.0f), px(40.0f), rp);

        // Title + Version pill
        g.DrawString(L"TwinCursor", -1, &fTitle, Gdiplus::RectF(px(76.0f), px(17.0f), px(160.0f), px(26.0f)), &sfLeft, &txtMain);
        FillRoundRect(g, px(186.0f), px(22.0f), px(40.0f), px(17.0f), px(8.5f), pal.accentBlueSoft);
        Gdiplus::SolidBrush vb(pal.accentBlue);
        g.DrawString(L"v2.0", -1, &fSmallBold, Gdiplus::RectF(px(186.0f), px(22.0f), px(40.0f), px(17.0f)), &sfCenter, &vb);

        const wchar_t* statusStr =
            (calibSnap_.phase == CalibrationPhase::WaitRight) ? T(en, L"校准中 1/2：请晃动【右手鼠标】", L"Step 1/2: Move Right mouse") :
            (calibSnap_.phase == CalibrationPhase::WaitLeft)  ? T(en, L"校准中 2/2：请晃动【左手鼠标】", L"Step 2/2: Move Left mouse") :
            (cfg_.enabled && cfg_.leftPreviewMode) ? T(en, L"左手单鼠镜像预览中（右键为主点击）", L"Left preview ON (R-click = Primary)") :
            (cfg_.enabled ? T(en, L"双鼠标镜像已开启 · 全状态跟随变形", L"Active · 13 cursor shapes synced") : T(en, L"已关闭 · 当前为正常系统单光标", L"Disabled · Standard Windows cursor"));
        Gdiplus::SolidBrush stBr(cfg_.enabled ? pal.accentBlue : pal.textMuted);
        g.DrawString(statusStr, -1, &fSub, Gdiplus::RectF(px(76.0f), px(43.0f), px(224.0f), px(20.0f)), &sfLeft, &stBr);

        // Compact language toggle (中 / EN)
        drawPillBtn(px(304.0f), px(24.0f), px(48.0f), px(34.0f), en ? L"中" : L"EN", kActToggleLang, 0, false, false);

        // Two-state Appearance segmented switcher (亮色 / 暗色 only — no Auto!)
        const wchar_t* appLabels[2] = { T(en, L"☀ 亮色", L"☀ Light"), T(en, L"☾ 暗色", L"☾ Dark") };
        drawSegmented(px(358.0f), px(24.0f), px(108.0f), px(34.0f), appLabels, 2, dark ? 1 : 0, kActToggleAppearance);

        // Main Enable/Disable CTA
        drawPillBtn(
            px(474.0f), px(22.0f), px(126.0f), px(38.0f),
            cfg_.enabled ? T(en, L"关闭双鼠标", L"Disable") : T(en, L"开启双鼠标", L"Enable"),
            kActToggleDual, 0, true, cfg_.enabled, false);

        // ---- TAB BAR ----
        const wchar_t* tabNames[3] = {
            T(en, L"常规与手感", L"General & Speed"),
            T(en, L"光标与状态 (13)", L"Cursors (13)"),
            T(en, L"设备与快捷键", L"Devices & Keys")
        };
        drawSegmented(px(20.0f), px(96.0f), px(580.0f), px(36.0f), tabNames, 3, activeTab_, kActTab);

        const float cx = px(20.0f);
        const float cw = px(580.0f);

        if (activeTab_ == 0) {
            // ===== TAB 1: GENERAL & SPEED =====
            DrawRoundCard(g, cx, px(146.0f), cw, px(92.0f), px(12.0f), pal.cardBg, pal.cardBorder);
            g.DrawString(T(en, L"快速操作", L"Quick Actions"), -1, &fSec, Gdiplus::RectF(cx + px(16.0f), px(155.0f), px(200.0f), px(20.0f)), &sfLeft, &txtMain);

            drawPillBtn(cx + px(16.0f), px(182.0f), px(180.0f), px(40.0f), T(en, L"校准绑定双鼠标  C", L"Bind Mice  C"), kActCalibrate, 0, false, false);
            drawPillBtn(cx + px(206.0f), px(182.0f), px(170.0f), px(40.0f), T(en, L"互换左右手  S", L"Swap Hands  S"), kActSwapHands, 0, false, false);
            drawPillBtn(cx + px(386.0f), px(182.0f), px(178.0f), px(40.0f),
                cfg_.leftPreviewMode ? T(en, L"左手预览：开  L", L"Left Preview: ON  L") : T(en, L"单鼠左手预览  L", L"Left Preview  L"),
                kActPreview, 0, false, cfg_.leftPreviewMode, true);

            // Card 2: Direct Per-Hand Speed Sliders
            DrawRoundCard(g, cx, px(252.0f), cw, px(198.0f), px(12.0f), pal.cardBg, pal.cardBorder);
            g.DrawString(T(en, L"左右鼠标速度调节", L"Per-Hand Speed"), -1, &fSec, Gdiplus::RectF(cx + px(16.0f), px(262.0f), px(200.0f), px(20.0f)), &sfLeft, &txtMain);

            const float effLeftVal = cfg_.sameParamsForBoth ? cfg_.sensitivity : cfg_.leftSensitivity;
            const float curRatio = (cfg_.sensitivity > 0.01f) ? (effLeftVal / cfg_.sensitivity) : 1.0f;
            wchar_t ratioTxt[64] = {};
            if (en) {
                swprintf_s(ratioTxt, L"Ratio: Left = Right × %.2f", static_cast<double>(curRatio));
            } else {
                swprintf_s(ratioTxt, L"当前比例：左手 = 右手 × %.2f", static_cast<double>(curRatio));
            }
            FillRoundRect(g, cx + px(378.0f), px(260.0f), px(186.0f), px(22.0f), px(11.0f), pal.subtleBg);
            g.DrawString(ratioTxt, -1, &fSmallBold, Gdiplus::RectF(cx + px(378.0f), px(260.0f), px(186.0f), px(22.0f)), &sfCenter, &txtMute);

            // Quick ratio chips
            const wchar_t* presetLabelsZh[6] = { L"1:1 相同", L"左×0.5", L"左×0.75", L"左×1.25", L"左×1.5", L"左×2.0" };
            const wchar_t* presetLabelsEn[6] = { L"1:1 Same", L"L×0.5", L"L×0.75", L"L×1.25", L"L×1.5", L"L×2.0" };
            float px0 = cx + px(16.0f);
            for (int i = 0; i < 6; ++i) {
                const float pw = px(84.0f);
                const bool active = (i == 0 && cfg_.sameParamsForBoth) ||
                    (i > 0 && !cfg_.sameParamsForBoth && std::fabs(curRatio - kLeftRatioPresets[i]) < 0.04f);
                drawPillBtn(px0, px(290.0f), pw, px(26.0f), en ? presetLabelsEn[i] : presetLabelsZh[i], kActSpeedPreset, i, false, active, i > 0);
                px0 += pw + px(8.8f);
            }

            drawToggle(cx + px(16.0f), px(324.0f), cw - px(32.0f),
                T(en, L"锁定左右数值相同（关闭后可单独微调左手以抵消硬件 DPI 差异）", L"Lock identical speed values (turn off to compensate hardware DPI)"),
                cfg_.sameParamsForBoth, kActToggleSameParams, false);

            drawSlider(cx + px(16.0f), px(356.0f), cw - px(32.0f), T(en, L"右手 / 共同速度", L"Right / Shared"), cfg_.sensitivity, true, false, kActSliderRightSens, kActNudgeRight, sliderRightTrack_);
            drawSlider(cx + px(16.0f), px(386.0f), cw - px(32.0f), T(en, L"左手单独速度", L"Left Speed"), effLeftVal, !cfg_.sameParamsForBoth, true, kActSliderLeftSens, kActNudgeLeft, sliderLeftTrack_);

            drawToggle(cx + px(16.0f), px(416.0f), cw - px(32.0f),
                T(en, L"时间归一化指针加速（按 counts/ms，消除蓝牙/2.4G回报率差异）", L"Time-normalized acceleration (counts/ms, polling-rate invariant)"),
                cfg_.enableAcceleration, kActToggleAccel, false);

            // Card 3: Buttons & Simultaneous Clicking
            DrawRoundCard(g, cx, px(464.0f), cw, px(170.0f), px(12.0f), pal.cardBg, pal.cardBorder);
            g.DrawString(T(en, L"双手同时使用与对称按键", L"Simultaneous Use & Button Mirroring"), -1, &fSec, Gdiplus::RectF(cx + px(16.0f), px(474.0f), px(300.0f), px(22.0f)), &sfLeft, &txtMain);

            const wchar_t* simLabelsZh[3] = { L"自由抢占（即刻双点）", L"智能排队（松手补发）", L"拖拽保护（不中断）" };
            const wchar_t* simLabelsEn[3] = { L"Preempt (Instant)", L"Queue Tap (Replay)", L"Protect Drag" };
            drawSegmented(cx + px(16.0f), px(502.0f), cw - px(32.0f), px(34.0f), en ? simLabelsEn : simLabelsZh, 3, static_cast<int>(cfg_.simultaneousMode), kActSimMode);

            drawToggle(cx + px(16.0f), px(546.0f), cw - px(32.0f),
                T(en, L"左手鼠标：物理右键 ↔ 左键（左手食指 = 右手食指）", L"Left mouse: swap physical Right ↔ Left (symmetric index finger)"),
                cfg_.swapLeftButtons, kActToggleSwapLeftBtn, true);
            drawToggle(cx + px(16.0f), px(574.0f), cw - px(32.0f),
                T(en, L"左手鼠标同时互换侧键 (X1 ↔ X2)", L"Also swap Left mouse side buttons (X1 ↔ X2)"),
                cfg_.swapLeftSideButtons, kActToggleSwapSideBtn, true);
            drawToggle(cx + px(16.0f), px(602.0f), cw - px(32.0f),
                T(en, L"未绑定设备 / 笔记本触控板默认跟随右手（防误锁）", L"Unbound devices / touchpad follow Right cursor (safety fallback)"),
                cfg_.unboundFollowsRight, kActToggleUnboundRight, false);

        } else if (activeTab_ == 1) {
            // ===== TAB 2: CURSOR STYLES & ALL 13 STATES =====
            DrawRoundCard(g, cx, px(146.0f), cw, px(166.0f), px(12.0f), pal.cardBg, pal.cardBorder);
            g.DrawString(T(en, L"主题与镜像效果", L"Theme & Mirror Options"), -1, &fSec, Gdiplus::RectF(cx + px(16.0f), px(155.0f), px(220.0f), px(20.0f)), &sfLeft, &txtMain);

            const wchar_t* thNamesZh[3] = { L"双色镜像", L"纯净经典", L"霓虹趣味" };
            const wchar_t* thNamesEn[3] = { L"Dual Tint", L"Classic", L"Neon" };
            drawSegmented(cx + px(16.0f), px(180.0f), px(300.0f), px(32.0f), en ? thNamesEn : thNamesZh, 3, static_cast<int>(cfg_.theme), kActCursorTheme);

            const wchar_t* scNames[4] = { L"1.0x", L"1.25x", L"1.5x", L"2.0x" };
            int scIdx = 1;
            float bestD = 999.0f;
            for (int i = 0; i < 4; ++i) {
                float d = std::fabs(cfg_.cursorScale - kScaleOptions[i]);
                if (d < bestD) { bestD = d; scIdx = i; }
            }
            drawSegmented(cx + px(330.0f), px(180.0f), px(234.0f), px(32.0f), scNames, 4, scIdx, kActCursorScale);

            drawToggle(cx + px(16.0f), px(222.0f), px(262.0f), T(en, L"左手箭头/手型水平镜像 (↗)", L"Mirror Left arrow/hand (↗)"), cfg_.mirrorLeftCursor, kActToggleMirrorIcon, true);
            drawToggle(cx + px(302.0f), px(222.0f), px(262.0f), T(en, L"显示 L / R 角标", L"Show L / R badge"), cfg_.showHandBadge, kActToggleBadge, false);
            drawToggle(cx + px(16.0f), px(250.0f), px(262.0f), T(en, L"点击波纹（实=主点 / 虚=右键）", L"Click ripples (solid/dashed)"), cfg_.showClickRipple, kActToggleRipple, false);
            drawToggle(cx + px(302.0f), px(250.0f), px(262.0f), T(en, L"所有状态随手染色（蓝/珊瑚）", L"Tint all states per hand"), cfg_.shapeTintEnabled, kActToggleShapeTint, false);
            drawToggle(cx + px(16.0f), px(278.0f), cw - px(32.0f),
                T(en, L"自动跟随系统状态变形（文本框变蓝/珊瑚 I、边框变双向箭头）", L"Auto-switch cursor shape (blue/coral I-beam, resize arrows, hand)"),
                cfg_.autoCursorShape, kActToggleAutoShape, false);

            // Card 2: Interactive 13-shape configuration grid
            DrawRoundCard(g, cx, px(324.0f), cw, px(310.0f), px(12.0f), pal.cardBg, pal.cardBorder);
            g.DrawString(T(en, L"各状态光标配置（点击任意卡片可独立开关，关闭则保持箭头）", L"Per-State Cursor Shapes (click a tile to toggle; OFF falls back to Arrow)"), -1, &fSec, Gdiplus::RectF(cx + px(16.0f), px(334.0f), cw - px(32.0f), px(22.0f)), &sfLeft, &txtMain);

            const int cols = 4;
            const float gx0 = cx + px(16.0f);
            const float gy0 = px(362.0f);
            const float gap = px(8.0f);
            const float tw = (cw - px(32.0f) - gap * (cols - 1)) / cols;
            const float th = px(60.0f);

            for (int i = 0; i < kCursorShapeCount; ++i) {
                const int col = i % cols;
                const int row = i / cols;
                const float tx = gx0 + col * (tw + gap);
                const float ty = gy0 + row * (th + gap);

                const CursorShape sh = static_cast<CursorShape>(i);
                const bool on = cfg_.isShapeEnabled(sh) && (i == 0 || cfg_.autoCursorShape);
                const bool hov = isHover(kActToggleShapeItem, i);

                Gdiplus::Color fill = on ? (hov ? pal.cardHover : pal.subtleBg) : pal.bg;
                Gdiplus::Color brd  = (i == 0) ? pal.accentBlue : (on ? (hov ? pal.accentBlue : pal.cardBorder) : pal.cardBorder);
                DrawRoundCard(g, tx, ty, tw, th, px(8.0f), fill, brd, (on && hov) ? 1.4f : 1.0f);

                Gdiplus::SolidBrush dot(on ? pal.greenDot : pal.toggleOff);
                g.FillEllipse(&dot, tx + tw - px(12.0f), ty + px(7.0f), px(6.0f), px(6.0f));

                CursorRenderParams pl, pr;
                pl.hand = Hand::Left;  pl.shape = on ? sh : CursorShape::Arrow; pl.mirrored = cfg_.mirrorLeftCursor; pl.theme = cfg_.theme; pl.shapeTint = cfg_.shapeTintEnabled; pl.scale = px(0.76f); pl.showBadge = false; pl.spinnerDeg = 220.0f;
                pr.hand = Hand::Right; pr.shape = on ? sh : CursorShape::Arrow; pr.mirrored = false;                 pr.theme = cfg_.theme; pr.shapeTint = cfg_.shapeTintEnabled; pr.scale = px(0.76f); pr.showBadge = false; pr.spinnerDeg = 220.0f;
                DrawCursorShapeOnGraphics(&g, tx + tw * 0.34f, ty + px(24.0f), pl);
                DrawCursorShapeOnGraphics(&g, tx + tw * 0.66f, ty + px(24.0f), pr);

                g.DrawString(CursorShapeDisplayName(sh, en), -1, &fSmall, Gdiplus::RectF(tx + px(4.0f), ty + px(38.0f), tw - px(8.0f), px(20.0f)), &sfCenter, on ? &txtMain : &txtMute);
                if (i > 0) {
                    addHit(tx, ty, tw, th, kActToggleShapeItem, i);
                }
            }

        } else {
            // ===== TAB 3: DEVICES, SHORTCUTS & SAFETY =====
            DrawRoundCard(g, cx, px(146.0f), cw, px(246.0f), px(12.0f), pal.cardBg, pal.cardBorder);
            g.DrawString(T(en, L"已接入指针设备", L"Connected Pointer Devices"), -1, &fSec, Gdiplus::RectF(cx + px(16.0f), px(156.0f), px(240.0f), px(22.0f)), &sfLeft, &txtMain);
            drawPillBtn(cx + px(480.0f), px(154.0f), px(84.0f), px(26.0f), T(en, L"刷新列表", L"Refresh"), kActRefreshDevices, 0, false, false);

            const size_t maxShow = std::min<size_t>(devices_.size(), 5);
            const float ry0 = px(188.0f);
            const float rh  = px(38.0f);
            for (size_t i = 0; i < maxShow; ++i) {
                const auto& d = devices_[i];
                const float ry = ry0 + i * rh;
                if (i > 0) {
                    Gdiplus::Pen sep(pal.cardBorder, 1.0f);
                    g.DrawLine(&sep, cx + px(16.0f), ry, cx + cw - px(16.0f), ry);
                }

                const bool isR = (d.role == Hand::Right);
                const bool isL = (d.role == Hand::Left);
                Gdiplus::Color badgeBg = isR ? pal.accentBlueSoft : (isL ? pal.accentCoralSoft : pal.subtleBg);
                Gdiplus::Color badgeFg = isR ? pal.accentBlue     : (isL ? pal.accentCoral     : pal.textMuted);
                FillRoundRect(g, cx + px(16.0f), ry + px(8.0f), px(74.0f), px(22.0f), px(6.0f), badgeBg);
                Gdiplus::SolidBrush bFg(badgeFg);
                const wchar_t* rTxt = isR ? T(en, L"右手 ↖", L"Right ↖")
                                    : (isL ? T(en, L"左手 ↗", L"Left ↗")
                                           : (cfg_.unboundFollowsRight ? T(en, L"跟随右手", L"→ Right") : T(en, L"忽略", L"Ignore")));
                g.DrawString(rTxt, -1, &fSmallBold, Gdiplus::RectF(cx + px(16.0f), ry + px(8.0f), px(74.0f), px(22.0f)), &sfCenter, &bFg);

                std::wstring nm = d.friendlyName;
                if (d.isBluetooth) nm += en ? L"  [BT]" : L"  [蓝牙]";
                if (d.isPrecisionTouchpad) nm += en ? L"  [Touchpad]" : L"  [触控板]";
                g.DrawString(nm.c_str(), -1, &fBody, Gdiplus::RectF(cx + px(100.0f), ry, px(300.0f), rh), &sfLeft, &txtMain);
                g.DrawString(d.vidPid.c_str(), -1, &fSmall, Gdiplus::RectF(cx + px(398.0f), ry, px(106.0f), rh), &sfRight, &txtMute);

                const bool active = (i < deviceActiveCache_.size()) && deviceActiveCache_[i];
                Gdiplus::SolidBrush dot(active ? pal.greenDot : pal.toggleOff);
                g.FillEllipse(&dot, cx + px(516.0f), ry + px(15.0f), px(8.0f), px(8.0f));
                g.DrawString(active ? T(en, L"活跃", L"Live") : T(en, L"待机", L"Idle"), -1, &fSmall, Gdiplus::RectF(cx + px(528.0f), ry, px(38.0f), rh), &sfLeft, active ? &txtMain : &txtMute);
            }
            if (devices_.empty()) {
                g.DrawString(T(en, L"未检测到指针设备，请点击右上「刷新列表」。", L"No pointer devices found. Click Refresh."), -1, &fBody, Gdiplus::RectF(cx, ry0 + px(40.0f), cw, px(40.0f)), &sfCenter, &txtMute);
            }

            // Card 2: Shortcuts Cheat-Sheet
            DrawRoundCard(g, cx, px(406.0f), cw, px(152.0f), px(12.0f), pal.cardBg, pal.cardBorder);
            g.DrawString(T(en, L"全局快捷键", L"Global Shortcuts"), -1, &fSec, Gdiplus::RectF(cx + px(16.0f), px(416.0f), px(200.0f), px(20.0f)), &sfLeft, &txtMain);

            struct ScRow { const wchar_t* key; const wchar_t* zh; const wchar_t* en; };
            const ScRow rows[5] = {
                { L"Ctrl + Alt + M", L"开启 / 关闭双鼠标镜像模式",             L"Toggle dual-mouse mirrored mode" },
                { L"Ctrl + Alt + C", L"开始 2 步左右鼠标设备绑定校准（Esc 取消）", L"Start 2-step Right/Left mouse binding (Esc cancels)" },
                { L"Ctrl + Alt + S", L"一键互换左右手鼠标角色绑定",             L"Swap Left and Right mouse assignments" },
                { L"Ctrl + Alt + L", L"单鼠标左手镜像预览模式",                 L"Toggle single-mouse Left-Hand preview" },
                { L"Ctrl + Alt + Q", L"安全退出并恢复原版 Windows 光标",         L"Safely exit and restore Windows cursors" },
            };
            for (int i = 0; i < 5; ++i) {
                const float y = px(442.0f) + i * px(21.5f);
                FillRoundRect(g, cx + px(16.0f), y, px(112.0f), px(18.0f), px(4.0f), pal.subtleBg);
                g.DrawString(rows[i].key, -1, &fSmallBold, Gdiplus::RectF(cx + px(16.0f), y, px(112.0f), px(18.0f)), &sfCenter, &txtMain);
                g.DrawString(en ? rows[i].en : rows[i].zh, -1, &fSmall, Gdiplus::RectF(cx + px(138.0f), y, px(420.0f), px(18.0f)), &sfLeft, &txtMute);
            }

            // Bottom safety & action bar
            drawPillBtn(cx, px(574.0f), px(148.0f), px(38.0f),
                isRunningAsAdmin() ? T(en, L"已以管理员运行", L"Running as Admin") : T(en, L"以管理员重启", L"Restart as Admin"),
                kActRestartAdmin, 0, false, false);
            drawPillBtn(cx + px(158.0f), px(574.0f), px(176.0f), px(38.0f), T(en, L"恢复原版系统光标", L"Restore OS Cursor"), kActRestoreCursor, 0, false, true, false);

            // Safe Exit button (subtle danger style)
            const float ex = cx + px(444.0f);
            const float ey = px(574.0f);
            const float ew = px(136.0f);
            const float eh = px(38.0f);
            DrawRoundCard(g, ex, ey, ew, eh, px(8.0f), isHover(kActExit) ? pal.dangerBorder : pal.dangerBg, pal.dangerBorder, 1.0f);
            Gdiplus::SolidBrush dFg(pal.dangerText);
            g.DrawString(T(en, L"安全退出", L"Safe Exit"), -1, &fBold, Gdiplus::RectF(ex, ey, ew, eh), &sfCenter, &dFg);
            addHit(ex, ey, ew, eh, kActExit, 0);

            g.DrawString(
                T(en, L"应急命令：TwinCursor.exe --restore 可随时恢复系统光标  ·  关闭窗口最小化至托盘",
                      L"CLI rescue: TwinCursor.exe --restore restores OS cursor  ·  Closing minimizes to tray"),
                -1, &fSmall, Gdiplus::RectF(cx, px(624.0f), cw, px(18.0f)), &sfCenter, &txtMute);
        }

        if (activeTab_ != 2) {
            const bool swapped = (GetSystemMetrics(SM_SWAPBUTTON) != 0);
            const wchar_t* foot = swapped
                ? T(en, L"⚠ 检测到 Windows 系统已开启主次键互换，建议在系统设置中恢复默认以免双重反转。",
                        L"⚠ Windows primary/secondary buttons are swapped — reset to default to avoid double swap.")
                : T(en, L"关闭窗口将最小化至托盘  ·  按 Ctrl+Alt+M 开关双鼠标  ·  Ctrl+Alt+Q 安全退出并恢复系统光标",
                        L"Close minimizes to tray  ·  Ctrl+Alt+M toggles dual mice  ·  Ctrl+Alt+Q safely exits");
            Gdiplus::SolidBrush fBr(swapped ? pal.warnText : pal.textMuted);
            g.DrawString(foot, -1, &fSmall, Gdiplus::RectF(cx, px(637.0f), cw, px(16.0f)), &sfCenter, &fBr);
        }
    }

    BitBlt(targetDC, 0, 0, W, H, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

void MainAppWindow::handleUiAction(int action, int arg) {
    switch (action) {
    case kActToggleDual:
        setDualMode(!cfg_.enabled);
        break;
    case kActToggleAppearance:
        cfg_.uiAppearance = (arg == 1) ? UiAppearance::Dark : UiAppearance::Light;
        applyWindowThemeAttrs();
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActToggleLang:
        cfg_.uiLang = (cfg_.uiLang == UiLang::En) ? UiLang::Zh : UiLang::En;
        SetWindowTextW(hwnd_, cfg_.uiLang == UiLang::En ? L"TwinCursor — Dual Mirrored Mice" : kAppTitle);
        updateTrayIcon();
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActTab:
        activeTab_ = std::clamp(arg, 0, 2);
        if (activeTab_ == 2) refreshDevicesList();
        requestRepaint();
        break;
    case kActCalibrate:
        beginCalibration();
        break;
    case kActSpeedPreset:
        if (arg == 0) {
            cfg_.sameParamsForBoth = true;
            cfg_.leftSensitivity = cfg_.sensitivity;
        } else if (arg > 0 && arg < 6) {
            cfg_.sameParamsForBoth = false;
            cfg_.leftSensitivity = std::clamp(
                std::round(cfg_.sensitivity * kLeftRatioPresets[arg] * 20.0f) / 20.0f,
                0.4f, 3.0f);
        }
        inputThread_.updateConfig(cfg_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActSwapHands:
        swapHands();
        break;
    case kActPreview:
        toggleLeftPreview();
        break;
    case kActToggleSameParams:
        cfg_.sameParamsForBoth = !cfg_.sameParamsForBoth;
        if (cfg_.sameParamsForBoth) {
            cfg_.leftSensitivity = cfg_.sensitivity;
        }
        inputThread_.updateConfig(cfg_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActNudgeRight:
        cfg_.sensitivity = std::clamp(std::round((cfg_.sensitivity + arg * 0.10f) * 20.0f) / 20.0f, 0.4f, 3.0f);
        if (cfg_.sameParamsForBoth) cfg_.leftSensitivity = cfg_.sensitivity;
        inputThread_.updateConfig(cfg_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActNudgeLeft:
        if (!cfg_.sameParamsForBoth) {
            cfg_.leftSensitivity = std::clamp(std::round((cfg_.leftSensitivity + arg * 0.10f) * 20.0f) / 20.0f, 0.4f, 3.0f);
            inputThread_.updateConfig(cfg_);
            saveCurrentConfig();
            requestRepaint();
        }
        break;
    case kActToggleAccel:
        cfg_.enableAcceleration = !cfg_.enableAcceleration;
        inputThread_.updateConfig(cfg_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActSimMode:
        cfg_.simultaneousMode = static_cast<SimultaneousMode>(std::clamp(arg, 0, 2));
        inputThread_.updateConfig(cfg_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActToggleSwapLeftBtn:
        cfg_.swapLeftButtons = !cfg_.swapLeftButtons;
        inputThread_.updateConfig(cfg_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActToggleSwapSideBtn:
        cfg_.swapLeftSideButtons = !cfg_.swapLeftSideButtons;
        inputThread_.updateConfig(cfg_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActToggleUnboundRight:
        cfg_.unboundFollowsRight = !cfg_.unboundFollowsRight;
        inputThread_.updateConfig(cfg_);
        saveCurrentConfig();
        refreshDevicesList();
        requestRepaint();
        break;
    case kActCursorTheme:
        cfg_.theme = static_cast<CursorTheme>(std::clamp(arg, 0, 2));
        overlays_.applyConfig(cfg_, dpi_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActCursorScale:
        cfg_.cursorScale = kScaleOptions[std::clamp(arg, 0, 3)];
        overlays_.applyConfig(cfg_, dpi_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActToggleMirrorIcon:
        cfg_.mirrorLeftCursor = !cfg_.mirrorLeftCursor;
        inputThread_.updateConfig(cfg_);
        overlays_.applyConfig(cfg_, dpi_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActToggleBadge:
        cfg_.showHandBadge = !cfg_.showHandBadge;
        overlays_.applyConfig(cfg_, dpi_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActToggleRipple:
        cfg_.showClickRipple = !cfg_.showClickRipple;
        overlays_.applyConfig(cfg_, dpi_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActToggleAutoShape:
        cfg_.autoCursorShape = !cfg_.autoCursorShape;
        overlays_.applyConfig(cfg_, dpi_);
        if (!cfg_.autoCursorShape) {
            overlays_.setShape(Hand::Right, CursorShape::Arrow);
            overlays_.setShape(Hand::Left, CursorShape::Arrow);
        }
        saveCurrentConfig();
        syncAnimTimer();
        requestRepaint();
        break;
    case kActToggleShapeTint:
        cfg_.shapeTintEnabled = !cfg_.shapeTintEnabled;
        overlays_.applyConfig(cfg_, dpi_);
        saveCurrentConfig();
        requestRepaint();
        break;
    case kActToggleShapeItem:
        if (arg > 0 && arg < kCursorShapeCount) {
            const CursorShape sh = static_cast<CursorShape>(arg);
            cfg_.setShapeEnabled(sh, !cfg_.isShapeEnabled(sh));
            overlays_.applyConfig(cfg_, dpi_);
            saveCurrentConfig();
            syncAnimTimer();
            requestRepaint();
        }
        break;
    case kActRefreshDevices:
        refreshDevicesList();
        requestRepaint();
        break;
    case kActRestartAdmin:
        if (!isRunningAsAdmin()) restartAsAdmin();
        break;
    case kActRestoreCursor:
        SystemCursorGuard::forceRestoreSystemCursors();
        if (cfg_.enabled) {
            setDualMode(false);
        }
        showTrayBalloon(L"已恢复原版系统光标", L"Windows 标准光标已立即重置显示。");
        break;
    case kActExit:
        quitting_ = true;
        DestroyWindow(hwnd_);
        break;
    default:
        break;
    }
}

void MainAppWindow::updateSliderFromX(int sliderAction, int mouseX) {
    const RECT& tr = (sliderAction == kActSliderLeftSens) ? sliderLeftTrack_ : sliderRightTrack_;
    const float pad = 8.0f * (static_cast<float>(dpi_) / 96.0f);
    const float left = static_cast<float>(tr.left) + pad;
    const float span = std::max(1.0f, static_cast<float>(tr.right - tr.left) - pad * 2.0f);
    const float ratio = std::clamp((static_cast<float>(mouseX) - left) / span, 0.0f, 1.0f);
    const float raw = 0.4f + ratio * 2.6f;
    const float snapped = std::clamp(std::round(raw * 20.0f) / 20.0f, 0.4f, 3.0f);

    if (sliderAction == kActSliderRightSens) {
        cfg_.sensitivity = snapped;
        if (cfg_.sameParamsForBoth) cfg_.leftSensitivity = snapped;
    } else if (sliderAction == kActSliderLeftSens && !cfg_.sameParamsForBoth) {
        cfg_.leftSensitivity = snapped;
    }
    inputThread_.updateConfig(cfg_);
    requestRepaint();
}

void MainAppWindow::registerHotkeys() {
    failedHotkeys_ = 0;
    const UINT mods = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT;
    auto reg = [&](int id, UINT vk) {
        if (!RegisterHotKey(hwnd_, id, mods, vk)) ++failedHotkeys_;
    };
    reg(kHotkeyToggleDual,    'M');
    reg(kHotkeySwapHands,     'S');
    reg(kHotkeyTogglePreview, 'L');
    reg(kHotkeyCalibrate,     'C');
    reg(kHotkeyQuit,          'Q');
}

void MainAppWindow::unregisterHotkeys() {
    if (!hwnd_) return;
    UnregisterHotKey(hwnd_, kHotkeyToggleDual);
    UnregisterHotKey(hwnd_, kHotkeySwapHands);
    UnregisterHotKey(hwnd_, kHotkeyTogglePreview);
    UnregisterHotKey(hwnd_, kHotkeyCalibrate);
    UnregisterHotKey(hwnd_, kHotkeyQuit);
    UnregisterHotKey(hwnd_, kHotkeyCancelCalib);
}

void MainAppWindow::addTrayIcon() {
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TC_TRAY;
    nid.hIcon = iconOff_;
    wcscpy_s(nid.szTip, L"TwinCursor v2.0 — 已关闭 (Ctrl+Alt+M 开启)");
    trayAdded_ = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
}

void MainAppWindow::updateTrayIcon() {
    if (!trayAdded_) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_ICON | NIF_TIP;

    const bool en = (cfg_.uiLang == UiLang::En);
    if (calibSnap_.phase != CalibrationPhase::Idle) {
        nid.hIcon = iconCalib_;
        wcscpy_s(nid.szTip, T(en, L"TwinCursor — 正在校准 (Esc 取消)", L"TwinCursor — Binding mice (Esc cancels)"));
    } else if (cfg_.enabled && cfg_.leftPreviewMode) {
        nid.hIcon = iconOn_;
        wcscpy_s(nid.szTip, T(en, L"TwinCursor — 左手镜像预览中 (Ctrl+Alt+L 关闭)", L"TwinCursor — Left preview ON (Ctrl+Alt+L)"));
    } else if (cfg_.enabled) {
        nid.hIcon = iconOn_;
        wcscpy_s(nid.szTip, T(en, L"TwinCursor — 双鼠标已开启 (Ctrl+Alt+M 关闭)", L"TwinCursor — Active (Ctrl+Alt+M)"));
    } else {
        nid.hIcon = iconOff_;
        wcscpy_s(nid.szTip, T(en, L"TwinCursor v2.0 — 已关闭 (Ctrl+Alt+M 开启)", L"TwinCursor v2.0 — Disabled (Ctrl+Alt+M)"));
    }
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void MainAppWindow::removeTrayIcon() {
    if (!trayAdded_) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = kTrayIconId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    trayAdded_ = false;
}

void MainAppWindow::showTrayBalloon(const wchar_t* title, const wchar_t* text) {
    if (!trayAdded_) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd_;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_INFO;
    wcsncpy_s(nid.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(nid.szInfo, text, _TRUNCATE);
    nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void MainAppWindow::showTrayMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    const bool en = (cfg_.uiLang == UiLang::En);

    AppendMenuW(menu, MF_STRING, kMenuOpen, T(en, L"打开控制面板", L"Open Settings"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (cfg_.enabled ? MF_CHECKED : 0),
        kMenuToggleDual,
        cfg_.enabled ? T(en, L"关闭双鼠标模式\tCtrl+Alt+M", L"Disable Dual Mice\tCtrl+Alt+M")
                     : T(en, L"开启双鼠标模式\tCtrl+Alt+M", L"Enable Dual Mice\tCtrl+Alt+M"));
    AppendMenuW(menu, MF_STRING, kMenuCalibrate, T(en, L"校准绑定左右鼠标...\tCtrl+Alt+C", L"Bind Left & Right Mice...\tCtrl+Alt+C"));
    AppendMenuW(menu, MF_STRING, kMenuSwapHands, T(en, L"一键互换左右手\tCtrl+Alt+S", L"Swap Hands\tCtrl+Alt+S"));
    AppendMenuW(menu, MF_STRING | (cfg_.leftPreviewMode ? MF_CHECKED : 0),
        kMenuPreview, T(en, L"单鼠标左手镜像预览\tCtrl+Alt+L", L"Left-Hand Preview\tCtrl+Alt+L"));

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (cfg_.swapLeftButtons ? MF_CHECKED : 0), kMenuSwapLeftBtn, T(en, L"左手右键 ↔ 左键", L"Left Mouse: Swap R ↔ L"));
    AppendMenuW(menu, MF_STRING | (cfg_.mirrorLeftCursor ? MF_CHECKED : 0), kMenuMirrorIcon, T(en, L"左手光标图标镜像", L"Mirror Left Cursor"));
    AppendMenuW(menu, MF_STRING | (cfg_.autoCursorShape ? MF_CHECKED : 0), kMenuAutoShape, T(en, L"自动跟随状态变形 (I/缩放等)", L"Auto Cursor Shapes (I/Resize)"));
    AppendMenuW(menu, MF_STRING | (cfg_.showClickRipple ? MF_CHECKED : 0), kMenuRipple, T(en, L"点击波纹效果", L"Click Ripples"));
    AppendMenuW(menu, MF_STRING | (cfg_.showHandBadge ? MF_CHECKED : 0), kMenuBadge, T(en, L"显示 L / R 角标", L"Show L / R Badge"));

    HMENU appSub = CreatePopupMenu();
    AppendMenuW(appSub, MF_STRING | (cfg_.uiAppearance == UiAppearance::Light ? MF_CHECKED : 0), kMenuAppLight, T(en, L"亮色模式", L"Light Mode"));
    AppendMenuW(appSub, MF_STRING | (cfg_.uiAppearance == UiAppearance::Dark ? MF_CHECKED : 0), kMenuAppDark, T(en, L"暗色模式", L"Dark Mode"));
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(appSub), T(en, L"界面外观", L"Appearance"));

    HMENU langSub = CreatePopupMenu();
    AppendMenuW(langSub, MF_STRING | (!en ? MF_CHECKED : 0), kMenuLangZh, L"简体中文");
    AppendMenuW(langSub, MF_STRING | (en ? MF_CHECKED : 0), kMenuLangEn, L"English");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(langSub), T(en, L"语言 / Language", L"Language / 语言"));

    HMENU thSub = CreatePopupMenu();
    AppendMenuW(thSub, MF_STRING | (cfg_.theme == CursorTheme::DualTint ? MF_CHECKED : 0), kMenuThemeDual, T(en, L"双色镜像（蓝右 / 珊瑚左）", L"Dual Tint (Blue R / Coral L)"));
    AppendMenuW(thSub, MF_STRING | (cfg_.theme == CursorTheme::Classic ? MF_CHECKED : 0), kMenuThemeClass, T(en, L"纯净经典（黑白镜像）", L"Classic B&W"));
    AppendMenuW(thSub, MF_STRING | (cfg_.theme == CursorTheme::Neon ? MF_CHECKED : 0), kMenuThemeNeon, T(en, L"霓虹趣味（青蓝 / 玫红）", L"Neon (Cyan / Magenta)"));
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(thSub), T(en, L"光标配色主题", L"Cursor Theme"));

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuRestoreCur, T(en, L"恢复原版系统光标", L"Restore OS Cursor"));
    if (!isRunningAsAdmin()) {
        AppendMenuW(menu, MF_STRING, kMenuAdmin, T(en, L"以管理员身份重启", L"Restart as Admin"));
    }
    AppendMenuW(menu, MF_STRING, kMenuExit, T(en, L"安全退出\tCtrl+Alt+Q", L"Safe Exit\tCtrl+Alt+Q"));

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_);
    const int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd_, nullptr);
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);

    switch (cmd) {
    case kMenuOpen: ShowWindow(hwnd_, SW_SHOWNORMAL); SetForegroundWindow(hwnd_); break;
    case kMenuToggleDual: handleUiAction(kActToggleDual, 0); break;
    case kMenuCalibrate: handleUiAction(kActCalibrate, 0); break;
    case kMenuSwapHands: handleUiAction(kActSwapHands, 0); break;
    case kMenuPreview: handleUiAction(kActPreview, 0); break;
    case kMenuSwapLeftBtn: handleUiAction(kActToggleSwapLeftBtn, 0); break;
    case kMenuMirrorIcon: handleUiAction(kActToggleMirrorIcon, 0); break;
    case kMenuAutoShape: handleUiAction(kActToggleAutoShape, 0); break;
    case kMenuRipple: handleUiAction(kActToggleRipple, 0); break;
    case kMenuBadge: handleUiAction(kActToggleBadge, 0); break;
    case kMenuAppLight:
    case kMenuAppDark:
        handleUiAction(kActToggleAppearance, cmd == kMenuAppDark ? 1 : 0);
        break;
    case kMenuLangZh:
    case kMenuLangEn:
        cfg_.uiLang = (cmd == kMenuLangEn) ? UiLang::En : UiLang::Zh;
        SetWindowTextW(hwnd_, cfg_.uiLang == UiLang::En ? L"TwinCursor — Dual Mirrored Mice" : kAppTitle);
        updateTrayIcon();
        saveCurrentConfig();
        requestRepaint();
        break;
    case kMenuThemeDual: handleUiAction(kActCursorTheme, 0); break;
    case kMenuThemeClass: handleUiAction(kActCursorTheme, 1); break;
    case kMenuThemeNeon: handleUiAction(kActCursorTheme, 2); break;
    case kMenuRestoreCur: handleUiAction(kActRestoreCursor, 0); break;
    case kMenuAdmin: handleUiAction(kActRestartAdmin, 0); break;
    case kMenuExit: handleUiAction(kActExit, 0); break;
    default: break;
    }
}

void MainAppWindow::setDualMode(bool on) {
    if (on && calibSnap_.phase != CalibrationPhase::Idle) {
        endCalibration(true);
    }

    cfg_.enabled = on;
    inputThread_.updateConfig(cfg_);
    inputThread_.setEnabled(on);

    if (on) {
        overlays_.applyConfig(cfg_, dpi_);
        cursorGuard_.hide();
        syncOverlayVisibilityAndPos(true);
        SetTimer(hwnd_, kTimerTopmostId, 450, nullptr);
        SetTimer(hwnd_, kTimerShapeId, 45, nullptr);
    } else {
        KillTimer(hwnd_, kTimerTopmostId);
        KillTimer(hwnd_, kTimerShapeId);
        KillTimer(hwnd_, kTimerAnimId);
        animTimerActive_ = false;
        overlays_.setVisible(false, false);
        cursorGuard_.restore();
    }

    updateTrayIcon();
    requestRepaint();
}

void MainAppWindow::toggleLeftPreview() {
    cfg_.leftPreviewMode = !cfg_.leftPreviewMode;
    inputThread_.updateConfig(cfg_);
    if (cfg_.leftPreviewMode && !cfg_.enabled) {
        setDualMode(true);
        showTrayBalloon(L"单鼠标左手镜像预览已开启", L"物理右键为主点击、箭头已镜像！按 Ctrl+Alt+L 关闭。");
        return;
    }
    if (!cfg_.leftPreviewMode && cfg_.enabled && cfg_.rightDevicePath.empty() && cfg_.leftDevicePath.empty()) {
        setDualMode(false);
        return;
    }
    overlays_.applyConfig(cfg_, dpi_);
    syncOverlayVisibilityAndPos(true);
    updateTrayIcon();
    requestRepaint();
}

void MainAppWindow::beginCalibration() {
    cursorGuard_.restore();
    overlays_.setVisible(false, false);
    KillTimer(hwnd_, kTimerTopmostId);
    KillTimer(hwnd_, kTimerShapeId);

    calibSnap_ = {};
    calibSnap_.phase = CalibrationPhase::WaitRight;
    RegisterHotKey(hwnd_, kHotkeyCancelCalib, 0, VK_ESCAPE);
    inputThread_.startCalibration();
    showCalibBanner(calibSnap_);
    updateTrayIcon();
    requestRepaint();
}

void MainAppWindow::endCalibration(bool cancelled) {
    UnregisterHotKey(hwnd_, kHotkeyCancelCalib);
    if (cancelled) {
        inputThread_.cancelCalibration();
    }
    calibSnap_ = {};
    hideCalibBanner();

    if (cfg_.enabled) {
        cursorGuard_.hide();
        overlays_.applyConfig(cfg_, dpi_);
        syncOverlayVisibilityAndPos(true);
        SetTimer(hwnd_, kTimerTopmostId, 450, nullptr);
        SetTimer(hwnd_, kTimerShapeId, 45, nullptr);
    }
    refreshDevicesList();
    updateTrayIcon();
    requestRepaint();
}

void MainAppWindow::swapHands() {
    if (calibSnap_.phase != CalibrationPhase::Idle) return;
    std::swap(cfg_.rightDevicePath, cfg_.leftDevicePath);
    inputThread_.swapHands();
    saveCurrentConfig();
    refreshDevicesList();
    syncOverlayVisibilityAndPos(true);
    requestRepaint();
    showTrayBalloon(L"已互换左右手鼠标", L"左右角色绑定已交换。");
}

void MainAppWindow::syncOverlayVisibilityAndPos(bool raiseTopmost) {
    if (!cfg_.enabled || calibSnap_.phase != CalibrationPhase::Idle) {
        overlays_.setVisible(false, false);
        return;
    }
    const SharedCursorSnapshot snap = inputThread_.snapshot();
    overlays_.moveCursor(Hand::Right, snap.rightX, snap.rightY, false);
    overlays_.moveCursor(Hand::Left,  snap.leftX,  snap.leftY,  false);
    overlays_.setPressed(Hand::Right, snap.rightPressed);
    overlays_.setPressed(Hand::Left,  snap.leftPressed);

    overlays_.setVisible(!cfg_.leftPreviewMode, true);
    if (raiseTopmost) overlays_.ensureTopmost();
    syncAnimTimer();
}

void MainAppWindow::updateShapeDetection() {
    if (!cfg_.enabled || !cfg_.autoCursorShape || calibSnap_.phase != CalibrationPhase::Idle) {
        return;
    }
    const Hand hover = cfg_.leftPreviewMode ? Hand::Left : inputThread_.lastHoverHand();
    if (hover == Hand::None) return;

    const SharedCursorSnapshot snap = inputThread_.snapshot();
    const int x = (hover == Hand::Left) ? snap.leftX : snap.rightX;
    const int y = (hover == Hand::Left) ? snap.leftY : snap.rightY;
    const CursorShape detected = cursorGuard_.detectCurrentShape(x, y);
    overlays_.setShape(hover, detected);
    syncAnimTimer();
}

void MainAppWindow::saveCurrentConfig() {
    SaveConfig(configPath_, cfg_);
}

void MainAppWindow::refreshDevicesList() {
    devices_ = EnumerateMouseDevices(cfg_);
    const auto activity = inputThread_.getDeviceActivitySnapshot();
    const ULONGLONG now = GetTickCount64();
    deviceActiveCache_.assign(devices_.size(), false);
    for (size_t i = 0; i < devices_.size(); ++i) {
        const auto it = activity.find(devices_[i].devicePath);
        deviceActiveCache_[i] = (it != activity.end() && (now - it->second) < 900);
    }
}

void MainAppWindow::showCalibBanner(const CalibrationSnapshot& snap) {
    calibSnap_ = snap;
    if (!calibBanner_) {
        const int bw = ScalePx(520, dpi_);
        const int bh = ScalePx(92, dpi_);
        const int bx = (GetSystemMetrics(SM_CXSCREEN) - bw) / 2;
        const int by = ScalePx(44, dpi_);
        calibBanner_ = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
            kBannerWndClass, L"", WS_POPUP,
            bx, by, bw, bh, nullptr, nullptr, hInst_, this);
        if (calibBanner_) {
            SetLayeredWindowAttributes(calibBanner_, 0, 244, LWA_ALPHA);
            HRGN rgn = CreateRoundRectRgn(0, 0, bw, bh, ScalePx(14, dpi_), ScalePx(14, dpi_));
            SetWindowRgn(calibBanner_, rgn, TRUE);
            ShowWindow(calibBanner_, SW_SHOWNOACTIVATE);
        }
    }
    if (calibBanner_) {
        InvalidateRect(calibBanner_, nullptr, FALSE);
        UpdateWindow(calibBanner_);
    }
}

void MainAppWindow::hideCalibBanner() {
    if (calibBanner_) {
        DestroyWindow(calibBanner_);
        calibBanner_ = nullptr;
    }
}

LRESULT CALLBACK MainAppWindow::CalibBannerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainAppWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
        self = static_cast<MainAppWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainAppWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (msg == WM_PAINT && self) {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        const int W = rc.right, H = rc.bottom;
        const float sc = static_cast<float>(self->dpi_) / 96.0f;

        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        Gdiplus::SolidBrush bg(Gdiplus::Color(255, 15, 23, 42));
        g.FillRectangle(&bg, 0, 0, W, H);

        const CalibrationPhase ph = self->calibSnap_.phase;
        const bool isRight = (ph == CalibrationPhase::WaitRight);
        Gdiplus::Color acc = isRight ? Gdiplus::Color(255, 56, 189, 248) : Gdiplus::Color(255, 251, 113, 133);
        Gdiplus::SolidBrush accBr(acc);
        g.FillRectangle(&accBr, 0.0f, 0.0f, static_cast<float>(W), 4.0f * sc);

        Gdiplus::FontFamily fam(L"Microsoft YaHei UI");
        Gdiplus::Font fT(&fam, 15.0f * sc, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fS(&fam, 11.5f * sc, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::StringFormat sf;
        sf.SetAlignment(Gdiplus::StringAlignmentCenter);
        sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        const bool en = (self->cfg_.uiLang == UiLang::En);
        const wchar_t* line1 = isRight
            ? T(en, L"绑定步骤 1/2：请晃动或点击你的【右手鼠标】", L"Step 1/2: Move or click your RIGHT mouse")
            : T(en, L"绑定步骤 2/2：请晃动或点击你的【左手鼠标】", L"Step 2/2: Move or click your LEFT mouse");
        const wchar_t* line2 = isRight
            ? T(en, L"按 Esc 键可随时取消", L"Press Esc anytime to cancel")
            : T(en, L"已识别右手鼠标，请操作另一只鼠标完成绑定（Esc 取消）", L"Right mouse bound! Now use the other mouse (Esc cancels)");

        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::SolidBrush muted(Gdiplus::Color(255, 203, 213, 225));
        g.DrawString(line1, -1, &fT, Gdiplus::RectF(16.0f * sc, 12.0f * sc, W - 32.0f * sc, 28.0f * sc), &sf, &white);
        g.DrawString(line2, -1, &fS, Gdiplus::RectF(16.0f * sc, 42.0f * sc, W - 32.0f * sc, 20.0f * sc), &sf, &muted);

        const float pad = 34.0f * sc;
        const float by = 70.0f * sc;
        const float bh = 7.0f * sc;
        const float bw = W - pad * 2.0f;
        FillRoundRect(g, pad, by, bw, bh, bh * 0.5f, Gdiplus::Color(255, 51, 65, 85));
        const float pct = std::clamp(static_cast<float>(self->calibSnap_.progressPct) / 100.0f, 0.0f, 1.0f);
        if (pct > 0.01f) {
            FillRoundRect(g, pad, by, std::max(bh, bw * pct), bh, bh * 0.5f, acc);
        }

        EndPaint(hwnd, &ps);
        return 0;
    }

    if (msg == WM_KEYDOWN && wp == VK_ESCAPE && self) {
        self->endCalibration(true);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainAppWindow::MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainAppWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
        self = static_cast<MainAppWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<MainAppWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    return self->handleMessage(msg, wp, lp);
}

LRESULT MainAppWindow::handleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd_, &ps);
        paintPanel(dc);
        EndPaint(hwnd_, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        const int x = static_cast<short>(LOWORD(lp));
        const int y = static_cast<short>(HIWORD(lp));
        if (draggingSlider_ != 0) {
            updateSliderFromX(draggingSlider_, x);
            return 0;
        }
        int newAct = 0, newArg = 0;
        for (auto it = hitRegions_.rbegin(); it != hitRegions_.rend(); ++it) {
            if (PtInRectF(it->rect, x, y)) {
                newAct = it->action;
                newArg = it->arg;
                break;
            }
        }
        if (newAct != hoverAction_ || newArg != hoverArg_) {
            hoverAction_ = newAct;
            hoverArg_ = newArg;
            SetCursor(LoadCursorW(nullptr, newAct != 0 ? IDC_HAND : IDC_ARROW));
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd_, 0 };
            TrackMouseEvent(&tme);
            requestRepaint();
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        if (hoverAction_ != 0) {
            hoverAction_ = 0;
            hoverArg_ = 0;
            requestRepaint();
        }
        return 0;

    case WM_LBUTTONDOWN: {
        const int x = static_cast<short>(LOWORD(lp));
        const int y = static_cast<short>(HIWORD(lp));
        for (auto it = hitRegions_.rbegin(); it != hitRegions_.rend(); ++it) {
            if (PtInRectF(it->rect, x, y)) {
                if (it->action == kActSliderRightSens || it->action == kActSliderLeftSens) {
                    draggingSlider_ = it->action;
                    SetCapture(hwnd_);
                    updateSliderFromX(it->action, x);
                } else {
                    handleUiAction(it->action, it->arg);
                }
                return 0;
            }
        }
        return 0;
    }

    case WM_LBUTTONUP:
        if (draggingSlider_ != 0) {
            draggingSlider_ = 0;
            ReleaseCapture();
            saveCurrentConfig();
            return 0;
        }
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(nullptr, hoverAction_ != 0 ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;

    case WM_SETTINGCHANGE:
        return 0;

    case WM_HOTKEY:
        switch (static_cast<int>(wp)) {
        case kHotkeyToggleDual:    setDualMode(!cfg_.enabled); return 0;
        case kHotkeySwapHands:     swapHands(); return 0;
        case kHotkeyTogglePreview: toggleLeftPreview(); return 0;
        case kHotkeyCalibrate:     beginCalibration(); return 0;
        case kHotkeyQuit:          quitting_ = true; DestroyWindow(hwnd_); return 0;
        case kHotkeyCancelCalib:
            if (calibSnap_.phase != CalibrationPhase::Idle) endCalibration(true);
            return 0;
        default: break;
        }
        break;

    case WM_TC_ACTIVITY: {
        inputThread_.clearMoveNotifyFlag();
        if (cfg_.enabled && calibSnap_.phase == CalibrationPhase::Idle) {
            const SharedCursorSnapshot snap = inputThread_.snapshot();
            overlays_.moveCursor(Hand::Right, snap.rightX, snap.rightY, false);
            overlays_.moveCursor(Hand::Left,  snap.leftX,  snap.leftY,  false);
            overlays_.setPressed(Hand::Right, snap.rightPressed);
            overlays_.setPressed(Hand::Left,  snap.leftPressed);
            updateShapeDetection();
        }
        return 0;
    }

    case WM_TC_CLICK_RIPPLE: {
        const auto events = inputThread_.drainVisualEvents();
        if (cfg_.enabled && calibSnap_.phase == CalibrationPhase::Idle) {
            const SharedCursorSnapshot snap = inputThread_.snapshot();
            overlays_.setPressed(Hand::Right, snap.rightPressed);
            overlays_.setPressed(Hand::Left,  snap.leftPressed);
            for (const auto& ev : events) {
                if (cfg_.showClickRipple || ev.blockedByOtherDrag) {
                    overlays_.triggerRipple(ev);
                    syncAnimTimer();
                }
            }
        }
        return 0;
    }

    case WM_TC_CALIB_UPDATE: {
        CalibrationSnapshot snap;
        if (inputThread_.popCalibrationSnapshot(snap)) {
            if (snap.justCompleted) {
                cfg_.rightDevicePath = snap.rightPath;
                cfg_.leftDevicePath  = snap.leftPath;
                cfg_.leftPreviewMode = false;
                saveCurrentConfig();
                inputThread_.updateConfig(cfg_);
                endCalibration(false);
                if (!cfg_.enabled) setDualMode(true);
                showTrayBalloon(L"左右鼠标绑定完成！", L"双手镜像模式已开启，左手右键=主点击，Ctrl+Alt+M 可开关。");
            } else if (snap.phase != CalibrationPhase::Idle) {
                showCalibBanner(snap);
                requestRepaint();
            }
        }
        return 0;
    }

    case WM_TC_DEVICES_CHG:
        refreshDevicesList();
        if (activeTab_ == 2) requestRepaint();
        return 0;

    case WM_TC_TRAY:
        if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
            showTrayMenu();
        } else if (lp == WM_LBUTTONDBLCLK || lp == WM_LBUTTONUP) {
            ShowWindow(hwnd_, SW_SHOWNORMAL);
            SetForegroundWindow(hwnd_);
        }
        return 0;

    case WM_TIMER:
        if (wp == kTimerAnimId) {
            if (!overlays_.tickAnimations()) {
                KillTimer(hwnd_, kTimerAnimId);
                animTimerActive_ = false;
            }
            return 0;
        }
        if (wp == kTimerShapeId) {
            updateShapeDetection();
            return 0;
        }
        if (wp == kTimerTopmostId) {
            if (cfg_.enabled && calibSnap_.phase == CalibrationPhase::Idle) {
                overlays_.ensureTopmost();
            }
            return 0;
        }
        if (wp == kTimerDevPollId) {
            if (IsWindowVisible(hwnd_) && activeTab_ == 2 && !devices_.empty()) {
                const auto activity = inputThread_.getDeviceActivitySnapshot();
                const ULONGLONG now = GetTickCount64();
                bool changed = false;
                for (size_t i = 0; i < devices_.size() && i < deviceActiveCache_.size(); ++i) {
                    const auto it = activity.find(devices_[i].devicePath);
                    const bool act = (it != activity.end() && (now - it->second) < 900);
                    if (act != deviceActiveCache_[i]) {
                        deviceActiveCache_[i] = act;
                        changed = true;
                    }
                }
                if (changed) requestRepaint();
            }
            return 0;
        }
        break;

    case WM_DISPLAYCHANGE:
        inputThread_.refreshVirtualScreen();
        if (cfg_.enabled) syncOverlayVisibilityAndPos(true);
        return 0;

    case WM_QUERYENDSESSION:
    case WM_ENDSESSION:
        setDualMode(false);
        return TRUE;

    case WM_POWERBROADCAST:
        if (wp == PBT_APMRESUMEAUTOMATIC) {
            inputThread_.refreshVirtualScreen();
        } else if (wp == PBT_APMSUSPEND && cfg_.enabled) {
            setDualMode(false);
        }
        return TRUE;

    case WM_CLOSE:
        if (!quitting_) {
            ShowWindow(hwnd_, SW_HIDE);
            if (!firstCloseTipShown_) {
                firstCloseTipShown_ = true;
                showTrayBalloon(L"TwinCursor 仍在托盘运行", L"双击托盘图标重新打开设置；Ctrl+Alt+M 开关双鼠标。");
            }
            return 0;
        }
        break;

    case WM_DESTROY:
        saveCurrentConfig();
        setDualMode(false);
        SystemCursorGuard::forceRestoreSystemCursors();
        hideCalibBanner();
        removeTrayIcon();
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }

    return DefWindowProcW(hwnd_, msg, wp, lp);
}

int MainAppWindow::runMessageLoop() {
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

} // namespace tc

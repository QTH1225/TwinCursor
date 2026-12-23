#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kAppName[]       = L"TwinCursor";
constexpr wchar_t kAppVersion[]    = L"2.0.0";
constexpr wchar_t kPublisher[]     = L"QTH1225";
constexpr wchar_t kUninstallKey[]  = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\TwinCursor";
constexpr wchar_t kRunKey[]        = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kWndClass[]      = L"TwinCursor_SetupWnd";

constexpr int kResExe     = 101;
constexpr int kResLicense = 102;
constexpr int kResLogoPng = 103;

enum ControlId : int {
    kIdEditPath    = 301,
    kIdBtnBrowse   = 302,
    kIdChkDesktop  = 303,
    kIdChkStartMnu = 304,
    kIdChkStartup  = 305,
    kIdChkLaunch   = 306,
    kIdBtnInstall  = 307,
    kIdBtnCancel   = 308,
    kIdBtnLang     = 309,
};

struct InstallerState {
    HWND hwnd = nullptr;
    HWND editPath = nullptr;
    HWND btnBrowse = nullptr;
    HWND chkDesktop = nullptr;
    HWND chkStartMenu = nullptr;
    HWND chkStartup = nullptr;
    HWND chkLaunch = nullptr;
    HWND btnInstall = nullptr;
    HWND btnCancel = nullptr;
    HWND btnLang = nullptr;

    HFONT fontTitle = nullptr;
    HFONT fontBody = nullptr;
    HFONT fontBold = nullptr;
    HFONT fontSmall = nullptr;
    HBRUSH bgBrush = nullptr;
    HICON iconSm = nullptr;
    HICON iconLg = nullptr;
    Gdiplus::Bitmap* logoBmp = nullptr;

    int dpi = 96;
    bool en = false;
    bool done = false;
    std::wstring statusText;
    std::wstring installedDir;
};

int Sc(int px, int dpi) {
    return MulDiv(px, dpi, 96);
}

const wchar_t* T(bool en, const wchar_t* zh, const wchar_t* enStr) {
    return en ? enStr : zh;
}

bool DetectSystemIsEnglish() {
    const LANGID lang = GetUserDefaultUILanguage();
    return PRIMARYLANGID(lang) != LANG_CHINESE;
}

std::wstring GetDefaultInstallDir() {
    wchar_t localApp[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localApp))) {
        return std::wstring(localApp) + L"\\Programs\\TwinCursor";
    }
    return L"C:\\TwinCursor";
}

std::wstring GetKnownFolder(int csidl) {
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, csidl, nullptr, 0, buf))) {
        return buf;
    }
    return L"";
}

std::wstring TrimTrailingSlash(std::wstring s) {
    while (s.size() > 3 && (s.back() == L'\\' || s.back() == L'/')) {
        s.pop_back();
    }
    return s;
}

bool EnsureDirectoryRecursive(const std::wstring& dir) {
    if (dir.empty()) return false;
    const DWORD attr = GetFileAttributesW(dir.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return true;
    }
    const size_t pos = dir.find_last_of(L"\\/");
    if (pos != std::wstring::npos && pos > 2) {
        EnsureDirectoryRecursive(dir.substr(0, pos));
    }
    return CreateDirectoryW(dir.c_str(), nullptr) != FALSE || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool ExtractResourceToFile(int resId, const std::wstring& dstPath) {
    HRSRC hrsrc = FindResourceW(nullptr, MAKEINTRESOURCEW(resId), RT_RCDATA);
    if (!hrsrc) return false;
    HGLOBAL hglob = LoadResource(nullptr, hrsrc);
    if (!hglob) return false;
    const DWORD size = SizeofResource(nullptr, hrsrc);
    const void* data = LockResource(hglob);
    if (!data || size == 0) return false;

    HANDLE hFile = CreateFileW(dstPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const BOOL ok = WriteFile(hFile, data, size, &written, nullptr);
    CloseHandle(hFile);
    return ok && written == size;
}

Gdiplus::Bitmap* LoadLogoFromResource() {
    HRSRC hrsrc = FindResourceW(nullptr, MAKEINTRESOURCEW(kResLogoPng), RT_RCDATA);
    if (!hrsrc) return nullptr;
    HGLOBAL hglob = LoadResource(nullptr, hrsrc);
    if (!hglob) return nullptr;
    const DWORD size = SizeofResource(nullptr, hrsrc);
    const void* data = LockResource(hglob);
    if (!data || size == 0) return nullptr;

    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!mem) return nullptr;
    void* dst = GlobalLock(mem);
    std::memcpy(dst, data, size);
    GlobalUnlock(mem);

    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(mem, TRUE, &stream))) {
        GlobalFree(mem);
        return nullptr;
    }
    auto* bmp = new Gdiplus::Bitmap(stream);
    stream->Release();
    if (bmp->GetLastStatus() != Gdiplus::Ok) {
        delete bmp;
        return nullptr;
    }
    return bmp;
}

void StopRunningTwinCursor() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    const DWORD myPid = GetCurrentProcessId();
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID != myPid && _wcsicmp(pe.szExeFile, L"TwinCursor.exe") == 0) {
                HANDLE hp = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
                if (hp) {
                    TerminateProcess(hp, 0);
                    WaitForSingleObject(hp, 1500);
                    CloseHandle(hp);
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0);
}

bool CreateShortcut(const std::wstring& lnkPath, const std::wstring& targetPath, const std::wstring& workDir, const std::wstring& desc) {
    IShellLinkW* psl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&psl)))) {
        return false;
    }
    psl->SetPath(targetPath.c_str());
    psl->SetWorkingDirectory(workDir.c_str());
    psl->SetDescription(desc.c_str());
    psl->SetIconLocation(targetPath.c_str(), 0);

    IPersistFile* ppf = nullptr;
    bool ok = false;
    if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&ppf)))) {
        ok = SUCCEEDED(ppf->Save(lnkPath.c_str(), TRUE));
        ppf->Release();
    }
    psl->Release();
    return ok;
}

void WriteRegStr(HKEY root, const wchar_t* subKey, const wchar_t* name, const std::wstring& val) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hKey, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()),
            static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(hKey);
    }
}

void WriteRegDword(HKEY root, const wchar_t* subKey, const wchar_t* name, DWORD val) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hKey, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
        RegCloseKey(hKey);
    }
}

void DeleteRegValue(HKEY root, const wchar_t* subKey, const wchar_t* name) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, name);
        RegCloseKey(hKey);
    }
}

bool PerformInstall(
    const std::wstring& rawDir,
    bool makeDesktop,
    bool makeStartMenu,
    bool autoStart,
    std::wstring& outErr) {
    const std::wstring installDir = TrimTrailingSlash(rawDir);
    if (installDir.empty()) {
        outErr = L"Install directory is empty.";
        return false;
    }

    StopRunningTwinCursor();

    if (!EnsureDirectoryRecursive(installDir)) {
        outErr = L"Failed to create install directory.";
        return false;
    }

    const std::wstring exeDst = installDir + L"\\TwinCursor.exe";
    const std::wstring licDst = installDir + L"\\LICENSE";
    const std::wstring uniDst = installDir + L"\\Uninstall.exe";

    if (!ExtractResourceToFile(kResExe, exeDst)) {
        outErr = L"Failed to extract TwinCursor.exe.";
        return false;
    }
    ExtractResourceToFile(kResLicense, licDst);

    wchar_t selfPath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
    CopyFileW(selfPath, uniDst.c_str(), FALSE);

    // Shortcuts
    if (makeDesktop) {
        const std::wstring desk = GetKnownFolder(CSIDL_DESKTOPDIRECTORY);
        if (!desk.empty()) {
            CreateShortcut(desk + L"\\TwinCursor.lnk", exeDst, installDir, L"TwinCursor — Dual Mirrored Mice");
        }
    }
    if (makeStartMenu) {
        const std::wstring sm = GetKnownFolder(CSIDL_PROGRAMS);
        if (!sm.empty()) {
            const std::wstring folder = sm + L"\\TwinCursor";
            EnsureDirectoryRecursive(folder);
            CreateShortcut(folder + L"\\TwinCursor.lnk", exeDst, installDir, L"TwinCursor — Dual Mirrored Mice");
            CreateShortcut(folder + L"\\Uninstall TwinCursor.lnk", uniDst, installDir, L"Uninstall TwinCursor");
        }
    }

    // Optional auto-start
    if (autoStart) {
        WriteRegStr(HKEY_CURRENT_USER, kRunKey, L"TwinCursor", L"\"" + exeDst + L"\" --minimized");
    } else {
        DeleteRegValue(HKEY_CURRENT_USER, kRunKey, L"TwinCursor");
    }

    // Register in Windows Installed Apps (per-user HKCU, zero admin needed)
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    DWORD estKB = 3200;
    if (GetFileAttributesExW(exeDst.c_str(), GetFileExInfoStandard, &fad)) {
        estKB = std::max<DWORD>(100, static_cast<DWORD>(fad.nFileSizeLow / 1024 + 512));
    }
    WriteRegStr(HKEY_CURRENT_USER, kUninstallKey, L"DisplayName", L"TwinCursor");
    WriteRegStr(HKEY_CURRENT_USER, kUninstallKey, L"DisplayVersion", kAppVersion);
    WriteRegStr(HKEY_CURRENT_USER, kUninstallKey, L"Publisher", kPublisher);
    WriteRegStr(HKEY_CURRENT_USER, kUninstallKey, L"InstallLocation", installDir);
    WriteRegStr(HKEY_CURRENT_USER, kUninstallKey, L"DisplayIcon", exeDst + L",0");
    WriteRegStr(HKEY_CURRENT_USER, kUninstallKey, L"UninstallString", L"\"" + uniDst + L"\" --uninstall");
    WriteRegStr(HKEY_CURRENT_USER, kUninstallKey, L"URLInfoAbout", L"https://github.com/QTH1225/TwinCursor");
    WriteRegDword(HKEY_CURRENT_USER, kUninstallKey, L"NoModify", 1);
    WriteRegDword(HKEY_CURRENT_USER, kUninstallKey, L"NoRepair", 1);
    WriteRegDword(HKEY_CURRENT_USER, kUninstallKey, L"EstimatedSize", estKB);
    return true;
}

std::wstring ReadInstalledDir() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return L"";
    }
    wchar_t buf[MAX_PATH] = {};
    DWORD sz = sizeof(buf);
    std::wstring res;
    if (RegQueryValueExW(hKey, L"InstallLocation", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS) {
        res = buf;
    }
    RegCloseKey(hKey);
    return res;
}

int PerformUninstall(bool silent) {
    const bool en = DetectSystemIsEnglish();
    if (!silent) {
        const int ans = MessageBoxW(
            nullptr,
            T(en, L"确定要卸载 TwinCursor 吗？\n系统原版光标将被安全恢复。",
                  L"Uninstall TwinCursor?\nYour standard Windows cursors will be safely restored."),
            L"TwinCursor Uninstall",
            MB_YESNO | MB_ICONQUESTION);
        if (ans != IDYES) return 0;
    }

    StopRunningTwinCursor();

    std::wstring installDir = ReadInstalledDir();
    if (installDir.empty()) {
        wchar_t selfPath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
        installDir = selfPath;
        const size_t slash = installDir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) installDir.resize(slash);
    }

    // Remove shortcuts
    const std::wstring desk = GetKnownFolder(CSIDL_DESKTOPDIRECTORY);
    if (!desk.empty()) DeleteFileW((desk + L"\\TwinCursor.lnk").c_str());

    const std::wstring sm = GetKnownFolder(CSIDL_PROGRAMS);
    if (!sm.empty()) {
        const std::wstring folder = sm + L"\\TwinCursor";
        DeleteFileW((folder + L"\\TwinCursor.lnk").c_str());
        DeleteFileW((folder + L"\\Uninstall TwinCursor.lnk").c_str());
        RemoveDirectoryW(folder.c_str());
    }

    // Remove registry keys
    DeleteRegValue(HKEY_CURRENT_USER, kRunKey, L"TwinCursor");
    RegDeleteKeyW(HKEY_CURRENT_USER, kUninstallKey);

    // Delete app files immediately
    DeleteFileW((installDir + L"\\TwinCursor.exe").c_str());
    DeleteFileW((installDir + L"\\LICENSE").c_str());
    DeleteFileW((installDir + L"\\twincursor.ini").c_str());

    // Self-delete Uninstall.exe & folder shortly after exit
    wchar_t cmd[1024] = {};
    swprintf_s(cmd, L"cmd.exe /c ping 127.0.0.1 -n 2 > nul & del /f /q \"%s\\Uninstall.exe\" & rmdir \"%s\"",
        installDir.c_str(), installDir.c_str());
    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }

    if (!silent) {
        MessageBoxW(
            nullptr,
            T(en, L"TwinCursor 已卸载完成。", L"TwinCursor has been uninstalled."),
            L"TwinCursor",
            MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

void ApplyLanguageTexts(InstallerState* st) {
    const bool en = st->en;
    SetWindowTextW(st->hwnd, T(en, L"TwinCursor v2.0.0 安装程序", L"TwinCursor v2.0.0 Setup"));
    SetWindowTextW(st->btnLang, en ? L"中" : L"EN");
    SetWindowTextW(st->btnBrowse, T(en, L"浏览...", L"Browse..."));
    SetWindowTextW(st->chkDesktop, T(en, L"创建桌面快捷方式", L"Create Desktop shortcut"));
    SetWindowTextW(st->chkStartMenu, T(en, L"创建开始菜单快捷方式", L"Create Start Menu shortcut"));
    SetWindowTextW(st->chkStartup, T(en, L"开机自动启动（最小化到系统托盘）", L"Start with Windows (minimized to tray)"));
    SetWindowTextW(st->chkLaunch, T(en, L"安装完成后立即启动 TwinCursor", L"Launch TwinCursor after installation"));
    SetWindowTextW(st->btnInstall, st->done ? T(en, L"完成", L"Finish") : T(en, L"立即安装", L"Install"));
    SetWindowTextW(st->btnCancel, T(en, L"取消", L"Cancel"));
    InvalidateRect(st->hwnd, nullptr, TRUE);
}

std::wstring BrowseForFolder(HWND owner, const std::wstring& current) {
    std::wstring chosen = current;
    IFileDialog* pfd = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileDialog, reinterpret_cast<void**>(&pfd)))) {
        DWORD opts = 0;
        pfd->GetOptions(&opts);
        pfd->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        if (SUCCEEDED(pfd->Show(owner))) {
            IShellItem* psi = nullptr;
            if (SUCCEEDED(pfd->GetResult(&psi))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                    chosen = std::wstring(path);
                    const std::wstring suffix = L"\\TwinCursor";
                    if (chosen.size() < suffix.size() ||
                        _wcsicmp(chosen.c_str() + chosen.size() - suffix.size(), suffix.c_str()) != 0) {
                        chosen = TrimTrailingSlash(chosen) + suffix;
                    }
                    CoTaskMemFree(path);
                }
                psi->Release();
            }
        }
        pfd->Release();
    }
    return chosen;
}

LRESULT CALLBACK SetupWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    InstallerState* st = nullptr;
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
        st = static_cast<InstallerState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        st->hwnd = hwnd;
    } else {
        st = reinterpret_cast<InstallerState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!st) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wp);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(30, 41, 59));
        return reinterpret_cast<LRESULT>(st->bgBrush);
    }

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        auto s = [&](int px) { return Sc(px, st->dpi); };

        FillRect(dc, &rc, st->bgBrush);

        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        // Clean white header band
        Gdiplus::SolidBrush hdr(Gdiplus::Color(255, 255, 255, 255));
        g.FillRectangle(&hdr, 0, 0, rc.right, s(96));
        Gdiplus::Pen sep(Gdiplus::Color(255, 222, 229, 238), 1.0f);
        g.DrawLine(&sep, 0, s(96), rc.right, s(96));

        // Top twin-color hairline
        Gdiplus::SolidBrush lTop(Gdiplus::Color(255, 225, 79, 62));
        Gdiplus::SolidBrush rTop(Gdiplus::Color(255, 2, 132, 199));
        g.FillRectangle(&lTop, 0, 0, rc.right / 2, s(3));
        g.FillRectangle(&rTop, rc.right / 2, 0, rc.right - rc.right / 2, s(3));

        if (st->logoBmp) {
            g.DrawImage(st->logoBmp, s(22), s(20), s(56), s(56));
        }

        Gdiplus::FontFamily fam(L"Microsoft YaHei UI");
        Gdiplus::Font fT(&fam, static_cast<float>(s(18)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fS(&fam, static_cast<float>(s(12)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font fL(&fam, static_cast<float>(s(12)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush mainBr(Gdiplus::Color(255, 15, 23, 42));
        Gdiplus::SolidBrush muteBr(Gdiplus::Color(255, 100, 116, 139));
        Gdiplus::SolidBrush okBr(Gdiplus::Color(255, 5, 150, 105));

        g.DrawString(T(st->en, L"TwinCursor v2.0.0", L"TwinCursor v2.0.0"), -1, &fT,
            Gdiplus::PointF(static_cast<float>(s(90)), static_cast<float>(s(24))), &mainBr);
        g.DrawString(T(st->en, L"左右互搏 · 镜像双鼠标（MIT 开源 · 无需管理员）", L"Dual Mirrored Mice for Windows (MIT · Per-user install)"), -1, &fS,
            Gdiplus::PointF(static_cast<float>(s(90)), static_cast<float>(s(52))), &muteBr);

        g.DrawString(T(st->en, L"安装位置：", L"Install location:"), -1, &fL,
            Gdiplus::PointF(static_cast<float>(s(24)), static_cast<float>(s(114))), &mainBr);

        if (!st->statusText.empty()) {
            g.DrawString(st->statusText.c_str(), -1, &fS,
                Gdiplus::PointF(static_cast<float>(s(24)), static_cast<float>(s(288))), st->done ? &okBr : &muteBr);
        }

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_COMMAND: {
        const int id = LOWORD(wp);
        if (id == kIdBtnLang) {
            st->en = !st->en;
            ApplyLanguageTexts(st);
            return 0;
        }
        if (id == kIdBtnBrowse) {
            wchar_t cur[MAX_PATH] = {};
            GetWindowTextW(st->editPath, cur, MAX_PATH);
            const std::wstring next = BrowseForFolder(hwnd, cur);
            SetWindowTextW(st->editPath, next.c_str());
            return 0;
        }
        if (id == kIdBtnCancel) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (id == kIdBtnInstall) {
            if (st->done) {
                if (SendMessageW(st->chkLaunch, BM_GETCHECK, 0, 0) == BST_CHECKED && !st->installedDir.empty()) {
                    const std::wstring exe = st->installedDir + L"\\TwinCursor.exe";
                    ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, st->installedDir.c_str(), SW_SHOWNORMAL);
                }
                DestroyWindow(hwnd);
                return 0;
            }

            wchar_t dirBuf[MAX_PATH] = {};
            GetWindowTextW(st->editPath, dirBuf, MAX_PATH);
            const bool makeDesk = (SendMessageW(st->chkDesktop, BM_GETCHECK, 0, 0) == BST_CHECKED);
            const bool makeSM   = (SendMessageW(st->chkStartMenu, BM_GETCHECK, 0, 0) == BST_CHECKED);
            const bool startup  = (SendMessageW(st->chkStartup, BM_GETCHECK, 0, 0) == BST_CHECKED);

            EnableWindow(st->btnInstall, FALSE);
            EnableWindow(st->btnCancel, FALSE);
            EnableWindow(st->editPath, FALSE);
            EnableWindow(st->btnBrowse, FALSE);

            std::wstring err;
            if (PerformInstall(dirBuf, makeDesk, makeSM, startup, err)) {
                st->done = true;
                st->installedDir = TrimTrailingSlash(dirBuf);
                st->statusText = T(st->en, L"✓ 安装成功！点击「完成」即可退出安装程序。", L"✓ Installation complete! Click Finish to exit.");
                EnableWindow(st->chkDesktop, FALSE);
                EnableWindow(st->chkStartMenu, FALSE);
                EnableWindow(st->chkStartup, FALSE);
                SetWindowTextW(st->btnInstall, T(st->en, L"完成", L"Finish"));
                EnableWindow(st->btnInstall, TRUE);
                InvalidateRect(hwnd, nullptr, TRUE);
            } else {
                st->statusText = err;
                MessageBoxW(hwnd, err.c_str(), L"TwinCursor Setup", MB_OK | MB_ICONERROR);
                EnableWindow(st->btnInstall, TRUE);
                EnableWindow(st->btnCancel, TRUE);
                EnableWindow(st->editPath, TRUE);
                EnableWindow(st->btnBrowse, TRUE);
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        }
        break;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR cmdLine, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    const bool isUninstall = (cmdLine && wcsstr(cmdLine, L"--uninstall") != nullptr);
    const bool isSilent = (cmdLine && (wcsstr(cmdLine, L"/S") != nullptr || wcsstr(cmdLine, L"--silent") != nullptr));

    if (isUninstall) {
        const int rc = PerformUninstall(isSilent);
        CoUninitialize();
        return rc;
    }

    if (isSilent) {
        std::wstring err;
        const bool ok = PerformInstall(GetDefaultInstallDir(), true, true, false, err);
        CoUninitialize();
        return ok ? 0 : 1;
    }

    Gdiplus::GdiplusStartupInput gi;
    ULONG_PTR gpToken = 0;
    Gdiplus::GdiplusStartup(&gpToken, &gi, nullptr);

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    InstallerState st;
    st.en = DetectSystemIsEnglish();
    st.bgBrush = CreateSolidBrush(RGB(243, 246, 251));
    st.logoBmp = LoadLogoFromResource();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SetupWndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = st.bgBrush;
    wc.lpszClassName = kWndClass;
    RegisterClassExW(&wc);

    HDC sdc = GetDC(nullptr);
    st.dpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(nullptr, sdc);
    if (st.dpi <= 0) st.dpi = 96;
    auto s = [&](int px) { return Sc(px, st.dpi); };

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr{ 0, 0, s(492), s(368) };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    const int fw = wr.right - wr.left;
    const int fh = wr.bottom - wr.top;
    const int sx = (GetSystemMetrics(SM_CXSCREEN) - fw) / 2;
    const int sy = (GetSystemMetrics(SM_CYSCREEN) - fh) / 2;

    HWND hwnd = CreateWindowExW(0, kWndClass, L"TwinCursor v2.0.0 Setup", style, sx, sy, fw, fh, nullptr, nullptr, hInst, &st);
    st.iconSm = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, s(16), s(16), 0));
    st.iconLg = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, s(32), s(32), 0));
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(st.iconSm));
    SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(st.iconLg));

    COLORREF caption = RGB(255, 255, 255);
    DwmSetWindowAttribute(hwnd, 35, &caption, sizeof(caption));
    DWORD corner = 2;
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));

    st.fontBody = CreateFontW(-s(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    st.fontBold = CreateFontW(-s(12), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");

    auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD stFlags, DWORD ex, int x, int y, int w, int h, int id, HFONT f) {
        HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | stFlags, s(x), s(y), s(w), s(h), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
        return c;
    };

    st.btnLang      = mk(L"BUTTON", L"EN", BS_PUSHBUTTON | WS_TABSTOP, 0, 424, 32, 44, 30, kIdBtnLang, st.fontBold);
    st.editPath     = mk(L"EDIT", GetDefaultInstallDir().c_str(), ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 24, 138, 356, 28, kIdEditPath, st.fontBody);
    st.btnBrowse    = mk(L"BUTTON", L"浏览...", BS_PUSHBUTTON | WS_TABSTOP, 0, 388, 138, 80, 28, kIdBtnBrowse, st.fontBody);
    st.chkDesktop   = mk(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, 180, 440, 24, kIdChkDesktop, st.fontBody);
    st.chkStartMenu = mk(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, 206, 440, 24, kIdChkStartMnu, st.fontBody);
    st.chkStartup   = mk(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, 232, 440, 24, kIdChkStartup, st.fontBody);
    st.chkLaunch    = mk(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, 258, 440, 24, kIdChkLaunch, st.fontBody);
    st.btnInstall   = mk(L"BUTTON", L"", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 256, 316, 114, 34, kIdBtnInstall, st.fontBold);
    st.btnCancel    = mk(L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 0, 378, 316, 90, 34, kIdBtnCancel, st.fontBody);

    SendMessageW(st.chkDesktop, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(st.chkStartMenu, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(st.chkLaunch, BM_SETCHECK, BST_CHECKED, 0);
    ApplyLanguageTexts(&st);

    ShowWindow(hwnd, SW_SHOWNORMAL);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    delete st.logoBmp;
    if (st.iconSm) DestroyIcon(st.iconSm);
    if (st.iconLg) DestroyIcon(st.iconLg);
    if (st.fontBody) DeleteObject(st.fontBody);
    if (st.fontBold) DeleteObject(st.fontBold);
    if (st.bgBrush) DeleteObject(st.bgBrush);
    if (gpToken) Gdiplus::GdiplusShutdown(gpToken);
    CoUninitialize();
    return 0;
}

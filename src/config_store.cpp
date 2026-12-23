#include "config_store.h"

#include <shlobj.h>
#include <cstdio>
#include <cstdlib>

namespace tc {

namespace {

constexpr wchar_t kSection[] = L"TwinCursor";

bool IsDirectoryWritable(const std::wstring& dir) {
    const std::wstring probe = dir + L"\\.tc_write_probe";
    HANDLE h = CreateFileW(
        probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }
    CloseHandle(h);
    return true;
}

std::wstring ReadStr(const std::wstring& path, const wchar_t* key, const std::wstring& fallback) {
    wchar_t buf[1024] = {};
    GetPrivateProfileStringW(kSection, key, fallback.c_str(), buf, 1024, path.c_str());
    return buf;
}

bool ReadBool(const std::wstring& path, const wchar_t* key, bool fallback) {
    return GetPrivateProfileIntW(kSection, key, fallback ? 1 : 0, path.c_str()) != 0;
}

int ReadInt(const std::wstring& path, const wchar_t* key, int fallback) {
    return static_cast<int>(GetPrivateProfileIntW(kSection, key, fallback, path.c_str()));
}

float ReadFloat(const std::wstring& path, const wchar_t* key, float fallback) {
    wchar_t defBuf[64] = {};
    swprintf_s(defBuf, L"%.3f", static_cast<double>(fallback));
    const std::wstring val = ReadStr(path, key, defBuf);
    wchar_t* end = nullptr;
    const double parsed = wcstod(val.c_str(), &end);
    if (end == val.c_str()) {
        return fallback;
    }
    return static_cast<float>(parsed);
}

void WriteStr(const std::wstring& path, const wchar_t* key, const std::wstring& value) {
    WritePrivateProfileStringW(kSection, key, value.c_str(), path.c_str());
}

void WriteBool(const std::wstring& path, const wchar_t* key, bool value) {
    WritePrivateProfileStringW(kSection, key, value ? L"1" : L"0", path.c_str());
}

void WriteInt(const std::wstring& path, const wchar_t* key, int value) {
    wchar_t buf[64] = {};
    swprintf_s(buf, L"%d", value);
    WritePrivateProfileStringW(kSection, key, buf, path.c_str());
}

void WriteFloat(const std::wstring& path, const wchar_t* key, float value) {
    wchar_t buf[64] = {};
    swprintf_s(buf, L"%.3f", static_cast<double>(value));
    WritePrivateProfileStringW(kSection, key, buf, path.c_str());
}

} // namespace

std::wstring GetConfigFilePath() {
    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) > 0) {
        std::wstring dir(exePath);
        const size_t slash = dir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            dir.resize(slash);
            if (IsDirectoryWritable(dir)) {
                return dir + L"\\twincursor.ini";
            }
        }
    }

    wchar_t appData[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) {
        std::wstring dir = std::wstring(appData) + L"\\TwinCursor";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\twincursor.ini";
    }
    return L"twincursor.ini";
}

Config LoadConfig(const std::wstring& path) {
    Config cfg;
    // Always start disabled for safety; user toggles on from tray / hotkey / UI.
    cfg.enabled             = false;
    cfg.leftPreviewMode     = false;
    cfg.swapLeftButtons     = ReadBool(path, L"SwapLeftButtons", cfg.swapLeftButtons);
    cfg.swapLeftSideButtons = ReadBool(path, L"SwapLeftSideButtons", cfg.swapLeftSideButtons);
    cfg.mirrorLeftCursor    = ReadBool(path, L"MirrorLeftCursor", cfg.mirrorLeftCursor);
    cfg.enableAcceleration  = ReadBool(path, L"EnableAcceleration", cfg.enableAcceleration);
    cfg.sameParamsForBoth   = ReadBool(path, L"SameParamsForBoth", cfg.sameParamsForBoth);
    cfg.showClickRipple     = ReadBool(path, L"ShowClickRipple", cfg.showClickRipple);
    cfg.showHandBadge       = ReadBool(path, L"ShowHandBadge", cfg.showHandBadge);
    cfg.unboundFollowsRight = ReadBool(path, L"UnboundFollowsRight", cfg.unboundFollowsRight);
    cfg.autoCursorShape     = ReadBool(path, L"AutoCursorShape", cfg.autoCursorShape);
    cfg.shapeTintEnabled    = ReadBool(path, L"ShapeTintEnabled", cfg.shapeTintEnabled);
    cfg.shapeEnabledMask    = static_cast<uint32_t>(
        ReadInt(path, L"ShapeEnabledMask", static_cast<int>(kAllShapesMask))) | 1u;
    cfg.sensitivity         = ReadFloat(path, L"Sensitivity", cfg.sensitivity);
    cfg.leftSensitivity     = cfg.sameParamsForBoth
        ? cfg.sensitivity
        : ReadFloat(path, L"LeftSensitivity", cfg.sensitivity);
    cfg.cursorScale         = ReadFloat(path, L"CursorScale", cfg.cursorScale);

    const int themeIdx = ReadInt(path, L"Theme", static_cast<int>(cfg.theme));
    if (themeIdx >= 0 && themeIdx <= 2) {
        cfg.theme = static_cast<CursorTheme>(themeIdx);
    }

    const int appIdx = ReadInt(path, L"UiAppearance", static_cast<int>(cfg.uiAppearance));
    cfg.uiAppearance = (appIdx == static_cast<int>(UiAppearance::Dark))
        ? UiAppearance::Dark
        : UiAppearance::Light;

    const int langIdx = ReadInt(path, L"UiLang", static_cast<int>(cfg.uiLang));
    cfg.uiLang = (langIdx == static_cast<int>(UiLang::En)) ? UiLang::En : UiLang::Zh;

    const int simIdx = ReadInt(path, L"SimultaneousMode", static_cast<int>(cfg.simultaneousMode));
    if (simIdx >= 0 && simIdx <= 2) {
        cfg.simultaneousMode = static_cast<SimultaneousMode>(simIdx);
    }

    cfg.rightDevicePath = NormalizeDevicePath(ReadStr(path, L"RightDevicePath", L""));
    cfg.leftDevicePath  = NormalizeDevicePath(ReadStr(path, L"LeftDevicePath", L""));
    return cfg;
}

bool SaveConfig(const std::wstring& path, const Config& cfg) {
    WriteBool(path, L"SwapLeftButtons", cfg.swapLeftButtons);
    WriteBool(path, L"SwapLeftSideButtons", cfg.swapLeftSideButtons);
    WriteBool(path, L"MirrorLeftCursor", cfg.mirrorLeftCursor);
    WriteBool(path, L"EnableAcceleration", cfg.enableAcceleration);
    WriteBool(path, L"SameParamsForBoth", cfg.sameParamsForBoth);
    WriteBool(path, L"ShowClickRipple", cfg.showClickRipple);
    WriteBool(path, L"ShowHandBadge", cfg.showHandBadge);
    WriteBool(path, L"UnboundFollowsRight", cfg.unboundFollowsRight);
    WriteBool(path, L"AutoCursorShape", cfg.autoCursorShape);
    WriteBool(path, L"ShapeTintEnabled", cfg.shapeTintEnabled);
    WriteInt(path, L"ShapeEnabledMask", static_cast<int>(cfg.shapeEnabledMask | 1u));
    WriteFloat(path, L"Sensitivity", cfg.sensitivity);
    WriteFloat(path, L"LeftSensitivity", cfg.leftSensitivity);
    WriteFloat(path, L"CursorScale", cfg.cursorScale);
    WriteInt(path, L"Theme", static_cast<int>(cfg.theme));
    WriteInt(path, L"UiAppearance", static_cast<int>(cfg.uiAppearance));
    WriteInt(path, L"UiLang", static_cast<int>(cfg.uiLang));
    WriteInt(path, L"SimultaneousMode", static_cast<int>(cfg.simultaneousMode));
    WriteStr(path, L"RightDevicePath", cfg.rightDevicePath);
    WriteStr(path, L"LeftDevicePath", cfg.leftDevicePath);
    return true;
}

} // namespace tc

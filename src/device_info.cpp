#include "device_info.h"

#include <setupapi.h>
#include <algorithm>
#include <cstdio>

namespace tc {

namespace {

std::wstring ToUpper(std::wstring s) {
    for (auto& ch : s) {
        if (ch >= L'a' && ch <= L'z') {
            ch = static_cast<wchar_t>(ch - L'a' + L'A');
        }
    }
    return s;
}

std::wstring ExtractVidPid(const std::wstring& path) {
    const std::wstring upper = ToUpper(path);
    std::wstring vid, pid;

    const size_t vp = upper.find(L"VID_");
    if (vp != std::wstring::npos && vp + 8 <= upper.size()) {
        vid = upper.substr(vp + 4, 4);
    }
    const size_t pp = upper.find(L"PID_");
    if (pp != std::wstring::npos && pp + 8 <= upper.size()) {
        pid = upper.substr(pp + 4, 4);
    }
    if (!vid.empty() && !pid.empty()) {
        return L"VID_" + vid + L" PID_" + pid;
    }

    // Bluetooth HID often uses VID&0002xxxx_PID&xxxx
    const size_t bvp = upper.find(L"VID&");
    if (bvp != std::wstring::npos && bvp + 12 <= upper.size()) {
        vid = upper.substr(bvp + 8, 4);
    }
    const size_t bpp = upper.find(L"PID&");
    if (bpp != std::wstring::npos && bpp + 8 <= upper.size()) {
        pid = upper.substr(bpp + 4, 4);
    }
    if (!vid.empty() && !pid.empty()) {
        return L"BT " + vid + L":" + pid;
    }
    return L"";
}

std::wstring LookupKnownVendor(const std::wstring& vidPid) {
    if (vidPid.find(L"046D") != std::wstring::npos) return L"Logitech";
    if (vidPid.find(L"1532") != std::wstring::npos) return L"Razer";
    if (vidPid.find(L"045E") != std::wstring::npos) return L"Microsoft";
    if (vidPid.find(L"1038") != std::wstring::npos) return L"SteelSeries";
    if (vidPid.find(L"1B1C") != std::wstring::npos) return L"Corsair";
    if (vidPid.find(L"05AC") != std::wstring::npos) return L"Apple";
    if (vidPid.find(L"25A7") != std::wstring::npos) return L"Areson/Compx";
    if (vidPid.find(L"248A") != std::wstring::npos) return L"Telink Wireless";
    if (vidPid.find(L"320F") != std::wstring::npos) return L"Glorious";
    if (vidPid.find(L"3554") != std::wstring::npos) return L"Compx 2.4G";
    if (vidPid.find(L"093A") != std::wstring::npos) return L"PixArt";
    if (vidPid.find(L"1D57") != std::wstring::npos) return L"Xenta";
    if (vidPid.find(L"2B89") != std::wstring::npos) return L"UGREEN";
    if (vidPid.find(L"1A2C") != std::wstring::npos) return L"China Resource Semico";
    if (vidPid.find(L"04F3") != std::wstring::npos) return L"ELAN";
    if (vidPid.find(L"06CB") != std::wstring::npos) return L"Synaptics";
    if (vidPid.find(L"373B") != std::wstring::npos) return L"ATK/VXE 无线鼠标";
    if (vidPid.find(L"32C2") != std::wstring::npos) return L"蓝牙无线鼠标";
    return L"";
}

std::wstring ReadDeviceDescFromRegistry(const std::wstring& devicePath) {
    // Convert \\?\HID#VID_046D&PID_C08B#7&12345&0&0000#{guid}
    // -> HKLM\SYSTEM\CurrentControlSet\Enum\HID\VID_046D&PID_C08B\7&12345&0&0000
    std::wstring s = devicePath;
    if (s.rfind(L"\\\\?\\", 0) == 0 || s.rfind(L"\\??\\", 0) == 0) {
        s = s.substr(4);
    }
    const size_t guidPos = s.rfind(L"#{");
    if (guidPos != std::wstring::npos) {
        s.resize(guidPos);
    }
    std::replace(s.begin(), s.end(), L'#', L'\\');

    const std::wstring regPath = L"SYSTEM\\CurrentControlSet\\Enum\\" + s;
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, regPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return L"";
    }

    wchar_t buf[512] = {};
    DWORD size = sizeof(buf);
    std::wstring result;
    if (RegQueryValueExW(hKey, L"FriendlyName", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS && buf[0] != 0) {
        result = buf;
    } else {
        size = sizeof(buf);
        if (RegQueryValueExW(hKey, L"DeviceDesc", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS && buf[0] != 0) {
            std::wstring desc(buf);
            // Strip @oemXX.inf,%key%; prefix
            const size_t semi = desc.rfind(L';');
            if (semi != std::wstring::npos && semi + 1 < desc.size()) {
                desc = desc.substr(semi + 1);
            }
            result = desc;
        }
    }
    RegCloseKey(hKey);
    return result;
}

} // namespace

std::wstring GetRawDevicePath(HANDLE hDevice) {
    if (!hDevice) {
        return L"";
    }
    UINT size = 0;
    if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, nullptr, &size) != 0 || size == 0) {
        return L"";
    }
    std::wstring name(size, L'\0');
    const UINT copied = GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, name.data(), &size);
    if (copied == static_cast<UINT>(-1) || copied == 0) {
        return L"";
    }
    while (!name.empty() && name.back() == L'\0') {
        name.pop_back();
    }
    return NormalizeDevicePath(name);
}

std::wstring ResolveDeviceFriendlyName(const std::wstring& devicePath, std::wstring* outVidPid) {
    const std::wstring vp = ExtractVidPid(devicePath);
    if (outVidPid) {
        *outVidPid = vp;
    }

    std::wstring desc = ReadDeviceDescFromRegistry(devicePath);
    const std::wstring vendor = LookupKnownVendor(vp);

    // Filter out generic useless names if we know the vendor
    const bool genericDesc = desc.empty() ||
        desc == L"HID-compliant mouse" ||
        desc == L"符合 HID 标准的鼠标";

    if (!vendor.empty() && genericDesc) {
        return vendor + L" 鼠标 (" + vp + L")";
    }
    if (!desc.empty()) {
        if (!vendor.empty() && desc.find(vendor) == std::wstring::npos) {
            return vendor + L" " + desc;
        }
        return desc;
    }
    if (!vp.empty()) {
        return L"鼠标设备 (" + vp + L")";
    }
    return L"未知指针设备";
}

std::vector<DeviceEntry> EnumerateMouseDevices(const Config& cfg) {
    std::vector<DeviceEntry> list;
    UINT numDevices = 0;
    if (GetRawInputDeviceList(nullptr, &numDevices, sizeof(RAWINPUTDEVICELIST)) != 0 || numDevices == 0) {
        return list;
    }

    std::vector<RAWINPUTDEVICELIST> rawList(numDevices);
    const UINT count = GetRawInputDeviceList(rawList.data(), &numDevices, sizeof(RAWINPUTDEVICELIST));
    if (count == static_cast<UINT>(-1)) {
        return list;
    }

    const std::wstring rightNorm = NormalizeDevicePath(cfg.rightDevicePath);
    const std::wstring leftNorm  = NormalizeDevicePath(cfg.leftDevicePath);

    for (UINT i = 0; i < count; ++i) {
        if (rawList[i].dwType != RIM_TYPEMOUSE) {
            continue;
        }
        DeviceEntry entry;
        entry.handle = rawList[i].hDevice;
        entry.devicePath = GetRawDevicePath(rawList[i].hDevice);
        if (entry.devicePath.empty()) {
            continue;
        }
        entry.friendlyName = ResolveDeviceFriendlyName(entry.devicePath, &entry.vidPid);

        // Quick heuristic check for touchpad names (helpful hint in UI)
        const std::wstring upperName = ToUpper(entry.friendlyName + L" " + entry.devicePath);
        entry.isBluetooth =
            (upperName.find(L"00001812-") != std::wstring::npos) ||
            (upperName.find(L"BTHENUM") != std::wstring::npos) ||
            (upperName.find(L"BTHLE") != std::wstring::npos);
        entry.isPrecisionTouchpad =
            (upperName.find(L"TOUCHPAD") != std::wstring::npos) ||
            (upperName.find(L"SYNA") != std::wstring::npos) ||
            (upperName.find(L"ELAN") != std::wstring::npos) ||
            (upperName.find(L"FTCS") != std::wstring::npos);

        if (!leftNorm.empty() && entry.devicePath == leftNorm) {
            entry.role = Hand::Left;
        } else if (!rightNorm.empty() && entry.devicePath == rightNorm) {
            entry.role = Hand::Right;
        } else {
            entry.role = Hand::None;
        }
        list.push_back(std::move(entry));
    }

    // Sort: Right first, then Left, then unbound
    std::sort(list.begin(), list.end(), [](const DeviceEntry& a, const DeviceEntry& b) {
        auto rank = [](Hand h) {
            if (h == Hand::Right) return 0;
            if (h == Hand::Left)  return 1;
            return 2;
        };
        if (rank(a.role) != rank(b.role)) return rank(a.role) < rank(b.role);
        return a.friendlyName < b.friendlyName;
    });

    return list;
}

} // namespace tc

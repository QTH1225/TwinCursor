#pragma once

#include "common.h"
#include <vector>

namespace tc {

// Enumerates currently attached Raw Input mouse devices and assigns friendly names + roles.
std::vector<DeviceEntry> EnumerateMouseDevices(const Config& cfg);

// Queries the normalized RIDI_DEVICENAME path for a Raw Input device handle.
std::wstring GetRawDevicePath(HANDLE hDevice);

// Resolves a human-readable friendly name for a Raw Input device interface path.
std::wstring ResolveDeviceFriendlyName(const std::wstring& devicePath, std::wstring* outVidPid = nullptr);

} // namespace tc

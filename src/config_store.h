#pragma once

#include "common.h"
#include <string>

namespace tc {

// Returns path to config.ini (portable next to exe when writable, otherwise %APPDATA%\TwinCursor\config.ini).
std::wstring GetConfigFilePath();

// Loads configuration from INI file. Missing values keep defaults.
Config LoadConfig(const std::wstring& path);

// Saves configuration to INI file. Returns true on success.
bool SaveConfig(const std::wstring& path, const Config& cfg);

} // namespace tc

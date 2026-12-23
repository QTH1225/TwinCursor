<h1 align="center">
  <img src="docs/assets/twincursor-logo.png" width="112" height="112" alt="TwinCursor Logo"><br>
  TwinCursor: Mutual Combat · Dual Mirrored Mice
</h1>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue?style=flat" alt="MIT License"></a>
  <a href="#quick-start"><img src="https://img.shields.io/badge/version-v2.0.0-0284c7?style=flat" alt="Version v2.0.0"></a>
  <a href="#quick-start"><img src="https://img.shields.io/badge/platform-Windows%2010%20%2F%2011%20x64-0078d4?style=flat&amp;logo=windows11&amp;logoColor=white" alt="Windows 10/11 x64"></a>
  <a href="#project-structure"><img src="https://img.shields.io/badge/Core-C%2B%2B20%20%2F%20Win32-e14f3e?style=flat&amp;logo=cplusplus&amp;logoColor=white" alt="C++20 / Win32"></a>
  <a href="#quick-start"><img src="https://img.shields.io/badge/dependencies-zero-6366f1?style=flat" alt="Zero Dependencies"></a>
</p>

<p align="center">
  <a href="README.md">简体中文</a> ·
  <strong>English</strong>
</p>

<p align="center">
  <a href="#cursor-showcase">Showcase</a> ·
  <a href="#features">Features</a> ·
  <a href="#quick-start">Quick Start</a> ·
  <a href="#keyboard-shortcuts">Shortcuts</a> ·
  <a href="#build-and-test">Build &amp; Test</a> ·
  <a href="#project-structure">Structure</a>
</p>

> In Jin Yong's wuxia classic *The Legend of the Condor Heroes*, **Zhou Botong** spent fifteen years trapped in a cave on Peach Blossom Island and invented **"Technique of Mutual Combat"** (*Zuoyou Hubo Shu*, literally "Left and Right Fighting Each Other"). Its essence is **drawing a square with the left hand while drawing a circle with the right hand** — splitting one mind into two so each hand executes its own technique independently.

Since we all have two hands, why should a computer screen only give us one mouse cursor?  
**TwinCursor** is a lightweight, zero-dependency native Windows (C++20 / Win32) desktop utility that brings Zhou Botong's dual-hand martial art to your PC. Plug in two mice and get **two independent, horizontally mirrored cursors**: your right hand stays standard, while your left hand automatically gets a **mirrored `↗` arrow** and swaps **physical Right-Click → OS Primary Left-Click** so both index fingers work symmetrically.

- **Right Cursor (`↖` Sky Blue)**: Standard layout — Left button is primary click, Right button opens context menus.
- **Left Cursor (`↗` Coral)**: Horizontally mirrored — **Physical Right button is primary click**, Physical Left button opens context menus, naturally matching your left index finger.
- **Per-Hand Cursor States**: Hover the left mouse over a document to turn it into a coral `I`-beam while the right mouse simultaneously shows a sky-blue `↔` resize arrow on a window border — with zero duplicate white OS cursor left behind.

> [!CAUTION]
> TwinCursor is a **fun, experimental desktop utility** built on user-mode `Raw Input`, `WH_MOUSE_LL`, and `SendInput`.<br>
> Windows GUIs and many applications still assume a single pointer focus; exclusive fullscreen games or elevated (Administrator) windows may bypass or block user-mode input.<br>
> Built-in safety nets include a companion watchdog process (`--watchdog`), startup cursor self-healing, and an emergency CLI reset (`TwinCursor.exe --restore`) so your standard Windows cursor can always be restored instantly.

## Cursor Showcase

### All 13 Mirrored & Tinted Cursor States (Light & Dark Backgrounds)

<p align="center">
  <img src="docs/assets/cursor-states.png" alt="TwinCursor 13 mirrored and tinted cursor states on light and dark backgrounds" width="100%">
</p>

### Mirror Symmetry, Click Ripples & Themes

<p align="center">
  <img src="docs/assets/cursor-ripples.png" alt="TwinCursor DualTint, Click Ripples, Classic, and Neon cursor themes" width="90%">
</p>

- **Dual Tint** (default): Sky-blue Right (`↖`) vs Coral Left (`↗`), unmistakable even when they cross paths;
- **Classic**: Crisp black-and-white mirror twins;
- **Neon**: Glowing cyan vs magenta accents;
- **Click Ripples**: Solid ring = primary click (Right L-click / **Left R-click**), dashed ring = secondary context menu, amber = drag-protection pulse.

## Features

| Module | Capabilities |
| :--- | :--- |
| **Dual Independent Cursors** | Distinguishes physical mice by hardware `hDevice` via Windows `Raw Input` on a dedicated high-priority `WH_MOUSE_LL` thread so tray menus and repaints never stall pointer motion. |
| **Symmetric Left-Hand Buttons** | Left mouse **physical Right button → OS Left (primary)** and **physical Left button → OS Right (context menu)**; optional `X1 ↔ X2` side-button swap and cursor-targeted scrolling. |
| **13 Live Cursor Shapes** | Arrow, I-Beam (`I`), mirrored Hand, horizontal/vertical/diagonal resize arrows, 4-way Move, Crosshair, Wait, AppStarting, Prohibited, and UpArrow. **Each hand remembers its own shape independently**, and every state can be toggled individually. |
| **Light/Dark & Bilingual UI** | Double-buffered GDI+ vector control panel with zero flicker, rounded cards, pill toggles, and custom sliders. Instant **☀ Light / ☾ Dark** switching (syncs Windows 11 DWM titlebar) and live **中 / EN** language toggle. |
| **Per-Hand Speed Control** | Acceleration defaults **OFF** (pure `1:1` linear parity) to eliminate Bluetooth vs 2.4G polling-rate bias. Features independent sliders, `− / +` (`±0.10x`) fine nudges, 6 quick ratio chips (`1:1`, `L×0.5`, `L×0.75`, `L×1.25`, `L×1.5`, `L×2.0`), and optional **time-normalized acceleration** (`counts / ms`). |
| **Simultaneous Use** | Throttles pure hover `SendInput` warps (~125Hz) while keeping overlays full-rate and clicks/scrolls/drags instant. Choose between **Preempt** (default, instant overlapping clicks with safe release), **Queue Tap**, or **Protect Drag**. |
| **Safety & Recovery** | Starts disabled and self-heals via `SPI_SETCURSORS` on launch; companion `--watchdog` restores system cursors even on forced termination; unbound devices/touchpads default to Right cursor; unplugging releases held buttons automatically. |

## Quick Start

1. **Install or run portable**: Download **`TwinCursor-2.0.0-Setup.exe`** from [Releases](https://github.com/QTH1225/TwinCursor/releases) (per-user install, no admin prompt, Desktop/Start Menu shortcuts, optional auto-start, and clean uninstaller), or extract `TwinCursor-2.0.0-windows.zip`.
2. **Bind both mice**: Plug in two mice (wired / 2.4G / Bluetooth) and click **Bind Mice** (or press `Ctrl + Alt + C`):
   - Step 1/2: Move or click your **Right Mouse**;
   - Step 2/2: Move or click your **Left Mouse**.
3. **Toggle ON**: Bindings persist automatically in `twincursor.ini` next to the executable (falling back to `%APPDATA%\TwinCursor\config.ini` if read-only). Click **Enable** (or press `Ctrl + Alt + M`).
4. **Only have one mouse right now?** Click **Left Preview** (or press `Ctrl + Alt + L`) to instantly preview the mirrored `↗` cursor and Right-Click-as-Primary mapping.

> **Tips**
> - If Windows "Switch primary and secondary buttons" is enabled in Mouse Settings, revert it to default to avoid double-swapping.
> - To click elevated windows like Task Manager, use **Restart as Admin** on the *Devices & Keys* tab.
> - If your two physical mice have different hardware DPIs (e.g., 2.4G gaming mouse + Bluetooth office mouse), turn off **Lock identical values** and use the quick ratio buttons or `− / +` nudges.

## Keyboard Shortcuts

| Shortcut | Action |
| :--- | :--- |
| `Ctrl + Alt + M` | Toggle dual-mouse mirrored mode ON / OFF |
| `Ctrl + Alt + C` | Start 2-step Right/Left device binding calibration (`Esc` cancels) |
| `Ctrl + Alt + S` | Swap Left and Right mouse assignments |
| `Ctrl + Alt + L` | Toggle single-mouse Left-Hand mirrored preview |
| `Ctrl + Alt + Q` | Safely quit and restore standard Windows cursors |

### Emergency CLI

```powershell
# Instantly restore standard Windows system cursors
.\build\TwinCursor.exe --restore

# Launch minimized directly to the system tray
.\build\TwinCursor.exe --minimized
```

## Build and Test

Requires MinGW-W64 (`g++` and `windres`, C++20):

```powershell
# Build TwinCursor.exe and run unit tests
.\build.ps1

# Build Setup installer & portable ZIP into dist\
.\package.ps1
```

The unit test suite (`tests/test_core.cpp`) currently runs **9005 passed, 0 failed**, verifying:
- Left-hand Right↔Left button swapping and optional `X1 ↔ X2` side-button swapping;
- 125Hz Bluetooth vs 1000Hz 2.4G polling-rate invariance (linear and time-normalized accel);
- Preempt / Queue Tap / Protect Drag simultaneous-click arbitration and zero stuck buttons;
- Hover `SendInput` throttling with pixel-exact immediate warp on click/wheel/drag;
- Synthetic event (`hDevice == NULL`) filtering to prevent feedback loops;
- 2-step calibration deduplication, hot-unplug release, multi-monitor clamping, and absolute coordinate round-trip accuracy;
- Mirrored hotspot symmetry and INI persistence for all 13 cursor shape flags, theme, and language.

## Project Structure

```text
TwinCursor/
├─ docs/
│  └─ assets/                 README logo and cursor state showcases
├─ src/
│  ├─ common.h                Shared constants, 13 cursor shapes, config & messages
│  ├─ core_logic.h/.cpp       Pure dual-mouse state machine (testable without UI)
│  ├─ config_store.h/.cpp     Portable INI persistence (%APPDATA% fallback)
│  ├─ device_info.h/.cpp      Raw Input enumeration, Bluetooth/touchpad detection
│  ├─ cursor_renderer.h/.cpp  GDI+ vector renderer for 13 mirrored shapes & icons
│  ├─ cursor_overlay.h/.cpp   Click-through topmost layered cursor overlay windows
│  ├─ system_cursor.h/.cpp    Cursor hide/restore, 13 stock-handle detector & watchdog
│  ├─ input_thread.h/.cpp     Dedicated high-priority Raw Input + WH_MOUSE_LL thread
│  ├─ ui_window.h/.cpp        Double-buffered GDI+ Light/Dark, ZH/EN 3-tab UI & tray
│  ├─ app.manifest            Per-Monitor V2 DPI and Common Controls v6 manifest
│  ├─ resource.rc             Windows resource script
│  └─ main.cpp                Entry point, single-instance guard, --restore, --watchdog
├─ tests/
│  └─ test_core.cpp           Core logic unit tests
├─ build.ps1                  Build & test script
├─ LICENSE                    MIT License
├─ README.md                  Chinese documentation
└─ README.en.md               English documentation
```

## License

Copyright (c) 2026 QTH1225.

Released under the [MIT License](LICENSE).

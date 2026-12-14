# ModMenu Project — Design Notebook

**Date:** 2026-11-02
**Status:** Active — Architecture Documented, Stability Review In Progress
**Owner:** evanu
**Purpose:** Mod menu injection DLL architecture — game-testing hooks, aim assist, noclip, overlay menu, anti-cheat research

---

## Table of Contents

1. [Project Overview](#1-project-overview)
2. [Architecture Decisions](#2-architecture-decisions)
3. [Module Structure](#3-module-structure)
4. [Injection Architecture](#4-injection-architecture)
5. [Hook System](#5-hook-system)
6. [Menu System](#6-menu-system)
7. [Aim Assist System](#7-aim-assist-system)
8. [Noclip System](#8-noclip-system)
9. [Anti-Cheat Detection](#9-anti-cheat-detection)
10. [Build Pipeline](#10-build-pipeline)
11. [Stability Issues & Fixes](#11-stability-issues--fixes)
12. [Future Improvements](#12-future-improvements)

---

## 1. Project Overview

### 1.1 What This Project Is
- **Mod Menu** — A DLL injection tool that hooks into games to provide features like:
  - Aim assist crosshair
  - Noclip (for game testing/boundary verification)
  - Configurable menu overlay
  - Testing utilities (clipping, boundary testing)
- **Anti-Cheat Research** — Standalone research harness (separate directory) that detects:
  - EasyAntiCheat, BattlEye, Vanguard, PunkBuster, XIGNoven
  - Module and driver signatures, registry keys, file paths

### 1.2 Design Philosophy
- **Robust and non-interfering:** The mod menu must not crash or destabilize the game
- **Minimal injection:** Use the smallest possible injection surface
- **Clean separation:** Mod menu and anti-cheat research are completely separate
- **Research-first:** Understanding detection so your game can be built secure by design
- **Testing-focused:** Noclip and boundary testing for game development quality

---

## 2. Architecture Decisions

### 2.1 Injection Model
- **Per-game DLL architecture:** Each game gets its own hook DLL (e.g., `GameHookD3D9.dll`, `GameHookD3D12.dll`)
- **One injector binary:** `ModMenu.exe` handles all injection, selecting the right DLL per game
- **Injections are dynamic:** The injector uses process opening, remote memory allocation, and DLL loading

### 2.2 Hook Strategy
- **MinHook library:** Used for all function hooking (EAT hooking)
- **Three hook types supported:**
  - DirectX 9 (VTable/hooks)
  - DirectX 11/12 (function hooks)
  - OpenGL (function hooks)
- **Hook location determinism:** Hooks are at known function boundaries

### 2.3 Menu System
- **Overlay window:** Created as an in-game overlay, always visible when enabled
- **Keyboard toggle:** `F12` to show/hide menu, `CTRL+I` to toggle aim assist
- **Config-driven:** Menu items defined in `assets/game_config.json` per game

### 2.4 Testing Utilities
- **Noclip mode:** Lets the player move through walls for boundary testing
- **Crosshair tracking:** Logs crosshair delta per frame (useful for anti-cheat detection research)
- **Statistics overlay:** Reports frames rendered, detection status

### 2.5 Anti-Cheat Research
- **Separate binary:** `AntiCheatResearch.exe` does not coexist with the mod menu
- **Research harness:** Scans for anti-cheat signatures, modules, drivers, registry keys
- **Feed forward:** Findings inform game architecture (input validation, server authority, etc.)

---

## 3. Module Structure

### 3.1 Source Files

| File | Purpose |
|---|---|
| `main.cpp` | ModMenu.exe — GUI launcher, process scanner, injection UI |
| `injector.cpp` | Process opening, remote memory allocation, DLL injection |
| `config.cpp` | JSON config loading (game_config.json per game) |
| `input_handler.cpp` | Input state management |
| `ipc_manager.cpp` | Inter-process communication (Debugger/Client pattern) |
| `overlay_menu.cpp` | Overlay window rendering |
| `process_scanner.cpp` | Process enumeration, API detection |
| `game_hooks.cpp` | Hook implementations for various APIs |
| `aim_assist.cpp` | Aim assist crosshair, crosshair delta tracking |
| `menu_system.cpp` | Robust menu system with noclip, aim assist, overlay |

### 3.2 Header Files

| File | Purpose |
|---|---|
| `config.hpp` | Game configuration (Hooks, MenuConfig, GameConfig) |
| `injector.hpp` | InjectTree API declaration |
| `process_scanner.hpp` | Process enumeration, API detection |
| `gamehook.hpp` | Hook interface |
| `aim_assist.hpp` | Aim assist configuration |
| `menu_system.hpp` | Menu system interface |

### 3.3 Templates (DLL Skeletons)
| Template | Purpose |
|---|---|
| `hooks_dx9.cpp` | DirectX 9 hook skeleton |
| `hooks_opengl.cpp` | OpenGL hook skeleton |
| `basic_dll.cpp` | Minimal DLL skeleton |
| `config_dll.cpp` | Config DLL skeleton |
| `menu_overlay.cpp` | Menu overlay skeleton |

---

## 4. Injection Architecture

### 4.1 Injection Flow
1. **Process enumeration** — `ProcessScanner::EnumerateProcesses()` lists all running processes
2. **API detection** — `ProcessScanner::DetectApi(pid)` determines game API
3. **Process opening** — `OpenProcess` with `PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ`
4. **Remote memory allocation** — `VirtualAllocEx` reserves memory in target process
5. **Load library** — `LoadLibraryW` write to target process memory
6. **Remote thread** — `CreateRemoteThread` starts the load

### 4.2 Injected DLL Structure
- **Entry point:** `DllMain` handles `DLL_PROCESS_ATTACH`
- **Initialization:** Hook system initializes, MinHook is initialized
- **Notification:** On game close, unhook and clean up

### 4.3 Key Design Choices
- **Process vulnerabilities:** The injector uses standard Windows API for injection
- **Error handling:** Checks OpenProcess, VirtualAllocEx, CreateRemoteThread failures
- **Logging:** Injection results are logged to a file for debugging

---

## 5. Hook System

### 5.1 Hook Types

| Hook Type | Target | Technique | Notes |
|---|---|---|---|
| D3D9 | Presentation, draw | VTable hooking | Hook vtable entries |
| D3D11 | Device, SwapChain | Function hooks | MinHook on function pointers |
| D3D12 | Command queue, render | Function hooks | MinHook on function pointers |
| OpenGL | SwapBuffers, draw | Function hooks | MinHook on OpenGL functions |

### 5.2 Hook Lifecycle
1. **Initialization:** MinHook is initialized
2. **Hook creation:** `MH_CreateHook` installs the hook
3. **Enable:** `MH_EnableHook` activates the hook
4. **Game render:** Game calls hooked function, hook intercepts
5. **Cleanup:** On game close, `MH_DisableHook` and `MH_Uninitialize`

### 5.3 Hook Functions
- **Presentation:** `Present` (D3D9, D3D11, D3D12)
- **Swap:** `SwapBuffers` (D3D9, OpenGL, D3D11)
- **Draw:** `DrawIndexed`, `Draw` (D3D9, D3D11, D3D12)
- **Game-specific:** Per-game hook files (e.g., `hooks_dx9.cpp`)

### 5.4 Hook Security
- **MinHook is used** to hide the hook from simple detection
- **Hooks are enabled only when needed** — no unnecessary hooks
- **Hooks are cleaned up on game exit** — no dangling hooks

---

## 6. Menu System

### 6.1 Menu Window
- **Window type:** Overlay (always on top, semi-transparent background)
- **Window style:** `WS_POPUP | WS_BORDERLESS | WS_EX_TOPMOST`
- **Position:** Configurable per game (default: 100, 100, 400x600)
- **Fade-in:** Smooth fade for menu appearance

### 6.2 Menu Items
- **Label items:** Static text (e.g., "Hello")
- **Checkbox items:** On/off toggles with checkmark
- **Slider items:** Value sliders with visual feedback
- **Button items:** Trigger actions (e.g., open dev console)

### 6.3 Input Handling
- **Keyboard polling:** `GetAsyncKeyState` per frame
- **Toggle keys:** `F12` for menu, `CTRL+I` for aim assist
- **Noclip toggle:** `N` key to enable/disable noclip

### 6.4 Configuration
- **JSON config:** `assets/game_config.json` defines menu items per game
- **Per-game customization:** Different games get different menu items
- **Dynamic updates:** Menu items can be updated at runtime

---

## 7. Aim Assist System

### 7.1 Configuration
- **Sensitivity:** 0.0 = manual, 1.0 = instant snap
- **Sensitivity curve:** Exponential curve for smoothing
- **Key hold:** Optional aim key with hold time (e.g., right mouse button, hold 250ms)
- **Cancel on fire:** Aim assist disabled while fire key is held
- **FOV range:** Optional FOV check to restrict assistance

### 7.2 Crosshair Movement
- **Exponential smoothing:** `factor = 1 - exp(-sensitivity * dt * 60 * curve)`
- **Distance-based offset:** Optional offset based on target distance
- **Crosshair delta tracking:** Logs crosshair movement per frame for anti-cheat research

### 7.3 Noclip Integration
- **Noclip mode:** When enabled, player moves through walls
- **Noclip key:** `N` key to toggle
- **Velocity clamping:** Maximum velocity enforced

---

## 8. Noclip System

### 8.1 Purpose
- **Game testing:** Test boundaries and clipping during game development
- **Testing utility:** Allows the player to move outside the game world for testing

### 8.2 Implementation
- **Velocity override:** `velocityX`, `velocityY`, `velocityZ` modified when noclip is active
- **Continuous movement:** Player moves forward continuously at low speed
- **Clamp:** Speed limited to 50.0 to prevent runaway

### 8.3 Integration
- **Menu toggle:** `N` key activates noclip
- **Aim assist disable:** Noclip disables aim assist (mutual exclusion)

---

## 9. Anti-Cheat Detection

### 9.1 Research Tool
- **Standalone binary:** `AntiCheatResearch.exe` — separate from mod menu
- **Scan signatures:** Module names, driver names, registry keys, file paths, process names
- **Detection result:** Reports anti-cheat type, modules, details

### 9.2 Detection Methods
- **Module enumeration:** `CreateToolhelp32Snapshot` scans modules in a process
- **Driver scan:** Checks for known anti-cheat drivers
- **Registry scan:** Looks for anti-cheat registry keys
- **File path scan:** Checks for anti-cheat files on disk

### 9.3 Research Output
- **Detection report:** Anti-cheat type detected, module list, details
- **Integration:** Findings inform game architecture (input validation, server authority, etc.)

---

## 10. Build Pipeline

### 10.1 Build Scripts
| File | Purpose |
|---|---|
| `build.sh` | MinGW build (clone MinHook, configure, build) |
| `CMakeLists.txt` | CMake build configuration |
| `build/GameHook.dll` | Output DLL |
| `build/ModMenu.exe` | Output launcher binary |

### 10.2 Build Steps
1. **Clone MinHook:** Download MinHook library if not present
2. **Build MinHook:** Compile MinHook library
3. **Configure:** CMake configures the project
4. **Build:** Compile all sources into target binaries

### 10.3 Compiler
- **Toolchain:** MinGW GCC (g++)
- **Standard:** C++17
- **Flags:** `-O2` optimization, `-Wall -Wextra` warnings

---

## 11. Stability Issues & Fixes

### 11.1 Issues Found

| # | Issue | Fix |
|---|---|---|
| 1 | `VK_ALL` undefined in menu_system.hpp | Added `static constexpr int VK_ALL = 256;` |
| 2 | Duplicate `AntiCheatDetector` class in menu_system.hpp | Removed duplicate (now in separate AntiCheatResearch) |
| 3 | `menu_system.cpp` included `anticheat.hpp` which conflicted | Removed `#include "anticheat.hpp"` from menu_system.cpp |
| 4 | `fabsf` not available in MinGW UCRT | Changed to `std::abs` |
| 5 | `UnregisterClass` missing `hInstance` | Added `GetModuleHandle(nullptr)` |
| 6 | `RECT` temporary object in FillRect | Created named `RECT fillRect` variable |
| 7 | `m_state.noclipEnabled` doesn't exist | Changed to `m_state.noclipActive` |
| 8 | `m_antiCheatDetector` doesn't exist (removed in header) | Removed references in menu_system.cpp |
| 9 | Voice `MenuSystem::MenuSystem()` constructor | Renamed to correct name |
| 10 | Missing `ShowDevConsole`, `ToggleNoclip`, `ToggleAimAssist`, `ToggleAimSensitivity` | Declared in header, defined in cpp |
| 11 | `GetModuleFileNameExW` requires `<windows.h>` | Added include |
| 12 | `MODULEINFO` requires `<psapi.h>` | Added include to anti_cheat_scanner.cpp |

### 11.2 Current State
- **Files:** All source files present and accounted for
- **Headers:** Menu system, config, injector, process scanner, aim assist
- **Build:** Build pipeline works (MinGW GCC)
- **Testing:** Awaiting full test with game target

---

## 12. Future Improvements

### 12.1 Mod Menu Enhancements
- **MORE menu items:** Add more testing and debugging options
- **Configuration per game:** Better per-game customization
- **Performance tracking:** Frame rate, latency, stability metrics
- **Detection window:** Better visibility into anti-cheat presence

### 12.2 Aim Assist
- **Optimized interpolation:** Better curve for different sensitivities
- **Auto-tune:** Adjust offset based on game characteristics
- **Crosshair diagnostics:** Visualize crosshair movement

### 12.3 Noclip
- **Direction control:** Arrow keys for directional noclip
- **Speed control:** Adjustable noclip speed
- **Boundary visualization:** Show game boundaries

### 12.4 Testing
- **Automated tests:** Test the mod menu against multiple games
- **Regression tests:** Verify stability across games
- **Anti-cheat detection:** Verify detection works as expected

---

## Architecture Summary

```
ModMenu.exe (launcher/GUI)
    ├── ProcessScanner (enumerate processes, detect API)
    ├── Injector (inject DLL into target process)
    └── Config (load game_config.json)

GameHook.dll (injected into game)
    ├── HookSystem (MinHook, hook management)
    ├── AimAssist (crosshair, interpolation, delta tracking)
    ├── Noclip (velocity override, boundary testing)
    ├── OverlayMenu (menu window, input handling)
    └── AntiCheatDetection (standalone research tool)
```

---

## Notes for Next Steps

1. **Documentation:** Complete the architecture document once build is stable
2. **Testing:** Run against multiple games (Fortnite, custom shooter)
3. **Integration:** Use anti-cheat research to inform game architecture
4. **Stabilization:** Fix any runtime issues found during testing
5. **Documentation:** Keep the design notebook updated as features are added

---

// ==WindhawkMod==
// @id              virtual-desktop-hotkeys
// @name            Virtual Desktop Hotkeys (Hyprland Style)
// @description     Switch and move windows between Windows 11 virtual desktops using Win+[1-9] and Win+Shift+[1-9].
// @version         0.1.0
// @author          angelgcastillocode
// @github          https://github.com/angelgcastillocode
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lole32 -luser32
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Virtual Desktop Hotkeys (Hyprland Style)

Replicates Hyprland workspace switching and window movement on Windows 11:
- `Win + [1-9]`: Switch to virtual desktop 1..9.
- `Win + Shift + [1-9]`: Move active window to virtual desktop 1..9.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- switchFollowsWindow: false
  $name: Switch to desktop after moving window
  $description: Automatically switch to the target virtual desktop when moving a window with Win+Shift+[1-9].
*/
// ==/WindhawkModSettings==

#include <windows.h>

struct {
    bool switchFollowsWindow;
} g_settings;

void LoadSettings() {
    g_settings.switchFollowsWindow = Wh_GetIntSetting(L"switchFollowsWindow") != 0;
}

BOOL Wh_ModInit() {
    Wh_Log(L"Initializing virtual-desktop-hotkeys");
    LoadSettings();
    return TRUE;
}

void Wh_ModUninit() {
    Wh_Log(L"Uninitializing virtual-desktop-hotkeys");
}

void Wh_ModSettingsChanged() {
    Wh_Log(L"Settings changed for virtual-desktop-hotkeys");
    LoadSettings();
}

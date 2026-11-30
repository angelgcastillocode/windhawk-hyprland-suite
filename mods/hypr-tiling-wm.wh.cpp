// ==WindhawkMod==
// @id              hypr-tiling-wm
// @name            Hyprland Tiling WM
// @description     Dynamic Master-Stack window tiling with configurable gaps for Windows 11.
// @version         0.1.0
// @author          angelgcastillocode
// @github          https://github.com/angelgcastillocode
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lole32 -luser32
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Hyprland Tiling WM

Dynamic Master-Stack window tiling manager for Windows 11 with configurable inner/outer gaps.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- innerGap: 8
  $name: Inner gap (px)
  $description: Space in pixels between tiled windows.
- outerGap: 12
  $name: Outer gap (px)
  $description: Space in pixels between tiled windows and screen edges.
- masterRatio: 55
  $name: Master area ratio (%)
  $description: Percentage of screen width occupied by the master window (10-90).
*/
// ==/WindhawkModSettings==

#include <windows.h>

struct {
    int innerGap;
    int outerGap;
    int masterRatio;
} g_settings;

void LoadSettings() {
    g_settings.innerGap = Wh_GetIntSetting(L"innerGap");
    g_settings.outerGap = Wh_GetIntSetting(L"outerGap");
    g_settings.masterRatio = Wh_GetIntSetting(L"masterRatio");
}

BOOL Wh_ModInit() {
    Wh_Log(L"Initializing hypr-tiling-wm");
    LoadSettings();
    return TRUE;
}

void Wh_ModUninit() {
    Wh_Log(L"Uninitializing hypr-tiling-wm");
}

void Wh_ModSettingsChanged() {
    Wh_Log(L"Settings changed for hypr-tiling-wm");
    LoadSettings();
}

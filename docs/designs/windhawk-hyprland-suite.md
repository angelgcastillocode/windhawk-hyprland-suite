# Plan Técnico y Arquitectónico Maestro: windhawk-hyprland-suite

*   **Author:** angelgcastillocode
*   **Status:** Approved
*   **Date:** 2026-11-30

--------------------------------------------------------------------------------

## Overview

`windhawk-hyprland-suite` es una suite de tres mods independientes en C++20 compilados con Clang mediante Windhawk e inyectados en `explorer.exe` sobre Windows 11 (`x86-64`). Su propósito es llevar a Windows 11 tres funciones centrales del entorno Hyprland sin procesos residentes externos ni hooks globales de teclado (`WH_KEYBOARD_LL`):

1.  **Módulo A (`mods/virtual-desktop-hotkeys.wh.cpp` — Completado `v1.0.1` ✅)**: Intercepta en caliente `Win + [1-9]` y `Win + Shift + [1-9]` dentro de `explorer.exe` mediante un hook en `DispatchMessageW` y un motor COM sensible a `(Build, UBR)` (`NoMonitor24H2` con `SwitchDesktopAndMoveForegroundView` en slot 10 / `CreateVirtualDesktop` en slot 11 + sondeo perezoso y autorrecuperación) probado en Windows 11 26H2 (`26300.9974`), con PR abierto en `ramensoftware/windhawk-mods`.
2.  **Módulo B (`mods/hypr-tiling-wm.wh.cpp` — Completado `v1.0.0` ✅)**: Organiza las ventanas elegibles de cada monitor en el escritorio virtual activo bajo un diseño *Master-Stack* en un hilo STA dedicado con ventana `HWND_MESSAGE`, aislando opcionalmente `Alt + Tab` por escritorio virtual e incorporando controles de ventana por teclado (`Win + Shift + Q`, modo *Monocle*, minimizar, navegación de foco, flotante, ajuste de proporción) e interacción asistida con ratón (*Drag-to-Swap* y *Drag-to-Resize*).
3.  **Módulo C (`mods/hypr-app-launcher.wh.cpp` — Completado `v1.0.0` ✅)**: Ejecuta un lanzador de aplicaciones con comportamiento *Smart Toggle* (cerrada → abrir; en segundo plano o minimizada → restaurar y enfocar; enfocada → minimizar sin cerrar) preconfigurado para herramientas de uso diario (`Antigravity.exe`, `Gemini`) y slots personalizables.

Los tres mods viven en archivos `.wh.cpp` autocontenidos y separados para aislar fallos y permitir al usuario instalar o activar únicamente los módulos que requiera.

## The Problem

En Windows 11, un flujo de trabajo centrado en teclado presenta tres limitaciones estructurales frente a un compositor *tiling* como Hyprland:

1.  **Navegación secuencial entre escritorios virtuales y mezcla en `Alt + Tab`**: Windows 11 reserva `Win + [1-9]` y `Win + Shift + [1-9]` para abrir aplicaciones ancladas en la barra de tareas, obligando a recorrer escritorios secuencialmente con `Win + Ctrl + Left/Right` o usar `Win + Tab`. Además, si el filtro de `Alt + Tab` del sistema está en modo global, cambiar de ventana expone aplicaciones de otros escritorios virtuales y provoca saltos involuntarios de contexto.
2.  **Ausencia de auto-acomodo dinámico (*tiling*) y controles directos de ventana**: Las ventanas nuevas aparecen superpuestas y Snap Layouts exige intervención manual por cada ventana. Faltan atajos directos y consistentes para cerrar la ventana activa (`Win + Shift + Q`), alternar vista maximizada dentro de márgenes (*Monocle*), mover el foco en orden lógico sin tocar el ratón, e intercambiar o redimensionar la división *Master-Stack* arrastrando con el ratón sin deshacer el layout.
3.  **Falta de lanzadores dedicados con alternancia de estado (*Smart Toggle*)**: Invocar aplicaciones frecuentes mediante accesos directos estándar abre instancias duplicadas o exige buscar la ventana entre varias abiertas, mientras que cerrarla destruye el contexto de trabajo en lugar de ocultarla temporalmente.

Operar dentro de `explorer.exe` mediante Windhawk evita demonios externos y evita `WH_KEYBOARD_LL` (que añade cambios de contexto en cada pulsación del sistema y genera fricción con sistemas anti-cheat). A cambio, exige aislamiento de hilos, respaldo y restauración de ajustes del sistema, manejo defensivo de interfaces COM internas y descarga determinista en `Wh_ModUninit` para no bloquear ni derribar el proceso del Shell.

## Goals

*   **Independencia estricta entre los 3 mods**: Ningún archivo `.wh.cpp` compartirá memoria, cabeceras locales externas ni estado en tiempo de ejecución con los demás.
*   **Módulo A estable en producción (`v1.0.0`)**: Mantener la intercepción en caliente de `Win + [1-9]` y `Win + Shift + [1-9]` y el sondeo dinámico de `IVirtualDesktopManagerInternal` por `(Build, UBR)` con degradación `no-op` registrada en `Wh_Log` ante compilaciones futuras incompatibles.
*   **Aislamiento de `Alt + Tab` por escritorio virtual en el Módulo B**: Configurar `VirtualDesktopAltTabFilter = 1` en `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced` cuando `isolateAltTabPerDesktop` esté activo, notificando al Shell con `SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"TraySettings")` y restaurando el valor previo al desactivar la opción o descargar el mod.
*   **Gestión completa de ventanas por teclado y ratón en el Módulo B**: Ejecutar en el hilo STA dedicado el layout *Master-Stack* multi-monitor con compensación `DWMWA_EXTENDED_FRAME_BOUNDS`, soportando cierre protegido (`Win + Shift + Q` con registro en dos pasos `RegisterHotKey` + fallback en `DispatchMessageW`), modo *Monocle* (`Win + Alt + M`), minimización con reacomodo (`Win + Alt + N`), rotación de foco (`Win + Alt + J/K`), intercambio con Master (`Win + Alt + Enter`), modo flotante (`Win + Alt + F`), ajuste de `masterRatio` (`Win + Alt + H/L`), pausa global (`Win + Alt + T`), *Drag-to-Swap* y *Drag-to-Resize*.
*   **Lanzamiento *Smart Toggle* no destructivo en el Módulo C**: Proveer 4 slots configurables en `hypr-app-launcher.wh.cpp` que localicen ventanas existentes por nombre de proceso y/o subcadena de título para abrirlas, restaurarlas/enfocarlas o minimizarlas según su estado actual, combinando `RegisterHotKey` sobre `HWND_MESSAGE` con intercepción de respaldo en `DispatchMessageW` para atajos con `MOD_WIN` retenidos por `explorer.exe`.
*   **Descarga determinista en `Wh_ModUninit`**: Liberar hooks de funciones, `SetWinEventHook`, timers, hotkeys, ventanas `HWND_MESSAGE`, hilos secundarios y referencias COM sin fugas ni punteros colgantes tras múltiples ciclos de recompilación en Windhawk.

## Non-Goals

*   **Sin soporte para Windows 10 ni arquitecturas de 32 bits / ARM64 en esta versión**: La suite apunta únicamente a Windows 11 `x86-64` (builds `22000`, `22621`, `22631`, `26100+`, `26300+`).
*   **Sin árboles BSP arbitrarios ni reemplazo de animaciones DWM**: El Módulo B implementa únicamente los modos *Master-Stack* y *Monocle* por monitor.
*   **Conservación explícita de barras de título nativas (`WS_CAPTION`)**: El Módulo B **no** remueve `WS_CAPTION` en las ventanas acopladas. Las aplicaciones modernas en Windows 11 emplean *Client-Side Decorations* (CSD) integradas en el marco extendido de DWM —incluyendo navegadores basados en Chromium (Chrome, Edge), Windows Terminal, aplicaciones Electron/VS Code como Antigravity y el Explorador de Archivos (`CabinetWClass`)—; eliminar `WS_CAPTION` rompe el renderizado de sus pestañas superiores, inutiliza los controles internos de ventana, altera `WM_NCCALCSIZE` y elimina el redondeo nativo de esquinas de Windows 11.
*   **Sin manipulación de ventanas ejecutadas como Administrador (*High Integrity*)**: Por User Interface Privilege Isolation (UIPI), `explorer.exe` (*Medium Integrity*) no puede reposicionar, cerrar con `WM_CLOSE` ni restaurar ventanas elevadas; los módulos detectan esta condición y omiten dichas ventanas sin elevar privilegios.
*   **Sin hooks globales `WH_KEYBOARD_LL`**: Ninguno de los tres módulos instalará ganchos de teclado de bajo nivel.

## Decisiones Arquitectónicas Aprobadas (Cierre de Open Questions)

1.  **D1 (Implementada en `v1.0.0`) — Módulo A: Intercepción `DispatchMessageW` y sondeo COM `(Build, UBR)` sin dependencias externas**:
    *   En [virtual-desktop-hotkeys.wh.cpp](../../mods/virtual-desktop-hotkeys.wh.cpp), `Wh_SetFunctionHook` intercepta `user32.dll!DispatchMessageW` con un *fast-path* atómico (`std::atomic<bool>` con `memory_order_relaxed`) que descarta en dos comparaciones cualquier mensaje distinto de `WM_HOTKEY` o ajeno a `MOD_WIN` / `MOD_WIN | MOD_SHIFT` sobre `'1'..'9'`.
    *   En `Wh_ModInit`, el mod lee `CurrentBuildNumber` y `UBR` del Registro, selecciona la familia de vtable (`WithMonitor` para `< 22621.2215`, `NoMonitor` para `22621.2215+`, `22631`, `26100+` y `26300+`), y ejecuta un sondeo activo (`GetCount` + `GetDesktops` + `GetAt(0, iidDesktop, ...)`) usando clases RAII propias (`ComPtr<T>` y `ScopedComInit`, prescindiendo de `<wrl/client.h>` y `-luuid`). Probado en Windows 11 26H2 (`26300.9974`).
2.  **D2 (Aprobada) — Módulo B: Hilo STA dedicado, registro en dos pasos para cierre, controles completos e interacción con ratón**:
    *   `mods/hypr-tiling-wm.wh.cpp` ejecuta un hilo trabajador STA dedicado con ventana `HWND_MESSAGE`, `SetWinEventHook(WINEVENT_OUTOFCONTEXT)` (omitiendo `WINEVENT_SKIPOWNPROCESS` para recibir eventos de `CabinetWClass` mientras la Etapa 3 descarta clases propias del Shell) y `RegisterHotKey` para los atajos `Win + Alt + [Enter/M/N/J/K/F/H/L/T]`.
    *   Para el atajo de cierre (`Win + Shift + Q` por defecto), el Módulo B aplica un **registro en dos pasos**: primero intenta `RegisterHotKey` sobre `g_msgHwnd` en el hilo STA; si devuelve `ERROR_HOTKEY_ALREADY_REGISTERED` (por ejemplo, si el usuario reconfigura el atajo a una combinación reservada por `explorer.exe` como `Win + Q`), registra ese par `(modifiers, vk)` en un filtro ligero sobre `DispatchMessageW` que consume el `WM_HOTKEY` del Shell y publica `PostMessageW(g_msgHwnd, WM_APP_CLOSE_ACTIVE, 0, 0)` al hilo STA, protegiendo siempre `Shell_TrayWnd`, `Shell_SecondaryTrayWnd`, `Progman` y `WorkerW`.
    *   En `EVENT_SYSTEM_MOVESIZESTART` se captura el rectángulo inicial de la ventana acoplada y en `EVENT_SYSTEM_MOVESIZEEND` se discrimina entre desplazamiento (*Drag-to-Swap* por punto central sobre otra ventana acoplada del mismo monitor) y redimensionamiento de borde (*Drag-to-Resize* del borde derecho de Master o borde izquierdo del Stack para recalcular `masterRatio`).
3.  **D3 (Aprobada) — Módulo C: Lanzador `hypr-app-launcher.wh.cpp` con registro híbrido y *Smart Toggle***:
    *   `mods/hypr-app-launcher.wh.cpp` utiliza una `HWND_MESSAGE` dedicada en su propio hilo para registrar atajos libres (`Win + Alt + A`, `Win + Alt + G`, etc.) mediante `RegisterHotKey`, combinada con un hook en `DispatchMessageW` que solo intercepta aquellos slots cuyo `RegisterHotKey` haya fallado con `ERROR_HOTKEY_ALREADY_REGISTERED` por pertenecer a `explorer.exe` (como `Win + Q`).
    *   El algoritmo *Smart Toggle* inspecciona ventanas visibles de nivel superior por nombre de ejecutable y/o subcadena de título: si no existe coincidencia, lanza el comando con `ShellExecuteW`; si existe y no tiene el foco, restaura si está minimizada (`SW_RESTORE`) y llama a `SetForegroundWindow`; si ya tiene el foco y `minimizeOnRefocus == true`, minimiza con `ShowWindowAsync(targetHwnd, SW_MINIMIZE)` sin cerrar el proceso.

## Critical User Journeys (CUJs)

### CUJ 1: Cambio directo de escritorio virtual con `Win + [1-9]` (Módulo A)

*   **Given**: `virtual-desktop-hotkeys` (`v1.0.0`) está activo en `explorer.exe`, existen 2 escritorios virtuales y `autoCreateDesktops = true`.
*   **When**: El usuario presiona `Win + 4`.
*   **Then**: El hook en `DispatchMessageW` intercepta `WM_HOTKEY`, suprime la apertura de la cuarta aplicación de la barra de tareas, crea los escritorios 3 y 4 mediante `CreateVirtualDesktop`, y cambia al escritorio 4 con `SwitchDesktop`.

### CUJ 2: Envío de ventana activa a otro escritorio con `Win + Shift + [1-9]` (Módulo A)

*   **Given**: El usuario tiene enfocada una ventana estándar en el escritorio 1 y `switchFollowsWindow = true`.
*   **When**: El usuario presiona `Win + Shift + 2`.
*   **Then**: El mod valida que `GetForegroundWindow()` no sea una ventana protegida del Shell, obtiene su `IApplicationView` con `GetViewForHwnd`, la mueve al escritorio 2 con `MoveViewToDesktop`, y cambia la vista activa al escritorio 2.

### CUJ 3: Auto-acomodo *Master-Stack* multi-monitor y `Alt + Tab` aislado (Módulo B)

*   **Given**: `hypr-tiling-wm` está activo con `isolateAltTabPerDesktop = true`, `innerGap = 8`, `outerGap = 12` y `masterRatio = 55` en un equipo con 2 monitores y ventanas abiertas en los escritorios virtuales 1 y 2.
*   **When**: Se abren 3 ventanas elegibles en el Monitor 1 dentro del escritorio 2 y el usuario presiona `Alt + Tab`.
*   **Then**: El Monitor 1 acomoda la ventana Master al 55% izquierdo y apila las 2 secundarias al 45% derecho compensando `DWMWA_EXTENDED_FRAME_BOUNDS`, mientras que el selector `Alt + Tab` nativo muestra únicamente las ventanas abiertas en el escritorio 2.

### CUJ 4: Controles de ventana por teclado: Foco, *Monocle*, Minimizar y Cerrar (Módulo B)

*   **Given**: Existen 3 ventanas acopladas en el monitor actual y la primera ventana del Stack tiene el foco.
*   **When**: El usuario presiona `Win + Alt + J` (siguiente ventana), luego `Win + Alt + M` (alternar *Monocle*), luego `Win + Alt + M` nuevamente, y finalmente `Win + Shift + Q`.
*   **Then**: El foco pasa a la siguiente ventana acoplada del monitor sin usar el ratón; al activar *Monocle*, esa ventana ocupa el 100% del área útil del monitor respetando `outerGap`; al desactivar *Monocle*, vuelve al layout *Master-Stack*; al presionar `Win + Shift + Q`, la ventana enfocada recibe `WM_CLOSE` y las dos restantes se redistribuyen ocupando el espacio liberado.

### CUJ 5: Interacción asistida con ratón (*Drag-to-Swap* y *Drag-to-Resize*) (Módulo B)

*   **Given**: Un monitor tiene 1 ventana Master y 2 ventanas en el Stack con `masterRatio = 55`.
*   **When**: El usuario arrastra la barra de título de la segunda ventana del Stack y la suelta sobre la ventana Master; posteriormente arrastra el borde derecho de la nueva ventana Master hasta cubrir el 65% del ancho útil.
*   **Then**: En el primer `EVENT_SYSTEM_MOVESIZEEND`, ambas ventanas intercambian sus posiciones en `orderedWindows` y se reajustan al layout; en el segundo `EVENT_SYSTEM_MOVESIZEEND`, el `masterRatio` de ese monitor se actualiza a `65` (acotado a `10..90`) y las ventanas del Stack se redimensionan al 35% restante.

### CUJ 6: Lanzamiento rápido con *Smart Toggle* de Antigravity y Gemini (Módulo C)

*   **Given**: `hypr-app-launcher` está activo con `minimizeOnRefocus = true`, Slot 1 (`Win + Alt + A` → `Antigravity.exe`) y Slot 2 (`Win + Alt + G` → `https://gemini.google.com`, `matchTitle = "Gemini"`), y `Antigravity.exe` está cerrado.
*   **When**: El usuario presiona `Win + Alt + A` tres veces: primero con la app cerrada, segundo cuando la ventana de Antigravity ya está abierta y enfocada, y tercero estando recién minimizada.
*   **Then**: La primera pulsación ejecuta `Antigravity.exe` vía `ShellExecuteW`; la segunda detecta que ya es `GetForegroundWindow()` y la minimiza con `ShowWindowAsync(hwnd, SW_MINIMIZE)` conservando su sesión; la tercera detecta `IsIconic(hwnd)`, la restaura con `SW_RESTORE` y le devuelve el foco con `SetForegroundWindow`.

### CUJ 7: Recarga o desactivación en caliente en Windhawk (`Wh_ModUninit`)

*   **Given**: Los tres mods están cargados simultáneamente dentro de `explorer.exe`.
*   **When**: El usuario edita ajustes, recompila o desactiva cualquiera de los tres mods en Windhawk.
*   **Then**: `Wh_ModUninit` restaura ajustes del sistema modificados (como `VirtualDesktopAltTabFilter` en el Módulo B), cancela timers, desregistra `SetWinEventHook` y `RegisterHotKey`, cierra los hilos secundarios con `WaitForSingleObject`, retira hooks de `DispatchMessageW` y descarga la DLL sin congelar ni reiniciar `explorer.exe`.

--------------------------------------------------------------------------------

## Technical Plan (Architecture)

### 1. Arquitectura del Módulo A: `mods/virtual-desktop-hotkeys.wh.cpp` (Completado `v1.0.0`)

#### 1.1 Modelo de Hilos y Flujo de Intercepción Win32

`explorer.exe` registra al inicio de sesión los atajos de barra de tareas (`Win + 1..9`, `Win + Shift + 1..9`, etc.) sobre su ventana `Shell_TrayWnd` en el hilo UI principal (apartamento COM **STA**). Al presionar cualquiera de esas combinaciones, el kernel deposita `WM_HOTKEY` en esa cola y el bucle del Shell invoca `DispatchMessageW(&msg)`.

```mermaid
sequenceDiagram
    participant User as Usuario (Teclado)
    participant Kernel as Win32k (WM_HOTKEY)
    participant Hook as Hook DispatchMessageW (Mod A)
    participant COM as VirtualDesktopSession (CLSID_ImmersiveShell)
    participant Tray as Shell_TrayWnd (Barra de tareas)

    User->>Kernel: Presiona Win + [1-9] o Win + Shift + [1-9]
    Kernel->>Hook: DispatchMessageW(lpMsg) en hilo STA de explorer.exe
    alt lpMsg->message != WM_HOTKEY o modificadores distintos de Win / Win+Shift
        Hook->>Tray: DispatchMessageW_Original(lpMsg)
    else WM_HOTKEY con MOD_WIN (+ opcional MOD_SHIFT) y VK '1'..'9'
        Hook->>COM: Asegurar escritorio destino N (1-indexed -> 0-indexed)
        alt MOD_SHIFT presente (Mover ventana activa)
            Hook->>COM: GetForegroundWindow() -> GetViewForHwnd() -> MoveViewToDesktop()
            opt switchFollowsWindow == true
                Hook->>COM: SwitchDesktop(targetDesktop)
            end
        else Solo MOD_WIN (Cambiar escritorio)
            Hook->>COM: SwitchDesktop(targetDesktop)
        end
        Hook-->>Kernel: Retorna 0 (consume mensaje, bloquea barra de tareas)
    end
```

*   **Filtro en `DispatchMessageW_Hook(const MSG* lpMsg)`**:
    1.  Si `!lpMsg || lpMsg->message != WM_HOTKEY`, delega inmediatamente a `DispatchMessageW_Original(lpMsg)`.
    2.  Si `g_activeProfile.layout == VtableLayout::Unsupported`, delega a `DispatchMessageW_Original(lpMsg)`.
    3.  Extrae `UINT modifiers = LOWORD(lpMsg->lParam) & ~MOD_NOREPEAT;` y `UINT vk = HIWORD(lpMsg->lParam);`.
    4.  Solo intercepta cuando `vk >= '1' && vk <= '9'` y `(modifiers == MOD_WIN || modifiers == (MOD_WIN | MOD_SHIFT))`, dejando intactos `MOD_CONTROL` y `MOD_ALT`.
    5.  Ejecuta la sesión COM en el mismo hilo STA y retorna `0` para suprimir el lanzamiento de aplicaciones ancladas en la barra de tareas.

#### 1.2 Resolución Dinámica `(Build, UBR)` e Interacción COM/RAII (`v1.0.0`)

La API pública `IVirtualDesktopManager::MoveWindowToDesktop` devuelve `E_ACCESSDENIED` para ventanas de otros procesos; por ello [virtual-desktop-hotkeys.wh.cpp](../../mods/virtual-desktop-hotkeys.wh.cpp) consume `CLSID_ImmersiveShell` (`{C2F03A33-21F5-47FA-B4BB-156362A2F239}`), `IApplicationViewCollection` (`{1841C6D7-4F9D-42C0-AF41-8747538F10E5}`) y `CLSID_VirtualDesktopManagerInternal` (`{C5E0CDCA-7B6E-41B2-9FC4-D93975CC467B}`).

| Perfil | Rango `(Build, UBR)` | `IID_IVirtualDesktopManagerInternal` sondeados | `IID_IVirtualDesktop` sondeados | Layout de Vtable |
| :--- | :--- | :--- | :--- | :--- |
| **V1 (21H2 / 22H2 inicial)** | `22000.*` o `22621` con `UBR < 2215` | `{B2F925B9-5A0F-4D2E-9F4D-2B1507593C10}` | `{536D3495-...}`, `{3F07F4BE-...}` | `WithMonitor` (recibe `HMONITOR` como primer parámetro). |
| **V2 (22H2 UBR 2215+ / 23H2)** | `22621` con `UBR >= 2215` o `22631.*` | `{53F5CA0B-...}`, `{A3175F2D-...}`, `{F31574D6-...}` | `{3F07F4BE-...}`, `{536D3495-...}` | `NoMonitor` (sin parámetro `HMONITOR`). |
| **V3 (24H2 / 25H2 / 26H2)** | `>= 26100` (validado en `26300.9974`) | `{53F5CA0B-...}`, `{A3175F2D-...}`, `{F31574D6-...}` | `{3F07F4BE-...}`, `{536D3495-...}` | `NoMonitor` (sin parámetro `HMONITOR`). |

*   **Encapsulamiento RAII sin cabeceras externas**: `ComPtr<T>` y `ScopedComInit` están definidos dentro del propio archivo para no depender de `<wrl/client.h>` ni `-luuid` en el entorno Clang de Windhawk. Ningún puntero COM persiste entre pulsaciones.

---

### 2. Arquitectura del Módulo B: `mods/hypr-tiling-wm.wh.cpp`

#### 2.1 Modelo de Hilos, `HWND_MESSAGE`, `Alt + Tab` Aislado y Registro de Atajos en Dos Pasos

Todo el estado de ventanas y monitores vive en un hilo STA dedicado (`g_workerThread`), complementado únicamente por un filtro atómico de respaldo en `DispatchMessageW` en caso de que el atajo de cierre colisione con un atajo propio de `explorer.exe`:

```mermaid
flowchart TD
    Init["Wh_ModInit()"] --> AltTab["Respaldar y aplicar VirtualDesktopAltTabFilter = 1 + SendNotifyMessageW(WM_SETTINGCHANGE)"]
    Init --> HookDisp["Instalar DispatchMessageW_Hook (activo solo si RegisterHotKey de cierre devuelve ALREADY_REGISTERED)"]
    Init -->|CreateThread| Thread["Hilo STA Dedicado (CoInitializeEx STA)"]
    Thread --> MsgWnd["Crear HWND_MESSAGE + Instanciar IVirtualDesktopManager"]
    MsgWnd --> Hooks["SetWinEventHook (OUTOFCONTEXT) + RegisterHotKey (Win+Shift+Q y Win+Alt+Enter/M/N/J/K/F/H/L/T)"]
    Hooks --> Loop["Bucle GetMessageW / DispatchMessageW"]

    WinEvents["WinEvents (CREATE/DESTROY/SHOW/HIDE/CLOAK/MINIMIZE/FOREGROUND/MOVESIZE)"] -->|Callback en Hilo STA| FilterEvt["Pre-filtro (OBJID_WINDOW, !isApplyingLayout)"]
    FilterEvt -->|MOVESIZESTART| StartDrag["Guardar DragSession (startFrame, startMon); isUserMoveSizing = true; KillTimer"]
    FilterEvt -->|MOVESIZEEND| EndDrag["isUserMoveSizing = false; Evaluar Drag-to-Resize o Drag-to-Swap; SetTimer(debounceMs)"]
    FilterEvt -->|Ciclo de vida| Debounce["SetTimer(hwndMsg, TIMER_RETILE, debounceMs)"]

    HookDisp -->|WM_HOTKEY reservado por Shell| PostClose["PostMessageW(hwndMsg, WM_APP_CLOSE_ACTIVE, 0, 0)"]
    PostClose --> Loop
    Loop -->|WM_TIMER (TIMER_RETILE)| Retile["Recalcular Layout Master-Stack o Monocle por Monitor"]
    Loop -->|WM_HOTKEY / WM_APP_CLOSE_ACTIVE| Cmd["Ejecutar Comando de Ventana (Close / Monocle / Minimize / Focus J-K / Swap / Float / Ratio / Pause)"]
    Cmd --> Retile
    Loop -->|WM_APP_RELOAD_SETTINGS| Reload["Sincronizar Alt+Tab + Re-registrar Hotkeys + Retile"]
    Loop -->|WM_APP_SHUTDOWN (Wh_ModUninit)| Cleanup["KillTimer + UnhookWinEvent + UnregisterHotKey + DestroyWindow + CoUninitialize"]
```

*   **Aislamiento nativo de `Alt + Tab` por escritorio virtual**:
    1.  Al iniciar (`Wh_ModInit`), se lee `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced\VirtualDesktopAltTabFilter` (`REG_DWORD`) y se guarda en `g_prevAltTabState { bool existed; DWORD value; bool modifiedByMod; }`.
    2.  Si `isolateAltTabPerDesktop == true` y el valor actual no es `1`, se escribe `DWORD val = 1` con `RegSetKeyValueW`, se marca `modifiedByMod = true` y se emite `SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"TraySettings"))`. Se utiliza `SendNotifyMessageW` (asíncrono) en lugar de `SendMessageW` para impedir que otra ventana colgada en el escritorio bloquee a `explorer.exe`.
    3.  Si el usuario cambia `isolateAltTabPerDesktop` a `false` en `Wh_ModSettingsChanged` o descarga el mod en `Wh_ModUninit`, y `modifiedByMod == true`, se restaura `g_prevAltTabState.value` (o se elimina el valor con `RegDeleteKeyValueW` si no existía) y se vuelve a notificar `L"TraySettings"`.

*   **Tabla de Atajos de Gestión de Ventanas (Módulo B)**:

| Atajo por defecto | Mecanismo de Registro | Acción en el Hilo STA Dedicado |
| :--- | :--- | :--- |
| `Win + Shift + Q` | **Dos pasos**: `RegisterHotKey(g_msgHwnd, ...)` primero; si falla con `ERROR_HOTKEY_ALREADY_REGISTERED`, activa intercepción atómica en `DispatchMessageW_Hook` → `WM_APP_CLOSE_ACTIVE`. | Obtiene `fgHwnd = GetForegroundWindow()`, descarta clases protegidas del Shell (`Shell_TrayWnd`, `Shell_SecondaryTrayWnd`, `Progman`, `WorkerW`, `CoreWindow` de `explorer.exe`) y ventanas elevadas (UIPI), y envía `PostMessageW(fgHwnd, WM_CLOSE, 0, 0)`. |
| `Win + Alt + M` | `RegisterHotKey` en `g_msgHwnd` | Alterna modo *Monocle* en el `MonitorState` de la ventana enfocada: si `monocleHwnd == fgHwnd`, limpia `monocleHwnd` y restaura *Master-Stack*; en caso contrario, asigna `monocleHwnd = fgHwnd` y expande la ventana al 100% del área útil respetando `outerGap`. |
| `Win + Alt + N` | `RegisterHotKey` en `g_msgHwnd` | Valida que `fgHwnd` no sea ventana del Shell y ejecuta `ShowWindowAsync(fgHwnd, SW_MINIMIZE)`; el evento `EVENT_SYSTEM_MINIMIZESTART` purga la ventana del layout activo y redistribuye las restantes. |
| `Win + Alt + Enter` | `RegisterHotKey` en `g_msgHwnd` | Intercambia `fgHwnd` con `orderedWindows[0]` (Master) del monitor actual. Si `fgHwnd` ya es `[0]` y `orderedWindows.size() >= 2`, la intercambia con `orderedWindows[1]`. |
| `Win + Alt + J` | `RegisterHotKey` en `g_msgHwnd` | Mueve el foco a la siguiente ventana acoplada del monitor actual (`(idx + 1) % N`) con `SetForegroundWindow`. Si el monitor está en *Monocle*, transfiere `monocleHwnd` a la nueva ventana enfocada. |
| `Win + Alt + K` | `RegisterHotKey` en `g_msgHwnd` | Mueve el foco a la ventana acoplada anterior del monitor actual (`(idx + N - 1) % N`) con `SetForegroundWindow`. Si el monitor está en *Monocle*, transfiere `monocleHwnd` a la nueva ventana enfocada. |
| `Win + Alt + F` | `RegisterHotKey` en `g_msgHwnd` | Inserta o retira `fgHwnd` de `g_manualFloatingHwnds` y recalcula el layout del monitor. |
| `Win + Alt + H` / `L` | `RegisterHotKey` en `g_msgHwnd` | Resta o suma `ratioStep` al `masterRatio` del monitor actual (acotado a `10..90`) y recalcula el layout. |
| `Win + Alt + T` | `RegisterHotKey` en `g_msgHwnd` | Alterna globalmente `g_tilingEnabled` en caliente. |

#### 2.2 Pipeline de Filtrado Estricto de Elegibilidad (9 Etapas)

Al expirar `TIMER_RETILE` (`debounceMs`, 40 ms por defecto), `EnumWindows` evalúa cada `HWND` de menor a mayor costo:

1.  **Visibilidad y estado no minimizado**: `IsWindow(hwnd) && IsWindowVisible(hwnd) && !IsIconic(hwnd)`.
2.  **Ventana raíz sin propietario**: `GetAncestor(hwnd, GA_ROOT) == hwnd && GetWindow(hwnd, GW_OWNER) == nullptr` (excluye modales y diálogos hijos).
3.  **Exclusión de clases del Shell**: Descarta `Progman`, `WorkerW`, `Shell_TrayWnd`, `Shell_SecondaryTrayWnd`, `Windows.UI.Core.CoreWindow` sueltas, `XamlExplorerHostIslandWindow` y menús `#32768`, permitiendo `CabinetWClass` (Explorador de Archivos).
4.  **Estilos de ventana (`GWL_STYLE` / `GWL_EXSTYLE`)**: Exige `WS_CAPTION` y `WS_THICKFRAME`; descarta `WS_CHILD`, `WS_DISABLED`, `WS_POPUP` sin marco redimensionable, `WS_EX_TOOLWINDOW` y `WS_EX_NOACTIVATE`.
5.  **No oculta por DWM (*Cloaked*)**: `DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))` con `cloaked == 0`.
6.  **Escritorio virtual actual**: `IVirtualDesktopManager::IsWindowOnCurrentVirtualDesktop(hwnd, &onCurrent)` con `onCurrent == TRUE`.
7.  **Exclusión de pantalla completa real**: Si la ventana cubre exactamente `mi.rcMonitor` sin bordes de título visibles (videojuego o reproductor fullscreen), se omite. Si está maximizada (`IsZoomed(hwnd)`) y no es flotante, se restaura con `ShowWindowAsync(hwnd, SW_RESTORE)` antes de acomodarla.
8.  **Flotantes manuales y lista negra de ejecutables (incluyendo UWP)**: Excluye `g_manualFloatingHwnds` y compara el ejecutable del proceso contra `excludedProcesses` (resolviendo el PID hijo `Windows.UI.Core.CoreWindow` cuando el host es `ApplicationFrameHost.exe`).
9.  **Filtro UIPI (Administrador / High Integrity)**: Cualquier `ERROR_ACCESS_DENIED` en `OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION)` u `OpenProcessToken`, o `TokenIntegrityLevel >= SECURITY_MANDATORY_HIGH_RID`, descarta la ventana de forma silenciosa.

#### 2.3 Cálculo Geométrico *Master-Stack*, Modo *Monocle* y Compensación DWM

Para cada `MonitorState` (`orderedWindows`, `masterRatio`, `HWND monocleHwnd`):

1.  **Área útil**: Con `W = mi.rcWork` y `go = outerGap`:
    *   `usableLeft = W.left + go`, `usableTop = W.top + go`
    *   `usableWidth = (W.right - W.left) - 2 * go`, `usableHeight = (W.bottom - W.top) - 2 * go`
2.  **Modo *Monocle* (`monocleHwnd != nullptr`)**:
    *   Si `monocleHwnd` dejó de estar en `orderedWindows` (se cerró, minimizó, movió a otro escritorio o marcó como flotante), se restablece `monocleHwnd = nullptr` y se pasa al modo *Master-Stack*.
    *   Mientras `monocleHwnd` sea válida, su rectángulo objetivo es `(usableLeft, usableTop, usableWidth, usableHeight)` y se aplica `SetWindowPos` con `HWND_TOP` (sin `SWP_NOZORDER`) para situarla por encima de las demás ventanas acopladas del monitor sin minimizar ni alterar el orden de `orderedWindows`.
3.  **Modo *Master-Stack* (`monocleHwnd == nullptr`)**:
    *   **`N == 1`**: `orderedWindows[0]` ocupa `(usableLeft, usableTop, usableWidth, usableHeight)`.
    *   **`N >= 2`**: Con `gi = innerGap` y `ratio = clamp(masterRatio, 10, 90) / 100.0`:
        *   Master (`[0]`): `(usableLeft, usableTop, masterWidth, usableHeight)` donde `masterWidth = static_cast<int>((usableWidth - gi) * ratio)`.
        *   Stack (`[1..N-1]`, `S = N - 1`): `stackLeft = usableLeft + masterWidth + gi`, `stackWidth = usableWidth - masterWidth - gi`, altura base `(usableHeight - (S - 1) * gi) / S` (la última ventana absorbe el residuo entero).
4.  **Compensación DWM y aplicación asíncrona**:
    *   Se compensa la diferencia entre `GetWindowRect` y `DWMWA_EXTENDED_FRAME_BOUNDS` en los 4 bordes y se invoca `SetWindowPos(..., SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_ASYNCWINDOWPOS | (isMonocleTarget ? 0 : SWP_NOZORDER))` bajo la bandera `g_isApplyingLayout = true` con enfriamiento de 30 ms (`TIMER_COOLDOWN`).

#### 2.4 Interacción con Ratón: *Drag-to-Swap* y *Drag-to-Resize* (`MOVESIZESTART` / `MOVESIZEEND`)

Para distinguir con exactitud entre arrastrar una ventana para intercambiarla y arrastrar un borde compartido para cambiar `masterRatio` (teniendo en cuenta que en Win32 arrastrar el borde izquierdo de una ventana del Stack modifica su coordenada `left` mientras `right` queda fijo):

1.  **Captura inicial en `EVENT_SYSTEM_MOVESIZESTART(hwnd)`**:
    *   Si `hwnd` pertenece a `orderedWindows` de algún `MonitorState`, se guarda `g_dragSession = { hwnd, hMon, idx, startFrame (DWMWA_EXTENDED_FRAME_BOUNDS), valid = true }`, se activa `g_isUserMoveSizing = true` y se cancela `TIMER_RETILE`.
2.  **Reconciliación en `EVENT_SYSTEM_MOVESIZEEND(hwnd)`**:
    *   Se restablece `g_isUserMoveSizing = false`. Si `g_dragSession.valid && g_dragSession.hwnd == hwnd`, se consulta el nuevo `endFrame` (`DWMWA_EXTENDED_FRAME_BOUNDS`) y `endMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)`.
    *   Sea `startW = startFrame.right - startFrame.left`, `endW = endFrame.right - endFrame.left` y umbral `kResizeThresholdPx = 4`:
    *   **Rama A — *Drag-to-Resize* (`endMon == startMon`, `orderedWindows.size() >= 2`, `monocleHwnd == nullptr` y `std::abs(endW - startW) > kResizeThresholdPx`)**:
        *   *Si `hwnd == orderedWindows[0]` (Master)* y se arrastró su **borde derecho** (`std::abs(endFrame.left - startFrame.left) <= kResizeThresholdPx` y `std::abs(endFrame.right - startFrame.right) > kResizeThresholdPx`):
            *   `newMasterWidth = endFrame.right - usableLeft`
            *   `monState.masterRatio = std::clamp(static_cast<int>(std::lround(100.0 * newMasterWidth / std::max(1, usableWidth - innerGap))), 10, 90)`
        *   *Si `hwnd` es una ventana del **Stack** (`idx >= 1`)* y se arrastró su **borde izquierdo** (`std::abs(endFrame.right - startFrame.right) <= kResizeThresholdPx` y `std::abs(endFrame.left - startFrame.left) > kResizeThresholdPx`):
            *   `newMasterWidth = (endFrame.left - innerGap) - usableLeft`
            *   `monState.masterRatio = std::clamp(static_cast<int>(std::lround(100.0 * newMasterWidth / std::max(1, usableWidth - innerGap))), 10, 90)`
    *   **Rama B — *Drag-to-Swap* (`endMon == startMon` y `std::abs(endW - startW) <= kResizeThresholdPx`)**:
        *   Se obtiene el punto de suelta `POINT ptDrop` con `GetCursorPos(&ptDrop)` (con respaldo al centro geométrico de `endFrame`).
        *   Se busca en `orderedWindows` del mismo monitor otra ventana `targetHwnd != hwnd` cuyo rectángulo visible `targetFrame` (`DWMWA_EXTENDED_FRAME_BOUNDS`) contenga a `ptDrop` (`PtInRect(&targetFrame, ptDrop)`).
        *   Si existe coincidencia en `dstIdx`, se ejecuta `std::swap(monState.orderedWindows[srcIdx], monState.orderedWindows[dstIdx])`.
    *   Se limpia `g_dragSession.valid = false` y se programa `SetTimer(g_msgHwnd, TIMER_RETILE, debounceMs, nullptr)` para alinear todas las ventanas al nuevo orden o proporción.

---

### 3. Arquitectura del Módulo C: `mods/hypr-app-launcher.wh.cpp`

#### 3.1 Modelo de Hilos e Intercepción Híbrida (`RegisterHotKey` + `DispatchMessageW`)

`mods/hypr-app-launcher.wh.cpp` evita `WH_KEYBOARD_LL` combinando un hilo dedicado con ventana `HWND_MESSAGE` (`g_launcherMsgHwnd`) para atajos libres (`Win + Alt + A`, `Win + Alt + G`, etc.) y un hook ligero en `DispatchMessageW` activo únicamente para slots cuyo atajo pertenezca ya a `explorer.exe` (como `Win + Q` o `Win + Enter` si están ocupados por el Shell):

```mermaid
sequenceDiagram
    participant User as Usuario (Teclado)
    participant Disp as DispatchMessageW_Hook (Hilo UI explorer.exe)
    participant Worker as Hilo Launcher (HWND_MESSAGE)
    participant Win32 as EnumWindows / ShellExecuteW / DWM

    Note over Disp,Worker: En Wh_ModInit / Reload: cada Slot 1..4 intenta RegisterHotKey en HWND_MESSAGE;<br/>solo si devuelve ERROR_HOTKEY_ALREADY_REGISTERED se activa en la tabla de DispatchMessageW_Hook.

    alt Slot registrado vía RegisterHotKey (ej. Win + Alt + A)
        User->>Worker: WM_HOTKEY directo en HWND_MESSAGE
    else Slot interceptado en Shell (ej. Win + Q)
        User->>Disp: WM_HOTKEY en hilo UI de explorer.exe
        Disp->>Disp: AllowSetForegroundWindow(GetCurrentProcessId())
        Disp->>Worker: PostMessageW(g_launcherMsgHwnd, WM_APP_TRIGGER_SLOT, slotIdx, 0)
        Disp-->>User: Retorna 0 (bloquea acción nativa del Shell)
    end

    Worker->>Win32: Buscar HWND elegible por matchExe y/o matchTitle
    alt No existe instancia abierta
        Worker->>Win32: ShellExecuteW(nullptr, "open", target, args, nullptr, SW_SHOWNORMAL)
    else Existe instancia y GetForegroundWindow() != targetHwnd
        opt IsIconic(targetHwnd)
            Worker->>Win32: ShowWindowAsync(targetHwnd, SW_RESTORE)
        end
        Worker->>Win32: SetForegroundWindow(targetHwnd) (fallback SwitchToThisWindow)
    else Existe instancia y GetForegroundWindow() == targetHwnd
        opt minimizeOnRefocus == true
            Worker->>Win32: ShowWindowAsync(targetHwnd, SW_MINIMIZE)
        end
    end
```

*   **Parser de atajos y tabla libre de bloqueos**:
    *   Cada slot acepta una cadena legible (ej. `"Win+Alt+A"`, `"Win+Shift+Enter"`, `"Win+Q"`, o `""` para desactivar el slot), convirtiendo tokens `Win` (`MOD_WIN`), `Alt` (`MOD_ALT`), `Ctrl` (`MOD_CONTROL`), `Shift` (`MOD_SHIFT`) y tecla final (`A-Z`, `0-9`, `F1-F24`, `Enter`, `Space`, `Tab`, `Esc`).
    *   `g_hasShellIntercepts` (`std::atomic<bool>`) permite que `DispatchMessageW_Hook` retorne en dos instrucciones cuando todos los slots configurados se registraron directamente con `RegisterHotKey` en `g_launcherMsgHwnd`.
    *   Jamás se invoca `ShellExecuteW` ni `EnumWindows` dentro de `DispatchMessageW_Hook`: toda búsqueda de procesos y apertura de ejecutables/URLs ocurre en el hilo trabajador de `g_launcherMsgHwnd` para no introducir pausas de disco en el hilo UI de `explorer.exe`.

#### 3.2 Algoritmo *Smart Toggle* y Reglas de Coincidencia

Para un slot disparado `(target, args, matchExe, matchTitle)`:

1.  **Deducción de criterio de búsqueda**:
    *   Si `matchExe` está vacío y `target` no es una URL (`http://`, `https://`, protocolos URI) y termina en `.exe`, se extrae automáticamente el nombre de archivo base de `target` (ej. `C:\...\Antigravity.exe` → `Antigravity.exe`) como criterio de proceso.
    *   Si `target` es una URL (ej. `https://gemini.google.com`), la coincidencia se rige por `matchTitle` (ej. `"Gemini"`) y opcionalmente `matchExe` si el usuario desea restringirla a un navegador concreto.
2.  **Búsqueda de ventana candidata (`EnumWindows` en orden Z superior a inferior)**:
    *   Se descartan ventanas invisibles (`!IsWindowVisible`), hijas o con dueño (`GetAncestor(hwnd, GA_ROOT) != hwnd || GetWindow(hwnd, GW_OWNER) != nullptr`), clases del Shell (`Progman`, `WorkerW`, `Shell_TrayWnd`, `Shell_SecondaryTrayWnd`) y ventanas con estilo `WS_EX_TOOLWINDOW`.
    *   Se consulta `DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))`: se descartan marcos UWP suspendidos (`cloaked & (DWM_CLOAKED_APP | DWM_CLOAKED_INHERITED)`), pero se aceptan ventanas con `DWM_CLOAKED_SHELL` (ubicadas en otro escritorio virtual) para enfocar la instancia existente en lugar de abrir duplicados.
    *   Se evalúan en modo *case-insensitive* `matchExe` (contra el nombre base de `QueryFullProcessImageNameW`, resolviendo hijo `CoreWindow` en `ApplicationFrameHost.exe`) y `matchTitle` (subcadena dentro de `GetWindowTextW`). Si ambos están definidos en el slot, ambos deben coincidir. La primera ventana en orden Z que cumpla la regla se selecciona como `targetHwnd`.
3.  **Transición de estado (*Smart Toggle*)**:
    *   **Estado 1 — Sin instancia (`targetHwnd == nullptr`)**: Llama a `ShellExecuteW(nullptr, L"open", slot.target.c_str(), slot.args.empty() ? nullptr : slot.args.c_str(), nullptr, SW_SHOWNORMAL)`.
    *   **Estado 2 — Instancia en segundo plano o minimizada (`GetForegroundWindow() != targetHwnd`)**:
        *   Si `IsIconic(targetHwnd)`, ejecuta `ShowWindowAsync(targetHwnd, SW_RESTORE)`.
        *   Ejecuta `SetForegroundWindow(targetHwnd)`; si devuelve `FALSE` (por ejemplo, mientras la ventana sale del estado `WS_ICONIC`), aplica `SwitchToThisWindow(targetHwnd, TRUE)` como respaldo no bloqueante.
    *   **Estado 3 — Instancia ya enfocada (`GetForegroundWindow() == targetHwnd`)**:
        *   Si `minimizeOnRefocus == true` y no es ventana protegida del Shell, ejecuta `ShowWindowAsync(targetHwnd, SW_MINIMIZE)` sin cerrar la aplicación.

---

### 4. Protocolo de Descarga Determinista (`Wh_ModUninit`) en los 3 Módulos

*   **Módulo A (`virtual-desktop-hotkeys.wh.cpp`)**: Windhawk retira el hook de `DispatchMessageW`; al residir todos los `ComPtr` en el stack de cada llamada, no existen hilos ni punteros globales que liberar.
*   **Módulo B (`hypr-tiling-wm.wh.cpp`)**:
    1.  Señaliza `g_shuttingDown.store(true, std::memory_order_release)` y desactiva la intercepción en `DispatchMessageW_Hook`.
    2.  Envía `PostMessageW(g_msgHwnd, WM_APP_SHUTDOWN, 0, 0)`, donde el hilo STA ejecuta `KillTimer`, `UnhookWinEvent`, `UnregisterHotKey`, libera `IVirtualDesktopManager`, destruye `g_msgHwnd`, llama a `PostQuitMessage(0)` y ejecuta `CoUninitialize()`.
    3.  Espera en `Wh_ModUninit` con `WaitForSingleObject(g_workerThread, 3000)` + `CloseHandle(g_workerThread)`.
    4.  Si `g_prevAltTabState.modifiedByMod == true`, restaura `VirtualDesktopAltTabFilter` en `HKCU` y notifica con `SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"TraySettings"))`.
*   **Módulo C (`hypr-app-launcher.wh.cpp`)**:
    1.  Señaliza `g_shuttingDown.store(true)` y pone `g_hasShellIntercepts.store(false)`.
    2.  Envía `PostMessageW(g_launcherMsgHwnd, WM_APP_SHUTDOWN, 0, 0)`, donde el hilo trabajador llama `UnregisterHotKey` para los slots registrados, destruye `g_launcherMsgHwnd` y termina el bucle de mensajes.
    3.  Sincroniza la salida con `WaitForSingleObject(g_launcherThread, 3000)` + `CloseHandle(g_launcherThread)`.

--------------------------------------------------------------------------------

## Matriz de Riesgos y Prevención de Crashes en `explorer.exe`

| # | Escenario de Fallo en Windows 11 | Módulo | Severidad | Causa Raíz | Mitigación Exacta en el Diseño |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **R1** | **Cambio de vtable de `IVirtualDesktopManagerInternal` en actualización acumulativa (UBR)** | Mod A | Crítica (Crash de `explorer.exe`) | Microsoft modifica firmas o IIDs entre revisiones sin cambiar el build mayor. | Tabla `(Build, UBR)` + sondeo activo `GetCount`/`GetDesktops`/`GetAt` en `Wh_ModInit`. Si ningún candidato pasa el sondeo, operar en `VtableLayout::Unsupported` (`no-op`). |
| **R2** | **`E_ACCESSDENIED` al mover ventanas de otros procesos entre escritorios** | Mod A | Alta (Fallo funcional) | `IVirtualDesktopManager::MoveWindowToDesktop` público rechaza `HWND`s externos. | Usar `IApplicationViewCollection::GetViewForHwnd` + `IVirtualDesktopManagerInternal::MoveViewToDesktop`. |
| **R3** | **Cerrar o mover ventanas críticas del Shell (`Win + Shift + N` o `Win + Shift + Q`)** | Mod A / Mod B | Alta (Corrupción o diálogo de apagado del Shell) | Enviar `MoveViewToDesktop` o `WM_CLOSE` a `Progman`, `WorkerW` o `Shell_TrayWnd` oculta la barra de tareas o invoca el cierre de Windows. | Filtrar explícitamente `Progman`, `WorkerW`, `Shell_TrayWnd`, `Shell_SecondaryTrayWnd` y `Windows.UI.Core.CoreWindow` propiedad de `explorer.exe` antes de mover, minimizar o enviar `WM_CLOSE`. |
| **R4** | **Sobrecarga en `DispatchMessageW` con 3 mods activos** | Mod A / B / C | Alta (Micro-stutter del Shell) | `DispatchMessageW` despacha miles de mensajes por segundo en `explorer.exe`. | *Fast-path* de comparación entera (`lpMsg->message != WM_HOTKEY`) y banderas `std::atomic<bool>` (`memory_order_relaxed`) sin mutexes ni asignaciones dinámicas. |
| **R5** | **Callback colgante de `SetWinEventHook` al descargar la DLL** | Mod B | Crítica (Access Violation) | Descargar el mod con un `HWINEVENTHOOK` activo o mensaje en vuelo ejecuta código liberado. | Llamar `UnhookWinEvent` dentro del propio hilo STA antes de salir del bucle de mensajes y esperar con `WaitForSingleObject(g_workerThread, 3000)` en `Wh_ModUninit`. |
| **R6** | **Tormenta de eventos al aplicar el layout** | Mod B | Alta (Bucle infinito / alto CPU) | `SetWindowPos` dispara eventos de foco/ubicación que re-dispararían el motor. | Bandera `g_isApplyingLayout` + enfriamiento de 30 ms + *debounce* consolidado de 40 ms (`TIMER_RETILE`) + suscripción solo a `MOVESIZESTART/END` en vez de `LOCATIONCHANGE` continuo. |
| **R7** | **Ventana colgada (*Not Responding*) bloquea el redimensionado** | Mod B | Crítica (Congelamiento) | `SetWindowPos` síncrono espera respuesta del hilo dueño del `HWND` destino. | Ejecutar todo en el hilo STA dedicado usando `SWP_ASYNCWINDOWPOS`. |
| **R8** | **Ventana elevada (Administrador) bloqueada por UIPI** | Mod B / Mod C | Media (Operación ignorada o fallo de lote) | `explorer.exe` (*Medium IL*) recibe `ERROR_ACCESS_DENIED` al inspeccionar o manipular procesos *High/System IL*. | Tratar `ERROR_ACCESS_DENIED` en `OpenProcess`/`OpenProcessToken` y `TokenIntegrityLevel >= SECURITY_MANDATORY_HIGH_RID` como exclusión silenciosa en Módulo B y fallo controlado sin reintentos en Módulo C. |
| **R9** | **Marcos UWP suspendidos o ventanas de otros escritorios entran al tiling** | Mod B / Mod C | Alta (Huecos vacíos o falso match) | `IsWindowVisible` devuelve `TRUE` en ventanas *cloaked*. | En Módulo B exigir `DWMWA_CLOAKED == 0` y `IsWindowOnCurrentVirtualDesktop == TRUE`. En Módulo C descartar `DWM_CLOAKED_APP \| DWM_CLOAKED_INHERITED` permitiendo `DWM_CLOAKED_SHELL` para enfocar instancias globales sin duplicarlas. |
| **R10** | **Ventana cerrada entre `EnumWindows` y `SetWindowPos` (TOCTOU)** | Mod B | Media (Hueco temporal) | Un proceso destruye su `HWND` en mitad del cálculo. | Si `!IsWindow(hwnd)` o `SetWindowPos` devuelve `ERROR_INVALID_WINDOW_HANDLE`, purgar el `HWND` y reprogramar `TIMER_RETILE`. |
| **R11** | **Bloqueo en `WM_SETTINGCHANGE` o cambio permanente de `Alt + Tab` del usuario** | Mod B | Media (Hang al iniciar o residuo en Registro) | `SendMessageW(HWND_BROADCAST, ...)` espera indefinidamente a ventanas colgadas; escribir en `HKCU` sin respaldo altera el sistema tras desinstalar. | Usar exclusivamente `SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"TraySettings")` y respaldar/restaurar `VirtualDesktopAltTabFilter` en `Wh_ModInit`/`Wh_ModUninit`. |
| **R12** | **Falsa detección al redimensionar el borde izquierdo del Stack con el ratón** | Mod B | Media (*Drag-to-Resize* ignorado o tratado como swap) | En Win32, mover el borde izquierdo de una ventana cambia su coordenada `left` (su origen X) mientras `right` permanece fijo. | Guardar `startFrame` en `MOVESIZESTART` y detectar *Drag-to-Resize* por cambio de ancho (`abs(endW - startW) > 4`) con borde opuesto fijo (`left` fijo en Master, `right` fijo en Stack), separándolo de *Drag-to-Swap* (`abs(endW - startW) <= 4`). |
| **R13** | **Pausa de E/S en el hilo UI de `explorer.exe` al ejecutar `ShellExecuteW`** | Mod C | Alta (Congelamiento temporal de la barra de tareas) | `ShellExecuteW` lee el Registro de clases, iconos y disco al abrir ejecutables o URLs. | Nunca llamar `ShellExecuteW` desde `DispatchMessageW_Hook`; publicar siempre `WM_APP_TRIGGER_SLOT` hacia `g_launcherMsgHwnd` para que la apertura ocurra fuera del hilo UI del Shell. |
| **R14** | **Restricción de `SetForegroundWindow` al enfocar desde un hilo secundario o tras `SW_RESTORE`** | Mod C | Media (La ventana parpadea en la barra de tareas sin ganar foco) | Al reenviar un hotkey con `PostMessageW` o restaurar una ventana minimizada con `ShowWindowAsync`, `SetForegroundWindow` puede ser rechazado. | Llamar `AllowSetForegroundWindow(GetCurrentProcessId())` en el hook antes de postear y usar `SwitchToThisWindow(targetHwnd, TRUE)` como respaldo si `SetForegroundWindow` retorna `FALSE`. |

--------------------------------------------------------------------------------

## Alternatives Considered

### Alternativa A: Hook global `WH_KEYBOARD_LL` para capturar `Win + [1-9]`, cierre de ventanas y lanzador de apps

*   **Pros**: Captura cualquier combinación de teclas antes que el Shell y sin depender de `RegisterHotKey` ni `DispatchMessageW`.
*   **Cons**: Fuerza un cambio de contexto hacia `explorer.exe` en **cada pulsación de tecla de todo el sistema operativo**, degrada la latencia global de entrada si el proceso se retrasa y genera alertas o bloqueos en sistemas anti-cheat de videojuegos.
*   **Reason for Rejection**: `Rejected by author: añade latencia global de teclado en todo el sistema y fricción con software anti-cheat; la combinación de RegisterHotKey en HWND_MESSAGE y hook puntual a DispatchMessageW resuelve los tres módulos sin hooks globales.`

### Alternativa B: Interceptar únicamente `RegisterHotKey` en `explorer.exe` para atajos propios del Shell

*   **Pros**: Evita inspeccionar mensajes `WM_HOTKEY` en tiempo de ejecución si se bloquea el registro al iniciar sesión.
*   **Cons**: `explorer.exe` registra sus atajos de barra de tareas y búsqueda una sola vez durante el arranque de `Shell_TrayWnd`. Al instalar, editar o recargar un mod en Windhawk con la sesión ya abierta (*hot-reload*), el hook no surte efecto hasta matar y reiniciar `explorer.exe`.
*   **Reason for Rejection**: `Rejected by author: impide la activación y recarga en caliente en Windhawk; interceptar WM_HOTKEY en DispatchMessageW opera al instante sin reiniciar explorer.exe.`

### Alternativa C: Ejecutar `SetWinEventHook`, `EnumWindows` y `ShellExecuteW` en el hilo UI principal de `explorer.exe`

*   **Pros**: Evita crear y sincronizar hilos trabajadores dedicados en los Módulos B y C.
*   **Cons**: Consultas DWM/COM, recorridos de ventanas y aperturas de disco en `ShellExecuteW` compiten con el pintado de la barra de tareas y el menú Inicio, además de complicar el vaciado de callbacks al descargar la DLL.
*   **Reason for Rejection**: `Rejected by author: expone el hilo UI de explorer.exe a bloqueos de E/S y contención; los hilos dedicados con HWND_MESSAGE aíslan la carga de los Módulos B y C.`

### Alternativa D: Unificar los tres módulos en un único archivo monolítico `.wh.cpp`

*   **Pros**: Permite compartir utilidades Win32/COM en un solo binario compilado.
*   **Cons**: Obliga a todos los usuarios a cargar el motor de tiling y el lanzador aunque solo busquen atajos de escritorios virtuales, acopla fallos entre subsistemas independientes y dificulta publicar cada herramienta por separado en `ramensoftware/windhawk-mods`.
*   **Reason for Rejection**: `Rejected by author: viola el aislamiento de fallos y la adopción modular en el catálogo oficial de Windhawk; mantener 3 mods autocontenidos permite activar o actualizar cada uno por separado.`

### Alternativa E: Suprimir `WS_CAPTION` con `SetWindowLongPtrW` para ocultar barras de título en el Módulo B

*   **Pros**: Acerca la apariencia visual a un gestor *tiling* clásico de Linux sin barras superiores.
*   **Cons**: En Windows 11, las aplicaciones con *Client-Side Decorations* (Chrome, Edge, Windows Terminal, Antigravity/Electron y el Explorador de Archivos con pestañas) dibujan pestañas y controles dentro del marco extendido DWM (`DwmExtendFrameIntoClientArea`); retirar `WS_CAPTION` recorta o congela la barra de pestañas, rompe `WM_NCCALCSIZE` y elimina las esquinas redondeadas nativas.
*   **Reason for Rejection**: `Rejected by author: corrompe la interfaz y los controles integrados de navegadores, terminales e IDEs modernos en Windows 11.`

--------------------------------------------------------------------------------

## Non-Functional Requirements

### 1. Esquema Final de `// ==WindhawkModSettings==` (YAML)

#### Módulo A: `mods/virtual-desktop-hotkeys.wh.cpp` (`v1.0.0`)

```yaml
// ==WindhawkModSettings==
/*
- autoCreateDesktops: true
  $name: Auto-create missing virtual desktops
  $description: Automatically create virtual desktops up to target number N if fewer than N desktops exist.
- switchFollowsWindow: true
  $name: Follow window after moving (Win+Shift+1..9)
  $description: Automatically switch to the target virtual desktop after moving the active window to it.
- debugLogging: false
  $name: Enable diagnostic logging
  $description: Log WM_HOTKEY interception details and COM virtual desktop resolution steps to Windhawk log output.
*/
// ==/WindhawkModSettings==
```

#### Módulo B: `mods/hypr-tiling-wm.wh.cpp`

```yaml
// ==WindhawkModSettings==
/*
- enabledByDefault: true
  $name: Enable tiling on startup
  $description: Automatically tile eligible windows as soon as the mod loads (toggle anytime with Win+Alt+T).
- isolateAltTabPerDesktop: true
  $name: Isolate Alt+Tab to current virtual desktop
  $description: Set VirtualDesktopAltTabFilter=1 while active so native Alt+Tab only shows windows on the current virtual desktop (restores previous setting on unload).
- closeWindowHotkey: "Win+Shift+Q"
  $name: Close active window hotkey
  $description: Shortcut to send WM_CLOSE to the focused non-shell window (uses RegisterHotKey with DispatchMessageW fallback if reserved by Explorer).
- innerGap: 8
  $name: Inner gap (px)
  $description: Space in pixels between adjacent tiled windows (0-64).
- outerGap: 12
  $name: Outer gap (px)
  $description: Space in pixels between tiled windows and monitor work area edges (0-64).
- masterRatio: 55
  $name: Default Master area ratio (%)
  $description: Initial percentage of monitor width occupied by the Master window (10-90).
- ratioStep: 5
  $name: Master ratio adjustment step (%)
  $description: Percentage step when resizing Master area with Win+Alt+H and Win+Alt+L (1-25).
- newWindowAsMaster: false
  $name: Open new windows as Master
  $description: Place newly opened eligible windows in the Master slot instead of appending them to the Stack.
- debounceMs: 40
  $name: Layout debounce delay (ms)
  $description: Consolidation delay in milliseconds before recalculating layout after window events (15-250).
- excludedProcesses: "Taskmgr.exe,calc.exe,ApplicationFrameHost.exe:CalculatorApp.exe,SnippingTool.exe,7zFM.exe,msiexec.exe"
  $name: Excluded processes (comma-separated)
  $description: Comma-separated list of executable names (.exe) that should always remain floating.
- debugLogging: false
  $name: Enable diagnostic logging
  $description: Log window eligibility decisions, layout geometry calculations, mouse swap/resize, and hotkey events to Windhawk log output.
*/
// ==/WindhawkModSettings==
```

#### Módulo C: `mods/hypr-app-launcher.wh.cpp`

> [!NOTE]
> **Resolución de nombres `.exe` instalados por usuario**: En instalaciones estándar por usuario en Windows 11 (como `Antigravity.exe` en `%LOCALAPPDATA%\Programs\Antigravity\Antigravity.exe`), el binario principal no siempre se registra en `PATH` ni en `HKCU\...\App Paths` (donde suele exponerse solo el wrapper CLI `agy.cmd`). Por ello, cuando `app<N>Target` sea un nombre simple `<Nombre>.exe` no hallado por `SearchPathW`, el Módulo C expandirá variables de entorno (`ExpandEnvironmentStringsW`) y probará `%LOCALAPPDATA%\Programs\<Nombre>\<Nombre>.exe` y `%ProgramFiles%\<Nombre>\<Nombre>.exe` antes de invocar `ShellExecuteW`.

```yaml
// ==WindhawkModSettings==
/*
- minimizeOnRefocus: true
  $name: Minimize window when already focused
  $description: Minimize the matched window when pressing its shortcut while already focused (never closes the app).
- app1Hotkey: "Win+Alt+A"
  $name: "Slot 1: Hotkey"
  $description: Shortcut for Slot 1 (e.g. Win+Alt+A, Win+Enter). Leave empty to disable slot.
- app1Target: "Antigravity.exe"
  $name: "Slot 1: Target executable or URL"
  $description: Executable name, full path (supports %LOCALAPPDATA%), or URL to open when not running.
- app1Args: ""
  $name: "Slot 1: Launch arguments"
  $description: Optional command-line arguments passed when launching Slot 1.
- app1MatchExe: "Antigravity.exe"
  $name: "Slot 1: Match process name (.exe)"
  $description: Optional process name to match existing windows (auto-inferred when Target ends with .exe).
- app1MatchTitle: ""
  $name: "Slot 1: Match window title substring"
  $description: Optional case-insensitive title substring used to locate an existing window.
- app2Hotkey: "Win+Alt+G"
  $name: "Slot 2: Hotkey"
  $description: Shortcut for Slot 2. Leave empty to disable slot.
- app2Target: "https://gemini.google.com"
  $name: "Slot 2: Target executable or URL"
  $description: Executable name, full path, or URL to open when no matching window exists.
- app2Args: ""
  $name: "Slot 2: Launch arguments"
  $description: Optional command-line arguments passed when launching Slot 2.
- app2MatchExe: ""
  $name: "Slot 2: Match process name (.exe)"
  $description: Optional browser/PWA executable filter for Slot 2 (leave empty to match any browser).
- app2MatchTitle: "Gemini"
  $name: "Slot 2: Match window title substring"
  $description: Case-insensitive title substring used to locate an existing Gemini tab/PWA window.
- app3Hotkey: ""
  $name: "Slot 3: Hotkey"
  $description: Shortcut for Slot 3. Leave empty to disable slot.
- app3Target: ""
  $name: "Slot 3: Target executable or URL"
  $description: Executable name, full path, or URL for Slot 3.
- app3Args: ""
  $name: "Slot 3: Launch arguments"
  $description: Optional command-line arguments passed when launching Slot 3.
- app3MatchExe: ""
  $name: "Slot 3: Match process name (.exe)"
  $description: Optional process name filter for Slot 3.
- app3MatchTitle: ""
  $name: "Slot 3: Match window title substring"
  $description: Optional case-insensitive title substring for Slot 3.
- app4Hotkey: ""
  $name: "Slot 4: Hotkey"
  $description: Shortcut for Slot 4. Leave empty to disable slot.
- app4Target: ""
  $name: "Slot 4: Target executable or URL"
  $description: Executable name, full path, or URL for Slot 4.
- app4Args: ""
  $name: "Slot 4: Launch arguments"
  $description: Optional command-line arguments passed when launching Slot 4.
- app4MatchExe: ""
  $name: "Slot 4: Match process name (.exe)"
  $description: Optional process name filter for Slot 4.
- app4MatchTitle: ""
  $name: "Slot 4: Match window title substring"
  $description: Optional case-insensitive title substring for Slot 4.
- debugLogging: false
  $name: Enable diagnostic logging
  $description: Log hotkey registration mode, window matching results, and Smart Toggle transitions to Windhawk log output.
*/
// ==/WindhawkModSettings==
```

### 2. Presupuesto de Rendimiento y Latencia

*   **Ruta rápida de `DispatchMessageW` (Módulos A, B y C)**: `< 5 ns` por mensaje cuando `lpMsg->message != WM_HOTKEY` o cuando la bandera atómica de intercepción está inactiva (comparación entera simple sin locks ni llamadas a funciones).
*   **Tiempo de cambio de escritorio (Módulo A)**: `< 15 ms` desde la recepción de `WM_HOTKEY` hasta la invocación de `SwitchDesktop`.
*   **Consolidación y recálculo de layout (Módulo B)**: Ventana de *debounce* por defecto de `40 ms`; ejecución de `EnumWindows` + filtrado de 9 etapas + `SetWindowPos(..., SWP_ASYNCWINDOWPOS)` `< 5 ms` para hasta 15 ventanas abiertas.
*   **Alternancia *Smart Toggle* de ventana existente (Módulo C)**: `< 10 ms` desde `WM_HOTKEY` hasta `SetForegroundWindow` o `ShowWindowAsync(SW_MINIMIZE)` sobre hasta 40 ventanas de nivel superior abiertas.

--------------------------------------------------------------------------------

## Detailed Implementation Plan

### Target Files to Create/Modify

#### 1. [`../../mods/virtual-desktop-hotkeys.wh.cpp`](../../mods/virtual-desktop-hotkeys.wh.cpp) (Completado `v1.0.0` — Sin cambios pendientes)

*   **Type / Scope**: Mod de Windhawk en C++20 autocontenido (`@include explorer.exe`, `@architecture x86-64`, `@compilerOptions -lole32 -luser32 -ladvapi32`).
*   **Rationale & Estado Actual**:
    *   Implementado, verificado en Windows 11 26H2 (`26300.9974`) y publicado en `v1.0.0` con PR abierto en `ramensoftware/windhawk-mods`.
    *   Contiene el hook a `user32.dll!DispatchMessageW` con banderas `std::atomic<bool>`, los wrappers RAII propios (`ComPtr<T>`, `ScopedComInit`), el lector de Registro `(Build, UBR)` con sondeo activo (`TryProbeCandidate`) sobre los perfiles `V1`, `V2` y `V3`, y la protección de clases del Shell (`IsShellProtectedWindow`). Se mantiene intacto para preservar su estabilidad e independencia.

#### 2. [`../../mods/hypr-tiling-wm.wh.cpp`](../../mods/hypr-tiling-wm.wh.cpp) (Completado `v1.0.0`)

*   **Type / Scope**: Mod de Windhawk en C++20 autocontenido (`@include explorer.exe`, `@architecture x86-64`, `@compilerOptions -lole32 -luser32 -ldwmapi -ladvapi32`).
*   **Proposed Changes & Rationale**:
    *   **Metadatos y compilación**: Actualizar `@version` a `1.0.0`, `@github` al repositorio de la suite, `@compilerOptions` añadiendo `-ldwmapi -ladvapi32` (necesarios para `DwmGetWindowAttribute` y consultas de token UIPI) y los bloques completos `// ==WindhawkModReadme==` y `// ==WindhawkModSettings==`.
    *   **Aislamiento reversible de `Alt + Tab`**: Añadir gestor de `VirtualDesktopAltTabFilter` en `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced` que guarde el estado previo en `Wh_ModInit`, aplique `1` cuando `isolateAltTabPerDesktop == true`, notifique con `SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"TraySettings")` y restaure el valor original al desactivar la opción o en `Wh_ModUninit`.
    *   **Hilo STA dedicado y registro en dos pasos para cierre**: Implementar `WorkerThreadProc` con `CoInitializeEx(..., COINIT_APARTMENTTHREADED)`, ventana `HWND_MESSAGE` (`g_msgHwnd`), instancia de `CLSID_VirtualDesktopManager`, `SetWinEventHook(WINEVENT_OUTOFCONTEXT)` (sin `WINEVENT_SKIPOWNPROCESS`) sobre eventos de creación, destrucción, visibilidad, *cloak*, minimizado, foco y `MOVESIZESTART/END`. Registrar en `g_msgHwnd` los atajos `Win + Alt + [Enter/M/N/J/K/F/H/L/T]` e implementar el registro en dos pasos de `closeWindowHotkey` (`Win + Shift + Q` por defecto): `RegisterHotKey` primero en `g_msgHwnd` y, si devuelve `ERROR_HOTKEY_ALREADY_REGISTERED`, activación del filtro atómico en `DispatchMessageW_Hook` que publica `WM_APP_CLOSE_ACTIVE` hacia `g_msgHwnd`, validando protección del Shell y UIPI antes de enviar `PostMessageW(fgHwnd, WM_CLOSE, 0, 0)`.
    *   **Filtro de 9 etapas y motor geométrico *Master-Stack* / *Monocle***: Implementar el pipeline de elegibilidad (conservando `WS_CAPTION` para no dañar *Client-Side Decorations*, admitiendo `CabinetWClass`, resolviendo hijos `CoreWindow` en `ApplicationFrameHost.exe` y descartando procesos elevados UIPI). Gestionar `MonitorState` (`orderedWindows`, `masterRatio`, `monocleHwnd`) para soportar alternancia *Monocle* (`Win + Alt + M` con `HWND_TOP`), minimización (`Win + Alt + N`), rotación cíclica de foco (`Win + Alt + J/K`), compensación `DWMWA_EXTENDED_FRAME_BOUNDS` y aplicación con `SetWindowPos(..., SWP_ASYNCWINDOWPOS)`.
    *   **Interacción con ratón (*Drag-to-Swap* y *Drag-to-Resize*)**: Capturar `DragSession` (`startFrame`, `startMon`, índice) en `EVENT_SYSTEM_MOVESIZESTART` y reconciliar en `EVENT_SYSTEM_MOVESIZEEND` diferenciando redimensionamiento del borde derecho de Master o borde izquierdo del Stack (actualizando `masterRatio` en `10..90`) frente a arrastre sobre otra ventana acoplada (`PtInRect` → intercambio en `orderedWindows`).
    *   **Apagado determinista**: Sincronizar `Wh_ModUninit` mediante `WM_APP_SHUTDOWN` + `WaitForSingleObject(g_workerThread, 3000)` tras liberar timers, `UnhookWinEvent`, `UnregisterHotKey` y COM dentro del propio hilo STA.

#### 3. [`../../mods/hypr-app-launcher.wh.cpp`](../../mods/hypr-app-launcher.wh.cpp) (Create)

*   **Type / Scope**: Nuevo mod de Windhawk en C++20 autocontenido (`@id hypr-app-launcher`, `@name Hyprland Smart App Launcher`, `@version 1.0.0`, `@include explorer.exe`, `@architecture x86-64`, `@compilerOptions -luser32 -lshell32 -ldwmapi -ladvapi32`).
*   **Proposed Changes & Rationale**:
    *   **Configuración y parser de atajos**: Definir `// ==WindhawkModReadme==` y `// ==WindhawkModSettings==` con `minimizeOnRefocus: true`, `debugLogging: false` y 4 slots (`app1..app4`), preconfigurando Slot 1 (`Win+Alt+A` → `Antigravity.exe`) y Slot 2 (`Win+Alt+G` → `https://gemini.google.com`, `matchTitle: "Gemini"`). Implementar el parser de cadenas de modificadores y teclas virtuales sin usar `WH_KEYBOARD_LL`.
    *   **Hilo dedicado e intercepción híbrida**: Crear hilo trabajador con `HWND_MESSAGE` (`g_launcherMsgHwnd`) que intente `RegisterHotKey` por cada slot activo y habilite el filtro atómico en `DispatchMessageW_Hook` únicamente para los slots con `MOD_WIN` donde `RegisterHotKey` devuelva `ERROR_HOTKEY_ALREADY_REGISTERED`, llamando `AllowSetForegroundWindow(GetCurrentProcessId())` y enviando `PostMessageW(g_launcherMsgHwnd, WM_APP_TRIGGER_SLOT, slotIdx, 0)`.
    *   **Resolución de rutas y algoritmo *Smart Toggle***: Expandir variables de entorno (`ExpandEnvironmentStringsW`) y resolver ejecutables por usuario (`%LOCALAPPDATA%\Programs\<App>\<App>.exe` y `%ProgramFiles%\<App>\<App>.exe`) cuando un binario `.exe` simple no esté en `SearchPathW`. Implementar búsqueda `EnumWindows` en orden Z (descartando `DWM_CLOAKED_APP | DWM_CLOAKED_INHERITED` y resolviendo hijos UWP) por `matchExe` y/o subcadena `matchTitle`, ejecutando las 3 transiciones: `ShellExecuteW` si no existe, `ShowWindowAsync(SW_RESTORE)` + `SetForegroundWindow` (respaldo `SwitchToThisWindow`) si está minimizada o en segundo plano, y `ShowWindowAsync(SW_MINIMIZE)` si ya tiene el foco y `minimizeOnRefocus == true`.
    *   **Apagado determinista**: Desactivar intercepciones en `DispatchMessageW_Hook`, enviar `WM_APP_SHUTDOWN` a `g_launcherMsgHwnd` para desregistrar hotkeys y cerrar ventana, y esperar con `WaitForSingleObject(g_launcherThread, 3000)`.

#### 4. [`../../README.md`](../../README.md) (Modify)

*   **Type / Scope**: Documentación raíz del repositorio.
*   **Proposed Changes & Rationale**:
    *   Actualizar la tabla general de estado de 2 a 3 módulos, documentar todos los atajos de teclado y gestos de ratón (*Drag-to-Swap* / *Drag-to-Resize*) del Módulo B, documentar la configuración *Smart Toggle* de 4 slots del Módulo C y añadir instrucciones de instalación y verificación conjunta de la suite.

---

### Verification Plan & Hoja de Ruta por Fases e Hitos

La ejecución se divide en 6 fases secuenciales. No se avanza al siguiente hito sin verificar en Windhawk los criterios de salida del hito en curso.

#### [x] Fase 1: Intercepción de Hotkeys y Diagnóstico en `virtual-desktop-hotkeys.wh.cpp` (Completada)

*   **Hito 1.1 — Hook `DispatchMessageW` y Smoke Test de Intercepción** `[x]`:
    *   *Resultado verificado*: Intercepción en caliente de `Win + [1-9]` y `Win + Shift + [1-9]` activa sin reiniciar `explorer.exe`, preservando `Win + Ctrl + [1-9]`, `Win + Alt + [1-9]` y `Win + E`.

#### [x] Fase 2: Motor COM `(Build, UBR)` en `virtual-desktop-hotkeys.wh.cpp` (Completada `v1.0.0`)

*   **Hito 2.1 — Detección `(Build, UBR)` y Cambio de Escritorio (`Win + [1-9]`)** `[x]`:
    *   *Resultado verificado*: Sondeo dinámico `V1`/`V2`/`V3` operativo y validado en Windows 11 26H2 (`26300.9974`) con auto-creación de escritorios hasta `N`.
*   **Hito 2.2 — Movimiento de Ventana Activa (`Win + Shift + [1-9]`) y Publicación** `[x]`:
    *   *Resultado verificado*: Movimiento entre escritorios vía `GetViewForHwnd` + `MoveViewToDesktop`, protección de ventanas del Shell y lanzamiento `v1.0.0` con PR abierto en `ramensoftware/windhawk-mods`.

#### [x] Fase 3: Hilo STA Dedicado, `Alt + Tab` Aislado y Filtrado en `hypr-tiling-wm.wh.cpp` (Completada)

*   **Hito 3.1 — Hilo STA, `HWND_MESSAGE`, `Alt + Tab` Aislado, Atajos Base y Descarga Determinista** `[x]`:
    *   *Alcance*: Implementar el respaldo/aplicación/restauración de `VirtualDesktopAltTabFilter = 1`, el hilo STA dedicado con `HWND_MESSAGE`, el registro en dos pasos de `Win + Shift + Q` (`RegisterHotKey` + fallback `DispatchMessageW`), el registro de `Win + Alt + [Enter/M/N/J/K/F/H/L/T]`, `SetWinEventHook` con *debounce* de 40 ms y `Wh_ModUninit`.
    *   *Qué probar en Windhawk*: Activar el mod con ventanas abiertas en Escritorios 1 y 2; verificar que `Alt + Tab` solo muestre las del escritorio activo; probar `Win + Shift + Q` sobre una ventana normal y sobre el escritorio vacío; desactivar/recompilar el mod 5 veces seguidas y comprobar que `VirtualDesktopAltTabFilter` restaure su estado previo.
    *   *Criterio de éxito*: `[hypr-tiling-wm] Worker thread exited cleanly (WAIT_OBJECT_0)`, `WM_CLOSE` ignorado sobre el Shell y cero bloqueos de `explorer.exe`.
*   **Hito 3.2 — Filtro de Elegibilidad de 9 Etapas (Dry-Run en Logs)** `[x]`:
    *   *Alcance*: Implementar `EnumWindows` y las 9 validaciones (`DWMWA_CLOAKED`, `IsWindowOnCurrentVirtualDesktop`, exclusión de clases del Shell permitiendo `CabinetWClass`, resolución de PID hijo en `ApplicationFrameHost.exe`, y filtro UIPI) registrando en `Wh_Log` las ventanas aceptadas y descartadas por monitor.
    *   *Qué probar en Windhawk*: Abrir Explorador de Archivos, Antigravity, Chrome, Calculadora UWP (`calc.exe`), una terminal como Administrador y un diálogo modal "Guardar como".
    *   *Criterio de éxito*: Solo entran como candidatas las ventanas estándar del escritorio actual (incluyendo `CabinetWClass` con sus barras de título intactas), quedando fuera la Calculadora, la consola elevada y el diálogo modal.

#### [x] Fase 4: Motor Geométrico *Master-Stack*, *Monocle* e Interacción con Ratón en `hypr-tiling-wm.wh.cpp` (Completada `v1.0.0`)

*   **Hito 4.1 — Layout *Master-Stack*, Modo *Monocle*, Minimizar y Navegación de Foco** `[x]`:
    *   *Alcance*: Activar el cálculo geométrico multi-monitor con compensación `DWMWA_EXTENDED_FRAME_BOUNDS`, `SetWindowPos(..., SWP_ASYNCWINDOWPOS)`, alternancia *Monocle* (`Win + Alt + M`), minimización (`Win + Alt + N`), foco cíclico (`Win + Alt + J/K`), swap Master (`Win + Alt + Enter`), flotante (`Win + Alt + F`) y ajuste de proporción (`Win + Alt + H/L`).
    *   *Qué probar en Windhawk*: Abrir 1 a 4 ventanas; medir alineación uniforme de `innerGap` y `outerGap`; alternar *Monocle* con `Win + Alt + M` y rotar foco con `Win + Alt + J/K`; minimizar con `Win + Alt + N` y comprobar redistribución inmediata.
*   **Hito 4.2 — *Drag-to-Swap* y *Drag-to-Resize* en `EVENT_SYSTEM_MOVESIZEEND`** `[x]`:
    *   *Alcance*: Integrar `DragSession` para intercambiar ventanas arrastradas sobre otra acoplada y recalcular `masterRatio` al arrastrar el borde derecho de Master o el borde izquierdo del Stack.
    *   *Qué probar en Windhawk*: Arrastrar una ventana del Stack sobre la Master y soltar; arrastrar el borde derecho de Master al 65%; arrastrar después el borde izquierdo de una ventana del Stack de vuelta al 50%.
    *   *Criterio de éxito*: El orden en `orderedWindows` se intercambia en el primer gesto y `masterRatio` se actualiza en ambos bordes sin confundir el borde izquierdo del Stack con un intercambio.

#### [x] Fase 5: Implementación de `hypr-app-launcher.wh.cpp` (*Smart Toggle*) (Completada `v1.0.0`)

*   **Hito 5.1 — Hilo `HWND_MESSAGE`, Registro Híbrido de Atajos y Resolución de Rutas** `[x]`:
    *   *Alcance*: Crear `mods/hypr-app-launcher.wh.cpp` con parser de atajos, registro `RegisterHotKey` + fallback `DispatchMessageW` y resolución de ejecutables con `ExpandEnvironmentStringsW` + `%LOCALAPPDATA%\Programs\<App>\<App>.exe`.
    *   *Qué probar en Windhawk*: Probar un atajo libre (`Win + Alt + A`) y un atajo reservado por Explorer (`Win + Q` temporal en Slot 3), más 5 ciclos de recarga en caliente.
*   **Hito 5.2 — Algoritmo *Smart Toggle* con Antigravity y Gemini** `[x]`:
    *   *Alcance*: Implementar coincidencia por `matchExe` y `matchTitle` y las 3 transiciones (lanzar, restaurar/enfocar, minimizar al re-enfocar).
    *   *Qué probar en Windhawk*:
        1. Con Antigravity cerrado, presionar `Win + Alt + A` (abre `%LOCALAPPDATA%\Programs\Antigravity\Antigravity.exe`); presionar de nuevo con foco activo (minimiza sin cerrar); presionar por tercera vez (restaura y enfoca).
        2. Presionar `Win + Alt + G` sin ventana de Gemini abierta (abre `https://gemini.google.com` en el navegador predeterminado); cambiar a otra ventana y presionar `Win + Alt + G` (enfoca la ventana con `"Gemini"` en el título); presionar de nuevo (la minimiza).

#### [ ] Fase 6: Pruebas Integradas de los 3 Mods, Documentación y Publicación

*   **Hito 6.1 — Prueba de Estrés Conjunta de la Suite Completa (`explorer.exe`)**:
    *   *Qué probar*: Con los **3 mods activos simultáneamente**, abrir 3 ventanas acomodadas en el Escritorio 1, invocar Antigravity con `Win + Alt + A` (verificar que `hypr-tiling-wm` la acomode automáticamente y al minimizarla de nuevo con `Win + Alt + A` redistribuya las demás), enviar una ventana al Escritorio 2 con `Win + Shift + 2`, saltar entre escritorios con `Win + 1` / `Win + 2`, verificar `Alt + Tab` aislado en cada escritorio y cerrar ventanas con `Win + Shift + Q`.
*   **Hito 6.2 — Actualización de `README.md` y Checklist para `ramensoftware/windhawk-mods`**:
    *   [ ] Metadatos `// ==WindhawkMod==`, `// ==WindhawkModReadme==` en inglés y `// ==WindhawkModSettings==` validados sin advertencias en los 3 archivos `.wh.cpp`.
    *   [ ] `debugLogging: false` por defecto en los 3 módulos.
    *   [ ] `README.md` sincronizado con los 3 módulos y su tabla completa de controles.

--------------------------------------------------------------------------------

*Drafted with EGM*

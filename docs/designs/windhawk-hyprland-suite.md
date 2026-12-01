# Plan Técnico y Arquitectónico Maestro: windhawk-hyprland-suite

*   **Author:** angelgcastillocode
*   **Status:** Approved
*   **Date:** 2026-11-30

--------------------------------------------------------------------------------

## Overview

`windhawk-hyprland-suite` es una suite de dos mods independientes en C++20 compilados con Clang mediante Windhawk e inyectados en `explorer.exe` sobre Windows 11 (x86-64). Su objetivo es replicar en Windows 11 dos capacidades centrales del gestor de ventanas Hyprland sin demonios externos ni hooks globales de teclado (`WH_KEYBOARD_LL`):

1.  **Módulo A (`mods/virtual-desktop-hotkeys.wh.cpp`)**: Intercepta en caliente `Win + [1-9]` y `Win + Shift + [1-9]` dentro de `explorer.exe` para cambiar directamente al escritorio virtual `N` o enviar la ventana activa al escritorio `N`.
2.  **Módulo B (`mods/hypr-tiling-wm.wh.cpp`)**: Organiza automáticamente las ventanas elegibles de cada monitor en el escritorio virtual activo bajo un diseño *Master-Stack* con márgenes (*gaps*) internos y externos configurables, compensación de bordes DWM y atajos propios no invasivos.

Ambos mods son 100% independientes y autocontenidos en archivos `.wh.cpp` separados para aislar fallos y permitir al usuario activar uno o ambos según su flujo de trabajo.

## The Problem

En Windows 11, el flujo de trabajo orientado a teclado presenta dos limitaciones estructurales frente a un compositor *tiling* como Hyprland:

1.  **Navegación secuencial entre escritorios virtuales**: Windows 11 asigna `Win + [1-9]` y `Win + Shift + [1-9]` al lanzamiento o enfoque de aplicaciones ancladas en la barra de tareas, obligando a recorrer escritorios secuencialmente con `Win + Ctrl + Left/Right` o a mover ventanas manualmente desde la Vista de Tareas (`Win + Tab`).
2.  **Ausencia de auto-acomodo dinámico (*tiling*) nativo**: Las ventanas se crean superpuestas y Snap Layouts requiere intervención manual por cada ventana, sin soporte para redistribución automática *Master-Stack* al abrir/cerrar aplicaciones ni márgenes (*gaps*) uniformes.

Ejecutar la solución dentro de `explorer.exe` mediante Windhawk evita procesos residentes externos y hooks globales de teclado que penalizan la latencia de entrada o entran en conflicto con sistemas anti-cheat. Sin embargo, operar dentro del proceso del Shell exige aislamiento estricto de hilos, manejo defensivo de interfaces COM no documentadas y desmontaje determinista en `Wh_ModUninit` para evitar caídas o bloqueos de `explorer.exe`.

## Goals

*   **Independencia absoluta entre mods**: Ningún archivo `.wh.cpp` compartirá memoria, cabeceras locales externas ni estado en tiempo de ejecución con el otro.
*   **Intercepción en caliente de `Win + [1-9]` y `Win + Shift + [1-9]`**: Bloquear la acción nativa de la barra de tareas y ejecutar el cambio o movimiento de ventana al escritorio virtual `1..9` sin requerir reinicio de `explorer.exe` al activar o recargar el mod.
*   **Resiliencia ante cambios de `IVirtualDesktopManagerInternal` por `(Build, UBR)`**: Resolver dinámicamente el IID y el layout de la vtable según la compilación y revisión exacta de Windows 11, degradando a `no-op` con registro en `Wh_Log` si una actualización futura no está mapeada.
*   **Motor *Master-Stack* multi-monitor aislado en hilo propio**: Ejecutar la escucha de eventos de ventana, el temporizador de *debounce* (~40 ms), el cálculo geométrico por monitor y los atajos internos en un hilo STA dedicado con ventana `HWND_MESSAGE`, sin bloquear el hilo UI de `explorer.exe`.
*   **Compensación geométrica exacta y filtrado estricto**: Excluir ventanas *cloaked* (`DWMWA_CLOAKED`), ventanas de otros escritorios virtuales (`IVirtualDesktopManager::IsWindowOnCurrentVirtualDesktop`), modales, procesos en lista negra y ventanas elevadas (UIPI), compensando los bordes invisibles de redimensionamiento con `DWMWA_EXTENDED_FRAME_BOUNDS`.
*   **Descarga limpia en `Wh_ModUninit`**: Liberar hooks, timers, hotkeys, ventanas de mensajes y punteros COM de forma determinista para soportar múltiples ciclos de edición y recompilación en Windhawk sin fugas ni punteros colgantes.

## Non-Goals

*   **Sin soporte para Windows 10 ni arquitecturas de 32 bits / ARM64 en la versión inicial**: El diseño se enfoca exclusivamente en Windows 11 x86-64 (builds 22000, 22621, 22631, 26100+).
*   **Sin árboles BSP arbitrarios ni reemplazo de animaciones DWM**: El Módulo B implementa únicamente el layout *Master-Stack* por monitor.
*   **Sin manipulación de ventanas ejecutadas como Administrador (High Integrity)**: Debido a User Interface Privilege Isolation (UIPI), `explorer.exe` (Medium Integrity) no puede reposicionar ventanas elevadas; estas se detectan e ignoran sin elevar privilegios.
*   **Sin hooks globales `WH_KEYBOARD_LL`**: Prohibido el uso de ganchos de teclado de bajo nivel en ambos módulos.

## Decisiones Arquitectónicas Aprobadas (Cierre de Open Questions)

Las tres incógnitas arquitectónicas del borrador inicial quedan cerradas con las siguientes decisiones aprobadas por el Tech Lead:

1.  **Q1 (Cerrada) — Intercepción en caliente mediante hook a `DispatchMessageW`**:
    *   En `mods/virtual-desktop-hotkeys.wh.cpp`, se instalará un hook con `Wh_SetFunctionHook` sobre `user32.dll!DispatchMessageW` dentro de `explorer.exe`.
    *   **Ruta rápida (*fast-path*)**: La primera instrucción del hook verificará `if (!lpMsg || lpMsg->message != WM_HOTKEY) return OriginalDispatchMessageW(lpMsg);` para garantizar sobrecarga nula en el bucle de mensajes del Shell.
    *   **Filtro exacto de modificadores y tecla**: Cuando `lpMsg->message == WM_HOTKEY`, se inspeccionará `UINT mods = LOWORD(lpMsg->lParam) & ~MOD_NOREPEAT;` y `UINT vk = HIWORD(lpMsg->lParam);`. Solo se interceptará si `(mods == MOD_WIN || mods == (MOD_WIN | MOD_SHIFT))` (rechazando explícitamente cualquier combinación con `MOD_CONTROL` o `MOD_ALT`) y `vk >= '1' && vk <= '9'`. Al coincidir, se ejecuta la acción de escritorio virtual y se retorna `0` sin llamar a `OriginalDispatchMessageW`, consumiendo el evento antes de que llegue a la barra de tareas y funcionando de inmediato en *hot-reload*.
    *   **Contingencia de diagnóstico (Hito 1.1)**: El primer hito incluirá un modo de diagnóstico (`debugLogging`) que registrará en `Wh_Log` todo `WM_HOTKEY` que pase por `DispatchMessageW` (incluyendo `hwnd`, `wParam`, `LOWORD(lParam)`, `HIWORD(lParam)`). Si en un build específico `explorer.exe` despachara el hotkey como mensaje de hilo (`lpMsg->hwnd == NULL`, procesado tras `GetMessageW`/`PeekMessageW`) o vía `Taskbar.dll`, el log del Hito 1.1 lo revelará antes de acoplar la capa COM.
2.  **Q2 (Cerrada) — Tabla de resolución `(Build, UBR)` y disciplina COM STA/RAII**:
    *   Al inicializar el mod, se leerán `CurrentBuildNumber` y `UBR` desde `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion` (combinado con `RtlGetVersion` para el número de build).
    *   Se consultará una tabla estática `(Build, MinUBR)` que selecciona el `IID` de `IVirtualDesktopManagerInternal`, el `IID` de `IVirtualDesktop` y la variante de vtable correspondiente (variante con parámetro `HMONITOR` para builds `< 22621.2215` vs variante sin `HMONITOR` para `22621.2215+`, `22631` y `26100+`).
    *   Antes de invocar cualquier método, se validará la interfaz mediante `IServiceProvider::QueryService(CLSID_ImmersiveShell, iid, ...)` y `QueryInterface`. Si la combinación `(Build, UBR)` no está soportada o `QueryService` devuelve error, el mod registrará el diagnóstico en `Wh_Log` y operará en modo `no-op` seguro sin abortar `explorer.exe`.
    *   Todas las llamadas COM se realizarán dentro de un apartamento **STA** (`COINIT_APARTMENTTHREADED`), utilizando `Microsoft::WRL::ComPtr` (`<wrl/client.h>`) con alcance local por operación (o re-obtención bajo demanda desde `CLSID_ImmersiveShell`), evitando retener punteros globales crudos que queden inválidos si el Shell recicla sus objetos internos.
3.  **Q3 (Cerrada) — Hilo STA dedicado con `HWND_MESSAGE` y atajos `Win + Alt + ...` en el Módulo B**:
    *   `mods/hypr-tiling-wm.wh.cpp` creará un único hilo de trabajo propio al iniciar (`Wh_ModInit`), inicializado con `CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)`.
    *   Este hilo creará una ventana *message-only* (`CreateWindowExW(..., HWND_MESSAGE, ...)`) y ejecutará su propio bucle `GetMessageW` / `TranslateMessage` / `DispatchMessageW`.
    *   Tanto `SetWinEventHook` (únicamente con `WINEVENT_OUTOFCONTEXT`, **sin** `WINEVENT_SKIPOWNPROCESS`) como `RegisterHotKey` se registrarán en este mismo hilo asociado a la `HWND_MESSAGE`. Se omite deliberadamente `WINEVENT_SKIPOWNPROCESS` porque el mod corre inyectado dentro de `explorer.exe`: activarlo bloquearía todos los eventos de las ventanas del Explorador de Archivos (`CabinetWClass`) e impediría su auto-acomodo; el descarte de ventanas del Shell (`Shell_TrayWnd`, `Progman`, `WorkerW`, etc.) queda a cargo exclusivo de la Etapa 3 del filtro, permitiendo el paso de `CabinetWClass`. De este modo, todos los eventos de ventana, timers de *debounce* (`WM_TIMER`) y atajos de teclado (`WM_HOTKEY`) se serializan en un solo hilo sin bloquear jamás el hilo UI de `explorer.exe` ni requerir bloqueos complejos sobre el estado del layout.
    *   **Atajos base por defecto**:
        *   `Win + Alt + Enter`: Intercambiar la ventana enfocada con la ventana Master del monitor actual.
        *   `Win + Alt + F`: Alternar estado flotante (*floating*) de la ventana enfocada.
        *   `Win + Alt + H` / `Win + Alt + L`: Reducir / incrementar el porcentaje del área Master (`masterRatio`) en pasos configurables (por defecto 5%).
        *   `Win + Alt + T`: Pausar / reanudar globalmente el auto-acomodo en caliente.

## Critical User Journeys (CUJs)

### CUJ 1: Cambio directo de escritorio virtual con `Win + [1-9]`

*   **Given**: `virtual-desktop-hotkeys` está activo en `explorer.exe`, existen 2 escritorios virtuales y `autoCreateDesktops = true`.
*   **When**: El usuario presiona `Win + 4`.
*   **Then**: El hook en `DispatchMessageW` intercepta `WM_HOTKEY`, bloquea la apertura de la cuarta aplicación de la barra de tareas, crea los escritorios 3 y 4 mediante `IVirtualDesktopManagerInternal::CreateDesktop`, y cambia inmediatamente al escritorio 4 con `SwitchDesktop`.

### CUJ 2: Envío de ventana activa a otro escritorio con `Win + Shift + [1-9]`

*   **Given**: El usuario tiene enfocada una ventana estándar en el escritorio 1 y `switchFollowsWindow = true`.
*   **When**: El usuario presiona `Win + Shift + 2`.
*   **Then**: El mod obtiene el `HWND` activo (`GetForegroundWindow`), verifica que no sea la barra de tareas ni el escritorio (`Progman`/`WorkerW`/`Shell_TrayWnd`), obtiene su `IApplicationView` mediante `IApplicationViewCollection::GetViewForHwnd`, lo mueve al escritorio 2 con `IVirtualDesktopManagerInternal::MoveViewToDesktop`, y cambia la vista activa al escritorio 2.

### CUJ 3: Auto-acomodo *Master-Stack* multi-monitor con *debounce*

*   **Given**: `hypr-tiling-wm` está activo con `innerGap = 8`, `outerGap = 12`, `masterRatio = 55` en un sistema con 2 monitores.
*   **When**: Se abren 3 ventanas elegibles en el Monitor 1 y 2 ventanas elegibles en el Monitor 2 dentro del escritorio virtual actual.
*   **Then**: Tras el *debounce* de 40 ms en la `HWND_MESSAGE`, el Monitor 1 acomoda la ventana Master al 55% izquierdo y apila las 2 secundarias al 45% derecho; el Monitor 2 acomoda su propia Master al 55% izquierdo y su ventana secundaria al 45% derecho, respetando `rcWork`, `outerGap`, `innerGap` y compensando `DWMWA_EXTENDED_FRAME_BOUNDS`.

### CUJ 4: Pausa durante arrastre manual y exclusión de ventanas no elegibles

*   **Given**: El layout *Master-Stack* está activo con 3 ventanas acomodadas.
*   **When**: El usuario arrastra una ventana con el ratón (`EVENT_SYSTEM_MOVESIZESTART`) o abre un diálogo modal / aplicación en lista negra / ventana elevada como Administrador.
*   **Then**: El motor pausa el retiling hasta recibir `EVENT_SYSTEM_MOVESIZEEND` e ignora los diálogos modales, procesos excluidos y ventanas elevadas sin alterar su geometría.

### CUJ 5: Recarga o desactivación en caliente en Windhawk (`Wh_ModUninit`)

*   **Given**: Ambos mods están corriendo dentro de `explorer.exe`.
*   **When**: El usuario modifica un ajuste, recompila o desactiva cualquiera de los mods en Windhawk.
*   **Then**: `Wh_ModUninit` detiene timers, desregistra hotkeys y `SetWinEventHook`, cierra el hilo dedicado con `WM_QUIT` + `WaitForSingleObject`, libera interfaces COM y descarga la DLL sin reiniciar ni congelar `explorer.exe`.

--------------------------------------------------------------------------------

## Technical Plan (Architecture)

### 1. Arquitectura del Módulo A: `mods/virtual-desktop-hotkeys.wh.cpp`

#### 1.1 Modelo de Hilos y Flujo de Intercepción Win32

`explorer.exe` registra al inicio de sesión los atajos de barra de tareas (`Win + 1..9`, `Win + Shift + 1..9`, etc.) sobre su ventana de bandeja (`Shell_TrayWnd`) en el hilo UI principal (que ya está inicializado como apartamento COM **STA**). Cuando el usuario presiona cualquiera de esas combinaciones, el kernel de Windows coloca un mensaje `WM_HOTKEY` en la cola de ese hilo y el bucle de mensajes de `explorer.exe` invoca `DispatchMessageW(&msg)`.

```mermaid
sequenceDiagram
    participant User as Usuario (Teclado)
    participant Kernel as Win32k (WM_HOTKEY)
    participant Hook as Hook DispatchMessageW (Mod A)
    participant COM as Broker COM (CLSID_ImmersiveShell)
    participant Tray as Shell_TrayWnd (Barra de tareas)

    User->>Kernel: Presiona Win + [1-9] o Win + Shift + [1-9]
    Kernel->>Hook: DispatchMessageW(lpMsg) en hilo STA de explorer.exe
    alt lpMsg->message != WM_HOTKEY o modificadores distintos de Win / Win+Shift
        Hook->>Tray: OriginalDispatchMessageW(lpMsg)
    else WM_HOTKEY con MOD_WIN (+ opcional MOD_SHIFT) y VK '1'..'9'
        Hook->>COM: Reconciliar escritorio destino N (1-indexed -> 0-indexed)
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

*   **Detalle del filtro en `DispatchMessageW_Hook(const MSG* lpMsg)`**:
    1.  Si `!g_settings.enabled.load(std::memory_order_relaxed) || !lpMsg || lpMsg->message != WM_HOTKEY`, invocar directamente `OriginalDispatchMessageW(lpMsg)`.
    2.  Extraer `UINT modifiers = LOWORD(lpMsg->lParam) & ~MOD_NOREPEAT;` y `UINT vk = HIWORD(lpMsg->lParam);`.
    3.  Verificar `vk >= '1' && vk <= '9'` y `(modifiers == MOD_WIN || modifiers == (MOD_WIN | MOD_SHIFT))`. Cualquier presencia de `MOD_CONTROL` o `MOD_ALT` se descarta y se pasa a `OriginalDispatchMessageW(lpMsg)`.
    4.  Calcular `uint32_t targetIndex = vk - '1';` (índice base 0, de `0` a `8`) y `bool moveWindow = (modifiers & MOD_SHIFT) != 0;`.
    5.  Invocar el despachador COM en el mismo hilo STA. Si la operación COM se procesa (o se ignora intencionalmente porque `targetIndex >= currentCount` y `autoCreateDesktops == false`), retornar `0` para suprimir la acción nativa de la barra de tareas. Solo si el motor COM está deshabilitado por incompatibilidad de build (`g_comProfile.tier == Tier::Unsupported`) se delega a `OriginalDispatchMessageW(lpMsg)`.

#### 1.2 Resolución Dinámica `(Build, UBR)` e Interacción COM/RAII

Para mover ventanas de cualquier proceso y cambiar de escritorio virtual, la API pública `IVirtualDesktopManager::MoveWindowToDesktop` **no es suficiente** porque devuelve `E_ACCESSDENIED` cuando el `HWND` pertenece a otro proceso distinto del llamador. Es obligatorio usar el servicio interno `CLSID_ImmersiveShell` (`{C2F03A33-21F5-47FA-B4BB-156362A2F239}`):

1.  Obtener `IServiceProvider` mediante `CoCreateInstance(CLSID_ImmersiveShell, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&spServiceProvider))`.
2.  Obtener `IApplicationViewCollection` mediante `spServiceProvider->QueryService(IID_IApplicationViewCollection, IID_IApplicationViewCollection, &spViewCollection)`.
3.  Obtener `IVirtualDesktopManagerInternal` mediante `spServiceProvider->QueryService(CLSID_VirtualDesktopManagerInternal, selectedProfile.iidManagerInternal, &spDesktopManagerInternal)`, donde `CLSID_VirtualDesktopManagerInternal` es `{C5E0CDCA-7B6E-41B2-9FC4-D93975CC467B}`.

**Tabla de Perfiles de Vtable por `(Build, UBR)` en Windows 11**:

| Perfil | Rango `(Build, UBR)` | `IID_IVirtualDesktopManagerInternal` | `IID_IVirtualDesktop` | Firma de `GetCount` / `GetDesktops` / `CreateDesktop` / `SwitchDesktop` |
| :--- | :--- | :--- | :--- | :--- |
| **V1 (Win11 21H2 / 22H2 inicial)** | Build `22000.*` o Build `22621` con `UBR < 2215` | `{B2F925B9-5A0F-4D2E-9F4D-2B1507593C10}` | `{536D3495-B208-4CC9-AE26-DE8111275BF8}` | Reciben `HMONITOR` como primer argumento (`nullptr` para todos los monitores). |
| **V2 (Win11 22H2 UBR 2215+ / 23H2)** | Build `22621` con `UBR >= 2215` o Build `22631.*` | `{53F5CA0B-158F-4124-900C-057158060B27}` | `{3F07F4BE-B107-441A-AF0F-39D82529072C}` | **Sin** parámetro `HMONITOR` (`GetCount(UINT*)`, `SwitchDesktop(IVirtualDesktop*)`, etc.). |
| **V3 (Win11 24H2)** | Build `>= 26100` | `{53F5CA0B-158F-4124-900C-057158060B27}` (con fallback de sondeo a `{A3175F2D-239C-4BD2-8AA0-EEBA8B0B138E}`) | `{3F07F4BE-B107-441A-AF0F-39D82529072C}` | **Sin** parámetro `HMONITOR`; `SwitchDesktop` y `MoveViewToDesktop` en slots validados por `QueryInterface`. |

*   **Sondeo y Degradación Segura**:
    *   En `Wh_ModInit`, se lee `CurrentBuildNumber` y `UBR` del Registro (`RegGetValueW` sobre `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion`).
    *   Se selecciona el perfil candidato de la tabla y se ejecuta una prueba de humo no destructiva (`QueryService` + `GetCount(&count)` verificando `SUCCEEDED(hr)` y `count >= 1 && count <= 256`).
    *   Si el build supera los rangos conocidos o `QueryService` falla con `E_NOINTERFACE`, se marca `g_comProfile.tier = Tier::Unsupported` y se registra en `Wh_Log` el par `(Build, UBR)` exacto sin realizar llamadas sobre punteros no verificados.
*   **Manejo de Memoria, Concurrencia y RAII**:
    *   Todos los flags de configuración en tiempo de ejecución (`autoCreateDesktops`, `switchFollowsWindow`, `debugLogging` y cualquier flag de habilitación como `enabled`) deben declararse como `std::atomic<bool>`, leerse con `std::memory_order_relaxed` en el *fast-path* de `DispatchMessageW` y actualizarse mediante `.store(..., std::memory_order_relaxed)` desde `Wh_ModSettingsChanged()`, eliminando *data races* entre el hilo de configuración de Windhawk y el hilo UI de `explorer.exe`.
    *   Se emplea `Microsoft::WRL::ComPtr<T>` para todas las referencias (`IServiceProvider`, `IObjectArray`, `IVirtualDesktop`, `IApplicationViewCollection`, `IApplicationView`).
    *   No se cachean punteros `IVirtualDesktop*` ni `IVirtualDesktopManagerInternal*` en variables globales entre pulsaciones: cada pulsación de hotkey instancia el servicio a través de `ComPtr` en el stack del hilo STA y lo libera automáticamente al salir del ámbito, garantizando inmunidad si `explorer.exe` reinicia componentes internos de `twinui.pcshell.dll`.

---

### 2. Arquitectura del Módulo B: `mods/hypr-tiling-wm.wh.cpp`

#### 2.1 Modelo de Hilos, Ventana `HWND_MESSAGE` y Serialización de Estado

Para evitar cualquier bloqueo en el hilo UI de `explorer.exe` y eliminar condiciones de carrera en las estructuras del layout, todo el motor de tiling vive dentro de un único hilo dedicado (`g_workerThread`):

```mermaid
flowchart TD
    Init["Wh_ModInit()"] -->|CreateThread| Thread["Hilo STA Dedicado (CoInitializeEx STA)"]
    Thread --> MsgWnd["Crear HWND_MESSAGE + Instanciar IVirtualDesktopManager"]
    MsgWnd --> Hooks["Registrar SetWinEventHook (OUTOFCONTEXT) + RegisterHotKey (Win+Alt+...)"]
    Hooks --> Loop["Bucle GetMessageW / DispatchMessageW"]

    WinEvents["Eventos WinEvent (CREATE/DESTROY/SHOW/HIDE/CLOAK/MINIMIZE/FOREGROUND/MOVESIZE)"] -->|Callback en Hilo STA| FilterEvt["Pre-filtro rápido (OBJID_WINDOW, !isApplyingLayout)"]
    FilterEvt -->|MOVESIZESTART| PauseDrag["isUserMoveSizing = true; KillTimer"]
    FilterEvt -->|MOVESIZEEND| ResumeDrag["isUserMoveSizing = false; SetTimer(40ms)"]
    FilterEvt -->|Evento de ciclo de vida| Debounce["SetTimer(hwndMsg, TIMER_RETILE, 40ms)"]

    Loop -->|WM_TIMER (TIMER_RETILE)| Retile["Recalcular Layout Master-Stack por Monitor"]
    Loop -->|WM_HOTKEY (Win+Alt+Enter/F/H/L/T)| Cmd["Ejecutar Comando (Swap Master / Toggle Float / Ratio / Pause)"]
    Cmd --> Retile
    Loop -->|WM_APP_RELOAD_SETTINGS| Reload["Actualizar gaps/ratio/blacklist + RegisterHotKey + Retile"]
    Loop -->|WM_QUIT (desde Wh_ModUninit)| Cleanup["KillTimer + UnhookWinEvent + UnregisterHotKey + DestroyWindow + CoUninitialize"]
```

*   **Por qué cero mutexes sobre el estado del layout**:
    *   `SetWinEventHook` configurado únicamente con `WINEVENT_OUTOFCONTEXT` (sin `WINEVENT_SKIPOWNPROCESS`, para capturar los eventos de ventanas `CabinetWClass` del propio proceso `explorer.exe` mientras la Etapa 3 filtra las ventanas del Shell) entrega sus callbacks a través de la cola de mensajes del hilo que llamó a `SetWinEventHook` (nuestro hilo STA dedicado).
    *   `RegisterHotKey(g_msgHwnd, ...)` y `SetTimer(g_msgHwnd, ...)` entregan `WM_HOTKEY` y `WM_TIMER` a la misma `g_msgHwnd` en el mismo hilo STA.
    *   Cuando `Wh_ModSettingsChanged()` es invocado por Windhawk desde un hilo externo, publica un mensaje `PostMessageW(g_msgHwnd, WM_APP_RELOAD_SETTINGS, 0, 0)` (leyendo los ajustes protegidos o en el propio hilo receptor). Así, la estructura de estado por monitor (`std::unordered_map<HMONITOR, MonitorState>`) y el conjunto de ventanas flotantes manuales (`std::unordered_set<HWND>`) solo son leídos y mutados por el hilo STA dedicado.

#### 2.2 Pipeline de Filtrado Estricto de Elegibilidad (9 Etapas)

Cada vez que expira el temporizador de *debounce* (`TIMER_RETILE`, ~40 ms), el hilo dedicado ejecuta `EnumWindows` para recolectar las ventanas candidatas y reconciliarlas con el orden histórico de cada monitor. Una ventana `HWND` solo es elegible para *tiling* si supera **las 9 validaciones** en orden de menor a mayor costo:

1.  **Existencia, visibilidad y estado no minimizado**: `IsWindow(hwnd) && IsWindowVisible(hwnd) && !IsIconic(hwnd)`.
2.  **Ventana raíz de nivel superior**: `GetAncestor(hwnd, GA_ROOT) == hwnd` y `GetWindow(hwnd, GW_OWNER) == nullptr` (descarta diálogos hijos y modales con ventana propietaria).
3.  **Exclusión de clases del Shell y sistema**: Descartar `Progman`, `WorkerW`, `Shell_TrayWnd`, `Shell_SecondaryTrayWnd`, `Windows.UI.Core.CoreWindow` sueltas, `XamlExplorerHostIslandWindow` y menús (`#32768`). Esta etapa asume de forma exclusiva el filtrado de elementos propios de `explorer.exe` para permitir el paso de las ventanas del Explorador de Archivos (`CabinetWClass`), dado que `SetWinEventHook` no utiliza `WINEVENT_SKIPOWNPROCESS`.
4.  **Estilos de ventana (`GWL_STYLE` y `GWL_EXSTYLE`)**:
    *   Debe poseer `WS_CAPTION` y `WS_THICKFRAME` (redimensionable).
    *   No debe poseer `WS_POPUP` sin borde redimensionable, ni `WS_CHILD`, ni `WS_DISABLED`.
    *   En `GWL_EXSTYLE`, no debe poseer `WS_EX_TOOLWINDOW`, `WS_EX_NOACTIVATE` ni `WS_EX_LAYERED` con transparencia de overlay.
5.  **No oculta por DWM (*Cloaked*)**:
    *   `DWORD cloaked = 0; DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));` -> Debe cumplirse `cloaked == 0` (descarta apps UWP suspendidas en segundo plano y ventanas pertenecientes a otros escritorios virtuales ocultas por DWM).
6.  **Pertenencia al Escritorio Virtual Activo**:
    *   `BOOL onCurrent = FALSE; spVirtualDesktopManager->IsWindowOnCurrentVirtualDesktop(hwnd, &onCurrent);` -> Debe cumplirse `SUCCEEDED(hr) && onCurrent == TRUE`.
7.  **Exclusión de modo pantalla completa o maximizado manual (configurable)**:
    *   Si la ventana cubre exactamente la totalidad de `rcMonitor` (juego o video en pantalla completa), se excluye del cálculo para no romper el modo fullscreen. Si está maximizada (`IsZoomed(hwnd)`), se restaura (`ShowWindowAsync(hwnd, SW_RESTORE)`) solo si el usuario no la marcó como flotante.
8.  **Conjunto flotante manual y lista negra de ejecutables (incluyendo apps UWP)**:
    *   Si `hwnd` está en `g_manualFloatingHwnds`, se excluye.
    *   Se obtiene el PID con `GetWindowThreadProcessId(hwnd, &pid)`, se abre el proceso con `OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)` y se extrae el nombre base del ejecutable con `QueryFullProcessImageNameW`.
    *   **Resolución del PID hijo para apps UWP (`ApplicationFrameHost.exe:<ChildApp.exe>`)**: Cuando el proceso dueño del `HWND` principal sea `ApplicationFrameHost.exe`, se enumeran sus ventanas hijas con `EnumChildWindows` buscando una ventana de clase `Windows.UI.Core.CoreWindow` cuyo PID sea distinto al del proceso host (`ApplicationFrameHost.exe`). Con ese PID hijo se obtiene el ejecutable real mediante `OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, childPid)` + `QueryFullProcessImageNameW`, evaluando tanto el nombre compuesto `ApplicationFrameHost.exe:<ChildApp.exe>` (ej. `ApplicationFrameHost.exe:CalculatorApp.exe`) como el nombre base del ejecutable hijo (case-insensitive) contra `excludedProcesses`.
9.  **Filtro UIPI (Ventanas Elevadas / Administrador)**:
    *   Al correr `explorer.exe` con nivel de integridad *Medium*, llamar a `OpenProcess` o `OpenProcessToken` sobre una ventana perteneciente a un proceso elevado (*High/System IL*) suele fallar directamente con `ERROR_ACCESS_DENIED` antes de poder consultar `TokenIntegrityLevel`.
    *   **Regla defensiva obligatoria**: Todo fallo `ERROR_ACCESS_DENIED` devuelto por `OpenProcess` u `OpenProcessToken` debe interpretarse de inmediato como proceso elevado o protegido por UIPI y descartar la ventana de forma silenciosa y segura (sin registrarlo como error inesperado). Cuando `OpenProcessToken` tiene éxito, se consulta `GetTokenInformation(TokenIntegrityLevel)` y se excluye igualmente cualquier proceso con nivel `>= SECURITY_MANDATORY_HIGH_RID` para evitar fallos de UIPI al aplicar el layout.

#### 2.3 Cálculo Geométrico *Master-Stack* Multi-Monitor y Compensación DWM

Para cada monitor detectado (`HMONITOR` vía `MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)`):

1.  **Reconciliación de orden por monitor**:
    *   Cada `MonitorState` mantiene un `std::vector<HWND> orderedWindows` y un `int masterRatio` (inicializado desde `g_settings.masterRatio`).
    *   Las ventanas que siguen siendo elegibles en ese monitor conservan su posición relativa (la posición `[0]` es la ventana **Master**; `[1..N-1]` conforman el **Stack**).
    *   Las ventanas nuevas se insertan al final del Stack (o como Master si el usuario activa la opción `newWindowAsMaster`). Las ventanas que dejaron de ser elegibles en ese monitor se purgan del vector.
2.  **Área útil y *gaps***:
    *   Se obtiene `MONITORINFO mi{}; mi.cbSize = sizeof(mi); GetMonitorInfoW(hMon, &mi);`.
    *   Sea `W = mi.rcWork` el área de trabajo (excluyendo la barra de tareas).
    *   Se aplica `outerGap` (`go`) a los cuatro bordes:
        *   `usableLeft = W.left + go`
        *   `usableTop = W.top + go`
        *   `usableWidth = (W.right - W.left) - 2 * go`
        *   `usableHeight = (W.bottom - W.top) - 2 * go`
    *   **Caso `N == 1` (una sola ventana en el monitor)**:
        *   La ventana única ocupa `(usableLeft, usableTop, usableWidth, usableHeight)`.
    *   **Caso `N >= 2` (1 Master + `N - 1` en Stack)** con `innerGap` (`gi`) y `ratio = clamp(masterRatio, 10, 90) / 100.0`:
        *   `masterWidth = static_cast<int>((usableWidth - gi) * ratio)`
        *   `stackLeft = usableLeft + masterWidth + gi`
        *   `stackWidth = usableWidth - masterWidth - gi`
        *   **Rectángulo visual objetivo de Master (`[0]`)**: `(usableLeft, usableTop, masterWidth, usableHeight)`.
        *   **Rectángulos visuales objetivo del Stack (`[i]`, para `s = i - 1` en `0..S-1` donde `S = N - 1`)**:
            *   `totalStackGaps = (S - 1) * gi`
            *   `baseSlotHeight = (usableHeight - totalStackGaps) / S`
            *   `slotTop = usableTop + s * (baseSlotHeight + gi)`
            *   `slotHeight = (s == S - 1) ? (usableTop + usableHeight - slotTop) : baseSlotHeight` (absorbe el residuo de división entera en la última ventana para evitar desalineación de píxeles).
3.  **Compensación de bordes invisibles DWM (`DWMWA_EXTENDED_FRAME_BOUNDS`)**:
    *   En Windows 11, `GetWindowRect(hwnd, &rcWin)` incluye bordes invisibles de sombra/redimensionamiento (~7 px a izquierda, derecha y abajo), mientras que `DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rcFrame, sizeof(rcFrame))` devuelve el borde visible real.
    *   Para que el borde **visible** coincida exactamente con el rectángulo objetivo `T`:
        *   `borderLeft   = rcFrame.left - rcWin.left`
        *   `borderTop    = rcFrame.top - rcWin.top`
        *   `borderRight  = rcWin.right - rcFrame.right`
        *   `borderBottom = rcWin.bottom - rcFrame.bottom`
        *   `finalX = T.left - borderLeft`
        *   `finalY = T.top - borderTop`
        *   `finalW = T.width + borderLeft + borderRight`
        *   `finalH = T.height + borderTop + borderBottom`
4.  **Aplicación de posiciones con protección anti-bloqueo**:
    *   Se activa `g_isApplyingLayout = true`.
    *   Se omiten ventanas cuyo `rcWin` actual ya esté a `<= 1 px` de `(finalX, finalY, finalW, finalH)` para evitar redibujados innecesarios.
    *   Para aplicar el reposicionamiento sin que una ventana colgada (*Not Responding*) congele el hilo del mod, se utiliza `SetWindowPos(hwnd, nullptr, finalX, finalY, finalW, finalH, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_ASYNCWINDOWPOS)` (o lote `DeferWindowPos` solo para ventanas que respondan a `SendMessageTimeoutW(..., SMTO_ABORTIFHUNG, 15, ...)` con fallback inmediato a `SetWindowPos(..., SWP_ASYNCWINDOWPOS)`).
    *   Al finalizar el pase, se programa un enfriamiento corto (30 ms) antes de restablecer `g_isApplyingLayout = false`, absorbiendo los eventos `EVENT_OBJECT_LOCATIONCHANGE` rezagados.

#### 2.4 Protocolo de Descarga Determinista (`Wh_ModUninit`)

En ambos mods, `Wh_ModUninit()` debe garantizar que ninguna instrucción del mod siga en ejecución cuando Windhawk descargue la DLL:

*   **En Módulo A (`virtual-desktop-hotkeys.wh.cpp`)**:
    *   Windhawk retira automáticamente el hook de `DispatchMessageW` al salir de `Wh_ModUninit`. Como los punteros COM (`ComPtr`) viven únicamente en el stack de la llamada dentro de `DispatchMessageW`, no quedan recursos asíncronos ni hilos pendientes.
*   **En Módulo B (`hypr-tiling-wm.wh.cpp`)**:
    1.  En `Wh_ModUninit()`, señalizar `g_shuttingDown.store(true, std::memory_order_release)`.
    2.  Si `g_msgHwnd` es válido, publicar `PostMessageW(g_msgHwnd, WM_APP_SHUTDOWN, 0, 0)` (o `PostThreadMessageW(g_workerThreadId, WM_QUIT, 0, 0)`).
    3.  Dentro del hilo dedicado, al recibir `WM_APP_SHUTDOWN`:
        *   `KillTimer(g_msgHwnd, TIMER_RETILE)` y `KillTimer(g_msgHwnd, TIMER_COOLDOWN)`.
        *   Iterar sobre todos los `HWINEVENTHOOK` registrados y llamar `UnhookWinEvent(hHook)`.
        *   Iterar sobre todos los IDs de hotkeys registrados y llamar `UnregisterHotKey(g_msgHwnd, id)`.
        *   Liberar `ComPtr<IVirtualDesktopManager>` (`spDesktopMgr.Reset()`).
        *   `DestroyWindow(g_msgHwnd)` y `UnregisterClassW(...)`.
        *   `PostQuitMessage(0)` para salir del bucle `GetMessageW`, llamar `CoUninitialize()` y retornar del procedimiento del hilo.
    4.  En `Wh_ModUninit()`, ejecutar `WaitForSingleObject(g_workerThread, 3000)` seguido de `CloseHandle(g_workerThread)`.

--------------------------------------------------------------------------------

## Matriz de Riesgos y Prevención de Crashes en `explorer.exe`

| # | Escenario de Fallo en Windows 11 | Módulo | Severidad | Causa Raíz | Mitigación Exacta en el Diseño |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **R1** | **Cambio de vtable de `IVirtualDesktopManagerInternal` en actualización acumulativa (UBR)** | Mod A | Crítica (Crash de `explorer.exe`) | Microsoft altera parámetros de métodos (ej. eliminar `HMONITOR` en `22621.2215+`) sin cambiar el número de build mayor. | Tabla explícita `(Build, MinUBR)` leyendo `HKLM\...\CurrentVersion` + validación `QueryService`/`QueryInterface` + prueba de humo `GetCount` al iniciar. Si el par `(Build, UBR)` no está validado, degradar a `Tier::Unsupported` (`Wh_Log` + `no-op`). |
| **R2** | **`E_ACCESSDENIED` al mover ventanas de otros procesos a otro escritorio virtual** | Mod A | Alta (Fallo funcional) | `IVirtualDesktopManager::MoveWindowToDesktop` público rechaza `HWND`s que no pertenecen al proceso llamador. | Usar `IApplicationViewCollection::GetViewForHwnd(hwnd, &spView)` seguido de `IVirtualDesktopManagerInternal::MoveViewToDesktop(spView, spDesktop)`. |
| **R3** | **Mover la propia barra de tareas o el fondo de escritorio con `Win + Shift + N`** | Mod A | Alta (Corrupción visual del Shell) | Si el usuario presiona `Win + Shift + N` cuando el foco está en el escritorio o en la barra de tareas, `GetForegroundWindow()` devuelve `Progman`, `WorkerW` o `Shell_TrayWnd`. | Validar clase y proceso de `GetForegroundWindow()` antes de mover: rechazar `Progman`, `WorkerW`, `Shell_TrayWnd`, `Shell_SecondaryTrayWnd` y `Windows.UI.Core.CoreWindow` del Shell. |
| **R4** | **Sobrecarga o re-entrancia en `DispatchMessageW`** | Mod A | Alta (Micro-stutter del Shell) | `DispatchMessageW` procesa miles de mensajes por segundo en todos los hilos de `explorer.exe`. | *Fast-path* de 2 instrucciones sin locks ni asignaciones: `if (!lpMsg \|\| lpMsg->message != WM_HOTKEY) return OriginalDispatchMessageW(lpMsg);`. |
| **R5** | **Callback colgante de `SetWinEventHook` al recompilar o desactivar el mod** | Mod B | Crítica (Access Violation al descargar DLL) | Si la DLL del mod se descarga mientras un `HWINEVENTHOOK` sigue activo o un mensaje está en vuelo, Windows salta a memoria liberada. | Ejecutar `UnhookWinEvent` **dentro del mismo hilo STA** antes de salir del bucle de mensajes y sincronizar `Wh_ModUninit` con `WaitForSingleObject(g_workerThread, 3000)`. |
| **R6** | **Tormenta de eventos (`EVENT_OBJECT_LOCATIONCHANGE` / `SHOW` / `FOREGROUND`)** | Mod B | Alta (Bucle infinito / 100% CPU) | `SetWindowPos` dispara nuevos eventos de ubicación/foco que volverían a disparar el motor de tiling. | Bandera `g_isApplyingLayout` + enfriamiento de 30 ms + *debounce* unificado de 40 ms (`SetTimer` con mismo ID `TIMER_RETILE` que reinicia la cuenta regresiva) + no suscribirse a `EVENT_OBJECT_LOCATIONCHANGE` continuo, sino solo a `EVENT_SYSTEM_MOVESIZESTART/END`. |
| **R7** | **Ventana colgada (*Not Responding*) congela a `explorer.exe`** | Mod B | Crítica (Congelamiento del Shell) | `SetWindowPos` síncrono envía `WM_WINDOWPOSCHANGING`/`WM_SIZE` y espera respuesta del hilo destino. | Toda operación vive en el hilo dedicado (nunca en el hilo UI de `explorer.exe`) y utiliza el flag `SWP_ASYNCWINDOWPOS` para que el kernel ensobe el redimensionamiento sin bloquear al hilo llamador. |
| **R8** | **Ventana elevada (Administrador) bloqueada por UIPI** | Mod B | Media (Fallo de lote `DeferWindowPos`) | Un proceso Medium IL (`explorer.exe`) recibe `ERROR_ACCESS_DENIED` tanto al consultar `OpenProcess`/`OpenProcessToken` sobre un proceso High/System IL como al llamar `SetWindowPos` sobre su `HWND` (lo que abortaría un lote `EndDeferWindowPos`). | En la Etapa 9, interpretar de inmediato cualquier `ERROR_ACCESS_DENIED` en `OpenProcess` u `OpenProcessToken` como proceso elevado/protegido y descartar la ventana silenciosamente (sin tratarlo como error); si el token es legible, filtrar igualmente `TokenIntegrityLevel >= SECURITY_MANDATORY_HIGH_RID` y aplicar `SetWindowPos` individual con `SWP_ASYNCWINDOWPOS`. |
| **R9** | **Ventanas UWP ocultas o de otros escritorios virtuales entran al layout** | Mod B | Alta (Huecos vacíos en pantalla) | `IsWindowVisible` devuelve `TRUE` para apps UWP suspendidas y para ventanas ubicadas en otros escritorios virtuales. | Filtrar obligatoriamente con `DwmGetWindowAttribute(DWMWA_CLOAKED) == 0` y `IVirtualDesktopManager::IsWindowOnCurrentVirtualDesktop(hwnd) == TRUE`. |
| **R10** | **Ventana destruida en mitad del cálculo de layout (TOCTOU)** | Mod B | Media (Hueco temporal en layout) | Una ventana puede cerrarse entre `EnumWindows` y `SetWindowPos`. | Si `SetWindowPos` falla con `ERROR_INVALID_WINDOW_HANDLE` (o `!IsWindow(hwnd)`), purgar el `HWND` inmediatamente y reprogramar un `SetTimer` de 40 ms para reajustar las ventanas restantes. |

--------------------------------------------------------------------------------

## Alternatives Considered

### Alternativa A: Hook global `WH_KEYBOARD_LL` para capturar `Win + [1-9]` y atajos de tiling

*   **Pros**: Independiente de cómo `explorer.exe` registre los atajos de la barra de tareas; captura teclas antes que cualquier ventana.
*   **Cons**: Obliga al kernel a cambiar de contexto hacia `explorer.exe` en **cada pulsación de tecla del sistema operativo**, introduce latencia global de entrada si el hilo se retrasa y puede ser marcado por motores anti-cheat de videojuegos.
*   **Reason for Rejection**: `Rejected by author: introduce latencia global de teclado y riesgo con sistemas anti-cheat; el hook a DispatchMessageW (Mod A) y RegisterHotKey en HWND_MESSAGE (Mod B) operan sin hooks globales de teclado.`

### Alternativa B: Interceptar únicamente `RegisterHotKey` en `explorer.exe` para el Módulo A

*   **Pros**: Permite bloquear el registro original de `Win + [1-9]` al arrancar `explorer.exe`.
*   **Cons**: `explorer.exe` llama a `RegisterHotKey` una sola vez durante la creación de `Shell_TrayWnd`. Si el usuario activa, edita o recarga el mod en Windhawk con la sesión ya iniciada (*hot-reload*), el hook no se dispara hasta matar y reiniciar `explorer.exe`.
*   **Reason for Rejection**: `Rejected by author: rompe la activación y recarga en caliente en Windhawk; interceptar WM_HOTKEY en DispatchMessageW funciona de inmediato sin reiniciar el Shell.`

### Alternativa C: Ejecutar `SetWinEventHook` y el cálculo de tiling en el hilo UI principal de `explorer.exe`

*   **Pros**: No requiere gestionar la creación y cierre de un hilo secundario.
*   **Cons**: Cualquier enumeración de ventanas (`EnumWindows`), consulta DWM/COM o retraso en `SetWindowPos` compite directamente con el renderizado de la barra de tareas y el menú Inicio, y complica el desmontaje limpio en `Wh_ModUninit`.
*   **Reason for Rejection**: `Rejected by author: riesgo directo de degradar la fluidez del hilo UI de explorer.exe; el hilo STA dedicado con HWND_MESSAGE aísla por completo la carga de trabajo.`

--------------------------------------------------------------------------------

## Non-Functional Requirements

### 1. Esquema Final de `// ==WindhawkModSettings==` (YAML)

#### Módulo A: `mods/virtual-desktop-hotkeys.wh.cpp`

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
  $description: Automatically tile eligible windows as soon as the mod loads (can be toggled anytime with Win+Alt+T).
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
  $description: Log window eligibility decisions, layout geometry calculations, and hotkey events to Windhawk log output.
*/
// ==/WindhawkModSettings==
```

### 2. Presupuesto de Rendimiento y Latencia

*   **Ruta rápida de `DispatchMessageW` (Mod A)**: `< 5 ns` por mensaje cuando `lpMsg->message != WM_HOTKEY` (comparación entera simple sin locks ni llamadas a funciones).
*   **Tiempo de cambio de escritorio (Mod A)**: `< 15 ms` desde la recepción de `WM_HOTKEY` hasta la invocación de `SwitchDesktop`.
*   **Consolidación y recálculo de layout (Mod B)**: Ventana de *debounce* por defecto de `40 ms`; tiempo de ejecución de `EnumWindows` + filtrado + `SetWindowPos(..., SWP_ASYNCWINDOWPOS)` `< 5 ms` para hasta 15 ventanas abiertas.

--------------------------------------------------------------------------------

## Detailed Implementation Plan

### Target Files to Create/Modify

#### 1. [`../../mods/virtual-desktop-hotkeys.wh.cpp`](../../mods/virtual-desktop-hotkeys.wh.cpp) (Modify)

*   **Type / Scope**: Mod de Windhawk en C++20 autocontenido (`@include explorer.exe`, `@architecture x86-64`, `@compilerOptions -lole32 -luser32 -ladvapi32`).
*   **Proposed Changes**:
    *   Actualizar el bloque `// ==WindhawkModSettings==` con `autoCreateDesktops`, `switchFollowsWindow` y `debugLogging`, almacenados en tiempo de ejecución como `std::atomic<bool>` (`memory_order_relaxed` en el *fast-path* de `DispatchMessageW` y actualizados desde `Wh_ModSettingsChanged`).
    *   Implementar el lector de versión `(Build, UBR)` desde `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion` y el selector de perfil COM (`V1_21H2_22H2Early`, `V2_22H2Late_23H2`, `V3_24H2`, `Unsupported`).
    *   Definir las estructuras de interfaz COM internas (`IServiceProvider`, `IApplicationView`, `IApplicationViewCollection`, y las variantes vtable de `IVirtualDesktop` e `IVirtualDesktopManagerInternal`) encapsuladas con `Microsoft::WRL::ComPtr`.
    *   Implementar `EnsureDesktopIndex(uint32_t targetIndex)`, `SwitchToDesktopIndex(uint32_t targetIndex)` y `MoveForegroundWindowToDesktopIndex(uint32_t targetIndex, bool follow)` con filtro de seguridad sobre `GetForegroundWindow()` para excluir ventanas del Shell (`Progman`, `WorkerW`, `Shell_TrayWnd`, `Shell_SecondaryTrayWnd`).
    *   Instalar el hook en `user32.dll!DispatchMessageW` mediante `Wh_SetFunctionHook` con *fast-path* para `WM_HOTKEY` y filtro exacto `MOD_WIN` / `MOD_WIN | MOD_SHIFT` sobre `'1'..'9'`.

#### 2. [`../../mods/hypr-tiling-wm.wh.cpp`](../../mods/hypr-tiling-wm.wh.cpp) (Modify)

*   **Type / Scope**: Mod de Windhawk en C++20 autocontenido (`@include explorer.exe`, `@architecture x86-64`, `@compilerOptions -lole32 -luser32 -ldwmapi -ladvapi32`).
*   **Proposed Changes**:
    *   Actualizar `@compilerOptions` para incluir `-ldwmapi -ladvapi32` (requeridos por `DwmGetWindowAttribute` y `OpenProcessToken`/`GetTokenInformation`) y el bloque `// ==WindhawkModSettings==` completo.
    *   Implementar el hilo STA dedicado (`WorkerThreadProc`) con creación de clase y ventana `HWND_MESSAGE`, inicialización de `IVirtualDesktopManager` público (`CLSID_VirtualDesktopManager`), registro de `SetWinEventHook` usando únicamente `WINEVENT_OUTOFCONTEXT` (sin `WINEVENT_SKIPOWNPROCESS`, para no bloquear eventos de `CabinetWClass` en `explorer.exe`) sobre `EVENT_OBJECT_CREATE`, `DESTROY`, `SHOW`, `HIDE`, `CLOAKED`, `UNCLOAKED`, `EVENT_SYSTEM_MINIMIZESTART`, `MINIMIZEEND`, `FOREGROUND`, `MOVESIZESTART`, `MOVESIZEEND` y `RegisterHotKey` (`Win + Alt + Enter`, `Win + Alt + F`, `Win + Alt + H`, `Win + Alt + L`, `Win + Alt + T`).
    *   Implementar el filtro de elegibilidad de 9 etapas (incluyendo descarte exclusivo de clases del Shell en Etapa 3 permitiendo `CabinetWClass`, `DWMWA_CLOAKED`, `IsWindowOnCurrentVirtualDesktop`, lista negra de `.exe` parseada en `std::unordered_set<std::wstring>` en minúsculas con resolución del PID hijo `Windows.UI.Core.CoreWindow` para `ApplicationFrameHost.exe:<ChildApp.exe>`, y descarte silencioso por UIPI ante `ERROR_ACCESS_DENIED` en `OpenProcess`/`OpenProcessToken` o `TokenIntegrityLevel >= SECURITY_MANDATORY_HIGH_RID`).
    *   Implementar el gestor de estado multi-monitor (`std::unordered_map<HMONITOR, MonitorState>`), el algoritmo *Master-Stack* con compensación `DWMWA_EXTENDED_FRAME_BOUNDS`, *debounce* de `40 ms` vía `SetTimer`, bandera `g_isApplyingLayout` y aplicación mediante `SetWindowPos(..., SWP_ASYNCWINDOWPOS)`.
    *   Implementar el protocolo de apagado determinista en `Wh_ModUninit()` con `WM_APP_SHUTDOWN` y `WaitForSingleObject`.

#### 3. [`../../README.md`](../../README.md) (Modify)

*   **Type / Scope**: Documentación principal del repositorio.
*   **Proposed Changes**:
    *   Documentar la tabla de atajos de teclado de ambos mods, la matriz de compatibilidad por builds de Windows 11 (`21H2`, `22H2`, `23H2`, `24H2`), las opciones de configuración y la guía de diagnóstico con logs de Windhawk.

---

### Verification Plan & Hoja de Ruta por Fases e Hitos

La implementación se ejecutará estrictamente en 5 fases secuenciales. No se avanzará al siguiente hito hasta verificar en Windhawk el criterio de salida del hito actual.

#### [x] Fase 1: Intercepción de Hotkeys y Diagnóstico en `virtual-desktop-hotkeys.wh.cpp`

*   **Hito 1.1 — Hook `DispatchMessageW` y Smoke Test de Intercepción** `[x]`:
    *   *Alcance*: Implementar el hook en `DispatchMessageW`, lectura de ajustes y filtro de `WM_HOTKEY` para `Win + [1-9]` y `Win + Shift + [1-9]`, registrando en `Wh_Log` cada pulsación interceptada y consumiéndola (retornando `0`) sin llamar aún a COM.
    *   *Qué probar en Windhawk*: Compilar y habilitar el mod con una sesión de Windows 11 ya iniciada (*hot-reload*). Presionar `Win + 1`, `Win + 2`, `Win + Shift + 2`, `Win + Ctrl + 1` y `Win + E`.
    *   *Criterio de éxito y logs esperados*:
        *   `Win + 1` y `Win + Shift + 2` **no** abren aplicaciones de la barra de tareas y emiten en el log: `[virtual-desktop-hotkeys] Intercepted WM_HOTKEY: vk='1' (desktop 1), moveWindow=0`.
        *   `Win + Ctrl + 1` y `Win + E` siguen funcionando con su comportamiento nativo de Windows.
        *   Contingencia: Si `Win + 1` no aparece en `DispatchMessageW`, activar el log diagnóstico de `GetMessageW`/`PeekMessageW` para confirmar si `lpMsg->hwnd == NULL` antes de pasar al Hito 1.2.

#### [x] Fase 2: Motor COM `(Build, UBR)` en `virtual-desktop-hotkeys.wh.cpp`

*   **Hito 2.1 — Detección `(Build, UBR)` y Cambio de Escritorio (`Win + [1-9]`)** `[x]`:
    *   *Alcance*: Integrar el lector de Registro `(Build, UBR)`, la tabla de perfiles COM (`V1`, `V2`, `V3`), creación automática de escritorios faltantes (`autoCreateDesktops`) y `SwitchDesktop`.
    *   *Qué probar en Windhawk*: Con 1 solo escritorio creado, presionar `Win + 3`, luego `Win + 1`, luego desactivar `autoCreateDesktops` y presionar `Win + 9`.
    *   *Criterio de éxito y logs esperados*:
        *   Log al iniciar: `[virtual-desktop-hotkeys] Detected Windows 11 Build <build>.<ubr> -> Selected COM Profile V2/V3 (current desktops: 1)`.
        *   `Win + 3` crea hasta el escritorio 3 y cambia a él instantáneamente; con `autoCreateDesktops = false`, `Win + 9` registra `[virtual-desktop-hotkeys] Target desktop 9 exceeds count 3 (autoCreate=false), ignoring` sin crashear.
*   **Hito 2.2 — Movimiento de Ventana Activa (`Win + Shift + [1-9]`)** `[x]`:
    *   *Alcance*: Integrar `IApplicationViewCollection::GetViewForHwnd` + `MoveViewToDesktop` + protección de ventanas del Shell (`Shell_TrayWnd`, `Progman`, `WorkerW`).
    *   *Qué probar en Windhawk*: Enfocar una ventana de Bloc de notas o Explorador de archivos y presionar `Win + Shift + 2` (con `switchFollowsWindow` en `true` y luego en `false`). Hacer clic en la barra de tareas o en el escritorio vacío y presionar `Win + Shift + 3`.
    *   *Criterio de éxito*: La ventana normal se mueve al escritorio 2; cuando el foco está en el escritorio vacío o barra de tareas, el mod ignora el movimiento y registra `[virtual-desktop-hotkeys] Foreground HWND is shell window, skipping move`.
    *   *Commit de cierre de Módulo A*: `feat(virtual-desktop-hotkeys): implement hot-reload WM_HOTKEY hook and UBR-aware COM desktop switcher`.

#### Fase 3: Hilo STA Dedicado, Ciclo de Vida y Filtrado en `hypr-tiling-wm.wh.cpp`

*   **Hito 3.1 — Hilo STA, `HWND_MESSAGE`, Atajos y Descarga Determinista**:
    *   *Alcance*: Implementar el hilo dedicado, la ventana `HWND_MESSAGE`, el registro de `RegisterHotKey` (`Win + Alt + Enter/F/H/L/T`), el hook `SetWinEventHook` con *debounce* de 40 ms y el apagado limpio en `Wh_ModUninit`.
    *   *Qué probar en Windhawk*: Habilitar el mod, presionar `Win + Alt + T` y `Win + Alt + H`, abrir/cerrar ventanas y luego **recompilar/desactivar/reactivar** el mod 5 veces seguidas en Windhawk.
    *   *Criterio de éxito y logs esperados*:
        *   Log de inicio: `[hypr-tiling-wm] Worker STA thread started, HWND_MESSAGE created, hooks & hotkeys registered`.
        *   Log de cierre al desactivar: `[hypr-tiling-wm] Worker thread exited cleanly (WaitForSingleObject=WAIT_OBJECT_0)`. Cero bloqueos o reinicios de `explorer.exe`.
*   **Hito 3.2 — Filtro de Elegibilidad de 9 Etapas (Dry-Run sin mover ventanas)**:
    *   *Alcance*: Implementar `EnumWindows` + las 9 etapas de filtrado (`DWMWA_CLOAKED`, `IsWindowOnCurrentVirtualDesktop`, UIPI, lista negra, modales) e imprimir en `Wh_Log` la lista de ventanas elegibles por monitor cada vez que venza el timer de 40 ms.
    *   *Qué probar en Windhawk*: Abrir 3 ventanas normales, la Calculadora (`calc.exe`), el Administrador de tareas o una consola como Administrador, y un cuadro de diálogo "Guardar como". Cambiar de escritorio virtual con `Win + 2`.
    *   *Criterio de éxito*: El log lista únicamente las 3 ventanas normales del escritorio actual y excluye explícitamente la Calculadora, la ventana elevada, el diálogo modal y las ventanas del escritorio 1 cuando se está en el escritorio 2.

#### Fase 4: Motor Geométrico *Master-Stack* y Compensación DWM en `hypr-tiling-wm.wh.cpp`

*   **Hito 4.1 — Layout *Master-Stack*, `DWMWA_EXTENDED_FRAME_BOUNDS` y Comandos Interactivos**:
    *   *Alcance*: Activar el cálculo geométrico por monitor, compensación de bordes DWM, posicionamiento con `SetWindowPos(..., SWP_ASYNCWINDOWPOS)`, pausa durante `MOVESIZESTART/END` y los atajos `Win + Alt + Enter` (swap Master), `Win + Alt + F` (toggle float), `Win + Alt + H/L` (ajustar ratio) y `Win + Alt + T` (toggle global).
    *   *Qué probar en Windhawk*:
        1. Abrir 1, 2, 3 y 4 ventanas en un monitor: verificar que los márgenes visibles entre ventanas (`innerGap`) y hacia los bordes/barra de tareas (`outerGap`) sean visualmente uniformes al píxel.
        2. Presionar `Win + Alt + Enter` sobre una ventana del Stack y verificar que intercambie lugar con la ventana Master.
        3. Presionar `Win + Alt + H` y `Win + Alt + L` y verificar el redimensionamiento dinámico de la división Master/Stack.
        4. Presionar `Win + Alt + F` sobre una ventana y verificar que salga del tiling y las demás ocupen su espacio.
    *   *Commit de cierre de Módulo B*: `feat(hypr-tiling-wm): implement STA worker thread, 9-stage window filter, and DWM-compensated Master-Stack layout`.

#### Fase 5: Pruebas de Integración Conjunta, Documentación y Preparación para Publicación

*   **Hito 5.1 — Prueba de Estrés con Ambos Mods Activos**:
    *   *Qué probar*: Con ambos mods activos simultáneamente en Windhawk, abrir 4 ventanas en el Escritorio 1, enviar una ventana al Escritorio 2 con `Win + Shift + 2` (con `switchFollowsWindow = true` y `false`), saltar entre escritorios con `Win + 1` y `Win + 2`, y verificar que `hypr-tiling-wm` reacomode automáticamente tanto el escritorio origen como el escritorio destino al detectar el cambio de foco/visibilidad.
*   **Hito 5.2 — Checklist de Publicación en GitHub y `ramensoftware/windhawk-mods`**:
    *   [ ] Metadatos `// ==WindhawkMod==` con `@id`, `@name`, `@description`, `@version 1.0.0`, `@author angelgcastillocode`, `@github https://github.com/angelgcastillocode/windhawk-hyprland-suite`, `@include explorer.exe`, `@architecture x86-64` y `@compilerOptions` exactos.
    *   [ ] Bloques `// ==WindhawkModReadme==` en inglés claro con capturas/diagramas del funcionamiento, tabla de atajos y builds de Windows 11 soportados.
    *   [ ] Bloques `// ==WindhawkModSettings==` validados por el parser YAML de Windhawk sin warnings.
    *   [ ] `debugLogging` desactivado (`false`) por defecto para no inundar los logs en producción.
    *   [ ] `README.md` actualizado y sincronizado con `origin/main` en `https://github.com/angelgcastillocode/windhawk-hyprland-suite`.

--------------------------------------------------------------------------------

*Drafted with EGM*

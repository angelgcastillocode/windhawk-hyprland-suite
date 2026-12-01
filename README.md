# windhawk-hyprland-suite

Suite de **3 mods independientes** de [Windhawk](https://windhawk.net/) en C++20 para replicar las funciones clave de **Hyprland** (Linux) en **Windows 11 (`x86-64`)**, inyectándose directamente en `explorer.exe` sin demonios externos ni hooks globales de teclado (`WH_KEYBOARD_LL`).

## Estado de los Módulos

| Módulo | Archivo | Estado | Versión | Descripción |
| :--- | :--- | :--- | :--- | :--- |
| **Virtual Desktop Hotkeys** | [`mods/virtual-desktop-hotkeys.wh.cpp`](mods/virtual-desktop-hotkeys.wh.cpp) | ✅ Listo | `1.0.1` | Cambio directo de escritorios virtuales (`Win + [1-9]`) y envío de ventanas (`Win + Shift + [1-9]`) con auto-creación y recuperación COM. |
| **Hyprland Tiling WM** | [`mods/hypr-tiling-wm.wh.cpp`](mods/hypr-tiling-wm.wh.cpp) | ✅ Listo | `1.0.0` | Auto-acomodo *Master-Stack* y *Monocle* multi-monitor, `Alt + Tab` aislado, controles de ventana y *Drag-to-Swap / Drag-to-Resize*. |
| **Hyprland Smart App Launcher** | [`mods/hypr-app-launcher.wh.cpp`](mods/hypr-app-launcher.wh.cpp) | ✅ Listo | `1.0.0` | Lanzador *Smart Toggle* de 4 slots (abrir → restaurar/enfocar → minimizar sin cerrar) para Antigravity, Gemini y apps personalizadas. |

---

## Módulo A: `virtual-desktop-hotkeys` (`v1.0.1`)

Reemplaza el comportamiento nativo de la barra de tareas de Windows 11 (`Win + [1-9]`) por navegación directa entre escritorios virtuales al estilo Hyprland.

### Atajos de Teclado

| Atajo | Acción |
| :--- | :--- |
| `Win + [1-9]` | Cambia directamente al escritorio virtual `1..9` (crea los faltantes si `autoCreateDesktops = true`). |
| `Win + Shift + [1-9]` | Mueve la ventana activa (`GetForegroundWindow`) al escritorio virtual `1..9`. |

Los atajos nativos con otros modificadores (`Win + Ctrl + [1-9]`, `Win + Alt + [1-9]`, `Win + E`, `Win + D`, `Win + Tab`) conservan su funcionamiento original.

### Matriz de Builds de Windows 11 Soportados

| Versión de Windows 11 | Build / UBR | Perfil COM |
| :--- | :--- | :--- |
| **21H2 / 22H2 Inicial** | `22000.*`, `22621` (`UBR < 2215`) | `V1` (`WithMonitor`) |
| **22H2 / 23H2** | `22621` (`UBR >= 2215`), `22631.*` | `V2` (`NoMonitor`) |
| **24H2 / 25H2 / 26H2** | `26100+`, `26300+` (probado en `26300.9974`) | `V3` (`NoMonitor24H2` con `SwitchDesktopAndMoveForegroundView` en slot 10 y `CreateVirtualDesktop` en slot 11 + sondeo perezoso) |

---

## Módulo B: `hypr-tiling-wm` (`v1.0.0`)

Motor *Master-Stack* y *Monocle* multi-monitor ejecutado en un hilo STA dedicado (`HWND_MESSAGE`) con compensación de bordes DWM (`DWMWA_EXTENDED_FRAME_BOUNDS`), aislamiento reversible de `Alt + Tab` por escritorio virtual (`VirtualDesktopAltTabFilter = 1`), filtrado de elegibilidad de 9 etapas (incluyendo UWP y UIPI) y conservación deliberada de barras de título nativas (`WS_CAPTION`) para no romper aplicaciones con *Client-Side Decorations*.

### Atajos de Teclado y Gestos de Ratón

| Control | Acción |
| :--- | :--- |
| `Win + Shift + Q` | Cierra la ventana activa (`WM_CLOSE`, protegiendo Shell y UIPI; configurable en `closeWindowHotkey`). |
| `Win + Alt + M` | Alterna modo **Monocle** (100% del área útil respetando `outerGap`). |
| `Win + Alt + N` | Minimiza la ventana enfocada y redistribuye las restantes. |
| `Win + Alt + Enter` | Intercambia la ventana enfocada con la ventana Master. |
| `Win + Alt + J` / `K` | Cicla el foco a la siguiente / anterior ventana acoplada del monitor (sigue *Monocle* si está activo). |
| `Win + Alt + F` | Alterna el estado flotante manual de la ventana enfocada. |
| `Win + Alt + H` / `L` | Reduce / incrementa `masterRatio` en pasos configurables (`ratioStep`). |
| `Win + Alt + T` | Pausa / reanuda globalmente el auto-acomodo. |
| **Drag-to-Swap (Ratón)** | Arrastra una ventana acoplada y suéltala sobre otra del mismo monitor para intercambiar posiciones. |
| **Drag-to-Resize (Ratón)** | Arrastra el borde derecho de Master o el borde izquierdo del Stack para recalcular `masterRatio` (`10..90%`). |

---

## Módulo C: `hypr-app-launcher` (`v1.0.0`)

Lanzador ligero con **Smart Toggle** de 3 estados (cerrada → abrir con `ShellExecuteW`; en segundo plano o minimizada → restaurar y enfocar incluso desde otro escritorio virtual; ya enfocada → minimizar sin cerrar) en hilo dedicado con `HWND_MESSAGE` y fallback en `DispatchMessageW` para atajos ocupados por `explorer.exe`.

### Slots por Defecto (`WindhawkModSettings`)

| Slot | Atajo por defecto | Destino | Regla de coincidencia |
| :--- | :--- | :--- | :--- |
| **Slot 1** | `Win + Alt + A` | `Antigravity.exe` (resuelve `%LOCALAPPDATA%\Programs\Antigravity\Antigravity.exe`) | Proceso `Antigravity.exe` |
| **Slot 2** | `Win + Alt + G` | `https://gemini.google.com` | Título contiene `"Gemini"` |
| **Slots 3 y 4** | *(Libres)* | Configurables desde la UI de Windhawk | Proceso y/o título |

---

## Requisitos del Sistema

- **Sistema Operativo:** Windows 11 (`x86-64`).
- **Herramienta:** [Windhawk](https://windhawk.net/) instalado (utiliza su compilador Clang 20 integrado).

## Instalación

### Opción 1: Desde el catálogo oficial de Windhawk (recomendado una vez publicados)
1. Abre **Windhawk** y entra a **Explore**.
2. Busca e instala los módulos que desees:
   - **`Virtual Desktop Hotkeys (Hyprland Style)`**
   - **`Hyprland Tiling WM`**
   - **`Hyprland Smart App Launcher`**

### Opción 2: Compilación manual desde este repositorio
1. Abre **Windhawk** y haz clic en **Create a new mod** (arriba a la derecha).
2. Copia el contenido íntegro del archivo `.wh.cpp` deseado desde la carpeta [`mods/`](mods/) y pégalo en el editor de Windhawk.
3. Haz clic en **Compile mod** y después en **Exit editing mode** para activarlo.

## Documentación Técnica

- Plan arquitectónico maestro y matriz de riesgos (R1–R14): [`docs/designs/windhawk-hyprland-suite.md`](docs/designs/windhawk-hyprland-suite.md).

## Autor

- GitHub: [@angelgcastillocode](https://github.com/angelgcastillocode)

# windhawk-hyprland-suite

Suite de mods de [Windhawk](https://windhawk.net/) en C++20 para replicar funciones clave de **Hyprland** (Linux) en **Windows 11**, inyectándose directamente en `explorer.exe` sin demonios externos ni hooks globales de teclado (`WH_KEYBOARD_LL`).

## Estado de los Módulos

| Módulo | Archivo | Estado | Versión | Descripción |
| :--- | :--- | :--- | :--- | :--- |
| **Virtual Desktop Hotkeys** | [`mods/virtual-desktop-hotkeys.wh.cpp`](mods/virtual-desktop-hotkeys.wh.cpp) | ✅ Listo | `1.0.0` | Cambio directo de escritorios virtuales (`Win + [1-9]`) y envío de ventanas (`Win + Shift + [1-9]`). |
| **Hyprland Tiling WM** | [`mods/hypr-tiling-wm.wh.cpp`](mods/hypr-tiling-wm.wh.cpp) | 🚧 En desarrollo | `0.1.0` | Auto-acomodo dinámico *Master-Stack* multi-monitor con *gaps* configurables. |

---

## Módulo 1: `virtual-desktop-hotkeys` (v1.0.0)

Reemplaza el comportamiento nativo de la barra de tareas de Windows 11 (donde `Win + [1-9]` lanza apps ancladas) por navegación directa entre escritorios virtuales al estilo Hyprland.

### Atajos de Teclado

| Atajo | Acción |
| :--- | :--- |
| `Win + [1-9]` | Cambia inmediatamente al escritorio virtual `1..9`. |
| `Win + Shift + [1-9]` | Mueve la ventana activa (`GetForegroundWindow`) al escritorio virtual `1..9`. |

Los atajos nativos con otros modificadores (`Win + Ctrl + [1-9]`, `Win + Alt + [1-9]`, `Win + E`, `Win + D`, `Win + Tab`) conservan su funcionamiento original sin alteraciones.

### Opciones de Configuración (`WindhawkModSettings`)

| Opción | Por defecto | Descripción |
| :--- | :--- | :--- |
| `autoCreateDesktops` | `true` | Crea automáticamente los escritorios virtuales faltantes hasta `N` si hay menos de `N` escritorios activos. |
| `switchFollowsWindow` | `true` | Cambia automáticamente al escritorio destino después de mover la ventana con `Win + Shift + [1-9]`. |
| `debugLogging` | `false` | Registra detalles de intercepción de `WM_HOTKEY` y sondeo COM en el visor de logs de Windhawk. |

### Arquitectura sin Hooks Globales

- **Intercepción en caliente:** Engancha `user32.dll!DispatchMessageW` dentro de `explorer.exe` con un *fast-path* lock-free (`std::atomic<bool>`) que filtra únicamente mensajes `WM_HOTKEY` con `MOD_WIN` o `MOD_WIN | MOD_SHIFT` sobre las teclas `'1'..'9'`. Funciona al instante al activar o recargar el mod sin reiniciar `explorer.exe` y evita la latencia o conflictos con anti-cheats propios de `WH_KEYBOARD_LL`.
- **Motor COM RAII resiliente:** Resuelve `CurrentBuildNumber` y `UBR` desde el Registro al iniciar, sondea los `IID` compatibles de `IVirtualDesktopManagerInternal` y utiliza punteros inteligentes RAII locales al hilo STA de `explorer.exe`. Ignora automáticamente ventanas protegidas del Shell (`Progman`, `WorkerW`, `Shell_TrayWnd`, `Shell_SecondaryTrayWnd`).

### Matriz de Builds de Windows 11 Soportados

| Versión de Windows 11 | Build / UBR | Perfil COM |
| :--- | :--- | :--- |
| **21H2 / 22H2 Inicial** | `22000.*`, `22621` (`UBR < 2215`) | `V1` (vtable con `HMONITOR`) |
| **22H2 / 23H2** | `22621` (`UBR >= 2215`), `22631.*` | `V2` (vtable sin `HMONITOR`) |
| **24H2 / 25H2 / 26H2** | `26100+`, `26300+` | `V3` (sondeo dinámico de IIDs sin `HMONITOR`) |

---

## Requisitos del Sistema

- **Sistema Operativo:** Windows 11 (`x86-64`).
- **Herramienta:** [Windhawk](https://windhawk.net/) instalado (utiliza su compilador Clang integrado).

## Instalación

### Opción 1: Desde el catálogo oficial de Windhawk (recomendado)
1. Abre **Windhawk**.
2. Ve a **Explore** y busca **`Virtual Desktop Hotkeys (Hyprland Style)`**.
3. Haz clic en **Install**.

### Opción 2: Compilación manual desde este repositorio
1. Abre **Windhawk** y haz clic en **Create a new mod** (arriba a la derecha).
2. Copia el contenido íntegro de [`mods/virtual-desktop-hotkeys.wh.cpp`](mods/virtual-desktop-hotkeys.wh.cpp) y pégalo en el editor de Windhawk.
3. Haz clic en **Compile mod** y después en **Exit editing mode** para activarlo.

## Documentación Técnica

- Plan arquitectónico completo y matriz de riesgos: [`docs/designs/windhawk-hyprland-suite.md`](docs/designs/windhawk-hyprland-suite.md).

## Autor

- GitHub: [@angelgcastillocode](https://github.com/angelgcastillocode)

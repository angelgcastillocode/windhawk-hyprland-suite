# windhawk-hyprland-suite

Suite de mods de [Windhawk](https://windhawk.net/) en C++ para replicar funciones clave de **Hyprland** (Linux) en **Windows 11**, inyectándose directamente en `explorer.exe` sin procesos externos pesados.

## Mods incluidos

1. **`mods/virtual-desktop-hotkeys.wh.cpp`**
   - Cambio rápido entre escritorios virtuales con `Win + [1-9]`.
   - Envío de la ventana activa a otro escritorio virtual con `Win + Shift + [1-9]`.

2. **`mods/hypr-tiling-wm.wh.cpp`**
   - Auto-acomodo dinámico de ventanas (tiling tipo *Master-Stack*) con *gaps* configurables.

## Requisitos

- Windows 11
- [Windhawk](https://windhawk.net/) (compilación integrada con Clang)

## Instalación (desarrollo local)

1. Abre Windhawk y crea un nuevo mod local (o importa el contenido de cualquiera de los archivos `.wh.cpp` en `mods/`).
2. Compila y habilita el mod desde la interfaz de Windhawk.

## Autor

- GitHub: [@angelgcastillocode](https://github.com/angelgcastillocode)

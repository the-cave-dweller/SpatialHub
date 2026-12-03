# SpatialHub · ShaderHub

[English](README.md)

## Instalar

**[Descarga SpatialHub](https://github.com/the-cave-dweller/SpatialHub/releases/latest)** para Linux x86-64. Elige el archivo que tenga el nombre de tu distribución y ábrelo con tu instalador de paquetes.

| Distribución | Paquete |
| --- | --- |
| Debian 13, Ubuntu 24.04 y 26.04 | `.deb` |
| Fedora (elige tu versión), openSUSE Tumbleweed | `.rpm` |
| Arch Linux y CachyOS | `.pkg.tar.zst` |

La primera vez que instales un paquete nativo, ejecuta esto para arrancar el servicio desde tu sesión de KDE Plasma con Wayland.

```bash
spatialhub service enable && spatialhub service start
```

Abre **SpatialHub · ShaderHub** desde el menú de aplicaciones o ejecuta `spatialhub-panel`. Usa `spatialhub-workshop` para abrir el taller opcional de Qt 6. Para actualizar, usa **Versión** en el hub o `spatialhub update`. Las instalaciones nativas se actualizan con el paquete de tu distribución y su gestor. Si instalaste desde el código, el actualizador usa el archivo precompilado de tu distribución cuando está disponible. [Compilar desde el código y consultar los requisitos](docs/GUIA.md#compilar-e-instalar)

En Linux, `spatialhub` es el ejecutable y el nombre que se usa en los scripts nuevos. Los lanzadores y perfiles que ya existen pueden conservar sus nombres de compatibilidad. [Órdenes públicas y compatibilidad, en inglés](CONTRIBUTING.md#public-commands-and-compatibility)

Desde una copia del repositorio también puedes ejecutar `./install.sh --native RUTA_DEL_PAQUETE` para abrir el paquete descargado con el gestor de tu distribución.

## Juegos, vídeo y escritorio en el mismo runtime

SpatialHub lleva tus juegos, tus vídeos y el escritorio de Plasma al 3D sin gafas del **Samsung Odyssey 3D G90XF**. En una pantalla normal, **ShaderHub** añade sombreadores, reescalado y generación de cuadros a juegos y vídeos.

<p align="center"><img src="docs/img/readme/panel-spatialhub.png" width="900" alt="Ajustes de SpatialHub y pestañas de los monitores en KDE Plasma"></p>

- **Juegos.** Lee la profundidad del propio juego en títulos Vulkan compatibles o conviértelo a partir de la imagen. Guarda un perfil de Efectos para un juego o carga uno general. Los juegos lanzados desde el hub usan el monitor seleccionado.
- **Vídeo.** YouTube tiene sus propios ajustes. Los demás reproductores usan el perfil general. Puedes cambiar entre la conversión y el vídeo dividido SBS, o editar los efectos mientras se reproduce.
- **Escritorio Full 3D.** Las ventanas se sitúan delante, detrás y en el plano de la pantalla. Al mover la cabeza, las capas se separan. Los paneles de Plasma se quedan en su sitio y los fondos y salvapantallas 3D comparten el escritorio.
- **Mando.** El botón central abre una rueda con acciones para el escritorio, el vídeo o el juego en curso. Vista abre la guía lateral. En la pestaña Gamepad puedes probar botones, ejes y vibración, y remapear los controles de SpatialHub por modo.

<p align="center"><img src="docs/img/readme/game-and-depth.png" width="900" alt="Cyberpunk 2077 junto a su mapa de profundidad, con el interior del coche más claro que la calle"></p>

La integración completa está pensada para KDE Plasma con Wayland. La lectura de profundidad de juegos se ha probado en NVIDIA y en una escena de prueba con AMD. `spatialhub environment` muestra qué funciona en tu equipo. [Compatibilidad de escritorios](docs/ESCRITORIOS.md)

## Guías y créditos

- [Guía completa](docs/GUIA.md) · [Referencia](docs/REFERENCIA.md) · [Cambios](CAMBIOS.md)
- [Contribuir](CONTRIBUTING.md) · [Licencias](LICENSES/README) · [Créditos](docs/REFERENCIA.md#créditos)

SpatialHub usa la licencia **CC BY-NC-SA 4.0**. Si te sirve y te nace apoyar el proyecto, puedes [invitarle un café a su desarrollador](https://paypal.me/thecavedweller).

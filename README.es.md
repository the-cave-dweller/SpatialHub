# SpatialHub · ShaderHub

[English](README.md)

SpatialHub es un runtime de Linux para juegos, vídeo y escritorio. Maneja el 3D sin gafas del **Samsung Odyssey 3D G90XF** y funciona como **ShaderHub** en pantallas normales.

## Instalar

**[Descarga la última versión](https://github.com/the-cave-dweller/SpatialHub/releases/latest)** para **Linux x86-64**. Elige el archivo que lleva el nombre de tu distribución y ábrelo con tu instalador de paquetes.

| Distribución | Paquete |
| --- | --- |
| Arch Linux y CachyOS | `.pkg.tar.zst` |
| Debian 13, Ubuntu 24.04 y 26.04 | `.deb` |
| Fedora (elige tu versión) y openSUSE Tumbleweed | `.rpm` |

Después de instalar el paquete por primera vez, arranca el servicio desde tu sesión de **KDE Plasma con Wayland**.

```bash
spatialhub service enable && spatialhub service start
```

Abre **SpatialHub** desde el menú de aplicaciones o ejecuta `spatialhub-panel`.

**¿Ya lo tienes?** Abre **Versión** en el hub para buscar e instalar la actualización. El comando actual es `spatialhub update`. Las instalaciones nativas usan el paquete de tu distribución y su gestor. Si instalaste desde el código, se usa el archivo precompilado que corresponda cuando esté disponible.

<details>
<summary>Instalar desde una copia del repositorio</summary>

Ejecuta `./install.sh` para compilar e instalar, o `./install.sh --native RUTA_DEL_PAQUETE` si ya descargaste el paquete. Consulta los [requisitos de compilación](docs/GUIA.md#compilar-e-instalar).

</details>

## Lo que puedes hacer

<p align="center"><img src="docs/img/readme/es/banner.svg" width="960" alt="SpatialHub en azul y ShaderHub en rojo, dos modos del mismo runtime Vulkan"></p>

- **Juega con la profundidad del propio juego.** SpatialHub puede leerla en títulos Vulkan compatibles o calcularla a partir de la imagen. Guarda tus efectos por juego. Los juegos que abras desde el hub usan el monitor elegido.
- **Dale a YouTube sus propios ajustes.** Los demás vídeos usan el perfil general. Cambia entre conversión y 3D lado a lado, ajusta los efectos durante la reproducción y vuelve a Full 3D al salir del vídeo en el Odyssey.
- **Usa todo el escritorio en 3D.** Full 3D separa las ventanas en capas que siguen el movimiento de tu cabeza. Plasma conserva sus paneles y el escritorio admite fondos de vídeo y salvapantallas 3D.
- **Aplica shaders en una pantalla normal.** ShaderHub añade efectos, reescalado y generación de cuadros a juegos y vídeo.
- **Manéjalo desde el sillón.** El botón central abre una rueda para escritorio, vídeo o juego. En la pestaña Gamepad puedes probar los botones y la vibración y cambiar los controles de SpatialHub por modo.

<p align="center"><img src="docs/img/readme/game-and-depth.png" width="900" alt="Cyberpunk 2077 junto a su mapa de profundidad, con el interior del coche más claro que la calle"></p>

Ejecuta `spatialhub environment` para ver qué funciona en tu equipo. [Compatibilidad de escritorios](docs/ESCRITORIOS.md)

## Guías y créditos

- [Guía](docs/GUIA.md) · [Referencia](docs/REFERENCIA.md) · [Cambios](CAMBIOS.md)
- [Contribuir y compatibilidad](CONTRIBUTING.md) · [Licencias](LICENSES/README) · [Créditos](docs/REFERENCIA.md#créditos)

SpatialHub usa **CC BY-NC-SA 4.0**. Si te sirve y te nace apoyar el proyecto, puedes [invitarle un café a su desarrollador](https://paypal.me/thecavedweller).

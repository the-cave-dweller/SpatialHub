<p align="center">
  <img src="docs/img/readme/v3/es/hero.jpg" width="960" alt="Un escritorio pintado con ventanas a distintas profundidades: un editor, una terminal, un gestor de archivos y un juego, con los mosaicos de Ajustes de SpatialHub flotando delante, y el mapa de profundidad que hace el visor de la misma escena">
</p>

<p align="center"><a href="README.md">English</a> · <b>Español</b></p>

**SpatialHub es un runtime de 3D y profundidad para Linux.** Toma la profundidad del propio juego (o de una red neuronal
cuando no la hay), arma las dos vistas y las trama para la lente del **Samsung Odyssey 3D** (G90XF): tu escritorio, tus
vídeos y tus juegos en 3D, sin gafas. En cualquier otra pantalla, el mismo runtime, como **ShaderHub**, da a tus juegos
generación de cuadros, efectos y renderizado neuronal. Hecho desde cero en C++ y Vulkan para KDE Plasma con Wayland.

<p align="center">
  <a href="#instalar"><b>Instalar</b></a> ·
  <a href="#lo-que-tienes">Lo que tienes</a> ·
  <a href="#medido">Medido</a> ·
  <a href="#sin-monitor-3d">¿Sin monitor 3D?</a> ·
  <a href="docs/FUNCIONES.md">Todas las funciones</a> ·
  <a href="CAMBIOS.md">Cambios</a>
</p>

<p align="center"><a href="https://paypal.me/thecavedweller"><img src="docs/img/readme/es/thanks.svg" height="34" alt="♥ Dar las gracias: paypal.me/thecavedweller (opcional)"></a></p>

## Lo nuevo en la 3.5

<img src="docs/img/readme/v3/es/bridge-3.5.png" alt="Diagrama: antes, el juego en la RTX 4090 presenta a su ventana y cada cuadro cruza a la RTX 5080 píxel a píxel, 9 fps cortados en franjas; en la 3.5, la capa de SpatialHub dentro del juego copia cada cuadro terminado y su profundidad a una memoria que leen las dos tarjetas, y el visor en la RTX 5080 muestra cuadros enteros, 60 fps">

- **El puente propio entre tarjetas gráficas.** Con el juego en una tarjeta y el monitor en otra, la capa que va dentro del juego lleva cada cuadro terminado y su profundidad directamente al visor en la tarjeta del monitor, en vez de la ruta de la ventana, que cruzaba de tarjeta píxel a píxel. NINJA GAIDEN 2 en una RTX 4090 con el monitor 3D en una RTX 5080: de 9 a 60 fps.
- **Dos tarjetas, de punta a punta.** Los juegos van de verdad a la tarjeta de render, Gamescope se queda con el juego, y el renderizado neuronal, Weft y los efectos de ReShade pueden trabajar en la tarjeta del monitor. Ajustes › Offload dice la ruta del próximo juego.
- **Profundidad y renderizado neuronal más finos.** La profundidad de Cyberpunk 2077 sigue los giros de cámara, «Detalle donde miras» empieza con profundidad y caras, y con SpatialHub Neural 0.5.29 la entrada de Ray Reconstruction ya no deja estela en movimiento.
- **Un panel a la derecha.** Categorías más grandes y animadas, pestañas que se arrastran a cualquier borde, y ShaderHub pregunta una vez en cada monitor sin 3D.

## Lo que tienes

<table>
<tr>
<td width="50%" valign="top">
<img src="docs/img/readme/v3/es/card-full3d.jpg" alt="La ventana de un juego delante de un editor y un reproductor, con el mapa de profundidad del propio juego al lado">
<b>Escritorio, vídeos y juegos en 3D.</b> Cada ventana a su profundidad, y los juegos con la profundidad que dibujan ellos.
<a href="docs/FUNCIONES.md#full-3d-en-el-escritorio">Más</a>
</td>
<td width="50%" valign="top">
<img src="docs/img/readme/v3/es/chart-weft.svg" alt="Gráfico: a 60 cuadros reales y 165 Hz, FIFO y Justo a tiempo paran en 165 imágenes por segundo, Mailbox muestra de 120 a 360 de x2 a x6">
<b>Generación de cuadros Weft, de x2 a x6.</b> La nuestra, en todos los juegos: FIFO, Justo a tiempo o Mailbox con cada cuadro generado.
<a href="docs/FUNCIONES.md#vídeos-y-generación-de-cuadros">Más</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/card-neural.jpg" alt="La ventana de un juego partida por la mitad: solo DLSS a la izquierda, DLSS más SpatialHub Neural a la derecha">
<b>Renderizado neuronal.</b> La red de DLSS 5 antes de DLSS dentro del juego, o sobre la imagen terminada en el visor.
<a href="https://github.com/the-cave-dweller/spatialhub-neural">Complemento</a>
</td>
<td valign="top">
<img src="docs/img/readme/v3/card-zones.jpg" alt="Un escritorio teñido por la vista de depuración: detalle completo donde miras, una franja de caída y los bordes sin tocar">
<b>Detalle donde miras.</b> Detalle completo donde miras y más ligero a los lados: la red pasa de 30,6 a 15,5 ms.
<a href="docs/FUNCIONES.md#renderizado-neuronal">Más</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/card-looks.jpg" alt="El mismo recorte de un juego sin modelo y con cinco aspectos">
<b>Comparar dos modelos, y aspectos.</b> Otro modelo o uno de tus aspectos al otro lado de la raya.
<a href="https://github.com/the-cave-dweller/spatialhub-neural#models">Modelos</a>
</td>
<td valign="top">
<img src="docs/img/readme/v3/es/chart-offload.svg" alt="Esquema: la RTX 4090 dibuja el juego y manda 12 bytes por punto por PCIe 4.0 x4; la RTX 5080 corre la red y devuelve 4; Raji pasa de 47,8 a 67,6 fps">
<b>Offload a tu segunda tarjeta.</b> La red, Weft o ShaderBeam en la tarjeta que no dibuja el juego.
<a href="docs/FUNCIONES.md#dos-tarjetas-gráficas">Más</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/es/card-settings.jpg" alt="Los mosaicos de Ajustes y la página de Complementos con sus tarjetas, sobre un escritorio">
<b>Ajustes en mosaicos, Complementos en tarjetas.</b> Un mosaico por sección; cada complemento con su estado, su interruptor y su actualización.
<a href="docs/FUNCIONES.md#complementos">Más</a>
</td>
<td valign="top">
<img src="docs/img/readme/v3/es/card-smoke.jpg" alt="La página de Smoke: vigilando, un juego con algo apagado, dos acciones y dónde actuó">
<b>Smoke, el monitor anticrasheo.</b> Si SpatialHub frena un juego, Smoke se aparta en ese juego y te lo dice.
<a href="#qué-funciona-y-dónde">Más</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/es/card-calibration.jpg" alt="Calibración de la cabeza: una cara en el centro y nueve puntos, cinco en verde, «Mira a cada punto y quédate quieto»">
<b>Calibrar el seguimiento de la cabeza</b>. Mira al centro y luego a ocho puntos de los bordes: el 3D sigue a tus ojos.
<a href="docs/FUNCIONES.md#el-seguimiento-de-la-cabeza-más-ligero">Más</a>
</td>
<td valign="top">
<img src="docs/img/readme/v3/es/card-wheel.jpg" alt="El círculo del mando sobre un escritorio: hub, complementos, efectos, FPS, captura y cerrar">
<b>El círculo del mando.</b> El hub, los efectos, el monitor de FPS y las acciones de KDE, desde el mando.
<a href="docs/FUNCIONES.md#el-mando-en-todo-el-escritorio">Más</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/card-plugins.jpg" alt="Esqueletos y un búho de salvapantallas en 3D bailando sobre un escritorio con ventanas">
<b>Complementos.</b> Un núcleo pequeño; el renderizado neuronal, las escenas de los salvapantallas y los tuyos como complementos.
<a href="https://github.com/the-cave-dweller/spatialhub-plugins">Escribe uno</a>
</td>
<td valign="top">
<img src="docs/img/readme/toasters-windows.png" alt="Tostadoras voladoras en 3D sobre un escritorio con ventanas">
<b>Salvapantallas en 3D y fondos que se mueven.</b> Veinte escenas sobre tus ventanas, en plano en cualquier otra pantalla.
<a href="docs/FUNCIONES.md#salvapantallas-en-3d-y-fondos-que-se-mueven">Más</a>
</td>
</tr>
</table>

## Medido

<p align="center"><img src="docs/img/readme/v3/es/chart-measured.svg" width="880" alt="Antes y después: Weft en tejidos de rayas 19,6 → 46,5 dB; irregularidad de los pasos en Mailbox 0,58 → 0,36; vídeo de 24/25 a x6, variación 7,9 → 1,8 ms; Spyro en la sesión 3D 8 → 206 fps; neuronal en la otra tarjeta 47,8 → 67,6 fps; Detalle donde miras 30,6 → 15,5 ms"></p>

Todas las cifras se midieron en una RTX 4090 y una RTX 5080; el equipo y las condiciones van debajo de cada barra, y el
método está en [CAMBIOS.md](CAMBIOS.md).

## ¿Sin monitor 3D?

<img align="right" src="docs/img/readme/v3/es/card-2d.jpg" width="440" alt="Los Ajustes de ShaderHub en un monitor normal, con sus primeros pasos: Weft, efectos, renderizado neuronal y la segunda tarjeta">

**ShaderHub te sigue dando mucho.** En cualquier monitor, el mismo runtime se vuelve ShaderHub:

- **Weft**, generación de cuadros de x2 a x6, en todos los juegos.
- **Efectos**: sombreadores de ReShade sobre cualquier juego, en el visor o dentro del juego.
- **Renderizado neuronal** con el complemento [SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural) (NVIDIA RTX 40 o más nueva).
- **Una segunda tarjeta** que le quita la red, Weft o ShaderBeam a la que dibuja el juego.
- **Smoke**, el círculo del mando, los complementos y ajustes por juego para todo ello.

Ajustes empieza con **Primeros pasos**, que dicen qué funciona en tu monitor.

<br clear="right">

## Instalar

SpatialHub corre en **Linux x86-64** con **KDE Plasma en Wayland** y una tarjeta gráfica con Vulkan 1.3.

**En una línea, en la terminal:**

```bash
curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/SpatialHub/main/get.sh | sh
```

[get.sh](get.sh) busca tu distribución, baja su paquete de la
[última versión](https://github.com/the-cave-dweller/SpatialHub/releases/latest), lo comprueba con su `.sha256` y lo
instala con tu gestor de paquetes, que te pide la clave. `--dry` muestra lo que haría, `--no-workshop` deja fuera el
Taller de Qt (opcional) y `--download-only CARPETA` solo baja y comprueba.

**O elige tu paquete** en la [última versión](https://github.com/the-cave-dweller/SpatialHub/releases/latest). Cada
archivo lleva la versión y el commit, y tiene su `.sha256` al lado (`sha256sum -c ARCHIVO.sha256`):

| Distribución | Paquete | Instalar, en la carpeta de descarga |
| --- | --- | --- |
| **Arch**, CachyOS, EndeavourOS, Manjaro | [`spatialhub-<versión>-<commit>-arch-x86_64.pkg.tar.zst`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo pacman -U spatialhub*-arch-x86_64.pkg.tar.zst` |
| **Debian 13** | [`spatialhub-…-debian-13-x86_64.deb`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo apt install ./spatialhub*-debian-13-x86_64.deb` |
| **Ubuntu 26.04** | [`spatialhub-…-ubuntu-26.04-x86_64.deb`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo apt install ./spatialhub*-ubuntu-26.04-x86_64.deb` |
| **Ubuntu 24.04**, Mint 22, Pop!_OS 24.04 | [`spatialhub-…-ubuntu-24.04-x86_64.deb`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo apt install ./spatialhub*-ubuntu-24.04-x86_64.deb` |
| **Fedora 45** | [`spatialhub-…-fedora-45-x86_64.rpm`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo dnf install ./spatialhub*-fedora-45-x86_64.rpm` |
| **Fedora 44** | [`spatialhub-…-fedora-44-x86_64.rpm`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo dnf install ./spatialhub*-fedora-44-x86_64.rpm` |
| **openSUSE Tumbleweed** | [`spatialhub-…-opensuse-tumbleweed-x86_64.rpm`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo zypper install --allow-unsigned-rpm ./spatialhub*-opensuse-tumbleweed-x86_64.rpm` |

| También | Dónde |
| --- | --- |
| **Taller de Qt** (opcional) | `spatialhub-workshop-…` al lado de cada paquete; los patrones de arriba instalan los dos |
| **Archivos precompilados** para instalar desde el código y para el actualizador | la versión continua [`paquetes`](https://github.com/the-cave-dweller/SpatialHub/releases/tag/paquetes) (`spatialhub-<versión>-<commit>-<distribución>-x86_64.tar.zst`) |
| **Complemento de renderizado neuronal** | [`spatialhub-neural-<versión>-x86_64.tar.zst`](https://github.com/the-cave-dweller/spatialhub-neural/releases/latest) y su `.sha256`, o `curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh \| sh`, o márcalo en la ventana del primer inicio |

**Primer inicio.** Desde tu sesión KDE Plasma con Wayland: `spatialhub service enable && spatialhub service start` y
abre **SpatialHub** en el menú de aplicaciones. Una ventana ofrece lo esencial y los complementos; **Ahora no** la salta.

**Actualizar.** Ajustes › Programa, o `spatialhub update`: la instalación nativa recibe el paquete de tu distribución de
la nueva versión (con su suma comprobada, instalado con pacman, apt, dnf o zypper); la instalación desde el código usa el
archivo de `paquetes` y solo compila si no lo hay. Los complementos se actualizan solos (Ajustes › Complementos ›
Actualizaciones). `spatialhub rollback` vuelve una versión atrás.

**Desinstalar.** Cierra Steam antes y ejecuta `spatialhub uninstall` (`spatialhub uninstall all` quita también MAKO y
los efectos descargados; `--dry` solo dice lo que haría). También sirve tu gestor de paquetes, por ejemplo
`sudo pacman -R spatialhub-workshop spatialhub`.

<details>
<summary><b>Desde el código</b></summary>

```bash
git clone https://github.com/the-cave-dweller/SpatialHub.git
cd SpatialHub
./install.sh               # instala las dependencias con tu gestor de paquetes, compila e instala
```

`./install.sh --deps-only` instala solo las dependencias; `./install.sh --native PAQUETE` instala un paquete ya bajado
con las herramientas de tu distribución. [Requisitos](docs/GUIA.md#compilar-e-instalar) ·
[Si vienes de la 2.6.x](docs/FUNCIONES.md#si-vienes-de-la-26x)

</details>

## Qué funciona y dónde

| | |
|---|---|
| **Escritorio** | KDE Plasma con Wayland: todo. En los demás, `spatialhub environment` dice qué funciona. [Detalles](docs/ESCRITORIOS.md) (en inglés) |
| **Tarjeta gráfica** | Vulkan 1.3. Hecho y probado en NVIDIA; el renderizado neuronal pide una RTX 40 o más nueva. En AMD, la profundidad del juego está probada en una escena de prueba, aún no en juegos de verdad |
| **Monitor 3D** | Samsung Odyssey 3D G90XF; conecta su cable USB-B para la cámara y la lente. `spatialhub doctor` dice lo que encuentra |
| **Si un juego va lento** | Smoke vigila el trabajo de SpatialHub dentro de cada juego. Si leer la profundidad lo frena mucho, primero la copia menos veces y después pasa a la red de profundidad: el 3D sigue. `spatialhub smoke list` dice qué hizo; `spatialhub smoke on APPID` lo devuelve |
| **Windows y macOS** | Todavía no: [Windows](docs/PORT-WINDOWS.md), [macOS](docs/PORT-MAC.md), en inglés · [cómo se gestionan las variantes](docs/PLATFORMS.md) |

## Más

- [Todas las funciones](docs/FUNCIONES.md) · [cada ajuste y atajo](docs/REFERENCIA.md) · [manual completo](docs/GUIA.md) · [guía corta en inglés](docs/GUIDE.md) · [cambios](CAMBIOS.md)
- [Contribuir](CONTRIBUTING.md) · [pautas de runtime e interfaz](docs/RUNTIME-UI.md) · [de rendimiento](docs/RUNTIME-PERFORMANCE.md#rules) · [la profundidad del juego sin DLSS](docs/PROFUNDIDAD-FSR.md) (en inglés)
- Las imágenes de esta página se pintan en la CPU con `python3 tools/readme_visuals.py` (sin escritorio real ni datos personales); las cifras de los gráficos son las medidas de CAMBIOS.md.

## Créditos

Hecho sobre el trabajo de [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) y
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player), con
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2), [YuNet](https://github.com/opencv/opencv_zoo),
el [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator) según lo adaptó
[ShaderBeam](https://github.com/mausimus/ShaderBeam), y el aspecto y la letra de
[vkDaedalus](https://github.com/Daaboulex/vkDaedalus) ([Barlow](https://github.com/jpt/barlow), SIL OFL 1.1).
La lista entera está en la [referencia](docs/REFERENCIA.md#créditos). Licencia: [PolyForm Noncommercial 1.0.0](LICENSE):
libre para cualquier uso no comercial; el autor se reserva el uso comercial, y para eso se le pide permiso. Las versiones
anteriores conservan la licencia con la que se publicaron ([LICENSES](LICENSES/README)).

Si SpatialHub te sirve y te nace dar las gracias, un café se agradece en
[paypal.me/thecavedweller](https://paypal.me/thecavedweller). Es del todo opcional: el programa es el mismo para todos.

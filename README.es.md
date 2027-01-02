<p align="center"><a href="https://paypal.me/thecavedweller"><img src="docs/img/readme/es/thanks.svg" height="34" alt="Apoya SpatialHub en PayPal"></a></p>

# SpatialHub 4.0.8

**[Instalar](#instalar) · [Actualizar](#actualizar) · [Guía del mando](docs/CONSOLA.md) · [Todas las funciones](docs/FUNCIONES.md) · [English](README.md)**

Elige un juego con el mando, ajusta la imagen mientras juegas y vuelve a tus ventanas abiertas.
**Escritorio** y **Consola** comparten la misma sesión de KDE Plasma en Wayland.

![Consola de SpatialHub con cinco portadas y los accesos del mando](docs/img/readme/v4/games-es.png)

En una pantalla convencional, **ShaderHub** ofrece perfiles por juego, efectos de ReShade y generación de cuadros con **Weft**.
En el **Samsung Odyssey 3D G90XF**, SpatialHub también muestra juegos, vídeos y el escritorio en 3D sin gafas.
Usa la profundidad del propio juego cuando está disponible o la estima con un modelo compatible.

## Del escritorio al sofá

| [Escritorio](docs/GUIA.md) | [Consola](docs/CONSOLA.md) |
| --- | --- |
| ![Biblioteca de escritorio con portadas locales](docs/img/readme/v4/desktop-es.png) | ![Inicio de Consola con la última partida y accesos a Steam](docs/img/readme/v4/console-es.png) |
| Busca por título, filtra por tienda y marca tus favoritos. Para quitar uno, haz clic derecho en su portada de la fila móvil y elige **Quitar de favoritos**. | Elige **Consola** en la barra superior o ejecuta `spatialhub settings --console`. Entra a tu última partida, a la biblioteca o a Steam. Pulsa **B** desde Inicio para volver a Plasma. |

### Novedades

- **[Mueve los controles en pantalla](docs/FUNCIONES.md#mover-los-controles-en-pantalla).** En **Ajustes → Interfaz → Elementos en pantalla**, arrastra y gira los controles. Las luces de arranque siguen los bordes que elijas.
- **Acceso más rápido a las actualizaciones.** Abre **Ajustes → Programa** sin esperar a que se comprueben las versiones de los complementos. Si haces doble clic en la categoría, el segundo clic ya no cambia un ajuste de la página que se abre.
- **Abre la versión instalada.** El actualizador reconoce los accesos estándar de las versiones de prueba, incluida Neo, guarda una copia y dirige el menú al panel instalado. Conserva los comandos personalizados.
- **Integraciones más rápidas.** Puedes consultar tus ajustes generales y desplegar secciones mientras el panel revisa las carpetas de Steam. Al terminar la revisión se habilita la edición.
- **Una sola barra de desplazamiento.** En Juegos, elige una letra para saltar a ese grupo o usa la rueda. El alfabeto sigue al puntero a cualquiera de los dos lados. Recientes conserva su barra normal.
- **Tus tiendas en una sola vista.** Explora los títulos de Steam y los juegos instalados con Heroic, Lutris o Faugus. Con **Sincronizar bibliotecas** puedes actualizar todas las cuentas vinculadas o una sola tienda. Las cuentas disponibles se revisan en segundo plano cada seis horas. Steam gestiona el inicio de sesión y las compras.
- **Menos espera al volver.** El panel carga el catálogo y las imágenes en segundo plano y reutiliza las entradas y miniaturas que siguen iguales. Si el juego solo tiene un icono pequeño o le falta la imagen, genera una portada local con su título. Cuando encuentra la portada original, le da prioridad.
- **Accesos a tu gusto.** Arrastra una categoría de Ajustes a la barra de pestañas. Usa la chincheta de la esquina para elegir dónde abre el panel. En Juegos puedes cambiar entre mando y ratón sin perder la selección.

<details>
<summary><b>Imagen, rendimiento e integraciones</b></summary>

![Categorías de Ajustes de SpatialHub](docs/img/readme/v4/settings-es.png)

- Elige **Weft** de ×2 a ×6 en juegos compatibles. En **Ajustes → Distribuidor de carga entre tarjetas** puedes consultar qué tarjeta dibuja el juego y cuál presenta la imagen. El puente directo puede pasar cuadros de una a otra incluso con los efectos y la profundidad desactivados. Los juegos protegidos conservan la captura de ventana.
- Calibra el seguimiento de la cabeza desde el mando. El visor se adapta a tu postura, se centra cuando te alejas y libera los recursos de captura al cerrar cada sesión.
- Instala archivos ZIP de confianza en **Ajustes → Complementos**. Cada complemento puede buscar actualizaciones en GitHub y volver a su versión anterior. Consulta la [API](docs/PLUGIN-API.md), los [ejemplos](examples/hello/) y las [funciones de imagen](docs/FUNCIONES.md).
- [Soporte de Windows](docs/WINDOWS-SUPPORT.md) conecta la biblioteca de Linux con los accesos de Guesthouse. El visor nativo de Windows sigue en pruebas.

</details>

[Notas de la versión 4.0.8 en inglés](docs/releases/v4.0.8.md) · [Historial completo](CAMBIOS.md) · [Compatibilidad de pantallas y pruebas SBS](docs/research/sbs/README.md)

## Actualizar

Cierra el panel anterior y ejecuta `spatialhub update` en una terminal. En la 2.2 o la 2.5 usa `odysseyvk actualizar`.
Vuelve a abrir el panel y comprueba la versión con `spatialhub --version`. Se conservan la calibración, los perfiles de juego y los accesos.

- **Los paquetes nativos** usan el gestor de tu distribución. Hasta la 2.6.29, el actualizador puede instalar solo el programa principal. Recupera el editor Qt opcional con `spatialhub plugin install-workshop`.
- **Las instalaciones desde código** usan el archivo precompilado correspondiente cuando está disponible. Con `spatialhub rollback` puedes consultar las versiones guardadas.
- **Si todavía aparece el menú anterior**, cierra el panel viejo. En una instalación nativa ejecuta `bash /usr/lib/odysseyvk/desktop-migration.sh --prepare` con tu usuario de escritorio y repite el comando con `--verify`. El asistente respalda los accesos originales y avisa si encuentra comandos personalizados. [Migración y recuperación](docs/DESKTOP-MIGRATION.md)

<details>
<summary><b>Más funciones y mediciones de versiones anteriores</b></summary>

## Funciones de imagen

<table>
<tr>
<td width="50%" valign="top">
<img src="docs/img/readme/v3/es/card-full3d.jpg" alt="La ventana de un juego delante de un editor y un reproductor, con el mapa de profundidad del propio juego al lado">
<b>Escritorio, vídeos y juegos en 3D.</b> Cada ventana a su profundidad, y los juegos con la profundidad que dibujan ellos.
<a href="docs/FUNCIONES.md#full-3d-en-el-escritorio">Más</a>
</td>
<td width="50%" valign="top">
<img src="docs/img/readme/v3/es/chart-weft.svg" alt="Gráfico: a 60 cuadros reales y 165 Hz, FIFO y Justo a tiempo paran en 165 imágenes por segundo, Mailbox muestra de 120 a 360 de x2 a x6">
<b>Weft incluido, de ×2 a ×6.</b> Elige FIFO, Justo a tiempo o Mailbox para presentar los cuadros generados en juegos compatibles.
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

- **Weft** genera cuadros intermedios con factores de ×2 a ×6 en juegos compatibles.
- **Efectos**: sombreadores de ReShade sobre cualquier juego, en el visor o dentro del juego.
- **Renderizado neuronal** con el complemento [SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural) (NVIDIA RTX 40 o más nueva).
- **Una segunda tarjeta** que le quita la red, Weft o ShaderBeam a la que dibuja el juego.
- **Smoke**, el círculo del mando, los complementos y ajustes por juego para todo ello.

Ajustes empieza con **Primeros pasos**, que dicen qué funciona en tu monitor.

<br clear="right">

</details>

## Instalar

SpatialHub corre en **Linux x86-64** con **KDE Plasma en Wayland** y una tarjeta gráfica con Vulkan 1.3.

**Ubuntu 24.04 y derivadas.** El paquete incluye Escritorio y Consola. El taller Qt se instala por separado. Esta compilación carece de OpenCV 4.8 o posterior y ONNX Runtime, por lo que no incluye seguimiento de cabeza ni conversión de 2D a 3D.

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
| **Complemento de renderizado neuronal** | [`spatialhub-neural-<versión>-x86_64.tar.zst`](https://github.com/the-cave-dweller/spatialhub-neural/releases/latest) y su `.sha256`, o `curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh \| SPATIALHUB_PLUGIN_HOST_QUERY=1 sh`, o márcalo en la ventana del primer inicio |

**Primer inicio.** Desde tu sesión KDE Plasma con Wayland: `spatialhub service enable && spatialhub service start` y
abre **SpatialHub** en el menú de aplicaciones. Una ventana ofrece lo esencial y los complementos; **Ahora no** la salta.

**Actualizar.** Ajustes › Programa, o `spatialhub update`: la instalación nativa recibe el paquete de tu distribución de
la nueva versión (con su suma comprobada, instalado con pacman, apt, dnf o zypper); la instalación desde el código usa el
archivo de `paquetes` y solo compila si no lo hay. Los complementos se actualizan solos (Ajustes › Complementos ›
Actualizaciones). En instalaciones desde el código, `spatialhub rollback` muestra las versiones guardadas. Para volver atrás con paquetes nativos, usa el gestor de la distribución.

**Desinstalar.** Cierra Steam antes y ejecuta `spatialhub uninstall` (`spatialhub uninstall all` quita también MAKO y
los efectos descargados; `--dry` solo dice lo que haría). También sirve tu gestor de paquetes, por ejemplo
`sudo pacman -R spatialhub-workshop spatialhub`.

### Desde el código

```bash
git clone https://github.com/the-cave-dweller/SpatialHub.git
cd SpatialHub
./install.sh               # instala las dependencias con tu gestor de paquetes, compila e instala
```

`./install.sh --deps-only` instala solo las dependencias; `./install.sh --native PAQUETE` instala un paquete ya bajado
con las herramientas de tu distribución. [Requisitos](docs/GUIA.md#compilar-e-instalar) ·
[Si vienes de la 2.6.x](docs/FUNCIONES.md#si-vienes-de-la-26x)

## Qué funciona y dónde

| | |
|---|---|
| **Escritorio** | Consola está diseñada para KDE Plasma sobre Wayland. En otros escritorios, consulta `spatialhub environment`. [Detalles](docs/ESCRITORIOS.md) (en inglés) |
| **Tarjeta gráfica** | Vulkan 1.3. Hecho y probado en NVIDIA; el renderizado neuronal pide una RTX 40 o más nueva. En AMD, la profundidad del juego está probada en una escena de prueba, aún no en juegos de verdad |
| **Monitor 3D** | Samsung Odyssey 3D G90XF; conecta su cable USB-B para la cámara y la lente. `spatialhub doctor` dice lo que encuentra |
| **Si un juego va lento** | Smoke vigila el trabajo de SpatialHub dentro de cada juego. Si leer la profundidad lo frena mucho, primero la copia menos veces y después pasa a la red de profundidad: el 3D sigue. `spatialhub smoke list` dice qué hizo; `spatialhub smoke on APPID` lo devuelve |
| **macOS** | [Propuesta de adaptación](docs/PORT-MAC.md) · [Plataformas](docs/PLATFORMS.md) |

## Más

- [Todas las funciones](docs/FUNCIONES.md) · [cada ajuste y atajo](docs/REFERENCIA.md) · [manual completo](docs/GUIA.md) · [guía corta en inglés](docs/GUIDE.md) · [cambios](CAMBIOS.md)
- [Contribuir](CONTRIBUTING.md) · [pautas de runtime e interfaz](docs/RUNTIME-UI.md) · [de rendimiento](docs/RUNTIME-PERFORMANCE.md#rules) · [la profundidad del juego sin DLSS](docs/PROFUNDIDAD-FSR.md) (en inglés)
- El propio programa dibuja las vistas de la 4.0 con una biblioteca ficticia. [Cómo reproducirlas](tools/render-release-gallery.sh)

## Créditos

Gracias a [Noa3](https://github.com/Noa3) por sus aportes al seguimiento de la cámara, la selección de pantalla,
el menú de la bandeja y los controles del panel. Consulta [quiénes han contribuido y sus aportes](CONTRIBUTORS.md).

Hecho sobre el trabajo de [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) y
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player), con
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2), [YuNet](https://github.com/opencv/opencv_zoo),
el [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator) según lo adaptó
[ShaderBeam](https://github.com/mausimus/ShaderBeam), y el aspecto y la letra de
[vkDaedalus](https://github.com/Daaboulex/vkDaedalus) ([Barlow](https://github.com/jpt/barlow), SIL OFL 1.1).
La [referencia](docs/REFERENCIA.md#créditos) recoge los créditos de los componentes.

## Licencia

Desde la versión 4.0, la [SpatialHub Personal Use License 1.0](LICENSE) cubre el trabajo propio
del autor en SpatialHub. Permite gratis el uso privado personal y familiar en el hogar y las copias
del código fuente bajo las mismas condiciones. Las variantes modificadas deben identificarse y
cambiar de nombre. Redistribuir binarios o instaladores, prestar servicios a terceros y usar el
programa con fines comerciales o en organizaciones requiere permiso escrito. La sección 4.6 permite
monetizar reseñas, tutoriales, pruebas de rendimiento y transmisiones independientes. Las
contribuciones son bienvenidas: consulta la sección 3 y [las normas para contribuir](CONTRIBUTING.md).

Las [versiones previas y los componentes de terceros](LICENSES/README), incluidos los aportes de
Noa3, conservan sus licencias originales.

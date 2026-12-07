<p align="center">
  <img src="docs/img/readme/es/banner.svg" width="960" alt="SpatialHub, un runtime de 3D y profundidad para Linux: 3D sin gafas en el Samsung Odyssey 3D. ShaderHub: sombreadores, profundidad y generación de cuadros en cualquier pantalla.">
</p>

[English](README.md) · **Español**

**SpatialHub es un runtime de 3D y profundidad para Linux.** Está entre tus juegos, tus vídeos y tu escritorio y la
pantalla: toma la profundidad del propio juego (o de una red neuronal cuando no la hay), arma las dos vistas y las trama
para la lente del Samsung Odyssey 3D (G90XF), sin gafas. En cualquier otra pantalla, el mismo runtime, como
**ShaderHub**, da a tus juegos y vídeos sombreadores, profundidad para los efectos y generación de cuadros.

No es un programa más que haya que abrir: vive en el escritorio (KDE Plasma, sus atajos, fondos y salvapantallas), en
los lanzadores que ya usas (Steam, Heroic, Lutris, Faugus, y Epic, GOG y Amazon con tu propia cuenta) y en las
herramientas de alrededor de tus juegos (gamescope, MAKO, vkDaedalus, efectos de ReShade, Neural Forge, MangoHud), y se
enciende solo cuando un juego o un vídeo lo necesita. Samsung solo publica su programa para Windows; este está hecho
desde cero en C++ y Vulkan.

<p align="center"><a href="https://paypal.me/thecavedweller"><img src="docs/img/readme/es/thanks.svg" height="34" alt="♥ Dar las gracias: paypal.me/thecavedweller (opcional)"></a></p>

## Lo nuevo de la 3.0

<table>
<tr>
<td width="50%" valign="top">

**🧩 Complementos, elegidos al empezar.** Un núcleo pequeño y lo demás como complementos que instalas, apagas o quitas
cuando quieras: **Ajustes › Complementos**, una ventana de primer inicio con lo esencial y `spatialhub plugin` en la
terminal. El Taller de Qt va ahora en su propio paquete: Qt ya no es obligatorio.

**🧠 Renderizado neuronal propio.** El complemento
[SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural) corre la red antes de DLSS dentro del juego
y sobre la imagen terminada en el visor: escritorio, vídeos y cualquier juego. **Detalle donde miras** deja el detalle
completo donde miras, **Caras con detalle** sigue hasta tres caras, **Comparar con** pone dos modelos a cada lado de la
raya y cada **pase** dice si cubre el área o la imagen entera.

**🔀 Renderizado neuronal en tu segunda tarjeta.** Con dos tarjetas gráficas, Ajustes › Offload lleva la red a la
otra. La ida y vuelta solo lleva lo que la red necesita, y *Automática* la elige cuando sale a cuenta: Raji pasó de 47,8
a 67,6 cuadros por segundo (80,3 sin modelo). El enlace PCIe cuenta: Offload dice lo que cruza con el enlace de hoy y
con x8, y avisa con x4.

**📥 El modelo de DLSS desde Descargas.** Deja tu propio `nvngx_dlssnr.dll` en Descargas: al siguiente inicio el
complemento extrae el modelo solo y te avisa de que ya puedes borrar el archivo. Sin Neural Forge.

</td>
<td width="50%" valign="top">

**🎞️ Weft hasta x6, parejo en los vídeos.** Nuestra generación de cuadros va ahora de x2 a x6 sin fantasmas en los
tejidos de rayas, lleva los vídeos de 24 y 25 cuadros a su propio compás (el vaivén de cada imagen baja de 7,9 a 1,8 ms
en x6) y con **Mailbox** presenta todos los cuadros generados: 60 cuadros en x6 son 360 imágenes por segundo.

**▶️ `spatialhub play` por mpv.** Los archivos se abren en mpv, a pantalla completa en el monitor 3D, con decodificación
por GPU y HDR donde mpv lo admite, y el servicio pone la ventana en 3D al momento. El núcleo ya no enlaza libmpv: las
órdenes arrancan en unos 14 ms en vez de 52.

**⚡ Prioridad en tiempo real con los paquetes.** Todos los paquetes nativos dan ahora el permiso de prioridad del
visor al instalar y al actualizar. Se comprueba con `getcap /usr/lib/odysseyvk/odysseyvk-priority`.

**🖥️ Y más:** efectos de ReShade en el escritorio Full 3D, un solo rastreo de la cabeza para el paralaje y el área de
detalle, visores que siguen al HDR de la pantalla y ventanas que ya no tapan la esquina de un vídeo en 3D.

</td>
</tr>
</table>

<p align="center"><img src="docs/img/readme/detail-where-you-look.jpg" width="960" alt="Un escritorio con ventanas teñido por la vista de depuración: el área de detalle completo en verde, su caída suave en amarillo y el recuadro propio de cada cara en cian"></p>
<p align="center"><sub>Detalle donde miras, con caras: la vista de depuración tiñe el área completa (verde), su caída (amarillo) y cada cara (cian).</sub></p>

[Todos los cambios, en CAMBIOS.md](CAMBIOS.md) · [Todo lo de la 2.0](docs/REFERENCIA.md#lo-nuevo-de-la-20)

## Lo más destacado

<p align="center"><img src="docs/img/readme/screensavers-windows.png" width="960" alt="Figuras de salvapantallas en 3D flotando sobre un escritorio con ventanas"></p>

| | |
| --- | --- |
| **La profundidad del propio juego** | Leída del búfer de profundidad del juego con `ODYSSEYVK=1`, o de DLSS; una red neuronal para todo lo demás. [Más](docs/FUNCIONES.md#la-profundidad-sale-del-propio-juego) |
| **3D sin gafas** | Dos vistas tramadas para la lente del Odyssey 3D, con bordes limpios en movimiento y los dos ojos sin fantasmas. [Más](docs/FUNCIONES.md#los-dos-ojos-limpios) |
| **Vídeos y Weft** | Cualquier vídeo en 3D, y nuestra propia generación de cuadros de x2 a x6. [Más](docs/FUNCIONES.md#vídeos-y-generación-de-cuadros) |
| **Efectos y renderizado neuronal** | Efectos de ReShade en el visor o dentro del juego, y renderizado neuronal con el complemento SpatialHub Neural. [Más](docs/FUNCIONES.md#efectos-en-el-visor-o-en-el-juego) |
| **Escritorio Full 3D** | Todo el escritorio KDE Plasma en 3D, ventana a ventana. [Más](docs/FUNCIONES.md#full-3d-en-el-escritorio) |
| **Salvapantallas y fondos** | Salvapantallas en 3D y fondos de vídeo con relieve. [Más](docs/FUNCIONES.md#salvapantallas-en-3d-y-fondos-que-se-mueven) |
| **El mando en todas partes** | Un lanzador circular, un teclado en pantalla y el hub, todo con el mando. [Más](docs/FUNCIONES.md#el-mando-en-todo-el-escritorio) |
| **Dos tarjetas** | Dibuja en una tarjeta gráfica mientras el visor trabaja en la otra. [Más](docs/FUNCIONES.md#dos-tarjetas-gráficas) |
| **ShaderHub en cualquier pantalla** | El mismo runtime sin monitor 3D: sombreadores, profundidad para los efectos y generación de cuadros. [Más](docs/FUNCIONES.md#dos-caras-un-programa) |

Cada función en detalle: **[docs/FUNCIONES.md](docs/FUNCIONES.md)** · cada ajuste y atajo: [docs/REFERENCIA.md](docs/REFERENCIA.md).

## Complementos

<img align="right" src="docs/img/readme/es/first-run-picker.png" width="400" alt="La ventana de primer inicio para elegir complementos: lo esencial (red de profundidad, Neural Re-Detailer, modelo oficial de DLSS) y los complementos por grupos, cada uno con su tamaño y su estado">

La primera vez que abres el hub en el escritorio, una ventana pregunta qué instalar. Primero **lo esencial**, con su
tamaño y su estado: la red de profundidad para el 3D (50 MB, ya marcada), el **Neural Re-Detailer** (de la página de su
autor, después de aceptar su aviso) y el modelo oficial de DLSS, que pones tú desde tu propio `nvngx_dlssnr.dll`.
Debajo, los complementos por grupos: renderizado neuronal, efectos de shader, escalado, generación de cuadros, y
escritorio y herramientas.

- **Los nuestros** dicen *Integrado* o tienen su casilla de **Descargar**.
- **gamescope** (escalado, HDR y la superposición de Steam) se detecta con su versión; si falta, **Instalar** usa el
  gestor de paquetes de tu distribución, que te pide la clave, y la orden exacta está ahí para copiarla.
- **Weft**, la generación de cuadros propia de SpatialHub, sale como *Integrado*: ya la tienes.
- **Los de otros autores** que no se pueden bajar de forma fiable (Neural Forge, lsfg-vk, vkBasalt) solo se
  **detectan**, con el enlace a la página de su desarrollador.
- Se maneja con el mando, descarga todo a la vez con su barra de progreso y **Ahora no** la salta. Todo sigue en
  **Ajustes › Complementos**, donde cualquier complemento se apaga o se quita.
- **Actualizaciones** (3.0.2, 3.0.8): una vez al día y al abrir el panel, SpatialHub mira si hay versiones nuevas de los
  complementos. **Aplicar solas** (lo predeterminado) instala la nueva enseguida y guarda la anterior para **Volver**;
  **Preguntar** la ofrece con **Actualizar**; **No buscar** no mira nunca. Si el visor del 3D completo usa el complemento,
  SpatialHub lo cierra, instala la nueva y lo vuelve a abrir al momento, con **Actualizando…**; si lo usa un juego, se
  instala al cerrar el juego. Las herramientas que vienen de un paquete de tu distribución (gamescope, `mako-render` de
  MAKO) también tienen **Actualizar**: abre el gestor de paquetes con pkexec, que pide tu clave. Las de AUR muestran la orden
  de tu ayudante (`yay -S mako-render`) y, si tu distribución aún no tiene la versión nueva, solo se dice.

```bash
spatialhub plugin list                 # todos los complementos y su estado
spatialhub plugin enable neural        # o disable, remove
spatialhub plugin essentials           # la red de profundidad y los modelos
spatialhub plugin updates              # busca versiones nuevas y las lista
spatialhub plugin update neural        # o --all; `plugin rollback neural` vuelve atrás
```

**Nuestros complementos tienen su propio repositorio:**

| | |
| --- | --- |
| [**spatialhub-neural**](https://github.com/the-cave-dweller/spatialhub-neural) | Renderizado neuronal dentro del juego y en el visor, con foveación, caras, comparación de modelos y nuestro propio extractor del modelo de DLSS. |
| [**spatialhub-plugins**](https://github.com/the-cave-dweller/spatialhub-plugins) | La interfaz de complementos (`include/spatialhub/plugin.h`), un complemento de ejemplo y el complemento **Fondos** con las escenas de los salvapantallas. |

<br clear="right">

## Instalar

SpatialHub corre en **Linux x86-64** con **KDE Plasma en Wayland** y una tarjeta gráfica con Vulkan 1.3.

### En una línea, en la terminal

```bash
curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/SpatialHub/main/get.sh | sh
```

Busca tu distribución, baja el paquete nativo de la **[última versión](https://github.com/the-cave-dweller/SpatialHub/releases/latest)** y el Taller de Qt (opcional),
comprueba los dos con sus archivos `.sha256` y los instala con tu gestor de paquetes, que te pide la clave. `--dry`
muestra lo que haría y `--no-workshop` deja fuera el Taller. [get.sh](get.sh) es corto: léelo antes si quieres.

### Por distribución

Cada versión trae un paquete nativo por distribución, el paquete opcional del Taller y un `.sha256` para cada uno. Los
nombres llevan la versión y el commit, así que tómalos de la **[página de la última versión](https://github.com/the-cave-dweller/SpatialHub/releases/latest)**:

| Distribución | Archivos en la página de la versión | Instalar, en la carpeta de descarga |
| --- | --- | --- |
| **Arch Linux**, CachyOS, EndeavourOS, Manjaro | `spatialhub-3.0.2-<commit>-arch-x86_64.pkg.tar.zst` | `sudo pacman -U spatialhub*-arch-x86_64.pkg.tar.zst` |
| **Debian 13** | `spatialhub-3.0.2-<commit>-debian-13-x86_64.deb` | `sudo apt install ./spatialhub*-debian-13-x86_64.deb` |
| **Ubuntu 26.04** | `spatialhub-3.0.2-<commit>-ubuntu-26.04-x86_64.deb` | `sudo apt install ./spatialhub*-ubuntu-26.04-x86_64.deb` |
| **Ubuntu 24.04**, Linux Mint 22, Pop!_OS 24.04 | `spatialhub-3.0.2-<commit>-ubuntu-24.04-x86_64.deb` | `sudo apt install ./spatialhub*-ubuntu-24.04-x86_64.deb` |
| **Fedora 45** | `spatialhub-3.0.2-<commit>-fedora-45-x86_64.rpm` | `sudo dnf install ./spatialhub*-fedora-45-x86_64.rpm` |
| **Fedora 44** | `spatialhub-3.0.2-<commit>-fedora-44-x86_64.rpm` | `sudo dnf install ./spatialhub*-fedora-44-x86_64.rpm` |
| **openSUSE Tumbleweed** | `spatialhub-3.0.2-<commit>-opensuse-tumbleweed-x86_64.rpm` | `sudo zypper install --allow-unsigned-rpm ./spatialhub*-opensuse-tumbleweed-x86_64.rpm` |

Al lado de cada uno: `spatialhub-workshop-3.0.2-<commit>-<distribución>-x86_64.<ext>` (el Taller de Qt, opcional) y un
`.sha256` para los dos. Comprueba una descarga con `sha256sum -c ARCHIVO.sha256`. Los patrones `spatialhub*` de arriba
instalan los dos.

- **Las instalaciones desde el código y el actualizador** usan los archivos precompilados de la versión continua
  **[`paquetes`](https://github.com/the-cave-dweller/SpatialHub/releases/tag/paquetes)** (`spatialhub-<versión>-<commit>-<distribución>-x86_64.tar.zst`).
- **El renderizado neuronal** es el complemento [SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural):
  [sus versiones](https://github.com/the-cave-dweller/spatialhub-neural/releases/latest)
  (`spatialhub-neural-<versión>-x86_64.tar.zst`), o
  `curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh | sh`.
  Una vez instalado, SpatialHub 3.0.2 lo mantiene al día solo (**Ajustes › Complementos › Actualizaciones**).

### Primer inicio

Desde tu sesión **KDE Plasma con Wayland**, inicia el servicio una vez y abre **SpatialHub** en el menú de aplicaciones:

```bash
spatialhub service enable && spatialhub service start
```

### Desde el código

```bash
git clone https://github.com/the-cave-dweller/SpatialHub.git
cd SpatialHub
./install.sh               # instala las dependencias con tu gestor de paquetes, compila e instala
```

`./install.sh --deps-only` instala solo las dependencias; `./install.sh --native PAQUETE` instala un paquete ya bajado
con las herramientas de tu distribución. [Requisitos](docs/GUIA.md#compilar-e-instalar)

### Actualizar

Abre **Versión** en el hub o ejecuta `spatialhub update`:

- **Paquete nativo:** el actualizador baja el paquete de tu distribución de la nueva versión, comprueba su suma y lo
  instala con pacman, apt, dnf o zypper, con el Taller si lo tienes.
- **Desde el código:** usa el archivo precompilado de tu distribución de [`paquetes`](https://github.com/the-cave-dweller/SpatialHub/releases/tag/paquetes), instala las
  bibliotecas que falten y solo compila si no hay archivo para tu sistema.

Después reinicia el servicio: `systemctl --user restart odysseyvk-serve`. `spatialhub rollback` vuelve una versión atrás.

### Si vienes de la 2.6.x

- Tus ajustes, efectos, carpetas de ReShade, escenas descargadas y opciones de lanzamiento se quedan como estaban. El
  enlace oculto `odysseyvk` sigue en la 3.0: las líneas antiguas de Steam, Heroic, Lutris y Faugus siguen abriendo los
  juegos, y el servicio las reescribe a `spatialhub game`.
- El actualizador de la 2.6.29 instala solo el paquete principal, así que el Taller de Qt se queda fuera. Si lo usabas,
  Ajustes empieza con «El Taller ahora es un paquete aparte» y un botón **Instalar** (tu gestor de paquetes pide la
  clave), o ejecuta `spatialhub plugin install-workshop`. Desde la 3.0 el actualizador lo trae si lo tienes.
- La ventana de complementos sale una vez al empezar; **Ahora no** la cierra para siempre.
- Un SpatialHub Neural 0.2.0 instalado sigue funcionando en los juegos; actualízalo a la 0.5.2 para el pase del visor,
  las caras, comparar modelos y el DLL desde Descargas.

### Desinstalar

```bash
spatialhub uninstall          # quita el paquete (o la instalación desde el código) y limpia las opciones de lanzamiento de Steam
spatialhub uninstall all      # también MAKO y los efectos descargados; --dry solo dice lo que haría
```

Cierra Steam antes, para que se puedan limpiar sus opciones de lanzamiento. También sirve tu gestor de paquetes:
`sudo pacman -R spatialhub-workshop spatialhub`, `sudo apt remove spatialhub-workshop spatialhub`,
`sudo dnf remove spatialhub-workshop spatialhub` o `sudo zypper remove spatialhub-workshop spatialhub`.

## Qué funciona y dónde

| | |
|---|---|
| **Escritorio** | KDE Plasma con Wayland: todo. En los demás, `spatialhub environment` dice qué funciona. [Detalles](docs/ESCRITORIOS.md) (en inglés) |
| **Tarjeta gráfica** | Vulkan 1.3. Hecho y probado en NVIDIA. En AMD, la lectura de la profundidad del juego está probada con el controlador de AMD en una escena de prueba, aún no con juegos de verdad |
| **Monitor 3D** | Samsung Odyssey 3D G90XF; conecta su cable USB-B para la cámara y la lente, y `spatialhub doctor` dice lo que encuentra. Para otro monitor 3D sin gafas, el panel tiene un botón para pedirlo |
| **Si un juego va lento** | Smoke (monitor anticrasheo) vigila el trabajo de SpatialHub dentro de cada juego. Si leer la profundidad del juego lo frena mucho, primero la copia menos veces por segundo (profundidad reducida) y después pasa a la red de profundidad (profundidad estimada): el 3D sigue. Lo avisa una vez y lo recuerda por juego. `spatialhub smoke list` dice qué hizo; `spatialhub smoke on APPID` lo devuelve; `spatialhub smoke keep APPID` lo deja entero |
| **Windows y macOS** | Todavía no. El código se está preparando: [Windows](docs/PORT-WINDOWS.md), [macOS](docs/PORT-MAC.md), en inglés · [cómo se gestionan las variantes](docs/PLATFORMS.md) |

Las cifras de arriba se midieron en una RTX 4090 y una RTX 5080. Cómo se midieron está en [CAMBIOS.md](CAMBIOS.md).

## Más

- [Referencia completa](docs/REFERENCIA.md): cada función, ajuste y atajo.
- [Manual completo](docs/GUIA.md) · [Guía corta en inglés](docs/GUIDE.md) · [Cambios](CAMBIOS.md)
- [Contribuir](CONTRIBUTING.md) (en inglés): código, comentarios, registro y commits en inglés; textos de la interfaz en español.
- [Pautas de runtime e interfaz](docs/RUNTIME-UI.md) y [de rendimiento](docs/RUNTIME-PERFORMANCE.md#rules) (en inglés): para quien cambie la interfaz o el runtime.
- [La profundidad del juego sin DLSS](docs/PROFUNDIDAD-FSR.md): cómo se lee y qué se midió (en inglés).

## Créditos

Hecho sobre el trabajo de [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) y
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player), con
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2), [YuNet](https://github.com/opencv/opencv_zoo),
el [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator) según lo adaptó
[ShaderBeam](https://github.com/mausimus/ShaderBeam), y el aspecto y la letra de
[vkDaedalus](https://github.com/Daaboulex/vkDaedalus) ([Barlow](https://github.com/jpt/barlow), SIL OFL 1.1).
La lista entera está en la [referencia](docs/REFERENCIA.md#créditos). Licencia: [PolyForm Noncommercial 1.0.0](LICENSE): libre para cualquier uso no comercial; el autor se reserva el uso comercial, y para eso se le pide permiso. Las versiones anteriores conservan la licencia con la que se publicaron ([LICENSES](LICENSES/README)).

Si SpatialHub te sirve y te nace dar las gracias, un café se agradece en
[paypal.me/thecavedweller](https://paypal.me/thecavedweller). Es del todo opcional: el programa es el mismo para todos.

Los dibujos y las capturas de esta página se hacen con `python3 tools/graficos-readme.py`.

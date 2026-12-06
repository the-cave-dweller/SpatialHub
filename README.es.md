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

## Lo nuevo de la 2.9.0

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

## Complementos

<img align="right" src="docs/img/readme/es/first-run-picker.png" width="400" alt="La ventana de primer inicio para elegir complementos: lo esencial (red de profundidad, Neural Re-Detailer, modelo oficial de DLSS) y los complementos por grupos, cada uno con su tamaño y su estado">

La primera vez que abres el hub en el escritorio, una ventana pregunta qué instalar. Primero **lo esencial**, con su
tamaño y su estado: la red de profundidad para el 3D (50 MB, ya marcada), el **Neural Re-Detailer** (de la página de su
autor, después de aceptar su aviso) y el modelo oficial de DLSS, que pones tú desde tu propio `nvngx_dlssnr.dll`.
Debajo, los complementos por grupos: renderizado neuronal, efectos de shader, escalado, generación de cuadros, y
escritorio y herramientas.

- **Los nuestros** dicen *Integrado* o tienen su casilla de **Descargar**.
- **Los de otros autores** que no se pueden bajar de forma fiable (Neural Forge, lsfg-vk, vkBasalt) solo se
  **detectan**, con el enlace a la página de su desarrollador.
- Se maneja con el mando, descarga todo a la vez con su barra de progreso y **Ahora no** la salta. Todo sigue en
  **Ajustes › Complementos**, donde cualquier complemento se apaga o se quita.

```bash
spatialhub plugin list                 # todos los complementos y su estado
spatialhub plugin enable neural        # o disable, remove
spatialhub plugin essentials           # la red de profundidad y los modelos
```

**Nuestros complementos tienen su propio repositorio:**

| | |
| --- | --- |
| [**spatialhub-neural**](https://github.com/the-cave-dweller/spatialhub-neural) | Renderizado neuronal dentro del juego y en el visor, con foveación, caras, comparación de modelos y nuestro propio extractor del modelo de DLSS. |
| [**spatialhub-plugins**](https://github.com/the-cave-dweller/spatialhub-plugins) | La interfaz de complementos (`include/spatialhub/plugin.h`), un complemento de ejemplo y el complemento **Fondos** con las escenas de los salvapantallas. |

<br clear="right">

## Instalar

SpatialHub corre en **Linux x86-64** con **KDE Plasma en Wayland** y una tarjeta gráfica con Vulkan 1.3.

### En una línea

```bash
curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/SpatialHub/main/get.sh | sh
```

Busca tu distribución, baja el paquete nativo de la
**[última versión](https://github.com/the-cave-dweller/SpatialHub/releases/latest)** (y el Taller de Qt, opcional, que va
al lado), comprueba los dos con sus archivos `.sha256` y los instala con tu gestor de paquetes, que te pide la clave.
`--dry` muestra lo que haría y `--no-workshop` deja fuera el Taller.

### Por distribución

Descarga los dos paquetes de tu distribución de la
**[última versión](https://github.com/the-cave-dweller/SpatialHub/releases/latest)**: `spatialhub-…` y, si quieres la
ventana del Taller de Qt, `spatialhub-workshop-…`. Después, en la carpeta donde están:

| Distribución | Paquete | Se instala con |
| --- | --- | --- |
| **Arch Linux**, CachyOS, EndeavourOS, Manjaro | `…-arch-x86_64.pkg.tar.zst` | `sudo pacman -U spatialhub-*-arch-x86_64.pkg.tar.zst` |
| **Debian 13** | `…-debian-13-x86_64.deb` | `sudo apt install ./spatialhub-*-debian-13-x86_64.deb` |
| **Ubuntu 26.04** | `…-ubuntu-26.04-x86_64.deb` | `sudo apt install ./spatialhub-*-ubuntu-26.04-x86_64.deb` |
| **Ubuntu 24.04**, Linux Mint 22, Pop!_OS 24.04 | `…-ubuntu-24.04-x86_64.deb` | `sudo apt install ./spatialhub-*-ubuntu-24.04-x86_64.deb` |
| **Fedora 45** | `…-fedora-45-x86_64.rpm` | `sudo dnf install ./spatialhub-*-fedora-45-x86_64.rpm` |
| **Fedora 44** | `…-fedora-44-x86_64.rpm` | `sudo dnf install ./spatialhub-*-fedora-44-x86_64.rpm` |
| **openSUSE Tumbleweed** | `…-opensuse-tumbleweed-x86_64.rpm` | `sudo zypper install --allow-unsigned-rpm ./spatialhub-*-opensuse-tumbleweed-x86_64.rpm` |

Comprueba una descarga con `sha256sum -c ARCHIVO.sha256`. El gestor de paquetes trae las bibliotecas; `mpv` es
recomendado (para `spatialhub play` y los fondos de vídeo) y el Taller es opcional. Cada paquete pone el permiso de
prioridad del visor al instalarse.

### Primer inicio

Desde tu sesión **KDE Plasma con Wayland**, inicia el servicio una vez y abre **SpatialHub** en el menú de
aplicaciones:

```bash
spatialhub service enable && spatialhub service start
```

### Desde el código

En cualquier otra distribución, o para compilarlo tú:

```bash
git clone https://github.com/the-cave-dweller/SpatialHub.git
cd SpatialHub
./install.sh               # instala las dependencias con tu gestor de paquetes, compila e instala
```

`./install.sh --deps-only` instala solo las dependencias, y `./install.sh --native PAQUETE` abre un paquete que ya
bajaste con las herramientas de tu distribución. [Requisitos y compilación](docs/GUIA.md#compilar-e-instalar)

### Actualizar

Abre **Versión** en el hub o ejecuta `spatialhub update`. Una sola orden, el camino que toca según cómo instalaste:

- **Paquete nativo:** el actualizador baja el paquete de tu distribución de la nueva versión, comprueba su suma y lo
  instala con tu gestor de paquetes (pacman, apt, dnf o zypper). El Taller se actualiza con él.
- **Desde el código:** usa el archivo precompilado para tu distribución de la versión continua
  [`paquetes`](https://github.com/the-cave-dweller/SpatialHub/releases/tag/paquetes) cuando lo hay, instala las
  bibliotecas que falten y solo compila si no hay archivo para tu sistema.

Después de actualizar, reinicia el servicio: `systemctl --user restart odysseyvk-serve`. `spatialhub rollback` vuelve a
la versión anterior.

### Desinstalar

```bash
spatialhub uninstall          # quita el paquete (o la instalación desde el código) y limpia las opciones de lanzamiento de Steam
spatialhub uninstall all      # también MAKO y los efectos descargados; --dry solo dice lo que haría
```

Con Steam cerrado, para que se puedan limpiar sus opciones de lanzamiento. También sirve tu gestor de paquetes, por
ejemplo `sudo pacman -R spatialhub-workshop spatialhub`, `sudo apt remove spatialhub-workshop spatialhub` o
`sudo dnf remove spatialhub-workshop spatialhub`.

## Cómo funciona

<p align="center"><img src="docs/img/readme/es/how.svg" width="960" alt="Juego o vídeo, profundidad, dos vistas, tramadas para la lente, tus ojos"></p>

Pones un juego o un vídeo a pantalla completa y lo demás pasa solo. Al salir, todo se vuelve a apagar.

## La profundidad sale del propio juego

<p align="center"><img src="docs/img/readme/es/depth.svg" width="960" alt="Tiempo por mapa de profundidad: la del propio juego, de 6 a 8 ms; una red neuronal, de 11 a 13 ms; la imagen sola, de 8,5 a 14 ms"></p>

La mayoría de los conversores de 2D a 3D adivinan la profundidad mirando la imagen. Este lee la que el juego ya
dibuja: la geometría real, estable y sin cargar ningún modelo. No depende de DLSS ni de una marca de tarjeta. Cuando
un juego no la da, y en los vídeos, entra la red sola.

<p align="center"><img src="docs/img/readme/game-and-depth.png" width="960" alt="Un cuadro de un juego y la profundidad leída de él"></p>
<p align="center"><sub>Cyberpunk 2077 y la profundidad leída de él. Lo claro es lo cercano: el interior del coche; la calle queda lejos.</sub></p>

<p align="center"><img src="docs/img/readme/dlss-and-use.png" width="960" alt="La profundidad que recibe DLSS y la leída sin DLSS, lado a lado"></p>
<p align="center"><sub>Raji: la profundidad que el juego le da a DLSS (izquierda) y la leída sin DLSS (derecha). Difieren un 0,02 %.</sub></p>

La profundidad sale del juego antes que su imagen, así que el visor empareja cada imagen con su propio mapa, hasta dos
cuadros atrás. [Cómo se lee y qué se midió](docs/PROFUNDIDAD-FSR.md) (en inglés)

## Modo OEM: como el de Samsung, en los juegos

<p align="center"><img src="docs/img/readme/es/oem.svg" width="960" alt="Modo OEM: la regla de Samsung sobre la profundidad del juego, casi toda detrás de la pantalla; sigue lo que hay en pantalla; opera de forma similar al de Samsung, solo en juegos"></p>

Opera de forma similar al 3D de Samsung, pero solo en los juegos: necesita la profundidad que dibuja el juego. Los vídeos
siguen con la red.

## Bordes lisos en movimiento

<p align="center"><img src="docs/img/readme/es/edges-motion.png" width="960" alt="Un poste en movimiento como lo ve un ojo: antes, con dientes en los bordes; ahora, lisos"></p>
<p align="center"><sub>Un poste en movimiento como lo ve un ojo (una escena de prueba, ampliada al doble). La profundidad va ahora al ritmo del juego y
toma los colores de la imagen que se ve: junto al borde, mal el 3 % de los puntos en vez del 27 %.</sub></p>

En una silueta nítida, el hueco que se abre a su lado se rellena con el fondo de al lado, no con el color del objeto
estirado encima.

## Los dos ojos, limpios

<p align="center"><img src="docs/img/readme/es/hdr.svg" width="960" alt="Con el monitor en HDR el escritorio mezcla los colores después de la trama y la luz de un ojo enciende subpíxeles del otro: el ojo en negro ve rojo oscuro. Ahora los colores de cada ojo se convierten antes de la trama y ve negro"></p>

Con el monitor en HDR, el escritorio mezcla los colores cuando los dos ojos ya comparten cada punto. Un interruptor (Ajustes → *HDR sin
mezclar los ojos*) convierte antes los colores de cada ojo, y lo negro de un ojo se queda negro. Solo sale en los monitores a los que les hace falta; en otro
monitor 3D sin gafas, una prueba a ojo lo dice.

<p align="center"><img src="docs/img/readme/es/corners.svg" width="960" alt="La trama sigue tus ojos desde las cuatro esquinas de la pantalla: antes, dos estaban mal y la parte de abajo se veía doble; ahora están bien las cuatro. Según el modelo de la lente, la luz que llega al ojo equivocado pasa del 85 % al 0,7 %"></p>

La imagen doble de la parte baja tenía también su causa: dos de las cuatro esquinas desde las que la trama sigue tus ojos.

## Vídeos y generación de cuadros

<p align="center"><img src="docs/img/readme/es/videos.svg" width="960" alt="Los vídeos llevan reescalado con FSR 1, generación de cuadros hasta x4, ShaderBeam y efectos de ReShade"></p>

Cualquier vídeo a pantalla completa, en el navegador o en un reproductor: sin configurar nada, y cada cosa con su
interruptor. YouTube tiene su propio perfil de profundidad, reescalado y generación de cuadros. Desde la pastilla pasas
de la conversión al 3D lado a lado, abres Efectos con vista previa en vivo o cambias la generación de cuadros mientras
se reproduce.

El menú de generación de cuadros pregunta primero **dónde se generan los cuadros**:

- **En el visor · Weft.** Se enciende y se apaga en vivo, se haya abierto el juego como se haya abierto, y vale también
  en los vídeos sin MAKO instalado. Elige el multiplicador, el ritmo de salida y la presentación: FIFO, Mailbox o *Justo
  a tiempo*, que espera al último momento seguro antes de cada refresco para tomar el cuadro y la posición de la cabeza
  más recientes. ShaderBeam sigue poniendo cada cuadro en su refresco.
- **En el juego · MAKO FG o LSFG.** SpatialHub escribe la línea de lanzamiento del juego para que entre lo que hace
  falta, y te dice cuándo algo vale solo al volver a abrir el juego.

Pon el puntero sobre cualquier opción y una tarjeta explica qué hace y cuándo conviene. El cuadro de FPS cuenta los
cuadros reales, los generados y los que salen en pantalla, con Weft igual que con MAKO.

### Efectos, en el visor o en el juego

En una pantalla normal, **ShaderHub** da los mapas de profundidad a los sombreadores que los necesitan, y **CRT Beam**
sigue el refresco de las pantallas de refresco fijo. *Dónde corren* se recuerda por juego:

- **En el visor (recomendado):** sobre cada cuadro capturado, con la profundidad de la red o de DLSS, después de generar
  cuadros.
- **Inyectar en el juego:** vkDaedalus (o vkBasalt) aplica la misma lista con los mismos valores dentro del juego, así
  que se ven al compartir solo la ventana del juego. Van sin profundidad, y ShaderBeam sigue en el visor.

Los efectos que leen la profundidad (MXAO, la profundidad de campo) reciben ahora la profundidad afinada del cuadro que
dibujan, no la del anterior.

### Renderizado neuronal

La sección **Renderizado neuronal** de Efectos maneja Neural Forge desde el hub, para todos los juegos o para uno: el
modelo, dónde actúa (Auto, antes de DLSS, después de DLSS o el fotograma terminado), la red completa o la pequeña, la
fuerza, el estilo, la resolución, las máscaras, la nitidez y la claridad. **Comparar** enseña la diferencia lado a lado
o en cortina, y en 3D los dos ojos ven las mismas mitades. *Ahora* dice lo que hace de verdad el juego abierto. El
modelo es el que extrajiste de tu propio `nvngx_dlssnr.dll`; SpatialHub no lo trae ni lo descarga.

**El renderizado neuronal propio de SpatialHub** es el complemento
[SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural): elígelo en la ventana de primer inicio o en
**Ajustes › Complementos**, o instálalo para tu usuario, sin root:

```sh
curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh | sh
```

Corre la red antes de DLSS dentro del juego (*En el juego · SpatialHub* en *Dónde corre*) y sobre la imagen terminada en
el visor, para el escritorio, los vídeos y cualquier juego, y cambia en vivo con Neural Forge con el juego abierto. Con
él, Efectos › Renderizado neuronal gana:

- **Detalle donde miras**: detalle completo hacia donde apunta tu cabeza, el movimiento o el centro, y más ligero hacia
  los lados. En Raji a 4K en una RTX 4090 la red baja de 30,6 ms a 15,5 con *Intenso*, y el juego de 24 a 37 cuadros
  por segundo. **Caras con detalle** da detalle completo a hasta tres caras, estén donde estén.
- **Pases del modelo** (1 a 3), cada uno en su línea con *Editar*: resolución, aspecto, fuerza y, con el área encendida,
  si cubre el área o la imagen entera. Los pases posteriores se desvanecen hasta el borde de la pantalla: el área nunca
  se nota como una caja.
- **Comparar con**: la original, otro modelo instalado o uno de tus aspectos al otro lado de la raya, y *Cambiar de
  lado*. Cada modelo corre solo en su lado.
- **Modelos**: el complemento extrae él mismo tu `nvngx_dlssnr.dll` dejado en Descargas; el Neural Re-Detailer se baja
  de la página de su autor y no necesita la extracción oficial.

## Dos tarjetas gráficas

Con dos tarjetas dedicadas, **Ajustes → Offload** le da a cada una lo suyo (todo viene apagado):

- **Tarjeta de render:** tus juegos se dibujan en la otra tarjeta y el visor entero (la trama, ShaderBeam y Weft) se
  queda en la del monitor. Cada cuadro del juego cruza una vez y nada vuelve. Va en la línea de lanzamiento de cada
  juego, y un juego que falle en la otra tarjeta puede quedarse en la del monitor desde sus propios ajustes.
- **Weft: su análisis en la otra tarjeta:** el análisis del movimiento, tres cuartas partes de lo que cuesta Weft, va
  allí; no cruza ningún cuadro, solo va el brillo y vuelve el movimiento. Medido sin ventana con una RTX 4090 y una RTX
  5080: los cuadros generados son idénticos a los hechos en una sola tarjeta.
- **ShaderBeam: el visor en la otra tarjeta:** cada imagen terminada cruza una vez a la tarjeta del monitor. Eso suma el
  tiempo del cruce a cada imagen, así que para ShaderBeam suele convenir más la tarjeta de render.

Cada fila dice la tarjeta, su enlace PCIe y lo que tarda el cruce, y avisa cuando el enlace es x4 o más estrecho.

En **Integraciones → Tarjeta gráfica**, *Neural Forge procesa en* ofrece **Automática** (la de fábrica: prueba las dos
tarjetas y se queda con la más rápida), la tarjeta del juego, la segunda con ida y vuelta, o la segunda mostrando el
cuadro ella misma. Lo que tu Neural Forge no sabe hacer sale en gris, con el motivo.

Si KWin compone en una tarjeta y el monitor 3D cuelga de la otra, el visor no puede importar los cuadros del escritorio
y la captura pasa a ir por memoria. Ajustes te avisa y, en KDE, te da la línea `KWIN_DRM_DEVICES` exacta para tu equipo
con un botón para copiarla; o enciende el monitor 3D antes de entrar en la sesión.

## Full 3D en el escritorio

<p align="center"><img src="docs/img/readme/es/new.svg" width="960" alt="Desde la 2.0: Full 3D mode, todas tus tiendas en una lista, el modo mando y ultrawide"></p>

Las ventanas pueden quedar delante del cristal, en su plano o detrás, y al mover la cabeza las capas se desplazan a
distinta velocidad. Con **Mirada e inclinación**, la ventana activa se inclina con tu postura. **Centrar postura**
vuelve a medir tu posición desde el hub. El panel de Plasma conserva su plano.

### La vista de depuración de profundidad

<p align="center"><img src="docs/img/readme/depth-debug.png" width="960" alt="La vista de depuración sobre un escritorio con tres ventanas: la imagen a la izquierda, el mapa de profundidad a la derecha con la imagen viéndose a través, una ventana delante de la pantalla en naranja y otra en el plano de la pantalla en cian; el panel en una columna a la izquierda con los deslizadores Divisor y Ver la imagen"></p>
<p align="center"><sub>La vista de depuración en un escritorio: naranja es lo que queda delante de la pantalla, cian lo que queda en su plano, blanco es cerca.</sub></p>

Se enciende desde el hub, desde la rueda del mando o con Ctrl+Mayús+9, en el escritorio, en Full 3D, en vídeos y en
juegos. El hub se queda abierto en una columna a la izquierda: *Divisor* mueve la línea y *Ver la imagen* dice cuánto se
ve la imagen a través del mapa. La línea se arrastra con el ratón, con el stick izquierdo y A, o con LT y RT; B cierra la
vista.

## El hub, a tu medida

<p align="center"><img src="docs/img/readme/es/panel.svg" width="960" alt="El panel con tres anchos: estrecho, con iconos que se abren; normal, cada pestaña con su nombre; ancho, con sus ajustes en dos columnas. Las opciones de abajo se arrastran"></p>

Empieza tan ancho como pide tu monitor. Arrastra sus bordes y ese monitor lo recuerda. El icono de la bandeja y
Ctrl+Mayús+Espacio lo abren en la pantalla que estás usando.

<p align="center"><img src="docs/img/readme/es/rest.svg" width="960" alt="Sin tocar nada, el panel deja paso a las carátulas de tus juegos; dentro de un juego, a la del que estás jugando"></p>

Déjalo quieto y tus juegos pasan al frente; dentro de uno, el que estás jugando. Los juegos se abren en la pantalla que
elegiste para jugar.

<p align="center"><img src="docs/img/readme/es/wide.svg" width="960" alt="En un monitor ultrawide, 21:9 o 32:9, tus juegos van siempre a la vista en una mitad del hub y las demás pestañas en la otra; sin tocar nada, 9 carátulas en 16:9, 11 en 21:9 y 15 en 32:9; resoluciones a la forma de tu pantalla, y la vista previa sigue entera"></p>

¿Un monitor ultrawide? Tus juegos se quedan a la vista en una mitad y todo lo demás va en la otra, sin cambiar de pestaña.

<p align="center"><img src="docs/img/readme/es/ultrawide-2.6.webp" width="960" alt="Una vista previa de SpatialHub en 21:9 con las carátulas a la izquierda y los ajustes de la pantalla elegida a la derecha"></p>

## Salvapantallas en 3D, y fondos que se mueven

<p align="center"><img src="docs/img/readme/screensavers-windows.png" width="960" alt="Los esqueletos bailando sobre un escritorio con dos ventanas: uno baila encima de una ventana, las filas bailan abajo a distintas profundidades, uno grande se asoma por el borde, las notas flotan arriba y un búho parpadea en su árbol delante de la luna"></p>

Cada monitor tiene su salvapantallas, que se elige en *Fondos*. En el Odyssey 3D cada plano va a su profundidad.

- **Sólidos que vuelan hacia ti:** los tostadores voladores, y engranajes, supercuádricas, poliedros, bolas de pinchos
  y nudos. Son figuras nuestras, hechas con matemáticas, a partir de los mejores en 3D de XScreenSaver.

  <p align="center"><img src="docs/img/readme/toasters-windows.png" width="900" alt="Tostadoras cromadas con alas y tostadas vuelan hacia ti sobre un escritorio, y una ventana se ha apartado para dejarlas pasar"></p>

- **Tu escritorio sigue detrás:** lo que vuela viene hacia ti y tus ventanas se apartan de su camino. Con *Quién esquiva*
  puedes dejarlas quietas, y que los sólidos las rodeen.
- **Las tuberías** crecen en cinco planos y rodean tus ventanas.
- **Los esqueletos bailando, rehechos con el film de 1929:**
  - dos tocan el xilófono en la espalda de otro;
  - las filas bailan nueve pasos distintos;
  - los grandes se asoman solo por los bordes de la pantalla o desde detrás de una ventana de verdad, nunca más grandes
    que ella, y uno sube a bailar encima de una ventana;
  - las notas flotan por todos los planos, y un búho parpadea en su árbol delante de la luna.

  <p align="center"><img src="docs/img/readme/screensavers.png" width="900" alt="Sobre un escritorio: dos tocan el xilófono en la espalda de otro, los demás bailan en filas, uno grande se asoma por abajo y el búho está en su árbol"></p>

- **Gatitos y pingüinos andan sobre tus ventanas**, y algunos se asoman por sus bordes:

  <p align="center"><img src="docs/img/readme/kittens-windows.png" width="900" alt="Gatitos andando por encima de dos ventanas, y uno gris asomándose por un borde"></p>

- Y además: burbujas, nieve, estrellas, luces, y más. [Escenas y créditos](docs/SCREENSAVERS-3D.md) (en inglés)

O un vídeo, el que tengas:
- **De fondo de pantalla**, en bucle o no, en cualquier monitor. Es un fondo de Plasma, así que tus iconos, widgets y
  paneles quedan encima. En Full 3D tiene relieve que sigue al vídeo y se mueve con tu cabeza.
- **De salvapantallas**, solo o **detrás de una escena**: con un vídeo de fondo, *Tu fondo (el vídeo)* pone ese mismo
  vídeo detrás de las figuras, con su relieve en Full 3D y sin llegar nunca hasta ellas.
- **En la pantalla de bloqueo**: una elección para todos los monitores, un vídeo o una de las escenas incluidas. La
  dibuja Plasma, así que ahí va plano.

*Fondos* tiene tres pestañas, Fondo, Salvapantallas y Bloqueo, que se cambian con LB y RB en el mando, con los
monitores como botones debajo. Cada pestaña tiene una sola lista con tus vídeos y su miniatura; al elegir uno se aplica,
y el que señalas se ve sin sonido en una vista previa grande junto al panel. *Qué se ve* ofrece siempre *El de
pantalla*, *En relieve* y *Un vídeo* en el mismo sitio; donde el relieve no puede ser, se queda en gris y dice por qué.
Los tiempos de bloqueo y de apagado son los mismos valores que en KDE.

Un vídeo 3D de lado a lado es un fondo en 3D en el Full 3D mode, y el fondo del sistema también puede tener relieve. Un
vídeo a pantalla completa pausa el fondo de su pantalla; un juego a la vista los pausa todos.

## El mando, en todo el escritorio

<p align="center"><img src="docs/img/readme/es/gamepad-2.6.png" width="960" alt="La rueda del juego con la superposición de Steam resaltada junto a la pestaña Gamepad con entradas en vivo, vibración y remapeo para escritorio, vídeo y juegos"></p>

Cuando ningún juego lo tiene, tu mando es el ratón del escritorio: el stick izquierdo mueve el puntero, A hace clic
(mantenido arrastra), la cruceta selecciona y el stick derecho desplaza; LB y RB ajustan el volumen. Elige un campo de
texto y sube un teclado como el de un teléfono.

El botón central abre la **rueda** en el escritorio, en los vídeos y en los juegos: se apunta con el stick izquierdo y
cada botón brilla al acercarte; el stick derecho mueve la rueda por la pantalla, y cada monitor recuerda dónde. Desde
ella llegas al hub, a Efectos, a la vista de depuración, al escritorio y, en un juego de Steam, a su superposición.

- **Escritorio:** la rueda mueve y cambia el tamaño de las ventanas; Start alterna una ventana entre maximizada y su
  tamaño.
- **Vídeo:** en YouTube los gatillos saltan atrás y adelante.
- **Juego:** una pulsación de Vista se queda en el juego; dos abren la guía lateral y dan el mando al hub.

La pestaña **Gamepad** prueba botones, ejes y vibración y guarda tus controles por modo. Con *Animaciones de la
interfaz* apagado en Ajustes, todo cambia al instante.

## El seguimiento de la cabeza, más ligero

Seguir tu cabeza tenía ocupados diez núcleos del procesador; ahora usa más o menos medio. El buscador de caras va en dos
hilos en vez de uno por núcleo, cada vista de la cámara se encoge cuando aún está en gris y el buscador solo mira donde se
usa lo que encuentra. Te sigue igual de bien, y con el Full 3D mode todo el runtime pasa de unos diez núcleos a unos dos.

Los juegos ya no esperan a la cámara: entran en 3D en uno o dos segundos con la posición de fábrica, y el seguimiento de
la cabeza se suma en cuanto la cámara responde.

## Dos caras, un programa

<p align="center"><img src="docs/img/readme/es/faces.svg" width="960" alt="SpatialHub en el Odyssey 3D, ShaderHub en cualquier otra pantalla"></p>

El panel sabe en qué pantalla está: azul y con los controles del 3D en el Odyssey, rojo y sin ellos en las demás.

<p align="center"><img src="docs/img/readme/es/panel-spatialhub.png" width="960" alt="El panel en el monitor 3D"></p>
<p align="center"><img src="docs/img/readme/es/panel-shaderhub.png" width="960" alt="El panel en una pantalla normal"></p>

Sobre un juego, una pastilla pequeña te da los interruptores sin quitarle el foco al juego:

<p align="center">
  <img src="docs/img/readme/es/pill-spatialhub.png" width="470" alt="La pastilla en el monitor 3D, sobre un juego, con la píldora morada del modo OEM apagada">
  <img src="docs/img/readme/es/pill-oem.png" width="470" alt="La misma pastilla con el modo OEM puesto, en morado">
  <img src="docs/img/readme/es/pill-shaderhub.png" width="470" alt="La pastilla en una pantalla normal, con el modo rendimiento puesto">
</p>

Además: un panel en 7 idiomas, ajustes por juego, las opciones de lanzamiento de Steam escritas por ti y
actualizaciones desde este repositorio.

## Qué funciona y dónde

| | |
|---|---|
| **Escritorio** | KDE Plasma con Wayland: todo. En los demás, `spatialhub environment` dice qué funciona. [Detalles](docs/ESCRITORIOS.md) (en inglés) |
| **Tarjeta gráfica** | Vulkan 1.3. Hecho y probado en NVIDIA. En AMD, la lectura de la profundidad del juego está probada con el controlador de AMD en una escena de prueba, aún no con juegos de verdad |
| **Monitor 3D** | Samsung Odyssey 3D G90XF; conecta su cable USB-B para la cámara y la lente, y `spatialhub doctor` dice lo que encuentra. Para otro monitor 3D sin gafas, el panel tiene un botón para pedirlo |
| **Windows y macOS** | Todavía no. El código se está preparando: [Windows](docs/PORT-WINDOWS.md), [macOS](docs/PORT-MAC.md), en inglés · [cómo se gestionan las variantes](docs/PLATFORMS.md) |

Las cifras de arriba se midieron en una RTX 4090 y una RTX 5080. Cómo se midieron está en [CAMBIOS.md](CAMBIOS.md).

## Más

- [Referencia completa](docs/REFERENCIA.md): cada función, ajuste y atajo.
- [Manual completo](docs/GUIA.md) · [Guía corta en inglés](docs/GUIDE.md) · [Cambios](CAMBIOS.md)
- [Contribuir](CONTRIBUTING.md) (en inglés): código, comentarios, registro y commits en inglés; textos de la interfaz en español.
- [La profundidad del juego sin DLSS](docs/PROFUNDIDAD-FSR.md): cómo se lee y qué se midió (en inglés).

## Créditos

Hecho sobre el trabajo de [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) y
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player), con
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2), [YuNet](https://github.com/opencv/opencv_zoo),
el [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator) según lo adaptó
[ShaderBeam](https://github.com/mausimus/ShaderBeam), y el aspecto y la letra de
[vkDaedalus](https://github.com/Daaboulex/vkDaedalus) ([Barlow](https://github.com/jpt/barlow), SIL OFL 1.1).
La lista entera está en la [referencia](docs/REFERENCIA.md#créditos). Licencia CC BY-NC-SA 4.0: se puede usar, compartir y cambiar dando el crédito, sin fines comerciales, y lo que salga de él, con la misma licencia ([LICENSES](LICENSES/README)).

Si SpatialHub te sirve y te nace dar las gracias, un café se agradece en
[paypal.me/thecavedweller](https://paypal.me/thecavedweller). Es del todo opcional: el programa es el mismo para todos.

Los dibujos y las capturas de esta página se hacen con `python3 tools/graficos-readme.py`.

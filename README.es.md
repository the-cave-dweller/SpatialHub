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
herramientas de alrededor de tus juegos (gamescope, MAKO, ReShade, Neural Forge, MangoHud), y se enciende solo cuando
un juego o un vídeo lo necesita. Samsung solo publica su programa para Windows; este está hecho desde cero en C++ y
Vulkan.

<p align="center"><a href="https://paypal.me/thecavedweller"><img src="docs/img/readme/es/thanks.svg" height="34" alt="♥ Dar las gracias: paypal.me/thecavedweller (opcional)"></a></p>

<p align="center"><img src="docs/img/readme/es/new.svg" width="960" alt="Lo nuevo de la 2.0: Full 3D mode, todas tus tiendas en una lista, el modo mando y ultrawide"></p>

¿Ya lo tienes? `odysseyvk update`, o la opción *Versión* del panel. [Todo lo de la 2.0](docs/REFERENCIA.md#lo-nuevo-de-la-20).

**Lo nuevo de la 2.2:** salvapantallas en 3D que vuelan hacia ti mientras tus ventanas se apartan, los esqueletos bailando
rehechos con el film de 1929, y fondos y salvapantallas encendidos de fábrica. [Más abajo](#salvapantallas-en-3d-y-fondos-que-se-mueven).

<p align="center"><img src="docs/img/readme/es/videos.svg" width="960" alt="Nuevo: los vídeos llevan reescalado con FSR 1, generación de cuadros hasta x4, ShaderBeam y efectos de ReShade"></p>

Cualquier vídeo a pantalla completa, en el navegador o en un reproductor: sin configurar nada, y cada cosa con su interruptor.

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

## Modo OEM: como el de Samsung, en los juegos

<p align="center"><img src="docs/img/readme/es/oem.svg" width="960" alt="Modo OEM: la regla de Samsung sobre la profundidad del juego, casi toda detrás de la pantalla; sigue lo que hay en pantalla; opera de forma similar al de Samsung, solo en juegos"></p>

Opera de forma similar al 3D de Samsung, pero solo en los juegos: necesita la profundidad que dibuja el juego. Los vídeos
siguen con la red.

## Bordes lisos en movimiento

<p align="center"><img src="docs/img/readme/es/edges-motion.png" width="960" alt="Un poste en movimiento como lo ve un ojo: antes, con dientes en los bordes; ahora, lisos"></p>
<p align="center"><sub>Un poste en movimiento como lo ve un ojo (una escena de prueba, ampliada al doble). La profundidad va ahora al ritmo del juego y
toma los colores de la imagen que se ve: junto al borde, mal el 3 % de los puntos en vez del 27 %.</sub></p>

## Los dos ojos, limpios

<p align="center"><img src="docs/img/readme/es/hdr.svg" width="960" alt="Con el monitor en HDR el escritorio mezcla los colores después de la trama y la luz de un ojo enciende subpíxeles del otro: el ojo en negro ve rojo oscuro. Ahora los colores de cada ojo se convierten antes de la trama y ve negro"></p>

Con el monitor en HDR, el escritorio mezcla los colores cuando los dos ojos ya comparten cada punto. Un interruptor (Ajustes → *HDR sin
mezclar los ojos*) convierte antes los colores de cada ojo, y lo negro de un ojo se queda negro. Solo sale en los monitores a los que les hace falta; en otro
monitor 3D sin gafas, una prueba a ojo lo dice.

<p align="center"><img src="docs/img/readme/es/corners.svg" width="960" alt="La trama sigue tus ojos desde las cuatro esquinas de la pantalla: antes, dos estaban mal y la parte de abajo se veía doble; ahora están bien las cuatro. Según el modelo de la lente, la luz que llega al ojo equivocado pasa del 85 % al 0,7 %"></p>

La imagen doble de la parte baja tenía también su causa: dos de las cuatro esquinas desde las que la trama sigue tus ojos.

## El hub, a tu medida

<p align="center"><img src="docs/img/readme/es/panel.svg" width="960" alt="El panel con tres anchos: estrecho, con iconos que se abren; normal, cada pestaña con su nombre; ancho, con sus ajustes en dos columnas. Las opciones de abajo se arrastran"></p>

Empieza tan ancho como pide tu monitor. Arrastra sus bordes y ese monitor lo recuerda.

<p align="center"><img src="docs/img/readme/es/rest.svg" width="960" alt="Sin tocar nada, el panel deja paso a las carátulas de tus juegos; dentro de un juego, a la del que estás jugando"></p>

Déjalo quieto y tus juegos pasan al frente; dentro de uno, el que estás jugando.

<p align="center"><img src="docs/img/readme/es/wide.svg" width="960" alt="En un monitor ultrawide, 21:9 o 32:9, tus juegos van siempre a la vista en una mitad del hub y las demás pestañas en la otra; sin tocar nada, 9 carátulas en 16:9, 11 en 21:9 y 15 en 32:9; resoluciones a la forma de tu pantalla, y la vista previa sigue entera"></p>

¿Un monitor ultrawide? Tus juegos se quedan a la vista en una mitad y todo lo demás va en la otra, sin cambiar de pestaña.

## Salvapantallas en 3D, y fondos que se mueven

<p align="center"><img src="docs/img/readme/screensavers-windows.png" width="960" alt="Los esqueletos bailando sobre un escritorio con dos ventanas: uno baila encima de una ventana, las filas bailan abajo a distintas profundidades, uno grande se asoma por el borde, las notas flotan arriba y un búho parpadea en su árbol delante de la luna"></p>

Cada monitor tiene su salvapantallas, que se elige en *Fondos*. En el Odyssey 3D cada plano va a su profundidad.

- **Sólidos que vuelan hacia ti:** los tostadores voladores, y ahora engranajes, supercuádricas, poliedros, bolas de
  pinchos y nudos. Son figuras nuestras, hechas con matemáticas, a partir de los mejores en 3D de XScreenSaver.

  <p align="center"><img src="docs/img/readme/toasters-windows.png" width="900" alt="Tostadoras cromadas con alas y tostadas vuelan hacia ti sobre un escritorio, y una ventana se ha apartado para dejarlas pasar"></p>

- **Tu escritorio sigue detrás:** lo que vuela viene hacia ti y tus ventanas se apartan de su camino. Con *Quién esquiva*
  puedes dejarlas quietas, y que los sólidos las rodeen.
- **Las tuberías** crecen en cinco planos y rodean tus ventanas.
- **Los esqueletos bailando, rehechos con el film de 1929:**
  - dos tocan el xilófono en la espalda de otro;
  - las filas bailan nueve pasos distintos;
  - los grandes se asoman por los bordes de la pantalla, y uno sube a bailar encima de una ventana;
  - las notas flotan por todos los planos, y un búho parpadea en su árbol delante de la luna.

  <p align="center"><img src="docs/img/readme/screensavers.png" width="900" alt="Sobre un escritorio: dos tocan el xilófono en la espalda de otro, los demás bailan en filas, uno grande se asoma por abajo y el búho está en su árbol"></p>

- **Gatitos y pingüinos andan sobre tus ventanas**, y algunos se asoman por sus bordes:

  <p align="center"><img src="docs/img/readme/kittens-windows.png" width="900" alt="Gatitos andando por encima de dos ventanas, y uno gris asomándose por un borde"></p>

- Y además: burbujas, nieve, estrellas, luces, y más.

O un vídeo, el que tengas:
- **De fondo de pantalla**, en bucle o no, en cualquier monitor. Es un fondo de Plasma, así que tus iconos, widgets y
  paneles quedan encima.
- **De salvapantallas**: el vídeo del fondo, u otro.

Un vídeo 3D de lado a lado es un fondo en 3D en el Full 3D mode, y el fondo del sistema también puede tener relieve. Los dos
vienen encendidos de fábrica: hasta que elijas algo, sigue el fondo del sistema y ningún salvapantallas.

## El mando, en todo el escritorio

Cuando ningún juego lo tiene, tu mando es el ratón del escritorio: el stick derecho mueve el puntero, A y B son sus
botones (A mantenido arrastra), los gatillos desplazan y la cruceta da las flechas. Sus botones esperan en el borde derecho
y se apartan a los pocos segundos; X los trae de nuevo. Elige un campo de texto con A, o pulsa Y en cualquier lado, y sale
un teclado como el de un teléfono, abajo (la ventana sube) o junto a la casilla. El botón central abre el hub, y se elige
con A, o con B como en Nintendo.

## El seguimiento de la cabeza, más ligero

Seguir tu cabeza tenía ocupados diez núcleos del procesador; ahora usa más o menos medio. El buscador de caras va en dos
hilos en vez de uno por núcleo, cada vista de la cámara se encoge cuando aún está en gris y el buscador solo mira donde se
usa lo que encuentra. Te sigue igual de bien, y con el Full 3D mode todo el runtime pasa de unos diez núcleos a unos dos.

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

## Instalar

Descarga el paquete de tu distribución en la [última versión](https://github.com/the-cave-dweller/SpatialHub/releases/latest) y ábrelo con tu instalador de paquetes. Hay `.deb` para Debian 13 y Ubuntu 24.04/26.04, `.rpm` para Fedora y openSUSE Tumbleweed, y `.pkg.tar.zst` para Arch y CachyOS. Elige el archivo que indica tu distribución y versión.

Para una instalación nativa nueva, habilita e inicia el servicio una vez desde tu sesión de escritorio:

```bash
odysseyvk service enable && odysseyvk service start
```

Para actualizar, usa *Versión* en el hub u `odysseyvk update`. Si instalaste un paquete nativo, se baja el de tu distribución desde la última versión, se verifica su suma SHA-256 y se instala con el gestor del sistema. Si instalaste desde el código, el actualizador usa el paquete precompilado de tu distribución cuando esté disponible.

Si clonaste este repositorio, `./install.sh --native RUTA_DEL_PAQUETE` instala un paquete descargado con el gestor de tu distribución. Ejecuta `./install.sh` sin argumentos para compilar desde el código. En Bazzite o SteamOS, cuyo sistema es de solo lectura, compila dentro de un distrobox.

## Qué funciona y dónde

| | |
|---|---|
| **Escritorio** | KDE Plasma con Wayland: todo. En los demás, `odysseyvk environment` dice qué funciona. [Detalles](docs/ESCRITORIOS.md) (en inglés) |
| **Tarjeta gráfica** | Hecho y probado en NVIDIA. En AMD, la lectura de la profundidad del juego está probada con el controlador de AMD en una escena de prueba, aún no con juegos de verdad |
| **Monitor 3D** | Samsung Odyssey 3D G90XF. Para otro monitor 3D sin gafas, el panel tiene un botón para pedirlo |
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
La lista entera está en la [referencia](docs/REFERENCIA.md). Licencia CC BY-NC-SA 4.0: se puede usar, compartir y cambiar dando el crédito, sin fines comerciales, y lo que salga de él, con la misma licencia ([LICENSES](LICENSES/README)).

Si SpatialHub te sirve y te nace dar las gracias, un café se agradece en
[paypal.me/thecavedweller](https://paypal.me/thecavedweller). Es del todo opcional: el programa es el mismo para todos.

Los dibujos y las capturas de esta página se hacen con `python3 tools/graficos-readme.py`.

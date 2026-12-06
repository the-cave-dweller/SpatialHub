# SpatialHub · ShaderHub

[English](README.md)

<p align="center"><img src="docs/img/readme/es/banner.svg" width="960" alt="SpatialHub lleva el 3D sin gafas al Odyssey. ShaderHub lleva los efectos, el reescalado y la generación de cuadros a las pantallas normales."></p>

SpatialHub es un runtime de profundidad hecho en C++ y Vulkan. Usa la profundidad que ya dibujan los juegos para crear dos vistas en el **Samsung Odyssey 3D G90XF**. También convierte vídeos, da relieve al escritorio y usa mapas de profundidad para aplicar efectos en pantallas normales.

## Instalar

**[Descarga la última versión](https://github.com/the-cave-dweller/SpatialHub/releases/latest)** para **Linux x86-64**. Elige el paquete que lleva el nombre de tu distribución y ábrelo con tu instalador de paquetes.

| Distribución | Paquete |
| --- | --- |
| Arch Linux y CachyOS | `.pkg.tar.zst` |
| Debian 13, Ubuntu 24.04 y 26.04 | `.deb` |
| Fedora (elige tu versión) y openSUSE Tumbleweed | `.rpm` |

La primera vez que instales un paquete nativo, inicia el servicio desde tu sesión **KDE Plasma con Wayland**. Después abre **SpatialHub** en el menú de aplicaciones.

```bash
spatialhub service enable && spatialhub service start
```

**¿Ya lo tienes?** Abre **Versión** en el hub. El actualizador verifica el paquete de tu distribución y lo instala con su gestor. Si instalaste desde el código, busca un archivo precompilado compatible. En terminal, el comando actual es `spatialhub update`.

<details>
<summary>Instalar desde el código o desde un paquete descargado</summary>

Desde una copia del repositorio, ejecuta `./install.sh` para compilar e instalar. Si ya bajaste un paquete, `./install.sh --native RUTA_DEL_PAQUETE` lo abre con el gestor de tu distribución. [Requisitos y compilación](docs/GUIA.md#compilar-e-instalar)

</details>

## Lo nuevo en 2.6

- **El 3D sigue al contenido.** El visor mantiene la imagen mientras cambia de modo. Si el vídeo sigue a pantalla completa al dar foco a otro monitor, puede pasar a capturar el monitor del vídeo y volver a su ventana cuando recupera el foco.
- **Un escritorio con más planos.** Las ventanas intermedias tienen su propia profundidad. Full 3D puede recuperar parte de una ventana tapada al descubrirla por un lado, arriba o abajo. «Centrar postura» mide de nuevo tu posición desde el hub.
- **La pantalla correcta para cada cosa.** El icono y Ctrl+Mayús+Espacio abren el hub en la pantalla del visor activo. El juego se abre en la pantalla que seleccionaste para jugar. Ctrl+Mayús+9 abre la comparación lado a lado en la pantalla activa, incluso en una secundaria 2D. Mueve la raya con LT y RT o arrástrala con A y el stick izquierdo.
- **El mando navega todo el hub.** La rueda abre los controles de cada modo. Prueba y remapea el mando desde su pestaña. En los juegos de Steam, eliges cuándo abrir la superposición.

[Lee todos los cambios de la 2.6](CAMBIOS.md)

## La profundidad que ya dibuja el juego

En títulos Vulkan compatibles, SpatialHub lee el mapa de profundidad que genera el juego al dibujar la escena. Ese mapa ya distingue al personaje de la pared que tiene detrás. Si el juego no comparte su profundidad, puedes usar la conversión a partir de la imagen.

<p align="center"><img src="docs/img/readme/game-and-depth.png" width="960" alt="Cyberpunk 2077 junto al mapa que lee SpatialHub. El interior del auto está en tonos claros y la calle, más lejos, en tonos oscuros."></p>
<p align="center"><sub>Cyberpunk 2077 y su profundidad. Cuanto más claro el píxel, más cerca está del jugador.</sub></p>

- **Nativa, DLSS y Neural.** Cada opción obtiene la profundidad de una fuente distinta. En Nativa y DLSS, el visor compara los contornos del mapa con la imagen antes de modificar el suavizado al mover la cámara.
- **Modo OEM.** Usa la profundidad de juegos compatibles y coloca la mayor parte del relieve detrás de la pantalla. El modo Rendimiento también puede estimar un mapa a partir de la imagen para los efectos.
- **HDR por ojo.** La conversión de color se hace antes del tramado para evitar que el brillo de un ojo se mezcle con el otro. El visor sigue usando la calibración del monitor.

<p align="center"><img src="docs/img/readme/es/hdr.svg" width="960" alt="Cómo se convierte el color de cada ojo antes de entrelazar los dos para la lente."></p>

<p align="center"><img src="docs/img/readme/es/corners.svg" width="960" alt="Las cuatro esquinas de la corrección óptica del monitor comparadas con el cálculo anterior."></p>

## Bordes lisos en movimiento

<p align="center"><img src="docs/img/readme/es/edges-motion.png" width="960" alt="El borde dentado y el borde liso de un poste en movimiento, ampliados para comparar lo que ve un ojo."></p>
<p align="center"><sub>En esta escena de prueba, los puntos fuera de sitio junto al borde del poste bajaron del 27 % al 3 %. La imagen compara el resultado en un ojo a escala doble.</sub></p>

En la **2.6**, Nativa y DLSS cotejan los contornos de la imagen con mapas recientes del juego. Si una silueta tiene un corte nítido, el relleno toma el color del fondo junto al borde. Así se reduce la franja que podía aparecer al extender el color del objeto sobre el hueco.

<p align="center"><img src="docs/img/readme/dlss-and-use.png" width="960" alt="El mismo cuadro de Raji con la profundidad de DLSS a la izquierda y la profundidad leída del juego a la derecha."></p>
<p align="center"><sub>Raji. La diferencia mediana entre ambos mapas fue del 0,02 % del rango de profundidad en esta prueba.</sub></p>

[Cómo se alinean los mapas y qué se midió](docs/PROFUNDIDAD-FSR.md)

## Full 3D en el escritorio

Las ventanas pueden quedar delante del cristal, en su plano o detrás. Al mover la cabeza, las capas se desplazan a distinta velocidad. Con **Mirada e inclinación**, la ventana activa puede inclinarse con tu postura mientras el fondo sigue el paralaje. **Centrar postura** vuelve a medir tu posición desde el hub.

Si el paralaje descubre parte de una ventana tapada, el visor puede tomar el borde real de una captura auxiliar de KWin. El panel de Plasma conserva su plano y, cuando sales de 3D, SpatialHub guarda los ajustes del monitor hasta que KDE confirma que recuperó la resolución y el refresco anteriores.

<p align="center"><img src="docs/img/readme/screensavers-windows.png" width="960" alt="Esqueletos bailando delante y detrás de las ventanas del escritorio. Uno baila sobre el borde de una ventana."></p>

Cada monitor tiene su fondo y su salvapantallas. Un vídeo puede ir en bucle o conservar el último cuadro. Con un vídeo de fondo, una escena del salvapantallas puede ir sobre ese mismo vídeo, que en Full 3D conserva su relieve detrás de las figuras. En Full 3D, un vídeo SBS aporta dos vistas y los gatitos y pingüinos pueden caminar por tus ventanas. Un vídeo a pantalla completa pausa el fondo de su monitor. Un juego visible pausa los fondos animados en todos los monitores.

**Fondos** tiene tres pestañas: Fondo, Salvapantallas y Bloqueo. Cada una tiene una lista con tus vídeos y sus miniaturas, y al elegir un vídeo se aplica. El vídeo que señalas con el ratón o con el mando se ve sin sonido en una vista previa grande junto al panel. El fondo y el salvapantallas se aplican al monitor elegido. El bloqueo usa la misma selección en todos los monitores y también admite cinco escenas integradas. Cada uso empieza silenciado y recuerda su propio volumen.

<p align="center">
  <img src="docs/img/readme/toasters-windows.png" width="454" alt="Tostadores cromados con alas que esquivan las ventanas">
  <img src="docs/img/readme/kittens-windows.png" width="454" alt="Gatitos que caminan sobre las ventanas">
</p>

[Escenas y créditos de los salvapantallas](docs/SCREENSAVERS-3D.md)

En una prueba de CPU con ventanas y fondo en movimiento, preparar el mismo mapa de profundidad del escritorio pasó de **6,4 ms a 1,55 ms**. [Cambios de la 2.6](CAMBIOS.md)

## Vídeo y efectos en 3D o en 2D

YouTube tiene sus propios ajustes de profundidad, reescalado y generación de cuadros. Los demás vídeos usan el perfil general. Desde la pastilla puedes alternar entre conversión y vídeo 3D lado a lado (SBS), abrir Efectos con vista previa o cambiar la generación de cuadros mientras se reproduce.

En una pantalla normal, **ShaderHub** usa mapas de profundidad para los sombreadores que los necesitan. **CRT Beam** en Automático sigue el refresco de una pantalla digital de frecuencia fija y respeta lo que guardaste en el perfil. Puedes guardar efectos para un juego concreto y conservar aparte tus preajustes generales.

<p align="center">
  <img src="docs/img/readme/es/panel-spatialhub.png" width="454" alt="Panel azul de SpatialHub en un monitor 3D">
  <img src="docs/img/readme/es/panel-shaderhub.png" width="454" alt="Panel rojo de ShaderHub en una pantalla normal">
</p>

## Ultrawide y varios monitores

<p align="center"><img src="docs/img/readme/es/wide.svg" width="960" alt="El hub en monitores ultrawide de 21:9 y 32:9, con las carátulas a un lado y los ajustes al otro."></p>

En **21:9 y 32:9**, las carátulas y los ajustes pueden quedar visibles a la vez. El hub adapta el espacio a cada pantalla. Elige el monitor donde quieres jugar desde su ficha. Si el hub está abierto en otra pantalla, el destino se marca con un aviso.

<p align="center"><img src="docs/img/readme/es/ultrawide-2.6.webp" width="960" alt="Vista 21:9 de SpatialHub con las carátulas a la izquierda y los ajustes de la pantalla elegida a la derecha."></p>
<p align="center"><sub>El hub de la 2.6 en 21:9 con una biblioteca de muestra.</sub></p>

## Navegación completa con mando

El hub reúne las carátulas de Steam, Heroic, Lutris y Faugus. Con la cruceta puedes recorrer la biblioteca y Ajustes, A confirma y B vuelve. El stick izquierdo mueve el cursor y el derecho desplaza las páginas. Dentro de Efectos, los gatillos desplazan la comparación en vivo.

El botón central abre una **rueda** en escritorio, vídeo y juegos. Elige con el stick izquierdo y confirma con A. Desde ahí puedes abrir Efectos, Depuración o, en un juego de Steam, su superposición. En la pestaña **Gamepad** puedes probar botones, ejes y vibración y guardar controles por modo.

<p align="center"><img src="docs/img/readme/es/gamepad-2.6.png" width="960" alt="La rueda selecciona la superposición de Steam junto a la pestaña Gamepad con prueba de botones, vibración y remapeo para escritorio, vídeo y juegos."></p>
<p align="center"><sub>La rueda de juegos y la pestaña Gamepad, dibujadas por el hub de la 2.6.</sub></p>

- **Escritorio.** Desde la rueda puedes mover y redimensionar las ventanas que lo admiten. Start alterna entre maximizar la ventana y devolverla a su tamaño anterior.
- **Vídeo.** En YouTube, los gatillos avanzan y retroceden. LB y RB ajustan el volumen. B vuelve al vídeo al salir de Efectos.
- **Juego.** Una pulsación de Vista llega al juego. Dos seguidas muestran la guía lateral y ceden el mando al hub. Si el botón central está asignado a SpatialHub, B o el propio botón central pueden cerrar la superposición de Steam.

## Compatibilidad

| | |
| --- | --- |
| **Escritorio** | La integración completa está pensada para **KDE Plasma con Wayland**. `spatialhub environment` muestra qué funciones hay en tu sesión. [Compatibilidad de escritorios](docs/ESCRITORIOS.md) |
| **GPU** | Vulkan 1.3. La profundidad de juegos se ha probado en NVIDIA y en una escena de prueba con AMD. |
| **3D sin gafas** | Samsung Odyssey 3D G90XF. Conecta su cable USB-B para la cámara y la lente. `spatialhub doctor` comprueba qué detecta el runtime. |
| **Otras plataformas** | Los paquetes de esta versión son para Linux. [Estado de Windows y macOS](docs/PLATFORMS.md) |

## Guías y créditos

- [Guía](docs/GUIA.md) · [Referencia](docs/REFERENCIA.md) · [Cambios de la 2.6](CAMBIOS.md)
- [Cómo se lee la profundidad](docs/PROFUNDIDAD-FSR.md) · [Mediciones de rendimiento](docs/RUNTIME-PERFORMANCE.md)
- [Contribuir](CONTRIBUTING.md) · [Licencias](LICENSES/README) · [Créditos](docs/REFERENCIA.md#créditos)

SpatialHub usa **CC BY-NC-SA 4.0**. El proyecto toma como referencia el trabajo de macdissey-3d y Linux 3D SBS Player. Si te sirve y te nace apoyarlo, puedes [invitarle un café a su desarrollador](https://paypal.me/thecavedweller).

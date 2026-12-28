# SpatialHub · ShaderHub — un runtime de 3D y profundidad para Linux: 3D sin gafas en el Samsung Odyssey 3D (G90XF), y sombreadores, profundidad y generación de cuadros en cualquier pantalla

> Esta es la **referencia completa** (fue el README hasta la v1.18). El resumen corto e ilustrado es el [README](../README.es.md).

> **Un runtime, no un programa más.** SpatialHub está entre los juegos, los vídeos y el escritorio y la pantalla, y les
> da 3D y profundidad: la profundidad del propio juego (o la de una red), las dos vistas y el tramado para la lente. Va
> integrado en el escritorio, en los lanzadores de juegos (Steam, Heroic, Lutris, Faugus; Epic, GOG y Amazon con tu
> cuenta) y en las herramientas de alrededor de los juegos (gamescope, MAKO, ReShade, Neural Forge), y se enciende solo
> cuando algo lo necesita.

> **Dos caras, un runtime.** En el Odyssey 3D es **SpatialHub**: todo lo de abajo. En cualquier otra pantalla es
> **ShaderHub** (en rojo): la lista de juegos, los efectos de ReShade, las integraciones y la generación de cuadros, con
> lo del 3D apagado. Las fichas de arriba del panel eligen la pantalla. En Linux las órdenes son `spatialhub`, `spatialhub-panel`
> y `spatialhub-workshop`. La unidad de systemd y las rutas de datos y estado conservan sus nombres históricos. [Órdenes públicas y compatibilidad, en inglés](../CONTRIBUTING.md#public-commands-and-compatibility)


[English](REFERENCE.md) · **Español**

SpatialHub maneja el Samsung Odyssey 3D G90XF (lente lenticular y seguimiento de ojos) en **Linux
con Wayland** (KDE Plasma). Enciende la lente y el modo 3D del monitor, teje las dos vistas para
tus ojos, sigue tu cabeza con la cámara infrarroja del propio monitor y lo apaga todo al salir.
Samsung solo da programa para Windows; esto es un port hecho desde cero en C++ y Vulkan.

Lo que tienes:

- **Vídeos lado a lado y arriba-abajo** en 3D, desde cualquier reproductor o navegador a pantalla completa.
- **Vídeo normal (2D) a 3D** con una red de profundidad que corre en tu tarjeta gráfica (modelo abierto, se baja una vez).
- **Juegos** de tu biblioteca de Steam, cada uno con su interruptor 2D/3D.
- Un **panel de ajustes** flotante sobre el escritorio o el vídeo, en **7 idiomas** (English,
  Español, Français, Deutsch, 中文, 日本語, Русский), actualizaciones desde este repositorio y
  desinstalación con un clic.

![La pastilla y su menú del relieve](img/es/pill.png)

## Lo nuevo de la 2.0

- **Full 3D mode** (KDE Plasma): todo el escritorio en 3D en el Odyssey 3D, cada ventana a su profundidad. La que tiene el foco va en el
  plano de la pantalla, donde lo que ves es donde picas; las demás detrás, en su orden, el fondo detrás de todas, y tu cabeza mueve lo
  de atrás contra el plano. Al cambiar el foco, viaja; no salta. Los vídeos dentro de las ventanas llevan su propia profundidad; un
  juego, la que se eligió para él, y a pantalla completa es ese juego como siempre. Solo en el monitor 3D (un segundo monitor se queda
  como está). Su interruptor, en la barra de arriba; sus ajustes, en la pestaña 3D.
- **Todas tus tiendas en Juegos, en una lista**: Steam, Heroic, Lutris y Faugus tal cual, y Epic, GOG y Amazon con tu propia cuenta
  (legendary, gogdl y nile, que vienen con Heroic): inicias sesión desde su icono junto a *Juegos*, ves toda tu biblioteca, e instalas,
  paras y desinstalas desde las carátulas. Lo no instalado va aparte, con buscador. Integraciones va en los campos de cada tienda, o
  en el propio lanzamiento en las que arranca SpatialHub. `spatialhub stores`.
- **Modo mando**: el botón central abre el hub sobre un juego o un vídeo, y el panel sin sesión; la cruceta y el stick mueven un anillo
  de foco como en una consola, A elige, B vuelve, los gatillos superiores cambian de pestaña, y Juegos es un carrusel (Y para la
  cuadrícula). El juego no recibe el mando mientras lo tiene el hub. Ajustes → Interfaz: el botón central se le puede devolver a Steam.
- **Ultrawide**: Juegos siempre a la vista en una mitad del hub (desde la 1.89).
- **Un runtime de 3D y profundidad**: así se presenta ahora SpatialHub, integrado en el escritorio, los lanzadores y las herramientas.
- Además: salvapantallas y, de fondo, el del sistema o un vídeo, una píldora de ShaderHub más limpia, la generación de cuadros desde el
  borde derecho. Esta versión se publicó bajo PolyForm Noncommercial 1.0.0. [Historial de licencias](../LICENSES/README).

## Lo nuevo de la 1.89

- **Ultrawide** (desde el doble de ancho que de alto, en el escritorio): Juegos queda fija en una mitad del hub, con sus letras en medio, y las demás pestañas van en la
  otra; el engranaje de una carátula abre sus ajustes al lado. Ajustes → Interfaz → *Juegos, en esta pantalla ancha*: izquierda, derecha o como pestaña, por monitor
  (`~/.config/spatialhub/panel-juegos`). Las carátulas al frente son más pequeñas y más. Las vistas previas y la de depuración siguen a pantalla completa con su columna.
- **Integraciones**: parámetros, comandos, opciones del juego y de gamescope en listas con casilla y aspa; la resolución, en un solo sitio; lo que depende de otra cosa solo sale
  con ella.
- **Las pestañas se arrastran** al orden que quieras, y el cuadrito de Idioma también. Los atajos de teclado están en Ajustes.
- **Los ajustes están en `~/.config/spatialhub`** (1.87); `~/.config/odysseyvk` queda como enlace para las versiones anteriores.
- **Las carátulas al frente** a los 8 s, nunca de espaldas y más inclinadas al subir y bajar la vista.
- **Informar de un error** aparta el hub para el navegador.

## Lo nuevo de la 1.82

- **El panel, reordenado**: las pestañas en una fila baja arriba y las opciones rápidas en otra abajo, que se arrastran al orden que quieras. Las rayitas de los
  lados lo hacen más ancho o más estrecho, en cada monitor; lo que tiene cada pestaña y cada opción sale al pasar el ratón.
- **Juegos**: favoritos y recientes arriba, después por letra, y un ojo que esconde. Sin barras: las listas corren con el ratón cerca de su borde. Sin tocar nada,
  las carátulas pasan al frente; dentro de un juego, «Jugando ahora».
- **La generación de cuadros** sale del borde derecho de la pantalla, en vídeos y en juegos.
- **ShaderBeam va solo**: el CRT late con los cuadros que salen, los Hz del monitor van con el vídeo y el cine con generación ya no tiembla.
- **Preajustes del relieve** (Suave, Medio, Intenso) y una prioridad del visor para los vídeos y otra para los juegos.
- **Los atajos** se pueden quedar sin tecla; Ctrl+Mayús+Espacio también muestra y oculta el hub en el escritorio.
- **HDR sin mezclar los ojos**, solo en los monitores 3D a los que les hace falta, con una prueba que lo dice en los demás.
- **Todo lo que eliges está en `~/.config/odysseyvk`** (desde la 1.87, `~/.config/spatialhub`): se mueve solo. Un `rollback` a una versión anterior no ve lo que se movió.

### Lo nuevo de la 1.67

- **El vídeo manda desde el principio**: mientras la pastilla se presenta, los clics van al vídeo y el teclado se le devuelve, así que un clic o la barra espaciadora
  lo pausan sin tocar antes el hub. Con `foco_al_video = no`, el teclado se queda con el visor, como antes.

### Lo nuevo de la 1.66

- **El rojo en lo negro, con la pantalla en HDR**: el escritorio mezcla los colores después de la trama y la luz de un ojo enciende subpíxeles del otro. Ajustes →
  *HDR sin mezclar los ojos* convierte los colores de cada ojo antes de la trama (apagado de fábrica; solo con el HDR de la pantalla encendido).
- `spatialhub screentest black`: un ojo en negro y el otro en colores, para ver qué se cuela.

### Lo nuevo de la 1.65

- **EdgeSync**: las luces de debajo de la pantalla siguen la imagen (Ajustes → *EdgeSync*; lo hace el monitor, SpatialHub lo enciende y lo apaga por DDC/CI).
- **Otros monitores 3D sin gafas** se pueden preparar: los monitores están en una tabla y el Acer SpatialLabs 27 es un candidato, apagado salvo que se pida.
- `spatialhub screentest colours`: si cada color se cuela a la misma fase.

### Lo nuevo de la 1.64

- **La prioridad del visor en la tarjeta vuelve a valer** para quien la eligió (Ajustes → *Prioridad del visor en la tarjeta*): cada instalación le
  quitaba el permiso sin avisar. Instala otra vez después de elegirla (`spatialhub update`).
- **Cada imagen de la cámara se fecha con su hora**: una que tarda más en calcularse ya no se lee como movimiento de la cabeza.
- La foto de la cámara solo se escribe con su vista previa abierta.

### Lo nuevo de la 1.63

- **Las cuatro esquinas de la lente**: la parte de la trama que sigue a tus ojos estaba bien arriba y faltaba abajo, desde el primer visor de
  Vulkan. Es la imagen doble. Las rampas, la fase y el fantasma parejo, que lo compensaban en un sitio, salen de `serve.conf` una vez (el
  fichero de antes queda en `serve.conf.antes-1.63`).
- **Los ojos en su sitio y la fase fina de la lente**, medidas en la pantalla. `spatialhub screentest`: las pruebas con que se midió, para quien vea
  un fantasma ([cómo se leen](SCREEN-TEST.md), en inglés). No escriben ningún ajuste y a nadie le hacen falta.
- `lente = paso inclinación d n`: los números de fábrica de la lente de tu unidad, si los sabes.
- **Nada que calibrar**: la calibración de la cámara viene ya por defecto, así que el seguimiento de los ojos funciona recién instalado. La de tu
  propio monitor, leída con `spatialhub ctl calib`, manda sobre ella. Los cuatro números de la lente son, por defecto, los de la misma unidad.

### Lo nuevo de la 1.62

- **Probado en GNOME Shell 51**: abrir los ajustes ya no tumba un escritorio sin teclado, y dice por qué no pueden abrirse ahí; las
  palomitas del menú de la bandeja se actualizan.

### Lo nuevo de la 1.61

- **Un menú al clic derecho en el icono de la bandeja** (de Noa3): el 3D de la ventana actual, «Vídeos y YouTube en 3D» (`videos_auto`),
  el panel y cerrar.
- **La barra del panel se arrastra con el ratón** (de Noa3).

### Lo nuevo de la 1.60

- **La proporción del CRT, más rápida y sin cerrar el juego si se puede**: al que no la toma se le manda primero Alt+Enter dos veces (salir
  de pantalla completa y volver); solo si ni así, se cierra y se reabre.

### Lo nuevo de la 1.59

- **16:10 de verdad en el CRT**: muchos juegos no cambian de proporción en marcha (Raji se quedó en 3840x2160). Pasados desde los ajustes
  se cierran y se vuelven a abrir allá, con un aviso y 15 s para decir que no; se aprende por juego.
- **Los ajustes en el morado del OEM**, el cursor al centro al tomar el ratón con su tecla, y «Cursor sobre el hub» en Ajustes: el del
  escritorio o el del hub.

### Lo nuevo de la 1.58

- **El cursor del hub: grande, del color del hub y en 3D**, tejido sobre el juego, con la punta en la pantalla y el cuerpo hacia fuera;
  plano en el escritorio y en ShaderHub. Un anillo se abre desde la punta al tomar el ratón. `cursor_3d = no` lo quita.
- **El paralaje del OEM también en Nativa, DLSS y Neural**: su margen de alcance y su paralaje de la cabeza, con valores propios para juegos.

### Lo nuevo de la 1.57

- **En un monitor 4:3, un juego con gamescope va en 4:3 y, si no lo llena, en 16:10**, también con el juego abierto; de vuelta en uno de
  16:9, el suyo. Se aprende por juego; «Proporción a la que se reescala» (Auto, 4:3, 16:10, 16:9; antes «Proporción en este monitor») en Integraciones → Resolución lo fija a mano.
- **ShaderBeam y los efectos vuelven a ir en los juegos con gamescope**: el panel escribía los de los vídeos.

### Lo nuevo de la 1.56

- **Algo de paralaje en el modo OEM**: su margen de alcance (15 %) y su paralaje de la cabeza (150 % de la geometría real), dos
  deslizadores bajo sus dos barras, en el menú Relieve. En 0 % y 100 % queda como estaba.

### Lo nuevo de la 1.55

- **El juego cambia de monitor desde los ajustes**: con un juego abierto, picar otra pantalla arriba lo pasa a ella y abre la sesión
  que le toca (3D o ShaderHub). Si no se queda, una tarjeta lo avisa, lo cierra y lo vuelve a abrir en esa pantalla (15 s para decir
  que no). Desde la terminal, `spatialhub ctl moveto DP-7`.

### Lo nuevo de la 1.54

- **La imagen a 22 cuadros por ratos, en juegos con gamescope**: el visor le pide a gamescope que componga cada cuadro.

### Lo nuevo de la 1.53

- **x0**: MAKO dentro del juego sin generar, para encenderlo y apagarlo con el juego abierto. Cada juego empieza ahí.

### Lo nuevo de la 1.52

- **FIFO o Mailbox en la generación de cuadros de MAKO**, en el menú del cuadro de FPS, la pestaña FG y las Integraciones de cada juego.

### Lo nuevo de la 1.51

- **El aviso del modo OEM sale una sola vez**: aceptado, desde entonces se pone directo.

### Lo nuevo de la 1.50

- **Un margen de alcance en los vídeos**: un 15 % más de relieve y paralaje sobre los topes de Samsung, con su deslizador en el menú
  del relieve (0 a 50 %), y otro para el paralaje de la cabeza en los vídeos.

### Lo nuevo de la 1.49

- **La generación de cuadros, apagada en todos los juegos** hasta que la enciendas en cada uno; cada juego la recuerda.
- **El 3D se recupera solo** cuando el escritorio le cambia la ventana un momento (una captura, otro monitor): parecía que el rastreo
  de ojos se había quedado. Y el rastreo se reinicia solo si de verdad se queda.
- Cerrar un juego ya no vuelve a preguntar por el modo OEM.

### Lo nuevo de la 1.48

- **Modo OEM**: sobre un juego, las reglas del programa de Samsung. Su píldora morada, a la derecha de Neural | Rendimiento, avisa
  antes de que puede disparar un antitrampas. Se quita en Ajustes → 3D.
- **Cada juego recuerda su modo de profundidad**, en el orden Nativa, DLSS, Neural y Rendimiento; la nativa por defecto.
- **La imagen ya no se queda congelada** varios segundos con los contornos moviéndose encima.
- **Generación de cuadros**: el flujo y el modo rendimiento se eligen a mano otra vez.

### Lo nuevo de la 1.47

- **Bordes de los juegos en movimiento**: la profundidad va al ritmo del juego, con los colores de la imagen de ahora, y se suaviza al correr.

### Lo nuevo de la 1.46

- Las láminas oscuras van planas en el modo rendimiento, y «FPS monitor» apagado quita también el cuadro de los vídeos.

### Lo nuevo de la 1.45

- **Bordes de los juegos en movimiento** más limpios: cada profundidad se empareja con su cuadro.
- **Profundidad de DLSS por defecto**, en verde, y un clic en la cápsula pasa a Neural, Nativa y Rendimiento.
- El atajo del hub se avisa en medio de la pantalla, y el menú del cuadro de FPS no pierde el ratón.

### Lo nuevo de la 1.44

- **Juegos que alternan dos profundidades** (Raji): una por cuadro y con un cuadro menos de retraso.

### Lo nuevo de la 1.43

- **Bordes de los juegos** sin raspones, y más finos con la imagen quieta.
- **El texto de una página**, en un solo plano, también en el modo rendimiento. Los menús sin escena, planos.

### Lo nuevo de la 1.42

- **La anticipación de la cabeza** ya no sacude la trama al moverse.
- **En los juegos con su propia profundidad**, los cantos no llevan una profundidad inventada, y los dos planos no la tocan.

### Lo nuevo de la 1.41

- **Raji** ya no se queda congelado al arrancar con gamescope, MAKO y Neural Forge a la vez.

### Lo nuevo de la 1.40

- **El estilo del contador de FPS** vale también sobre los vídeos.
- **Su vista previa** se pinta igual que el contador, con las cifras de verdad si hay un vídeo o un juego debajo.

### Lo nuevo de la 1.39

- **El contador de FPS** dice debajo la tecla que lleva el ratón a la pastilla.

### Lo nuevo de la 1.38

- **Reescalado**, en Integraciones, va arriba de Parámetros y se despliega; plegado dice lo que hay puesto.
- **El menú del FPS monitor** se aplica al momento al contador y enseña una vista previa al lado.
- **Ctrl+Shift+Espacio** lleva el ratón a la pastilla; los atajos de la profundidad van en su propio desplegable.

### Lo nuevo de la 1.37

- **La proporción 16:9 / 16:10 de gamescope** sale solo con el hub en un monitor de 4:3.

### Lo nuevo de la 1.36

- **«Superposición de Steam» en Integraciones → Gamescope**: se enciende junto con gamescope (sin ella Steam no activa el
  mando) y dice cómo está en Steam.

### Lo nuevo de la 1.35

- **Al añadir gamescope a un juego se enciende su superposición de Steam** (para el mando), también con Steam ya cerrado.

### Lo nuevo de la 1.34

- **El mando en los juegos con gamescope**: sin la superposición de Steam encendida, Steam no le activa el mando al juego.
  Al cerrarse Steam, el servicio la enciende en los que van con gamescope (`superposicion_gamescope = no` lo apaga).

### Lo nuevo de la 1.33

- **Con la profundidad del propio juego ya no corre el detector de rótulos**, que tomaba trozos de la escena por texto y
  los llevaba al plano de la pantalla. Los textos que no estén en la máscara del HUD toman el relieve de la escena.

### Lo nuevo de la 1.32

- **Los cuadros sueltos en los juegos con profundidad nativa**: la profundidad traía puntos sueltos mucho más cercanos
  que su entorno; ahora se quitan antes de hacer el relieve. `ODYSSEYVK_MOTAS=0` lo apaga.
- **El relieve del modo rendimiento vuelve a ser el de la 1.28**: lo de la 1.29 le quitaba forma a los objetos.

### Lo nuevo de la 1.31

- **Ctrl+Mayús+9** (la vista de profundidad) guarda además el mapa de ese momento en
  `~/.local/state/odysseyvk/foto-mapa/`, para poder mirar de dónde sale un defecto del relieve.

### Lo nuevo de la 1.30

- **Menos cuadros y siluetas repetidas junto a los cantos en los juegos.** Con la profundidad del propio juego el mapa
  se renueva 24 veces por segundo en vez de 6 y llega antes: iba hasta 200 ms por detrás de lo que se movía.
- **Las zonas oscuras de un juego ya no se toman por bandas negras** de una película.

### Lo nuevo de la 1.29

- **El modo rendimiento ya no curva tanto la imagen.** Los textos y los menús no salen con un bulto de relieve encima
  (las letras se veían dobladas e inclinadas), y en las escenas el relieve es más liso: la curvatura del mapa baja a
  menos de la mitad y el sujeto sigue en su sitio.

### Lo nuevo de la 1.28

- **La calidad de la generación se ajusta sola también en adaptativo**: la primera vez que un juego genera así, el
  visor prueba el flujo y el modo rendimiento mirando los cuadros de verdad del juego, y lo deja apuntado.
- **La tecla de subir el multiplicador ya no reescribe el perfil** cuando está en su tope.

### Lo nuevo de la 1.27

- **La generación de cuadros ya no frena al juego.** Dentro de gamescope, MAKO con el multiplicador fijo dejaba al juego
  en refresco ÷ multiplicador (41 cuadros de verdad con x4 a 165 Hz, 19 a 75 Hz) y a ese ritmo iban la cámara y el
  ratón. Ahora es adaptativa: el juego da los suyos y MAKO genera los que faltan hasta el refresco, como mucho el
  multiplicador elegido. No hay nada que configurar.
- **Dónde se toca**: clic en el cuadrito de FPS (Generación y Multiplicador), el botón «FG» de la pastilla de ShaderHub,
  o las teclas Fin (encender/apagar), RePág y AvPág (multiplicador).
- **El cuadrito de FPS enseña reales, generados y en pantalla en todos los modos**, también en ShaderHub y con Neural
  Forge; sin generación, solo los del juego.
- **Límite de FPS** (Integraciones, para todos los juegos o para uno): Automático, Pantalla, 30, 45, 60, 90, 120 o Sin
  límite. *Automático* (de fábrica) mira a qué pantalla va el juego al abrirlo: en un CRT (4:3 o de menos de 100 Hz) lo
  hace presentar sincronizado con su refresco (FIFO), y en un monitor moderno lo deja como esté. *Pantalla* lo sincroniza
  siempre. Un número limita los cuadros de verdad dentro del juego, sin chocar con gamescope ni con MAKO. El
  `--framerate-limit` de gamescope, que no limitaba al juego, ya no se usa.
- **Nunca menos de 45 cuadros de verdad por culpa del multiplicador**: un perfil fijo que dejaría al juego por debajo
  pasa a adaptativo solo.
- **Sincronía adaptativa (VRR) de gamescope**: un interruptor en su sección, apagado de fábrica.

### Lo nuevo de la 1.26

- **Los juegos dentro de gamescope ya no lo tumban**, se lancen como se lancen: nuestra capa apaga la capa WSI de
  gamescope dentro del propio juego (la 1.25 no llegaba a hacerlo y Steam solo recibe las líneas nuevas al cerrarse).
- **Menos tirones**: el visor ya no espera a la tarjeta para leer la imagen de la red de profundidad ni para subir su
  mapa. Se notaba sobre todo con la generación de cuadros de los vídeos.
- **La pastilla vuelve al acercar el ratón** también con el contador de FPS puesto.
- **El cuadrito de FPS y su menú** reconocen el juego que corre dentro de gamescope: enseñan sus cuadros generados y
  cambian su perfil.
- **Lo lanzado desde el panel se abre en la pantalla elegida** (la 1.25 no llegaba a mover la ventana).

### Lo nuevo de la 1.25

- **ShaderBeam llega a los Hz del monitor**: el deslizador de los *Hz del CRT* ya no para en 120 (con un vídeo a 96
  cuadros por la generación de cuadros, o un juego a más de 120, el CRT puede ir a los cuadros que llegan). El *BFI
  simple* va siempre a un divisor entero de los Hz del monitor (a 165 Hz: 82,5, 55, 41…): sin destellos sueltos.
- **La vista de depuración de ShaderBeam, rehecha**: al encenderla desde el panel, el panel se queda en una columna con
  lo de ShaderBeam y lo demás es la imagen de verdad; la raya se arrastra, y el cuadro dice en grande si funciona,
  cuánta estela queda, cuántos refrescos se pierden por segundo (y si son del visor o del compositor) y lo que le
  cuesta a la tarjeta.
- **El reescalado de los vídeos ya no da tirones al medir**, y sube a 6K u 8K también un vídeo que ya llega a la
  resolución de la pantalla.
- **Gamescope y MAKO ya no chocan**: dentro de gamescope los juegos van sin su capa WSI y MAKO solo entra en el juego que
  tiene la generación de cuadros encendida (su reescalado nunca va con gamescope). Se aplica también al lanzar el juego,
  sin esperar a cerrar Steam. `ENABLE_MAKO` ya no se elige: sale solo.
- **Las carátulas de Juegos**: lo 2D en rojo (el marco y la pastillita), más inclinación y más tamaño al pasar el ratón;
  en ShaderHub, sin la pastillita 2D/3D.
- **El cuadrito de los FPS**: su flechita baja al pie del submenú abierto y apunta arriba; y con el contador puesto, la
  pastilla no sale al empezar: aparece al acercar el ratón.
- **En el escritorio, picar otra pantalla** en la barra del panel lo pasa a ella al momento, y lo que se lance desde ahí
  se abre en esa pantalla.

### Lo nuevo de la 1.24

- **El reescalado sigue los cambios de resolución** del vídeo a medias (la calidad automática del reproductor) en unos
  segundos, y arranca antes con vídeos suaves.
- **El cuadrito de los FPS lleva una flecha**: se pica y abre su menú.

### Lo nuevo de la 1.23

- **Las órdenes de la terminal, en inglés**: `spatialhub update`, `rollback`, `uninstall`, `settings`… Las de antes
  (`actualizar`, `volver`, `desinstalar`) valieron hasta la 2.6.29, que quitó los nombres en español.
- **El reescalado de los vídeos llega a más**: reconoce el 144p, reescala todo lo que llegue a menos resolución que la
  pantalla (también un 1440p en 4K) y admite 6K y 8K de resolución final. Su resolución final se elige también en el
  menú del cuadrito de los FPS.
- **La raya de las vistas previas se arrastra**, en la de efectos, la de profundidad y la del reescalado.
- **Un clic en el vídeo o en el juego oculta la pastilla.**

### Lo nuevo de la 1.22

- **El botón de actualizar del panel vuelve a actualizar.** Había dejado de funcionar en la 1.16. La orden actual en la
  terminal es `spatialhub update`.

### Lo nuevo de la 1.21

- **Efectos y FG, en gris en el escritorio**: son de lo que se está viendo; se abren con el panel sobre un juego o un
  vídeo.

### Lo nuevo de la 1.20

- **Las carátulas de Juegos**: la de un juego puesto en 3D crece un poco más al pasar el ratón; las de los juegos en
  2D se quedan quietas.

### Lo nuevo de la 1.19

- **Los vídeos se reescalan solos.** El reproductor estira el vídeo hasta la pantalla; el visor mide en la imagen a qué
  resolución va de verdad, recupera sus puntos y lo vuelve a subir con FSR 1 (por shader, en la tarjeta). Va encendido
  de fábrica y solo actúa sobre lo que venga estirado al doble o más (un 1080p o menos en 4K): lo demás no se toca.
  Con el panel sobre un vídeo, la pestaña *Reescalado* (en el sitio de Integraciones) lo apaga, elige la resolución
  final y la nitidez, y tiene su vista previa, con el vídeo partido por una raya.
- **ShaderBeam también en los vídeos, y con vista de depuración**: media pantalla sin él y media con él, unas barras en
  movimiento y un cuadro que dice si está funcionando con ese monitor.
- **La generación de cuadros, más sencilla.** Sobre un vídeo, el menú del cuadrito de los FPS enciende la de los vídeos.
  En un juego se elige solo el multiplicador: el flujo y el modo rendimiento los prueba el visor, quedándose con la
  mayor calidad que no cueste cuadros. LSFG solo sale si Lossless Scaling está instalado.
- **ShaderHub para los vídeos** en cualquier pantalla sin 3D, con sus efectos y sus perfiles.
- **«Movie Mode»** reparte los cuadros de una película a paso fijo y puede poner el monitor a 119,88 Hz.

### Lo nuevo de la 1.18

- **Vigila más que los FPS.** La flechita de la tesela *Cuadrito de FPS* abre una lista, como MangoHud: cada tarjeta
  en su fila (el uso y, si se marcan, su temperatura, memoria y consumo), el uso y la temperatura del procesador, la
  memoria del sistema y el tiempo por cuadro del juego. El cuadro sale en la esquina de arriba a la derecha cuando la
  pastilla se oculta, solo sobre los juegos. Dice «DLSS» solo mientras la profundidad
  sale de ahí de verdad.
- **El 3D ya no parpadea al abrir o cerrar el panel**, y el navegador ya no pausa el vídeo: el visor se minimizaba
  solo cada vez que perdía el foco.
- **La tarjeta de «el juego se cerró»** solo sale si el juego se cierra en los 20 segundos de entrar en 3D (una
  caída), no al salir tú.
- **Una instalación en silencio**: `install.sh` enseña unas pocas líneas; el detalle va a `build/compilacion.log`.
- **El interruptor de la profundidad de DLSS vale al momento.** Apagar *Usar la profundidad de DLSS* vuelve a la red
  de profundidad en el mapa siguiente (antes esperaba al siguiente vídeo) y el juego deja de copiar su profundidad;
  encenderlo trae la del juego igual de rápido. El modo *Rendimiento* no la usa nunca: ni red ni DLSS.
- **Lo pesado va a la segunda tarjeta.** Con dos tarjetas, la red de profundidad corre sola en la que no dibuja el 3D
  ni el juego (`red = auto`, lo de fábrica; un número la sigue fijando a mano). Si puede ir a más de una, el visor
  las mide con la red que corre y se queda la que menos le quita al juego, hasta que cambies de red. Con el juego
  dibujado en otra tarjeta que la del monitor, la red va a la del visor y nunca a la del juego; y si el visor lleva
  en esa tarjeta el complemento neural, la red corre al lado en un proceso propio (en un mismo proceso falla: medido
  en una RTX 5080). `SPATIALHUB_NET_PROCESS=0` la deja dentro del visor. Si ninguna red abre, un vídeo normal se ve en
  2D plano y no partido como lado a lado.
- **La generación de cuadros desde el cuadrito de los FPS.** El clic derecho en el cuadrito abre la generación de
  cuadros de MAKO del juego de debajo, como el menú de vkDaedalus: encendida o apagada, el modelo (LSFG o MAKO FG), de
  x2 a x4, el flujo y el modo rendimiento. Escribe el perfil del juego en el `conf.toml` de MAKO (antes, una copia; y
  comprobado con `mako-cli validate`), que MAKO lee en marcha; con la profundidad de DLSS, el cuadrito dice además lo
  que llega a la pantalla. La capa de MAKO se pone en Integraciones (`ENABLE_MAKO`).
- **Una pestaña FG.** Una tesela nueva arriba, FG, dice el multiplicador de MAKO del juego que corre (X2, X3, X4); dentro
  están el botón para instalar MAKO FG y el perfil de MAKO del juego.
- **Generación de cuadros en los vídeos.** En la pestaña FG, «Activar en vídeos» con x2, x3 o x4: el propio visor le pide a
  MAKO FG los cuadros intermedios de un vídeo (no de los juegos), unos 2 ms por cuadro en una RTX 4090; el vídeo va unos
  21 ms por detrás con x2.
- **MAKO FG con un botón.** Si falta el generador propio de MAKO (`mako-fg-host`), el menú y la pestaña FG ofrecen
  «Instalar MAKO FG · 19 MB»: MAKO FG V1.24 de Hugging Face, fijado y con el SHA-256 comprobado, en
  `~/.local/share/odysseyvk/mako-fg` sin root; los juegos con MAKO lo reciben con `MAKO_FG_HOST` en su línea de Steam.
  También `spatialhub mako status|install|remove`. MAKO FG es de uso no comercial (CC BY-NC 4.0).
- **Los cuadros reales y los generados en el cuadrito.** Como vkDaedalus, una segunda capa mínima cuenta los cuadros
  debajo de MAKO y la de SpatialHub encima, así que el cuadrito dice «Reales» y «Generados» (`ODYSSEYVK_CONTAR_MAKO=1`,
  que Integraciones pone junto a `ODYSSEYVK=1` y `ENABLE_MAKO=1`).
- **Los efectos de ReShade, en el visor 3D.** Una pestaña **Efectos** junto a Juegos y un icono de efectos en cada
  carátula: los `.fx` de ReShade de la carpeta de SpatialHub, `~/.config/spatialhub/reshade` (la primera vez se copian de la de vkDaedalus o vkBasalt), corren sobre cada cuadro del juego antes del 3D, con
  la profundidad del 3D como bufer de profundidad de ReShade (así los de profundidad valen en cualquier juego). Cada
  efecto con su pastilla y sus deslizadores; todos los juegos comparten unos y cualquiera puede tener los suyos
  (`~/.config/spatialhub/effects/`). La pestaña va en dos mitades (tus efectos a la izquierda; añadir uno y las
  fuentes públicas a la derecha) con la casilla *Vista previa* arriba: palomeada sobre un juego en 3D, el panel queda en
  una columna a la izquierda, como la vista de depuración, y el visor enseña el juego a pantalla completa con sus
  efectos (sin ellos si el interruptor general está apagado), pintado en la tarjeta gráfica a cada cuadro. Sin
  palomearla no corre nada de más. Cada efecto se arrastra por su agarre de puntos para cambiarlo de puesto, y su
  aspita lo quita. *Añadir un efecto* abre un selector a lo ancho de la pantalla con los que usan
  la profundidad y los que no, que corre solo con el ratón sobre sus botones. Las *fuentes públicas* (ReShade, SweetFX,
  qUINT, prod80, AstrayFX...) bajan solo los archivos que no tienes, comparados por contenido con GitHub: lo que ya tienes con ese nombre
  se queda y nunca se reemplaza, y lo bajado que quede duplicado se borra; la que no tiene nada nuevo sale en gris. Los *efectos de MAKO* (los que trae su vkBasalt: Bleach Bypass, Noir, Clarity, Levels Plus, Crop Stretch y sus versiones de catorce de SweetFX) van aparte, en una sección plegada al final: son opcionales y no se bajan solos. Al pulsar su botón entran en `Shaders/MAKO` con `MAKO_` delante del nombre, sin tocar los tuyos; con MAKO instalado se copian de su paquete (comprobados contra GitHub) y no hace falta MAKO para usarlos. El compilador es el de ReShade FX (crosire, BSD-3) con los arreglos de vkDaedalus.
- **Teclas de juego.** Solo sobre un juego: `Insert` oculta o muestra la pastilla, `Supr` cambia la profundidad entre
  DLSS y el modelo elegido, `Fin` enciende o apaga la generación de cuadros de MAKO, `RePág` / `AvPág` dan x2 → x3 → x4 y
  al revés, `Inicio` enciende o apaga los efectos del juego (todas se cambian en Atajos de teclado). `Fin` es también la tecla del menú de vkDaedalus: KDE se la queda
  mientras el visor está sobre un juego.
- **La generación de cuadros de cada juego en sus Integraciones** (su perfil de MAKO, por su ejecutable), y con el tiempo
  por cuadro marcado el cuadrito dice «Reales», «Generados» y «En pantalla» también sin DLSS. El cuadrito sale ahora
  solo con la pastilla oculta.
- **Neural Forge fuera tras un fallo.** Con Neural Forge, Integraciones abre el juego con `spatialhub game`: si la tarjeta
  da un Xid en sus procesos, Neural Forge se apaga para ese juego y el juego se vuelve a abrir sin él; sale apagado en
  las Integraciones del juego hasta que se vuelva a poner.
- **Una prueba en cada cambio de capa**: otra red, la profundidad de DLSS que llega o se va, u otro preset de DLSS en
  el juego, y el registro apunta 3 segundos de lo que corre (FPS del juego, mapas por segundo, refrescos perdidos y lo
  ocupada que va cada tarjeta).
- **ShaderBeam: nitidez en movimiento en el visor 3D.** Lo que hace [ShaderBeam](https://github.com/mausimus/ShaderBeam)
  en Windows, dentro de SpatialHub: el simulador del haz de un CRT de Blur Busters corre al final de la trama en **cada
  refresco del panel**, enciende solo la franja por donde pasaría el haz y reparte los píxeles claros en los refrescos
  siguientes, como el fósforo. Un juego fijo a 60 cuadros en el G90XF a 165 Hz (2,75 refrescos por cuadro) deja un gris
  medio encendido del orden de un refresco (6 ms) en vez de 16,7 ms: mucha menos estela al moverse, a cambio de brillo, y
  sin la latencia de la generación de cuadros. Es un interruptor en la pestaña **Efectos** (todos los juegos o uno) con su
  modo (*Haz del CRT* o *BFI simple*), los *Hz del CRT* (los cuadros a los que va fijo el juego; con 55 son 3 refrescos
  justos), *Brillo contra estela*, la *Gamma del panel* (muévela si se ven franjas horizontales que bajan despacio) y el
  *Barrido*. No es un efecto de ReShade: esos corren una vez por cuadro del juego. El cuadro del juego solo cambia al
  empezar cada refresco del CRT, como en ShaderBeam, y la pastilla y el panel no parpadean. No sirve con la generación de
  cuadros de MAKO ni a más de ~100 cuadros. **Parpadea a la frecuencia del CRT: cuidado si eres fotosensible.**

| ShaderBeam, medido (4K, CRT a 60 Hz sobre 165 Hz, ganancia 0,5) | |
|---|---|
| Luz de cada una de 8 franjas de la pantalla, media de 4 refrescos del CRT | 0,499 de la de siempre en todas (gris medio), 0,500 (blanco): sin franjas |
| Tarjeta por refresco | 0,53 ms, 0,44 ms sin él (+0,09 ms) |

| | Antes | 1.18 |
|---|---|---|
| Abrir o cerrar el panel sobre un vídeo | el 3D se rehacía y el vídeo se pausaba | al vídeo no le pasa nada |
| Hacer clic en el vídeo | lo mismo | el 3D vuelve encima en ~20 ms |
| Leer 3 tarjetas, el procesador y la memoria para el cuadro | — | 0,9 ms, una vez por segundo |
| Avisos del compilador al instalar | 561 | 0 |

![El menú de la tesela del cuadrito de FPS y el cuadro con lo que vigila](img/es/monitor.png)

### Lo nuevo de la 1.17

- **Mira la profundidad mientras eliges la red.** La casilla *Vista de depuración* de la pestaña 3D enseña la
  profundidad en vivo y deja el panel en una columna a la izquierda. Cambias de red y ves la diferencia al momento;
  junto a la casilla, lo que cuesta la red, cada segundo.
- **Usa la red de profundidad que quieras.** La pestaña 3D tiene dos listas lado a lado: las redes de siempre y las
  de solo vídeos. Cualquier `.onnx` de profundidad que dejes en `~/.local/share/odysseyvk/models` sale ahí; una lista
  con más de dos pasa a ser un desplegable.
- **Una red que mira el tiempo (experimental, solo vídeos):** Video Depth Anything pequeña mira los últimos 32 cuadros,
  así que la profundidad salta menos de un cuadro al siguiente. Ve los cambios de plano en la imagen, así que un plano
  nuevo empieza limpio.
- **Tarjetas AMD:** la red del 2D→3D puede ir por ROCm (aún sin probar en una AMD de verdad).
- **La primera vez que una aplicación se pone a pantalla completa,** una ventanita pregunta 3D o 2D y lo recuerda.
- **Más ligera en NVIDIA:** 30 MB menos de memoria por red y, con dos tarjetas, la otra ya no pierde 386 MB.

Medido en una RTX 5080:

| | Descarga | Tiempo por mapa de profundidad | Memoria en la tarjeta | Para |
|---|---|---|---|---|
| Depth Anything V2 pequeña FP32 (la recomendada) | 99 MB | 7,3 ms | 1 GB | vídeos y juegos, en cualquier tarjeta; y la CPU, donde va 5 veces más rápida que la FP16 |
| Depth Anything V2 pequeña FP16 | 50 MB | 4,3 ms | 640 MB | más rápida si su tarjeta ya está trabajando; en una tarjeta aparte y en reposo, mucho más lenta (ver abajo) |
| Video Depth Anything pequeña | 117 MB | 122 ms | 2,8 GB | solo vídeos |

| Red de vídeo en un cambio de plano | Antes | Ahora |
|---|---|---|
| Profundidad del plano nuevo | hasta un 20 % desviada, de 2 a más de 7 segundos | bien desde el primer mapa |
| Cortes falsos en 7 segundos de una persona hablando | 1 o 2 | ninguno |

![Las dos listas de redes de la pestaña 3D](img/es/networks.png)

![Vista de depuración: la profundidad en vivo, con las listas a la izquierda](img/es/debug-view.png)

## Instalar

Arch / CachyOS, todo de una vez (una NVIDIA con CUDA, o una AMD con ROCm, para el conversor 2D→3D; lo demás va en
cualquier tarjeta con Vulkan 1.3):

```bash
sudo pacman -S --needed cmake gcc pkgconf git glfw openssl libpng freetype2 vulkan-icd-loader vulkan-headers spirv-headers glslang wayland plasma-wayland-protocols libpipewire systemd-libs mpv onnxruntime-cuda cuda cudnn
```

Con una tarjeta **AMD**, cambia `onnxruntime-cuda cuda cudnn` por `onnxruntime-rocm` (aún sin probar en una AMD de
verdad): el conversor va entonces en la tarjeta con ROCm, con el motor MIGraphX de ONNX Runtime. La primera
vez de cada sesión la red se prepara para la tarjeta y puede tardar. Si el procesador trae gráfica Radeon integrada,
la red va a la tarjeta con más memoria (`HIP_VISIBLE_DEVICES` fija una). Sin motor para la tarjeta, la red va por la
CPU. La profundidad de DLSS de los juegos es solo de NVIDIA.

```bash
git clone https://github.com/the-cave-dweller/SpatialHub.git && cd SpatialHub && ./install.sh
```

`install.sh` compila (en silencio: el detalle va a `build/compilacion.log` y sale si algo falla), pide tu clave una
vez (binario, regla udev y datos de calibración), instala la entrada del menú y arranca el servicio de usuario. Luego comprueba que el monitor se ve:

```bash
spatialhub doctor
```

No hay nada que calibrar: trae una calibración por defecto. Si el 3D no sigue bien tu cabeza, `spatialhub ctl calib` lee la de fábrica de la
cámara de tu propio monitor, una vez, y desde entonces se usa esa.

`doctor` tiene que listar la lente (`/dev/ttyACM0`), el scaler (`/dev/sgN`, vendor `GCREADER`), la
cámara (`04e8:20d7`) y el panel en 4K. Si no los ve, **desenchufa y vuelve a enchufar el cable USB-B
del monitor** una vez (la regla udev se aplica al reconectar). Nunca hagas `udevadm trigger` sobre
el monitor: reinicia su hub interno y la lente, el scaler y la cámara desaparecen hasta reconectar.

La primera vez que el servicio arranca sin red de profundidad, el panel de ajustes se abre solo en su pestaña 3D,
que lista las redes con su casilla: Depth Anything V2 pequeña, de
[huggingface.co/onnx-community/depth-anything-v2-small](https://huggingface.co/onnx-community/depth-anything-v2-small),
en **FP32** (la recomendada desde la 1.18) o **FP16** (el mismo mapa, la mitad de grande). Medido dentro del visor
con un vídeo (un mapa cada tres cuadros): con la red en la tarjeta que ya trabaja, la FP16 tarda 5,5 ms y la FP32 10;
con la red en una tarjeta aparte que solo hace eso y se queda en reposo (una RTX 5080 en P5), la FP16 tarda de 35 a
65 ms por mapa y la FP32 8,7. La que aún no está bajada
sale en gris: al picarla se baja y queda puesta; las bajadas llevan una etiqueta azul, y la marcada es la que se usa.
Cualquier otra red de profundidad `.onnx` que pongas en `~/.local/share/odysseyvk/models` sale en la misma lista. Al
acabar la primera descarga el panel se cierra y la red se carga. Desde la terminal es:

```bash
spatialhub ctl net download        # FP32
spatialhub ctl net download fp16   # FP16
```

Cuando la red tiene que ir por el procesador (sin motor para la tarjeta, o sin sitio en ninguna), SpatialHub usa la
FP32 en vez de la FP16 si está bajada: en la CPU va unas 5 veces más rápida (298 contra 1447 ms por mapa, medido por
[Noa3](https://github.com/Noa3) en un Ryzen 9 7950X3D). Con dos tarjetas, `red = N` en `serve.conf` elige la tarjeta
CUDA N.

**Solo para vídeos (experimental):** a la derecha de la lista, *Solo para vídeos* ofrece
[Video Depth Anything](https://github.com/DepthAnything/Video-Depth-Anything) pequeña (una exportación a ONNX de la
comunidad del modelo Apache-2.0: no hay una oficial). Mira los últimos 32 cuadros en vez de uno, así que la
profundidad salta menos de un cuadro al siguiente (la mitad de cambios de cerca y lejos en un paisaje, algo menos con
una persona hablando). Cuesta mucho más trabajo de la tarjeta (mira la tabla de arriba), dentro de los 6 mapas por
segundo del visor, y no va por la CPU. Marcada, vale solo con los vídeos; los juegos siguen con la red de siempre.
Los cambios de plano se ven en la imagen antes de pasar la red, así que un plano nuevo empieza limpio. Cualquier
`.onnx` con «video» en el nombre sale en esa lista. Desde la terminal: `spatialhub ctl net download video`. Con más de
dos redes en un lado, ese lado pasa a ser un desplegable.

**Probar las redes en vivo.** *Vista de depuración*, la casilla encima de las dos listas, pone la vista de depuración
de la profundidad del visor (la misma de `Ctrl+Mayús+9`, más abajo) y deja el panel en una columna a la izquierda: las
redes de siempre en la mitad de arriba, las de vídeo en la de abajo y el vídeo a la vista al lado. Junto a la casilla
sale lo que cuesta la red que va, cada segundo: milisegundos por mapa (la red sola y en total), mapas y cuadros por
segundo. Se elige otra red y se ve cambiar la profundidad; al quitar la casilla vuelve el panel entero. Hace falta un
vídeo o un juego abierto en 3D.

![Primer arranque: el panel pide la red de profundidad](img/es/first-run.png)

## Uso

Pon un vídeo a pantalla completa. La primera vez con cada aplicación (un navegador, un reproductor), una ventanita
arriba a la derecha, al estilo de la pastilla y con el color de su modo, pregunta **3D** o **2D**, con **Recordar
para esta aplicación** puesto; hasta que eliges no cambia nada en el monitor. 3D arranca el visor; 2D deja el vídeo
como está y, recordado, la aplicación se deja en paz desde entonces (las dos cosas se quitan en 3D → *Aplicaciones
que no preguntan*). Con 3D, el visor distingue
un **vídeo normal** (una imagen, se convierte a 3D) de uno **dividido** (lado a lado o arriba y abajo)
y se cambia solo. Decide con los primeros 3 s y, si sale normal, sigue mirando (desde la 1.18): un vídeo
dividido que empieza con un anuncio o con una entrada en 2D se cambia en cuanto llega la imagen dividida
(una ventana clara, o dos seguidas); si el modo se cambia a mano, deja de mirar. Compara las dos mitades
del cuadro —la imagen y su detalle fino, sin las bandas negras— y se midió con vídeos 3D lado a lado y
normales de YouTube (las cifras, en `src/tipovideo.h` y en CAMBIOS.md). Un dividido «completo» (cada imagen a
su tamaño: un vídeo de 32:9, que a pantalla completa sale entre franjas negras) se reconoce por esas franjas
a los 3 s y cada vista se agranda hasta llenar la pantalla a su proporción; antes salía el doble de ancha
(un círculo, ovalado). `ODYSSEYVK_PROPORCION=0` lo deja como antes y un número de 1 a 2 lo pone a mano.
Cuando el vídeo va al ritmo de una película (de 23 a 25,4 cuadros por segundo), en la pastilla sale el botón
**Movie Mode**: puesto, el visor dibuja al ritmo de la película en vez de a cada refresco del monitor (y
cuando mueves la cabeza, para que la trama siga a los ojos). Las
aplicaciones marcadas como 2D y los juegos siguen su camino.

La pastilla de arriba a la derecha, del alto de la barra de título del panel, se queda mientras dura el 3D: un botón
redondo de encendido (el 3D sí o no), el interruptor **Neural | Rendimiento** (la profundidad con la red o sacada de
la imagen en el procesador, y se cambia ahí mismo, en marcha), el botón del relieve (**Auto** o **Manual**, ver abajo;
en Manual su menú trae también Profundidad y Salida), los dos botones del tipo de vídeo (normal y dividido, para
cambiarlo a mano) y el engranaje que abre el panel de ajustes. Al dejar el ratón encima enseña los atajos. Se oculta
sola a los 5 segundos sin el ratón cerca; llevar el ratón a la orilla de arriba de la pantalla, donde estaba, la trae
de vuelta. Sin conversor (un vídeo dividido tal cual, o sin red de profundidad) el botón del relieve es solo Manual.

Teclas (valen aunque el teclado lo tenga el vídeo o el juego):

| Teclas | Qué |
|---|---|
| `Ctrl+Shift+1` | 3D sí / no |
| Configurable en Ajustes | menos / más profundidad |
| Configurable en Ajustes | menos / más salida |
| `Ctrl+Shift+F1` | ocultar / mostrar la pastilla |
| `Insert` (sobre un juego) | ocultar / mostrar la pastilla |
| `Supr` (sobre un juego) | profundidad: DLSS o el modelo elegido |
| `Fin` (sobre un juego) | generación de cuadros de MAKO sí / no |
| `RePág` / `AvPág` (sobre un juego) | más / menos cuadros generados (de x2 a x4) |
| `Inicio` (sobre un juego) | efectos de ReShade sí / no |
| `Ctrl+Shift+9` | vista de depuración de la profundidad (plana, sin 3D): la profundidad en gris (blanco = cerca), en naranja donde pesa la saliencia (la que elige el plano de la pantalla en Auto) y en cian lo que cae en el plano de la pantalla; otra vez para volver |
| `Esc` (en el visor) | salir del 3D |

Cada atajo se cambia en la página principal del panel → **Atajos de teclado** (la sección se pliega con la flechita de su
cabecera, como *Aplicaciones que no preguntan*; las dos empiezan plegadas): pícalo y pulsa la combinación nueva
o una tecla sola (Esc cancela y la flecha circular vuelve a la de fábrica). Una tecla sola, o con
Mayús nada más, también vale: mientras haya 3D, esa tecla ya no llega al vídeo ni al juego, y el panel lo avisa al
ponerla. Vale cualquier letra, número o signo, F1–F24, las flechas y las de moverse por la página, Espacio,
Pausa/Inter, Impr Pant, Bloq Despl y Menú. Mientras el
panel de ajustes está abierto se queda con todo el teclado, así que el juego de debajo no recibe
teclas; Esc lo cierra.

![Los atajos de teclado en el panel de ajustes](img/es/shortcuts.png)

El panel de ajustes se abre con el engranaje de la pastilla, la entrada SpatialHub del menú, su
icono en la barra de tareas o el de la bandeja del sistema (clic: ajustes, clic central: juegos, clic
derecho: el menú con el 3D de la ventana actual, los vídeos y YouTube automáticos, el panel y cerrar el
servicio). Ocupa
la pantalla entera al estilo del menú de vkDaedalus, del mismo tamaño en el escritorio y sobre un juego: una barra de
título con el aspa; debajo, una fila con una pestaña por
tema —**3D** (vídeo, pantalla, la red de profundidad, atajos de teclado, aplicaciones que no preguntan),
**Juegos**, **Integraciones** (las opciones de lanzamiento de Steam de cada juego; ver más abajo) y
**Ajustes** (los datos de rendimiento —visor 3D, tarjetas gráficas— y lo demás: fluidez, la anticipación de la
cabeza, actualizaciones, barra de tareas y bandeja, y **Desinstalar** plegado bajo su flechita)—; y, bajo la
tarjeta, otra fila con las opciones que se cambian de un clic: la profundidad, el HUD del juego, seguir la cabeza, el
cuadrito de FPS, la versión (buscar una actualización o instalarla) y el idioma. Arrastradas, van en el orden que
quieras. Las rayitas de los lados hacen la interfaz más ancha o más estrecha (doble clic: como venía), y con el ancho
las pestañas enseñan más o menos. Cada opción ocupa una fila: su explicación sale
al dejar el ratón encima. Dentro de un juego Integraciones va en gris y en Juegos solo ese juego va en color; sobre
un vídeo Juegos también va en gris. Los colores siguen al modo: azul con la red, ámbar en Rendimiento. Todo está
también en `~/.config/spatialhub/serve.conf`; el servicio toma los cambios sin reiniciarse.

### Idioma

La opción **Idioma**, abajo, cambia el idioma al momento: el panel, la pastilla, las tarjetas y el
rótulo de la bandeja. De fábrica va en inglés. El chino y el japonés usan el tipo Noto Sans CJK
(`noto-fonts-cjk` en Arch).

## Qué hace bueno el 3D

**Profundidad desde una sola imagen.** En los vídeos normales una red de profundidad mira cada
cuadro y dice a qué distancia está cada píxel; el visor desplaza la imagen para cada ojo según eso.
Los límites de cerca y lejos son los del programa de Samsung, así que nada pasa de lo que la lente
puede enseñar limpio.

![Un cuadro y su mapa de profundidad](img/es/depth-map.png)

**Los bordes en su sitio.** El mapa de la red es basto (518 puntos a lo ancho de un cuadro 4K) y
sus bordes caen a unos milímetros del contorno real. SpatialHub afina cada borde contra el color de
la imagen, píxel a píxel, para que el borde de cada objeto esté donde lo ves con los dos ojos.
Medido en cuadros reales: el borde queda a menos de 2 píxeles de la imagen en el 96 % de los bordes
(antes se iba 26 píxeles), sin fantasma del fondo al lado.

![Los bordes antes y después del afinado](img/es/depth-edges.png)

**La profundidad y la salida se recuerdan.** El vídeo normal y el dividido suavizado arrancan en
Profundidad 75 (el plano de la pantalla fijo en 0,75) y Salida 50; el dividido con su propio
relieve arranca neutro (50 y 0). Mueve cualquiera de los dos y ese valor queda recordado para ese
tipo de vídeo, cada uno por su lado.

**Lo que miras puede quedarse en la pantalla.** Con `profundidad_conv = auto` el plano de la
pantalla se pone en lo que estás mirando, como hace el Hub de Samsung, así que caras y sujetos
quedan nítidos y el fondo se abre detrás. En
verde, lo que queda en el plano de la pantalla (medido con la 1.07 en cuadros reales): sin
saliencia el plano caía en el espacio detrás de la nave (0,36); ahora es la nave (0,95). En el
globo pasa del fondo del cuadro al borde del globo (0,27 → 0,39).

![El plano de apoyo antes y ahora](img/es/subject-plane.png)

**Ver de qué está hecho el 3D.** `Ctrl+Mayús+9` cambia el 3D por una vista plana de la profundidad
que usa el visor, con los cantos afinados y los subtítulos apoyados: en gris la profundidad (blanco =
cerca), en naranja dónde pesa la saliencia (en Auto es la que elige el plano de la pantalla; el
naranja más vivo es lo que más pesó en ese cuadro) y en cian lo que cae en el plano de la pantalla, lo
que se queda quieto y nítido. Bajo la pastilla sale qué es cada color; otra vez el atajo y vuelve el
3D. Hace falta el conversor (un vídeo normal o uno dividido suavizado) y vale igual en Neural que en
Rendimiento. Abajo, el mismo cuadro de la nave: la saliencia cubre la nave y el plano de la pantalla
le recorre el casco.

![La vista de depuración de la profundidad de un cuadro](img/es/depth-debug.png)

En el escritorio KDE, pulsa `Ctrl+Mayús+9` en la pantalla activa. Un monitor 2D muestra la
profundidad de sus ventanas y del fondo aunque Full 3D esté abierto en otro monitor. La cara
de seguimiento aparece solo en la vista del escritorio de un monitor 3D. Pulsa de nuevo para cerrar el mapa.

Una línea separa la imagen (a la izquierda) del mapa (a la derecha): arrástrala con el ratón, o con
el stick izquierdo y A, o muévela con LT y RT. El lado del mapa deja ver la imagen, a la mitad de
fábrica: las ventanas se siguen leyendo y se ve si los cantos del mapa caen sobre los de la imagen.
En el escritorio no hay saliencia: en naranja va lo que queda por delante de la pantalla (una
ventana adelantada, o lo que sale de un vídeo) y en cian lo que queda en su plano.

Desde el hub, *Vista de depuración* en la pestaña 3D pone esa misma vista y deja el panel en una
columna a la izquierda, con *Divisor* y *Ver la imagen* (0 % deja el mapa solo). Al quitar la
casilla vuelve el menú entero. Si abres el hub con la vista puesta, sale en esa columna; si la
cierras por fuera (B en el mando, el atajo), el menú vuelve solo.

Cuando ShaderHub captura un juego o un vídeo, el atajo muestra la profundidad del visor en la
pantalla de la captura. Rendimiento la estima a partir de la altura, la nitidez, el color y la
posición con el mismo cálculo que el modo 3D. Se activa cuando un efecto o alguna de las dos
vistas de profundidad pide el mapa. Requiere una compilación con el conversor y funciona sin descargar un modelo.

**Los vídeos divididos demasiado hondos se domestican.** Algunos vídeos lado a lado separan lo
cercano varios centímetros, más de lo que la lente puede enseñar. El «vídeo dividido suavizado» usa
la imagen izquierda y el relieve del conversor, solo cuando hace falta.

**Los mandos del reproductor salen enteros.** En un vídeo dividido el reproductor pinta su barra
sobre las dos mitades. SpatialHub encuentra esas filas y enseña los mandos una vez, sobre el vídeo,
que sigue suave y atenuado detrás; cuando la barra se esconde, el corte se va con ella.

![La barra del reproductor sobre un vídeo dividido](img/es/player-bar.png)

**Juegos.** La pestaña Juegos lista tu biblioteca de Steam con carátulas; cada juego tiene su
interruptor 2D | 3D (con `modo = flat` en `~/.config/spatialhub/serve.conf`, las ventanas a pantalla completa y
los juegos sin el interruptor puesto se quedan en 2D, y los interruptores lo dicen). Arráncalo desde ahí y el juego
entra solo en 3D al ponerse a pantalla
completa. Los juegos tienen que ir en **ventana sin bordes** (borderless, también con gamescope):
a pantalla completa exclusiva el escritorio pone el juego encima del 3D. Si un juego en 3D tapa el
visor o se cierra en los 20 segundos de entrar en 3D, SpatialHub lo avisa con una tarjeta (la de que el juego
tapa el 3D se cierra sola con una cuenta atrás de 4 segundos en su botón). Un juego a pantalla completa
exclusiva también puede perderla cuando entra el 3D: SpatialHub le da 3 segundos para volver, y a las dos
entradas fallidas seguidas deja de intentarlo en esa ventana un minuto (luego cinco) y lo dice con una
tarjeta. Al pasar el
ratón por una carátula sale un engranaje arriba a la derecha: abre las
[integraciones](#integraciones-las-opciones-de-lanzamiento-de-steam) de ese juego.

![La pestaña Juegos](img/es/games.png)

![La tarjeta cuando un juego se cierra en 3D](img/es/card.png)

## Mantenerlo al día

El servicio mira este repositorio cada seis horas. Con una versión nueva sale una tarjeta en la
esquina con **Actualizar**, **Luego** y un pequeño «No avisar de actualizaciones»; en el panel, la tesela de la
**Versión** pone su flecha en ámbar y dice qué versión hay. Al
picarla se instala, o se vuelve a mirar si no hay nada nuevo. Actualizar baja, compila, instala (una ventana
pide tu clave), reinicia el servicio y reabre el vídeo o juego que estaba en 3D. La pestaña
**Ajustes** tiene además «Actualizar automáticamente» (apagado de fábrica) y **Desinstalar**.

![La pestaña Ajustes y la tarjeta de actualización](img/es/settings-program.png)

## Configuración

`~/.config/spatialhub/serve.conf` (desde la 1.87; antes `~/.config/odysseyvk`, que queda como enlace a la nueva para las versiones anteriores), una `clave = valor` por línea. Las que te pueden interesar:

| Clave | Qué hace |
|---|---|
| `idioma = en \| es \| fr \| de \| zh \| ja \| ru` | idioma de la interfaz (inglés de fábrica) |
| `modo = ask \| conv \| sbs` | preguntar con la tarjeta / siempre vídeo normal / siempre vídeo dividido |
| `auto = app:conv` | una aplicación que pasa directa al 3D («No volver a preguntar» escribe estas) |
| `pantalla = DP-4` | qué salida es el Odyssey |
| `rastreo = si` | seguir tus ojos con la cámara infrarroja del monitor (Ajustes → Seguimiento de la cabeza) |
| `relieve = 1,00` | fuerza del relieve del conversor (0,5 … 2) |
| `dividido_suavizado = si \| auto \| no` | suavizar los vídeos divididos: siempre / si hace falta / nunca |
| `lente = 5,42 0,289 0,226 1,52` | los números de fábrica de la lente de tu unidad (paso en subpíxeles, inclinación, altura en cm, índice de refracción); sin la línea, los de la unidad con que se hace el programa |
| `probar_3d = si` | probar el 3D de un monitor de la tabla que nadie ha confirmado (ver [Otros monitores 3D sin gafas](#otros-monitores-3d-sin-gafas)); sin la línea, es una pantalla normal |
| `edgesync = si \| no` | EdgeSync: las luces de debajo de la pantalla siguen la imagen / vuelven a como estaban (Ajustes → Monitor); sin la línea, no se tocan |
| `hdr_sin_mezcla = si` | con la pantalla en HDR, convierte los colores de cada ojo antes de la trama, para que nada los mezcle después (Ajustes → Monitor); apagado de fábrica. Solo en los monitores 3D a los que les pasa: el G90XF, y los que lo digan en la prueba (`hdr-ojos`) |
| `foco_al_video = no` | al empezar un vídeo el teclado se queda con el visor en vez de ir al vídeo; de fábrica se le da al vídeo |
| `crosstalk_base = 0,013` | cuánta imagen del otro ojo se resta (fantasma) |
| `filtro = 10` | pendiente del filtro de la trama entre las dos vistas: el paso de una a otra ocupa 1/pendiente del ciclo (el 10 de Samsung es casi un escalón; lo escribe «Suavizar entre las vistas» del panel) |
| `profundidad_conv = 75` / `salida_conv = 50` | Profundidad y Salida con que arranca el vídeo normal (`_suave` el dividido suavizado, `_sbs` el dividido); se escriben al mover los deslizadores; `profundidad_conv = auto` = plano automático |
| `hz = 120` | frecuencia del panel en 3D; sin la línea, la que ya tiene el monitor en el escritorio, sin cambiar de modo (hasta la 3.2.18, 120 de fábrica) |
| `vrr_en_3d = si` | dejar la frecuencia variable (VRR) durante el 3D; de fábrica se apaga mientras dura el 3D (con ella puesta, los juegos por debajo del refresco daban tirones) |
| `atajo_3d = Ctrl+Shift+1` | un atajo (los escribe el panel; `no` = sin tecla): `atajo_profundidad_menos`, `atajo_profundidad_mas`, `atajo_salida_menos`, `atajo_salida_mas`, `atajo_pastilla_menos`, `atajo_pastilla_mas`, `atajo_pastilla` |
| `barra_tareas = no` / `bandeja = no` | quitar SpatialHub de la barra de tareas / de la bandeja |
| `desenfoque = no` \| `siempre` | `no`: sin desenfocar lo que hay detrás del panel de ajustes; `siempre`: también sobre un juego o sobre el 3D (de fábrica solo en el escritorio, porque sobre un juego le quita cuadros). Lo hace el compositor, si tiene `ext-background-effect-v1` (el KWin de Plasma 6.8 lo trae) |
| `animaciones = no` | la interfaz sin animaciones: nada de transiciones ni de carátulas que se inclinan hacia el ratón (Ajustes → Programa → «Animaciones de la interfaz») |
| `actualizaciones = no` / `actualizar_auto = si` | sin tarjeta de actualización / instalar solo |
| `actualizaciones_cada = 6` | horas entre miradas a este repositorio |

Lo demás (calibración del paso de la lente, seguimiento de cabeza, variables de taller) está en
las guías.

## Relieve: Auto y Manual

En el vídeo normal con la red la pastilla se vuelve azul claro: junto al interruptor, un botón con un
chip dice **Auto** o **Manual** y abre su menú.

- **Auto**: en cada escena un mapa de saliencia busca lo que llama la atención (una cara, un objeto) y
  lo deja en el plano de la pantalla. El alcance del relieve sigue la distancia de tus ojos (0,3° de
  paralaje entre los ojos, nunca menos que los topes de fábrica: esos hasta 75 cm, 1,33 veces ellos a 1 m), y la salida se calcula
  para el mayor relieve que cabe sin aplastar la imagen contra esos topes (medido: un 0,9 % del cuadro
  en los topes en vez del 61 % con una salida fija).
- **Manual**: Profundidad y Salida a mano, con el mismo alcance automático.

Los subtítulos y los rótulos se quedan en el plano de la pantalla, cada renglón de una pieza. Solo
cuentan los renglones de texto: las bandas de arriba y de abajo, donde van los subtítulos y los
cintillos, y en medio del cuadro solo un renglón de verdad, así que una cara, el estampado de una
camiseta o una ciudad llena de letreros conservan su profundidad. En los juegos (ventanas de Steam o
gamescope) las bandas solo toman renglones largos de subtítulo, y un personaje en tercera persona en
la parte de abajo no se aplana. En los
cantos, el escalón de profundidad sigue el color de la imagen, y lo que un objeto destapa al correrse
se rellena con el fondo de al lado.

## Modo rendimiento

Profundidad sin la red (`exp_sin_red = si`, el interruptor **Neural | Rendimiento** de la pastilla, en
marcha), sacada de la propia imagen en el procesador (~9 ms por mapa, sin CUDA y sin el ~1,1 GB que
ocupa la red en la tarjeta). Es más basta que la de la red, pero más estable. La pastilla se vuelve
ámbar y lleva un botón con un rayo: su menú desplegable tiene tres preajustes medidos (**Suave · Medio ·
Intenso**) y cuatro deslizadores finos (mezcla, fuerza, alcance y paralaje de la cabeza), que se
aplican al momento; al pasar el ratón por cada uno se ve qué cambia. En este modo la frecuencia
variable queda como la tenga el escritorio.

## Profundidad exacta en los juegos con DLSS

> **Profundidad nativa (desde la 1.18).** Lo de fábrica es ya la profundidad nativa: la capa copia el búfer de
> profundidad del propio juego (el que más se dibuja en cada cuadro), sin pasar por DLSS. Vale con cualquier escalador
> y cualquier tarjeta, también con Neural Forge, y copiarla no le quita al juego cuadros que se puedan medir. La que el
> juego le da a DLSS (lo que se describe abajo) queda de reserva para cuando la nativa no encuentra su búfer.
> `ODYSSEYVK_PROF_USO=1` en el juego vuelve al orden de antes (la de DLSS primero), `2` deja solo la nativa y `0` solo
> la de DLSS. En el panel se llama «Profundidad nativa».

En los juegos que usan DLSS, SpatialHub puede usar la profundidad del propio juego en vez de adivinarla
con la red: la que el juego le da a DLSS en cada cuadro, exacta y quieta, a la resolución de render
del juego (en Cyberpunk 2077, 1920×1080). Hace falta una tarjeta NVIDIA, DLSS puesto en el juego
(cualquier modo) y `ODYSSEYVK=1` en las opciones de lanzamiento de Steam del juego. Se pone para todos los juegos
con la casilla del pie de la pestaña Juegos del panel (al pasar el ratón recuerda para qué es), o para uno con el
engranaje de su carátula (Integraciones); los juegos a los que se les quitó uno a uno la siguen sin llevar y SpatialHub la escribe en
Steam (con Steam cerrado; con Steam abierto, en cuanto se cierra); o se añade a mano:

```
ODYSSEYVK=1 %command%
```

Con eso se carga la pequeña capa de Vulkan de SpatialHub solo en ese juego (la deja puesta
`install.sh`). La capa encuentra la profundidad que recibe DLSS y, mientras el 3D está puesto, la
tarjeta del juego la escribe directamente en una memoria compartida para el visor; sin el 3D no copia
nada. Cuando el visor está sobre ese juego la usa en vez de la red (su registro dice `[red] la
profundidad del juego`); si la capa no está o la profundidad deja de llegar, vuelve a la red solo.
Medido en Cyberpunk: la de la capa es bit a bit la que recibe DLSS (comparada con el volcado de Neural
Forge del mismo cuadro). Ctrl+Mayús+9 la enseña.

![La profundidad que adivina la red y la del propio juego](img/es/depth-dlss.png)

La capa encuentra también la imagen donde el juego dibuja su HUD (en Cyberpunk, una capa 4K que se
limpia a transparente en cada cuadro) y le pasa su alfa al visor: el minimapa, la munición, los textos
de misión y los menús se quedan planos en la pantalla en vez de tomar la profundidad de lo que tienen
detrás. Si un juego dibuja su HUD de otra forma, no cambia nada. Cuando la pastilla se oculta, un cuadro
pequeño en la esquina de arriba a la derecha dice los FPS del juego (los cuadros que presenta) y los de la capa (las
profundidades que manda; con la generación de cuadros de DLSS, los del juego son el doble). La flechita de la
tesela *Cuadrito de FPS* elige qué más enseña, como MangoHud: cada tarjeta en su fila (el uso y, si se marcan, su
temperatura, su memoria y su consumo), el uso y la temperatura del procesador, la memoria del sistema y el tiempo por
cuadro del juego (con él marcado y sin DLSS, «Reales», «Generados» y «En pantalla»). En Ajustes → Juegos con DLSS se apaga cada
una de las tres cosas: la profundidad de DLSS, el HUD plano y el cuadro de FPS. Ajustes →
Fluidez → *Tope de FPS de la capa* limita cuántas profundidades y máscaras del HUD copia la capa por segundo
dentro del juego (el visor hace 6 mapas de profundidad por segundo de fábrica): el juego gasta menos en
copias que nadie usa. Se aplica al momento, como media exacta.

### Juegos con anticheat

En un juego con anticheat la capa **no entra**. Lee el búfer de profundidad dentro del proceso del juego, que es
justo lo que hace una trampa de ver a través de las paredes, y a un anticheat le da igual para qué se use. Así que:

- Integraciones le quita `ODYSSEYVK=1` a la línea de Steam de ese juego (y `ODYSSEYVK_CONTAR_MAKO=1`, que sale de
  ella), esté como esté la casilla de todos los juegos o la suya. En su página sale el aviso con el anticheat que se
  le vio y la casilla queda en gris. Lo que tenías puesto se guarda, por si el juego lo pierde.
- Si aun así se carga (una línea escrita a mano, la variable puesta para todo el escritorio, un lanzador que no es
  Steam), la capa se queda **inerte**: no engancha ninguna llamada del juego, no le pide extensiones al dispositivo
  y no abre memoria compartida. Lo dice en su registro (`[anticheat]`).
- La profundidad del 3D y de los efectos sale entonces de la red, sobre la imagen que el visor captura de la
  pantalla: todo fuera del juego. SpatialHub no esconde nada de ningún anticheat; no deja nada suyo dentro.

Cómo se sabe, sin internet: EasyAntiCheat, BattlEye, EA AntiCheat, GameGuard, XIGNCODE3, PunkBuster y otros dejan su
carpeta o su lanzador en la del juego; VAC no deja archivos y se lee de la caché de Steam (`appcache/appinfo.vdf`,
la categoría «Valve Anti-Cheat» de la tienda). `spatialhub integrations list` lo dice juego por juego.

Las demás capas de Integraciones (MangoHud, MAKO, vkBasalt…) son de otros programas y sí entran en el juego si las
enciendes: eso lo decides tú. Un juego que solo usa el anticheat en su modo en línea cuenta igual: no se puede saber
desde fuera en qué modo se abrió.

## Integraciones: las opciones de lanzamiento de Steam

La pestaña **Integraciones** del panel arma las opciones de lanzamiento de Steam de cada
juego por piezas, en vez de escribirlas: las capas (`ODYSSEYVK`, `MANGOHUD`, `ENABLE_VKDAEDALUS`,
`NEURAL_FORGE_ENABLE`, `ENABLE_VKBASALT`), `vkdaedalus-run` y cuatro listas tuyas (desde la 1.86): parámetros, comandos delante del juego, opciones
detrás y opciones de gamescope, cada una con su casilla, su aspa y un campo para añadir (se pueden escribir varias a la vez); *Detectar* ofrece las de otros programas y las de tus líneas. Si cambias una línea desde Steam, lo que añadiste sale arriba de la pestaña (desde la 1.90), para ponerlo en tu lista o dejar de ofrecerlo. Las listas van en
`~/.config/spatialhub/integraciones-propias`, `-comandos`, `-opciones` y `-gamescope`. En *Resolución*, plegada, va todo lo del tamaño: la del juego y la final por abreviatura (la final, solo con más de una pantalla a elegir), estirar o con barras si no cuadran, y el reescalado: se elige con qué («Reescalar con»: nada; *Gamescope nativo*, que abre el juego en gamescope a la resolución del monitor al que va, sin reescalar y con la línea sin `-w -h -W -H` —`spatialhub game` se la da al arrancar—; gamescope con FSR o NIS, que enciende gamescope, o MAKO, que lo hace dentro del juego sin gamescope y va en el perfil de MAKO de ese juego: método MAKO o LS1 —en gris sin Lossless Scaling— y nitidez; el factor sale de las resoluciones) y solo salen los ajustes del elegido; la sección de gamescope queda plegada mientras no se use. Dentro de gamescope los juegos van con `DISABLE_GAMESCOPE_WSI=1` (sin ella gamescope se cae con MAKO y con algunos programas; `ENABLE_GAMESCOPE_WSI=1` en tus parámetros la quita). Y el HDR: un botón que enciende el que toque —el de gamescope (`--hdr-enabled`, con su capa WSI y `__NV_DISABLE_EXPLICIT_SYNC=1` en el juego en vez de `DISABLE_GAMESCOPE_WSI=1`; vale con cualquier filtro y con MAKO) si el juego va dentro de gamescope, y el del juego (`PROTON_ENABLE_HDR=1 DXVK_HDR=1`, y fuera de gamescope `PROTON_ENABLE_WAYLAND=1`: por X11 no hay HDR)— y los dos sueltos debajo. Hace falta que la pantalla donde se abre el juego tenga el HDR encendido en el sistema; y por Wayland la ventana del juego no se llama `steam_app_N`, así que el 3D no lo reconoce como juego de Steam. Lo que se
pone en la pestaña vale para todos los juegos instalados; el engranaje de una carátula (pestaña Juegos) abre
lo propio de ese juego, marcado con un punto. Con Neural Forge puesto, el `NEURAL_FORGE_TARGET_EXE` del juego
se toma del propio Neural Forge (si el juego no está en su lista, lo dice: se añade en su pestaña Setup). Con
una segunda tarjeta NVIDIA, *Neural Forge procesa en* (en *Tarjeta gráfica*) elige dónde va su modelo, por juego
o para todos: **Automática**, lo que tiene un juego si no se eligió nada (`NEURAL_FORGE_OFFLOAD_GPU` con los
números PCI y la dirección de esa tarjeta, y la prueba del propio Neural Forge encendida: prueba el modelo en
las dos tarjetas y lo deja en la más rápida hasta cerrar el juego); la **tarjeta del juego** (no se manda
nada); la segunda tarjeta con **ida y vuelta** (la misma variable y `NEURAL_FORGE_OFFLOAD_TRIAL=off`, para que el
modelo se quede allí: antes o después de DLSS solo vuelve su retoque, que se aplica un cuadro tarde, y en el
fotograma terminado el cuadro entero va y vuelve y se muestra un cuadro más tarde); o que la segunda tarjeta **lo
muestre ella** (el ajuste `second_gpu_present` de Neural Forge, enviado por su línea de órdenes: un solo cruce y
nada vuelve, con *Dónde actúa* en *Fotograma terminado* y solo en la tarjeta donde el escritorio dibuja la
ventana del juego; en otro caso Neural Forge sigue con ida y vuelta). La fila de debajo dice qué pasará con el
sitio elegido en Efectos › Renderizado neuronal. Lo que el Neural Forge instalado no sabe hacer sale en gris: la
prueba y el modo en que la segunda tarjeta muestra el cuadro llegan con su 4.7.0, y sin la prueba Automática
deja el modelo en la tarjeta del juego. Un `nf_offload = 0` o `1` guardado significa lo de siempre. Con dos
tarjetas dedicadas, *Tarjeta del
juego* manda el juego a una (`DXVK_FILTER_DEVICE_NAME`, `VKD3D_FILTER_DEVICE_NAME`, `MESA_VK_DEVICE_SELECT`);
si no es la del monitor 3D, dice por qué enlace cruza cada cuadro. El 3D va siempre en la tarjeta del monitor 3D.

Desde la 3.2.34, un juego dibujado en una tarjeta distinta de la que compone el escritorio le entrega sus cuadros
directamente al visor mientras este lo muestra, en lugar de pasar por su ventana: entre tarjetas la ventana se copia
píxel a píxel (medido: 9 cuadros por segundo a 3840x2160 y la imagen cortada en franjas). Vale igual para ventanas
X11 (Xwayland) y Wayland; la ventana se queda con su primer cuadro. No se usa dentro de gamescope, ni con un generador
de cuadros dentro del juego, ni con HDR: ahí sigue por la ventana como antes. `SPATIALHUB_DIRECT_FRAMES=0` en la línea
del juego lo apaga.

Esos cuadros los entrega la capa de SpatialHub desde dentro del juego. Desde la 4.0, si la capa está apagada en ese
juego, entra solo para eso: lleva los cuadros al visor y no hace nada más (ni profundidad, ni renderizado neuronal, ni
límite de FPS). En un juego con anticheat la capa no entra y el juego sigue por su ventana; el registro del lanzador
lo dice en su línea `[launch]`.

![Las integraciones de un juego](img/es/integrations.png)

SpatialHub escribe la línea entera en la configuración de Steam. Steam solo la lee al arrancar y la
reescribe al salir, así que con Steam abierto el cambio espera y el servicio lo escribe en cuanto Steam se
cierra, después de guardar una copia de su fichero en `~/.local/state/odysseyvk/steam/`. Las líneas que tus
juegos ya tienen se leen antes, y también lo que se cambie luego en Steam o desde Neural Forge: pasa a ser
lo propio de ese juego, así que nada se pierde. Una línea que no se puede poner por piezas (con `;`,
tuberías o redirecciones) se deja como está. Más detalle en la [guía](GUIDE.md#integrations-steam-launch-options-since-115) (en inglés).

## Los juegos y el cursor

Cuando un juego entra al 3D, la pastilla se ve unos segundos, para que
se lean los atajos, y se oculta sola. Si la traes con `Ctrl+Shift+F1`, le quita el cursor al juego
(el juego deja de ser la ventana activa y suelta el cursor encerrado); al ocultarla otra vez, o con
un clic en cualquier parte del juego, se lo devuelve. El panel de ajustes hace lo mismo mientras está
abierto sobre un juego: un clic fuera de él lo cierra y devuelve el control, salvo que lo fijes con el
pin a la izquierda de su nombre: fijado, se queda encima y un clic en el juego solo le devuelve el
ratón y el teclado.

## Pantallas lado a lado y solicitudes de soporte

Si el menú de tu monitor, televisor, proyector o visor ofrece SBS, puedes probar las
[cartas de pantalla y el estudio de Depth3D](research/sbs/README.md) sin abrir un juego.
Algunas pantallas aceptan SBS aunque SpatialHub las clasifique como normales.
Usa la [plantilla manual para solicitar soporte](research/sbs/MONITOR-REQUEST.md)
si falta el botón, aparece otra pantalla o prefieres compartir solo los datos que escribas.
Los pasos de lente y cámara que siguen son específicos de la prueba de SpatialLabs.

## Otros monitores 3D sin gafas

El Odyssey 3D es con el que se hizo y se prueba esto. El Acer SpatialLabs 27 lleva la misma plataforma (Simulated Reality) y el programa lo
reconoce, pero **nadie lo ha probado todavía**: es candidato y se trata como una pantalla normal hasta que pides probar su 3D. Si tienes uno:

1. `spatialhub displays`. Debajo de tu monitor tiene que decir *Acer SpatialLabs 27 (ACR000n), its 3D can be tried*. Si no lo dice, o dice que el
   tamaño del píxel no cuadra, manda solo el informe del paso 2.
2. En `spatialhub settings`, elige el monitor y pulsa **Portar el 3D de este monitor** junto al botón de informar de un error.
   Comprueba el nombre y el conector. **Al abrir el borrador ya compartes datos con GitHub**, que pueden incluir
   el número de serie de la pantalla y otros dispositivos USB. Usa la [plantilla manual](research/sbs/MONITOR-REQUEST.md)
   para elegir qué compartes. Si prefieres el informe automático, confirma en los siguientes 12 segundos y revísalo antes de publicarlo.
3. `spatialhub ctl lens info` pregunta a la placa de la lente quién es. No cambia nada en el monitor. Añade lo que diga al informe, sin los renglones
   `ChipID` y `SEChipID`, que son de tu unidad.
4. Desde aquí es una prueba, por tu cuenta. Ajustes → Programa → **Probar el 3D de este monitor (sin confirmar)**, o `probar_3d = si` en
   `serve.conf`. Después `spatialhub ctl lens auth`, `spatialhub ctl lens on` (el texto debería verse doble o con rayas verticales) y
   `spatialhub ctl lens off`. Di qué contestó cada una.
5. `spatialhub ctl camera` da los modos de la cámara: lo que importa es si hay uno el doble de ancho que de alto (1280x480).
6. `spatialhub ctl calib --out ~/.config/spatialhub/calib` lee la calibración de la cámara de tu unidad. No publiques esos ficheros; di solo si los
   entendió.
7. `spatialhub test`, y con un ojo cerrado pulsa `b`: el patrón de un solo ojo. Los números de la lente son los de otro monitor, así que se esperan
   bandas; cuántas son y hacia dónde se inclinan es lo que hace falta para sacar los tuyos.

Si algo se ve mal, quita el interruptor o `spatialhub ctl lens off`; apagar y encender el monitor deja la lente como estaba. Una placa con el
identificador USB `04d8:eb50` no se usa: es genérico y no se le manda ninguna orden.

## Documentación

- [docs/GUIA.md](GUIA.md) — el manual completo en español, con las medidas detrás de cada decisión ([en inglés](MANUAL.md)).
- [docs/GUIDE.md](GUIDE.md) — la guía corta en inglés: cada orden, cada tecla, problemas.
- [CAMBIOS.md](../CAMBIOS.md) — qué cambió en cada versión.

## El equipo con que se hizo

Samsung Odyssey 3D G90XF, KDE Plasma 6 en Wayland, NVIDIA RTX 4090 y RTX 5080 (CachyOS). Las constantes del
modelo de la lente vienen de un G90XF; el paso fino de tu unidad se ajusta con `rampa_x` /
`rampa_y` (mira la guía). El cable USB-B del monitor tiene que estar conectado: la lente, el scaler
y la cámara van por él.

## Créditos

Hecho sobre el trabajo de [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) (macOS) y
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player) (modelo de la lente), con
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2) para la profundidad y
[YuNet](https://github.com/opencv/opencv_zoo) para detectar caras. Consulta las [licencias y avisos](../LICENSES/README).

El modo de nitidez en movimiento es el [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator)
de Mark Rejhon (@BlurBusters) y Timothy Lottes (MIT), tal como lo adapta [ShaderBeam](https://github.com/mausimus/ShaderBeam)
de mausimus (MIT).

El panel sigue el estilo de [vkDaedalus](https://github.com/Daaboulex/vkDaedalus), para que los dos se sientan
iguales en un juego, y usa su letra, [Barlow](https://github.com/jpt/barlow) (SIL Open Font License 1.1, ver
`assets/fuentes/OFL-Barlow.txt`), metida en el programa.

Las capturas se hacen con `python3 tools/capturas-readme.py`.

## ShaderBeam en el escritorio Linux

En KDE Wayland, el servicio puede atenuar cada salida SDR con refresco fijo mientras muestra el escritorio 2D. KWin compone un único píxel negro translúcido sobre cada pantalla. Esta capa aproxima la ganancia del modo automático y deja el color del escritorio bajo la gestión del compositor. El servicio no lee ni reenvía los píxeles del escritorio. La región de entrada está vacía.

Las pantallas digitales compatibles usan el automático por defecto. En CRT hace falta activarlo expresamente. El servicio omite la capa si la salida tiene HDR activo, si desconoce el estado HDR o si el refresco es variable o desconocido. También la retira sobre aplicaciones a pantalla completa y al iniciar el visor en esa salida. En Full 3D, el visor aplica ShaderBeam al refresco de su propio monitor. El barrido manual, BFI y la vista de depuración requieren el visor. La ruta 2D requiere KWin con layer-shell y viewporter.

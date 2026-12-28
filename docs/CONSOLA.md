# Escritorio y Consola en SpatialHub

[English](CONSOLE.md) · [Volver al proyecto](../README.es.md) · Versión 4.0

**Consola es una interfaz de pantalla completa sobre tu sesión de KDE Plasma en Wayland.** Puedes dejar abiertas
tus aplicaciones, elegir un juego con el mando y volver al escritorio. Plasma y KWin siguen funcionando. Cambiar
de interfaz no inicia otra sesión gráfica ni modifica la distribución de las pantallas o la selección de GPU.

## Entrar y salir

1. En el escritorio, abre **SpatialHub** y selecciona **Consola** en la barra superior. Si hay poco espacio,
   el botón puede mostrar solo el icono del mando. También puedes elegir **Consola** desde Inicio con el mando.
2. En **Inicio**, selecciona el último juego disponible o entra en **Juegos y tiendas**. En **Juegos**, elige una
   portada y confirma **Jugar**. Cancelar la confirmación te devuelve a la selección.
3. Para salir, elige **Volver al escritorio**, pulsa **B** o usa **Esc** en la pantalla principal.

También puedes entrar directamente desde una terminal.

```sh
spatialhub settings --console
```

Si el panel ya está abierto, usa el botón de la barra. Para abrir el panel de escritorio desde una terminal,
ejecuta `spatialhub-panel`. Durante un juego o vídeo activo, SpatialHub conserva los controles de esa sesión. Vuelve al
escritorio para abrir Consola.

## Qué encontrarás

| Pestaña | Qué puedes hacer |
| --- | --- |
| Inicio | Volver a abrir un juego reciente, entrar a Steam o usar los controles fijados. Sin juegos detectados, el mosaico principal abre Juegos y tiendas. |
| Juegos | Recorrer grupos de hasta cinco portadas y abrir la biblioteca completa. Un breve brillo recorre la portada al cambiar la selección si las animaciones están activas. |
| Imagen | Abrir efectos, pantalla y controles de imagen disponibles para tu equipo y el contenido activo. |
| Herramientas | Consultar integraciones y complementos, y usar las acciones disponibles de KDE. |
| Ajustes | Configurar el mando, la interfaz y las preferencias del programa. |

La cabecera identifica la pantalla y muestra la hora. La frecuencia de refresco y los FPS aparecen cuando hay
lecturas disponibles. La cifra de Hz corresponde al monitor. Los FPS indican la cadencia del contenido.

| Acción | Mando | Teclado |
| --- | --- | --- |
| Mover la selección | Cruceta o palanca izquierda | Flechas |
| Abrir o confirmar | A | Intro o espacio |
| Cancelar o volver al escritorio | B | Esc o retroceso |
| Cambiar de pestaña | LB y RB | Mayús + Tab y Tab |
| Cambiar de página en Juegos | LT y RT | Re Pág y Av Pág |
| Fijar o desfijar una acción compatible | X | X |
| Abrir Ajustes | Y | Y |

Si invertiste los botones de confirmación, sigue las indicaciones del pie de pantalla. Con ratón, haz clic en
una pestaña, un mosaico o los botones del pie. El escritorio y Consola comparten hasta tres acciones fijadas.
Al añadir una cuarta, sale la más antigua.

En la página Juegos del escritorio, mover la cruceta o el stick del mando abre Consola, igual que Elegir o Menú
en cualquier página. Después de usar el mando allí, mueve el ratón para volver a la biblioteca del escritorio. Si abriste
Consola con su botón, el ratón sigue sirviendo para sus controles hasta que uses un mando.

## Steam y las demás tiendas

**Steam Big Picture** abre la interfaz de Steam para mando. **Tienda de Steam** abre el catálogo y **Amigos de
Steam** abre la lista de contactos. Los accesos usan el cliente de Steam o el controlador del sistema para
enlaces `steam://`. Para comprar, elige el juego en Steam y termina allí el proceso. Steam se ocupa de la cuenta,
el carrito, la autorización y el pago.

En Linux, SpatialHub oculta el panel y libera los controles antes de abrir Steam o iniciar el juego. Si KWin reconoce
la ventana, SpatialHub puede volver a la selección anterior al cerrarla o al salir de Big Picture. Si cambias a otra
tarea, minimizas el juego o queda abierto un diálogo de pago, SpatialHub deja el foco donde está. Si KWin no
identifica la ventana a tiempo, puedes reabrir Consola manualmente.

Abre **Juegos y tiendas** para acceder a las mismas integraciones que en el escritorio. **Heroic, Lutris y Faugus** aportan los juegos instalados
que SpatialHub reconoce y conservan sus métodos de lanzamiento. Para **Epic Games, GOG y Amazon Games**, la sección de
tiendas mantiene el acceso en el navegador y la confirmación en el panel mediante Legendary, gogdl o Nile,
según corresponda. Cada integración depende de las herramientas instaladas y del soporte del título. Las
portadas de acceso rápido muestran juegos instalados y visibles. La biblioteca de una tienda puede incluir
otros títulos de tu cuenta.

## Imagen y dos GPU

**Weft viene incluido** y genera cuadros intermedios en juegos compatibles. Puedes guardar ajustes por juego y
combinar los efectos disponibles con la presentación elegida. El complemento de renderizado neuronal es
opcional. SpatialHub solo detecta Neural Forge si ya existe una instalación externa.

Si una GPU dibuja el juego y otra controla el monitor, comprueba la ruta en **Ajustes → Offload**. Al abrir
Consola se conservan esos ajustes. La transferencia efectiva de cuadros y profundidad depende del juego, de las
GPU y de la ruta de captura. No todos los juegos exponen profundidad nativa.

## Windows

El visor nativo de Windows y el proveedor VirtualHub siguen en pruebas. La versión 4.0 se distribuye para Linux. Consulta [Soporte de Windows](WINDOWS-SUPPORT.md) para usar Guesthouse desde Linux.

## Si falta algo

- **No aparece Consola.** Vuelve al escritorio, comprueba `spatialhub service status` y consulta
  `spatialhub environment` para conocer la integración disponible en tu sesión.
- **Falta un juego.** Abre Juegos y tiendas, verifica que esté instalado y visible, y revisa la sesión de su tienda.
- **No abre Steam.** Abre el cliente directamente y comprueba que la sesión esté iniciada y el sistema reconozca
  los enlaces de Steam.

[Guía de Linux](GUIA.md) · [Ajustes e integraciones](REFERENCIA.md) · [Funciones](FUNCIONES.md)

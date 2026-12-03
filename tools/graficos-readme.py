#!/usr/bin/env python3
"""The graphics of the short README (v1.18), in English (docs/img/readme) and in Spanish (docs/img/readme/es).

  python3 tools/graficos-readme.py            the drawings (SVG) and the interface captures
  python3 tools/graficos-readme.py dibujos    only the drawings

Rodolfo: «reescribe el git, hazlo simple, corto y con muchas explicaciones graficas de todo para resaltar sus ventajas».
The drawings are SVG written here (they look the same in GitHub's light and dark themes: they carry their background). The
figures are the measured ones, and they are in CAMBIOS.md: they are not changed here without measuring again. The
interface captures are painted with `spatialhub ctl hud` in a separate HOME, as in tools/capturas-readme.py. The two depth
photos (juego-y-profundidad.png and dlss-y-uso.png) are of real frames and are not remade here, nor is edges-motion.png (v1.48): one
eye's view (ODYSSEYVK_PRUEBA=1) of the edge bench's post, with the image 4 px ahead of the map, before 1.47 and with it."""
import os, subprocess, sys, tempfile
from xml.sax.saxutils import escape as esc

RAIZ = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BIN = os.path.join(RAIZ, "build", "spatialhub")
FONDO, TARJETA, FILO = "#0d1016", "#151a23", "#263042"
TINTA, TENUE = "#e8ebf0", "#9aa3b2"
AZUL, ROJO, AMBAR, VERDE, MORADO = "#66B8FF", "#F2666E", "#DEAA7C", "#7ED6A5", "#A85CF6"
LETRA = "'Segoe UI', system-ui, -apple-system, 'Helvetica Neue', Arial, sans-serif"

def svg(w, h, cuerpo):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" font-family="{LETRA}">\n'
            f'<rect width="{w}" height="{h}" rx="18" fill="{FONDO}"/>\n{cuerpo}</svg>\n')

def t(x, y, s, tam=16, color=TINTA, peso=400, ancla="start", op=1.0):
    opacidad = "" if op >= 1 else ' opacity="%s"' % op
    return (f'<text x="{x}" y="{y}" font-size="{tam}" fill="{color}" font-weight="{peso}" text-anchor="{ancla}"'
            f'{opacidad}>{esc(s)}</text>\n')

def caja(x, y, w, h, filo=FILO, relleno=TARJETA, r=12, grosor=1.5):
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{relleno}" stroke="{filo}" stroke-width="{grosor}"/>\n'

def flecha(x0, y, x1, color=TENUE):
    return (f'<line x1="{x0}" y1="{y}" x2="{x1 - 7}" y2="{y}" stroke="{color}" stroke-width="2"/>\n'
            f'<path d="M{x1 - 9},{y - 6} L{x1},{y} L{x1 - 9},{y + 6} Z" fill="{color}"/>\n')

TEXTO = {
 "en": {
  "lema1": "Glasses-free 3D on Linux", "lema1b": "for the Samsung Odyssey 3D",
  "lema2": "Shaders and frame generation", "lema2b": "on any display",
  "pie": "One program, two faces  ·  Vulkan  ·  Wayland  ·  open source",
  "como": "How the 3D is made",
  "p": [("Game or video", "anything fullscreen"), ("Depth", "how far each point is"), ("Two views", "one per eye"),
        ("Woven", "for the monitor's lens"), ("Your eyes", "the camera follows you")],
  "prof": "Where the depth comes from", "prof2": "time per depth map in the viewer · shorter is better",
  "f": [("The game's own depth", "NEW", "exact geometry · no model · any GPU"),
        ("A neural network", "", "guessed from the picture · needs a GPU"),
        ("The picture alone", "", "rough · CPU only · performance mode's fallback")],
  "coste": "Giving it costs the game nothing you can measure:", "coste2": "257.4 → 257.2 frames per second",
  "coste3": "Cyberpunk 2077, in game, RTX 4090 at 98 %",
  "caras": "Two faces",
  "s": ["On the Odyssey 3D", "Lens and eye tracking, switched on and off for you", "Games and 2D video turned into 3D",
        "Side-by-side and top-bottom video", "The picture shifts as you move your head", "OEM mode: 3D like Samsung's, in games only"],
  "oemfila": ("OEM mode, like Samsung's", "The purple pill: Samsung's rule over the game's own depth. It works in a similar way, in games only."),
  "oem": "OEM mode: 3D like Samsung's", "oem2": "in games only",
  "oemr": "The rule of Samsung's program, over the game's own depth",
  "oemr2": "the game's real geometry, as it is: almost all of it behind the screen",
  "oempantalla": "the screen", "oemsale": "comes out", "oemdetras": "behind the screen: 96 % of the scene", "oeminf": "infinity",
  "oema": "It follows what is on screen", "oemaf": [("Playing", 1.0, "×1"), ("Its interface open", 0.2, "×0.2"), ("Menus", 0.0, "flat")],
  "oemb": ("Similar to Samsung's, in games only", "It needs the depth a game draws. Videos have none:", "there, Auto and the network, as always."),
  "oemc": ("What it doesn't copy", "Samsung's own games draw two real views; here it is", "one picture and its depth. None of Samsung's code."),
  "oempie": "The purple pill next to Neural | Performance. The first time it warns you: an anticheat may notice it.",
  "corners": "The four corners of the lens", "corners2": "what one eye sees, before and now · illustration",
  "before": "Before", "now": "Now",
  "cb": ["Two corners right, two wrong:", "the picture followed your eyes only at the top"], "cn": ["The four corners right:", "it follows your eyes all over the screen"],
  "cbar": "Light that reaches the wrong eye, at the worst point of the screen", "cbar2": "by the lens's model · before: 1.62, with ramps tuned by eye",
  "hdr": "Red in the black, with the monitor in HDR", "hdr2": "one eye sees white, the other one has to see black",
  "hb": ["Two pictures", "Weave", "The desktop mixes"], "hn": ["Two pictures", "Each eye's colours", "Weave"],
  "hsub": [("white · black", "one per eye"), ("subpixels of both eyes", "side by side"), ("red, green and blue of a point", "are of different eyes")],
  "hsubn": [("white · black", "one per eye"), ("each eye on its own,", "before they share a point"), ("nothing mixes them", "afterwards")],
  "hsee": "the eye in black sees", "hzoom": "the subpixels, close up", "hleft": "of the eye in black", "hright": "of the eye in white",
  "hpie": "By the lens's model. Seen on a real panel: with the switch on, the red goes away (the panel's own faint crosstalk stays).",
  "h": ["On any other display", "ReShade effects over any game", "Frame generation", "Performance mode: no depth, no model",
        "Its own settings for every game"],
  "new": "1.82: the hub, to your measure", "new2": "SpatialHub and ShaderHub",
  "n": [("As wide as you like", "Drag its edges: the tabs", "adapt, and each monitor", "keeps its own width."),
        ("Your games first", "Favourites and recent on top,", "the rest by letter, and an", "eye that hides the others."),
        ("Now playing", "Leave it alone and the covers", "come forward. Inside a game,", "the one you are playing."),
        ("ShaderBeam by itself", "It beats with the frames that", "come out, and the monitor's Hz", "go with the video.")],
  "npie": "Also: frame generation from the right edge of the screen  ·  relief presets  ·  shortcuts you can leave without a key",
  "fit": "A panel that fits your screen", "fit2": "drag its edges",
  "fw": [("Narrow", "icons that open"), ("Normal", "each one with its name"), ("Wide", "and its settings in two columns")],
  "ft": ["3D", "Games", "Effects", "Settings"], "fo": ["Depth", "HUD", "Head", "FPS", "Version", "Language"],
  "fpie": "The options at the bottom are dragged to the order you like. What each thing has comes out with the mouse on it.",
  "rest": "Left alone, your games take over", "rest2": "until you move the mouse",
  "rl": "On the desktop", "rr": "Inside a game", "rnow": "Now playing", "rgame": "Your game",
  "wide": "Ultrawide: your games, always in sight", "wide2": "21:9 and 32:9", "wgames": "Games",
  "wcap": "Your library in one half, everything else in the other",
  "wrest": "Left alone, smaller covers and more of them", "wr": ["16:9 · 9 covers", "21:9 · 11 covers", "32:9 · 15 covers"],
  "w": [("Two things at once", "A cover's gear opens its", "settings right beside it."),
        ("Your half", "Left, right or a tab: each", "monitor remembers its own."),
        ("Games in its shape", "Resolutions as wide as", "your screen, not stretched."),
        ("The preview, whole", "It stays full screen: the", "menu takes a narrow column.")],
  "nuevo": "NEW", "videos": "Videos get the full treatment", "videos2": "on the 3D monitor and on any other display",
  "v": [("FSR 1", "Upscaling", "144p to 1440p, brought up to", "your screen. It measures the", "video by itself. On by default."),
        ("×4", "Frame generation", "A 24 fps film at up to 96,", "generated between frames", "inside the viewer."),
        ("CRT", "ShaderBeam", "The Blur Busters beam simulator", "for motion clarity, with a view", "that tells you if it is working."),
        ("FX", "ReShade effects", "Your effects on videos too,", "with their own profiles and", "a split preview you can drag.")],
 },
 "es": {
  "lema1": "3D sin gafas en Linux", "lema1b": "para el Samsung Odyssey 3D",
  "lema2": "Sombreadores y generación de cuadros", "lema2b": "en cualquier pantalla",
  "pie": "Un programa, dos caras  ·  Vulkan  ·  Wayland  ·  código abierto",
  "como": "Cómo se hace el 3D",
  "p": [("Juego o vídeo", "a pantalla completa"), ("Profundidad", "qué está cerca y qué lejos"),
        ("Dos vistas", "una por ojo"), ("Tramadas", "para la lente del monitor"), ("Tus ojos", "la cámara te sigue")],
  "prof": "De dónde sale la profundidad", "prof2": "tiempo por mapa de profundidad en el visor · cuanto más corto, mejor",
  "f": [("La profundidad del propio juego", "NUEVO", "geometría exacta · sin modelo · cualquier tarjeta"),
        ("Una red neuronal", "", "adivinada de la imagen · necesita una tarjeta"),
        ("La imagen sola", "", "aproximada · solo CPU · respaldo en rendimiento")],
  "coste": "Darla no le cuesta al juego nada que se pueda medir:", "coste2": "257,4 → 257,2 cuadros por segundo",
  "coste3": "Cyberpunk 2077, dentro de la partida, RTX 4090 al 98 %",
  "caras": "Dos caras",
  "s": ["En el Odyssey 3D", "Lente y seguimiento de ojos, sin tocar nada", "Juegos y vídeo 2D convertidos a 3D",
        "Vídeo lado a lado y arriba-abajo", "La imagen se mueve cuando mueves la cabeza", "Modo OEM: 3D como el de Samsung, solo en juegos"],
  "oemfila": ("Modo OEM, como el de Samsung", "La píldora morada: la regla de Samsung sobre la profundidad del juego. Opera de forma similar, solo en juegos."),
  "oem": "Modo OEM: 3D como el de Samsung", "oem2": "solo en juegos",
  "oemr": "La regla de Samsung, sobre la profundidad del juego",
  "oemr2": "la geometría de verdad del juego, tal cual: casi toda detrás de la pantalla",
  "oempantalla": "la pantalla", "oemsale": "sale", "oemdetras": "detrás de la pantalla: el 96 % de la escena", "oeminf": "infinito",
  "oema": "Sigue lo que hay en pantalla", "oemaf": [("Jugando", 1.0, "×1"), ("Su interfaz abierta", 0.2, "×0,2"), ("Menús", 0.0, "plano")],
  "oemb": ("Similar al de Samsung, solo en juegos", "Necesita la profundidad que dibuja un juego. Los", "vídeos no la tienen: ahí, Auto y la red, como siempre."),
  "oemc": ("Lo que no copia", "Samsung dibuja dos vistas de verdad en sus juegos;", "aquí es una imagen y su profundidad, sin su código."),
  "oempie": "La píldora morada junto a Neural | Rendimiento. La primera vez te avisa: un antitrampas puede notarlo.",
  "corners": "Las cuatro esquinas de la lente", "corners2": "lo que ve un ojo, antes y ahora · ilustración",
  "before": "Antes", "now": "Ahora",
  "cb": ["Dos esquinas bien y dos mal:", "la imagen seguía tus ojos solo arriba"], "cn": ["Las cuatro esquinas bien:", "sigue tus ojos en toda la pantalla"],
  "cbar": "Luz que llega al ojo equivocado, en el peor punto de la pantalla", "cbar2": "según el modelo de la lente · antes: 1.62, con las rampas ajustadas a ojo",
  "hdr": "Rojo en lo negro, con el monitor en HDR", "hdr2": "un ojo ve blanco y el otro tiene que ver negro",
  "hb": ["Dos imágenes", "Trama", "El escritorio mezcla"], "hn": ["Dos imágenes", "Colores de cada ojo", "Trama"],
  "hsub": [("blanca · negra", "una por ojo"), ("subpíxeles de los dos ojos", "uno al lado del otro"), ("el rojo, el verde y el azul de un", "punto son de ojos distintos")],
  "hsubn": [("blanca · negra", "una por ojo"), ("cada ojo por su lado,", "antes de compartir un punto"), ("nada los mezcla", "después")],
  "hsee": "el ojo en negro ve", "hzoom": "los subpíxeles, de cerca", "hleft": "del ojo en negro", "hright": "del ojo en blanco",
  "hpie": "Según el modelo de la lente. Visto en un panel de verdad: con el interruptor, el rojo se va (queda el fantasma tenue del panel).",
  "h": ["En cualquier otra pantalla", "Efectos de ReShade sobre cualquier juego", "Generación de cuadros",
        "Modo rendimiento: sin profundidad ni modelo", "Ajustes propios para cada juego"],
  "new": "1.82: el hub, a tu medida", "new2": "SpatialHub y ShaderHub",
  "n": [("Del ancho que quieras", "Arrastra sus bordes: las", "pestañas se adaptan y cada", "monitor guarda el suyo."),
        ("Tus juegos, primero", "Favoritos y recientes arriba,", "los demás por letra, y un ojo", "que esconde los que quieras."),
        ("Jugando ahora", "Déjalo quieto y las carátulas", "pasan al frente. En un juego,", "la del que estás jugando."),
        ("ShaderBeam, solo", "Late con los cuadros que", "salen, y los Hz del monitor", "van con el vídeo.")],
  "npie": "Además: la generación de cuadros desde el borde derecho  ·  preajustes del relieve  ·  atajos que se pueden quedar sin tecla",
  "fit": "Un panel a la medida de tu pantalla", "fit2": "arrastra sus bordes",
  "fw": [("Estrecho", "iconos que se abren"), ("Normal", "cada una con su nombre"), ("Ancho", "y sus ajustes en dos columnas")],
  "ft": ["3D", "Juegos", "Efectos", "Ajustes"], "fo": ["Profundidad", "HUD", "Cabeza", "FPS", "Versión", "Idioma"],
  "fpie": "Las opciones de abajo se arrastran al orden que quieras. Lo que tiene cada cosa sale al pasar el ratón.",
  "rest": "Sin tocar nada, tus juegos al frente", "rest2": "hasta que mueves el ratón",
  "rl": "En el escritorio", "rr": "Dentro de un juego", "rnow": "Jugando ahora", "rgame": "Tu juego",
  "wide": "Ultrawide: tus juegos, siempre a la vista", "wide2": "21:9 y 32:9", "wgames": "Juegos",
  "wcap": "Tu biblioteca en una mitad y todo lo demás en la otra",
  "wrest": "Sin tocar nada, carátulas más pequeñas y más de ellas", "wr": ["16:9 · 9 carátulas", "21:9 · 11 carátulas", "32:9 · 15 carátulas"],
  "w": [("Dos cosas a la vez", "El engranaje de una carátula", "abre sus ajustes ahí al lado."),
        ("Tu mitad", "Izquierda, derecha o pestaña:", "cada monitor recuerda la suya."),
        ("Juegos a su forma", "Resoluciones tan anchas como", "tu pantalla, sin estirar."),
        ("La vista previa, entera", "Sigue a pantalla completa: el", "menú va en una columna.")],
  "nuevo": "NUEVO", "videos": "Los vídeos, con todo", "videos2": "en el monitor 3D y en cualquier otra pantalla",
  "v": [("FSR 1", "Reescalado", "De 144p a 1440p, subidos a", "tu pantalla. Mide el vídeo", "solo. Encendido de fábrica."),
        ("×4", "Generación de cuadros", "Una película de 24 cuadros", "hasta a 96, generados entre", "cuadro y cuadro en el visor."),
        ("CRT", "ShaderBeam", "El simulador del haz de Blur", "Busters para la nitidez al moverse,", "con una vista que dice si funciona."),
        ("FX", "Efectos de ReShade", "Tus efectos también en los", "vídeos, con sus perfiles y una", "vista previa partida que se arrastra.")],
 },
}

def cabecera(L):
    c = ""
    c += t(60, 92, "SpatialHub", 52, AZUL, 700)
    c += t(62, 128, L["lema1"], 20, TINTA, 600) + t(62, 154, L["lema1b"], 17, TENUE)
    c += f'<line x1="480" y1="44" x2="480" y2="166" stroke="{FILO}" stroke-width="2"/>\n'
    c += t(520, 92, "ShaderHub", 52, ROJO, 700)
    c += t(522, 128, L["lema2"], 20, TINTA, 600) + t(522, 154, L["lema2b"], 17, TENUE)
    c += t(480, 206, L["pie"], 14, TENUE, 400, "middle")
    return svg(960, 232, c)

def icono(k, cx, cy, color):
    if k == 0:   # a play triangle
        return f'<path d="M{cx - 11},{cy - 15} L{cx + 15},{cy} L{cx - 11},{cy + 15} Z" fill="{color}"/>\n'
    if k == 1:   # from near (light) to far (dark)
        return "".join(f'<rect x="{cx - 24 + i * 12}" y="{cy - 14}" width="12" height="28" fill="{color}" opacity="{1.0 - i * 0.22:.2f}"/>\n' for i in range(4))
    if k == 2:   # two views, one shifted
        return (f'<rect x="{cx - 24}" y="{cy - 15}" width="34" height="24" rx="3" fill="none" stroke="{color}" stroke-width="2.5"/>\n'
                f'<rect x="{cx - 10}" y="{cy - 9}" width="34" height="24" rx="3" fill="{TARJETA}" stroke="{color}" stroke-width="2.5"/>\n')
    if k == 3:   # the weave: slanted stripes
        return "".join(f'<line x1="{cx - 22 + i * 9}" y1="{cy + 15}" x2="{cx - 13 + i * 9}" y2="{cy - 15}" stroke="{color}" stroke-width="3.5" opacity="{1.0 if i % 2 == 0 else 0.45}"/>\n' for i in range(5))
    # an eye
    return (f'<path d="M{cx - 25},{cy} Q{cx},{cy - 21} {cx + 25},{cy} Q{cx},{cy + 21} {cx - 25},{cy} Z" fill="none" stroke="{color}" stroke-width="2.5"/>\n'
            f'<circle cx="{cx}" cy="{cy}" r="7.5" fill="{color}"/>\n')

def como(L):
    c = t(40, 46, L["como"], 22, TINTA, 700)
    w, hueco, x0, y0 = 152, 30, 40, 72
    for i, (a, b) in enumerate(L["p"]):
        x = x0 + i * (w + hueco)
        col = [TENUE, VERDE, AZUL, AZUL, TINTA][i]
        c += caja(x, y0, w, 132)
        c += icono(i, x + w / 2, y0 + 40, col)
        c += t(x + w / 2, y0 + 88, a, 17, TINTA, 700, "middle")
        c += t(x + w / 2, y0 + 110, b, 11.5, TENUE, 400, "middle")
        if i < 4: c += flecha(x + w + 4, y0 + 66, x + w + hueco - 4)
    return svg(960, 236, c)

def profundidad(L):
    c = t(40, 46, L["prof"], 22, TINTA, 700) + t(40, 70, L["prof2"], 13.5, TENUE)
    datos = [(6.0, 8.0, VERDE, "6–8 ms"), (11.0, 13.0, AZUL, "11–13 ms"), (8.5, 14.0, AMBAR, "8.5–14 ms")]
    x0, ancho, tope = 40, 560, 15.0
    for i, ((nombre, marca, nota), (lo, hi, col, ms)) in enumerate(zip(L["f"], datos)):
        y = 104 + i * 74
        c += t(x0, y, nombre, 17, TINTA, 700)
        if marca:
            wn = 9.0 * len(nombre) + 16
            c += f'<rect x="{x0 + wn}" y="{y - 15}" width="{9 * len(marca) + 14}" height="20" rx="10" fill="{col}"/>\n'
            c += t(x0 + wn + (9 * len(marca) + 14) / 2, y - 1, marca, 11, FONDO, 700, "middle")
        c += f'<rect x="{x0}" y="{y + 12}" width="{ancho}" height="18" rx="9" fill="{TARJETA}"/>\n'
        c += f'<rect x="{x0}" y="{y + 12}" width="{ancho * hi / tope:.0f}" height="18" rx="9" fill="{col}" opacity="0.35"/>\n'
        c += f'<rect x="{x0}" y="{y + 12}" width="{ancho * lo / tope:.0f}" height="18" rx="9" fill="{col}"/>\n'
        c += t(x0 + ancho + 18, y + 27, ms.replace(".", ",") if L is TEXTO["es"] else ms, 17, col, 700)
        c += t(x0 + ancho + 18, y + 2, nota, 12, TENUE)
    y = 104 + 3 * 74 + 4
    c += caja(40, y - 22, 880, 62, VERDE, TARJETA, 12, 1.2)
    c += t(60, y + 4, L["coste"], 14.5, TINTA) + t(60, y + 27, L["coste3"], 12.5, TENUE)
    c += t(900, y + 16, L["coste2"], 19, VERDE, 700, "end")
    # (v1.49) the OEM mode, which goes over the first one (Rodolfo: «incluye en las imagenes padres el modo OEM / Samsung»)
    y += 56
    c += caja(40, y - 2, 880, 62, MORADO, TARJETA, 12, 1.6)
    c += pildora(58, y + 13, 62, 32) + t(138, y + 24, L["oemfila"][0], 15.5, TINTA, 700) + t(138, y + 46, L["oemfila"][1], 12.5, TENUE)
    return svg(960, 462, c)

def caras(L):
    c = t(40, 46, L["caras"], 22, TINTA, 700)
    for k, (nombre, col, filas) in enumerate((("SpatialHub", AZUL, L["s"]), ("ShaderHub", ROJO, L["h"]))):
        x = 40 + k * 450
        c += caja(x, 68, 430, 242, col, TARJETA, 14, 1.8)
        c += t(x + 24, 108, nombre, 26, col, 700) + t(x + 24, 132, filas[0], 14, TENUE)
        for i, f in enumerate(filas[1:]):
            y = 166 + i * 28
            c += f'<circle cx="{x + 30}" cy="{y - 5}" r="4" fill="{MORADO if k == 0 and i == 4 else col}"/>\n' + t(x + 46, y, f, 14.5, TINTA)
    return svg(960, 334, c)

def videos(L):
    """(v1.23) what is new for videos, so that it is seen: four cards with their large figure (Rodolfo: «actualiza el readme un
    poco solo con lo llamativo y que destaque mucho»). Without «Movie Mode»: «no me gusta lo del movie mode porque no me parece
    util aun»"""
    c = caja(40, 26, 76, 30, AMBAR, AMBAR, 8, 0) + t(78, 47, L["nuevo"], 15, FONDO, 800, "middle")
    c += t(132, 50, L["videos"], 28, TINTA, 800) + t(920, 50, L["videos2"], 14, TENUE, 400, "end")
    for k, ((cifra, titulo, l1, l2, l3), col) in enumerate(zip(L["v"], (AZUL, VERDE, AMBAR, ROJO))):
        x = 40 + k * 224
        c += caja(x, 78, 208, 212, col, TARJETA, 14, 2.2)
        c += f'<rect x="{x}" y="78" width="208" height="6" rx="3" fill="{col}"/>\n'
        c += t(x + 104, 150, cifra, 52, col, 800, "middle")
        c += t(x + 104, 184, titulo, 17, TINTA, 700, "middle")
        for i, l in enumerate((l1, l2, l3)):
            c += t(x + 104, 214 + i * 20, l, 12.5, TENUE, 400, "middle")
    return svg(960, 314, c)

def novedad(k, cx, cy, color):
    """the large drawing of each card of what is new"""
    if k == 0:   # the edges, both ways
        return (f'<rect x="{cx - 34}" y="{cy - 22}" width="68" height="44" rx="6" fill="none" stroke="{color}" stroke-width="4"/>\n'
                f'<path d="M{cx - 48},{cy - 11} L{cx - 60},{cy} L{cx - 48},{cy + 11} M{cx + 48},{cy - 11} L{cx + 60},{cy} L{cx + 48},{cy + 11}" fill="none" stroke="{color}" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"/>\n')
    if k == 1:   # a star
        import math
        pts = " ".join(f"{cx + (28 if i % 2 == 0 else 12) * math.sin(i * math.pi / 5):.1f},{cy + 2 - (28 if i % 2 == 0 else 12) * math.cos(i * math.pi / 5):.1f}" for i in range(10))
        return f'<polygon points="{pts}" fill="{color}"/>\n'
    if k == 2:   # a cover and what is being played
        return (f'<rect x="{cx - 48}" y="{cy - 26}" width="36" height="52" rx="5" fill="{color}"/>\n'
                f'<path d="M{cx - 36},{cy - 11} L{cx - 20},{cy} L{cx - 36},{cy + 11} Z" fill="{FONDO}"/>\n'
                f'<rect x="{cx}" y="{cy - 14}" width="30" height="6" rx="3" fill="{color}" opacity="0.55"/><rect x="{cx}" y="{cy}" width="52" height="11" rx="5.5" fill="{color}"/>\n')
    return t(cx, cy + 18, "CRT", 52, color, 800, "middle")

def novedades(L):
    """(v1.82) what is new, as the videos' ones were announced: four cards, only what is striking (Rodolfo: «anuncia en el readme a mi estilo lo
    importante»)"""
    c = caja(40, 26, 76, 30, AMBAR, AMBAR, 8, 0) + t(78, 47, L["nuevo"], 15, FONDO, 800, "middle")
    c += t(132, 50, L["new"], 28, TINTA, 800) + t(920, 50, L["new2"], 14, TENUE, 400, "end")
    for k, ((titulo, l1, l2, l3), col) in enumerate(zip(L["n"], (AZUL, AMBAR, VERDE, ROJO))):
        x = 40 + k * 224
        c += caja(x, 78, 208, 212, col, TARJETA, 14, 2.2)
        c += f'<rect x="{x}" y="78" width="208" height="6" rx="3" fill="{col}"/>\n'
        c += novedad(k, x + 104, 134, col)
        c += t(x + 104, 190, titulo, 17, TINTA, 700, "middle")
        for i, l in enumerate((l1, l2, l3)):
            c += t(x + 104, 220 + i * 20, l, 12.5, TENUE, 400, "middle")
    c += t(480, 318, L["npie"], 13, TENUE, 400, "middle")
    return svg(960, 340, c)

def medida(L):
    """(v1.82) the panel at three widths: what its tabs show, its two columns and the options that are dragged. A drawing, not a capture"""
    c = caja(40, 26, 76, 30, AZUL, AZUL, 8, 0) + t(78, 47, L["nuevo"], 15, FONDO, 800, "middle")
    c += t(132, 50, L["fit"], 28, TINTA, 800) + t(920, 50, L["fit2"], 18, AZUL, 800, "end")
    x = 40
    for k, w in enumerate((190, 286, 356)):
        y, h, inner = 78, 252, w - 24
        c += f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="14" fill="{TARJETA}" stroke="{FILO}" stroke-width="1.5"/>\n'
        n, chosen = 4, 1
        weights = [2.1 if k == 0 and i == chosen else 1.0 for i in range(n)]
        tx = x + 12
        for i in range(n):
            tw = (inner - 4 * (n - 1)) * weights[i] / sum(weights)
            on = i == chosen
            c += f'<rect x="{tx:.1f}" y="{y + 12}" width="{tw:.1f}" height="34" rx="6" fill="{"#1c2c4a" if on else "#1d2530"}"/>\n'
            if on: c += f'<rect x="{tx:.1f}" y="{y + 43}" width="{tw:.1f}" height="3" fill="{AZUL}"/>\n'
            mark = AZUL if on else TENUE
            if k == 0 and not on:
                c += f'<rect x="{tx + tw / 2 - 6:.1f}" y="{y + 23}" width="12" height="12" rx="3" fill="none" stroke="{mark}" stroke-width="2"/>\n'
            else:
                c += f'<rect x="{tx + 5:.1f}" y="{y + 23}" width="9" height="9" rx="3" fill="none" stroke="{mark}" stroke-width="2"/>\n'
                c += t(round(tx + 18, 1), y + 32, L["ft"][i], 9.6 if k == 1 else 11, TINTA, 700)
            tx += tw + 4
        cols = 2 if k == 2 else 1
        c += f'<rect x="{x + 12}" y="{y + 54}" width="{inner}" height="134" rx="8" fill="{FONDO}"/>\n'
        for col in range(cols):
            cx0, cw = x + 24 + col * (inner / 2), (inner - 24) if cols == 1 else inner / 2 - 22
            for r in range(5):
                c += f'<rect x="{cx0:.1f}" y="{y + 68 + r * 23}" width="{cw * (0.52, 0.40, 0.58, 0.34, 0.48)[r]:.1f}" height="7" rx="3.5" fill="{FILO}"/>\n'
                c += f'<rect x="{cx0 + cw - 24:.1f}" y="{y + 66 + r * 23}" width="24" height="11" rx="5.5" fill="{AZUL if (r + col) % 3 == 0 else FILO}"/>\n'
        m = 6
        ow = (inner - 3 * (m - 1)) / m
        for i in range(m):
            lift = k == 2 and i == 2
            ox, oy = x + 12 + i * (ow + 3), y + 200 - (9 if lift else 0)
            c += f'<rect x="{ox:.1f}" y="{oy}" width="{ow:.1f}" height="32" rx="6" fill="#1d2530" stroke="{AZUL if lift else "none"}" stroke-width="1.6"/>\n'
            if k == 2: c += t(round(ox + ow / 2, 1), oy + 20, L["fo"][i], 9 if len(L["fo"][i]) > 8 else 10.5, TINTA, 600, "middle")
            else: c += f'<rect x="{ox + ow / 2 - 8:.1f}" y="{oy + 13}" width="16" height="6" rx="3" fill="{TENUE}" opacity="0.7"/>\n'
        for ex in (x - 8, x + w + 5):   # the edges it is dragged by
            c += f'<rect x="{ex}" y="{y + 96}" width="3" height="50" rx="1.5" fill="{AZUL}"/>\n'
        c += t(x + w / 2, y + h + 26, L["fw"][k][0], 15, TINTA, 700, "middle") + t(x + w / 2, y + h + 45, L["fw"][k][1], 12.5, TENUE, 400, "middle")
        x += w + 24
    c += t(480, 408, L["fpie"], 13, TENUE, 400, "middle")
    return svg(960, 430, c)

def portada(cx, cy, h, tone, glow=0.0, skew=0.0, op=1.0):
    """a drawn cover, turned a little (`skew`, how much shorter its far side is)"""
    w = h * 2 / 3 * (1 - abs(skew) * 0.9)
    l, r = h / 2 * (1 - max(0.0, skew)), h / 2 * (1 + min(0.0, skew))
    pts = lambda g: f"{cx - w / 2 - g:.1f},{cy - l - g:.1f} {cx + w / 2 + g:.1f},{cy - r - g:.1f} {cx + w / 2 + g:.1f},{cy + r + g:.1f} {cx - w / 2 - g:.1f},{cy + l + g:.1f}"
    out = "".join(f'<polygon points="{pts(0)}" fill="none" stroke="{tone}" stroke-width="{g}" opacity="{glow * 0.09:.2f}" stroke-linejoin="round"/>\n' for g in (34, 26, 19, 13, 8) if glow > 0)
    out += f'<polygon points="{pts(0)}" fill="#10151d" stroke="{tone}" stroke-width="3" stroke-linejoin="round" opacity="{op}"/>\n'
    out += f'<circle cx="{cx}" cy="{cy - h * 0.14:.1f}" r="{w * 0.24:.1f}" fill="{tone}" opacity="{0.85 * op:.2f}"/><rect x="{cx - w * 0.30:.1f}" y="{cy + h * 0.20:.1f}" width="{w * 0.60:.1f}" height="{h * 0.055:.1f}" rx="3" fill="{tone}" opacity="{0.6 * op:.2f}"/>\n'
    return out

def reposo(L):
    """(v1.82) the panel at rest: the covers on the desktop and, inside a game, what is being played. The covers are drawn"""
    c = caja(40, 26, 76, 30, VERDE, VERDE, 8, 0) + t(78, 47, L["nuevo"], 15, FONDO, 800, "middle")
    c += t(132, 50, L["rest"], 28, TINTA, 800) + t(920, 50, L["rest2"], 14, TENUE, 400, "end")
    for k, (label, x) in enumerate(((L["rl"], 40), (L["rr"], 490))):
        c += f'<rect x="{x}" y="78" width="430" height="252" rx="14" fill="#080a10" stroke="{FILO}" stroke-width="1.5"/>\n'
        c += f'<ellipse cx="{x + (215, 104)[k]}" cy="306" rx="{(150, 84)[k]}" ry="11" fill="{(AZUL, VERDE)[k]}" opacity="0.22"/>\n'
        c += t(x + 215, 356, label, 15, TINTA, 700, "middle")
    for dx, h, tone, skew, op in ((-172, 112, MORADO, 0.12, 0.55), (172, 112, ROJO, -0.12, 0.55), (-100, 140, AMBAR, 0.09, 0.8), (100, 140, VERDE, -0.09, 0.8)):
        c += portada(255 + dx, 198, h, tone, 0.0, skew, op)
    c += portada(255, 194, 180, AZUL, 1.0)
    c += portada(594, 194, 190, VERDE, 1.0, -0.06)
    c += t(690, 178, L["rnow"], 16, VERDE, 600) + t(688, 214, L["rgame"], 32, TINTA, 800)
    return svg(960, 380, c)

def ancha(L):
    """(v1.89) the hub on a wide screen: Juegos in one half, its letters between the two, and the covers at rest for each shape of screen. How many
    there are and how tall is tools/prueba_attract.cpp's. Rodolfo: «anuncia las ventajas de ultrawide»"""
    import math
    tones = (AZUL, MORADO, VERDE, AMBAR, ROJO, "#4FD1C5")
    c = caja(40, 26, 76, 30, AZUL, AZUL, 8, 0) + t(78, 47, L["nuevo"], 15, FONDO, 800, "middle")
    c += t(132, 50, L["wide"], 28, TINTA, 800) + t(920, 50, L["wide2"], 18, AZUL, 800, "end")
    # the screen
    x, y, w, h = 40, 78, 880, 252
    c += f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="14" fill="#080a10" stroke="{FILO}" stroke-width="1.5"/>\n'
    hw, gap = 400, 40
    gx, rx0 = x + 20, x + 20 + hw + gap
    c += f'<rect x="{gx}" y="{y + 18}" width="{hw}" height="{h - 36}" rx="10" fill="{TARJETA}"/>\n' + t(gx + 18, y + 45, L["wgames"], 17, TINTA, 800)
    for r in range(2):
        for k in range(6):
            cw, ch = 50, 75
            cx, cy = gx + 18 + k * 63, y + 58 + r * 88
            tone = tones[(k * 2 + r * 3) % 6]
            over = r == 0 and k == 5
            if over:
                for g in (18, 12, 7): c += f'<rect x="{cx - 3}" y="{cy - 4}" width="{cw + 6}" height="{ch + 8}" rx="7" fill="none" stroke="{tone}" stroke-width="{g}" opacity="0.10"/>\n'
                cx, cy, cw, ch = cx - 3, cy - 4, cw + 6, ch + 8
            c += f'<rect x="{cx}" y="{cy}" width="{cw}" height="{ch}" rx="6" fill="#10151d" stroke="{tone}" stroke-width="{3 if over else 1.6}"/>\n'
            c += f'<circle cx="{cx + cw / 2}" cy="{cy + ch * 0.38:.1f}" r="{cw * 0.22:.1f}" fill="{tone}" opacity="0.85"/><rect x="{cx + cw * 0.2:.1f}" y="{cy + ch * 0.72:.1f}" width="{cw * 0.6:.1f}" height="4" rx="2" fill="{tone}" opacity="0.6"/>\n'
            if over:
                c += f'<circle cx="{cx + cw - 10}" cy="{cy + 11}" r="7" fill="{FONDO}" stroke="{TINTA}" stroke-width="2"/><circle cx="{cx + cw - 10}" cy="{cy + 11}" r="2" fill="{TINTA}"/>\n'
                gear = (cx + cw - 2, cy + 11)
    for k, s in enumerate("ABCDEFGHIJKLM"):   # the letters, between the two
        c += t(x + 20 + hw + gap / 2, y + 40 + k * 15.4, s, 11 if s != "E" else 16, AZUL if s == "E" else TENUE, 700, "middle")
    tabs = [L["ft"][0]] + L["ft"][2:]
    tw = (hw - 8) / 3
    for k, s in enumerate(tabs):
        on = k == 2
        c += f'<rect x="{rx0 + k * (tw + 4):.1f}" y="{y + 18}" width="{tw:.1f}" height="32" rx="6" fill="{"#1c2c4a" if on else "#1d2530"}"/>\n'
        if on: c += f'<rect x="{rx0 + k * (tw + 4):.1f}" y="{y + 47}" width="{tw:.1f}" height="3" fill="{AZUL}"/>\n'
        c += t(round(rx0 + k * (tw + 4) + tw / 2, 1), y + 39, s, 13, TINTA, 700, "middle")
    c += f'<rect x="{rx0}" y="{y + 58}" width="{hw}" height="136" rx="8" fill="{TARJETA}"/>\n'
    for col in range(2):
        for r in range(5):
            c += f'<rect x="{rx0 + 18 + col * 194}" y="{y + 74 + r * 24}" width="{(104, 78, 116, 66, 96)[(r + col) % 5]}" height="7" rx="3.5" fill="{FILO}"/>\n'
            c += f'<rect x="{rx0 + 162 + col * 194}" y="{y + 72 + r * 24}" width="26" height="11" rx="5.5" fill="{AZUL if (r + col) % 3 == 0 else FILO}"/>\n'
    ow = (hw - 15) / 6
    for k in range(6):
        c += f'<rect x="{rx0 + k * (ow + 3):.1f}" y="{y + 202}" width="{ow:.1f}" height="32" rx="6" fill="#1d2530"/><rect x="{rx0 + k * (ow + 3) + ow / 2 - 9:.1f}" y="{y + 215}" width="18" height="6" rx="3" fill="{TENUE}" opacity="0.7"/>\n'
    c += f'<path d="M{gear[0] + 8},{gear[1]} L{rx0 + 4},{gear[1]}" fill="none" stroke="{AZUL}" stroke-width="2.5" stroke-dasharray="5 5"/><path d="M{rx0 + 1},{gear[1] - 7} L{rx0 + 13},{gear[1]} L{rx0 + 1},{gear[1] + 7} Z" fill="{AZUL}"/>\n'
    c += t(480, 356, L["wcap"], 16, TINTA, 700, "middle")
    # at rest, for each shape: what attract.h does (the same arithmetic)
    sx = 40
    for k, (ratio, n) in enumerate(((16 / 9, 9), (3440 / 1440, 11), (32 / 9, 15))):
        sh = 108
        sw = sh * ratio
        c += f'<rect x="{sx:.1f}" y="382" width="{sw:.1f}" height="{sh}" rx="10" fill="#080a10" stroke="{FILO}" stroke-width="1.5"/>\n'
        wide, cov = max(0.0, min(1.0, (ratio - 16 / 9) / (16 / 9))), ""
        tall = (0.56 - 0.10 * wide) * sh
        step = 0.36 - 0.14 * wide
        R = (1.28 + 0.25 * wide) * tall * 2 / 3 / math.sin(step)
        for d in sorted(range(-(n // 2), n // 2 + 1), key=lambda v: -abs(v)):
            th = d * step
            rx, rz = R * math.sin(th), -(1.15 - 0.75 * min(1.0, 1.6 * wide)) * R * (1 - math.cos(th)) + (0.10 * sh if d == 0 else 0)
            near = 1.7 * sh / (1.7 * sh - rz)
            turned = min(1.33, abs(0.80 * th))
            skew = math.copysign(min(0.42, (1 - math.cos(turned)) / 0.9), -d) if d else 0.0
            cov += portada(round(sx + sw / 2 + rx * near, 1), 434, tall * near, tones[d % 6], 0.6 if d == 0 else 0.0, skew, 1.0 - 0.17 * min(4.0, abs(d)))
        c += cov + t(round(sx + sw / 2, 1), 514, L["wr"][k], 14, TINTA if k else TENUE, 700, "middle")
        sx += sw + (880 - 108 * (16 / 9 + 3440 / 1440 + 32 / 9)) / 2
    c += t(480, 544, L["wrest"], 16, TINTA, 700, "middle")
    for k, ((titulo, l1, l2), col) in enumerate(zip(L["w"], (AZUL, VERDE, AMBAR, MORADO))):
        bx = 40 + k * 224
        c += caja(bx, 566, 208, 96, col, TARJETA, 14, 2.2)
        c += t(bx + 104, 598, titulo, 16, col, 700, "middle") + t(bx + 104, 624, l1, 12.5, TENUE, 400, "middle") + t(bx + 104, 643, l2, 12.5, TENUE, 400, "middle")
    return svg(960, 686, c)

def pildora(x, y, w, h):
    return (f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{h / 4}" fill="{MORADO}"/>\n'
            + t(x + w / 2, y + h / 2 + 5, "OEM", 14, "#ffffff", 800, "middle"))

def oem(L):
    """(v1.49) the OEM mode (src/oem.h): what it does like Samsung's program, that it is for games only and what it does not copy.
    Rodolfo: «incluye en las imagenes padres el modo OEM / Samsung explicando que opera de forma similar pero se limita a los
    juegos». The scene is seen from the side: the eye, the screen, what comes out and what stays behind"""
    c = caja(40, 26, 76, 30, MORADO, MORADO, 8, 0) + t(78, 47, L["nuevo"], 15, "#ffffff", 800, "middle")
    c += t(132, 50, L["oem"], 28, TINTA, 800) + t(920, 50, L["oem2"], 18, MORADO, 800, "end")
    c += caja(40, 78, 540, 300, MORADO, TARJETA, 14, 2.2) + f'<rect x="40" y="78" width="540" height="6" rx="3" fill="{MORADO}"/>\n'
    c += t(62, 116, L["oemr"], 16.5, TINTA, 700) + t(62, 138, L["oemr2"], 13, TENUE)
    # what the eye takes in, and the part of it behind the screen
    ex, ey, sx, top, bottom, far = 92, 250, 216, 172, 322, 556
    up, down = ey - (ey - top) * (far - ex) / (sx - ex), ey + (bottom - ey) * (far - ex) / (sx - ex)
    c += '<clipPath id="o"><rect x="42" y="152" width="514" height="184"/></clipPath><g clip-path="url(#o)">\n'
    c += f'<path d="M{sx},{top} L{far},{up:.0f} L{far},{down:.0f} L{sx},{bottom} Z" fill="{MORADO}" opacity="0.10"/>\n'
    c += f'<line x1="{ex + 24}" y1="{ey}" x2="{sx}" y2="{top}" stroke="{TENUE}" stroke-width="1.2" stroke-dasharray="4 4" opacity="0.7"/>\n'
    c += f'<line x1="{ex + 24}" y1="{ey}" x2="{sx}" y2="{bottom}" stroke="{TENUE}" stroke-width="1.2" stroke-dasharray="4 4" opacity="0.7"/>\n'
    c += f'<path d="M410,322 L470,196 L504,262 L524,226 L572,322 Z" fill="{TENUE}" opacity="0.38"/>\n'                        # mountains, far
    c += f'<rect x="352" y="292" width="10" height="30" fill="{AMBAR}" opacity="0.75"/><path d="M328,296 L357,214 L386,296 Z" fill="{VERDE}" opacity="0.8"/>\n'   # a tree
    c += f'<circle cx="262" cy="222" r="15" fill="{AZUL}"/><path d="M238,322 L242,262 Q262,236 282,262 L286,322 Z" fill="{AZUL}"/>\n'                             # who one plays, right behind the screen
    c += '</g>\n'
    c += f'<line x1="{far}" y1="160" x2="{far}" y2="330" stroke="{TENUE}" stroke-width="1.5" stroke-dasharray="2 5"/>\n' + t(far - 6, 170, L["oeminf"], 11.5, TENUE, 400, "end")
    c += icono(4, ex, ey, TINTA)
    c += f'<path d="M150,286 L190,262 L197,270 L157,296 Z" fill="{AMBAR}"/>\n' + t(146, 318, L["oemsale"], 12, AMBAR, 700, "middle")     # the only thing that comes out: what is very near
    c += f'<line x1="{sx}" y1="{top - 6}" x2="{sx}" y2="{bottom + 6}" stroke="{MORADO}" stroke-width="5" stroke-linecap="round"/>\n'
    c += t(sx - 10, top - 4, L["oempantalla"], 12.5, MORADO, 700, "end")
    c += flecha(sx + 14, 352, far, MORADO) + t((sx + far) / 2 + 4, 370, L["oemdetras"], 12, TENUE, 400, "middle")
    # the three cards on the right
    c += caja(596, 78, 324, 112) + t(616, 104, L["oema"], 15.5, TINTA, 700)
    for i, (nombre, parte, dicho) in enumerate(L["oemaf"]):
        y = 129 + i * 22
        c += t(616, y, nombre, 12.5, TENUE)
        c += f'<rect x="746" y="{y - 10}" width="112" height="11" rx="5.5" fill="{FILO}"/>\n'
        if parte > 0: c += f'<rect x="746" y="{y - 10}" width="{112 * parte:.0f}" height="11" rx="5.5" fill="{MORADO}"/>\n'
        c += t(902, y, dicho, 12.5, TINTA, 700, "end")
    for k, (clave, filo) in enumerate((("oemb", MORADO), ("oemc", FILO))):
        y = 202 + k * 90
        c += caja(596, y, 324, 78 if k == 0 else 86, filo, TARJETA, 12, 1.6)
        a, l1, l2 = L[clave]
        c += t(616, y + 26, a, 15.5, TINTA, 700) + t(616, y + 47, l1, 12, TENUE) + t(616, y + 64, l2, 12, TENUE)
    c += pildora(40, 392, 58, 28) + t(112, 411, L["oempie"], 13, TENUE)
    return svg(960, 436, c)

def corners(L):
    """(v1.63) the four corners of the lens: the weave follows the eyes from a field given at the screen's corners, and two of them reached the
    shader wrong. An illustration of the double image, with the two measured figures (CAMBIOS.md, 1.63)"""
    c = t(40, 46, L["corners"], 22, TINTA, 700) + t(920, 46, L["corners2"], 13, TENUE, 400, "end")
    for k, (head, lines, colour) in enumerate(((L["before"], L["cb"], ROJO), (L["now"], L["cn"], VERDE))):
        px = 40 + k * 450
        c += caja(px, 66, 430, 330, colour, TARJETA, 14, 1.8)
        c += t(px + 22, 98, head, 18, colour, 800)
        sx, sy, sw, sh = px + 84, 116, 262, 150
        c += f'<rect x="{sx}" y="{sy}" width="{sw}" height="{sh}" rx="8" fill="#0a0d13" stroke="{FILO}" stroke-width="2"/>\n'
        wrong = [0, 0, 9, 22] if k == 0 else [0, 0, 0, 0]   # how far the second image goes, by rows
        for i, (word, y) in enumerate((("3D", sy + 42), ("3D", sy + 84), ("3D", sy + 126))):
            shift = wrong[i + 1]
            if shift: c += t(sx + sw / 2 + shift, y, word, 34, ROJO, 800, "middle", 0.75)
            c += t(sx + sw / 2, y, word, 34, TINTA, 800, "middle")
        ex, ey = px + 215, 322
        for col, row in ((0, 0), (1, 0), (0, 1), (1, 1)):
            cx, cy = sx + col * sw, sy + row * sh
            good = k == 1 or row == 0
            tone = VERDE if good else ROJO
            off = 0 if good else (34 if col == 0 else 34)
            c += (f'<line x1="{ex}" y1="{ey - 16}" x2="{cx + (off if col == 0 else off)}" y2="{cy}" stroke="{tone}" stroke-width="1.8" '
                  f'stroke-dasharray="{"none" if good else "5 5"}" opacity="0.55"/>\n')
            c += f'<circle cx="{cx}" cy="{cy}" r="9" fill="{tone}"/>\n'
            c += f'<path d="{f"M{cx - 4},{cy} L{cx - 1},{cy + 4} L{cx + 5},{cy - 4}" if good else f"M{cx - 4},{cy - 4} L{cx + 4},{cy + 4} M{cx + 4},{cy - 4} L{cx - 4},{cy + 4}"}" fill="none" stroke="#0d1016" stroke-width="2.4" stroke-linecap="round"/>\n'
        c += icono(4, ex, ey, TINTA)
        c += t(px + 215, 358, lines[0], 14.5, TINTA, 700, "middle")
        c += t(px + 215, 379, lines[1], 13, TENUE, 400, "middle")
    c += caja(40, 410, 880, 116)
    c += t(62, 438, L["cbar"], 15, TINTA, 700) + t(62, 458, L["cbar2"], 12, TENUE)
    for k, (part, words, colour) in enumerate(((0.85, "85 %", ROJO), (0.007, "0.7 %" if L["now"] == "Now" else "0,7 %", VERDE))):
        y = 472 + k * 22
        c += t(62, y + 13, (L["before"], L["now"])[k], 13.5, TINTA, 600)
        c += f'<rect x="140" y="{y}" width="640" height="16" rx="8" fill="{FILO}"/>\n<rect x="140" y="{y}" width="{max(6, 640 * part):.0f}" height="16" rx="8" fill="{colour}"/>\n'
        c += t(800, y + 13, words, 15, colour, 800)
    return svg(960, 546, c)

def hdr(L):
    """(v1.66) where the red in the black came from, and the order that takes it away. The colours of the subpixels come from the real matrix
    (sRGB to BT.2020) over a weave with the lens's period, and the swatch from the lens's model with the dump of `screentest black`"""
    matrix = ((0.6274, 0.3293, 0.0433), (0.0691, 0.9195, 0.0114), (0.0164, 0.0880, 0.8956))
    enc = lambda l: 12.92 * l if l <= 0.0031308 else 1.055 * l ** (1 / 2.4) - 0.055
    c = t(40, 46, L["hdr"], 22, TINTA, 700) + t(920, 46, L["hdr2"], 13, TENUE, 400, "end")
    owner = [int(i / 3.333) % 2 for i in range(24)]    # 0 = the eye in black, 1 = the eye in white: the lens's period is 6.67 subpixels
    for k, (head, names, subs, colour, seen) in enumerate(((L["before"], L["hb"], L["hsub"], ROJO, "#662b38"), (L["now"], L["hn"], L["hsubn"], VERDE, "#000000"))):
        y0 = 66 + k * 214
        c += caja(40, y0, 880, 198, colour, TARJETA, 14, 1.8)
        c += t(62, y0 + 32, head, 18, colour, 800)
        for i in range(3):
            bx = 62 + i * 188
            hot = k == 0 and i == 2 or k == 1 and i == 1
            c += caja(bx, y0 + 46, 168, 60, colour if hot else FILO, "#10151d", 10, 2.4 if hot else 1.4)
            c += t(bx + 84, y0 + 68, names[i], 13 if len(names[i]) < 24 else 11.5, colour if hot else TINTA, 700, "middle")
            c += t(bx + 84, y0 + 84, subs[i][0], 10, TENUE, 400, "middle") + t(bx + 84, y0 + 97, subs[i][1], 10, TENUE, 400, "middle")
            if i < 2: c += flecha(bx + 170, y0 + 76, bx + 187)
        # the subpixels, close up: real matrix over a real weave
        c += t(62, y0 + 130, L["hzoom"], 11.5, TENUE)
        w, x0 = 24, 62
        for p in range(8):
            lit = [owner[p * 3 + ch] for ch in range(3)]
            light = [float(v) for v in lit] if k == 1 else [sum(matrix[ch][j] * lit[j] for j in range(3)) for ch in range(3)]
            for ch in range(3):
                v = round(255 * enc(min(1.0, light[ch])))
                fill = ["#%02x0000", "#00%02x00", "#0000%02x"][ch] % v
                x = x0 + (p * 3 + ch) * w
                c += f'<rect x="{x + 1}" y="{y0 + 138}" width="{w - 2}" height="34" rx="2" fill="{fill}" stroke="{FILO}" stroke-width="0.8"/>\n'
                c += f'<rect x="{x + 1}" y="{y0 + 175}" width="{w - 2}" height="5" rx="2.5" fill="{AZUL if owner[p * 3 + ch] == 0 else AMBAR}"/>\n'
        for n, (tone, words) in enumerate(((AZUL, L["hleft"]), (AMBAR, L["hright"]))):
            c += f'<rect x="{x0 + 24 * w + 12}" y="{y0 + 146 + n * 22}" width="14" height="6" rx="3" fill="{tone}"/>' + t(x0 + 24 * w + 32, y0 + 153 + n * 22, words, 11.5, TENUE) + "\n"
        # what that eye sees
        c += icono(4, 712, y0 + 60, TINTA) + flecha(744, y0 + 60, 772)
        c += f'<rect x="782" y="{y0 + 22}" width="118" height="106" rx="12" fill="{seen}" stroke="{colour}" stroke-width="2.4"/>\n'
        c += t(841, y0 + 148, L["hsee"], 12.5, TENUE, 400, "middle")
    c += t(40, 500, L["hpie"], 13, TENUE)
    return svg(960, 520, c)

def dibujos():
    for lengua, dest in (("en", "docs/img/readme"), ("es", "docs/img/readme/es")):
        L = TEXTO[lengua]
        os.makedirs(os.path.join(RAIZ, dest), exist_ok=True)
        for nombre, f in (("banner", cabecera), ("how", como), ("depth", profundidad), ("oem", oem), ("faces", caras), ("videos", videos), ("corners", corners), ("hdr", hdr),
                          ("new", novedades), ("panel", medida), ("rest", reposo), ("wide", ancha)):
            ruta = os.path.join(RAIZ, dest, nombre + ".svg")
            open(ruta, "w", encoding="utf-8").write(f(L))
            print("  ", os.path.relpath(ruta, RAIZ))

if __name__ == "__main__":
    dibujos()


# ---- the interface captures: painted with `spatialhub ctl hud`, in a separate HOME ----
PANTALLAS = "DP-1|SAM|Odyssey G90XF|3840x2160;HDMI-A-1|GSM|LG ULTRAGEAR|2560x1440"

def pinta(casa, lengua, nombre, w=3840, h=2160, **env):
    from PIL import Image
    salida = os.path.join(casa, nombre + ".png")
    e = dict(os.environ, HOME=casa, XDG_CONFIG_HOME=os.path.join(casa, ".config"), XDG_STATE_HOME=os.path.join(casa, "estado"),
             XDG_RUNTIME_DIR=os.path.join(casa, "run"), ODYSSEYVK_IDIOMA=lengua, ODYSSEYVK_HUD_PNG=salida,
             ODYSSEYVK_PANTALLAS_PRUEBA=PANTALLAS)
    e.update({k: str(v) for k, v in env.items()})
    subprocess.run([BIN, "ctl", "hud", "--w", str(w), "--h", str(h)], env=e, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return Image.open(salida).convert("RGBA")

def sobre_fondo(im, caja=None, margen=40, ancho=None):
    from PIL import Image
    if caja is None: caja = im.getbbox()
    x0, y0, x1, y1 = caja
    c = im.crop((max(0, x0 - margen), max(0, y0 - margen), min(im.width, x1 + margen), min(im.height, y1 + margen)))
    bg = Image.new("RGBA", c.size, (13, 16, 22, 255))
    bg.alpha_composite(c)
    bg = bg.convert("RGB")
    if ancho and bg.width > ancho: bg = bg.resize((ancho, round(bg.height * ancho / bg.width)), Image.LANCZOS)
    return bg

def capturas():
    for lengua, dest in (("en", "docs/img/readme"), ("es", "docs/img/readme/es")):
        casa = tempfile.mkdtemp(prefix="graficos-")
        for d in (".config/spatialhub", "estado/odysseyvk", "run"): os.makedirs(os.path.join(casa, d))
        open(os.path.join(casa, ".config", "spatialhub", "serve.conf"), "w").write("bandeja = si\nbarra_tareas = si\n")
        dd = os.path.join(RAIZ, dest)
        def guarda(im, nombre):
            im.save(os.path.join(dd, nombre), optimize=True)
            print("  ", os.path.join(dest, nombre), im.size)
        # the panel on the 3D monitor (SpatialHub, blue) and on a normal one (ShaderHub, red, with its performance mode): at the top, the
        # connected screens and the tabs; (v1.82) below the card, the options. Low, so that the two fit in the page
        conf = os.path.join(casa, ".config", "spatialhub", "serve.conf")
        def franja(im):
            return sobre_fondo(im, margen=0, caja=(0, 0, im.width, im.height))
        guarda(franja(pinta(casa, lengua, "p3d", 1600, 620, ODYSSEYVK_HUD_PANEL=3, ODYSSEYVK_HUD_CORRIDA=216)), "panel-spatialhub.png")
        open(conf, "a").write("pantalla_hub = HDMI-A-1\n")
        guarda(franja(pinta(casa, lengua, "p2d", 1600, 620, ODYSSEYVK_HUD_PANEL=3, ODYSSEYVK_HUD_CORRIDA=158, ODYSSEYVK_SHADERHUB_RENDIMIENTO=1)), "panel-shaderhub.png")
        # the two pills, the one that floats over the game
        # (v1.49) over a game that gives its depth, with the OEM mode's pill off and on
        guarda(sobre_fondo(pinta(casa, lengua, "s3d", 2560, 1440, ODYSSEYVK_HUD_ASK=0, ODYSSEYVK_HUD_OEM=0), margen=24), "pill-spatialhub.png")
        guarda(sobre_fondo(pinta(casa, lengua, "s3o", 2560, 1440, ODYSSEYVK_HUD_ASK=0, ODYSSEYVK_HUD_OEM=1), margen=24), "pill-oem.png")
        guarda(sobre_fondo(pinta(casa, lengua, "s2d", 2560, 1440, ODYSSEYVK_HUD_ASK=0, ODYSSEYVK_HUD_PASTILLA2D="1,2",
                                 ODYSSEYVK_SHADERHUB_RENDIMIENTO=1), margen=24), "pill-shaderhub.png")

if __name__ == "__main__" and (len(sys.argv) < 2 or sys.argv[1] != "dibujos"):
    capturas()

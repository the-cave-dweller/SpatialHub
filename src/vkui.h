/* vkui.h — the hub's interface: the grey pill at the top right with the 3D switch (ON/OFF), the network button and the two
   controls (depth and output), plus the notice at the bottom right that asks how to see the full-screen window. Everything
   is drawn with squares on Vulkan (R8 atlas with fonts and masks) and handled with the mouse and the official application's
   shortcuts. It does not touch Vulkan: only geometry, text and inputs.

   Since v0.56 the pill is STRAIGHT: without rounded corners on the panel, the buttons, the face tracking boxes or the
   notice cards. The only curves: the ON/OFF switch itself (Rodolfo asked for it like that, with its knob) and the sliders'
   heads. The row to hide the pill no longer exists as a button: it is hidden and shown with Ctrl+Shift+F1 (or with
   `spatialhub ctl pill`, which sends the same request by file when another window holds the keyboard).

   Since v0.78 the pill is ONE row (switch, two sliders and the «do not ask again» checkbox) with the keys in one line, and
   the card at the edge looks like the official application's: round, with two illustrated tiles. The pill is still
   straight. */
#ifndef ODYSSEY_VKUI_H
#define ODYSSEY_VKUI_H
#include "desktop_home.h"
#include "hud_layout.h"

#include "gamepad.h"
#include "weft_neural.h"

#include "pinned_tabs.h"
#include "depth_diagnostics.h"
#include "pad_launcher.h"
#include "pad_dashboard.h"
#include "dashboard_motion.h"
#include "pad_window_frame.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

/* (v1.81) some lines of text by themselves, with the program's letters at their own size (the interface's atlas is of 26 px: it blurs on a
   caption). Each one is split where it does not fit in `room` pixels, in `most` lines. RGBA with the colour already multiplied by its
   opacity, as big as they need; false without FreeType, or with nothing to write */
struct TextLine {
  std::string text;
  float px = 24.0f;
  float color[3] = {1.0f, 1.0f, 1.0f};
  bool bold = false;
  int most = 1;
  float after = 0.0f;   /* the gap below, in pixels */
};
bool textImage(const std::vector<TextLine> &lines, float room, std::vector<uint8_t> &rgba, int *w, int *h);

struct HudVertex {
  float x, y;   /* pixels, (0,0) top left */
  float u, v;   /* coordinate inside the atlas */
  float r, g, b, a;
};

namespace media { class PreviewCache; struct PreviewClip; }

class Hud {
public:
  /* A row of the settings panel (v0.84). The panel knows nothing about settings: it paints the rows it is given and says
     which one was clicked; what each one does is decided by whoever shows it (src/preferencias.cpp). */
  struct ItemPanel {
    /* Boton (v0.92): label and note on the left, a button on the right with `valorTexto`.
       Info (v0.92): an «i» in a ring, the label and, below, the note. */
    /* Atajo (v1.09): the label and, on the right, the combination in a key; `valor` = waiting for the new combination;
       `quitar` = it is not the default one (the arrow to go back to it comes out). */
    /* Texto (v1.15): a field to type in (the Integraciones tab): the label on the left and the box on the right with
       `valorTexto`; empty, the box shows `nota` in grey. `cursor` >= 0 = typing, with the cursor at that byte; `seleccion`
       = all marked (what is typed replaces it). Linea (v1.15): a long text split in lines in a dark box (the line that goes
       to Steam), with a button on the right that says `nota` (Copiar; `valor` = just copied, in green); empty, `rotulo`
       comes out in grey. */
    /* Desplegable (v1.16): a box with what is chosen (`valorTexto`) and its arrow (the label, that of the section above);
       clicked, the list of `opciones` hangs below, each one with its tag on the right (`ayudas[k]`) in blue
       (`estadosOpc[k]` 0: it is there) or in grey (1: it is downloaded on clicking it; 2: not possible now). `elegido`, the
       set one (-1 = none) */
    /* Escena (2.0): a drawing of the desktop in 3D, `frac` = how far apart its windows are (0..2), `valor` = it follows the mouse as the
       desktop follows the head (as much as `elegido` says, in percent), `fondo` = its wallpaper (desk3d::Backdrop) */
    /* Tarjeta (3.0.34): a small card in a grid (panel_layout.h: cardColumns, cardGrid). Consecutive ones are placed left to right, as many per row as
       the width and the monitor's scale (State::cardScale) allow. `rotulo` is its name, `valorTexto` its state at the right of the name, `nota` one
       short line, and `opciones` the buttons along the bottom, each with `estadosOpc[k]`: 0 plain, 1 the main one (the accent), 2 in grey (it does
       nothing), 3 red (it removes). A click or the pad's A on button k answers `sub` = k. `valor` = open: it takes the whole width, and the rows
       that follow it (its details) are the usual ones */
    /* Mosaico (3.0.30): a tile of Ajustes' home (settings_sections.h): `icon` its section, `rotulo` its name, `nota` its one-line state,
       `pastilla` a badge in its corner (`peligro`: in red, otherwise amber), `apagado` dimmed. Consecutive ones go in a grid
       (settingsgrid::home). Avisos (3.0.30): the one compact strip of notices over them: `rotulo` the count, one chip per `opciones`
       (`estadosOpc[k]` 1 amber, 2 red; clicked: sub k), and `valorTexto` the strip's own button (sub 100), none if empty.
       Portada (3.0.30): a short section's card at its top: `icon` large, `rotulo` its state in big letters, `nota` a line under it, and
       on the right a small tile per `opciones[k]` (a figure) with `captions[k]` under it; with `dot` (0..1 each, -1 none), a small map
       with that point in it (where the head is) */
    enum Tipo { Seccion, Interruptor, Opciones, Deslizador, Fila, Juego, Nota, Boton, Info, Atajo, Texto, Linea, Desplegable, Escena, GamepadTest,
                VideoPreview, Tarjeta, Mosaico, Avisos, Portada };
    Tipo tipo = Nota;
    std::string rotulo, nota;
    std::string valorTexto;          /* on the right: the slider's number, a row's mode... */
    bool valor = false;              /* switch */
    int elegido = 0;                 /* options */
    std::vector<std::string> opciones;
    std::vector<std::string> previewFiles;  // Absolute video paths indexed by dropdown option.
    std::string previewFile;               // Selected video for a noninteractive VideoPreview row.
    float frac = 0.0f;               /* slider, 0..1 */
    /* (v1.16, from Noa3's PR #1) a slider's value for a fraction: the one seen while dragging (the number on the right
       follows the knob); `fracDefecto` >= 0 puts an arrow to the left of the track to go back to that fraction */
    std::function<std::string(float)> textoFraccion;   /* may capture what it needs, such as a game's scope */
    float fracDefecto = -1.0f;
    bool quitar = false;             /* row with a cross to remove it */
    bool peligro = false;            /* button in soft red: uninstall (v1.06) */
    bool prominentChoice = false;     /* highlight the main selector on a settings page */
    bool rowAction = false;          /* a single action shared by the label and its button */
    /* a section that folds (experimental branch): the header carries an arrow and is clicked whole; `valor` = unfolded (the
       rows below are only put if it is) */
    bool plegable = false;
    /* the help on hovering (experimental branch): `ayuda` for the whole row and, in the options, `ayudas[k]` for each one
       (if there is one, it rules over `ayuda`) */
    std::string ayuda;
    std::vector<std::string> ayudas;
    /* a game's cover (RGBA, imgW x imgH). The interface's atlas has a single channel, so images go apart and only the CPU
       painting (the panel's) paints them. */
    std::shared_ptr<const std::vector<uint8_t>> img;
    int imgW = 0, imgH = 0;
    bool cursores = false;   /* (2.0) Opciones of the cursor: each one with its picture (the desktop's arrow, the hub's, the controller's round one) */
    std::string letter;      /* (v1.74) a Seccion of Juegos by name: its letter, which goes in the strip */
    bool favourite = false;  /* (v1.75) its star is lit */
    bool hidden = false;     /* (v1.74) a cover of the hidden ones: its eye brings it back */
    std::function<bool()> viewerEffects;  /* Read only when the cover's shield is visible. */
    float glow[3] = {0.0f, 0.0f, 0.0f};   /* (v1.72) its colour, for its frame; all 0 = the accent's */
    int store = -1;          /* (1.98) a game's store, its place in State::stores: its icon on the cover (-1: none) */
    bool noChip = false;     /* (1.98) without the 2D | 3D chip: another store's game, whose window is not known beforehand */
    bool notInstalled = false;   /* (1.98) a game of the library not installed: dim, and its cover installs it */
    float progress = -1.0f;      /* (1.98) installing it: 0..100, a bar along its foot; -1 = no */
    std::string overlay;         /* (1.98) a word on its cover («Instalar», «Instalando 34 %»): always if `overlayAlways`, else on hovering */
    bool overlayAlways = false;
    int cursor = -1;          /* Texto: typing, where the cursor is (in bytes) */
    bool seleccion = false;   /* Texto: all marked */
    /* (v1.15) in a game's integrations: this value is its own, not everybody's (an accent dot in front) */
    bool propio = false;
    /* (v1.15) a switch that cannot be turned on now (what is not installed, or what is one or the other): it comes out grey
       and is not clicked, except to turn it off if it was already on; `pastilla`, to the left of the switch («No
       instalada») */
    bool apagado = false;
    std::string pastilla;
    /* (v1.16) a cover of Juegos in grey (inside a game, those that are not it): without colour and not clickable */
    bool gris = false;
    /* (v1.16) the depth networks: `descargable` = grey like `apagado`, but clickable (to download it); `pastillaAcento` =
       the lozenge in the accent's blue («Descargada») instead of grey */
    bool descargable = false;
    bool pastillaAcento = false;
    /* (v1.16) half of the width: 0 = whole, 1 = the left one, 2 = the right one (consecutive ones go side by side; with the
       debug view, at the top and bottom of the column). `centrado`: the checkbox and its label in the middle of the row */
    int lado = 0;
    int fondo = 0;
    bool centrado = false;
    std::vector<int> estadosOpc;   /* Desplegable; (v1.86) and Opciones: 2 = in grey, it cannot be chosen (its help says why) */
    /* (2.7.5) an Opciones of frame generation: its first option is a power button (red off, the accent on) and the rest the
       multipliers; `valor` = on, `elegido` = the multiplier kept (lit only while on) */
    bool power = false;
    /* (v1.18) the ReShade effects (Rodolfo: «the shaders must have a toggle pill»): `pildora`, an Interruptor with the
       lozenge switch on the right instead of the checkbox; `talCual`, a Seccion with its label as it comes (CRT, not
       Crt) */
    bool pildora = false;
    bool talCual = false;
    /* (2.6.17) Fondos. `tabs`: an Opciones without a label, from edge to edge and with all its options the same width: Fondos' own tabs
       (with the controller, LB and RB at its ends). With `badges`, a small tag before each name (a monitor's 3D or 2D): the screens'
       chips. `captions[k]`: in an open list of videos, a small heading over option k, the first of its group */
    bool tabs = false;
    std::vector<std::string> badges;
    std::vector<std::string> captions;
    /* (v1.18) a `plegable` Interruptor: the arrow to the left of the label (Rodolfo: «que el dropdown este a la
       izquierda de cada nombre»); `desplegada` = open. Clicking the arrow or the label is sub 1 */
    bool desplegada = false;
    /* (v1.18) a Desplegable by groups (Rodolfo: «make the add effect option ... show a list that is classified by depth and
       not depth, use the space on the screen more appropiately, and show scroll buttons that autoscrool on hover»):
       `grupos`, each one's title, and `grupoOpc[k]`, each option's. Open it does not hang from its box: it takes the card
       with the groups side by side (in the preview's column, one above the other), each one in as many columns as fit and
       with its scroll buttons, which scroll by themselves with the mouse on them */
    std::vector<std::string> grupos;
    std::vector<int> grupoOpc;
    /* (v1.18) the list's effects (Rodolfo: «ponme forma de organizarlos, pon un icono antes de cada scrolldown que deje
       arrastrarlos de la lista, y junto al boton de encendido, a la derecha un tachesito para borrar»): `arrastrable`, a
       six-dot handle before the arrow (sub 2: it is dragged to another place, State::moviendoFila); `borrable`, a small
       cross to the right of the switch (sub 3). `bloque`: the effect the row belongs to (its header and its settings carry
       the same one), to paint where it would fall */
    bool arrastrable = false;
    bool borrable = false;
    int icon = -1;   /* (3.0.30) a Mosaico's section (settingssections::Section), for its icon; (3.1) 100 + a hub tab, that tab's */
    int pin = 0;     /* (3.1) a Mosaico as a tab (pinned_tabs.h): 1 it can be dragged onto the row, 2 it is there, 3 the row is full */
    std::string pinKey;   /* its key in the row */
    bool ownPage = false;   /* (3.1) a Mosaico that opens a page of its own (not a place in Ajustes' list): its corner says so */
    float dot[2] = {-1.0f, -1.0f};   /* (3.0.30) a Portada's point */
    bool nested = false;   /* (v1.80) a section inside the one above (it does not go to the other column by itself), or a row of it */
    bool sitioAspa = false;   /* without a cross but with its gap: the general switch, aligned with the effects' */
    bool passEditorRow = false;
    bool startsGroup = false;   // End the preceding fold without inserting another heading.
    int bloque = -1;
  };

  struct Letter {
    std::string text;
    float y = 0.0f;   /* where its section starts, from the list's top */
    int icon = -1;    /* (3.0.56) Ajustes' index: the section's icon (settingssections::Section), its name for the hover and its notices */
    std::string name;
    int notice = 0;   /* 1 amber, 2 red */
  };
  struct State {
    bool overlayOn = true;
    bool weaveOn = true;
    int depth = 50;    /* official "3D Depth": 0..100 · 50 = no change */
    int popout = 0;    /* official "3D Popout": -50..+50 */
    bool ask = false;  /* conversion notice (bottom right) */
    /* with this set, the card at the edge does not ask about the video: it gives notice that there is this new version on
       GitHub, with Actualizar, Luego and «no avisar» (v0.95) */
    std::string askActualizacion;
    /* with this set, the card is a text notice with an «Entendido» button (v1.00): the title and up to three lines */
    std::string askAviso;
    std::vector<std::string> askAvisoLineas;
    /* (v1.12) the seconds left for the notice to close by itself; > 0 shows them on the button, «Entendido (3)». The
       service counts them */
    int askAvisoCuenta = 0;
    /* (v1.55) the notice asks: «Cerrar y reabrir» (the one the countdown is on) and «Dejarlo aquí» instead of «Entendido» */
    bool askAvisoReabrir = false;
    bool oemPanel = false;   /* (v1.59) the panel over a game in the OEM mode */
    bool askAvisoDejar = false;   /* (v1.59) and the countdown is on the second one */
    /* (3.0.4) with askAvisoReabrir, other words on its two buttons (already translated): «Cerrar y aplicar» and «Luego» */
    std::string askAvisoSi, askAvisoNo;
    bool remember = false;
    /* the same checkbox, but inside the video (in the pill): `recordarVisible` shows it and `recordar` says whether this
       application goes straight to 3D without asking. The viewer sets it when the service launched it, which is the one
       that keeps the choice in serve.conf. */
    bool recordarVisible = false;
    bool recordar = false;
    /* the pill's icon buttons (v0.79): which kind of 3D is being made and being able to change it on the go. 1 = normal
       video (the converter), 2 = split video (side by side, with the depth it brings), 3 = softened split video (v0.83: one
       of its two images and the converter's relief). */
    bool modoVisible = false;
    int modo3d = 1;
    /* v0.84: the pill carries only TWO buttons, normal video and split video. The split one is the softened one unless it
       was removed in the program's settings: `suavizado` says which of the two drawings that button carries (the image with
       the dashed line, or the two separate images). */
    bool suavizado = true;
    /* the pill's gear, which opens the settings panel (only the viewer sets it) */
    bool engranaje = false;
    bool effectsButton = false;
    bool videoEffects = false;
    /* (v1.18) «Movie Mode»: the button only comes out when the video runs at a film's pace (`peliVisible`, the viewer says
       so: cadencia.h) and `peli` says whether it is on (the viewer draws at the film's pace) */
    bool peliVisible = false, peli = false;
    int peliHz = 0;   /* (v1.18) Movie Mode set the monitor to those hertz (120): the button says so */
    /* ---- the floating settings panel (v0.84) ---- */
    bool panel = false;
    std::string backTo;       /* (v1.77) where the card's back button leads («Juegos»); empty = there is none */
    /* (2.2) Efectos (5) and Fondos (6) are pages, not tabs (Rodolfo: «restructure those no longer as tabs but as buttons for the left panel,
       after pressing back go back to the games section if you pressed effects, and to the 3d one or settings if you pressed wallpapers»):
       a button beside the title of the tab that opens each (Juegos for Efectos, or 3D and Reescalado over a video; 3D and Ajustes for
       Fondos), and the way back leads to that tab (`pageFrom`; -1, not known) */
    struct PageButton {
      int tab = 1;    /* the tab whose title it goes beside */
      int page = 5;
    };
    std::vector<PageButton> pageButtons;
    int pageFrom = -1;
    /* (3.1.2) the page (5 Efectos, 6 Fondos) its chip at the end of the tab row opened: it docks to the row's edge, its way back on that
       edge (chip_page.h). -1, or another page: opened some other way, the classic left column */
    int chipPage = -1;
    /* (3.0.30) Ajustes by sections (settings_sections.h): empty, the home of tiles (one per section). (3.0.56) Otherwise one list with every
       section after another, each under its heading, and the strip of icons outside its edge is its index, like Juegos' letters; the way
       back to the tiles stays fixed by the title. `settingsJump`: a section to bring to the top (its key; the Hud does it once the rows are
       laid out, and empties it). `settingsHere`: the section in sight, which the Hud writes as it paints */
    std::string settingsSection, settingsJump, settingsHere;
    std::vector<Letter> categoryIndex;
    bool categoryTab = false;   // The open category has its own tab: no way back and no strip.
    std::string requestedCategory;
    bool reportPage = false;   /* (3.0.56) the bug report's page over Ajustes: «‹ Ajustes» by the title takes it back */
    bool edgeScroll = true;   /* (v1.76) the lists run with the mouse near their edges (`correr_borde`) */
    int pestana = 0;
    bool gamepadTesting = false;
    int gamepadProfile = 0, gamepadAction = pad::A;
    pad::Bindings gamepadBindings;
    pad::Bindings padGuideBindings;
    pad::Family padFamily = pad::Family::Xbox;
    bool launcherBack = false;
    bool dashboardChild = false;  // The dashboard owns navigation outside this editor.
    pad::Snapshot gamepadSnapshot;
    /* (1.98) Juegos: the stores that have games (Steam, Heroic, Lutris, Faugus), with their icon next to the tab's title, and the one
       seen alone (its place here; -1 = all of them, mixed in one list) */
    struct Store {
      int id = 0;               /* stores::kSteam... */
      std::string name;
      std::shared_ptr<const std::vector<uint8_t>> icon;   /* RGBA, iconW x iconH; empty: its initial */
      int iconW = 0, iconH = 0, games = 0;
    };
    std::vector<Store> stores;
    int storeView = -1;
    std::string storeSyncLabel, storeSyncNote;
    bool storeSyncBusy = false;
    std::vector<std::string> pestanas;
    /* (v1.16) the vkDaedalus-style panel (Rodolfo: «la interfaz del resto siga un estilo como el de vkdaedalus ... misma
       escala tambien, para que se sientan consistentes»): full screen with a veil, the top bar, a row of tiles and the
       tab's card below. `marco` = false, the earlier floating panel. The tabs are the large tiles in the centre, with
       `pestanasNota` below (what each one has: «13 juegos»); `teselas`, the small ones at the sides (three on the left and
       three on the right): a label, what it is worth and whether it is on; clicking it applies its `id` like a row.
       `aparicion` goes from 0 to 1 on opening: the interface rises from the pill and becomes opaque */
    bool marco = true;
    /* (v1.18) the appearance is made by the compositor (the Wayland layer moves and fades the already painted canvas:
       overlay.cpp): here `aparicion` is worth 1 and the tab's content does not make its entrance as well */
    bool apareceSola = false;
    /* (v1.16) on the desktop the frame goes in a window that moves by its bar (Rodolfo: «en la vista de escritorio
       hazlo movible, y con boton de cierre»); over a game or the 3D, full screen */
    bool marcoVentana = false;
    bool windowCan = false;   /* (3.1) the panel may go in a window here (the desktop): the title bar's «Ventana | Pantalla completa» */
    /* (v1.16) opened from the pill (its gear): next to the cross, the arrow back to it (Rodolfo: «beside the
       closing button after accessing the overlay from the pill add a back button to just return to the pill») */
    bool desdePastilla = false;
    bool effectsFromViewer = false;
    /* (v1.16) the tabs that are seen but cannot be opened (Integraciones inside a game): in grey */
    std::vector<bool> pestanaGris;
    bool catalogPending = false;
    bool steamLibraryPending = false;  // No live Steam check has completed yet.
    bool steamChecksRequested = false;
    std::string steamCheckLabel;
    bool useNoticeCache = false;
    bool unifiedGames = false;
    desktophome::Library library;
    std::shared_ptr<const std::vector<uint8_t>> libraryPoster;
    int posterW = 0, posterH = 0;
    std::string selectedGame;
    int pestanaInicio = -1;   /* (v1.18) the tab the panel opens with: it carries the pin lit */
    int tabsSide = 3;   /* (3.1) the panel's edge the tab row goes on (pinnedtabs::Side): dragged there; the factory column is on the right */
    bool splitTabBands = false;
    std::vector<int> topTabs, bottomTabs, leftTabs;
    std::vector<int> ordenPestanas;   /* (v1.18) in which order they are seen (empty: that of their numbers) */
    /* (v1.18) the effects preview (Rodolfo: «show a preview square for the game with the effect applied on the half of the
       screen shown», «can you find a way to make the preview fast?, maybe not cpu based», «distribuyelo como en la vista de
       depuracion, el menu normal se queda asi mitad y mitad, pon la casilla de preview para palomearla»): the Efectos tab
       goes in two halves, with the «Vista previa» checkbox at the top in the middle. Ticked (`vistaEfectos`), the panel
       stays as in the debug view: a column on the left with the checkbox and the effects, without a veil, and the viewer
       paints the game on the screen, without effects to the left of the line and with them to the right. It is only
       possible with `vistaEnVivo` (the panel over a game's 3D); unticked nothing extra runs. (2.2) No checkbox: Efectos is always in the
       column in the full-screen panel (panel_ajustes.cpp sets this on going in), and the viewer paints when there is a session */
    bool vistaEfectos = false;
    bool vistaEnVivo = false;
    /* (2.7.0) the effects preview's line divides the neural rendering inside the game too (preferencias.cpp, neuralPreviewLine):
       its signs say «sin modelo ni efectos» and «con modelo y efectos» */
    bool vistaNeural = false;
    int neuralPassEditor = 0;   /* Selected pass, zero while its editor is closed. */
    bool windowLayout() const { return marcoVentana && !neuralPassEditor; }
    /* (2.7.5) the preview is the desktop's, on the Full 3D viewer: its signs say what the neural pass does there */
    bool desktopPreview = false;
    /* (v1.18) in ShaderHub, Efectos' «Vista de profundidad» checkbox: the panel in its column (with `vistaEfectos`) and, on
       the screen, the depth map instead of the game with its effects */
    bool vistaProfundidad = false;
    /* (v1.18) and the videos' upscaling one, in its tab (Rodolfo: «tambien añade una vista preview como la de depth y
       efectos»): the panel in its column (with `vistaEfectos`) and the screen split by a line, the video as it arrives on
       the left and upscaled on the right */
    bool vistaReescalado = false;
    /* (v1.23) the previews' line is dragged (Rodolfo: «si dejas linea divisoria dejame arrastrarla para acomodarla a mi
       gusto», «hazlo con todas las vistas previas»): where it is, from 0 to 1 of what the column leaves visible, for the
       effects one (0), the depth one (1) and the upscaling one (2); and whether it is being dragged now */
    /* (v1.25) and that of ShaderBeam's debug view (3), which is now also opened from the panel (`vistaHaz`): the panel in
       its column and, elsewhere, the viewer as it is with the line, the bars and its box (Rodolfo: «dentro del menu la que
       abre tampoco es muy funcional»: the panel covered it, and the effects preview does not carry the beam) */
    float vistaRaya[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    /* (2.7.5) over the effects', depth and upscaling previews the line goes over the whole screen (from 0 to 1 of its width), almost to
       either edge (Rodolfo: «la línea central debe poder moverse casi hasta el borde opuesto»); near the column, the column slides out of
       its way and comes back when the line leaves. ShaderBeam's keeps the part the column leaves visible. And above the line's signs, what
       it costs (Rodolfo: «que se vean los FPS en la vista previa»): `vistaMedida`, written by the panel; empty, nothing */
    std::string vistaMedida;
    /* (2.7.11) with two models on the line (neural_compare.h), each side's model name for its sign; empty: the usual signs. (3.0.32)
       Set, the effects go on both sides of the line */
    std::string vistaIzq, vistaDer;
    bool vistaHaz = false;
    bool arrastrandoRaya = false;
    /* (v1.82) the HDR test (hdr_eyes.h): the panel in its column, with the question, and the test's picture on the rest of the screen */
    bool hdrTest = false;
    /* (2.0) Fondos' «Vista previa» checkbox: the panel in its column, without a veil, and the screen saver on the rest of the screen, under it and
       changing with what is chosen (Rodolfo: «la vista previa de los fondos no es practica, y se queda dentro del hub, uno tiene que cerrarlo,
       deberias rediseñar esa seccion para que opere similar a los preview de efectos, moviendose a la izquierda»). (2.2) No checkbox: set
       while Fondos is in sight in the full-screen panel */
    bool vistaFondos = false;
    /* (2.6.17) Fondos: which of its own tabs is in sight (its rows come in again when it changes), and the video chosen in it, which is
       seen beside the column while no list is open (empty: none; a screen saver's is already on the whole screen) and what it is called */
    int subPage = 0;
    std::string sidePreview, sidePreviewName;
    /* (v1.18) the general switch of the effects being seen: off, the preview says so */
    bool efectosPuestos = true;
    /* (v1.18) ShaderBeam's debug view (haz.h): the box at the bottom left with its figures and the verdict (`nivel`: 0
       works, 1 works but, 2 does not), and the two signs of the screen's halves. The viewer fills it in; without rows, it
       does not come out */
    /* (v1.25) `titular`: the verdict in two words, large · `zona` and `raya`: the hole the panel leaves and where the line
       is (haz::Zona), in parts of the screen · `banda`: from where to where the bars go */
    struct HazDepura {
      std::vector<std::pair<std::string, std::string>> filas;
      std::string veredicto, titular;
      int nivel = 0;
      bool split = true;   /* (v1.70) the line and the two halves are on the screen (by itself, the beam may be waiting) */
      float zona[4] = {0.0f, 0.0f, 1.0f, 1.0f}, raya = 0.5f, banda[2] = {0.60f, 0.655f};
      bool operator==(const HazDepura &o) const {
        return filas == o.filas && veredicto == o.veredicto && titular == o.titular && nivel == o.nivel && split == o.split && zona[0] == o.zona[0] &&
               zona[1] == o.zona[1] && zona[2] == o.zona[2] && zona[3] == o.zona[3] && raya == o.raya && banda[0] == o.banda[0] &&
               banda[1] == o.banda[1];
      }
    };
    HazDepura hazDepura;
    double crtAutoHz = 0.0;
    /* (v1.18) the pill of a screen without 3D (Rodolfo: «ya sin el modo 3d tambien escrube un pill hub para operar todo lo
       de los shaders y el framegen»): instead of the 3D's part it carries the cross (close it), the Efectos switch, the
       frame generation (fewer, turn on or off, more) and the gear. The viewer runs without weave, lens or tracking */
    bool pastilla2D = false;
    bool virtualSurface = false;  // Presentation only, independent of 3D capability.
    bool virtualTheme() const {
      return virtualSurface || (padLauncher.visible && (padLauncher.vmGuide ||
          (dashboard.active && dashboard.browsing() && dashboard.filter == "Guesthouse")));
    }
    /* (v1.18) ShaderHub's performance mode (shaderhub.h): its button on the pill without 3D, lit */
    bool p2dRendimiento = false;
    /* (v1.18) the effect being dragged by its handle (its row, -1 = none): destinoFila() says where it would fall */
    int moviendoFila = -1;
    std::vector<std::string> pestanasNota;
    std::vector<bool> pestanasAviso;   /* (v1.90) its note is seen without hovering it (and a dot, with icons alone) */
    struct Tesela {
      std::string id, titulo, valor;
      bool puesta = false;   /* the value, in the accent */
      int icono = 0;         /* see Hud::iconoTesela */
      bool menu = false;     /* (v1.17) with an arrow that opens its menu (the FPS box) */
      bool apagada = false;  /* (v1.18) dim and not clickable: the 3D's part on a screen that does not have it */
    };
    /* (v1.18) the connected screens, on the frame's top bar (pantallas.h; Rodolfo: «que en el tope vkodyssey detecte y
       muestre enlistados los display»): their label («DP-4 · Odyssey G90XF») and their class (0 = normal, 1 = with 3D, 2 =
       a 3D monitor not supported yet). `pantalla` = the chosen one (-1: none is known) and `sin3D` = the chosen one does
       not do 3D: the 3D tab and its tiles go grey */
    struct PantallaVista {
      std::string rotulo;
      int clase = 0;
      bool lens = false;   /* (3.1) a monitor with a lens (3D, or treated as a normal one now): it has the 2D mode's switch */
    };
    std::vector<PantallaVista> pantallas;
    int pantalla = -1;
    bool sin3D = false;
    const char *productName() const;
    /* (2.0) Full 3D mode's switch, in the top bar next to the screens: the chosen one is 3D and this desktop can do it */
    bool full3dCan = false, full3dOn = false;
    bool forced2D = false;   /* (3.1) `sin_3d`: the lens monitors used as normal screens (ShaderHub, 2D) */
    int shaderHubChoice = -1;   /* (3.2.14) ShaderHub on the chosen monitor without 3D: -1 not chosen yet, 0 off, 1 on */
    /* (2.2) the one-time hint inviting to try it (full3d_hint.h): an arrow at the first 3D monitor's chip and a small card under
       it, while Full 3D can be used and is off. HitFull3dHint = a click on the card, which closes it */
    bool full3dHint = false;
    /* (v1.18) «Portar el 3D de este monitor», next to «Informar de un error» (3.1: both icons in the title bar): it comes out with a 3D monitor not supported
       yet connected (puerto3d.h); armed, it asks for the second click */
    bool puerto3d = false, puerto3dArmado = false;
    std::vector<Tesela> teselas;
    /* (v1.79) how wide the interface was left (0 = as it comes) and whether an edge is being dragged (0 the left one, 1 the right one); the
       option in the hand, being taken to another place (-1 = none) */
    float contentW = 0.0f;
    float cardScale = 1.0f;   /* (3.0.34) the monitor's scale, for how many cards go in a row (panellayout::cardColumns) */
    bool resizingWidth = false;
    int resizingSide = 1, movingTile = -1, movingTab = -1;   /* (v1.86) the tab in the hand, by its number */
    /* (3.1) the tab row managed by dragging: a category's tile in the hand (its row in `items`), and the row's own ground in the hand */
    int movingCard = -1;
    bool movingRow = false;
    float aparicion = 1.0f;
    std::vector<ItemPanel> items;
    /* (v1.16, PR #1) the slider's row while it is held: here (before in the layer) so that the panel, on remaking the list
       every second, keeps it with its knob where it is */
    int arrastrando = -1;
    /* (v1.16) the open drop-down (its row, -1 = none) and the panel's debug view: only the two network lists in a column on
       the left, to try them live with the depth in sight (Rodolfo) */
    int desplegado = -1;
    float despCorrida[2] = {0.0f, 0.0f};   /* (v1.18) how much each group of a grouped drop-down has scrolled */
    bool depuracion = false;
    /* (v1.17) a tile's open menu (its number, -1 = none), its options and which ones are ticked */
    int teselaMenu = -1;
    /* (3.2.4) the monitor chip whose drop-down (Full 3D, 2D mode) is open (index in `pantallas`, -1 = none): opened by a click on the chip or its chevron */
    int chipMenu = -1;
    std::vector<std::string> menuOpciones;
    std::vector<bool> menuMarcadas;
    /* (2.0) Rodolfo: «que las opciones que se contrapongan dejen en gris una a la otra, y añade [...] el redondito»: `menuRedondas` = one
       of a pair or a group (a round mark; the one not chosen, grey but still chosen with a click); `menuGrises` = off because another one
       is (grey, and neither the mouse nor the controller's ring reaches it) */
    std::vector<bool> menuRedondas, menuGrises;
    /* (v1.38) the preview of the FPS box next to its menu (Rodolfo: «que muestre un preview para saber sin tener que salir
       del menu»): the chosen style and the watched rows, drawn by the box's own code with sample FPS */
    bool previewFps = false;
    std::string mouseKey;   /* (v1.39) the shortcut that takes the mouse to the pill; empty = none */
    float centerHint = 0.0f;   /* (v1.45) how visible its notice in the middle of the screen is, 0..1 */
    bool edgeLightsOnly = false;  // Keep repeat video hints unobtrusive.
    float edgeHint = 0.0f;     /* (1.98) and the one at the right edge, where the frame generation comes out: over a game and over a video */
    /* (1.98) the controller drives the interface (gamepad.h): `pad` = its focus ring and the line of its buttons are in sight, and
       what has the focus is `padHit` (a Hit), `padItem` (the panel's row, or -1) and `padSub` (its part, as hitDetalle gives
       them). `padConfirmEast`: the confirming button is the right one, and the hints say B */
    bool pad = false, padConfirmEast = false;
    bool controllerMenu = false, controllerLayout = false;  // A regular desktop menu, never a playback overlay.
    int padHit = 0, padItem = -1, padSub = 0;
    // A controller move previews a destination without changing the backing list.
    struct PadOrder {
      int option = -1, effect = -1, slot = -1, count = 0;
      bool active() const { return option >= 0 || effect >= 0; }
    } padOrder;
    int padReturnCover = -1;   // Centre on the next Games layout, once the new window's columns are known.
    /* (1.98) on the 3D monitor without the mouse, the cover with the focus tilts towards the face: where it is, -1..1 each way
       (attract::Head, the same as the covers at rest), and whether it is seen */
    bool padHead = false;
    float padHeadX = 0.0f, padHeadY = 0.0f;
    /* (1.98) the right stick's pointer, the panel's own (virtual points): the system's may be on another monitor, or hidden */
    bool padPointer = false;
    float padPointerX = 0.0f, padPointerY = 0.0f;
    /* (2.0) drawn as the cursor chosen for the hub (Rodolfo: «que el gamepad use el cursor que se elija en el hub»): 0 the desktop's arrow,
       1 the hub's jewel, 2 the round one */
    /* (1.98) Juegos as the controller's carousel (the panel puts it up in padCarouselBox): no ring, and its buttons in the line */
    bool padCarousel = false;
    /* (2.0) the controller's buttons on the desktop, while it is the mouse (the service's own layer, above the panels): that alone */
    bool padDeskHints = false;
    std::optional<std::array<float, 3>> controllerAccent;
    bool compactDepthCard = false, compactDepthMissing = false, desktopDepthView = false;
    bool depthDiagnostic = false;
    depthdiag::Divider depthDivider;
    // How much of the desktop shows through the map of the 2D desktop depth layer, from 0 to 1.
    float depthImageBlend = depthdiag::kImageBlend;
    struct HeadPosePreview {
      bool visible = false, valid = false;
      float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
      bool captureAvailable = false, capturing = false;
    } headPosePreview;
    /* (3.0.44) «Centrar la postura» and «Calibrar la cabeza» (head_calibration.h), over the whole screen: the target where to
       look (fractions of the screen), where the head points now (-1: not known), how long it has been held there (0..1), green once it
       counts, one line to read and one under it; `face` turns headPosePreview's face beside the target. With `result`, the lines of
       each target's error and the grade */
    struct HeadCalibration {
      bool on = false, green = false, result = false;
      bool big = false;   /* (3.0.56) the head probe: big words in the middle, no face, the ring as its countdown */
      int step = 0, steps = 0;
      float target[2] = {0.5f, 0.5f}, look[2] = {-1.0f, -1.0f}, hold = 0.0f, greenFor = 0.0f;
      std::string line, sub;
      std::vector<std::string> lines;
      /* (3.0.44) after the centre, the eight dots at the edges and corners all at once, in any order: where each is, how much of
         its hold it has (0..1) and whether it is done (green) */
      std::vector<std::array<float, 2>> dots;
      std::vector<float> dotHold;
      std::vector<bool> dotDone;
    } headCal;
    /* (2.7.9) «Detalle donde miras» over the debug view: the neural pass's zones as its module says them now (neural_viewer_host.h,
       Status), in parts of the picture. Rodolfo: «que el debug visor muestre el área de foveat, no se ve» */
    struct FoveaZones {
      bool visible = false;
      float full[4] = {0.5f, 0.5f, 0.0f, 0.0f};    /* the full-detail area: centre and half size */
      float outer[4] = {0.5f, 0.5f, 0.0f, 0.0f};   /* where the faded edge ends (no network past it) */
      float point[2] = {0.5f, 0.5f};               /* what the area follows now */
      std::string follows;                         /* its name, shown by the point */
      int faces = 0;
      float face[3][5] = {};                       /* each face's box: centre, half size, how much shows */
    } foveaZones;
    std::string passiveNotice;
    padlauncher::State padLauncher;
    dashboard::Model dashboard;
    dashboard::Motion dashboardMotion;
    /* the open launcher of another surface on this screen (padlauncher::Area): the guide, the FPS box and the on-screen
       keyboard fade while its disc is over them */
    struct LauncherCover {
      bool on = false;
      float x = 0.0f, y = 0.0f, radius = 0.0f;
      bool operator==(const LauncherCover &o) const { return on == o.on && x == o.x && y == o.y && radius == o.radius; }
    } launcherCover;
    /* the passive notice in the middle of the screen instead of its corner, and on its way out */
    bool passiveNoticeCentered = false, passiveNoticeLeaving = false;
    padframe::Layout padWindowFrame;
    float padWindowScale = 1.0f;
    std::string desktop3DApp;
    bool padGuideCollapsed = false;
    bool padTabShown = false;   /* the Gamepad tab exists only once the panel has been opened or used with a controller; it stays after that */
    bool padDeskVideo = false;
    bool padDeskYoutube = false;
    bool padDeskKeyboard = false;   /* and Y brings the keyboard (when ours is the desktop's virtual keyboard) */
    pad::GameGuideView padGameGuide = pad::GameGuideView::Hidden;
    bool padDeskKeyboardUp = false; /* the keyboard is up: A, B, Y and Menu are its own, and go dim here (the column stays) */
    /* (2.0) the controller's on-screen keyboard (src/linux/teclado.cpp, KWin's input method, in a surface of its own): that alone. Its keys
       as pad_keyboard.h placed them, in canvas points; `padKbBox` the panel, `padKbHide` the button that hides it (for the mouse) */
    struct PadKey {
      std::string label, alt;   /* what it shows; the small letter in its corner (held, it writes that one) */
      int icon = 0;             /* 0 the label; 1 shift, 2 backspace, 3 Enter, 4 left, 5 right, 6 the globe */
      bool command = false;     /* a key that does not write (darker) */
      float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
      bool focus = false, lit = false, under = false;   /* the controller's ring; pressed just now; under the mouse */
      int on = 0;               /* the shift: 1 for the next letter, 2 locked */
    };
    bool padKeyboard = false;
    bool panelKeyboard = false;   // The same board over a text field, entirely within the panel.
    std::vector<PadKey> padKeys;
    float padKbBox[4] = {0.0f, 0.0f, 0.0f, 0.0f}, padKbHide[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    bool padKbHideUnder = false;
    bool padKbClosing = false;      /* on its way out: it fades and sinks before its surface goes */
    bool padKbSigns = false;        /* RB goes to the letters (it says ABC) instead of the numbers */
    bool padCarouselOk = false;
    std::string padCarouselLetter;   /* the letter of the one in front: the strip at the side marks it, larger (Rodolfo: «que sea mas marcado el scroll») */   /* and Y can bring it: not over a game that is running (Juegos shows only that one), and with 3 games or more */
    int previewStyle = 0;
    float corrida = 0.0f;            /* how much the list has scrolled upwards, in canvas points */
    /* (v1.89) a wide screen (panel_layout.h): `ultrawide`, the canvas is (the painting says it); `onDesktop`, nothing in front (whoever opens the
       panel says it); `halves`, Juegos goes in its half, with its rows, their ids and its scroll here (what fills the rows says it); which half */
    bool ultrawide = false, onDesktop = true, halves = false, gamesRight = false;
    std::vector<ItemPanel> games;
    std::vector<std::string> gamesIds;
    float gamesScroll = 0.0f;
    std::string monitorKey;   /* whose screen it is, for what is kept per monitor */
    std::string panelOutput;
    std::vector<std::pair<std::string, std::pair<int, int>>> modes;   /* (v1.92) each screen's connector and the mode the system has it in */
    std::string pie;                 /* the footer's sentence: the last thing that changed */
    std::string version;             /* "SpatialHub 0.84", at the bottom right */
    /* the update (v0.95): `actualizacion` = new version on GitHub (empty = none); `alDia` = already checked and it is the
       latest. They paint the button next to the cross: yellow with the arrow if one is pending, green arrow if up to date,
       grey if not looked at. */
    std::string actualizacion;
    bool alDia = false;
    /* the language button (v1.07), to the left of the update one: open, the list of the seven languages hangs below */
    bool menuIdioma = false;
    /* the pin to the left of the name (experimental branch): pinned, the panel stays on top even if the game is clicked
       (without a veil and with the keyboard on demand) */
    bool fijado = false;
    /* the settings panel (experimental branch): its accent, KDE's highlight colour (by default the usual purple), and its
       size in canvas points (0 = the default, 820 x 600), which is changed by dragging the bottom right corner */
    float acentoPanel[3] = {0.46f, 0.37f, 0.92f};
    float panelAncho = 0.0f, panelAlto = 0.0f;
    /* the AI | Rendimiento switch next to the logo (experimental branch): normal video with the network (AI) or without it
       (performance mode) */
    bool sinRedPanel = false;
    /* the pill's line of keys when there are changed shortcuts (v1.09); empty = the default */
    std::string teclas;
    /* the performance mode's pill (experimental branch): the converter runs without a network. It carries the amber accent
       and, instead of Profundidad, Salida and the video kind buttons, a button with the bolt that drops down the mode's
       menu: the three presets and the four fine sliders. `preajuste` = the set one (0 soft, 1 medium, 2 intense; -1 =
       values by hand); `rendValor` = mix, strength, reach and parallax (the ranges, in rendimiento.h); `menuRendimiento` =
       open. `teclasRendimiento` is the line of keys with changed shortcuts (empty = the default). */
    bool rendimiento = false;
    /* (v1.45) over a game with the layer, where its depth comes from: 1 = DLSS, 2 = Neural (the network), 3 = native (its
       buffer), and a click on the capsule goes to the next; 0 = there is no such choice and the capsule is Neural |
       Rendimiento. `dlssLive` = DLSS's depth is really arriving now: the accent goes green. (v1.48) 4 = the OEM mode (oem.h):
       the accent goes purple and Depth is its own bar, 0 to 20 */
    int depthSource = 0;
    /* (v1.48) the OEM mode's notice, in the middle of the screen (Rodolfo: «before each SAMSUNG pill turn on give the user a
       message to acknowledge that SAMSUNG mode can trigger anticheat, if agreed load it, if declined rollback to the mode that
       was active and close the message»): HitOemYes and HitOemNo. `oemPill` = its purple pill, to the right of the capsule
       (Rodolfo: «que la pildora morada sea a la derecha de Performance mejor»); `oemBase` = the mode it goes back to, for the
       capsule while it is on (1 to 3, as above; 5 = the performance mode) */
    bool oemAsk = false, oemPill = false;
    int oemBase = 0;
    /* (1.98) the one-time offer of MAKO FG the first time the interface opens (mako_offer.h), in the middle of the panel and
       on top of it: HitMakoInstall (its main button: install, retry or, once installed, close) and HitMakoSkip */
    struct MakoOffer {
      enum Phase { Offered, Downloading, Installed, Failed };
      bool on = false;
      Phase phase = Offered;
      bool layer = false;      /* MAKO's layer is on the machine: MAKO FG is all that is missing */
      long done = 0, total = 0;   /* bytes, while downloading */
      long megas = 19;
      std::string error;       /* Failed: why, in the interface language */
    };
    MakoOffer makoOffer;
    /* (2.8.2) the plugin picker of the first start (preferencias.cpp, «pickerStart»): a card over the panel with «Lo esencial» and the
       catalogue by groups. Its rows are only what is painted; what each one does is the panel's (prefs::pickerAnswer). HitPickerRow
       (sub = the row), HitPickerMain, HitPickerSkip */
    struct PluginPicker {
      struct Row {
        enum Kind { Heading, Item, Note };
        enum Mark { NoMark, Check, Link };
        Kind kind = Item;
        Mark mark = NoMark;
        std::string name, line;   /* the name and one short line under it (dim) */
        std::string badge;        /* the pill on the right: «Integrado», «Instalado», «50 MB»… */
        std::string action;       /* the words next to the mark: «Descargar», «Descárgalo del desarrollador» */
        bool on = false;          /* the mark is ticked */
        bool active = false;      /* it takes the focus and A */
        bool ok = false, warn = false;   /* the badge in green (installed) or amber (failed, a notice) */
        int percent = -1;         /* a download: -1 none, 0..100 its bar, 101 running without a known size */
        std::vector<std::string> notice;   /* paragraphs under the row (a third party's terms while they are being accepted) */
      };
      bool on = false;
      std::vector<Row> rows;
      std::string title, intro;   /* the card's title and the line under it */
      std::string main, skip;     /* the buttons' words; empty: that button is not there */
      std::string foot;           /* the dim line above the buttons */
    };
    PluginPicker picker;
    bool dlssLive = false;
    /* (2.7.3) where neural rendering acts in the game: the depth-source labels («DLSS», «Nativa») say it when it does. 0 it is not at
       work (or it is on the finished frame) · 1 before DLSS · 2 after DLSS · 3 on both sides (neural_where.h) */
    int neuralAt = 0;
    int preajuste = -1;
    bool menuRendimiento = false;
    /* the normal mode's automatic Focus (experimental branch): the «AI» chip's button on the pill. `focoVisible` shows it
       (converter with the network); `focoAuto` = on: the saliency chooses the screen plane on each scene and Profundidad is
       hidden. `teclasFoco` is the line of keys with changed shortcuts while it is on (empty = the default). */
    bool focoVisible = false;
    bool focoAuto = false;
    /* the normal mode's hub (experimental branch): the chip's button opens its menu (`menuNormal`), with Auto | Manual; in
       Auto the menu shows the computed plane and Salida (`focoPlano` 0..100, `focoSalida` in slider units) */
    bool menuNormal = false;
    int focoPlano = 0, focoSalida = 0, focoAlcance = 100;   /* the reach in hundredths (x2.88 = 288) */
    /* (v1.50) over a video, how much more reach than the rule gives, in percent (0 to reach::kMost): the slider at the foot of
       that menu. -1 = there is none (a game, no network) */
    int reachMargin = -1;
    /* (v1.50) and the head's parallax over a video, in percent of the real geometry (0 to 100): the slider below it; -1 = none.
       (v1.56) both in the OEM mode too, with its own values and up to 200 %; (v1.58) and over a game in the other modes */
    int headParallax = -1, headParallaxMost = 100;
    int parallaxAxes = -1;   // -1 hidden, 0 off, 1 horizontal, 2 both axes.
    bool parallaxSteady = false;
    /* (v1.68) the relief's presets (relief_presets.h): `reliefWhose` = whose they are (relief::Whose; 0 = there are none),
       `reliefPreset` = the set one (-1 = by hand), `reliefStrength` = the strength's slider, in Auto (-1 = there is none) */
    int reliefWhose = 0, reliefPreset = -1, reliefStrength = -1;
    bool reliefTakesParallax = false;   /* a preset pressed changes the parallax too (takesParallax) */
    int focoRelieve = 0;   /* the relief between the eyes Auto gives, in px (quantiles 2..98 %, with the limits) */
    float rendValor[4] = {0.35f, 1.0f, 2.75f, 2.0f};
    std::string teclasRendimiento;
    int hud = 0;       /* 3 = lens and scaler ready · 0 = none */
    int red = 2;       /* which depth network is set: 1 = Samsung's, 2 = the native one */
    bool ratonLibre = false;  /* the mouse goes through the window outside the pill */
    bool redViva = false;  /* there is an open converter (otherwise, the network button turns off) */
    /* Legacy mode: the pill is left only with what that path can touch (the 3D, the output and the rest plane). The network
       button, the converter's depth slider and the notices of the keys that do not exist there drop out. The pill measures
       648 px instead of 824. */
    bool legado = false;
    /* The pill's bottom row: face tracking. Only the viewer shows it (the hub does not track), so the hub's pill does not
       grow. It is not a button: the tracking is not offered to be turned on or off, the pill says which camera the weave is
       being followed with. */
    bool controlOjo = false;
    bool rastreoVivo = false;    /* there is an open camera thread (otherwise, the row comes out off) */
    bool rastreoEstudio = false; /* the camera is the monitor's built-in one: "3D Studio" */
    bool rastreoCara = false;    /* in the last frame there was a face in front */
    std::string rastreoNota;     /* what the camera reports: "sin cara", "sin pose valida"... */
    std::string rastreoRespaldo; /* (3.0.22) a webcam stands in for the monitor's camera: what that one answered */
    bool uncalibrated = false;   /* the camera was not opened because its calibration is missing (rastreoNota says so) */
    std::string rastreoCamara;   /* what the driver announces: "3D Stereo WebCam" */
    /* (v1.13) the box to the left of the pill with the game's FPS. `fpsModo` 1 = with DLSS: «DLSS», the game's and the
       layer's (the depths it sends); 2 = without DLSS, with the network over a game: «Modelo de serie», the game's new
       frames that arrive and the network's maps (in `fpsCapa`); 0 = it does not come out. `fpsCuadro` is the setting */
    float fpsJuego = 0.0f, fpsCapa = 0.0f;
    int fpsModo = 0;
    bool fpsCuadro = true, fpsToggleOn = false;
    /* (v1.18) the FPS monitor's style (Rodolfo: «haz que el visor de fps se vea mas acorde a nuestro estilo, al hub del
       pill, o que se vea cuadrado, modo compacto, o el modo basico, con solo los 3 fps», «si no hay generacion de cuadros
       solo muestra los cuadros del juego en el basico»; `fps_estilo` in serve.conf): 0 = full (the usual list, with what is
       watched) · 1 = like the pill (a bar of its height with the figures in tiles, the main one in the accent's blue) · 2 =
       square (the large figure) · 3 = compact (one line) · 4 = basic (without a title or what is watched: real, generated
       and on screen, or only the game's if no frames are generated) */
    int fpsEstilo = 0;
    /* (v1.17) what was chosen to be watched in the box tile's menu: one row per thing, with its values (the number and its
       unit). With any, the box comes out without a game too (over a video), as «Monitor» */
    struct FilaMonitor {
      std::string rotulo;
      std::vector<std::pair<std::string, std::string>> valores;
    };
    std::vector<FilaMonitor> monitor, previewRows;   /* `previewRows`: the panel's (v1.38) */
    /* (v1.18) MAKO's frame generation and its menu (`menuFg`), like vkDaedalus's (Rodolfo: «que click derecho en el contador de
       fps muestre opciones de generacion de frames, haz lo mismo que vkdaedalus»; since 1.69, at the right edge). What the game's profile says in MAKO's conf.toml (see mako.h) */
    bool menuFg = false;
    /* (v1.69) it comes out of the right edge of the screen (edge_menu.h): whether that edge can be touched now, and at what height
       it was (window pixels; negative, half way up) */
    bool fgEdge = false;
    struct GpuMenu {
      bool available = false, left = false, neural = false, beam = false, viewerOnly = false, shield = false;
      bool split = false, viewerMoved = false, wholeAllowed = false, direct = false;
      bool gamePlugin = false, beamPinned = false, weftFallback = false;
      int weft = 0, model = 0, shader = 0, effects = 0;
      std::string screen, app, output, other, viewerName, gameName, activeWeft, activeNeural, notice;
      bool gameConfirmed = false;
    } gpu;
    float fgEdgeY = -1.0f;
    struct Fg {
      bool outsideOnly = false;   // Independent of the GPU menu, also on single-card systems.
      bool mako = false;          /* MAKO is on the computer */
      bool generador = false;     /* its own model, MAKO FG (mako-fg-host): MAKO's or the one SpatialHub installed */
      bool generadorJuego = true; /* and the running game got it (its MAKO_FG_HOST, or MAKO has its own) */
      /* (v1.18) its installation from the menu (Rodolfo: «offer an install button»): the button comes out without MAKO FG */
      bool instalando = false;
      float avance = 0.0f;        /* 0 to 1 */
      long megas = 19;            /* what it downloads, for the button */
      bool lsfg = false;          /* and Lossless Scaling's (its Lossless.dll in Steam) */
      /* the profile's: 0 = LSFG (lossless-scaling), 1 = MAKO FG (mako-fg); (2.6.17) 2 = Weft, the viewer's own (weft.h), which is
         not in MAKO's profile but in weft_profile.h, with its own switch, multiplier and way of presenting */
      int modelo = 0;
      bool enJuego = false;       /* and its layer, loaded in the game */
      // Simulation markers and matching presents from the game, independent of viewer interpolation.
      float gameSimulationFps = -1.0f, gameOutputFps = -1.0f, gameGeneratedFps = -1.0f;
      std::string exe;             // Local executable. Never populate this from a VM.
      std::string virtualProfile;  // The host viewer's Weft preset for a virtual game.
      const std::string &weftKey() const { return virtualProfile.empty() ? exe : virtualProfile; }
      bool controllerMenu() const { return video || ((mako || modelo == 2) && !weftKey().empty()); }
      bool puesta = false;
      int multiplicador = 2;
      int flujo = 85;             /* % */
      bool rendimiento = false;
      bool mailbox = false;       /* (v1.52) how MAKO presents: ordered FIFO (its default) or Mailbox */
      std::string aviso;          /* the footer: what happened on touching, or why it cannot be done */
      /* (v1.18) what the viewer adjusts by itself (fgauto.h): the flow and performance mode left, or how the test is going.
         The menu no longer asks for them (Rodolfo: «en el de mako solo pregunte la cifra de multiplicacion») */
      std::string automatico;
      /* (v1.18) over a video, the menu is that of the videos' frame generation (fgvideo.h): on or off and its multiplier,
         in serve.conf. Before, MAKO's whole one came out in grey with «Sin un juego debajo» */
      bool video = false, videoPuesta = false;
      int videoMult = 2;
      /* (2.6.17) the videos' engine (`fg_video_modelo` of serve.conf): 0 = MAKO FG, 1 = Weft; and how the viewer presents Weft's
         frames over a video (`fg_video_presentacion`): FIFO or Mailbox */
      int videoModelo = 0;   /* (3.0.12) 2 = «Automático» (Weft), the default */
      bool videoMailbox = false;
      /* (2.6.17) Weft's third way of presenting, FIFO just in time (fg_pacing.h, JustInTime): over a game and over a video. It goes
         before `mailbox` and `videoMailbox` when both are set */
      bool jit = false, videoJit = false;
      /* (2.6.17) this screen is a CRT (under 100 Hz, or 4:3): Weft fills to its refresh, always, and there is no multiplier or way
         of presenting to choose (fg_pacing.h) */
      bool fillRefresh = false;
      /* (2.6.17) on the other screens, what Weft's output keeps to, if chosen (off by default): 0 = the multiplier, 1 = a frame
         for each refresh of the screen, 2 = for one refresh in two. Over a game (weft_profile.h) and over a video (`fg_video_objetivo`) */
      int objetivo = 0, videoObjetivo = 0;
      int adaptiveFps = 0, videoAdaptiveFps = 0, defaultAdaptiveFps = 0;
      weftneural::Profile neural, defaultNeural;
      bool neuralExpanded = false;
      int neuralWidth = 0, neuralHeight = 0;    // Size of the original supplied to the viewer
      /* (v1.18) and the videos' upscaling (reescala.h; Rodolfo, with the menu over a video: «si se puede que tambien
         se puedan reescalar los videos desde aqui»): on or off, and what it is doing («1080p → 2160p») */
      bool reescala = false;
      std::string reescalaDicho;
      int reescalaFinal = 0;      /* (v1.23) its final resolution: 0 screen, 1 1080p, 2 1440p, 3 4K, 4 6K, 5 8K */
      float enPantalla = 0.0f;    /* the frames that reach the viewer per second, generated ones included */
      /* (v1.18) what the counter counts, below MAKO (Rodolfo: «you can see what are the generating frames»): per second,
         the game's frames and the generated ones; 0 = without a counter */
      float reales = 0.0f, generados = 0.0f;
      bool medida = false;        /* (v1.38) the count is there, even at zero (a paused game): the rows stay */
      /* (v1.18) the game's frame time chosen in what is watched: without DLSS, the box also says real, generated and on
         screen (Rodolfo: «enabling game frame time also implies that non dlss model counter show real, generated and on
         screen») */
      bool tiempoCuadro = false;
      /* (v1.27) the pacing (mako::Perfil::adaptativa), the refresh of the session's screen and whether the game goes inside
         gamescope: fixed and inside gamescope, the menu says how many real frames MAKO leaves the game at */
      bool adaptativa = false, enGamescope = false;
      float hzPantalla = 0.0f;
      /* (v1.27) how the game presents, from its layer: its swapchain's VkPresentModeKHR, or -1 if not known (2 and 3 are
         FIFO) */
      int modoPresenta = -1;
      /* (2.6.17) what the running game was launched with (launch_decision.h, read from its environment): why MAKO's or Lossless
         Scaling's generation cannot be turned on in it as it runs (launchdecision::Blocked: 0 = it can, 1 = it was launched
         without MAKO's layer, 2 = it presents through gamescope's WSI layer, where MAKO never goes), and whether Neural Forge
         is in it. Choosing «in the game» is then kept for the next launch */
      int blocked = 0;
      bool launchNeuralForge = false;
      /* (3.2.18) a generator chosen with the game open (fg_next_launch.h). What the viewer finds of the running game: its Steam
         appid, its process and when it started, how many bits it is, whether its gamescope was started with HDR, and whether MAKO
         has a layer for 32-bit games. And what the menu says of the choice: `pendingWhy`, why MAKO's or Lossless Scaling's
         generation waits for the next launch (fgnext::Why; 0 = nothing waits); `never`, it cannot run in this game at all (its
         button in grey); `weftKeeps`, Weft goes on generating until the game closes; `heldHdr`, the game's HDR was turned off for
         it and comes back by itself; `closeArmed`, «Cerrar y aplicar» was pressed once and waits for the second press */
      std::string appid;
      long gamePid = 0;
      long long gameStart = 0;
      int bits = 0;
      bool gamescopeHdr = false, mako32 = false;
      int pendingWhy = 0;
      bool never = false, weftKeeps = false, heldHdr = false, closeArmed = false;
      /* (2.6.17) Weft at work, for the menu's «Ahora»: the frames that come from the game or the video per second, the ones
         Weft makes, what each one costs the card (milliseconds; 0 = not measured), and, presenting just in time, the margin it
         keeps (milliseconds) and the refreshes it had to repeat. `weftLive`: it is generating now */
      float viewerLatencyMs = -1.0f;  /* source timestamp to confirmed presentation */
      float screenTotal = -1.0f;   /* Confirmed viewer FPS, including when the input has native frame generation. */
      bool screenConfirmed = false;   /* measured from compositor presentation feedback */
      // FPS overlay sampled together with the visible pictures, independent
      // of the two-second Weft settings poll and the decoder's nominal rate.
      float videoInput = -1.0f;
      float weftProduced = -1.0f, weftInterpolated = -1.0f;
      bool videoWeft = false;
      bool weftLive = false, weftJit = false;
      float weftReal = 0.0f, weftMade = 0.0f, weftCost = 0.0f, weftMargin = 0.0f;
      /* (2.7.x) what makes a choice do nothing now, said in the menu: ShaderBeam paints a CRT frame over several refreshes and
         keeps FIFO (Mailbox is not used); just in time has stood down and goes as plain FIFO; and the distinct pictures
         presented per second (real and generated), which the screen's refresh caps */
      bool beamHoldsFifo = false, weftJitDown = false;
      bool beamOn = false;   /* ShaderBeam reserves extra refreshes */
      float weftShown = 0.0f;
      int weftMisses = 0;
      /* (3.0.12) the defaults (fg_defaults.h): the game has a line of its own (`propio`), which scope the menu edits (0 this game,
         1 «Juegos (por defecto)»), and the games' default on this monitor: its model (0 Automático, 1 Weft, 2 MAKO FG, 3 LSFG), power,
         multiplier, presentation (0 FIFO, 1 Mailbox, 2 just in time) and target (0 to 3). And the adaptive target at work: the
         generated share and the multiplier it is at */
      bool propio = false;
      int scope = 0;
      int defModel = 0, defMult = 2, defPresent = 0, defTarget = 0;
      bool defOn = false;
      float weftShare = -1.0f;
      int weftAdaptiveMult = 0;
    } fg;
    /* (v1.40) the viewer's own FPS box, read by the panel from `estado` for the preview: `on` = a session is showing it;
       without one, `mode` says which sample to draw (2 over a game, 3 over a video) */
    struct FpsLive {
      bool on = false, pill2D = false;
      int mode = 2;
      float game = 0.0f, layer = 0.0f, scale = 0.0f;
      Fg fg;
    } previewLive;
    /* (v1.14) in the Juegos tab, in the middle of the panel's footer: the Steam parameter for DLSS's depth and its Copiar
       button (Rodolfo: «el parametro ahi, por el centro»). `pieParametro` empty = it does not come out. Just copied
       (`pieCopiado`), the button says `pieCopiadoTexto` for a moment; `pieAyuda`, on hovering */
    std::string pieParametro, pieCopiar, pieCopiadoTexto, pieAyuda;
    bool pieCopiado = false;
    /* (v1.16) instead of the Copiar button, a checkbox (`pieValor`) with `pieParametro` next to it: ODYSSEYVK=1 for all the
       games, in Juegos' footer; its reminder (`pieAyuda`) only on hovering (Rodolfo: «put a reminder to enable the option
       either per game or globally for DLSS depth, show it only after hovering, place the option there for the global
       setting») */
    bool pieInterruptor = false, pieValor = false;
    /* (3.1) also in Juegos' footer: an icon and a number with its two arrows, the wait without touching anything before the covers
       float to the front (seconds, 0 = never; `pieEsperaTexto` is what it says, «Nunca» or «30 s»). The arrows, the wheel over it and
       the controller's left and right take a step: HitPanelEspera, `sub` 0 down, 1 up */
    bool pieEsperaOn = false;
    int pieEspera = 0;
    std::string pieEsperaTexto, pieEsperaAyuda;
  };

  enum Hit {
    HitNone = 0,
    Hit3D,             /* the 3D's ON/OFF switch */
    HitDepth,
    HitPopout,
    HitRed,
    HitAskSbs,
    HitAskTop,
    HitAskFlat,
    HitAskConv,
    HitAskDont,
    HitAskClose,
    HitAskAyuda,       /* the card's "?": it sends nothing, it only changes the text on hovering */
    HitAskActualizar,  /* the update's card (v0.95): install, later, do not say it again */
    HitAskLuego,
    HitAskNoAvisar,
    HitRecordar,       /* the pill's «do not ask again» checkbox */
    HitModoNormal,     /* the pill's two icon buttons: normal video ... */
    HitModoDividido,   /* ... split video ... */
    HitModoSuave,      /* ... and softened split video (v0.83) */
    HitEngranaje,      /* the pill's gear: opens the settings panel */
    HitP2dCerrar,      /* (v1.18) the pill without 3D: its cross, */
    HitP2dEfectos,     /* the effects switch */
    HitP2dRend,        /* ShaderHub's image-based depth mode */
    HitP2dFg,          /* and the frame generation: turning it on or off, */
    HitP2dFgMenos,     /* one multiplier less */
    HitP2dFgMas,       /* or one more */
    HitPreajuste1,     /* the three presets of the bolt's menu (experimental branch) */
    HitPreajuste2,
    HitPreajuste3,
    HitRendimientoMenu,   /* the bolt's button: opens and closes its menu */
    HitFocoAuto,          /* the normal mode's «AI» chip button: opens and closes its menu */
    HitNormalAuto,        /* its menu: Auto (automatic plane and Salida) ... */
    HitNormalManual,      /* ... or Manual (Profundidad and Salida by hand) */
    HitRendMezcla,        /* the four sliders of the bolt's menu */
    HitRendFuerza,
    HitRendAlcance,
    HitRendParalaje,
    HitRendFondo,         /* inside the bolt's menu, over nothing clickable */
    HitPanel,          /* inside the settings panel, over nothing clickable */
    HitPanelCerrar,
    HitPanelActualizar,   /* el boton de la actualizacion, junto al aspa (v0.95) */
    HitPanelIdioma,       /* el boton del idioma (v1.07): abre y cierra la lista */
    HitPanelIdiomaOpcion, /* un idioma de la lista: `sub` = cual (idioma::Lengua) */
    HitPanelFijar,        /* el pin junto al nombre: fijar el panel encima (rama experimental) */
    HitPanelPinPestana,   /* (v1.18) el pin de una pestana: `sub` = cual. Esa se abre de entrada */
    HitPanelRaya,         /* (v1.23) la raya de una vista previa: se arrastra */
    HitPanelBack,         /* (v1.77) the way back to Juegos, before the card's title */
    HitPanelPage,         /* (2.2) a button beside a tab's title that opens Efectos or Fondos: `sub` = its place in State::pageButtons */
    HitPanelDebugView,    /* (3.1) «Vista de depuración» at the right of the 3D page's title */
    HitPanelWidth,        /* (v1.79) an edge of the interface, to make it wider or narrower: `sub` = 0 left, 1 right */
    HitPanelTabMoved,     /* (v1.86) a tab was let go in another place: `item` = its number, `sub` = the place among those seen */
    HitPanelTileMoved,    /* (v1.79) an option was let go in another place: `item` = which one, `sub` = where */
    HitPanelEdge,         /* (v1.76) the button under the strip: scrolling with the mouse near the edges, on and off */
    HitPanelLetters,      /* (v1.74) the strip of letters outside Juegos' list */
    HitPanelScroll,       /* (v1.61, Noa3's PR #5) the bar on the right: it is dragged with the left button */
    HitPanelError,        /* (v1.18) el boton de abajo a la izquierda del marco: informar de un error (informe.h) */
    HitPanelPantalla,     /* (v1.18) una pantalla de la barra de arriba: `sub` = cual (State::pantallas) */
    HitPanelFull3d,       /* (2.0) Full 3D mode's switch, in the top bar */
    HitPanelPuerto3D,     /* (v1.18) «Portar el 3D de este monitor», junto al de informar de un error */
    HitPanelRedimensionar, /* la esquina de abajo a la derecha: cambiar el tamano del panel (rama experimental) */
    HitPanelModoRed,      /* el interruptor AI | Rendimiento: `sub` 0 = AI (con la red), 1 = Rendimiento (sin red) */
    HitModoRed,           /* (v1.12) el mismo interruptor, en la pastilla del video: pasa al otro extremo en marcha */
    HitPeli,              /* (v1.18) el boton «Movie Mode» de la pastilla */
    HitOemPill,           /* (v1.48) the OEM mode's pill, and its notice: yes, no, and the rest of its box */
    HitOemYes,
    HitOemNo,
    HitOemBox,
    HitReach,             /* (v1.50) the margin of reach over a video */
    HitHeadParallax,      /* and the head's parallax over it */
    HitHeadCalClose,      /* (3.2.7) the way back from the head calibration, on screen */
    HitReliefPreset1,     /* (v1.68) the relief's three presets, and its strength */
    HitReliefPreset2,
    HitReliefPreset3,
    HitReliefStrength,
    HitPanelPestana,   /* `sub` = cual */
    HitPanelTitulo,    /* la cabecera: arrastrandola se mueve el panel (v0.86) */
    HitPanelItem,      /* `item` = que fila; `sub` = que opcion (o 1 = el aspa de quitar); `frac` = deslizador */
    HitPanelCopiar,    /* (v1.14) el boton Copiar del pie de la pestana Juegos: el parametro de Steam */
    HitPanelEspera,    /* (3.1) the covers' wait in Juegos' footer: `sub` 0 = down, 1 = up, 2 = the number (the controller's target) */
    HitPanelTesela,    /* (v1.16) una tesela chica de los lados: `sub` = cual (State::teselas) */
    HitPanelVolver,    /* (v1.16) la flecha de volver a la pastilla, junto al aspa */
    HitPanelStore,     /* (1.98) a store's icon next to Juegos' title: `sub` = its place in State::stores */
    HitMakoInstall,    /* (1.98) the MAKO FG offer (State::MakoOffer): its main button, the other one and the rest of the screen */
    HitMakoSkip,
    HitMakoBox,
    HitPickerRow,      /* (2.8.2) the first start's plugin picker (State::PluginPicker): a row (sub), its two buttons and the rest */
    HitPickerMain,
    HitPickerSkip,
    HitPickerBox,
    HitFull3dHint,     /* (2.2) the card of the hint inviting to try Full 3D mode (State::full3dHint): a click closes it */
    /* (v1.18) the frame generation: the menu, and its options: row * 8 + the option, from HitFgOpcion0. Row 5 is the button that
       installs MAKO FG. (v1.69) the FPS box is only looked at: the menu comes out of the right edge of the screen.
       (2.6.17) kFgRows rows: row 7 is where the frames are generated (0 = in the viewer, Weft; 1 = in the game, MAKO FG or LSFG) */
    HitFgFondo,
    HitFgOpcion0,
    HitFgOpcionFin = HitFgOpcion0 + 127,   /* 16 rows of 8 including the four GPU rows */
    HitEffectsEditor,
    HitFpsToggle,
    HitPoseCapture,
    HitSettingsFaded,   /* (3.0.56) a row of a section out of focus in Ajustes' list: `sub` = the section (its place in the index) */
    HitPanel2D,         /* (3.1) the 2D mode's switch, under a lens monitor's chip with Full 3D's */
    HitPanelUnpin,      /* (3.1) a pinned tab's ✕: `sub` = the tab */
    HitPanelWindowMode, /* (3.1) the title bar's pill: `sub` 0 the window, 1 the whole screen */
    HitPanelResize,     /* (3.1) the window's edges and corners: `sub` = panelwindow::Edge bits */
    HitPanelTileDrop,   /* (3.1) a category's tile let go on the tab row: `item` = its row, `sub` = the tab it goes before (-1: the end) */
    HitPanelTabsSide,   /* (3.1) the tab row taken to another edge: `sub` = pinnedtabs::Side */
    HitPanelShaderHub,  /* (3.2.14) ShaderHub's switch, under the chip of a monitor without 3D */
    HitPanelTabBand,    /* A tab placed in a horizontal band: item = tab, sub = following tab, frac = side. */
    HitPanelKey,        // Index of a key in padKeys, or -1 to cancel the field.
    HitParallaxOff,
    HitParallaxHorizontal,
    HitParallaxBoth,
    HitParallaxSteady,
    HitPanelConsole, HitConsoleTile, HitConsolePage, HitConsoleKey, HitConsoleLetter,
    HitExpandPill,
    HitShelfTurn,      // An arrow at either end of the favourites row: sub = -1 back, 1 on.
    HitPanelStoreSync,
    HitShelfMenu,
    HitLayoutAction,
  };

  /* ---- atlas (built once on the CPU and uploaded as R8) ---- */
  bool buildAtlas(std::string *err);
  const std::vector<uint8_t> &atlasPixels() const { return atlas_; }
  int atlasW() const { return aw_; }
  int canvasW() const { return W_; }   /* (3.0.14) the last frame's canvas, in pixels */
  int canvasH() const { return H_; }
  int atlasH() const { return ah_; }
  bool hasText() const { return hasText_; }

  /* ---- visible state ---- */
  State &state() { return st_; }
  const State &state() const { return st_; }
  void setInfo(const std::string &s) { info_ = s; }
  /* text of the notice: by default the official application's; the service puts here the title of the film going full
     screen */
  void setAskText(const std::string &titulo, const std::string &cuerpo) {
    askTitulo_ = titulo;
    askCuerpo_ = cuerpo;
  }

  /* ---- the overlay's frame and mouse hit tests ---- */
  /* altoLogico: the screen's height in logical points (the ones the desktop sees). Used by the hub's card, which lives on
     the desktop: with the panel at 150 % it is 1440 and not the physical 2160. The viewer does NOT pass it: when the panel
     goes into 3D mode it stays at scale 1 and there the pill is drawn in physical pixels, so it measures the same with the
     panel in 2 or in 3. setScale leaves the size fixed by hand (Ctrl+Shift+7 / 8 in the viewer, --ui-scale at
     start-up). */
  bool setOpeningHints(double age, bool game, bool repeatVideo);
  void begin(int w, int h, float altoLogico = 0.0f);  /* cleans and computes the layout */
  void setScale(float s) { scUser_ = s; }             /* 0 = automatic size */
  float scale() const { return sc_; }
  const std::vector<HudVertex> &vertices() const { return v_; }
  int vertexCount() const { return (int)v_.size(); }
  // Measured size in virtual points, including optional controls.
  float panelW() const { return panelW_; }
  float panelH() const { return panelH_; }
  Hit hit(float mx, float my) const;
  hudlayout::Layout layout = hudlayout::defaults;
  hudlayout::Editor layoutEditor;
  void dragTo(Hit which, float mx, float my);
  void dragTo(Hit which, float mx);    /* dragging over a slider */
  void toggle3D();
  void toggleOverlay();
  // Passive reveals stay small until one click. Explicit commands and the controller open all controls.
  enum class PillEntry { Direct, Pointer, Startup };
  void showOverlay(PillEntry entry = PillEntry::Direct) {
    st_.overlayOn = true;
    pillPreview_ = entry != PillEntry::Direct;
  }
  bool previewingPill() const {
    return pillPreview_ && st_.overlayOn && !st_.pad && !st_.legado && !st_.menuNormal && !st_.menuRendimiento &&
           !st_.panel && !st_.ask && !st_.oemAsk;
  }
  void nudgeDepth(int delta);
  void nudgePopout(int delta);
  /* the mouse arrives in the window's real pixels and is taken to the virtual space */
  void setDepthThumbnail(const std::vector<uint8_t> &gray, int w, int h, const std::string &status);
  // The desktop depth layer's map, already in its palette (RGBA).
  void setDepthImage(std::vector<uint8_t> rgba, int w, int h);
  void setMouse(float x, float y);
  void restoreMouse(float x, float y) { if (!waitForMotion_) setMouse(x,y); }
  void resetPanelMotion();
  bool stripSide();   /* (v1.77) the strip of letters goes to the side the mouse is nearer to; true if it changes */
  bool interactive() const { return st_.overlayOn || st_.ask || st_.oemAsk; }
  bool oemAskBounds(float *x, float *y, float *w, float *h) const;   /* (v1.48) for the input region */

  /* Useful area of the window: what is under the pill keeps drawing video. */
  bool overlayVisible() const { return st_.overlayOn; }
  // The viewer tracks the Back guide even when a separate Wayland surface draws it.
  bool pillAcceptsOutsideClick(pad::GameGuideView gameGuide) const {
    return st_.overlayOn && !st_.ask && !st_.menuFg && !st_.pad && gameGuide == pad::GameGuideView::Hidden;
  }
  /* (v1.17) the game's FPS box in sight (it comes out even if the pill is hidden) */
  bool cuadroFps() const { return st_.fpsCuadro && (st_.fpsModo != 0 || !st_.monitor.empty() || st_.fg.medida || st_.fg.reales > 0.5f); }
  /* (v1.18) where the frame generation menu was left (window pixels), for the input region. (v1.69) and the strip of the right edge
     that brings it out; the box no longer: the clicks go through it */
  bool menuFgBounds(float *x, float *y, float *w, float *h) const;
  bool fgStripBounds(float *x, float *y, float *w, float *h, bool left = false) const;
  bool onFgStrip(float mx, float my, bool left = false) const;
  bool onFgMenu(float mx, float my) const;
  bool onControls(float mx, float my) const;
  template<class Add> void rotatedInput(bool drawer, float kx, float ky, Add add) const {
    hudlayout::inputBands(drawer ? menuFg_ : controlBounds(), drawer ? drawerMap_ : controlMap_,
                          sc_/kx, sc_/ky, add);
  }
  /* it is out, or still on its way in */
  bool fgMenuShown() const { return st_.menuFg || fgShown_ > 0.0f; }
  /* (2.6.17) whether that option of the frame generation menu does something (aplicarFg's row and option): one in grey does not */
  bool fgOptionEnabled(int row, int option) const { return row >= 0 && row < kFgRows && option >= 0 && option < 8 && fgCan_[row][option]; }

  /* Square taken by the notice / the pill in the current layout, in the window's real pixels (the same the vertices carry).
     The Wayland overlay uses it to trim its window exactly to that corner. */
  bool askBounds(float *x, float *y, float *w, float *h) const;
  /* the same for the settings panel, and `flotanteBounds` gives whichever of the two is up (the panel rules): it is the box
     the Wayland layer trims */
  bool panelBounds(float *x, float *y, float *w, float *h) const;
  bool passEditorBounds(float *x, float *y, float *w, float *h) const;
  bool followColumnPointer(float fraction);
  bool floatingColumns() const { return st_.panel && st_.marco && !st_.windowLayout() && enColumna(); }
  /* (v1.23) the area of the preview's line (in real pixels), for the input region; the kind of view that is on (0 effects,
     1 depth, 2 upscaling; -1 none); and taking the line to where the mouse is */
  bool rayaBounds(float *x, float *y, float *w, float *h) const;
  int vistaClase() const { return !(st_.vistaEfectos && st_.vistaEnVivo) ? -1 : st_.vistaHaz ? 3 : st_.vistaReescalado ? 2 : st_.vistaProfundidad ? 1 : 0; }
  /* (v1.25) the right edge of the panel's column with a preview on, in parts of the canvas */
  float vistaOrilla() const { return lienzoW_ > 0.0f ? rayaIzq_ / lienzoW_ : 0.0f; }
  void arrastraRaya(float mxa);
  bool movePreviewSplit(float delta);
  /* (v1.61) the panel's bar on the right: how much has to be taken off when it is taken (the distance between the click and the
     beginning of the thumb), and the list goes to the mouse's height */
  float agarreScroll(float mya) const;
  void arrastraScroll(float mya, float agarre);
  bool flotanteBounds(float *x, float *y, float *w, float *h) const {
    if (st_.desktopDepthView) {
      *x = *y = 0.0f;
      *w = (float)W_, *h = (float)H_;
      return W_ > 0 && H_ > 0;
    }
    return st_.panel ? panelBounds(x, y, w, h) : askBounds(x, y, w, h);
  }
  /* The hit with its details: which row of the panel, which part of it and where the slider is. */
  Hit hitDetalle(float mx, float my, int *item, int *sub, float *frac) const;
  /* dragging the slider of row `item`: the fraction that x of the mouse corresponds to */
  float fracDeslizador(int item, float mx) const;
  /* the mouse wheel over the panel's list (positive = down) */
  void correr(float cuanto);
  /* (v1.18) the effects preview of the last drawing, in fractions of the canvas: where the viewer paints the game and the x
     of the line (without effects to the left, with them to the right); false if there is none */
  bool vistaPantalla(float *x, float *y, float *w, float *h, float *corte) const;
  /* (v1.18) dragging an effect (State::moviendoFila): the place it would fall in with the mouse where it is, counting only
     the `arrastrable` rows (0 = the first); -1 if nothing is being dragged */
  int destinoFila() const;
  /* (v1.18) with the mouse over a scroll button of a grouped drop-down: scrolls it for `dt` seconds (it starts slowly and
     speeds up a little: from ~140 to ~320 points per second in 1.5 s). True if it moved: it has to be repainted */
  bool autodesplazar(float dt);
  static constexpr int kGamesRow = 100000;   /* (v1.89) a row of Juegos' half: this, plus its place in State::games */
  bool overGames() const { return gamesHalf_.on && gamesHalf_.card.inside(mx_, my_); }
  float pointerX() const { return mx_; }
  float pointerY() const { return my_; }
  bool autodesplazando() const;
  /* (v1.72) Juegos: how fast its list is going by itself, with the mouse near its top or its bottom (edge_scroll.h); 0 = still */
  float edgeSpeed() const;
  /* (v1.79) an edge of the interface is taken and dragged; an option is taken, and the place it would fall in (window pixels) */
  void grabEdge(int side, float mx);
  void dragEdge(float mx);
  float contentWidth() const { return contentW_; }
  void grabTile(int k, float mx);
  int tileSlot() const;
  /* (v1.86) the tab at that point (its number, also in grey; -1 = none), taking it, and the place it would fall in */
  int tabAt(float mx, float my) const;
  void grabTab(int i, float mx, float my);
  int tabSlot() const { return tabFall_; }   /* (3.1) where the tab in the hand falls among the others, as last drawn */
  /* (3.1) the tab row managed by dragging (pinned_tabs.h): what letting go now would do (a pinnedtabs::Drop), the tab a tile brought onto
     the row goes before (-1: the end), the row's edge, whether a point is on the row's ground, and taking a tile or the row */
  int tabDrop() const { return dropNow_; }
  int dropBefore() const { return dropBefore_; }
  int dropBand() const { return dropBand_; }
  int tabSide() const { return tabSide_; }
  bool tabBox(int i, float *x, float *y) const {   /* a tab's middle, in the window's pixels (false: not in sight) */
    if (i < 0 || (size_t)i >= panelPestanas_.size() || panelPestanas_[(size_t)i].w <= 0.0f) return false;
    const Rect &box = panelPestanas_[(size_t)i];
    if (x) *x = (box.x + 0.5f * box.w) * sc_;
    if (y) *y = (box.y + 0.5f * box.h) * sc_;
    return true;
  }
  bool onTabRow(float mx, float my) const {
    return st_.panel && st_.marco && tabRow_.w > 0.0f && tabRow_.inside(mx / sc_, my / sc_);
  }
  void grabCard(int item, float mx, float my);
  const std::vector<int> &tabsSeen() const { return tabsSeen_; }
  /* (v1.74) the strip of letters: the list goes to the one at that height (window pixels). (3.0.56) `mx` on pressing (window pixels): which
     strip it was, with Juegos in its half; while dragging, the same one. Ajustes' index follows the pointer between its sections too */
  void toLetter(float my, float mx = -1.0f);
  /* (3.0.56) LB and RB in Ajustes: the section before or after the one in sight comes to the top (going round), and the ring to its first
     control; false when Ajustes has no index */
  bool settingsStep(int dir);
  /* (3.0.56) section k (its place in the index) to the top, as a click on its icon: a click on a faded row of it */
  void settingsFocus(int k);
  void padIntoSection(const std::string &key);
  double edgeAt_ = -1.0;   /* (v1.73) when it last ran */
  /* How much a label measures with the interface's font: to check that a button's text fits its box without looking at the
     screen (with the letters badly measured the labels left their frame). */
  float mideTexto(const std::string &s, float px) const { return textWidth(s, px); }
  /* box of the network button: the debugging (ODYSSEY_GOLPE=red) uses it to press it without a mouse */
  bool redBounds(float *x, float *y, float *w, float *h) const {
    if (btnRed_.w <= 0.0f) return false;
    if (x) *x = btnRed_.x;
    if (y) *y = btnRed_.y;
    if (w) *w = btnRed_.w;
    if (h) *h = btnRed_.h;
    return true;
  }
  bool pillBounds(float *x, float *y, float *w, float *h) const;
  bool poseCaptureBounds(float *x, float *y, float *w, float *h) const;
  /* ---- (1.98) the controller (gamepad.h, pad_focus.h) ----
     What it can go to: the boxes the mouse hits, built from the same ones as hit() and hitDetalle() after each `begin`, each with
     what a click there gives. `group`: 0 the pill, 1 its open menu, 2 the frame generation one at the edge, 3 the card or a
     notice; in the panel, 10 the tabs and the header, 11 the list, 12 an open list of options */
  struct PadTarget {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;   /* virtual points */
    Hit hit = HitNone;
    int item = -1, sub = 0;
    bool slider = false;
    int group = 0;
  };
  std::vector<PadTarget> padTargets() const;
  /* the one with the focus in the last `begin` (false if there is nothing to go to) */
  bool padCurrent(PadTarget *t) const;
  /* (3.1) with the controller: whether A held on that target picks it up (a tab in the row, a tile that can go in it), and the step of the
     pointer that carries it, for a D-pad press (dx, dy; 0, 0 a nudge past the drag's threshold), in virtual points */
  bool carriable(const PadTarget &t) const;
  void carryStep(int dx, int dy, float *x, float *y) const;
  /* the focus to the first control, leaving out the ones that close (a cross first would close the hub with A) */
  void padHome();
  /* a direction: the nearest control that way. In the panel's list, past the last one in sight it goes on to the next row and
     scrolls to it. False if it did not move */
  bool padMove(int dx, int dy);
  /* LB / RB: to the next or the previous part (the pill, its menu, the frame generation menu) */
  bool padGroup(int dir);
  bool padFocusFrameGeneration();
  /* left / right on a slider of the pill or its menus: one step; true if the value changed. In the panel, `frac` gets where its
     click has to go (the panel applies it) */
  bool padSlide(int dir, float *frac = nullptr);
  /* (1.98) the panel's list `by` points down (up if negative), with the triggers: the ring stays where it is on the screen and the focus
     goes to what passes under it */
  void padScroll(float by);
  /* LB / RB in the panel: the tab next to the open one, as they are seen (-1 if there is none that way) */
  int padTab(int dir) const;
  /* (1.98) Juegos' carousel: the box it goes in (the list's, without the strip of letters; canvas points), and the focus on a row of the
     list, scrolled into view (the game that was in front, on going back to the grid) */
  bool padCarouselBox(float *x, float *y, float *w, float *h) const;
  void padFocusRow(int item);
  void padOrderFocus(int item, int sub);
  /* (v1.72) the box, in window pixels, of the cover of row `item` (Juegos) in the last painting, if its middle is in sight */
  bool librarySplit() const { return desktophome::split(panelCuerpo_.w, panelCuerpo_.h); }
  bool shelfShown() const { return st_.unifiedGames && desktophome::shelved(panelCuerpo_.w, panelCuerpo_.h, !st_.library.shelf.empty()); }
  bool coverBox(int item, float *x, float *y, float *w, float *h) const {
    for (const auto &c : coverBoxes_)
      if (c.first == item) {
        *x = c.second.x * sc_, *y = c.second.y * sc_, *w = c.second.w * sc_, *h = c.second.h * sc_;
        return true;
      }
    return false;
  }

  /* ---- (v1.18) the animations ----
     Rodolfo: «crea animaciones discretas y elegantes para todo elemento de la interfaz que consideres apropiado, como por
     ejemplo una inclinacion de las tarjetas de juego hacia la posicion del mouse».
     The interface is remade whole on each `begin`; what is animated is a named number (a row's highlight, a switch's knob,
     a cover's tilt) that on each `begin` gets closer to where it has to be, according to the time since the previous one.
     The first time it is seen, it is born in place: a single `begin` (a dump, the service's card) paints the usual. They
     are only animated if whoever shows the interface asks for it (`animaciones(true)`): it has to paint again while
     `animando()` says something is on its way. */
  void animaciones(bool si) { animar_ = si; }
  /* everything starts again from where it is born: for a surface that goes away and comes back without painting in between */
  void forgetAnimations() { anims_.clear(), animando_ = false; }
  bool conAnimaciones() const { return animar_; }
  bool animando() const { return animar_ && animando_; }
  /* the clock by hand, in seconds (the tests: `ctl hud` with ODYSSEYVK_HUD_ANIMA); negative, the real one */
  void relojDePrueba(double t) { relojPrueba_ = t; }
  /* the room the circular launcher has to move in, in points, as last laid out (padlauncher::movePosition) */
  void padLauncherTravel(float *w, float *h) const { *w = padLauncherTravel_[0], *h = padLauncherTravel_[1]; }
  /* and what it covers: its centre and radius as fractions of the screen (padlauncher::Area) */
  void padLauncherArea(float *x, float *y, float *radius) const {
    *x = padLauncherArea_[0], *y = padLauncherArea_[1], *radius = padLauncherArea_[2];
  }
  /* the mouse over something that follows it even if it does not change place (a cover, which tilts towards it): it has to
     be repainted */
  bool ratonVivo(float mx, float my) const;
  /* What changed since the last painting, in window pixels (the vertices'): the box enclosing every square or cover that
     was not the same. False if nothing changed. Whoever paints on the CPU (the Wayland layer) repaints only that box:
     MEASURED on 4K, the whole panel costs ~19 ms and a tilting cover, less than 1. The first time, or after
     `olvidaPintado`, it is the whole window. It notes the current one as painted. */
  bool zonaCambiada(float *x, float *y, float *w, float *h);
  /* (v1.18) the full-screen panel with its veil: what is behind is seen through, darkened. Only there is it worth asking
     the compositor to blur it (the card at the edge, the preview's column and the desktop window are almost opaque: the
     blur would not be seen and would cost the same) */
  bool fondoVelado() const { return st_.panel && st_.marco && !st_.windowLayout() && !enColumna(); }
  /* the panel in a column on the left, with something to see on the rest of the screen: a preview, the debug view or the HDR test */
  bool enColumna() const { return st_.neuralPassEditor || st_.depuracion || st_.vistaEfectos || st_.hdrTest || st_.vistaFondos; }
  /* (2.2) a tab that lives in that column (Efectos, Fondos): at its top, the way back to the hub and its name */
  bool paginaEnColumna() const { return st_.marco && !st_.windowLayout() && ((st_.pestana == 5 && (st_.vistaEfectos || st_.neuralPassEditor)) || (st_.pestana == 6 && st_.vistaFondos)); }
  /* (2.2) Efectos and Fondos: pages that are opened by a button, not tabs of the bar */
  static bool isPage(int tab) { return pinnedtabs::quickPage(tab); }
  /* (3.1.2) the edge the page in sight docks to (pinnedtabs::Side as an int): the tab row's when its chip opened it, the left otherwise */
  int pageDock() const;
  /* what the way back says: «Juegos» from a cover, or the tab a page was opened from; empty, none */
  std::string backLabel() const;
  // The favourites row, a jacket at a time: `by` jackets on (or back). False at the end of a row that does not go round.
  bool shelfTurn(int by);
  int shelfAt(float x, float y, desktophome::ShelfPoint &point) const;
  // The wheel over that row turns it instead of the page. False when the page should take it.
  bool shelfWheel(float by);
  // Whether that tab is on the row, on any of its edges.
  bool tabInRow(int tab) const {
    for (const auto *band : {&st_.ordenPestanas, &st_.topTabs, &st_.bottomTabs, &st_.leftTabs})
      if (std::find(band->begin(), band->end(), tab) != band->end()) return true;
    return false;
  }
  /* (v1.18) what the interface rises when it starts appearing, in window pixels (the frame's 90 points, at its scale): the
     same dibujaPanel uses for `desplazY_`. Valid after a `begin` */
  float subidaAparicion() const {
    if (stationaryPanel_) return 0.f;
    const float vw = (float)W_ / sc_, vh = (float)H_ / sc_;
    const float s = st_.marcoVentana ? 1.0f : std::max(0.5f, std::min(1.0f, std::min(vw / 1280.0f, vh / 720.0f)));
    return 90.0f * s * sc_;
  }
  void olvidaPintado() { pintado_.clear(), hayPintado_ = false; }
  /* box of the pill's checkbox, in real pixels (for the test and for ODYSSEY_GOLPE) */
  bool recordarBounds(float *x, float *y, float *w, float *h) const {
    if (chkRecordar_.w <= 0.0f) return false;
    if (x) *x = chkRecordar_.x * sc_;
    if (y) *y = chkRecordar_.y * sc_;
    if (w) *w = chkRecordar_.w * sc_;
    if (h) *h = chkRecordar_.h * sc_;
    return true;
  }
  /* The vertices of the last `begin` painted on the CPU on a width x height canvas whose origin is at (ox, oy) of the
     window. It outputs floating point RGBA, colour already multiplied by opacity. */
  void pintarCpu(float ox, float oy, int ancho, int alto, std::vector<float> &acum) const;
  bool videoPreviewsChanged();
  int videoPreviewWaitMillis() const;
  /* The right end of the box the pill would take, even when hidden. It is the corner the viewer leaves clickable so that
     the mouse can bring the pill back without using the keyboard. */
  bool huecoDeLaPastilla(float *x, float *y, float *w, float *h) const;

private:
  struct Glyph {
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    int w = 0, h = 0, bx = 0, by = 0, adv = 0;
    bool ok = false;
  };
  using Rect = hudlayout::Box;
  hudlayout::Transform controlMap_, drawerMap_, askMap_, oemMap_, diagnosticMap_;
  struct TooltipRange { size_t first = 0, last = 0; Rect box{}; } tooltip_;
  void drawLayoutEditor(Rect area);
  void mapVertices(size_t first, const hudlayout::Transform &transform);
  Rect vertexBounds(size_t first) const;
  hudlayout::Transform place(hudlayout::Part part, size_t first, Rect box);
  Rect controlBounds() const;

  void quad(Rect r, Rect uv, float cr, float cg, float cb, float ca);
  void solid(float x, float y, float w, float h, float cr, float cg, float cb, float ca);
  void logoMarca(const Rect &baldosa);
  void mask9(Rect r, int which, float radius, float cr, float cg, float cb, float ca);
  void icono(Rect r, const Rect &m, float cr, float cg, float cb, float ca, float fx0 = 0.0f, float fy0 = 0.0f,
             float fx1 = 1.0f, float fy1 = 1.0f);
  float muestra(float u, float v) const;
  /* the landscape of the tiles and the pill's buttons: `apretado` narrows it (each half of the split video), `luz` dims it
     (the button that is not on) and `radio` > 0 rounds its corners covering them with the colour `fondo` */
  void paisaje(Rect r, float apretado, float luz, float radio, const float *fondo, const float *tinte = nullptr);
  void dibujaPanel(int vw, int vh);
  /* clipping of everything painted while it is on (the panel's list, which scrolls) */
  Rect recorte_;
  bool hayRecorte_ = false;
  std::vector<std::pair<int, Rect>> coverBoxes_;   /* (v1.72) */
  std::vector<std::pair<int, Rect>> shelfBoxes_;   // The favourites' jackets, nearest first, each with its row in the grid.
  int shelfFocus_ = 0, shelfPicked_ = -1, shelfCount_ = -1;   // The jacket in front, the featured game's place in the row, and its length.
  int shelfAsked_ = -1;                                        // The place the row is about to turn to.
  std::vector<std::pair<int, Rect>> shelfArrows_;              // The arrows that turn it: which way, and where.
  Rect shelfArea_{};                                           // The band in sight, for the wheel.
  uint64_t shelfRevision_ = 0;
  float shelfPosition_ = 0;
  bool shelfRing_ = false;                                     // Longer than what fits: it goes round.
  float shelfWheel_ = 0;                                       // Wheel travel not yet spent on a jacket.
  double shelfHeld_ = 0;                                       // Until when it waits for a second click.
  float shelfDrift_ = 0;                                       // How far past the jacket in front the pointer has carried it.
  float shelfStill_ = -1e9f;                                   // Where a click holds it, until the pointer moves on.
  bool settingsIndex() const;   /* (3.0.56) the strip is Ajustes' index of sections (icons), not Juegos' letters */
  std::vector<float> rowFocus_;   /* (3.0.56) each row's share of the focus in Ajustes' list (1 elsewhere): below one half, out of reach */
  std::vector<int> rowSection_;   /* (3.0.56) and the section (its place in letters_) each row is in */
  float snapFrom_ = -1.0f;   /* (3.1) Ajustes' list: the scroll last seen, and since when it stays still (the snap to the middle) */
  double snapSince_ = 0.0;
  float settingsAt_ = -1.0f;    /* (3.0.56) where the reader is in the index: section k plus how far towards the next (-1: none) */
  int padJumpRow_ = -1, padJumpEnd_ = -1;   /* (3.0.56) after LB/RB, the ring goes to the first control of rows [row, end) once the list stops */
  std::vector<Letter> letters_;
  Hit stripHit(float mx, float my) const;
  Hit rowsHit(float mx, float my, int *item, int *sub, float *frac) const;
  Rect lettersBox_{-10.0f, -10.0f, 0.0f, 0.0f};
  Rect edgeBox_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.76) */
  Rect libraryBox_{};
  std::vector<std::pair<int, Rect>> libraryButtons_;
  Rect searchBox_{}, clearSearch_{};
  std::vector<std::pair<int, Rect>> searchResults_;
  Rect panelBack_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.77) */
  struct GridRun {
    int first = 0, count = 0, columns = 1;   /* number of focusable tiles or cards */
    int heading = -1;   /* optional offset of the page label, skipped when walking the grid */
  };
  std::vector<GridRun> gridRuns_;
  // The instruction above the categories wraps only when the width, language or input device changes.
  std::string categoryHint_;
  float categoryHintWidth_ = -1;
  std::vector<std::string> categoryLines_;
  Rect settingsIcons_[16];                        /* (3.0.30) each section's icon (settingssections::Section) in the atlas */
  std::vector<Rect> panelPages_;                  /* (2.2) State::pageButtons', where they are (out of sight: w 0) */
  bool stripLeft_ = false;                       /* (v1.77) the strip, on the left */
  float titleEnd_ = 0.0f;   /* (3.1) where the monitors' chips end in the title bar: the buttons on the right go after it, or hide */
  float chipsLeft_ = -1.0f;   /* (3.0.56) where the title bar's options start (points): the pill's keys hint stays away from them */
  bool lettersOwn_ = true;                       /* (3.0.56) the strip pressed is this list's, not that of Juegos' half */
  bool onCoverButton(float x, float y) const;   /* (v1.77) over a cover's gear, what comes out of it or its 2D | 3D switch */
  bool edgeHold_ = false;                       /* (v1.77) the mouse went to one of those: Juegos' list does not run away from it */
  double edgeIn_ = -1.0;                       /* (v1.76) since when the mouse is in the zone (the other tabs) */
  uint64_t gearOpen_ = 0;   /* (v1.75) the cover whose gear has its other buttons out */
  bool listRuns_ = false;   /* (v1.75) Juegos' list is moving: a click on it starts nothing */
  struct ImagenCpu {
    Rect caja, recorte;      /* in points of the virtual canvas */
    const uint8_t *px = nullptr;
    int w = 0, h = 0;
    float radio = 0.0f;
    size_t orden = 0;        /* (v1.14) how many vertices there were in v_ when it was put: it is painted in its turn, not on top of everything */
    float alfa = 1.0f;       /* (v1.16) with the panel appearing, it becomes opaque with it */
    bool gris = false;       /* (v1.16) without colour and darker */
    /* (v1.18) the card that tilts towards the mouse: turned `incX` radians about its horizontal axis and `incY` about the
       vertical one (the mouse's side moves away, as if pressed there), seen in perspective from in front of its centre and
       enlarged `escala`. `filo`: a frame of that thickness (points) in `filoColor`, with `filoAlfa`, which tilts with it;
       `brillo`: a soft reflection at that point of the card (0..1 of its width and height), of that strength. Without `px`,
       the card is plain, of `color` (the game without a cover) */
    float incX = 0.0f, incY = 0.0f, escala = 1.0f;
    float filo = 0.0f, filoColor[3] = {0.0f, 0.0f, 0.0f}, filoAlfa = 0.0f;
    float brilloX = 0.5f, brilloY = 0.5f, brillo = 0.0f;
    float color[3] = {0.0f, 0.0f, 0.0f};
    bool lisa = false;
    uint64_t previewStamp = 0;
    dashboard::Sheen sheen{};
    float coverShade = 0; // Crop to fill and shade the text area, in canvas points.
  };
  /* where the point (x, y) of a tilted card falls on the screen (the same canvas points as its box) */
  static void proyecta(const ImagenCpu &im, float x, float y, float *sx, float *sy);
  std::vector<ImagenCpu> imagenes_;
  struct VideoPreviewRequest {
    std::string path;
    std::weak_ptr<const media::PreviewClip> clip;
    bool animated = false;
    bool unavailable = false;
    double start = 0.0;
    size_t frame = 0;
    uint64_t stamp = 0;
    bool large = false;   /* (2.6.17) from the cache of the preview beside the column */
  };
  /* `source` 1: the clip of the preview beside Fondos' column, without the well behind it nor the note about its sound; 2: the same, but only
     if it is already there (the one being left: nothing is asked for it) */
  void drawVideoPreview(Rect box, const std::string &path, bool animated, int source = 0);
  void clearVideoPreviews();
  std::shared_ptr<media::PreviewCache> videoPreviewCache_;
  /* (2.6.17) Rodolfo: «el preview puede ir a la derecha del panel de settings ahí». The video under the mouse or the controller's ring
     while a list of videos is open, and otherwise the chosen one (State::sidePreview), in a card beside Fondos' column: larger clips
     than the thumbnails', asked for once the focus has rested on one, and one fading into the next. `sideRoom_`: this layout has room
     for it, so the list's own preview row is left out (without it, or in the window, that row stays) */
  std::shared_ptr<media::PreviewCache> sidePreviewCache_;
  void drawSidePreview(int vw, int vh, const std::string &file, const std::string &title);
  bool sideRoom_ = false;
  Rect sideBox_{0.0f, 0.0f, 0.0f, 0.0f};   /* where it may go: its corner, the widest and the tallest it can be */
  std::string sideFile_, sidePrev_, sideTitle_;
  double sideSwap_ = -10.0;
  Rect passEditorBox_{};
  float passEditorHeight_ = 0.0f, passEditorScroll_ = 0.0f, passLastDivider_ = -1.0f;
  int floatingSide_ = -1, previousPassEditor_ = 0;
  bool inPassEditor(int row) const {
    return st_.neuralPassEditor && row >= 0 && (size_t)row < st_.items.size() && st_.items[(size_t)row].passEditorRow;
  }
  bool scrollRows(bool editor, float delta);
  float columnAlpha_ = 1.0f;   /* how much of itself the column is (it steps aside with the mouse out of it) */
  bool columnDodging_ = false; /* (2.7.5) slid out of the preview line's way */
  Rect padGuideBox_{0.0f, 0.0f, 0.0f, 0.0f};   /* the controller's guide as it was last drawn in the panel (no width: none) */
  std::vector<std::shared_ptr<const media::PreviewClip>> videoPreviewPixels_;
  std::vector<VideoPreviewRequest> videoPreviews_, previousVideoPreviews_;
  double nextVideoPreviewPoll_ = 0.0;
  uint64_t videoPreviewStamp_ = 0;
  bool videoLibraryActive_ = false;
  float text(const std::string &s, float x, float y, float size, float cr, float cg, float cb, float ca,
             bool center = false);
  float textWidth(const std::string &s, float size) const;
  /* like text(), but without exceeding `maxAncho`: first it shrinks the letters down to 80 % and, if it still does not fit,
     cuts with «…» (v1.07: French and German are longer than Spanish) */
  float textoCabe(const std::string &s, float x, float y, float size, float maxAncho, float cr, float cg, float cb,
                  float ca, bool center = false);
  /* a text split in lines of up to `maxAncho` (words without spaces, like Chinese or Japanese, are split by letters): the
     help boxes use it */
  std::vector<std::string> renglones(const std::string &s, float size, float maxAncho) const;
  /* (2.7.7) a hover help's lines: each paragraph («\n») on lines of its own, at most `most` lines, the last one cut with «…» */
  std::vector<std::string> helpLines(const std::string &s, float size, float maxWidth, size_t most) const;
  /* the help box with its text already split, with the top left corner at (x, y) */
  void cajaAyuda(const std::vector<std::string> &lineas, float x, float y, float size);

  /* atlas masks: 0 white pixel, 1 lozenge, 2 card */
  Rect white_, pill_, card_;
  Rect ring_;   /* (1.98) a rounded outline (radius 24, a 4-point stroke): the controller's focus ring, through mask9 with `which` 2 */
  /* the card's drawings: cross, tick, ring of the "?", the `hueco` that rounds corners and the two silhouettes of the
     landscape (all in atlas pixels) */
  Rect icoCerrar_, icoPalomita_, icoAnillo_, hueco_, monteLejos_, monteCerca_, icoEngranaje_, icoFlecha_, icoSync_, icoGlobo_,
      icoRayo_, icoBajar_, icoSubir_, icoDerecha_, icoPin_, icoChip_, icoLlave_, icoLogo_, icoLogoCara_[3], icoEncender_;
  /* (v1.16) those of the vkDaedalus-style tiles: the 3D's cube, Juegos' gamepad, Integraciones' plug, Ajustes' sliders, the
     tracking's head, the FPS bars and the HUD's layers */
  Rect panelStoreSync_{};
  std::vector<Rect> panelStores_;   /* (1.98) the stores' icons next to Juegos' title */
  Rect icoHome_, icoFondos_, icoCubo_, icoMando_, icoGamepadTab_, icoEnchufe_, icoDeslizadores_, icoCabeza_, icoBarras_, icoCapas_, icoFg_,
      icoEfectos_, icoEye_, icoEyeShut_, icoStar_, icoEdge_, icoBack_;   /* (v1.18) the ReShade effects: their tab and each cover's icon */
  Rect icoArrowUp_;   /* (2.2) the Full 3D hint's arrow: head and stem, filled */
  Rect icoAtras_;   /* (v1.16) the arrow back to the pill: ← with its stroke, like the update one */
  Rect icoAdelante_;   /* (1.98) and → */
  Rect icoShift_, icoBorrar_, icoIntro_, icoChevronIzq_, icoChevronDer_, icoChevronUp_, icoChevronDown_;   /* (2.0) the on-screen keyboard's keys */
  Rect icoPuntero_, icoPunteroBorde_;   /* (2.0) the desktop's arrow and its edge, for the cursor's choice */
  Rect icoJoya_, icoJoyaLuz_, icoJoyaBorde_;   /* (2.0) and the hub's (cursor3d.h): the jewel, its lit facet and its edge */
  Rect padShapes_[4]{};
  void drawPadShape(int shape, float cx, float cy, float size);
  void drawBackContent(bool forward, float scale, const std::string &label, const float *ink);
  float padGlyph(const std::string &glyph, float x, float cy, float g, bool draw = true);   /* (2.0) a controller button (A, LB, menu...): its width */
  Rect icoGlowLying_, icoGlowStanding_;   /* (1.98) the soft light of the edges' notices */
  float edgePulse_ = 0.0f;
  const Rect &iconoTesela(int k) const;
  /* (v1.16) the mode's palette (Rodolfo: «make the rest of the ui follow the yellow and blue tint on the currently purple
     parts, also adapt the background to an almost black but tinted version of each»): with the network, the Neural
     capsule's blue; in the performance mode (or with «sin red» in the settings), amber. The backgrounds, almost black with
     a touch of each one. It replaces vkDaedalus's soft (purple) palette */
  struct Paleta {
    uint32_t acento, fuerte, fuerteHov, suave;               /* highlights; main button; background of what is chosen */
    uint32_t barra, tarjeta, ventana, elevado, gris;          /* bar, card, window background, tiles, in grey */
    uint32_t control, controlHov, filo, filoCasilla, filoCasillaHov, pozo;
  };
  Paleta paleta() const;
  static float canal(uint32_t c, int k) { return (float)((c >> (16 - 8 * k)) & 0xFFu) / 255.0f; }
  Paleta pal_{};
  /* the radius each mask comes drawn with, in mask pixels: mask9 takes the corner's portion from there and stretches it to
     the radius asked for on the screen. With the lozenge it is half of the square (48 of 96), that is a whole quarter
     circle; the track and the knob of the switch come from there. Before, the screen radius was used to crop the mask, and
     lens tips came out instead of round corners. */
  float maskRad_[3] = {48.0f, 24.0f, 24.0f};   /* {lozenge, card, ring} */
  Glyph glyphs_[256]{};
  /* a few signs outside the latin-1 range (euro, dash, typographic quotes, ellipsis): without them the card's title jumps
     to "?" in the middle of the sentence */
  std::vector<std::pair<unsigned, Glyph>> extra_;
  const Glyph *glifo(unsigned cp) const;
  float glyphAdvance(unsigned cp) const;
  float asc_ = 17.0f;   /* the font's ascent in atlas pixels */
  /* (v1.16) Barlow, vkDaedalus's lettering (inside the program): [0] normal, [1] semibold, only latin-1; what it does not
     have (Russian, Chinese, Japanese) comes out of the usual one. `fuente_` chooses which one text() and textWidth() write
     with: 0 = the usual one (the pill), 1 = Barlow, 2 = Barlow semibold */
  Glyph glyphsB_[2][256]{};
  float ascB_[2] = {17.0f, 17.0f};
  bool hayBarlow_ = false;
  int fuente_ = 0;
  float alfaGlobal_ = 1.0f, desplazY_ = 0.0f;   /* (v1.16) the panel's appearance: everything painted, further down and lighter */
  bool hasText_ = false;
  std::vector<uint8_t> atlas_;
  int aw_ = 0, ah_ = 0;
  int shelfX_ = 0, shelfY_ = 0, shelfH_ = 0;

  State st_{};
  bool waitForMotion_ = false, stationaryPanel_ = false;
  float mx_ = -1.0f, my_ = -1.0f;
  std::string info_;
  std::string askTitulo_, askCuerpo_;   /* empty = official text */
  std::vector<HudVertex> v_;
  int W_ = 0, H_ = 0;      /* the window's real size */
  float sc_ = 1.0f;      /* the interface's scale: 1 at 1080, up to 2 at 2160 */
  float scUser_ = 0.0f;  /* size fixed by hand (--ui-scale, Ctrl+Shift+7/8); 0 = automatic */

  /* sw3D_ is the 3D's round power button (v1.12; before, the ON/OFF switch's track and swKnob_ its knob) and pillModo_ the
     Neural | Rendimiento switch of the normal video's pill. btnOv_ is no longer there: hiding the pill is a key. */
  Rect pillPanel_, sw3D_, swKnob_, pillModo_, btnRed_, depTrack_, popTrack_, depKnob_, popKnob_;
  float panelW_ = 0.0f, panelH_ = 0.0f;   /* how wide the pill came out in the last begin */
  Rect askPanel_, askSbs_, askTop_, askFlat_, askConv_, askDont_, askClose_, askAyuda_;
  Rect askActualizar_, askLuego_, askNoAvisar_;
  Rect chkRecordar_, btnNormal_, btnDividido_, btnSuave_, btnEngranaje_, btnEffectsEditor_, btnFpsToggle_;
  Rect btnPeli_;   /* (v1.18) «Movie Mode» */
  Rect p2dCerrar_, p2dEfectos_, p2dRend_, p2dFg_, p2dFgMenos_, p2dFgMas_;   /* (v1.18) the pill without 3D */
  void dibujaPastilla2D(int vw, const float accent[3], const float ink[4], const float dim[4]);
  void drawCrtRefresh(const float ink[4]);
  void drawGamepadTest(Rect area, const std::string &deviceLabel);
  void drawPadLauncher(int vw, int vh);
  void drawDashboard(int vw, int vh);
  void drawPadWindowFrame(const padframe::Layout &frame);
  Rect padLauncherDisc_;
  float padLauncherTravel_[2] = {0.0f, 0.0f}, padLauncherArea_[3] = {0.0f, 0.0f, 0.0f};
  /* 1 while another surface's launcher is away from that box, down to 0 with its disc over it; eased */
  float clearOfLauncher(uint64_t id, const Rect &box);
  float crtBadgeLeft_ = -1.0f;
  Rect fpsBoxPainted_{-10.0f, -10.0f, 0.0f, 0.0f};
  /* 1 as usual, easing to 0 while another surface's launcher has the controller: the pill, the frame generation menu and the
     on-screen keyboard cannot be used then, so they go and come back with it */
  float launcherAway_ = 1.0f;
  Rect softDisc_;   /* a round light: full up to kSoftDiscCore of its radius, fading to nothing at its edge */
  static constexpr float kSoftDiscCore = 0.66f;
  void drawFpsToggle(Rect box, const float accent[3]);
  bool pillPreview_ = false;
  void drawPillPreview(int vw, const float accent[3], const float ink[4]);
  void drawCompactPlate(const float accent[3]);
  void drawPlaybackCard(Rect box, const float accent[3], float radius = 20.0f);
  void drawPlaybackIcon(Rect box, const Rect &icon, const float accent[3]);
  void drawPlaybackChoice(Rect box, const float tint[3], float selected, float hover, float strength = 1.0f);
  void drawPlaybackSlider(Rect &track, float x, float y, float width, const std::string &label, const std::string &value,
                          float fraction, const float accent[3], const float ink[3]);
  void drawPillTool(Rect box, const Rect &icon, const char *label, const float color[3], bool active = false);
  std::string padGuideButton(pad::Button button) const;
  std::string padGuideDirections() const;
  Rect btnPre_[3];   /* the presets of the bolt's menu */
  /* the bolt's button on the pill, its dropped menu and the tracks of its four sliders */
  Rect btnRayo_, menuRend_, rendTrack_[4], rendFila_[4];
  Rect parallaxOptions_[4]{};
  Rect btnFoco_;     /* the normal hub's «AI» chip button */
  Rect btnAM_[2];    /* its menu: Auto and Manual */
  Rect reachTrack_, parallaxTrack_;  /* (v1.50) and its margin of reach and the head's parallax, over a video */
  Rect btnRelief_[3], strengthTrack_;   /* (v1.68) its presets and the strength */
  /* (v1.18) the FPS box and the frame generation menu: kFgRows rows of up to 8 options */
  static constexpr int kFgRows = 16, kFgWhere = 7, kFgScope = 8, kFgDefaultModel = 9, kFgBackToDefault = 10;
  static constexpr int kFgCloseApply = 11;   /* (3.2.18) «Cerrar y aplicar», while a generator waits for the game's next launch */
  Rect cuadroFps_{-10.0f, -10.0f, 0.0f, 0.0f}, menuFg_{-10.0f, -10.0f, 0.0f, 0.0f};
  Rect fgOpc_[kFgRows][8];
  Rect fgHelp_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (2.6.17) the card of the option under the pointer, while there is one: the gamepad's guide steps aside for it */
  bool fgCan_[kFgRows][8] = {};   /* (2.6.17) whether each one can be chosen: one in grey keeps its place for the pointer, to say why not */
  float fgShown_ = 0.0f, fgTop_ = -1.0f;   /* (v1.69) how much of it is out, from 0 to 1, and the height it opened at */
  bool fgWasOpen_ = false;
  void dibujaMenuFg(int vw, int vh, const float accent[3], const float ink[4], const float dim[4]);
  /* (1.98) the controller's focus ring around what has the focus, and the line with what each button does */
  void drawPadFocus(const float accent[3]);
  void drawPadHints(int vw, int vh, const float accent[3]);
  struct PadHint { std::string glyph, text; };
  Rect drawPadGuide(int vw, int vh, const float accent[3], const std::vector<PadHint> &hints, bool game = false);
  void drawPadPointer();
  void drawPadPointer(float x, float y);
  void drawDeskHints(int vw, int vh);
  void drawGameHints(int vw, int vh);
  void drawDepthThumbnail(int vw, int vh);
  void drawDepthDivider();
  void drawHeadPosePreview(int vw, int vh);
  void drawHeadFace(Rect box, float size);        /* (3.0.44) the debug view's face, turned by headPosePreview, in that box */
  void drawHeadCalibration(int vw, int vh);       /* (3.0.44) State::headCal */
  void drawFoveaZones(int vw, int vh);   /* (2.7.9) */
  size_t poseStrokeBegin_ = 0, poseStrokeEnd_ = 0;
  Rect poseCaptureBox_{};
  Rect headCalClose_{};   /* (3.2.7) «Back to the settings» over the head calibration */
  std::vector<uint8_t> depthThumbnail_;
  int depthThumbW_ = 0, depthThumbH_ = 0;
  std::string depthStatus_;
  void drawPadKeyboard();
  void drawEditingText(const ItemPanel &field, const Rect &box, float size, const float accent[3], const float ink[4]);
  int padKeep(const std::vector<PadTarget> &targets);   /* keep focus or find the nearest surviving control */
  void padSetFocus(const PadTarget &t, bool intoView = true);
  float padSliderFrac(Hit h) const;   /* where a slider of the pill or its menus is, 0..1 (-1 if it is not one) */
  Rect padRing_{-10.0f, -10.0f, 0.0f, 0.0f};   /* where the ring was drawn last (virtual points) */
  /* (1.98) while the triggers scroll, the place on the screen where the ring stays: the focus goes to what passes under it (and not along
     with the cover, which went up with the list to the edge) */
  bool padAnchored_ = false;
  float padAnchorX_ = 0.0f, padAnchorY_ = 0.0f;
  /* the settings panel: its box, the cross, the tabs, the scrolling body and each row's box */
  struct ZonaItem {
    Rect caja;
    std::vector<Rect> subs;   /* a segmented control's options, or a row's cross */
    Rect pista;               /* a slider's track */
    Rect agarre, aspa;        /* (v1.18) an effect's drag handle and delete cross */
    Rect gear{-1e6f, -1e6f, 0.0f, 0.0f};   /* (v1.77) a cover's buttons: the gear, and what comes out of it while it is open */
    float yCentro = 0.0f;     /* (v1.18) the middle of its height on the screen, even if it is out of sight */
  };
  Rect panelCaja_, panelActualizar_, panelCerrar_, panelCuerpo_, panelIdioma_, panelFijar_;
  /* (v1.61) the bar on the right: the area it is taken by (wider than the thumb, not to fight with the mouse), the thumb and how far
     the list may scroll */
  Rect panelScrollCaja_{-10.0f, -10.0f, 0.0f, 0.0f}, panelScrollPulgar_{-10.0f, -10.0f, 0.0f, 0.0f};
  float panelScrollTope_ = 0.0f;
  Rect panelWinMode_[2] = {{-10.0f, -10.0f, 0.0f, 0.0f}, {-10.0f, -10.0f, 0.0f, 0.0f}};   /* (3.1) the pill's halves */
  Rect winModeBox_{-10.0f, -10.0f, 0.0f, 0.0f};
  int lineTab_ = -1;   /* (3.1.2) the tab the sliding line is on: the last pinned tab picked other than Ajustes */
  Rect titlePages_[sizeof(pinnedtabs::kQuickPages) / sizeof(int)]{};
  std::vector<Rect> panelUnpin_;        /* (3.1) each pinned tab's ✕, while the mouse is on it */
  int unpinHov_ = -1;
  std::vector<Rect> panelPinPestana_;   /* (v1.18) el pin de cada pestana (solo el de la de entrada y el de la que tiene el raton) */
  int pinPestanaHov_ = -1;
  Rect panelConsole_{-10.0f, -10.0f, 0.0f, 0.0f};
  std::vector<Rect> consoleTiles_, consoleLetters_;
  std::vector<std::pair<Rect, pad::Button>> consoleKeys_;
  std::array<Rect, 5> consolePages_{};
  Rect panelError_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.18) «Informar de un error»; (3.1) an icon in the title bar */
  Rect panelFull3d_{0.0f, 0.0f, 0.0f, 0.0f};      /* (2.0) Full 3D mode's switch, under the 3D monitor's chip while it is pointed at */
  Rect panel2d_{0.0f, 0.0f, 0.0f, 0.0f};          /* (3.1) and the 2D mode's, under it (or alone, on a lens monitor in 2D) */
  Rect panelShaderHub_{0.0f, 0.0f, 0.0f, 0.0f};   /* (3.2.14) and ShaderHub's, on a monitor without 3D */
  Rect full3dDrop_{0.0f, 0.0f, 0.0f, 0.0f};       /* (2.0) the same, to draw it over everything at the end; and the scale it had */
  float full3dS_ = 1.0f;
  Rect full3dHintChip_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (2.2) the first 3D monitor's chip, where the hint's arrow points; its card, as painted */
  Rect full3dHintBox_{-10.0f, -10.0f, 0.0f, 0.0f};
  float full3dHintS_ = 1.0f;
  void drawFull3dHint(int vw);
  void drawWheelPulse(float cx, float cy);   /* (3.0.14) wheel_pulse.h */   /* (2.2) State::full3dHint, over the panel */
public:
  /* (2.2) the hint was painted in the last frame (so it has been seen), and Full 3D's switch is out under the chip (it was found) */
  bool full3dHintShown() const { return full3dHintBox_.w > 0.0f; }
  bool full3dDropShown() const { return full3dDrop_.w > 0.0f; }
  int chipHoverK_ = -1;           /* (3.2.4) the chip the pointer has stayed on, and since when (seconds; for its name's tooltip) */
  double chipHoverSince_ = -1.0;
  struct ChipTip { int k = -1; Rect chip{0.0f, 0.0f, 0.0f, 0.0f}; float s = 1.0f; } chipTip_;   /* (3.2.4) the name tooltip to draw this frame, if any */
  bool forceChipTip_ = false;   /* `ctl hud` (ODYSSEYVK_HUD_CHIP_TIP=1) */
  bool forceFull3dDrop_ = false;   /* (2.0) `ctl hud` (ODYSSEYVK_HUD_FULL3D_MENU=1): shown without pointing at it */
  bool fpsBoxBounds(float *x, float *y, float *w, float *h) const {   /* (3.0.14) where the FPS box was painted, in pixels */
    if (fpsBoxPainted_.w <= 0.0f) return false;
    *x = fpsBoxPainted_.x * sc_, *y = fpsBoxPainted_.y * sc_, *w = fpsBoxPainted_.w * sc_, *h = fpsBoxPainted_.h * sc_;
    return true;
  }
private:
  std::vector<Rect> panelPantallas_;              /* (v1.18) the screens of the top bar */
  Rect panelPuerto_{-10.0f, -10.0f, 0.0f, 0.0f};  /* (v1.18) «Portar el 3D de este monitor» */
  Rect panelEspera_{-10.0f, -10.0f, 0.0f, 0.0f}, panelEsperaFlecha_[2] = {{-10.0f, -10.0f, 0.0f, 0.0f}, {-10.0f, -10.0f, 0.0f, 0.0f}};   /* (3.1) the covers' wait, and its down and up arrows */
  Rect icoTemporizador_;   /* (3.1) its icon: a stopwatch */
  Rect icoBug_;   /* (3.1) «Informar de un error», in the title bar */
  Rect icoResize_[4];   /* (3.1) the controller's pointer on the window's edges: ↔ ↕ ⤡ ⤢ (panelwindow::Arrow - 1) */
  Rect panelDebugView_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (3.1) «Vista de depuración», at the right of the 3D page's title */
  int litEdges_ = 0;
  bool gutterLeft_ = false;   /* (3.1) the side the index's gutter is shown on now; it follows stripLeft_ by fading out and in */
  float gutterFade_ = 1.0f;   /* and how much of it is in sight while it changes side */   /* (3.1) the window's edges last lit under the pointer (panel_window.h Edge), while their light fades */
  Rect panelCopiar_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.14) the footer's Copiar button (Juegos tab) */
  Rect panelLogo_;   /* the logo and the name: the first tab (experimental branch) */
  Rect panelEsquina_; /* the corner to resize */
  Rect panelModo_;    /* the AI | Rendimiento switch */
public:
  /* the size of the panel drawn in the last `begin`, in canvas points (for the layer, which changes it by dragging the
     corner) */
  float panelAnchoVisto() const { return panelCaja_.w; }
  float panelAltoVisto() const { return panelCaja_.h; }
private:
  void dibujaDepuraHaz(int vw, int vh, const float ink[4], const float dim[4]);   /* (v1.18) */
  void dibujaCuadroFps(float xDer, float ph, bool compacta, bool docked, const float accent[3], const float ink[4],
                       const float dim[4], float y0 = 0.0f);
  void drawFpsHint();   /* (v1.39; v1.45: «DLSS» while its depth is the one in use) */
  void drawCenterHint(int vw, int vh);
  void drawEdgeHint(int vw, int vh, const float accent[3]);
  void edgeGlow(Rect strip, hudlayout::Edge side, const float accent[3], float opacity, float pulse, float scale);
  void drawOemAsk(int vw, int vh);   /* (v1.48) */
  Rect btnOem_{-10.0f, -10.0f, 0.0f, 0.0f}, oemBox_{-10.0f, -10.0f, 0.0f, 0.0f}, oemYes_{-10.0f, -10.0f, 0.0f, 0.0f},
      oemNo_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.45) the keys that take the mouse to the pill, in the middle, on opening */
  void drawMakoOffer(int vw, int vh);   /* (1.98) State::MakoOffer, over the panel */
  Rect makoBox_{-10.0f, -10.0f, 0.0f, 0.0f}, makoMain_{-10.0f, -10.0f, 0.0f, 0.0f}, makoSkip_{-10.0f, -10.0f, 0.0f, 0.0f};
  void drawPluginPicker(int vw, int vh);   /* (2.8.2) State::PluginPicker, over the panel */
  Rect pickerBox_{-10.0f, -10.0f, 0.0f, 0.0f}, pickerMain_{-10.0f, -10.0f, 0.0f, 0.0f}, pickerSkip_{-10.0f, -10.0f, 0.0f, 0.0f};
  Rect pickerList_{-10.0f, -10.0f, 0.0f, 0.0f};   /* the part that scrolls */
  std::vector<Rect> pickerRows_;                   /* by row; w = 0 out of sight or not clickable */
  float pickerScroll_ = 0.0f, pickerMaxScroll_ = 0.0f;
  int pickerFocusSeen_ = -1;                       /* the row the focus was on last frame: when it moves, it comes into view */
  void drawFpsPreview(const Rect &menu);   /* (v1.38) */
  void pillAccent(float out[3]) const;     /* (v1.40) */
public:
  /* (v1.58) the colour of the hub's cursor: that of what is on the screen, the pill, the panel or a card */
  void cursorAccent(float out[3]) const;
  std::array<uint32_t,3> providerColors() const {
    const auto theme = paleta();
    return {theme.acento, theme.ventana, theme.elevado};
  }
private:
  std::vector<Rect> panelIdiomaOpc_;   /* the language list's rows, if it is open */
  std::vector<Rect> panelDespOpc_;   /* (v1.16) the open drop-down's options */
  size_t panelDropdownFirst_ = 0;
  int videoDropdownRow_ = -1;
  float videoDropdownRowHeight_ = 0.0f, videoDropdownMaxScroll_ = 0.0f;
  std::vector<Rect> panelTeselaFlecha_, panelMenuOpc_;   /* (v1.17) the tiles' arrows and their open menu */
  Rect panelMenuAncla_{-10.0f, -10.0f, 0.0f, 0.0f};
  Rect panelDespCaja_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.16) and its whole box */
  /* (v1.18) the grouped drop-down: each group (for the wheel), its scroll buttons, what it has left over and the scroll
     button under the mouse (its group and -1 up / 1 down; 0 = none), since when */
  Rect despGrupo_[2] = {{-10.0f, -10.0f, 0.0f, 0.0f}, {-10.0f, -10.0f, 0.0f, 0.0f}};
  Rect despBoton_[2][2] = {{{-10.0f, -10.0f, 0.0f, 0.0f}, {-10.0f, -10.0f, 0.0f, 0.0f}}, {{-10.0f, -10.0f, 0.0f, 0.0f}, {-10.0f, -10.0f, 0.0f, 0.0f}}};
  float despTope_[2] = {0.0f, 0.0f};
  Rect vistaRect_{0.0f, 0.0f, 0.0f, 0.0f};   /* (v1.18) that of the effects preview, and its line */
  float corteVista_ = 0.0f;
  Rect rayaZona_{0.0f, 0.0f, 0.0f, 0.0f};      /* (v1.23) where the line is grabbed, and between which two x it moves */
  float rayaIzq_ = 0.0f, rayaDer_ = 0.0f;
  float lienzoW_ = 0.0f, lienzoH_ = 0.0f;
  Rect despCerrar_{-10.0f, -10.0f, 0.0f, 0.0f};   /* its cross (sub 51: closes it) */
  int autoGrupo_ = -1, autoDir_ = 0;
  double autoDesde_ = 0.0;
  std::vector<Rect> panelPestanas_;
  std::vector<Rect> panelTeselas_;   /* (v1.16) the small tiles, in State::teselas's order */
  /* (v1.79) the interface's edges; how wide it is, where it starts, its scale and the canvas it is on; what was taken of it; and the sections
     that start the right-hand column */
  Rect panelGrip_[2] = {{-10.0f, -10.0f, 0.0f, 0.0f}, {-10.0f, -10.0f, 0.0f, 0.0f}};
  float contentW_ = 1160.0f, contentX_ = 0.0f, contentS_ = 1.0f, canvasW_ = 1280.0f;
  float totalW_ = 1160.0f;   /* (v1.89) the whole interface's: the same, or both halves' */
  float widthFrom_ = 1160.0f, widthAt_ = 0.0f, movingGrab_ = 0.0f, movingGrabY_ = 0.0f;
  /* (3.1) the tab row as last drawn (its box, its edge as pinnedtabs::Side), its scale, and what a drag in the hand would do let go now:
     a pinnedtabs::Drop, where a held tab falls among the others and the tab a tile would go before (-1: the end) */
  Rect tabRow_{-10.0f, -10.0f, 0.0f, 0.0f};
  Rect upperTabRow_{-10.0f, -10.0f, 0.0f, 0.0f};
  Rect lowerTabRow_{-10.0f, -10.0f, 0.0f, 0.0f};
  Rect leftTabColumn_{-10.0f, -10.0f, 0.0f, 0.0f};
  Rect tabBandTargets_[3]{};
  Rect gutter_{-10.0f, -10.0f, 0.0f, 0.0f};
  /* (3.1) the tab row's drag in progress, drawn last: the chip in the hand (a tile, or a tab out of the row), the edge the row would go to
     and what letting go would do */
  struct DragGhost {
    bool chip = false, warn = false;
    const Rect *icon = nullptr;
    std::string name, says;
    Rect edge{-10.0f, -10.0f, 0.0f, 0.0f}, frame{0.0f, 0.0f, 0.0f, 0.0f};
    float s = 1.0f;
  } ghost_;
  void drawDragGhost();   /* (3.1) the strip's gutter inside the card */
  int tabSide_ = 3, dropNow_ = 0, tabFall_ = -1, dropBefore_ = -1, dropBand_ = -1;
  float tabScale_ = 1.0f;
  std::vector<int> tabsSeen_;   /* (v1.86) the tabs' numbers as they are seen */
  std::unordered_map<int, std::string> split_;
  int splitTab_ = -1;
  /* (v1.89) the half of Juegos on a wide screen: the list's things, which are swapped for the usual ones to lay it out, paint it and hit it with the
     same code */
  struct GamesHalf {
    bool on = false;
    Rect card{-10.0f, -10.0f, 0.0f, 0.0f}, body{-10.0f, -10.0f, 0.0f, 0.0f}, foot{-10.0f, -10.0f, 0.0f, 0.0f};
    std::vector<ZonaItem> zones;
    float content = 0.0f;
    std::vector<Letter> letters;
    Rect lettersBox{-10.0f, -10.0f, 0.0f, 0.0f}, edgeBox{-10.0f, -10.0f, 0.0f, 0.0f};
    double edgeAt = -1.0, edgeIn = -1.0;
    bool edgeHold = false, listRuns = false;
    std::unordered_map<int, std::string> split;
    int splitTab = -1, tab = 1, desplegado = -1, arrastrando = -1, moviendoFila = -1;
  } gamesHalf_;
  void swapHalves();
  template <class F> auto inGames(F &&f) const {
    Hud *self = const_cast<Hud *>(this);
    self->swapHalves();
    auto r = f(self);
    self->swapHalves();
    return r;
  }
  Rect panelVolver_{-10.0f, -10.0f, 0.0f, 0.0f};   /* (v1.16) the arrow back to the pill */
  std::vector<ZonaItem> zonas_;
  float contenidoAlto_ = 0.0f;
  /* (v1.18) the previews' column (the depth debug one and the effects one), to the measure of its rows: what they measured
     last time (the box is painted before knowing it; if it got it wrong, `begin` remakes the panel in that same frame) and
     whether the mouse has entered it since it came out (until then it does not move aside) */
  float altoColumna_ = -1.0f;
  bool rehacerPanel_ = false, columnaAntes_ = false, ratonEntroColumna_ = false;

  /* ---- (v1.18) the animations (see above) ---- */
  struct Anim {
    float v = 0.0f;
    uint32_t visto = 0;   /* the `begin` it was last used in: what is no longer used is forgotten */
  };
  std::unordered_map<uint64_t, Anim> anims_;
  bool animar_ = false, animando_ = false;
  uint32_t cuadroAnim_ = 0;
  double tAnim_ = -1.0, relojPrueba_ = -1.0;
  float dtAnim_ = 0.0f;
  /* The number `clave`, one step closer to `objetivo`: it gets closer in proportion to what it lacks (`tau`, in seconds:
     after three tau it is at 95 %) and never slower than crossing `rango` in four tau, so it ends. `desde`: where it starts
     from the first time it is seen (without it, it is born at the target) */
  float anima(uint64_t clave, float objetivo, float tau = 0.070f, float rango = 1.0f, float desde = -1e30f);
  /* the highlight of something with the mouse on it, from 0 to 1 */
  float realce(uint64_t clave, bool encima) { return anima(clave, encima ? 1.0f : 0.0f, 0.055f); }
  static uint64_t clv(int clase, uint64_t a = 0, uint64_t b = 0) {
    uint64_t h = ((uint64_t)(unsigned)clase + 1u) * 0x9E3779B97F4A7C15ull;
    h ^= (a + 0x7F4A7C15ull) * 0xC2B2AE3D27D4EB4Full;
    h = (h << 29) | (h >> 35);
    h ^= (b + 0x165667B1ull) * 0x9E3779B97F4A7C15ull;
    return h ^ (h >> 31);
  }
  static uint64_t clvTexto(const std::string &s) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
    return h;
  }
  static float mezcla(float a, float b, float t) { return a + (b - a) * t; }
  /* two palette colours mixed: channel k from `a` to `b` */
  static float canalMezcla(uint32_t a, uint32_t b, int k, float t) { return canal(a, k) + (canal(b, k) - canal(a, k)) * t; }
  /* that of the last painting, for `zonaCambiada`: the fingerprint of each square and each cover, with its box */
  struct Huella {
    uint64_t h;
    float x0, y0, x1, y1;
  };
  std::vector<Huella> pintado_;
  bool hayPintado_ = false;
  int pintadoW_ = 0, pintadoH_ = 0;
};

#endif

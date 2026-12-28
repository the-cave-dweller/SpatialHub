/* preferencias.h — the everyday settings and the game library (v0.84).

   The usual settings window (`spatialhub-workshop`, Qt) is a workshop bench: twenty weave numbers, profiles per network, the
   camera's view. Here is what is really touched when using the monitor, which is what the floating panel shows (`spatialhub-panel`, the pill's gear or the system icon):

     - what to do on seeing a full-screen video (ask, normal video, split video)
     - soften the split videos (the only place where it is removed)
     - follow the head with the camera
     - global keyboard shortcuts (HDR is no longer chosen: the desktop's is respected)
     - how much of the other eye's image is subtracted (the ghost) and the strength of the converter's relief
     - the applications that go straight without asking, to be able to forget them

   Everything lives in ~/.config/spatialhub/serve.conf, which is what the service reads; what has an immediate effect is also
   sent to the open viewer through the settings channel.

   And the first stone of the game launcher: Steam's library read from its own files (libraryfolders.vdf and the
   appmanifest_*.acf), to list them and start them from the panel. */
#ifndef ODYSSEY_PREFERENCIAS_H
#define ODYSSEY_PREFERENCIAS_H

#include <memory>
#include <atomic>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "console_startup.h"
#include "desk3d.h"   /* (2.0) Full 3D mode's settings */
#include "launch_decision.h"   /* (2.6.25) Neural Forge's second card */
#include "vkui.h"
#include <set>

namespace prefs {

/* (2.6.25) Integraciones › TARJETA GRÁFICA › «Neural Forge procesa en»: the row of the choice and the one that says what comes
   of it, from what is known. Rodolfo: «¿Y consideraste que neuralforge tiene dos modos de offload?, uno a segunda tarjeta y
   uno yendo y volviendo», and «que la automática sea la default». Four choices: Automatic (Neural Forge compares the two cards),
   the game's card, the second one with what it makes coming back, and the second one showing the frame itself. What the
   installed layer cannot do comes out in grey, with why (launch_decision.h, nfSecondCard). Apart from the rest of the tab so
   that the test gives it cards and layers this machine has not */
struct NfSecondCard {
  std::string gameCard, secondCard;   /* «RTX 4090», «RTX 5080» */
  std::string link;                   /* the second card's: «PCIe 4.0 x4» */
  std::string desktopCard;            /* the card the desktop draws on, when it is known and is not the second one */
  launchdecision::NfInput in;         /* what is chosen and what is known: the layer, where the model acts, the desktop */
  bool own = false;                   /* a game's own choice */
  bool steamGame = true;              /* Neural Forge keeps its settings by Steam game: another store's has no «shows it itself» here */
  std::string live;                   /* Neural Forge's own sentence about that card showing the frames, with a game running */
};
/* the option of that row a choice is: 0 Automatic, 1 the game's card, 2 round trip, 3 the second card shows it */
int nfSecondCardOption(const launchdecision::NfInput &in);
void nfSecondCardRows(const NfSecondCard &c, Hud::ItemPanel &choice, Hud::ItemPanel &comes);

bool desktopDepthVisible(const std::map<std::string, std::string> &hub, const std::string &output);

struct Juego {
  std::string id;          /* Steam's appid; (1.98) another store's game: «heroic:gog:1423049311» (stores.h) */
  std::string nombre;
  long long ultimaVez = 0; /* LastPlayed, in seconds; 0 = never */
  /* the cover from Steam's cache, already reduced to RGBA of caraW x caraH (empty if there is none) */
  std::shared_ptr<const std::vector<uint8_t>> cara;
  int caraW = 0, caraH = 0;
  float glow[3] = {0.0f, 0.0f, 0.0f};   /* (v1.72) its cover's own colour (attract.h) */
  int store = 0;           /* (1.98) stores::kSteam, kHeroic, kLutris or kFaugus */
  std::string detail;      /* (1.98) where it comes from inside its store: «Epic», «GOG», the Lutris runner... */
  bool installed = true;
  // A small uncropped thumbnail only for artwork outside the standard 2:3 frame.
  std::shared_ptr<const std::vector<uint8_t>> originalAspect;
  int originalW = 0, originalH = 0;
  uint64_t manifestRevision = 0;  // Invalidate display counts on a Steam update.
};
/* The games installed in all of Steam's libraries, the most recently played first. The tools are not included (Proton, the
   Steam Linux Runtimes, the redistributables). Without `conCaratulas` (the service, v1.15) the images are not loaded. */
std::shared_ptr<const std::vector<Juego>> steamHistory(std::set<std::string> installed);
bool inStore(const Juego &game, int store);
std::vector<Juego> juegosSteam(bool conCaratulas = true, const std::atomic<bool> *cancelled = nullptr);
std::vector<Juego> includeOtherStores(std::vector<Juego> steam, bool withCovers);
void loadPanelCover(Juego &game);
/* (1.98) Steam's and the other stores' (Heroic, Lutris, Faugus: stores.h), mixed, the most recently played first: Juegos' list */
std::vector<Juego> allGames(bool withCovers = true);
/* (v1.72) the cover as Steam keeps it (600 x 900), RGBA; false if there is none (or without libjpeg). It may go on another thread */
bool coverWhole(const std::string &id, std::vector<uint8_t> &rgba, int &w, int &h, const std::string &name = {});
bool readWallpaperImage(const std::string &path, std::vector<uint8_t> &rgba, int &w, int &h);
/* (v1.77) the card's back button, in what was opened from a cover */
void panelClosed();   /* (1.98) the panel is no longer in sight */
/* (2.0) Fondos' preview: the screen saver of the monitor in sight out (or not), under the panel. It comes out once it is on and has what it needs
   (the scene downloaded, the video chosen). (2.2) Always, while Fondos is in sight in its column */
void saverPreview(bool on);
void backToGames();
/* (3.1) Efectos › Renderizado neuronal: a later pass's own page left, as its «Volver» does. False: none was open */
bool closeNeuralPassPage();
/* Starts a game by its appid (`steam steam://rungameid/ID`), loose from this process. (1.98) Another store's, through it
   (stores::launch). */
bool lanzarJuego(const std::string &id, std::string *err = nullptr, const std::string &connector = std::string());

struct Valores {
  std::string modo = "ask";       /* ask · conv · sbs · flat */
  int suavizar = 1;               /* the split videos: 0 never · 1 always · 2 only if needed */
  bool rastreo = false;
  bool atajos = true;
  bool hdrNoMix = false;               /* `hdr_sin_mezcla = si`: with the screen in HDR, each eye's colour converted before the weave (v1.66) */
  bool edgeSync = false;               /* `edgesync = si`: the lights under the screen follow the picture (v1.65, ddc.h) */
  double fantasma = 0.0128535;    /* crosstalk_base: 0 .. 0.10 in the panel */
  double mezclaVistas = 0.10;     /* `filtro`: the part of the cycle that mixes the two views (1 / slope), 0.10 .. 1 */
  double relieve = 1.0;           /* strength of the converter's relief: 0.5 .. 2 */
  std::string modelo;             /* serve.conf's `modelo =`, already expanded; empty = the usual open network */
  std::string nuestra;            /* (v1.16) `nuestra =` (the open one by hand), already expanded */
  std::string modeloVideo;        /* (v1.16) `modelo_video =`: the network only for videos, already expanded; empty = none */
  bool avisarActualizaciones = true;   /* `actualizaciones = no` turns the new version's card off (v0.95) */
  bool actualizarAuto = false;         /* `actualizar_auto = si`: a new version is installed by itself (v0.95) */
  bool enBarraTareas = true;           /* `barra_tareas = no`: the 3D viewer does not appear in the task bar (v1.02) */
  std::vector<std::string> juegosFavoritos; /* (v1.75) `juegos_favoritos`: those with the star, in the order they were given it */
  std::vector<std::string> juegosOcultos;   /* (v1.74) `juegos_ocultos`: the appids its eye hides, separated by spaces */
  bool correrBorde = true;             /* (v1.76) `correr_borde = no`: the lists scroll with the wheel only */
  bool caratulasCamara = false;        /* (v1.72) `caratulas_camara = si`: on a screen without 3D, the covers tilt with the head, with whichever camera there is */
  int caratulasReposo = 8;             /* (v1.72) `caratulas_reposo`: seconds without touching the panel for the covers to come to the front; 0 = never */
  consolestart::Mode startupMode = consolestart::Mode::Desktop;
  bool gameIntro = true;              // Show the game cover briefly on its own screen.
  bool animaciones = true;             /* `animaciones = no`: the interface changes at once, without transitions (v1.18) */
  bool mando = true;                   /* (1.98) `mando = no`: the controller's central button does not open the hub (gamepad.h) */
  bool mandoDerecha = false;           /* (1.98) `mando_confirmar = derecha`: B (the right one) confirms and A goes back, the Nintendo way */
  bool mandoRaton = true;              /* (2.0) `mando_raton = no`: the controller is not the desktop's mouse (desk_mouse.h) */
  int tecladoMando = -1;               /* (2.0) `teclado_mando`: the on-screen keyboard (teclado.h): -1 missing (by itself if KWin has no other), 0 no, 1 si */
  bool tecladoCampo = false;           /* (2.0) `teclado_lugar = campo`: next to the text field instead of at the foot (teclado.cpp) */
  bool mandoColumna = true;            /* (2.0) `mando_columna = no`: no column of the controller's buttons on the desktop */
  int cursorEstilo = 1;                /* (2.0) `cursor_3d`: 0 the desktop's (`no`), 1 the hub's (`si`), 2 the controller's round one (`mando`) */
  bool guiaASteam = false;             /* (1.98) `guia_a_steam = si`: the controller's central button goes back to Steam (by default it is the hub's) */
  bool desenfoque = true;              /* `desenfoque = no`: without blurring what is behind the settings panel (v1.18) */
  bool desenfoqueSiempre = false;      /* `desenfoque = siempre`: over a game or over the 3D too (by default, only on the desktop) */
  bool enBandeja = true;               /* `bandeja = no`: without an icon in the system tray (v1.03) */
  bool fondos = false;                 /* (1.98) `fondos = si`: the Fondos tab, a video as wallpaper and the screen savers */
  std::vector<std::pair<std::string, std::string>> recordadas;   /* application -> mode */
  /* the experimental branch (Experimental tab) */
  std::string expRed = "cuadrado";   /* `exp_red`: cuadrado | 518 | 770 | 1022 */
  bool reducedGameInput = false;
  int expMapa = 518;                 /* `exp_mapa`: 518 | 770 | 1022 */
  bool expTope = false;              /* `exp_tope_arrastre = si` */
  bool weftMotionGuard = true;       /* (3.1.4) `weft_motion_guard = no`: Weft keeps its count through fast turns (game_motion.h, Guard) */
  int expAnticipacion = desk3d::kHeadLeadDefault;  /* `exp_anticipacion`: ms, 0 = off; unset = the Full 3D default */
  double expTopesRed = 1.0;          /* `exp_topes_red`: the limits per eye with the network, x1..x4 */
  std::string priorityVideo = "tiempo_real", priorityGame = "alta";   /* `prioridad_video`, `prioridad_juego`: normal | alta | tiempo_real */
  std::string expSinRed = "no";          /* `exp_sin_red`: no | si (suelo and imagen, from before, count as si) */
  bool vrrEn3d = false;                  /* `vrr_en_3d = si`: VRR on during the 3D */
  /* (v1.13) the games with DLSS (with ODYSSEYVK=1 in their launch options) */
  bool profDlss = true;                  /* the game's own depth in some way (`fuente_profundidad` is not `neural`) */
  int depthSource = 0;                   /* (v1.48) the mode of the game open now, or what new ones get: 0 native · 1 DLSS · 2 neural · 3 OEM */
  bool full3d = false;                   /* (2.0) `full3d = si`: Full 3D mode, the desktop in 3D */
  desk3d::Options full3dOptions;
  bool oemPill = true;                   /* (v1.48) `pildora_oem = no`: without the OEM mode's pill over a game */
  bool hubCursor = true;   /* (v1.59) `cursor_3d`: the hub's own cursor, or the desktop's */
  bool hudExcludeSmall = true;
  bool hudPlano = true;                  /* `hud_plano = no`: the game's HUD with the relief of what is behind */
  bool fpsJuego = true;                  /* `fps_juego = no`: without the FPS box next to the pill */
  int capaTope = 0;                      /* (v1.14) `capa_fps_tope`: the layer's copies per second, 0 = no limit */
};
Valores leer();

/* The open depth network (small Depth Anything V2, v0.92): where it is downloaded from, how much it weighs and whether it is
   already in place (~/.local/share/odysseyvk/models/, since 1.16; formerly modelos). */
extern const char *const kUrlRedAbierta;
constexpr long kBytesRedAbierta = 49642442;   /* the fp16, the default since the experimental branch */
constexpr long kBytesRedVieja = 99060839;     /* the usual one (fp32), still valid */
bool redAbiertaPresente();   /* one or the other */
bool redLigeraPresente();
/* The download, with a separate `curl`: `descargar` starts it (a single one at a time); `vigilarDescarga` is called now and
   then from the panel's loop and returns true if something changed (progress, end or failure); `descargaEnMarcha` and
   `textoDescarga` are what the panel shows. */
bool descargar(std::string *err);   /* the fp16 */
bool descargar(int cual, std::string *err);   /* (v1.16) 0 = the fp16, 1 = the fp32 */
bool vigilarDescarga();
bool descargaEnMarcha();
int descargaCual();                 /* the one being downloaded (0 or 1), or -1 */
std::string textoDescarga();
bool descargaHabiaRed();            /* when it started some network was already set */
std::string recogerRedBajada();     /* the one just downloaded whole (once; then empty) */
extern const char *const kUrlRedFp32;
bool redFp32Presente();
/* (v1.16) the video network (small Video Depth Anything, the community's ONNX, 116,528,885 bytes) */
extern const char *const kUrlRedVideo;
constexpr long kBytesRedVideo = 116528885;
bool redVideoPresente();

/* ---- (v1.16) the networks of ~/.local/share/odysseyvk/models and the one that is set ---- Rodolfo: «ofrece descargar la
   red FP32 tambien, sugiere por defecto la fp16, activalas con un toggle, en gris la no descargada y en azul la que si,
   informa que pueden colocar cualquier red en la carpeta ... y la herramienta la empezara a listar». The set one is kept in
   serve.conf's `modelo =` (the one the service gives the viewer) and is sent to the open viewer through the live
   settings. */
struct RedDisco {
  std::string ruta, nombre;
  int conocida = 0;       /* 1 = the fp16, 2 = the fp32, 0 = another of the folder */
  bool presente = false;
  long bytes = 0;
};
std::vector<RedDisco> redesDelDisco(const Valores &v);   /* the fp16, the fp32 and the other .onnx (by name) */
std::string redPuesta(const Valores &v);                 /* the one the viewer starts with; empty = none */
bool ponerRed(const std::string &ruta, std::string *aviso);
/* (v1.16) the networks only for videos (Video Depth Anything and the .onnx with «video» in their name) and the set one, in
   `modelo_video =` (empty = videos go with the usual one) */
std::vector<RedDisco> redesDeVideo(const Valores &v);
bool ponerRedVideo(const std::string &ruta, std::string *aviso);

/* ---- the update (v0.95) ------------------------------------------------------------------ The new version is looked at
   in the VERSION file of the repository's main branch on GitHub. The check is a separate `curl` (like the download):
   `comprobarActualizacion` starts it, `vigilarComprobacion` is called now and then and returns true when it ended (it
   leaves the result in the state file `actualizacion`: `remota = 0.95` and `hora = ...`), and `estadoActualizacion` reads
   it. */
extern const char *const kRepoGitHub;
extern const char *const kUrlVersionRemota;
extern const char *const kUrlLatestRelease;
struct Actualizacion {
  std::string remota;     /* the version on GitHub (empty = never looked at or it could not be) */
  bool pendiente = false; /* remota is newer than the installed one */
  bool alDia = false;     /* it was looked at and the installed one is the latest */
  long hora = 0;          /* when it was looked at (seconds since 1970) */
};
bool versionMasNueva(const std::string &a, const std::string &b);   /* a > b, comparing number by number */
std::string versionFromReleaseTag(const std::string &tag);
bool comprobarActualizacion(std::string *err);
bool vigilarComprobacion();
bool comprobacionEnMarcha();
Actualizacion estadoActualizacion();
/* `spatialhub update` / `spatialhub uninstall` in a transient systemd unit (outside the service, which is going to be
   restarted or removed) */
bool lanzarActualizacion(std::string *err);
bool lanzarDesinstalacion(std::string *err, bool all = false);   /* (v1.93) `all`: with the add-ons */
/* (v1.14) the Steam parameter for DLSS's depth (`ODYSSEYVK=1 %command%`) to the clipboard: the Copiar button at the foot of
   the Juegos tab. False with the reason if there is neither KDE's clipboard nor wl-copy */
bool copiarParametroSteam(std::string *err);
/* (v1.16) the checkbox at the foot of Juegos: sets or removes ODYSSEYVK=1 in what goes for all the games and takes it to
   Steam. The games that have it set or removed their own way (in Integraciones) keep it like that */
bool alternarOdysseyTodos(const std::vector<Juego> &juegos, std::string *aviso);
/* (v1.17) the menu of the FPS box's tile: what can be watched (each card separately and what makes sense here of
   MangoHud's), with what is chosen ticked. `claves` goes in parallel with `rotulos` */
void opcionesMonitor(std::vector<std::string> &rotulos, std::vector<bool> &marcadas, std::vector<std::string> &claves);
/* ticking or unticking one: it goes to serve.conf (`monitor = ...`) and to the open viewer (the order `monitor`) */
bool alternarMonitor(const std::string &clave, std::string *aviso);

/* What the panel shows: it fills tabs and rows from the values and the library. `ids` comes out aligned with the rows and
   says what each one is ("modo", "rastreo", "auto:zen", "juego:1332010"...), to know what to touch when it is clicked. */
void llenar(Hud::State &st, const Valores &v, const std::vector<Juego> &juegos, std::vector<std::string> &ids);

/* A hit on the row `id` (with `sub` = which option or which button, and `frac` = where the slider is). It writes serve.conf
   and tells the open viewer if the change is noticed at once. `soltado` = false while a slider is being dragged: then only
   the viewer is told (it is seen at once) and serve.conf is written once, on releasing.
   Returns true if something changed; `aviso` brings the sentence for the panel's footer and `cerrar` asks to close the
   panel (on launching a game). */
/* The shortcuts (v1.09): the action waiting for its new combination (empty = none). The panel passes each pressed
   combination to `teclaCapturada`, which checks it and saves it in serve.conf; true if something changed that has to be
   repainted. `cancelarCaptura` stops waiting. */
const std::string &capturando();
bool teclaCapturada(const std::string &combo, std::string *aviso);
void cancelarCaptura();
bool aplicar(const std::string &id, int sub, float frac, bool soltado, const std::vector<Juego> &juegos,
             std::string *aviso, bool *cerrar);
bool updateRecenterNotice(std::string &footer, double monotonicSeconds);
/* (3.0.6) a settings file had two options that break each other (option_conflicts.h): the sentence for the footer, once */
bool conflictNotice(std::string &footer);

/* ---- the Integraciones tab (v1.15, number 2): Steam's launch options (see integraciones.h) ---- The text field being
   typed in (`idEditando`, empty = none) and what reaches it from the keyboard: `teclaTexto` returns true if it has to be
   repainted. Return or Tab save what was typed (and it is written in Steam like any change), Esc leaves it as it was,
   Ctrl+V pastes. `terminarTexto` saves what was typed (a click on something else or the panel closing). */
bool editandoTexto();
const std::string &idEditando();
bool teclaTexto(const std::string &combo, const std::string &texto, const std::vector<Juego> &juegos, std::string *aviso);
bool terminarTexto(const std::vector<Juego> &juegos, std::string *aviso);
void cancelarTexto();
void clearLibrarySearch();
/* the tab requested by the last thing clicked (a cover's gear opens its game's Integraciones), only once; -1 = none */
int tomarPestana();
/* (3.0.56) the bug report's page is open in Ajustes (its back returns to the list or the tiles it came from) */
bool reportOpen();
void cleanAutomaticReports();
bool archiveRunning();
bool windowsSetupRunning();
bool takeArchiveResult(std::string *notice);
/* (3.0.44) «Centrar la postura» (1) or «Calibrar la cabeza» (2) asked for by the last click, once; 0 none. (3.0.56) Only 2 is asked for now */
int takeHeadCalibration();
/* the monitor (EDID key, model) and camera (`monitor` or `webcam`) the head is calibrated for here */
void headCalibrationTarget(std::string *key, std::string *model, std::string *camera);
/* (3.0.30) Ajustes by sections (settings_sections.h): the one open, by its key («display», «smoothness»…); empty, the home of tiles.
   What `ctl hud` and the tests open; the panel goes through aplicar («ajustes:abrir:KEY», «ajustes:inicio») */
/* (3.0.56) answers asked apart came: the package manager's for Complementos' cards, or nvidia-smi's first figures. Fill Ajustes'
   list again; true once per arrival */
bool answersCame();
/* (3.1) a pinned tab dragged out of the row, and one moved to another's place in it (pinned_tabs.h) */
void unpinTab(int tab, std::string *aviso);
void movePinnedTab(int fromTab, int toTab);
/* A tab can go to either horizontal edge or back to the current side column. -1 appends at that edge. */
bool moveTabToBand(int tab, int side, int beforeTab);
/* A tile only joins a band after a tab has enabled splitting. With band = -1 it follows the anchor or the primary row. */
bool pinTabAt(const std::string &key, int beforeTab, std::string *aviso, int band = -1);
bool neuralHere();
bool offloadAvailable(const std::string &connector);
void settingsSection(const std::string &key);
void accountView(int store);
const std::string &settingsSection();
/* (v1.88) whether something was just opened in the browser (a report, the request for a monitor's 3D): the hub leaves, as it would cover it.
   Rodolfo: «que al intentar mandar un informe a github al momento de dar enviar se oculte el hub para el navegador» */
bool takeBrowser();
/* the Integraciones of all the games (on clicking their lozenge), or one's (`ODYSSEYVK_HUD_INTEG` in ctl hud) */
void integracionesDe(const std::string &appid);
/* (v1.18) the game the panel was opened over: the effects tab offers its own */
void juegoDelPanel(const std::string &appid);
/* (v1.18) the panel was opened over a video (a session without a game underneath): in the place of Integraciones, which is
   no use there, goes the videos' upscaling tab (reescala.h) */
void sobreVideo(bool si);
bool excludedFrom3D(const Valores &values, const std::string &app);
bool toggleDesktop3D(const std::string &app, std::string *notice);
/* (v1.18) the screens of the top bar (pantallas.h): choosing one, and what the footer says about it */
void elegirPantalla(int cual);
/* (v1.79) the ids of all the options of the row under the card, the 2D screens' too, as they come */
std::vector<std::string> allOptions();
/* (v1.82) the key the chosen screen's own things are kept by (pantallas::keyOf), and its connector */
std::string keyOfScreen(int which);
/* the screen the panel opens on this time (by its connector), without saving it: the one the viewer tells it */
void pantallaDeAhora(const std::string &conector);
/* (v1.25) `ahora`: on the desktop, the panel goes to that screen at once and what is launched opens on it */
std::string notaDePantalla(int clase, bool ahora = false);
std::string conectorDePantalla(int cual);   /* the connector (DP-4) of the card `cual`, or empty */
/* (v1.18) open the effects page: "*" = those of all the games, or an appid (the HUD test) */
void efectosDe(const std::string &que);
/* (3.2.10) the page Efectos opens on: 0 its effects, 1 neural rendering (the Efectos tab or chip asks for 0) */
void efectosSubTab(int which);
/* (2.7.5) the effects page shows the desktop's (Full 3D mode's) settings */
bool desktopEffectsPage();
/* (v1.15) what, if it changes, requires remaking the Integraciones tab (integ::firma and the button's «Copiado») */
std::string firmaIntegraciones();
/* (3.2.28) Gamepad tab: the Guide owner chosen there waits for Steam to close (its row says so and offers «Cerrar y aplicar») */
bool guideWaitsForSteam();
/* (v1.18) let the effects tab look at the public sources on GitHub by itself (only the real panel; the HUD test does not) */
void fuentesSolas(bool si);
/* (v1.18) that of the public sources of effects (what is checked or downloaded apart) */
std::string firmaEfectos();
/* (2.7.0) the effects preview's line, each time the panel looks: `shown`, it is in sight over a game, at `split` (0..1 of the
   game's picture, from its left). The line then divides the neural rendering inside the game too, at the same place and with
   the same sides: SpatialHub's own renderer, or Neural Forge where it composes. With `shown` false, what was put for it is
   taken back. The panel calls it once more as it closes */
void neuralPreviewLine(bool shown, float split);
/* (2.7.3) A game that runs with Neural Forge and SpatialHub's renderer both loaded has one of them acting, and the other takes over without
   closing the game. The hand-over takes 0.2 to 0.7 s and runs on a thread of its own: `neuralSwitching` says it is on, and
   `takeNeuralNotice` gives, once, the sentence for the panel's footer when it ends. `neuralToggle` (the panel's F9 and the controller's X)
   starts it from the one acting to the other, and returns false when there is no such game under the panel (the key is not for it) */
bool neuralToggle(std::string *notice);
bool neuralSwitching();
bool takeNeuralNotice(std::string *notice);
/* (2.7.5) the plugin's own models (neural_models.h): once per loop of the panel. `onNeuralTab`: Efectos' neural tab is in sight. It starts nothing while
   «MODELOS» is folded; true when the rows should be filled again, and `notice` the end of an import, a download or a removal when one ended */
bool neuralModelsTick(bool onNeuralTab, std::string *notice);
/* (v1.25) the Efectos tab is on «Otros efectos» with ShaderBeam and its debug view on (according to what was last filled):
   the panel goes to its column and leaves the viewer with the line and the bars in sight */
bool hazALaVista();
/* (v1.69) the page in sight is the videos' ShaderBeam, whose debug view is only in the column */
bool debugOnlyInColumn();
/* (v1.70) what ShaderBeam's «Automático» row says now: the panel remakes it when it changes */
std::string hazAutoFirma(const Hud::State &st);
/* for ctl hud: as if `texto` were being typed in the field `clave` */
void probarEdicion(const std::string &clave, const std::string &texto);
/* (2.8.2) the plugin picker of the first start (State::picker). `pickerDue`: it has not been shown (no plugins.conf and no `first-run` mark in
   ~/.config/spatialhub; SPATIALHUB_PLUGIN_PICKER=1 brings it out anyway, =0 never). `pickerMarkShown` writes the mark once it is in sight.
   `pickerStart` puts it up; `pickerAnswer` takes a click or A on it (HitPickerRow with its row, HitPickerMain, HitPickerSkip) and returns
   true when it closed; `pickerTick`, a few times per second, starts what waited and says whether it must be painted again. `pickerDemo`
   (ctl hud) paints it in a phase (choose, chosen, notice, working) without starting anything */
bool pickerDue();
std::string pickerMarkPath();
void pickerMarkShown();
void pickerStart(Hud::State &st);
void pickerFill(Hud::State &st);
bool pickerAnswer(Hud::State &st, int hit, int row, std::string *notice);
bool pickerTick(Hud::State &st);
void pickerDemo(Hud::State &st, const std::string &phase);

}  /* namespace prefs */

#endif

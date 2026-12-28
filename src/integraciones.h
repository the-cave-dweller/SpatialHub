/* integraciones.h — the Integraciones tab (v1.15): what goes in each game's Steam launch options, put by pieces (the Vulkan
   layers, a command in front, gamescope) instead of written by hand.

   Rodolfo: «si suelo ejecutar otras capas de parametros de steam puedes tener una pestaña de Integrations?, quiero
   que tenga parametros de lanzamiento de steam que se puedan activar y desactivar para todo» and «quiero que cada
   juego tenga su herramientita para personalizar esto»; and when asked how to carry it: «Write the whole line to
   Steam».

   What goes for all the games and each one's own live in ~/.config/spatialhub/integraciones.conf: each game takes
   everybody's except what it has of its own. The whole line is written in Steam's localconfig.vdf, which Steam only reads
   on starting and rewrites on exiting: with Steam open it stays pending and the service writes it when it closes (a copy of
   the file is kept first). What was changed from outside (by hand in Steam, or Neural Forge) is taken as the game's own:
   nothing is lost. A line that cannot be read (with `;`, `&&`, pipes...) is left as it is. */
#ifndef ODYSSEY_INTEGRACIONES_H
#define ODYSSEY_INTEGRACIONES_H

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "launch_decision.h"
#include "offload.h"
#include "ownlist.h"

namespace integ {

using Ajustes = std::map<std::string, std::string>;

/* the keys, in the tab's order:
     odysseyvk mangohud vkdaedalus neural_forge vkbasalt   the variables (1 = set, 0 = not)
     mako                                                 (v1.18) ENABLE_MAKO: MAKO's frame generation
     nf_offload                                           (v1.18) Neural Forge's model on the second card:
                                                          NEURAL_FORGE_OFFLOAD_GPU (see secundariaNf)
     nf_trial                                             (2.6.25) with it, Neural Forge's own trial of the game's card:
                                                          auto (its default: the faster card keeps the model) or off
                                                          (NEURAL_FORGE_OFFLOAD_TRIAL=off: it stays on the second card)
     juego_tarjeta                                        (v1.18) the game's card if it is not the 3D monitor's: its PCI
                                                          address, or empty (see tarjetasParaJuego). Not applied since
                                                          2.6.12; kept so that what was saved then is still read
     tarjeta_render                                       (2.6.20) the card the game is drawn on, by its PCI address; empty
                                                          = the one that shows it (renderCard, offload.h)
     otros                                                other variables, as they are: «DXVK_HUD=fps PROTON_LOG=1»
     vkdaedalus_run comando                               in front of the game: vkdaedalus-run and one by hand
     gamescope reescalado filtro render salida escala     gamescope: filter fsr|nis (-F), render and output «AxB»
     pantalla_completa cursor gs_otros                    (-w -h, -W -H; "" = not set), scale -S, -f, the cursor
     native                                               gamescope without upscaling and at the monitor's resolution: the
                                                          line says no size (see isNative)
     opciones                                             after %command%: «--launcher-skip»
     cpu_cores                                            (3.5.12) auto | cache | frequency | off: the game's CPU cores on
                                                          a CPU with two L3 sizes, set by `spatialhub game` (cpu_placement.h);
                                                          it adds nothing to the line */
const std::vector<std::string> &claves();
/* each key's default (everything off; gamescope, if set, at 2048x1536 over 3840x2160 stretched) */
const Ajustes &deFabrica();
bool esInterruptor(const std::string &clave);

/* gamescope goes at the resolution of whichever monitor the game is on, without upscaling: no -w -h -W -H nor -S in the line. On its own
   gamescope would give the game 1280x720: `spatialhub game`, which then always goes in the line, gives it the monitor's before it starts
   (aspect::fit). Rodolfo: «add monitor, resolution to the launch list on upscalers in case you want to open the game with gamescope even
   without upscaling if used remove the resolution commands from the parameter». `render` and `salida` stay as they were, for going back */
bool isNative(const Ajustes &a);

/* the resolutions chosen by their abbreviation (Rodolfo: «solo las abreviaturas de cada una, no ambas
   medidas»): HD, HD+, FHD, QXGA, QHD, 4K */
struct Resolucion { const char *abrev, *medida; };
const std::vector<Resolucion> &resoluciones();

/* what is installed on the computer, per key (the other keys, always): a layer, if some implicit Vulkan layer manifest is
   turned on with its variable (enable_environment, where the Vulkan loader looks for it); vkdaedalus_run and gamescope (and
   the upscaling), if their command is in the PATH. It is looked at again only if those folders change (Rodolfo: «que esten
   en gris todos los que no esten instalados en el equipo») */
bool instalado(const std::string &clave);
/* ENABLE_VKDAEDALUS and vkdaedalus-run are one or the other (Rodolfo: «que enable_vkdaedalus no permita habilitar
   vkdaedalus-run y viceversa»): the key that cannot be set with this one, or "" */
const char *excluyente(const std::string &clave);

/* ---- the state: integraciones.conf ---- */
struct SteamChange {
  ownlist::Kind kind;
  std::string piece;
  std::optional<std::string> previous;   // Empty string for an addition, absent if the earlier value was not saved.
};
struct Juego {
  Ajustes propios;          /* what this game has different from everybody's */
  bool visto = false;       /* its Steam line has been read at some time */
  std::string lineaSteam;   /* the last one seen (or written) in Steam: if it changes, it was changed from outside */
  bool propia = false;      /* its line cannot be read: it is left as it is */
  std::string nfExe;        /* the NEURAL_FORGE_TARGET_EXE its line brought (if Neural Forge does not give it) */
  std::string nfGpu;        /* (v1.18) the NEURAL_FORGE_OFFLOAD_GPU its line brought, if it is not secundariaNf's */
  std::vector<SteamChange> offers;   /* (v1.90) launch options added from Steam and offered for the lists */
  std::string written;      /* (1.98) a game of another store: what SpatialHub put in its file the last time (stores::write) */
};
struct Estado {
  Ajustes todos;            /* complete: the defaults with what was changed on top */
  std::map<std::string, Juego> juegos;   /* per appid */
};
std::string rutaConf();
Estado cargar();
bool guardar(const Estado &e, std::string *err = nullptr);
/* what holds for a game: everybody's with its own on top. (v1.18) Except ODYSSEYVK in a game with anticheat, which comes
   out off: our layer does not go in it (see sinCapa) */
Ajustes efectivo(const Estado &e, const std::string &appid);
/* (v1.25) the same, with ENABLE_MAKO decided here and not by its switch, which is no longer seen in the panel (see
   linea()): without gamescope, set (with MAKO installed); with gamescope, only if that game has its frame generation on
   (its MAKO profile). It is what goes to linea() */
Ajustes paraLinea(const Estado &e, const std::string &appid);
/* (2.6.17) what launch_decision.h is asked with, for the line and for the launcher alike:
     - `generatorOf`: who generates that game's frames, from what is kept of it (Weft's choice, MAKO's profile);
     - `wsiSaid`: what the game's own variables («Otros parámetros», and what its Steam line carries before gamescope) say
       about gamescope's WSI layer;
     - `launchInput`: the whole question, from a game's settings.
   paraLinea leaves the generator in `kGeneratorKey` of what it returns, for recipe(): it is not a setting and is never kept */
inline constexpr const char *kGeneratorKey = ".generator";
launchdecision::Generator generatorOf(const Estado &e, const std::string &appid);
launchdecision::Said wsiSaid(const Ajustes &a);
launchdecision::Input launchInput(const Ajustes &a, const std::string &appid, launchdecision::Generator generator);
/* (2.6.32) the game's own WSI words in «Otros parámetros» and before gamescope that are left out of its launch. (3.0.4) They
   only go where MAKO or lsfg-vk generates in the game (launchdecision::wsiWordKept); empty otherwise. The generator is the one
   in `kGeneratorKey` (paraLinea). They are left out of the line, never out of what is kept */
std::vector<std::string> ignoredWsiWords(const Ajustes &a);
/* (3.0.4) lsfg-vk turned on by the game's own variables (launchdecision::enablesLsfgVk) */
bool ownLsfgVk(const Ajustes &a);
/* (2.6.20) where a game's ReShade effects run, the `efectos_juego` key (0 the viewer, the default; 1 inside the game), and the
   layer that takes them there (launch_decision.h, effectsLayer):
     - `rutaCapaEfectos`: the config SpatialHub writes for the layer, ~/.config/spatialhub/effects/layer/APPID.conf;
     - `effectsOf`: the layer for those settings (with what is installed, unless kEffectsLayerKey already says it);
     - `addEffectsKeys`: leaves the layer and the config path in the hidden keys recipe() reads (paraLinea does it) */
/* where the effects of that game, running now, were launched to run: 1 inside it, 0 in the viewer, -1 not running (its processes
   are found by SteamAppId in /proc). The panel says with it that a change waits for the next launch */
int runningEffectsInGame(const std::string &appid);
inline constexpr const char *kEffectsLayerKey = ".effects_layer";
inline constexpr const char *kEffectsConfigKey = ".effects_config";
inline constexpr const char *kEffectsViewerOnlyKey = "efectos_solo_visor";
// Keep the original key for existing profiles. This policy covers all managed game layers.
bool gameLayerKey(const std::string &key);
// A per-game shield adds to platform detection. Clearing it restores detection.
bool effectsViewerOnly(const Estado &e, const std::string &appid);
bool managedEffectsConfig(const std::string &path);
std::string rutaCapaEfectos(const std::string &appid);
launchdecision::EffectsDecision effectsOf(const Ajustes &a);
void addEffectsKeys(Ajustes &a, const std::string &appid);
/* (v1.18) the anticheat because of which that game goes without SpatialHub's layer («EasyAntiCheat», «VAC»...), or empty
   (anticheat.h) */
std::string sinCapa(const std::string &appid);
/* changes a key in all (empty appid) or in one game: if it ends up equal to everybody's, it is no longer its own.
  The upscaling turns gamescope on; turning gamescope off turns the upscaling off (Rodolfo: «la casilla de reescalado
  Gamescope, que al activarla se active lo de gamescope») */
void fijar(Estado &e, const std::string &appid, const std::string &clave, const std::string &valor);
/* (v1.93) the lines of Steam that carry something of ours, without it (ownlist::withoutUs): what goes there before uninstalling */
std::map<std::string, std::string> linesWithoutUs(bool mako);
/* (v1.90) how many pieces are offered, of all the games. It is looked at again only if Steam's file or ours changes */
struct Offer {
  std::string appid;
  ownlist::Kind kind;
  std::string piece;
  std::optional<std::string> previous;
};
std::vector<Offer> offers(const Estado &e);
bool restoreOffer(Estado &e, const std::string &appid, ownlist::Kind kind, const std::string &piece);
size_t offersNow(const std::vector<std::string> &appids);
/* the game takes everything from everybody's again (and if its line could not be read, SpatialHub starts carrying it) */
void comoTodos(Estado &e, const std::string &appid);

/* ---- the line ---- */
/* (1.98) what some settings put around the game, by pieces. Steam's line is made with it (linea), and each of the other
   stores takes each piece into a field of its own (tiendas.h) */
struct Recipe {
  bool gamescope = false;
  bool gameWrapper = false;  // Required for Neural Forge, installed MAKO, or native Gamescope.
  std::string steamOuter, steamEnv;  // Environment before Gamescope and env invocation for quoted game assignments.
  std::vector<std::string> gsArgs;   /* gamescope's arguments, without its name or the «--» */
  /* the same, by parts, for the stores with a gamescope of their own */
  std::string render, output;        /* «2048x1536»; empty: not said (the monitor's, isNative) */
  std::string filter, scale;        /* -F fsr|nis (only with the upscaling), -S stretch */
  bool fullscreen = false, cursor = false, hdr = false, vrr = false;
  std::string gamescopeRenderDevice;  // Device selected by the render-card setting.
  std::string gsOther;               /* the rest of gamescope's, as it is */
  std::vector<std::string> vars;     /* «NAME=value», as they go in the line; «Otros» goes whole, as the last one */
  std::vector<std::string> front;  /* the commands in front of the game («spatialhub game», «vkdaedalus-run», Comando) */
  std::string options;              /* after the game */
  bool empty() const { return !gamescope && steamOuter.empty() && vars.empty() && front.empty() && options.empty(); }
};
Recipe recipe(const Ajustes &a, const std::string &nfExe, const std::string &nfGpu = std::string(), bool makoEscala = false);
/* the launch line of some settings, with Neural Forge's executable if it is set:
   gamescope -w 2048 -h 1536 -W 3840 -H 2160 -S stretch -f --force-grab-cursor -- env MANGOHUD=1 ... %command% --x */
std::string linea(const Ajustes &a, const std::string &nfExe, const std::string &nfGpu = std::string(), bool makoEscala = false);
/* (v1.18) `makoEscala`: the game upscales with MAKO (its profile; makoEscalaDe). Rodolfo: «que los botones de factor esten
   ligados a la resolucion de gamescope, para no confundir y poder quitarlos»: MAKO's factor is output / render
   (factorMako), and then gamescope does NOT upscale: it opens the game at the output resolution (-w -h = -W -H) and MAKO is
   the one that draws at the render one. The render one travels in the line as ODYSSEYVK_RENDER=AxB, so that leerLinea gives
   it back (otherwise, on reading the line back the render one would become the output one) */
struct Estado;
bool makoEscalaDe(const Estado &e, const std::string &appid);
/* MAKO's upscaling factor with those settings: the height of `salida` over the height of `render`, from 1 to 2 (what MAKO
   admits); 0 if not known */
double factorMako(const Ajustes &a);
/* what a Steam line says: `ajustes` only brings the keys the line decides (without gamescope it says nothing about its
   resolution). False if it cannot be read. */
struct Leida {
  Ajustes ajustes;
  std::string nfExe;
  std::string nfGpu;   /* (v1.18) the line's NEURAL_FORGE_OFFLOAD_GPU if it is not secundariaNf's (empty: ours) */
  bool makoRender = false;   /* (v1.18) it carries ODYSSEYVK_RENDER: the render one is that, and gamescope goes to the output one */
  bool faltaWsi = false;   /* (v1.18) it carries gamescope without DISABLE_GAMESCOPE_WSI=1 (or, with its HDR, without __NV_DISABLE_EXPLICIT_SYNC=1): it may crash
   like that */
  bool gamescopeHasDevice = false;
  size_t gamescopeSeparator = std::string::npos;  // Start of the Gamescope -- in the saved line.
  bool wrapped = false;  // A recognized wrapper in executable position.
  size_t commandOffset = std::string::npos;  // Where a missing wrapper can be inserted in the original line.
  std::string migratedLine;  // Original line with only incompatible or duplicate wrappers replaced.
  std::string oldSeparatorCommand;  // Exact custom field an earlier importer could save after the wrapper.
};
/* (2.6.17) `generator`: who generates the game's frames, as it decides which sync variable is the line's own (launch_decision.h) */
bool leerLinea(const std::string &linea, Leida &l, launchdecision::Generator generator = launchdecision::Generator::None);

/* ---- Steam ---- */
std::string raizSteam();
std::string rutaLocalconfig();   /* that of the account last logged in with (read again if loginusers.vdf changes) */
/* Steam is open: as steam.sh itself looks at it, the process of ~/.steam/steam.pid alive (and called steam); without that
   file (Flatpak's Steam), a `steam` or a `steamwebhelper` of this user in /proc */
bool steamAbierto();
/* (3.2.28) the process steamAbierto() sees (0: closed, or not known): another number is another run of Steam */
long steamPid();
/* (3.0.4) no Steam process of this user left at all (the whole /proc, not only steam.pid): before writing after closing it */
bool steamCerradoDeVerdad();
/* what, if it changes, changes what the tab shows: the dates of localconfig.vdf, integraciones.conf and the mark, whether
   Steam is open and the folders of what is installed. The panel looks at it every two seconds and only remakes the tab if
   it is another one (before, it remade it whole: reading and parsing the ~100 KB of localconfig.vdf and walking /proc) */
std::string firma();
/* appid → its launch options (those that have none do not appear) */
std::map<std::string, std::string> steamPlayHistory();
bool leerSteam(std::map<std::string, std::string> &opciones, std::string *err = nullptr);
/* writes those lines (appid → line) in localconfig.vdf with Steam closed: first it keeps a copy in
   ~/.local/state/odysseyvk/steam/ (the first of all stays for ever), writes apart and changes the file in one go, and
   checks what was written by reading it back */
bool escribirSteam(const std::map<std::string, std::string> &lineas, std::string *respaldo, std::string *err,
                   const std::vector<std::string> &superposicion = {});
/* (v1.34) the games that go with gamescope and have Steam's overlay off (Properties → General), and turning it on for them,
   with Steam closed. Rodolfo, with Stray: «note que el mando de xbox ya no sirve», «arregla el control de xbox». Inside
   gamescope Steam knows which game has the focus through its overlay, and with the focus it activates the gamepad for it.
   Returns to which ones (empty: none); `superposicion_gamescope = no` in serve.conf turns it off */
std::vector<std::string> superposicionApagada(const std::vector<std::string> &appids);
// Steam Guide focus: 1 = Steam, 0 = Hub, -1 = unknown. An explicit Hub reservation
// also disables Guide chords until the previous setting for this Steam account is restored.
int guiaDeSteam();
bool guiaASteam(bool steamTakes, std::string *respaldo, std::string *err);
// Service sync while Steam is closed. Only the "no" preference reserves chords.
bool syncSteamGuide(const std::string &preference, std::string *backup, std::string *err);
/* (3.2.24) The preference the service syncs, from serve.conf's `guia_a_steam` and `mando` lines (`hasGuide`/`hasPad`: whether
   the line is there). A missing `guia_a_steam` with the controller on is "no", the panel's own default (preferencias.cpp:
   guiaASteam false): the Guide button opens the hub's wheel, and Steam must not also act on that press. Until 3.2.24 a missing
   line reserved nothing, and after Rodolfo's settings were lost on 8 Dec (`guia_a_steam = no` with them) Steam got its Guide
   chords back and opened its overlay every time the wheel opened. With the controller off, "" (nothing claimed) as before */
std::string guidePreference(bool hasGuide, const std::string &guide, bool hasPad, const std::string &pad);
/* (3.2.28) guidePreference() of the serve.conf on disk */
std::string guideWanted();
/* (3.2.28) Pure, nothing is read or written: whether the text of a localconfig.vdf lacks what `preference` asks for, with the
   same wanted values as the service's write (`Controller_CheckGuideButton`, `SteamController_Enable_Chord`). `record` is the
   content of that account's chord recovery record ("" when its chords are not reserved). False for a file the sync could not
   edit either. `found` gets what the file has and what is wanted, in English, for the log.
   The service only writes with Steam closed, so with Steam open a difference is a change that waits: on 12 Dec 2026 Rodolfo's
   Guide opened Steam's overlay with the wheel all morning with `guia_a_steam = no` in serve.conf, Steam having been open since
   before the setting came back, and nothing said so */
bool steamGuideDiffers(const std::string &localconfig, const std::string &preference, const std::string &record = std::string(),
                       std::string *found = nullptr);
/* (3.2.28) the same for the selected account's file and record, read only (it answers with Steam open too): "" when the file
   has what is wanted or cannot be read, else steamGuideDiffers' `found` */
std::string steamGuidePending(const std::string &preference);
std::vector<std::string> encenderSuperposicion(const std::vector<std::string> &appids, std::string *respaldo, std::string *err);

/* Neural Forge: appid → its executables («PlayRDR2.exe,RDR2.exe»), from `neural-forge-cli games` (Rodolfo: «este
   ultimo no lo preguntes, escanealo de neuralforge y añadelo al respectivo juego si activan NEURAL_FORGE_ENABLE=1»).
   Looked at once per process; empty if it is not installed */
const std::map<std::string, std::string> &exesNeuralForge();
/* the executable a game with Neural Forge on carries: Neural Forge's or, if it does not give it, its line's */
std::string exeDe(const Estado &e, const std::string &appid);

/* (v1.18) The second card, for Neural Forge's offloading (Rodolfo: «añade el interruptor del offloading de Neural Forge en
   Integraciones», «remember that neural needs a parameter to offload and needs the game added to their list and the
   parameters on the game», «remember to consider some users use x8»). Neural Forge wants it in
   `NEURAL_FORGE_OFFLOAD_GPU=vendor:model@address` (or its number, which changes with the list's order) and never writes it
   by itself: it is set by hand. The main one is the 3D monitor's (serve.conf's `pantalla` output, the hub's or, without
   any, the one that says «G90XF» in its EDID; otherwise, the one that booted the computer, boot_vga): the game and the 3D
   stay there. The second one, an NVIDIA that is not that one (Neural Forge asks for an RTX 40 or newer: it checks that
   itself); with several, the one with most link. The link is what it really gives: the lesser of the card and its slot
   (MEASURED on Rodolfo's computer: the 5080 can do PCIe 5.0 x16 and its slot, 0000:04:00.0, only 4.0 x4), not the current
   one, which drops speed at rest */
struct Secundaria {
  std::string pci;       /* «0000:05:00.0» */
  std::string ids;       /* «10de:2c02» */
  std::string nombre;    /* «RTX 5080» */
  int gen = 0;           /* the PCIe generation the link gives (4 = PCIe 4.0) */
  int ancho = 0;         /* the lanes the link gives (x4) */
  int anchoTarjeta = 0;  /* those the card could do (x16) */
  bool delMonitor = false;   /* it also drives the 3D monitor (the game on another: «Tarjeta del juego») */
  std::string valor() const { return ids + "@" + pci; }
};
/* false if there is no second NVIDIA. `pciJuego`: the card the game goes on (`juego_tarjeta`); empty = the 3D monitor's */
bool secundariaNf(Secundaria &s, const std::string &pciJuego = std::string());
/* the PCI address of the card that drives the 3D monitor */
std::string pciMonitor3d();

/* (v1.18) The game's card, with the 3D monitor on another one (Rodolfo: «haz una opcion de offload con el monitor conectado
   a otra tarjeta tambien, analiza si debe arrancar ahi o tener un segundo monitor»). By default the game goes where Proton
   puts it (the monitor's, normally). `juego_tarjeta = 0000:01:00.0` sends it to that one: DXVK_FILTER_DEVICE_NAME and
   VKD3D_FILTER_DEVICE_NAME (DX9 to DX12, by the name the game sees) and MESA_VK_DEVICE_SELECT (native Vulkan, the order of
   the cards; without _FORCE_DEFAULT_DEVICE, which would hide the others from Neural Forge too). Each game frame then
   crosses PCIe to the monitor's (KWin copies it): the slower link of the two rules */
struct TarjetaJuego {
  std::string pci, ids, nombre;   /* «0000:01:00.0», «10de:2684», «RTX 4090» */
  std::string filtro;             /* what DXVK and vkd3d-proton look for in the Vulkan name; empty = there is no safe one */
  bool delMonitor = false;
  /* where the game goes without being told anything: DXVK and vkd3d-proton take the first discrete one of Vulkan's list,
     which on NVIDIA goes by PCI address (the lowest). It does not have to be the 3D monitor's */
  bool predeterminada = false;
  int gen = 0, ancho = 0;
};
/* the discrete ones (NVIDIA and AMD without the processor's), the 3D monitor's first. `juego_tarjeta` empty = the default
   one; the variables are only written for another */
const std::vector<TarjetaJuego> &tarjetasParaJuego();
/* (2.6.12) the game's card: always the one that shows the image, the current monitor's (gpus::displayCard3d: SpatialHub's display,
   else the 3D monitor by its EDID, else the boot card), whatever `juego_tarjeta` says. Empty when none is known */
std::string pciJuego();
// The launch, the panel and the live switch share the same single-GPU policy.
bool forgeUsesTwoCards(const Ajustes &settings, bool launchEnvironment = false);
/* (3.5.6) NEURAL FORGE'S ROUTE (launch_decision.h, forgeRoute): with one GPU the old rules; with two, only the route where
   Neural Forge 4.8 hands its finished frame to the viewer on the monitor's card. forgeUsesTwoCards is !forgeRoute().allowed,
   so its callers keep their meaning. What only a launch knows (gamescope, its HDR, a generator in the game) comes in `facts`;
   without them the settings say what they can. An empty `outputConnector` is the monitor chosen for games */
struct ForgeLaunchFacts {
  bool insideGamescope = false, hdrWanted = false, generatesInGame = false;
};
struct ForgeRoute : launchdecision::ForgeRoute {
  std::string offloadGpu;   /* the monitor's card for NEURAL_FORGE_OFFLOAD_GPU, «10de:2c02@0000:02:00.0» */
  std::string socket;       /* where the viewer listens for the finished frames (forge_sink_path.h) */
  std::string outputName;   /* the monitor card's name, for the log */
};
ForgeRoute forgeRoute(const Ajustes &settings, bool launchEnvironment = false, const std::string &outputConnector = std::string(),
                      const ForgeLaunchFacts *facts = nullptr);
/* (2.6.20) the computer's cards as the Offload section counts them (offload.h): each one's link (the lesser of the card and
   its slot, like Secundaria's) and the speed it runs at as read now; the processor's own is among them, marked */
std::vector<offload::Card> offloadCards();
/* (2.6.20) the card a game with those settings is DRAWN on: its `tarjeta_render` if it names a dedicated card of this
   computer, and if not the card that shows it (pciJuego). Empty when neither is known */
std::string renderCard(const Ajustes &a);
/* (2.6.12) the connector of the monitor chosen for games (`pantalla_hub` with `game_display_identity`, else the 3D monitor
   by its EDID); empty when none is connected */
std::string gameDisplayConnector();
/* (2.6.12) the KWin rule that opens gamescope's window at (x, y), the top left corner of `output` (logical coordinates); an
   empty `output` removes it. True when kwinrulesrc changed (and KWin was told); `said` tells what */
bool gamescopePlacementRule(const std::string &output, int x, int y, std::string *said = nullptr);
/* a game's own NEURAL_FORGE_OFFLOAD_GPU (the one its line brought), or empty: secundariaNf's */
std::string gpuDe(const Estado &e, const std::string &appid);
/* (2.6.25) Neural Forge's second card, as launch_decision.h (nfSecondCard) is asked about it. Rodolfo: «¿Y consideraste que
   neuralforge tiene dos modos de offload?, uno a segunda tarjeta y uno yendo y volviendo».
     - `nfInput`: from a game's settings (`nf_offload`, `nf_trial`, gamescope). Whether the second card also shows the frame
       (`secondPresent`) and where the model acts (`placement`, 0 to 3) are settings Neural Forge keeps itself
       (neural_forge_ctl.h): the line needs neither, the panel passes both. The layer and the desktop's card are the caller's;
     - `neuralForgeLayerPath`: the installed layer's library (ODYSSEYVK_NEURAL_FORGE_LAYER, else the `library_path` of the
       manifest that NEURAL_FORGE_ENABLE turns on, else its folder in the home); empty when it is not found;
     - `neuralForgeLayer`: what that layer can do with a second card (nfctl::layerIn), read again only when the file changes */
launchdecision::NfInput nfInput(const Ajustes &a, bool secondPresent = false, int placement = 0);
std::string neuralForgeLayerPath();
launchdecision::NfLayer neuralForgeLayer();

/* ---- bringing up to date and writing ---- */
/* takes what was changed in Steam from outside since last time (the new becomes the game's own); true if the state changed */
bool sincronizar(Estado &e, const std::vector<std::string> &appids, const std::map<std::string, std::string> &steam);
/* appid → the line left to be written in Steam (those that already say the same, even in another order, do not appear) */
std::map<std::string, std::string> porEscribir(const Estado &e, const std::vector<std::string> &appids,
                                               const std::map<std::string, std::string> &steam);

struct Resultado {
  bool ok = true;
  bool steamAbierto = false;
  int pendientes = 0;   /* games with the line to be written */
  int escritos = 0;
  std::vector<std::string> cuales;   /* the appids written (or to be written) */
  std::vector<std::string> superposicion;   /* (v1.35) those whose Steam overlay was turned on */
  std::string respaldo, error;
  /* (1.98) the other stores' games among the ids (applyStores): written, still to write, the stores they wait for and its
     error (Steam's `ok` and `error` are only Steam's) */
  int storesWritten = 0, storesPending = 0;
  std::vector<int> storesWrittenIn, storesWaiting;
  std::string storesError;
};
/* reads Steam, takes what was changed from outside and, if `escribir` and Steam is closed, writes what is pending; with
   Steam open and something pending it leaves the mark for the service to write it on closing */
Resultado aplicar(const std::vector<std::string> &appids, bool escribir);
/* for the service, every two seconds: with the mark set and Steam closed in two looks in a row (in case it is restarting),
   it writes what is pending; if it cannot, it retries a few times and leaves it (the panel still says it is missing). True
   if it tried to write (what was done, in `r`). `appids` is asked for only when due */
struct Vigia {
  int sinSteam = 0, fallos = 0;
};
bool vigilar(Vigia &v, const std::vector<std::string> &(*appids)(), Resultado &r);
/* the «to be written when Steam closes» mark (~/.local/state/odysseyvk/integraciones-pendiente) */
bool hayMarca();
void ponerMarca();
void quitarMarca();
/* a Steam launch option or a store file still names a legacy wrapper (`odysseyvk juego`); aplicar() rewrites them */
bool legacyWrappersLeft();
/* (3.0.4) the Steam games whose launch option still carries a gamescope WSI variable that no longer applies or omits the configured render device:
   they are written again, like any other change, when Steam is closed */
std::vector<std::string> staleGamescopeLines();

/* (1.98) The games of the other stores (tiendas.h), each one in its store's own file: Lutris at once (it reads it on each
   launch), Heroic and Faugus with their window closed (they rewrite their file from what they have in memory). With one of
   them open and something to write, the mark ~/.local/state/odysseyvk/stores-pending, and the service
   writes it when that store closes (vigilar) */
struct StoresResult {
  bool ok = true;
  int written = 0, pending = 0;
  std::vector<std::string> which;    /* the ids still to be written */
  std::vector<int> waiting;         /* the stores open with something to write (stores::kHeroic...) */
  std::vector<int> writtenIn;       /* the stores written to */
  std::string error;
};
/* the receta of a game (everybody's with its own, as linea() takes them) */
Recipe recipeOf(const Estado &e, const std::string &id);
/* the ids of `ids` (of other stores) whose file does not say yet what they carry */
std::vector<std::string> storesPending(const Estado &e, const std::vector<std::string> &ids);
StoresResult applyStores(const std::vector<std::string> &ids, bool escribir);
bool storesMarkSet();

/* (v1.18) The parameters other programs set and the tab does not carry as a switch of its own (paramspropios.h): the
   variables that turn on each installed implicit Vulkan layer (its `enable_environment`, with the layer's name) and the
   VARIABLE=value pieces there are in «Otros parametros» of all or of some game (what somebody wrote in their Steam line).
   Without those of SpatialHub, MangoHud, vkDaedalus, Neural Forge, vkBasalt and MAKO, which already have their switch, nor
   those Steam and gamescope set by themselves */
struct Detectado {
  std::string pieza;    /* «ENABLE_LSFG=1» */
  std::string origen;   /* «VK_LAYER_LS_frame_generation» or «de una línea de Steam» */
};
std::vector<Detectado> detectarParametros(const Estado &e);
/* (v1.86) the same for any of the lists (ownlist.h): the commands that wrap a game and are installed, and what there is written in the
   Steam lines of all the games and of each one */
std::vector<Detectado> detect(ownlist::Kind k, const Estado &e);

}  // namespace integ

#endif

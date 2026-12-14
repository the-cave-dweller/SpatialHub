#pragma once
/* efectos.h — (v1.18) the ReShade effects (.fx) on games, inside the 3D viewer.
   Rodolfo: «Add a shaders icon to each game on the games tab menu, use the code from daedalus to get them working, and
   use my folder for the shader and lut files ... the shaders must have a toggle pill, each of them a scrollbar and their
   respective setting sliders», «as you can take advantage of depth just as original reshade did».

   vkDaedalus (a vkBasalt with a menu, zlib) runs them INSIDE the game, as a Vulkan layer. Not here: the viewer passes them
   over each frame it captures from the game, before the 3D. That way they are valid for any game (no layer in the game) and
   always have depth, the network's or DLSS's (the one the 3D already uses), where ReShade only has it if the game lets it
   have its depth buffer. They also go over the frames MAKO generates, which reach the viewer through the capture.

   The compiler is ReShade's (ReShade FX → SPIR-V, by crosire, BSD-3), in vkDaedalus's version with its fixes
   (third_party/reshadefx). The .fx and their textures (the LUTs) are read from our own folder, ~/.config/spatialhub/reshade
   (Shaders/ and Textures/, with their subfolders; the first time it is copied from vkDaedalus's or vkBasalt's), or from
   serve.conf's `efectos_carpeta`. The public sources download there.

   The settings: ~/.config/spatialhub/effects/all.conf (General → Efectos: those of all the games) and
   ~/.config/spatialhub/effects/APPID.conf (the effects icon on the cover: those of that game). A game without its own uses
   everybody's. Inside, like vkBasalt's: `effects = A:B`, `disabledEffects = B`, `A.Valor = 1.5`, `A.Vector[1] = 0.2`,
   `A@DEFINE = 1` and `puestos = si|no` (all off at once). An optional `effectRoute[A] = game|viewer`
   selects where to run A. Effects without a route inherit the game's setting. */
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "haz.h"   /* (v1.18) ShaderBeam: its settings go with the effects' */

namespace reshadefx {
struct effect_module;
}

namespace efectos {

/* the effects folder: serve.conf's `efectos_carpeta`, or our own (carpetaPropia), which the first time is copied from
   ~/.config/vkdaedalus/reshade, ~/.config/vkBasalt-overlay/reshade or ~/.config/vkBasalt/reshade (the first one there is;
   without any, empty with Shaders/ and Textures/); empty if it could not be done */
std::string carpeta();
/* (v1.18) Deleting an effect from the folder without losing it: its file goes to `carpeta()/Papelera` (outside Shaders/, so
   it stops appearing in the list; it is recovered from there by hand). The public sources count what is in the bin as «you
   already have it» and do not download it again. Leaves in *destino where it ended up */
bool aLaPapelera(const std::string &ruta, std::string *destino, std::string *err);
/* (2.7.5) and back: the file names in the bin (newest first), and one of them moved back to where it was taken from (noted in
   Papelera/.origins by aLaPapelera; Shaders/ for those binned before that). Rodolfo: «me desapareció mi LUT-RA» */
std::vector<std::string> enPapelera();
bool sacarDePapelera(const std::string &nombre, std::string *destino, std::string *err);
std::string carpetaPropia();   /* (v1.18) ~/.config/spatialhub/reshade */
/* its shader and texture folders (Shaders/ and Textures/ with all their subfolders) */
std::vector<std::string> carpetasSombreadores();
std::vector<std::string> carpetasTexturas();
/* the .fx there are: name (without .fx) → path. If two have the same name, the one nearest to Shaders/ */
std::map<std::string, std::string> disponibles();

enum class EffectRoute { Inherit, Game, Viewer };

struct Efecto {
  std::string nombre;   /* «CRT», like the file without .fx */
  bool activo = true;   /* its pill */
  std::vector<std::pair<std::string, std::string>> valores;   /* «Gamma» → «2.493», «Angle[0]» → «0.005» */
  std::vector<std::pair<std::string, std::string>> defs;      /* «PI» → «3.1415927» (the effect's #define) */
  const std::string *valor(const std::string &clave) const {
    for (const auto &kv : valores)
      if (kv.first == clave) return &kv.second;
    return nullptr;
  }
  void fijar(const std::string &clave, const std::string &v) {
    for (auto &kv : valores)
      if (kv.first == clave) {
        kv.second = v;
        return;
      }
    valores.push_back({clave, v});
  }
  EffectRoute route = EffectRoute::Inherit;
};
struct Ajustes {
  bool puestos = false;          /* the switch for all */
  std::vector<Efecto> lista;     /* in the order they are applied */
  bool propio = false;           /* (when reading) they come from the game's file, not from everybody's */
  haz::Ajustes haz;              /* (v1.18) ShaderBeam (haz.h): it is not a ReShade effect, it runs in the weave on every refresh */
  Efecto *buscar(const std::string &nombre) {
    for (Efecto &e : lista)
      if (e.nombre == nombre) return &e;
    return nullptr;
  }
  bool algoQueAplicar() const {
    if (!puestos) return false;
    for (const Efecto &e : lista)
      if (e.activo) return true;
    return false;
  }
};

enum class EffectRouteIssue { None, GameUnavailable, ViewerDepth, ChainOrder };
struct EffectPartition {
  std::vector<std::string> game, viewer;   // Planned active effects, in chain order.
  EffectRouteIssue issue = EffectRouteIssue::None;
  std::string effect;   // First rejected effect. Both lists are empty on rejection.
  bool valid() const { return issue == EffectRouteIssue::None; }
};
// gameFiles contains the files the chosen game layer can run with these settings. depthEffects is the
// set of names that need viewer depth. An inherited Game preference can use only the compatible prefix.
// An explicit Game request must fit that prefix. An unresolved inherited route defaults to Viewer.
// Plans ignore the master switch so the menu can edit a disabled chain. Replan when enabling an effect.
EffectPartition partitionEffects(const std::vector<Efecto> &chain, EffectRoute inherited,
                                 const std::map<std::string, std::string> &gameFiles, const std::set<std::string> &depthEffects);

/* the defaults: Rodolfo's favourites (the vkdaedalus.conf of 27 Nov), with CRT and DPX off */
Ajustes deFabrica();
/* "" = all the games */
std::string rutaAjustes(const std::string &appid);
/* the game's if it has its own; otherwise, everybody's; otherwise, the defaults */
Ajustes cargar(const std::string &appid);
/* (v1.18) videos carry their own, apart from the games: their «appid» is kVideos (effects/video.conf). Rodolfo: «los
   efectos no sirven en videos», «que los efectos para videos sean recordados de forma independiente». Without their file
   they do not take those of all the games: they start with the defaults, off */
inline const char *const kVideos = "video";
inline const char *const kDesktop = "desktop";
/* (v1.18) the video upscaling (reescala.h): an effect of our own, not in the folder. The viewer puts it first in the chain
   with that name; its .fx (reescala_fx.h) is left in the runtime folder and this is its path (empty if it could not be
   written) */
inline const char *const kReescalado = "OdysseyVK_Reescalado";
std::string rutaReescalado();
bool guardar(const std::string &appid, const Ajustes &a, std::string *err = nullptr);
/* the game goes back to everybody's */
bool quitarPropios(const std::string &appid);
/* (2.6.20) The same effects inside the game, as a Vulkan layer (launch_decision.h, effectsLayer): the text of the config that
   vkDaedalus (VKDAEDALUS_CONFIG_FILE) or vkBasalt (VKBASALT_CONFIG_FILE) reads, in vkBasalt's format, made from these settings
   and the same folder: `effects`, each `NAME = path.fx`, its values and its #defines, the include and texture folders, and
   `enableOnLaunch` from the general switch. vkDaedalus also gets the effects that are off, in `disabledEffects` (its overlay can
   turn them on); plain vkBasalt only those that are on, as it does not know that key. The depth stays off (`depthCapture = off`,
   as in Rodolfo's vkdaedalus.conf): a layer only gets the game's own depth buffer, and reading it is what anticheats look at.
   ShaderBeam is not an effect of the layer: it stays in the viewer. Pure: `disp` is disponibles(), `folder` carpeta() */
std::string textoCapa(const Ajustes &a, const std::map<std::string, std::string> &disp, const std::string &folder, bool vkDaedalus,
                      const std::string &appid);
// Write a layer template from the caller's settings, including a partitioned launch snapshot.
bool escribirCapa(const Ajustes &a, const std::string &appid, const std::string &ruta, bool vkDaedalus, std::string *err = nullptr);
/* writes it, from cargar(appid), at `ruta` (integ::rutaCapaEfectos): at each launch with the effects in the game, so that
   the layer reads what the Efectos menu says now */
bool escribirCapa(const std::string &appid, const std::string &ruta, bool vkDaedalus, std::string *err = nullptr);
/* (v1.18) PROFILES. Rodolfo: «crea un sistema de guardado de perfiles, con perfiles en juegos y perfiles en videos, que se
   puedan borrar y crear». A profile is a named copy of some settings (the list, each value, the general switch):
   An empty owner selects the shared game library, kVideos selects video profiles and a game ID selects its own library. */
std::string nombrePerfil(const std::string &escrito);   /* the clean name, or empty if it is not valid (without / \ : or dots; up to 40) */
std::vector<std::string> perfiles(const std::string &owner);
bool guardarPerfil(const std::string &owner, const std::string &nombre, const Ajustes &a, std::string *err = nullptr);
bool cargarPerfil(const std::string &owner, const std::string &nombre, Ajustes &a);
bool borrarPerfil(const std::string &owner, const std::string &nombre);
/* (3.2) the profile was written by this panel (the user's own, or one of SpatialHub's): its first line says so. False for one
   downloaded or copied in from elsewhere, which the library keeps folded apart */
bool perfilDelPanel(const std::string &owner, const std::string &nombre);
/* to watch for changes: the modification time of the two files that may hold for that game, together */
long long firma(const std::string &appid);

/* ---- what the panel shows of each effect: its controls (the `uniform`s with ui_* annotations) ---- */
struct Control {
  enum Tipo { Real, Entero, Bool, Lista } tipo = Real;
  std::string nombre;        /* the uniform's: the key in the settings */
  std::string rotulo;        /* ui_label, or the name */
  std::string ayuda;         /* ui_tooltip */
  std::string categoria;     /* ui_category */
  int componentes = 1;       /* float2 → 2: «Angle[0]», «Angle[1]» */
  float minimo = 0.0f, maximo = 1.0f, paso = 0.0f;
  std::vector<std::string> opciones;   /* ui_items of combo/radio */
  float defecto[4] = {0, 0, 0, 0};    /* the value the .fx brings */
  bool color = false;        /* ui_type = color: components from 0 to 1 */
};
struct Descripcion {
  bool ok = false;
  std::string error;
  std::vector<Control> controles;
  bool usaProfundidad = false;   /* it has a DEPTH texture */
  bool computo = false;          /* it has compute passes: they do not run here */
};
/* (v1.18) whether the .fx uses the depth: its text says so (GetLinearizedDepth, DepthBuffer, `: DEPTH`, qUINT's...).
   ReShade.fxh declares the DEPTH texture for all, so the module is no use. Without compiling: fast for the 139 in the add
   list. MEASURED in Rodolfo's folder: 39 of 139 */
bool usaProfundidad(const std::string &ruta);
/* Skip depth effects on a flat viewer built without a converter. Only the in-memory chain is changed. */
int apagarLosDeProfundidad(Ajustes &a, std::string *cuales = nullptr);
/* compiles the .fx (without SPIR-V) and takes its controls out; kept by path and modification time */
Descripcion describir(const std::string &ruta);
/* a control's value: the settings' or, if they do not say, the .fx's */
float valorDe(const Efecto &e, const Control &c, int componente);
std::string claveDe(const Control &c, int componente);

/* ---- real compiling (the viewer and the test) ---- */
struct Compilado {
  bool ok = false;
  std::string error, avisos;
  std::shared_ptr<reshadefx::effect_module> modulo;
  std::map<std::string, std::vector<uint32_t>> spirv;   /* entry point → SPIR-V */
};
/* `ancho` x `alto`: BUFFER_WIDTH and BUFFER_HEIGHT; the depth goes as the viewer gives it (255 = near, not linearised) */
std::shared_ptr<Compilado> compilar(const std::string &ruta, int ancho, int alto,
                                    const std::vector<std::pair<std::string, std::string>> &defs);
/* a texture of an .fx (its `source` annotation): looked for in the texture folders */
std::string rutaTextura(const std::string &nombre);

/* ---- (v1.18) the effects preview: with its checkbox ticked in the Efectos tab, the panel (in a column on the left,
   without a veil) notes it in $XDG_RUNTIME_DIR/odysseyvk-efectos-vista-pide: where the game goes (x, y, width and height)
   and the x of the line, in fractions of the screen; every second and on changing. The viewer, underneath, paints the game
   there, without effects to the left of the line and with them to the right (VkWeave::ponerVista); with the line at 0, as
   the panel asks for it, the whole game with its effects (if the general switch is on). Without the file nothing is painted
   ---- */
/* (v1.23) `soloIzquierda`: the source to the left of the line and, to the right, what the viewer already paints (its depth
   view), without copying anything over it */
/* (v1.25) `modo`: 0 the usual one · 1 `soloIzquierda` · 2 ShaderBeam's debug view: nothing is copied (the beam goes in the
   weave, and the effects preview covered it); the viewer puts its line, its bars and its box there, and (x, width) is what
   the panel's column leaves visible · 3 (3.0.32) two neural models on the line (neural_compare.h): the effects on the whole game,
   the line only dividing the models, so that both sides carry the same effects */
// A plain effects-panel wipe has the same geometry as mode 0 (upscaling).
inline constexpr int kEffectsPanelWipe = 4;
void pedirVista(float x, float y, float w, float h, float corte, int modo = 0);
void soltarVista();   /* on unticking the checkbox, leaving the tab or closing the panel */
/* what was asked for less than 2.5 s ago (without the fifth number in the file: the line in the middle; 0 = no line); false
   if there is none */
bool vistaPedida(float *x, float *y, float *w, float *h, float *corte, bool *soloIzquierda = nullptr, int *modo = nullptr);

/* ---- (v1.18) public sources of effects: the best-known ReShade repositories, with their download button ---- Rodolfo:
   «add some public shader sources to the list with their download button» and «gray out already downloaded one unless the
   files differ, never duplicate files, always download the difference». The whole repository is not downloaded: its tree is
   requested from GitHub (the trees API: each file with its git SHA-1) and compared with what is already in the ReShade
   folder, by content. What is already there (anywhere) is not downloaded; what is named like one that is there (in the same
   place and different, or elsewhere) neither: the one there stays (Rodolfo: «dont replace old ones, delete duplicated
   downloaded files»); the rest is downloaded, stepping on nothing. Only what is in the repository's Shaders/ and Textures/,
   each to the folder's own; ReShade.fxh and ReShadeUI.fxh only from crosire's. Each downloaded file is checked with its git
   SHA-1 before being put in place and noted in ~/.local/state/odysseyvk/efectos-bajados: if later it ends up duplicated
   (another equal one or with its name), limpiarDuplicados deletes it. It is done by `spatialhub effects sources` (check),
   `spatialhub effects download ID` and `spatialhub effects clean` (efectos_fuentes.cpp, with libcrypto); the panel starts them
   apart */
struct Fuente {
  const char *id, *nombre, *repo, *nota;
};
const std::vector<Fuente> &fuentesPublicas();
/* what the last check of one said (~/.local/state/odysseyvk/efectos-fuentes) */
struct EstadoFuente {
  bool comprobada = false;
  int nuevos = 0, cambian = 0, conflictos = 0, total = 0;
  long long bytes = 0;
  long hora = 0;
  std::string error;   /* «no-encontrada», «limite» (GitHub said not for now) or another */
};
std::map<std::string, EstadoFuente> leerFuentes();
long horaComprobacion();            /* the time of the last complete check, 0 if never */
bool comprobando();                 /* an `spatialhub effects sources` is running */
/* the download in progress or the last one (~/.local/state/odysseyvk/efectos-bajada) */
struct Bajada {
  bool enMarcha = false, lista = false;
  std::string id, error;
  long hecho = 0, total = 0, hora = 0;
};
Bajada leerBajada();
/* `spatialhub effects ARGS...`, apart and loose (like mako::lanzarOrden) */
bool lanzarOrden(const std::vector<std::string> &args, std::string *err = nullptr);
/* (efectos_fuentes.cpp, only in `odysseyvk`) check some (all if `ids` is empty) and download one */
int comprobarFuentes(const std::vector<std::string> &ids, bool decir);
/* (v1.18) deletes what OdysseyVK downloaded that ended up duplicated (same content or same name as another); how many */
int limpiarDuplicados(bool decir);
bool bajarFuente(const std::string &id, std::string *err);
/* (v1.18) Rodolfo: «que en los efectos descargados de reshade junto a ya la tienes haya forma de eliminar». Takes out of
   the folder what there is from that source: each file of Shaders/ and Textures/ with the SAME content as one of its
   repository (those the user changed stay, and ReShade.fxh and ReShadeUI.fxh too: everybody uses them). They are not
   deleted: they go to `carpeta()/Quitadas/ID/`, outside what is looked at, so the source appears again with its download
   button. In *cuantos, the ones it moved. `spatialhub effects remove ID` */
bool quitarFuente(const std::string &id, int *cuantos = nullptr, std::string *err = nullptr);

}  // namespace efectos

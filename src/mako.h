#pragma once
/* mako.h — (v1.18) MAKO's frame generation from its menu in the 3D (Rodolfo: «ahora que click derecho en el
   contador de fps muestre opciones de generacion de frames, haz lo mismo que vkdaedalus»).

   MAKO (mako-render, GPL-3.0, eugeniosegala.github.io/MAKO) is a Vulkan layer that generates frames with Lossless Scaling's
   model, like lsfg-vk. It is configured in ~/.config/mako-render/conf.toml (or $MAKO_CONFIG), one [[profile]] per game that
   names it in `active_in`, and it re-reads it live. vkDaedalus (a vkBasalt with a menu) does the same from its menu: it
   writes the game's profile in that file ("Set writes it into MAKO's file"). The same here, without its code: the profile
   already naming the game is changed, or one is created at the end; the rest of the file (other profiles, comments) is left
   as it is. Before the first write a copy is kept in ~/.local/state/odysseyvk/mako/, and the new content is checked with
   `mako-cli validate` before changing the file (if it does not validate, it is not touched).

   MEASURED with the Vulkan loader (VK_LOADER_DEBUG=layer, 27 Nov): the device chain is game → OdysseyVK → MAKO → vkDaedalus
   → driver. MAKO generates below OdysseyVK's layer: the layer only sees (and copies the depth of) the game's real frames,
   and the generated ones reach the screen and the viewer through the capture. */
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace mako {

/* MAKO's layer is on the machine (its implicit layer manifest) */
bool instalado(bool refresh = false);
/* (3.2.18) and its layer for 32-bit games: a manifest of its render layer with `"library_arch": "32"`, or its library among the
   32-bit ones. MEASURED on 12 Dec 2026 (mako-render 5.5.0-2): its one manifest says `"library_arch": "64"` and only
   /usr/lib/libmako-render.so exists, so Alice: Madness Returns (PE32, a 32-bit `wine` process) was launched with ENABLE_MAKO=1
   and MAKO only came up in the 64-bit helpers around it («using profile 'vkdaedalus default'»): the game went on at its own 30
   frames. ODYSSEYVK_MAKO_32=1|0 fixes it for the tests */
bool capa32();

/* ---- MAKO FG, MAKO's own generator ----
   A separate program, mako-fg-host (19 MB, with the V1.24 model inside), which MAKO's layer starts for each game. Rodolfo's
   mako-render 5.0.0 package (built from source) does not include it, and without it MAKO says "MAKO FG is not installed:
   mako-fg-host is missing" and presents the game as it is.
   MEASURED on 27 Nov (its code, engine/mako-backend/src/mako_fg.cpp, and a probe on vkcube's calls with MAKO): it looks for
   it in $MAKO_FG_HOST and otherwise only next to its library (/usr/lib/mako-fg/mako-fg-host and
   /lib64/mako-fg/mako-fg-host). The model is inside the program ("source=release"); MAKO_FG_PACKAGE only swaps it for
   another one. It starts it without arguments and talks to it over a socket (fd 3), with the game's environment.
   (v1.18) Rodolfo: «offer an install button». OdysseyVK installs it without root in ~/.local/share/odysseyvk/mako-fg/: the
   V1.24 version from Hugging Face (eugeniosegala/MAKO-FG, the one released with MAKO 5.0.0 on 12 Nov), pinned to its
   revision and with each file's SHA-256 checked. It gives it to the games with MAKO_FG_HOST in their Steam line
   (Integrations, next to ENABLE_MAKO=1). Its license is CC BY-NC 4.0: non-commercial use. */
/* MAKO's, next to its library (where its official package, mako-renderer-bin, puts it); empty if it is not there */
std::string hostSistema();
/* the one OdysseyVK installed, if it is whole; empty otherwise */
std::string hostPropio();
/* its folder: $XDG_DATA_HOME/odysseyvk/mako-fg */
std::string carpetaGenerador();
/* the MAKO_FG_HOST to give the games: empty if MAKO already has its own (or there is none) */
std::string hostParaJuegos();
/* any: $MAKO_FG_HOST, MAKO's or OdysseyVK's */
bool generadorInstalado();
/* whether the running game can generate with MAKO FG: its MAKO_FG_HOST (`hostDelJuego`, from /proc/PID/environ) leads to
   a program, or MAKO has its own */
bool generadorEnJuego(const std::string &hostDelJuego);

/* the installation: `spatialhub mako install` does it (blocking). The FPS menu's button and the Integrations one start it
   separately (lanzarInstalacion) and read its progress from ~/.local/state/odysseyvk/mako-fg (leerInstalacion) */
extern const char *const kVersionGenerador;   /* «1.24» */
/* what is downloaded: the program, the model (also inside the program; here in case MAKO_FG_PACKAGE is wanted), its
   license and its notices */
struct ArchivoGenerador {
  const char *origen;    /* its path in the pinned revision */
  const char *destino;   /* and in carpetaGenerador() */
  const char *sha256;
  long bytes;
  bool ejecutable;
};
const std::vector<ArchivoGenerador> &archivosGenerador();   /* the first one is mako-fg-host */
long bytesGenerador();                                      /* all together: 19.3 MB */
std::string origenGenerador();   /* the revision's URL (ODYSSEYVK_MAKO_FG_ORIGEN, for the tests: a file://) */
struct Instalacion {
  bool enMarcha = false;   /* one is running (its process is alive) */
  bool lista = false;      /* the last one ended well */
  long hecho = 0, total = 0;
  std::string error;       /* the last one failed: why */
  long hora = 0;           /* when it last wrote (seconds since 1970) */
  long pid = 0;            /* the one that wrote it */
};
Instalacion leerInstalacion();
bool lanzarInstalacion(std::string *err);
/* (v1.18) a separate `spatialhub mako SUB` (instalar, quitar, desinstalar), like the installation: for the FG tab's buttons */
bool lanzarOrden(const char *sub, std::string *err);
/* the library of MAKO's layer (the one in its manifest), or empty */
std::string biblioteca();
/* (v1.18) the executable of each Steam game (appid -> «Stray-Win64-Shipping.exe»), the one its MAKO profile names: the
   viewer notes it when it sees the game run (~/.local/state/odysseyvk/juegos-exe) and each game's Integrations read it. If
   not noted, `alternativa` (the game's Neural Forge list, «Stray.exe,Stray-Win64-Shipping.exe»): the «Shipping» one or the
   last */
void apuntarExe(const std::string &appid, const std::string &exe);
/* (3.2.18) and the other way round: the Steam game noted with that executable, or empty */
std::string appidDeExe(const std::string &exe);
std::string exeDeJuego(const std::string &appid, const std::string &alternativa = std::string());
/* the two real ones (mako_instalar.cpp, only in `spatialhub`: the SHA-256 is libcrypto's): download each file with curl to
   a separate folder, check its size and SHA-256, and swap it for the previous one in one go (nothing half done stays in
   place). `avance` (done, total), if given, reports the progress */
bool instalarGenerador(std::string *err, const std::function<void(long, long)> &avance = {});
bool quitarGenerador(std::string *err);
/* (v1.18) MAKO's other model, `lossless-scaling` (LSFG), does not need mako-fg-host: it uses Lossless Scaling's
   Lossless.dll from Steam. From MAKO's documents (mako-fg.app, CONFIGURATION-REFERENCE): `frame_generation_model` is
   «mako-fg» (the default) or «lossless-scaling»; `dll` on "Automatic" looks for it. Here: [global]'s `dll` if there is one,
   otherwise Lossless Scaling's folder in each Steam library (libraryfolders.vdf). Empty if it is not there */
std::string dllLossless();
/* (v1.18) and leaves it noted (Rodolfo: «que no se muestre lsfg salvo que este instalado, que si esta instalado se asigne
   el dll automaticamente»): if [global] has no existing `dll` and Lossless Scaling is in Steam, it writes it there (checked
   with `mako-cli validate`, with its copy of the previous one). Returns the path, or empty if it is not installed;
   `escrita` = it was just noted */
std::string asegurarDll(bool *escrita = nullptr, std::string *err = nullptr);
/* (v1.18) lsfg-vk, the "Lossless Scaling for Linux" (its own Vulkan layer, with its conf.toml and its lsfg-vk-ui
   application), is on the machine: its implicit layer manifest (lsfg-vk.dev: VkLayer_LSFGVK_frame_generation.json;
   formerly VkLayer_LS_frame_generation.json). Rodolfo: «si la persona instala lossless scaling de linux se llamara lsfg, y
   en caso de que tomes control tu de esa configuracion debes remover el control que tiene lossless scaling [su aplicacion
   dedicada], justo como lo hace el proyecto goverlay». Where MAKO rules (ENABLE_MAKO=1 in the game's line), lsfg-vk's layer
   is turned off with DISABLE_LSFGVK=1 (its variable: "If set, lsfg-vk will be completely disabled"), as GOverlay does in
   its MAKO line: otherwise, with a profile in its application naming the game, both would generate at once.
   ODYSSEYVK_LSFGVK=1|0 fixes it for the tests */
bool lsfgVkInstalado();
/* (v1.18) Rodolfo: «en steam si en versiones del programa se instala lsfg tambien cambia el dll». Lossless Scaling's
   "lsfg-vk" version in Steam (Properties → Betas) brings lsfg-vk.dll, the one lsfg-vk 2 uses. MEASURED in MAKO 5.0.0's
   library (its strings): MAKO only looks for Lossless.dll ("unable to locate Lossless.dll"), so with that version its LSFG
   model has nothing to work with: dllLossless() comes out empty, the menu does not offer LSFG, and the FG tab says so. Its
   path, or empty */
std::string dllLsfgVk();
/* the configuration file: $MAKO_CONFIG or $XDG_CONFIG_HOME/mako-render/conf.toml */
std::string rutaConf();

struct Perfil {
  bool existe = false;        /* there is a [[profile]] naming the game */
  std::string nombre;         /* its `name` */
  bool puesta = false;        /* frame_generation_enabled */
  int multiplicador = 2;      /* multiplier: 2 to 5 (what MAKO accepts) */
  double flujo = 0.85;        /* flow_scale: 0.25 to 1 */
  bool rendimiento = false;   /* performance_mode */
  /* (v1.52) mailbox_presentation_compatibility. MEASURED with MAKO 5.0.0 and vkcube asking for the immediate mode, Mailbox and
     FIFO: without it MAKO presents in ordered FIFO (effective_present_mode=2) whatever the game asks for; with it, in Mailbox
     (1). It only counts from the game's next start */
  bool mailbox = false;
  bool provista = false;      /* (v1.53) frame_generation_provisioned: without it, turning it on live does nothing */
  std::string tarjeta;        /* gpu: the card's Vulkan name, or empty (the game's) */
  std::string modelo;         /* frame_generation_model: «mako-fg» (the default, if it does not say) or «lossless-scaling» */
  /* (v1.27) the pacing: `adaptive`. Fixed (MAKO's default), inside gamescope MAKO splits the refresh among the multiplier
     and leaves the game at refresh / multiplier real frames; adaptive, the game renders its own and MAKO generates the
     missing ones up to the refresh. `adaptativaDicha`: the profile says so (otherwise nobody chose it) */
  bool adaptativa = false, adaptativaDicha = false;
  int objetivo = 0;           /* target_fps: the adaptive target when gamescope does not give it the refresh; 0 = it does not say */
  /* (v1.18) MAKO's upscaling (Rodolfo: «opcionalmente puedas añadir escalado con Maco»): the game renders at screen /
     factor and MAKO upscales it. CHECKED with `mako-cli validate`: the method is «mako» (its own, nothing else needed),
     «ls1» or «ls1-performance» (Lossless Scaling's: its Lossless.dll is needed); the factor, from 1 to 2; the sharpness,
     from 0 to 1. It goes in the profile, like the frame generation: the MAKO_SCALING_* variables only count with
     MAKO_ENV=1, which leaves the profile without effect (CHECKED with vkcube: without MAKO_ENV it ignores them) */
  bool escala = false;             /* scaling_enabled */
  std::string escalaMetodo;        /* scaling_method */
  double escalaFactor = 1.5;       /* scaling_factor */
  double escalaNitidez = 0.8;      /* scaling_sharpness */
};
/* a game's profile by its executable («Raji-Win64-Shipping.exe»): the first one whose active_in names it */
Perfil leer(const std::string &exe);
/* (3.0.12) every executable a profile names (its active_in), each once: for the one-time move of every game to Weft */
std::vector<std::string> juegosConPerfil();
/* sets those keys (MAKO key → its value already in TOML: «true», «3», «0.85», «'NVIDIA GeForce RTX 5080'») in the game's
   profile, or in a new one «OdysseyVK · exe»; an empty value removes the key (empty `gpu`: the game's card). False (and
   `err`) if it could not or it does not validate */
bool fijar(const std::string &exe, const std::map<std::string, std::string> &claves, std::string *err = nullptr);

}  // namespace mako

/* atajos.h — the hub's shortcuts (Ctrl+Shift+1..8 and F1) as GLOBAL desktop shortcuts (v0.75).

   The viewer leaves the keyboard to the active window (the video, the game), so its keys only reached it while it had the
   focus: as soon as the video was clicked, or with a game in front, Ctrl+Shift+1 did nothing. In Wayland an application
   cannot grab another one's keys; the compositor can. KDE offers it through D-Bus (org.kde.kglobalaccel, served by KWin):
   each action is registered with its keys and KWin sends a signal when they are pressed, whoever has the focus.

   They are only active while a viewer is open: on closing they are left inactive and the keys go back to the applications.
   They stay listed in System Settings > Shortcuts, under «OdysseyVK», and can be changed there. `atajos_globales = no` in
   serve.conf (ODYSSEYVK_ATAJOS=0) does not register them.

   Shift+1 is not "1" for the compositor but the symbol the keyboard layout gives («!» on the Spanish one, «·» with 3...), so
   each action is registered in both forms: xkbcommon is asked which symbol comes out with Shift on each number key. */
#pragma once

#include <map>
#include <string>
#include <vector>

/* The customisable shortcuts (v1.09). Each action has its default combination and the one chosen in the settings panel
   (section ATAJOS DE TECLADO), stored in serve.conf as `atajo_<key> = Ctrl+Shift+1` (v1.79: `no` = without a key). Combinations are always written the
   same way: the modifiers in the order Ctrl, Alt, Shift, Meta and the key (A..Z, 0..9, F1..F12, Left, Right, Up, Down, PgUp,
   PgDown, Home, End, Insert, Delete, Space, Plus or the sign). */
namespace atajos {

struct Def {
  const char *nombre;    /* the action's name in kglobalaccel: "3d", "prof+", ... */
  const char *clave;     /* the serve.conf one, without the `atajo_` */
  const char *texto;     /* what the panel shows, in Spanish (goes through idioma::tr) */
  const char *defecto;   /* the default combination */
};
/* the actions that can be changed (nine since v1.12), in the panel's order */
const std::vector<Def> &lista();
/* the combination set for each action (serve.conf or the default): name -> combination. (v1.79) Empty = none, its key was taken away
   (`atajo_<key> = no`) */
std::map<std::string, std::string> combos();
/* "ctrl + shift + k" -> "Ctrl+Shift+K"; empty if not understood */
std::string normaliza(const std::string &combo);
/* whether it has Ctrl, Alt or Meta. Up to 1.11 it was required; since 1.12 a single key is valid too and the panel warns
   that, while 3D is on, that key does not reach the video or the game */
bool tieneModificador(const std::string &combo);
/* the pill's line of keys when some is not the default (empty if all are) */
/* `rendimiento` (experimental branch): the line of the performance mode's pill, without Depth or Pop-out */
/* `rendimiento` also serves normal mode's Auto: both go without Depth or Pop-out */
std::string renglonPastilla(bool legado, bool rendimiento = false);

}  // namespace atajos

class AtajosGlobales {
public:
  AtajosGlobales() = default;
  ~AtajosGlobales();
  AtajosGlobales(const AtajosGlobales &) = delete;
  AtajosGlobales &operator=(const AtajosGlobales &) = delete;

  /* Registers the actions and starts listening. False if there is no bus or it is not KDE. */
  /* `only` (v1.72): just that action (the service's, on the desktop: «raton»), and the others are not touched */
  bool abrir(std::string *err = nullptr, const char *only = nullptr);
  bool abierto() const { return bus_ != nullptr && escucha_; }
  /* Every frame: the names of the actions pressed since the last time ("3d", "prof+", ...). */
  std::vector<std::string> pulsados();
  /* Leaves the shortcuts inactive (the keys go back to the applications) and lets go of the bus. */
  void cerrar();
  /* (v1.72) lets go of the bus and leaves the keys as they are: whoever comes next (the viewer) registers them */
  void letGo();
  int fd() const;   /* (v1.75) for poll(); -1 without a bus */
  /* (v1.18) a game's ones (Insert, Del, End, PgUp, PgDn): registered once 3D is known to be over a game and left inactive
     otherwise; outside a game those keys are taken from nobody */
  void ponerJuego(bool juego);
  /* What ended up registered, for the log: «3d = Ctrl+Mayus+1, Ctrl+!» */
  const std::string &resumen() const { return resumen_; }

  /* To test without a keyboard: asks the desktop to fire the action as if it were pressed. */
  bool invocar(const std::string &nombre);

  /* In case a viewer died without closing: leaves all the actions inactive. The watcher calls it. */
  static void desactivar();

  /* The names of the actions, in the order of keys 1..8 and F1. */
  static const std::vector<std::string> &nombres();

  void anotar(const char *nombre);   /* used by the bus callback */

private:
  struct sd_bus *bus_ = nullptr;
  bool escucha_ = false;
  bool juego_ = false;
  std::string only_;
  std::string ruta_;   /* the component's one in kglobalaccel */
  std::vector<std::string> cola_;
  std::string resumen_;
};

/* ajuste.h — the live settings channel between the development window and the viewer that is weaving.

   The viewer keeps the keyboard of the panel's screen (that is why the weave covers the browser), so the numbers could only
   be moved with the keys inside that window. This channel breaks that without touching the compositor: three files in
   ~/.local/state/odysseyvk.

     ajuste          written from outside (the Qt window or `spatialhub ctl tuning`) and read by the viewer every tenth of a
                     second; `key=value`, one per line, `#` comments.
     estado          written by the viewer twice per second: its REAL value of each number, the network it has open and how
                     long it takes. The development window reads from there.
     preferencias.log written by the viewer each time a number changes, wherever it comes from (key, pill, ctl or Qt window):
                     time, key, previous value, new value and the network in use. It is the "last preference" one can talk
                     about afterwards.

   The keys are the same as serve.conf's (fase, paso, filtro, crosstalk, conv, rampa_x, rampa_y, fondo, frente,
   empuje_fondo, empuje_frente, planos, muestras, temblor, canto, fase_temblor, relieve, apoyo) plus `modelo`, which is an
   .onnx path and asks to change the network on the go. */
#ifndef ODYSSEY_AJUSTE_H
#define ODYSSEY_AJUSTE_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ajuste {

/* The keys the numbers accept, in the order an interface wants to see them.
   `min`/`max` are sane limits: outside them the shader or the lens's budget breaks. */
struct Clave {
  const char *nombre;
  const char *etiqueta;   /* what it is called in the pill and in the README */
  double minimo;
  double maximo;
  double paso;            /* how much the slider moves at a time */
  bool entero;            /* the samples are 0..3, not 1.7 */
};
const std::vector<Clave> &claves();
const Clave *buscarClave(const std::string &nombre);

/* Reads the settings file. Returns the numbers that appear (with the key exactly as written) and in `modelo` the requested
   .onnx path, if any. In `texto` (optional) go the ORDERS that carry a word or a path instead of a number: `camara =
   /dev/video0`, `mono = auto`, `capa = ocultar` (this one is attended by the viewer, not the watcher). False if the file
   does not exist (it is not an error: the channel is optional). */
bool leer(std::map<std::string, double> &numeros, std::string &modelo,
          std::map<std::string, std::string> *texto = nullptr);

/* The viewer only applies the file when it REALLY changed (modification time and size): if it always applied it, a key
   pressed after writing a number would go back by itself to the written value. The file's numbers are an order, not the
   truth. */
class Lector {
 public:
  bool cambio(std::map<std::string, double> &numeros, std::string &modelo,
              std::map<std::string, std::string> *texto = nullptr);

 private:
  long long marca_ = -1;
};

/* There are lines of the file that are not a number but an ORDER, and the watcher (the hub) attends them, not the viewer:
   `overlay = 1` asks for the overlay set up ON THE monitor's DESKTOP, without waiting for anybody to go full screen, and
   `overlay = 0` removes it; `camara = /dev/videoN` and `mono = auto|si|no` choose the face tracking's camera for the next
   session. The viewer skips those lines silently (otherwise it would report them as a number it does not know). */
bool esOrden(const std::string &nombre);
/* The WORD orders the viewer attends (`capa = ocultar`, `dividido_suavizado = no`, ...): they are not numbers and go through
   the same file. */
bool esPalabra(const std::string &nombre);

/* The watcher tells which session it has open (none / video / desktop), on which screen and in which mode, in its own file.
   The settings window reads it to know whether its button is on. */
void escribirEstadoHub(const std::string &texto);
std::string rutaHub();
std::map<std::string, std::string> leerEstadoHub();

/* Writes the settings file WHOLE with these values: what is not sent this time goes away. It is an ORDER for the viewer,
   not the memory of what was sent (if earlier orders were dragged along, a number somebody later moved with the keys would
   go back by itself). It is left atomically in place. Used by `ctl tuning`, `ctl desktop` and the settings window. */
bool escribir(const std::map<std::string, double> &numeros, const std::string &modelo,
              std::string *err);
/* The same, but able to send the word ORDERS too (`camara`, `mono`). The settings window uses it to say which camera it
   wants for the next session's face tracking. */
bool escribir(const std::map<std::string, double> &numeros, const std::string &modelo,
              const std::map<std::string, std::string> &ordenes, std::string *err);

/* The viewer tells what it is using right now (one line per number, plus the network and the clock). */
void escribirEstado(const std::string &texto);

/* A recorded change: local time, key, before -> now, and the network in use. */
void registrar(const std::string &clave, const std::string &antes, const std::string &ahora,
               const std::string &modelo, const char *fuente);

/* The paths of the three files, in case somebody needs them outside (the settings window). */
std::string rutaAjuste();
std::string rutaEstado();
std::string rutaHistorial();

/* What the viewer wrote in `estado`: `key = value` pairs as raw text (the window reads them to paint the numbers the viewer
   is really using, not the ones it believes it has). */
std::map<std::string, std::string> leerEstado();

/* The text of the settings file, to show it as it is (ctl). */
std::string textoAjuste();
/* The last `n` lines of the history, from the oldest to the newest. */
std::vector<std::string> historial(int n);

/* ---------------- the defaults and those saved per network (since v0.52) ----------------

   `valoresFabrica` is the revert button's return point: the numbers the viewer starts with (the ones the program brings,
   corrected with what serve.conf says). It is not a copy of what is in the settings file: that one is a one-time order and
   gets emptied. */
std::map<std::string, double> valoresFabrica();
std::string rutaServeConf();

/* The camera's view: the last raw frame (JPEG exactly as the camera delivered it; PPM if the camera does not know JPEG),
   and the settings window shows it. Two write it, never at the same time:
     - the VIEWER, once every two seconds while tracking, or some eight times per second if the settings window sent it
       `vista = 1` (the Previsualizacion checkbox, which wants the camera live and not one frame every two seconds);
     - `spatialhub ctl camera-preview`, a child the window itself starts when there is NO 3D session open: it opens the camera alone,
       without tracking, and releases it when the checkbox is unticked, when the window dies or as soon as the viewer starts
       writing its `estado`.
   It is done this way and not by opening the camera from the window because the monitor's camera (04e8:20d7) does not admit
   two open processes: if one insists, it stops answering until the monitor is turned off. */
std::string rutaCamaraVista();
bool escribirCamaraVista(const std::vector<uint8_t> &jpeg, std::string *err = nullptr);

/* Read raw serve.conf, or atomically update the requested keys while preserving the other lines.
   The previous file is kept in serve.conf.auterior. */
std::map<std::string, std::string> leerServeConf();
bool fijarEnServeConf(const std::map<std::string, std::string> &settings, std::string *err);
bool fijarEnServeConf(const std::string &clave, const std::string &valor, std::string *err);

/* «Do not ask again» (v0.78). The choice per application lives in serve.conf as `auto = application:mode` and the watcher
   keeps it. The viewer, which is the one that paints the checkbox inside the video, does not touch serve.conf: it leaves a
   message in `recordar` (application and mode, or `no` so that it asks again) and the watcher picks it up, applies it to
   its memory and rewrites the line. `fijarAutoEnServeConf` removes the application from all the `auto` lines and, if `modo`
   is not empty, notes it again at the end; the rest of the file is not touched. */
std::string rutaRecordar();
/* the folder where the viewer leaves, on request (`spatialhub ctl player-bar save`), small copies of the frame to refine the
   player bar's detector (src/barra.h) */
std::string rutaBarra();
/* the process of the open settings panel (`spatialhub settings`): opening it again closes it */
std::string rutaPanel();
/* (3.1.2) the open panel hidden by its task bar entry or its launcher (task_toggle.h): the file holds its PID while it is hidden. Other
   processes treat a hidden panel as not open (the controller's guide, the shortcut) and a launch that asks for something replaces it */
std::string panelHiddenPath();
bool panelHidden(long pid);
/* (v1.18) a notice for the service's card, left by another process (the updater, which runs apart and during which the
   service restarts): `cuenta` > 0 = it closes by itself after those seconds. `tomarAviso` reads it and deletes it; one more
   than 10 minutes old is not valid (it is deleted all the same) */
bool pedirAviso(const std::string &titulo, const std::vector<std::string> &lineas, int cuenta, std::string *err = nullptr);
bool tomarAviso(std::string &titulo, std::vector<std::string> &lineas, int &cuenta);
bool pedirRecordar(const std::string &app, const std::string &modo, std::string *err = nullptr);
bool tomarRecordar(std::string &app, std::string &modo);
bool fijarAutoEnServeConf(const std::string &app, const std::string &modo, std::string *err = nullptr);
std::vector<std::pair<std::string, std::string>> leerAutoEnServeConf();

/* How many keys of `numeros` differ from `base`, and which ones they are (to say so in the window). */
int diferencias(const std::map<std::string, double> &numeros, const std::map<std::string, double> &base,
                std::vector<std::string> *nombres = nullptr);

/* The numbers saved FOR EACH NETWORK (.onnx), in `perfiles`. Only those of a network that was modified are worth saving:
   reverting that network is removing its profile and sending the factory values. A text file, one section
   `[ruta=/where/mde_large.onnx]` per network and a `key = value` line inside. */
std::string rutaPerfiles();
std::map<std::string, std::map<std::string, double>> leerPerfiles();
bool guardarPerfil(const std::string &modelo, const std::map<std::string, double> &numeros,
                   std::string *err);
bool borrarPerfil(const std::string &modelo, std::string *err);

/* The networks the window has at hand (the list on the right). They stay between starts, and touch nothing of the viewer:
   they are just a list of paths, one per line. */
std::string rutaSeleccion();
std::vector<std::string> leerSeleccion();
bool guardarSeleccion(const std::vector<std::string> &rutas, std::string *err);

}  /* namespace ajuste */

#endif

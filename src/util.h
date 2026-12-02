/* util.h — small shared helpers (text, hex, sysfs). */
#ifndef ODYSSEY_UTIL_H
#define ODYSSEY_UTIL_H

#include <cstdint>
#include <string>
#include <vector>

std::string strTrim(const std::string &s);
std::string strLower(std::string s);
std::vector<uint8_t> unhex(const std::string &s);
std::string toHexUpper(const uint8_t *p, size_t n);
std::string toHexUpper(const std::vector<uint8_t> &v);

/* Reads a small file (sysfs, config) into a string. False if it does not exist. */
bool readSmallFile(const std::string &path, std::string &out);

/* What we call ourselves: the viewer window's title and the app_id by which the hub recognises its own window (GLFW takes
   the app_id from the executable's name, and the executable has the same name). Both live together here so that they do not
   go out of tune: the title is compared literally against what the compositor reports, so it goes without accents or
   spaces. */
inline constexpr const char *NOMBRE_APP = "OdysseyVK";

/* Copies the old name's data folder (odyssey3d) to the new one (odysseyvk) if the new one has nothing yet: the calibration,
   the networks, the profiles and the settings channel stay there after the change of name. It does not delete or touch what
   already exists, and works only once per process. Returns how many files it copied (0 if there was nothing to copy). */
int migrarDatosDeViejoNombre();

/* Reads an environment variable of ours: first the new name (ODYSSEYVK_...) and, if it is not set, the old name's
   (ODYSSEY3D_...), for the usual shortcuts and scripts. */
const char *entornoOdyssey(const char *nombre);

/* Preference of the 2D to 3D converter's network, saved in ~/.config/spatialhub/red-elegida:
   1 = Samsung's network (mde_*.onnx), 2 = the native one (depth_anything_v2_small.onnx).
   leerRedPreferida() returns 0 if none has been chosen yet. */
std::string rutaConfigOdyssey(const char *nombre);
/* A path inside ~/.local/state/odysseyvk: what is happening right now (the panel's snapshot, the signal that we hand the
   screen over on purpose), what was measured or downloaded, logs and locks. Never something the user chose: the uninstaller
   deletes that folder (Rodolfo: «Remember that all user settings must always be in their .config file»). */
std::string rutaEstadoOdyssey(const char *nombre);
/* (v1.18) a setting of ours that used to live in ~/.local/state/odysseyvk (Rodolfo: «todo lo tuyo que tenga un setting debe
   estar en tu carpeta, lo que no te sirva en otra»): its path in ~/.config/spatialhub; the first time it is not there and is
   in the old one, it is taken over (moved). With both, the one in ~/.config rules and the old one stays as it is. The folder
   is created, so that a new home can be written to. A new setting that never lived in the state goes with rutaConfigOdyssey */
std::string rutaAjusteOdyssey(const char *nombre);
/* the names asked for through rutaAjusteOdyssey, all of them (tools/prueba_ajustes_config.cpp looks for them in the code) */
const std::vector<const char *> &settingsOnceInState();
/* takes all of them over at once, for whoever is about to delete the state folder; returns the ones that are still only there */
std::vector<std::string> moveSettingsToConfig();
int leerRedPreferida();
void grabarRedPreferida(int red);
/* Path by convention of the native network (the one tools/descargar-modelo.sh downloads). */
/* Which button (1 or 2) an .onnx belongs to by its name: the networks Samsung's program brought are mde_... or Disp_...;
   ours is called depth_anything_v2_small.onnx. */
int slotRed(const std::string &ruta);
std::string rutaRedNuestra();
/* the two versions of the open one: the usual one (fp32; since 1.18, the default and the recommended one) and the light one
   (fp16) */
/* (v1.16) ~/.local/share/odysseyvk/models/ (with the slash at the end): the depth networks; formerly `modelos` */
std::string carpetaRedes();
std::string rutaRedLigera();
std::string rutaRedVieja();
/* (v1.16) AMD's cards (the amdgpu driver), read from /sys/class/drm/cardN/device: to choose where the network goes with
   ROCm (MIGraphX) and for the Ajustes tab. `pci` is the PCI address in lower case («0000:03:00.0»); `nombre`, the
   product_name the driver gives or, if it gives none, what pci.ids has in brackets («Radeon 610M»); what cannot be read
   stays at -1 */
struct TarjetaAmd {
  std::string pci, nombre;
  long totalMiB = -1, usadaMiB = -1;
  int ocupada = -1;       /* % (gpu_busy_percent) */
  double tempC = -1.0;
};
std::vector<TarjetaAmd> tarjetasAmd();
/* (v1.18) a card's name in /usr/share/hwdata/pci.ids by its vendor and model («10de», «2c02»: without 0x): what is in
   brackets («GeForce RTX 5080») or, without brackets, the whole line; empty if it is not there */
std::string nombrePciIds(const std::string &fabricante, const std::string &modelo);
/* (v1.18) the PCI address of the card that gives a DRM output («DP-4» → «0000:01:00.0»). In sysfs the connector's `device`
   (card2-DP-4/device) is the DRM card, not the PCI one: the PCI one is card2/device's. Empty if it is not there */
std::string pciDeConector(const std::string &conector);
/* (v1.18) the computer's main card (the boot one, `boot_vga`: the one the compositor draws on), by its PCI address; empty if
   not known */
std::string pciPrincipal();
/* (v1.18) the connected output whose EDID carries `texto` («G90XF»: the 3D monitor), or empty */
std::string conectorConEdid(const std::string &texto);
/* (v1.16) a video network (Video Depth Anything): it carries «video» in the file's name. It looks at 32 frames at a time,
   only for videos (games stay with the usual one), and only on the card */
bool esRedDeVideo(const std::string &ruta);
/* the video network downloaded from the panel (small Video Depth Anything, exported to ONNX by the community) */
std::string rutaRedVideo();
/* Marks of the viewer's start-up (v1.12): each step, in ms since the process started (from /proc/self/stat, not from the
   log's clock, which groups lines in batches). `resumenArranque` gives the line with what each step took. */
void marcaArranque(const char *paso);
std::string resumenArranque();
/* the settings panel's pin (experimental branch): pinned on top or not, in ~/.config/spatialhub/panel-fijado (v1.18; before
   in ~/.local/state) */
bool panelFijado();
/* (v1.18) the tab the panel opens with on the desktop (its pin): in ~/.config/spatialhub/panel-pestana. By default, Juegos
   (number 1) */
int pestanaInicio();
/* (v1.79) the panel: how wide its interface was left (0 = as it comes; v1.80, on each monitor: pantallas::keyOf) and the order its options were
   left in (their ids) */
float panelWidth(const std::string &monitor);
/* (v1.89) on a wide screen, the half Juegos goes in on that monitor: izquierda, derecha or pestana; empty = not chosen (the left one) */
std::string gamesHalf(const std::string &monitor);
void setGamesHalf(const std::string &monitor, const std::string &which);
void setPanelWidth(const std::string &monitor, float w);
std::vector<std::string> optionsOrder();
/* (v1.86) and the tabs', by their names (panellayout::kTabNames) */
std::vector<std::string> tabsOrder();
void setTabsOrder(const std::vector<std::string> &names);
void setOptionsOrder(const std::vector<std::string> &ids);
void fijarPestanaInicio(int cual);
void fijarPanel(bool si);
/* KDE's highlight colour (from ~/.config/kdeglobals), 0..1; false if there is none */
bool colorResaltadoKde(float rgb[3]);

/* True if the file exists and can be read. */
bool fileExists(const std::string &path);

/* Reads a whole binary file (calibrations, correctors). False if missing. */
bool readBinaryFile(const std::string &path, std::vector<uint8_t> &out);

/* Runs a command and captures stdout+stderr. Returns the exit code. */
int runCapture(const std::string &cmd, std::string &out);

/* Makes sure XDG_RUNTIME_DIR + WAYLAND_DISPLAY are in the process's environment.
   Returns the socket's name ("wayland-1") or empty if there is no Wayland session. */
std::string ensureWaylandEnv();
/* (v1.16) opens the settings panel with these arguments («--juegos», «--desde-pastilla»...) in this process, which is
   replaced: with `odysseyvk-panel` if it is next to this executable (without the viewer's libraries: it starts in ~1 ms
   instead of ~48), otherwise with `odysseyvk ajustes`. ODYSSEYVK_PANEL_PESADO=1 forces the second. It only returns if it
   could start neither */
/* (v1.22) the main program, `odysseyvk`, seen from any of ours: this same one if it is; otherwise (the panel,
   `odysseyvk-panel`), the one in its folder; and if not there either, the one in the PATH. To launch its commands
   (`actualizar`, `desinstalar`, `volver`): MEASURED on 29 Nov in Rodolfo's log, the panel's «Actualizar a 1.21» button
   started «/usr/local/bin/odysseyvk-panel actualizar», which is not a panel command (it opened it again and nothing else) */
std::string rutaProgramaPrincipal();
bool isNativePackage();
void execPanelDeAjustes(const std::vector<std::string> &args);

#endif

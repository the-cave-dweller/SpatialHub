/* util.h — small shared helpers (text, hex, sysfs). */
#ifndef ODYSSEY_UTIL_H
#define ODYSSEY_UTIL_H

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

std::string strTrim(const std::string &s);
std::string strLower(std::string s);
std::vector<uint8_t> unhex(const std::string &s);
std::string toHexUpper(const uint8_t *p, size_t n);
std::string toHexUpper(const std::vector<uint8_t> &v);

/* Reads a small file (sysfs, config) into a string. False if it does not exist. */
bool readSmallFile(const std::string &path, std::string &out);
/* The whole file as text; empty if it is missing or cannot be read. */
std::string readFileText(const std::string &path);
/* An environment variable's value; empty if it is not set. */
std::string envText(const char *name);
/* `s` in single quotes for /bin/sh, with any single quote inside escaped. */
std::string shellQuoted(const std::string &s);
/* The full path of an executable regular file called `cmd` in $PATH (/usr/local/bin:/usr/bin:/bin without one); empty if
   there is none. Empty $PATH entries are skipped. */
std::string findInPath(const char *cmd);
/* CLOCK_MONOTONIC in seconds. */
double monotonicSeconds();

namespace hubidentity {
inline constexpr char kProductName[] = "SpatialHub";
inline constexpr char kLegacyProductName[] = "OdysseyVK";
inline constexpr char kAppId[] = "spatialhub";
inline constexpr char kLegacyAppId[] = "odysseyvk";
inline constexpr char kPanel[] = "spatialhub-panel";
inline constexpr char kLegacyPanel[] = "odysseyvk-panel";
inline constexpr char kWorkshop[] = "spatialhub-workshop";
inline constexpr char kLegacyWorkshop[] = "odysseyvk-ajustes";

inline std::string_view basename(std::string_view path) {
  const auto slash = path.rfind('/');
  return slash == path.npos ? path : path.substr(slash + 1);
}

inline bool isMain(std::string_view name) { return name == kAppId || name == kLegacyAppId; }
inline bool isWorkshop(std::string_view name) { return name == kWorkshop || name == kLegacyWorkshop; }
inline bool isProgramName(std::string_view name) {
  return isMain(name) || name == kPanel || name == kLegacyPanel || isWorkshop(name);
}

inline std::string_view withoutDesktopSuffix(std::string_view appId) {
  constexpr std::string_view suffix = ".desktop";
  if (appId.size() >= suffix.size() && appId.substr(appId.size() - suffix.size()) == suffix)
    appId.remove_suffix(suffix.size());
  return appId;
}

inline bool isAppId(std::string_view appId) {
  return isProgramName(withoutDesktopSuffix(appId));
}

inline bool isViewerWindow(std::string_view appId, std::string_view title) {
  return isMain(withoutDesktopSuffix(appId)) && (title == kProductName || title == kLegacyProductName);
}

inline bool isProcessName(std::string_view name) {
  // Linux reports at most 15 characters in /proc/PID/comm.
  return isProgramName(name) ||
         name == std::string_view(kPanel).substr(0, 15) || name == std::string_view(kWorkshop).substr(0, 15) ||
         name == std::string_view(kLegacyWorkshop).substr(0, 15);
}

bool ownsProcess(long pid);
std::string mainProgramIn(const std::string &directory);
}  // namespace hubidentity

/* Copies the old name's data folder (odyssey3d) to the new one (odysseyvk) if the new one has nothing yet: the calibration,
   the networks, the profiles and the settings channel stay there after the change of name. It does not delete or touch what
   already exists, and works only once per process. Returns how many files it copied (0 if there was nothing to copy). */
int migrarDatosDeViejoNombre();

/* Reads an environment variable of ours: first the new name (ODYSSEYVK_...) and, if it is not set, the old name's
   (ODYSSEY3D_...), for the usual shortcuts and scripts. */
const char *entornoOdyssey(const char *nombre);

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
/* Preference of the 2D to 3D converter's network, saved in ~/.config/spatialhub/red-elegida:
   1 = Samsung's network (mde_*.onnx), 2 = the native one (depth_anything_v2_small.onnx). Nothing reads it back any more. */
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
/* the boot card and the 3D display's card: gpus.h */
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
int pestanaInicio(int fallback = 1);
/* (v1.79) the panel: how wide its interface was left (0 = as it comes; v1.80, on each monitor: pantallas::keyOf) and the order its options were
   left in (their ids) */
float panelWidth(const std::string &monitor);
/* the controller's circular launcher: where it was left on each monitor (padlauncher::Position: fractions of the room it has;
   false = never moved there), and what it covers while it is open, for the other surfaces (padlauncher::Area; false = closed) */
namespace padlauncher {
struct Position;
struct Area;
}
bool launcherPosition(const std::string &monitor, padlauncher::Position *position);
void setLauncherPosition(const std::string &monitor, const padlauncher::Position &position);
bool launcherArea(padlauncher::Area *area);
void setLauncherArea(const padlauncher::Area *area);
/* (v1.89) on a wide screen, the half Juegos goes in on that monitor: izquierda, derecha or pestana; empty = not chosen (the left one) */
std::string gamesHalf(const std::string &monitor);
void setGamesHalf(const std::string &monitor, const std::string &which);
void setPanelWidth(const std::string &monitor, float w);
std::vector<std::string> optionsOrder();
/* (v1.86) and the tabs', by their names (panellayout::kTabNames) */
std::vector<std::string> tabsOrder();
void setTabsOrder(const std::vector<std::string> &names);
/* (3.1) the pinned tabs (pinned_tabs.h), in their order; empty: the factory ones. And the panel's edge the row goes on
   (pinnedtabs::Side as a number: 0 top, 1 bottom, 2 left, 3 right, the factory column) */
std::vector<std::string> pinnedTabsSaved();
namespace pinnedtabs { struct Layout; }
pinnedtabs::Layout savedTabLayout();
bool updateTabLayout(const std::vector<std::string> &factoryPins, const std::function<bool(pinnedtabs::Layout &)> &edit,
                     std::string *error = nullptr);
int tabsSide();
void setTabsSide(int side);
/* (3.1) the panel in a window (true) or as the full card, as the user chose in the title bar's pill (panel_window.h: never a window
   with the controller); and where the window was on each monitor (by its EDID key), as fractions of that screen */
bool panelInWindow(const std::string &monitor);   /* (3.1) the pill's choice, per monitor (its EDID key) */
/* (3.2.14) ShaderHub on a display without 3D, per monitor (shaderhub_choice.h): -1 not chosen yet, 0 off, 1 on */
int shaderHubChoice(const std::string &monitor);
void setShaderHubChoice(const std::string &monitor, bool on);
void setPanelInWindow(const std::string &monitor, bool window);
namespace panelwindow {
struct Kept;
}
bool panelWindowKept(const std::string &monitor, panelwindow::Kept *kept);
void setPanelWindowKept(const std::string &monitor, const panelwindow::Kept &kept);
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
// Find the main command beside this executable or on PATH, with legacy installations supported.
std::string rutaProgramaPrincipal();
bool isNativePackage();
// Replace this process with the lightweight panel, or the main command's settings mode.
void execPanelDeAjustes(const std::vector<std::string> &args);

#endif

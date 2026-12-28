/* plugin_catalog.h — (2.8.0) SpatialHub's plugins as the host sees them: where they are installed, their manifests
   (include/spatialhub/plugin.h says what a manifest holds), whether each one applies on this machine and is enabled,
   and THE CATALOGUE: every plugin the hub can offer, ours and other people's, with how it is installed, found and
   removed. The first-run picker and Ajustes › Complementos read the same catalogue (entries()).

   Rodolfo's rules for the catalogue:
     - a third-party tool that can be fetched directly and reliably (a release asset with a stable URL and a checksum, no
       login, a licence that lets the user fetch it from its author) gets a «Descargar» button (Install::Download);
     - one that cannot (an AppImage or installer of its own, a login, manual steps) is never downloaded: it is found only
       when it is installed (Install::DetectOnly), with «Se detecta solo si está instalado», its state and a link
       «Descárgalo del desarrollador» to its own page;
     - any plugin can be removed at any time and installed again. What is in the user's folder is removed directly; a
       distro package's removal is the package manager's command (shown, it needs root); a detect-only tool's files are
       never touched: its own uninstall hint and page are shown. Removal asks first, and keeps the plugin's settings unless
       the user ticks «borrar también sus ajustes».
     - what the user chose (enabled, hidden) lives in ~/.config/spatialhub/plugins.conf; a plugin's settings in
       ~/.config/spatialhub/plugins/<id>.conf.

   Header-only and without the rest of the program, so the panel, the service, the viewer and the tests share it
   (tools/test_plugin_catalog.cpp). */
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include <unistd.h>

#include "../include/spatialhub/plugin.h"
#include "config_dir.h"
#include "forge_presence.h"

namespace plugins {

/* ---------------------------------------------------------------- folders */
inline std::string envOr(const char *var, const std::string &fallback) {
  const char *v = std::getenv(var);
  return v && *v ? std::string(v) : fallback;
}
inline std::string home() { return envOr("HOME", ""); }
inline std::string userRoot() { return envOr("XDG_DATA_HOME", home() + "/.local/share") + "/spatialhub/plugins"; }
inline std::vector<std::string> systemRoots() {
  return {"/usr/lib/spatialhub/plugins", "/usr/local/lib/spatialhub/plugins", "/run/host/usr/lib/spatialhub/plugins"};
}
/* every folder of plugin folders, the first one ruling: SPATIALHUB_PLUGIN_PATH's, the user's, the system's */
inline std::vector<std::string> roots() {
  std::vector<std::string> out;
  const std::string extra = envOr("SPATIALHUB_PLUGIN_PATH", "");
  for (size_t i = 0; i <= extra.size();) {
    const size_t j = std::min(extra.find(':', i), extra.size());
    if (j > i) out.push_back(extra.substr(i, j - i));
    i = j + 1;
  }
  out.push_back(userRoot());
  for (const std::string &r : systemRoots()) out.push_back(r);
  return out;
}
inline std::string configDir() { return confdir::ofXdg(); }
inline std::string choicesPath() { return configDir() + "/plugins.conf"; }
inline std::string settingsPath(const std::string &id) { return configDir() + "/plugins/" + id + ".conf"; }
inline std::string stateDir(const std::string &id) {
  return envOr("XDG_STATE_HOME", home() + "/.local/state") + "/spatialhub/plugins/" + id;
}

inline bool readText(const std::string &path, std::string *out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}
inline std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
inline std::vector<std::string> words(const std::string &s) {
  std::istringstream in(s);
  std::vector<std::string> out;
  for (std::string w; in >> w;) out.push_back(w);
  return out;
}

/* ---------------------------------------------------------------- settings per monitor */
/* the sections of a plugin's settings that hold for `game` (may be "") on the monitor `screen` (its per-monitor key, may be ""),
   weakest first: a later one rules (include/spatialhub/plugin.h, «settings that depend on the screen»). Per-game memory sits
   inside each monitor: [<game>@<screen>] is the strongest */
inline std::vector<std::string> sectionsFor(const std::string &game, const std::string &screen) {
  std::vector<std::string> s = {"default"};
  if (!game.empty()) s.push_back(game);
  if (!screen.empty()) s.push_back("@" + screen);
  if (!game.empty() && !screen.empty()) s.push_back(game + "@" + screen);
  return s;
}

/* ---------------------------------------------------------------- the manifest */
struct Manifest {
  std::string id, version, name, description, category, homepage;
  unsigned abi = 0;
  std::string display = "any";          /* 3d · 2d · any */
  std::vector<std::string> requires_;   /* desktop:kde, session:wayland, layer, viewer, gpu:nvidia, gpu:rtx40 */
  bool enabledByDefault = true;
  std::string panel, viewer, stage, layer, service, serviceWhen = "desktop", cli, lang;
  std::vector<std::string> commands;
  std::map<std::string, std::string> other;   /* keys the host does not know, kept for the plugin's own use */
};
/* `key = value` lines; sections (`[name]`) are skipped: only the lines before the first one, or under [default], count
   (the neural plugin's manifest is read the same way by its own code) */
inline Manifest parseManifest(const std::string &text) {
  Manifest m;
  std::istringstream in(text);
  bool inDefault = true;
  for (std::string line; std::getline(in, line);) {
    line = trim(line.substr(0, line.find('#')));
    if (line.empty()) continue;
    if (line.front() == '[') {
      inDefault = line == "[default]";
      continue;
    }
    if (!inDefault) continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
    if (k == "id") m.id = v;
    else if (k == "abi") m.abi = (unsigned)std::strtoul(v.c_str(), nullptr, 10);
    else if (k == "version") m.version = v;
    else if (k == "name") m.name = v;
    else if (k == "description") m.description = v;
    else if (k == "category") m.category = v;
    else if (k == "homepage") m.homepage = v;
    else if (k == "display") m.display = v;
    else if (k == "requires") m.requires_ = words(v);
    else if (k == "enabled") m.enabledByDefault = v != "0" && v != "no";
    else if (k == "panel") m.panel = v;
    else if (k == "viewer") m.viewer = v;
    else if (k == "stage") m.stage = v;
    else if (k == "layer") m.layer = v;
    else if (k == "service") m.service = v;
    else if (k == "service_when") m.serviceWhen = v;
    else if (k == "cli") m.cli = v;
    else if (k == "lang") m.lang = v;
    else if (k == "command")
      for (const std::string &w : words(v)) m.commands.push_back(w);
    else m.other[k] = v;
  }
  // Desktop control and access to the depth map require an explicit choice.
  if (m.other.count("desktop_adapter") || m.other.count("depth_observer")) m.enabledByDefault = false;
  if (m.stage.empty() && !m.viewer.empty()) m.stage = "frame";   /* the neural plugin's viewer module, which says no stage */
  return m;
}
/* a module path a manifest names must stay inside its folder */
inline bool insideFolder(const std::string &rel) {
  return !rel.empty() && rel.front() != '/' && rel.find("..") == std::string::npos;
}

/* ---------------------------------------------------------------- what is installed */
struct Installed {
  Manifest manifest;
  std::string dir;       /* its folder */
  bool user = false;     /* in the user's folder (removable without root) */
  bool abiOk = false;    /* speaks SHP_ABI_VERSION (the neural plugin's abi = 1 is the same number) */
  std::string module(const std::string &rel) const { return insideFolder(rel) ? dir + "/" + rel : std::string(); }
};
/* every plugin folder with a manifest whose id is its folder's name; the first root that has an id rules */
inline std::vector<Installed> installed() {
  std::vector<Installed> out;
  const std::string user = userRoot();
  for (const std::string &root : roots()) {
    std::error_code ec;
    std::vector<std::filesystem::path> dirs;
    for (const auto &e : std::filesystem::directory_iterator(root, ec))
      if (e.is_directory(ec)) dirs.push_back(e.path());
    std::sort(dirs.begin(), dirs.end());
    for (const auto &d : dirs) {
      std::string text;
      if (!readText((d / SHP_MANIFEST_NAME).string(), &text)) continue;
      Manifest m = parseManifest(text);
      if (m.id.empty() || m.id != d.filename().string()) continue;
      if (std::any_of(out.begin(), out.end(), [&](const Installed &i) { return i.manifest.id == m.id; })) continue;
      Installed i;
      i.dir = d.string(), i.user = root == user, i.abiOk = m.abi == SHP_ABI_VERSION;
      i.manifest = std::move(m);
      out.push_back(std::move(i));
    }
  }
  return out;
}
inline const Installed *find(const std::vector<Installed> &all, const std::string &id) {
  for (const Installed &i : all)
    if (i.manifest.id == id) return &i;
  return nullptr;
}

/* ---------------------------------------------------------------- the user's choices: plugins.conf */
struct Choice {
  int enabled = -1;   /* -1 not chosen (the manifest's or the catalogue's default), 0, 1 */
  bool hidden = false;
  std::string updates;   /* (3.0.2) plugin_updates.h: auto | ask | off, "" as everyone's (in [updates] it is `mode`, everyone's) */
};
inline std::map<std::string, Choice> parseChoices(const std::string &text) {
  std::map<std::string, Choice> out;
  std::istringstream in(text);
  std::string section;
  for (std::string line; std::getline(in, line);) {
    line = trim(line.substr(0, line.find('#')));
    if (line.empty()) continue;
    if (line.front() == '[' && line.back() == ']') {
      section = trim(line.substr(1, line.size() - 2));
      continue;
    }
    const size_t eq = line.find('=');
    if (section.empty() || eq == std::string::npos) continue;
    const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
    if (k == "enabled") out[section].enabled = v == "1" ? 1 : 0;
    else if (k == "hidden") out[section].hidden = v == "1";
    else if (k == (section == "updates" ? "mode" : "updates")) out[section].updates = v;
  }
  return out;
}
inline std::string choicesText(const std::map<std::string, Choice> &all) {
  std::string t = "# SpatialHub: which plugins are on (Ajustes › Complementos). Each plugin's settings: plugins/<id>.conf\n";
  for (const auto &[id, c] : all) {
    t += "\n[" + id + "]\n";
    if (c.enabled >= 0) t += "enabled = " + std::to_string(c.enabled) + "\n";
    if (c.hidden) t += "hidden = 1\n";
    if (!c.updates.empty()) t += (id == "updates" ? "mode = " : "updates = ") + c.updates + "\n";
  }
  return t;
}
inline std::map<std::string, Choice> choices() {
  std::string t;
  readText(choicesPath(), &t);
  return parseChoices(t);
}
/* written whole through a temporary file and a rename */
inline bool setChoice(const std::string &id, const Choice &c) {
  auto all = choices();
  all[id] = c;
  std::error_code ec;
  std::filesystem::create_directories(configDir(), ec);
  const std::string path = choicesPath(), tmp = path + ".tmp";
  {
    std::ofstream f(tmp, std::ios::trunc);
    if (!(f << choicesText(all))) return false;
  }
  return ::rename(tmp.c_str(), path.c_str()) == 0;
}

/* ---------------------------------------------------------------- where the host runs: does a plugin apply here? */
// Keep the actual desktop identity. Distribution prefixes may precede it.
inline std::string desktopId() {
  std::string value = envOr("XDG_CURRENT_DESKTOP", "");
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return std::tolower(c); });
  std::string first, item;
  std::istringstream names(value);
  while (std::getline(names, item, ':')) {
    item = trim(item);
    if (item == "kde" || item == "plasma") return "kde";
    if (item == "gnome") return "gnome";
    if (first.empty()) first = item;
  }
  return first;
}
struct Facts {
  bool monitor3d = false;        /* a 3D monitor is connected */
  bool monitor2d = true;         /* an ordinary one */
  std::string desktop;           /* "kde", "gnome", … */
  bool wayland = false;
  bool layer = false;            /* SpatialHub's Vulkan layer is installed */
  bool viewer = true;            /* this build has the Vulkan viewer */
  bool nvidia = false, rtx40 = false;
};
/* (3.0.12) a card the neural plugin runs on: NVIDIA, Ada (RTX 40) or newer, which have VK_NV_cuda_kernel_launch. Rodolfo: «recuerda que
   esto no a usuarios AMD». Told by the PCI device ID: Ada's start at 0x2680 (AD102: RTX 4090 is 0x2684) and Blackwell's follow
   (0x2b00 on: RTX 5080 is 0x2c02); Hopper (0x23xx) has no display and Ampere and older are under it. Any card that qualifies is
   enough: an AMD or Intel card beside it (a Ryzen's own) is not held against the machine. SPATIALHUB_PCI_SYSFS replaces
   /sys/bus/pci/devices (the tests) */
inline bool neuralCardId(const std::string &vendor, const std::string &device) {
  if (vendor != "0x10de" && vendor != "0x10DE") return false;
  const unsigned long id = std::strtoul(device.c_str(), nullptr, 16);
  return id >= 0x2680 && id < 0x10000;
}
inline bool neuralCardHere() {
  static int cached = -1;
  const char *over = std::getenv("SPATIALHUB_PCI_SYSFS");
  if (cached >= 0 && !over) return cached == 1;
  bool found = false;
  std::error_code ec;
  for (const auto &d : std::filesystem::directory_iterator(over && *over ? over : "/sys/bus/pci/devices", ec)) {
    std::string vendor, device, cls;
    readText(d.path().string() + "/vendor", &vendor), readText(d.path().string() + "/device", &device), readText(d.path().string() + "/class", &cls);
    if (trim(cls).rfind("0x03", 0) == 0 && neuralCardId(trim(vendor), trim(device))) found = true;
  }
  if (!over) cached = found ? 1 : 0;
  return found;
}

inline bool inPath(const std::string &name);
inline bool hasTool(const std::string &name) {
  return !name.empty() && name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.+-") == std::string::npos &&
         name != "." && name != ".." && inPath(name);
}
/* the first requirement that is not met, or "" (all are) */
inline std::string unmet(const Manifest &m, const Facts &f) {
  if (m.other.count("desktop_adapter") && m.other.count("desktop_target") && m.other.at("desktop_target") != f.desktop)
    return "desktop:" + m.other.at("desktop_target");
  if (m.display == "3d" && !f.monitor3d) return "display:3d";
  if (m.display == "2d" && !f.monitor2d) return "display:2d";
  for (const std::string &r : m.requires_) {
    const bool ok = r.rfind("desktop:", 0) == 0 ? !f.desktop.empty() && f.desktop == r.substr(8)
                    : r.rfind("tool:", 0) == 0 ? hasTool(r.substr(5))
                    : r == "session:wayland" ? f.wayland
                    : r == "layer"           ? f.layer
                    : r == "viewer"          ? f.viewer
                    : r == "gpu:nvidia"      ? f.nvidia
                    : r == "gpu:rtx40"       ? f.rtx40
                                             : true;   /* one the host does not know is not held against it */
    if (!ok) return r;
  }
  return {};
}

/* the last `key = value` of serve.conf's text for that key, or "" */
inline std::string serveConfValue(const std::string &text, const std::string &key) {
  std::istringstream in(text);
  std::string value;
  for (std::string line; std::getline(in, line);) {
    line = trim(line.substr(0, line.find('#')));
    const size_t eq = line.find('=');
    if (eq != std::string::npos && trim(line.substr(0, eq)) == key) value = trim(line.substr(eq + 1));
  }
  return value;
}

/* ---------------------------------------------------------------- the catalogue */
enum class Origin { Ours, ThirdParty };
enum class Install {
  Integrated,   /* part of SpatialHub's own package: cannot be removed apart, only turned off */
  Package,      /* ours, as a package of its own (spatialhub-<id>) or into the user's folder from our releases */
  Download,     /* a third party's, fetched by SpatialHub from its author's release (URL and checksum pinned) */
  DetectOnly    /* a third party's that SpatialHub never downloads: found when installed, with its author's page */
};
enum class State { Integrated, InstalledUser, InstalledSystem, Detected, NotInstalled };

struct Detection {
  std::vector<std::string> layerEnv;    /* a Vulkan layer manifest that names this enable variable */
  std::vector<std::string> binaries;    /* in PATH */
  std::vector<std::string> paths;       /* relative to $HOME when they do not start with '/' */
};
struct Entry {
  std::string id;
  std::string name;          /* Spanish; the hub translates it */
  std::string description;   /* Spanish, one sentence */
  std::string category;      /* SHP_CATEGORY_* */
  Origin origin = Origin::Ours;
  Install install = Install::Package;
  std::string homepage;
  std::string package;       /* the distro package's name, when it has one */
  std::string downloadHow;   /* Install::Download/Package: what «Descargar» runs (a `spatialhub …` command line) */
  std::string uninstallHint; /* DetectOnly: what its author says to remove it */
  Detection detect;          /* DetectOnly/Download: how it is found */
  bool enabledByDefault = true;
  std::string display = "any";
  std::vector<std::string> requires_;
  std::string serveConfKey;  /* a feature that was on serve.conf's switch before it was a plugin: that key stays its switch (on unless `no`) */
  std::vector<std::string> alsoIn;   /* (2.8.2) other categories the first-run picker lists it under too (MAKO also upscales) */
  bool fixed = false;        /* (3.0) part of SpatialHub's core with no switch of its own (Weft): always on, never removed */
  std::string versionOf;     /* (3.0) a program in PATH whose `--version` the rows show (gamescope) */
  /* (3.0.34) how a tool that is no distribution package is updated and removed, when SpatialHub can tell. `appImage`: the file name
     before its version («neural-forge» for neural-forge-4.7.0-x86_64.AppImage), read from the launcher the AppImage's integrator wrote
     (Exec, X-AppImage-Version) and from ~/Applications; `flatpakId`: its Flatpak, when it is one; `ownUninstaller`: its own
     removal command, a path in the home folder (+ arguments) that must exist. None of them: «Quitar» is not offered */
  std::string appImage, flatpakId, ownUninstaller;
  bool systemPackage = false;   /* (3.0) «Instalar» runs the distribution's package manager through pkexec (downloadHow) */
  std::string installCommand;   /* (3.0) the command shown to copy beside «Instalar», when it is not the distribution's own */
  bool nativeOnly = false;      /* (3.0) «Instalar» only on a native package install (a source install builds it itself) */
  std::string releaseRepo;      /* (3.0.2) owner/repo on GitHub whose releases say its newest version (plugin_updates.h) */
  std::string tagPrefix = "v";  /* (3.0.2) what its version tags start with («render-v» for MAKO's renderer, "" for gamescope) */
};

/* ours and the third-party tools SpatialHub works with. Plugin manifests installed that are not here are added by
   entries() as ours with what their manifest says (a third party may ship a plugin in our format too) */
inline std::vector<Entry> builtinEntries() {
  std::vector<Entry> e;
  auto ours = [&](const char *id, const char *name, const char *desc, const char *cat, Install how) -> Entry & {
    Entry x;
    x.id = id, x.name = name, x.description = desc, x.category = cat, x.origin = Origin::Ours, x.install = how;
    x.homepage = "https://github.com/the-cave-dweller/spatialhub-plugins";
    e.push_back(x);
    return e.back();
  };
  auto theirs = [&](const char *id, const char *name, const char *desc, const char *cat, Install how, const char *page) -> Entry & {
    Entry x;
    x.id = id, x.name = name, x.description = desc, x.category = cat, x.origin = Origin::ThirdParty, x.install = how, x.homepage = page;
    e.push_back(x);
    return e.back();
  };
  ours("effects", "Efectos", "Efectos de shader de ReShade sobre juegos, vídeos y el escritorio.", SHP_CATEGORY_EFFECTS, Install::Integrated);
  {
    /* (3.0) Rodolfo: our own frame generation is listed, so users know they already have one; its switches are in the viewer's pages */
    /* (3.0.12) the default of every game and video («Automático»), and the recommended one */
    Entry &w = ours("weft", "Weft (generación de cuadros de SpatialHub)",
                    "La generación de cuadros propia del visor, de x2 a x6, en juegos, vídeos y el escritorio. La recomendada y la predeterminada.", SHP_CATEGORY_FRAMEGEN,
                    Install::Integrated);
    w.fixed = true, w.homepage = "https://github.com/the-cave-dweller/SpatialHub";
  }
  {
    /* still built into SpatialHub (its extraction into the spatialhub-backgrounds package is under way); its switch is serve.conf's
       `fondos`, as it always was */
    Entry &b = ours("backgrounds", "Fondos", "Vídeos de fondo de pantalla, salvapantallas 3D y la pantalla de bloqueo.", SHP_CATEGORY_BACKGROUNDS,
                    Install::Integrated);
    b.package = "spatialhub-backgrounds", b.requires_ = {"desktop:kde"}, b.serveConfKey = "fondos";
  }
  {
    Entry &w = ours("workshop", "Taller", "La ventana de ajustes finos de la trama, los perfiles y la cámara (Qt).", SHP_CATEGORY_TOOLS, Install::Package);
    w.package = "spatialhub-workshop", w.detect.binaries = {"spatialhub-workshop"};
    /* (3.0) its package of this version, from SpatialHub's release, through the package manager (src/main.cpp, installWorkshopPackage) */
    w.downloadHow = w.installCommand = "spatialhub plugin install-workshop";
    w.systemPackage = true, w.nativeOnly = true;
  }
  {
    Entry &n = ours("neural", "Renderizado neuronal",
                    "La red de NVIDIA dentro del juego y en el visor, antes o después de DLSS (Deep Learning Super Sampling).",
                    SHP_CATEGORY_NEURAL, Install::Package);
    n.homepage = "https://github.com/the-cave-dweller/spatialhub-neural", n.package = "spatialhub-neural";
    n.requires_ = {"gpu:rtx40"}, n.enabledByDefault = false;   /* (3.0.12) RTX 40 or newer (neuralCardHere), not only NVIDIA */
    n.releaseRepo = "the-cave-dweller/spatialhub-neural";
    n.downloadHow = "curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh | SPATIALHUB_PLUGIN_HOST_QUERY=1 sh";   /* neuralown::kInstallCommand */
  }
  {
    Entry &m = theirs("mako", "MAKO (MAKO Renderer)", "MAKO FG (generación de cuadros de MAKO Renderer), escalado y shaders dentro del juego, con su capa de Vulkan.", SHP_CATEGORY_FRAMEGEN,
                      Install::DetectOnly, "");
    m.detect.layerEnv = {"ENABLE_MAKO"};
    m.alsoIn = {SHP_CATEGORY_UPSCALING};
    m.releaseRepo = "eugeniosegala/MAKO", m.tagPrefix = "render-v";   /* the renderer's releases (plugin-v… are another piece) */
  }
  {
    /* (3.0) Rodolfo: gamescope in Escalado. Found in PATH with its version; when missing, «Instalar» runs the distribution's package
       manager through pkexec (polkit asks for the password in a window, SpatialHub never runs sudo), and the rows also show the command */
    Entry &g = theirs("gamescope", "gamescope", "El compositor de Valve: escala el juego y da HDR y la superposición de Steam.",
                      SHP_CATEGORY_UPSCALING, Install::Download, "https://github.com/ValveSoftware/gamescope");
    g.package = "gamescope", g.systemPackage = true, g.versionOf = "gamescope";
    g.detect.binaries = {"gamescope"};
    g.releaseRepo = "ValveSoftware/gamescope", g.tagPrefix = "";   /* no GitHub releases: its tags (3.17.1) */
    g.downloadHow = "sh -c 'if command -v pacman >/dev/null; then pkexec pacman -S --needed --noconfirm gamescope; "
                    "elif command -v apt-get >/dev/null; then pkexec apt-get install -y gamescope; "
                    "elif command -v dnf >/dev/null; then pkexec dnf install -y gamescope; "
                    "elif command -v zypper >/dev/null; then pkexec zypper --non-interactive install gamescope; "
                    "else echo \"no known package manager: install gamescope with your distribution\" >&2; exit 2; fi'";
    g.uninstallHint = "Se quita con el paquete de tu distribución (gamescope).";
  }
  {
    // This provider only exists in the catalogue when installed locally.
    Entry &f = theirs("neural-forge", "Neural Forge", "Renderizado neuronal y su propia generación de cuadros, de otro autor.", SHP_CATEGORY_NEURAL,
                      Install::DetectOnly, "");
    f.appImage = "neural-forge", f.flatpakId = "io.github.labj1987.NeuralForge";
    f.ownUninstaller = ".local/share/neural-forge/bin/neural-forge-cli uninstall";
  }
  {
    Entry &l = theirs("lsfg", "LSFG (Lossless Scaling Frame Generation) · lsfg-vk", "La generación de cuadros de Lossless Scaling en Linux; necesita el juego de Steam.",
                      SHP_CATEGORY_FRAMEGEN, Install::DetectOnly, "");
    l.detect.layerEnv = {"ENABLE_LSFG"};
    l.releaseRepo = "PancakeTAS/lsfg-vk";
    l.uninstallHint = "Se quita con el paquete de tu distribución o con su script de instalación.";
  }
  {
    Entry &v = theirs("vkbasalt", "vkBasalt", "Capa de Vulkan con efectos ReShade dentro del juego.", SHP_CATEGORY_EFFECTS, Install::DetectOnly,
                      "https://github.com/DadSchoorse/vkBasalt");
    v.detect.layerEnv = {"ENABLE_VKBASALT"};
    v.releaseRepo = "DadSchoorse/vkBasalt";
    v.uninstallHint = "Se quita con el paquete de tu distribución (vkbasalt).";
  }
  {
    /* (3.0.34) no project page that answers (github.com/vkdaedalus/vkdaedalus is a 404): no link, no version source, and «Quitar» only
       when a distribution package owns its file */
    Entry &d = theirs("vkdaedalus", "vkDaedalus", "Capa de Vulkan con menú de efectos dentro del juego.", SHP_CATEGORY_EFFECTS, Install::DetectOnly, "");
    d.detect.layerEnv = {"ENABLE_VKDAEDALUS"};
    d.detect.binaries = {"vkdaedalus-run"};
  }
  return e;
}

/* the Vulkan loader's implicit layer folders, as integraciones.cpp's carpetasCapas */
inline std::vector<std::string> layerFolders() {
  std::vector<std::string> v;
  auto list = [&](const char *var, const char *fallback, const char *suffix) {
    const std::string t = envOr(var, fallback);
    for (size_t i = 0; i <= t.size();) {
      const size_t j = std::min(t.find(':', i), t.size());
      if (j > i) v.push_back(t.substr(i, j - i) + suffix);
      i = j + 1;
    }
  };
  v.push_back(envOr("XDG_CONFIG_HOME", home() + "/.config") + "/vulkan/implicit_layer.d");
  list("XDG_CONFIG_DIRS", "/etc/xdg", "/vulkan/implicit_layer.d");
  v.push_back("/etc/vulkan/implicit_layer.d");
  v.push_back(envOr("XDG_DATA_HOME", home() + "/.local/share") + "/vulkan/implicit_layer.d");
  list("XDG_DATA_DIRS", "/usr/local/share:/usr/share", "/vulkan/implicit_layer.d");
  return v;
}
inline bool layerWithEnv(const std::string &var) {
  for (const std::string &d : layerFolders()) {
    std::error_code ec;
    for (const auto &f : std::filesystem::directory_iterator(d, ec)) {
      if (f.path().extension() != ".json") continue;
      std::string t;
      if (readText(f.path().string(), &t) && t.find("\"" + var + "\"") != std::string::npos) return true;
    }
  }
  return false;
}
inline bool inPath(const std::string &name) {
  const std::string p = envOr("PATH", "/usr/bin:/bin");
  for (size_t i = 0; i <= p.size();) {
    const size_t j = std::min(p.find(':', i), p.size());
    if (j > i && ::access((p.substr(i, j - i) + "/" + name).c_str(), X_OK) == 0) return true;
    i = j + 1;
  }
  return false;
}
inline bool detected(const Detection &d) {
  for (const std::string &v : d.layerEnv)
    if (layerWithEnv(v)) return true;
  for (const std::string &b : d.binaries)
    if (inPath(b)) return true;
  for (const std::string &p : d.paths)
    if (::access((p.front() == '/' ? p : home() + "/" + p).c_str(), F_OK) == 0) return true;
  return false;
}

/* one line of the catalogue, as the picker and «Complementos» show it */
struct Item {
  Entry entry;
  State state = State::NotInstalled;
  const Installed *installed = nullptr;   /* into the list catalogue() was given */
  bool enabled = false;                   /* the user's choice, or the default */
  bool hidden = false;
  std::string unmet;                      /* a requirement this machine does not meet ("" all are) */
  bool applies() const { return unmet.empty(); }
  // This is a label only. Keep the user's explicit choices, even when
  // an alternative ships with the viewer.
  bool recommended() const { return applies() && entry.origin == Origin::Ours && !hidden; }
  /* whether its sections show in the hub: installed (or integrated, or detected), applies here and is enabled */
  bool shown() const { return state != State::NotInstalled && applies() && enabled; }
};
inline std::vector<Item> catalogue(const std::vector<Installed> &inst, const Facts &facts, const std::map<std::string, Choice> &chosen) {
  std::vector<Entry> list = builtinEntries();
  for (const Installed &i : inst)
    if (std::none_of(list.begin(), list.end(), [&](const Entry &e) { return e.id == i.manifest.id; })) {
      Entry e;
      e.id = i.manifest.id, e.name = i.manifest.name.empty() ? i.manifest.id : i.manifest.name;
      e.description = i.manifest.description, e.category = i.manifest.category.empty() ? SHP_CATEGORY_TOOLS : i.manifest.category;
      e.origin = Origin::ThirdParty, e.install = Install::Package, e.homepage = i.manifest.homepage;
      e.enabledByDefault = i.manifest.enabledByDefault;
      list.push_back(e);
    }
  std::vector<Item> out;
  for (const Entry &e : list) {
    Item it;
    it.entry = e;
    it.installed = find(inst, e.id);
    if (e.id == "neural-forge") {
      if (!forgepresence::available()) continue;
      it.state = State::Detected;
      it.installed = nullptr;
    } else if (it.installed) it.state = it.installed->user ? State::InstalledUser : State::InstalledSystem;   /* also one built in that moved out */
    else if (e.install == Install::Integrated) it.state = State::Integrated;
    else if (detected(e.detect)) it.state = e.origin == Origin::Ours ? State::InstalledSystem : State::Detected;
    // A saved preference is not evidence that an external provider is present.
    if ((e.id == "mako" || e.id == "lsfg") && it.state == State::NotInstalled) continue;
    Manifest m;
    if (it.installed) m = it.installed->manifest;
    else m.display = e.display, m.requires_ = e.requires_;
    it.unmet = unmet(m, facts);
    const auto c = chosen.find(e.id);
    if (!e.serveConfKey.empty()) {   /* its old switch rules: the user's settings keep working */
      it.enabled = serveConfValue(confdir::serveConfText(), e.serveConfKey) != "no";
      it.hidden = c != chosen.end() && c->second.hidden;
      out.push_back(std::move(it));
      continue;
    }
    if (e.fixed) {   /* (3.0) no switch: always on */
      it.enabled = true, it.hidden = c != chosen.end() && c->second.hidden;
      out.push_back(std::move(it));
      continue;
    }
    const bool byDefault = it.installed ? it.installed->manifest.enabledByDefault && e.enabledByDefault : e.enabledByDefault;
    it.enabled = c != chosen.end() && c->second.enabled >= 0 ? c->second.enabled == 1 : byDefault;
    it.hidden = c != chosen.end() && c->second.hidden;
    out.push_back(std::move(it));
  }
  return out;
}

/* ---------------------------------------------------------------- the essentials: models a new user needs */
/* Rodolfo: the first-run window and Ajustes › Complementos offer, before the plugin list, what a brand-new user needs, each with
   one plain sentence, its size and its state, any of it skippable: the depth network (needed for 3D) and a neural rendering
   model. Downloads go through the commands the rest of the program already uses; the host reads their progress (the depth
   network's from prefs::descargaEnMarcha, the neural models' from neural_models.h) and fills `percent`. */
enum class EssentialState { Installed, Missing, Downloading, NeedsPlugin, NeedsOwnFile };
struct Essential {
  std::string id;
  std::string name, description;     /* Spanish */
  std::string plugin;                /* the plugin it belongs to ("" SpatialHub's own) */
  unsigned long long downloadBytes = 0, diskBytes = 0;
  std::string licence, page;
  std::string downloadHow;           /* the command «Descargar» runs; empty: not downloadable (the user's own file) */
  bool notice = false;               /* a third party's terms are shown and accepted first (`--accept`) */
  bool neededFor3d = false;
  bool recommended = false;          /* (3.0.12) «Recomendado» while it is missing (3.1.2: the Neural Re-Detailer, the default model) */
  std::vector<std::string> present;  /* any of these existing (relative to $HOME when not absolute) is «installed» */
  EssentialState state = EssentialState::Missing;
  int percent = -1;                  /* while downloading, when known */
};
inline bool anyExists(const std::vector<std::string> &paths) {
  for (const std::string &p : paths)
    if (!p.empty() && ::access((p.front() == '/' ? p : home() + "/" + p).c_str(), F_OK) == 0) return true;
  return false;
}
/* `neuralInstalled`: the neural plugin is installed (its models are imported by its own `neural-models` program) */
inline std::vector<Essential> essentials(bool neuralInstalled) {
  std::vector<Essential> e;
  const std::string neuralModels = userRoot() + "/neural/models";
  {
    Essential d;
    d.id = "depth", d.name = "Red de profundidad", d.neededFor3d = true;
    d.description = "Convierte cualquier imagen plana en 3D; sin ella solo se ven en 3D los juegos con profundidad propia.";
    d.downloadBytes = d.diskBytes = 49642442;   /* prefs::kBytesRedAbierta: Depth Anything V2 Small, FP16 */
    d.licence = "Apache-2.0", d.page = "https://huggingface.co/onnx-community/depth-anything-v2-small";
    d.downloadHow = "spatialhub ctl net download";
    d.present = {".local/share/odysseyvk/models/depth_anything_v2_small_fp16.onnx", ".local/share/odysseyvk/models/depth_anything_v2_small.onnx"};
    e.push_back(d);
  }
  /* (3.0.12) the neural models only where the plugin runs (neuralCardHere). (3.1.2) The Re-Detailer is the recommended one and the default; the official one first and optional (3.0.12 had it recommended, Rodolfo: «recomienda
     también en el menú de plugins en la primera apertura conseguir el DLSS de NVIDIA original»): it is the model the neural rendering is
     built for; the Re-Detailer is a modified alternative. The user downloads NVIDIA's file; SpatialHub never does */
  if (neuralCardHere()) {
    Essential o;
    o.id = "neural-official", o.plugin = "neural", o.name = "DLSS de NVIDIA (modelo oficial)";
    /* No download button: NVIDIA publishes no page of its own that ships nvngx_dlssnr.dll (checked 7 Dec 2026: the DLSS SDK on
       github.com/NVIDIA/DLSS, Streamline and developer.nvidia.com/rtx/dlss carry nvngx_dlss, _dlssd and _dlssg, not _dlssnr), and the
       copies elsewhere are third parties'. The file comes with the games that bring DLSS 5's neural rendering */
    o.description = "El modelo para el que está hecho el renderizado neuronal; el Re-Detailer es una alternativa modificada. Viene con los "
                    "juegos que traen el renderizado neuronal de DLSS 5: copia tu nvngx_dlssnr.dll a Descargas y SpatialHub lo extrae al "
                    "siguiente inicio y te dice cuándo puedes borrarlo.";
    /* (2.8.2) the plugin's own extraction (extract.so) first, then Neural Forge's and the old place */
    o.present = {envOr("XDG_DATA_HOME", home() + "/.local/share") + "/spatialhub/plugins/neural/model/full/manifest.json",
                 envOr("XDG_DATA_HOME", home() + "/.local/share") + "/neural-forge/model/full/manifest.json",
                 envOr("XDG_DATA_HOME", home() + "/.local/share") + "/odysseyvk/models/neural-rendering/full/manifest.json"};
    e.push_back(o);
    Essential r;
    r.id = "neural-re-detailer", r.plugin = "neural", r.name = "Neural Re-Detailer", r.recommended = true;   /* (3.1.2) the default model */
    /* (2.8.2) a modified network its author publishes, fetched from the author's page after the notice is accepted; it does not need the
       official extraction (the plugin brings its layout) */
    r.description = "Alternativa modificada que publica su autor (bambushu); se baja de su página tras aceptar su aviso. No necesita el modelo oficial.";
    r.downloadBytes = 291576218, r.diskBytes = 147683904;
    r.page = "https://huggingface.co/bambushu/neural-re-detailer";
    r.downloadHow = "neural-models download neural-re-detailer --accept", r.notice = true;
    r.present = {neuralModels + "/neural-re-detailer/manifest.json"};
    e.push_back(r);
  }
  for (Essential &x : e) {
    if (anyExists(x.present)) x.state = EssentialState::Installed;
    else if (!x.plugin.empty() && !neuralInstalled) x.state = EssentialState::NeedsPlugin;
    else if (x.downloadHow.empty()) x.state = EssentialState::NeedsOwnFile;
  }
  return e;
}

/* ---------------------------------------------------------------- removing one */
enum class RemoveHow { Folder, PackageManager, ItsOwn, Command, Not };   /* (3.0.34) Command: its own uninstaller or `flatpak uninstall`, run by SpatialHub */
struct Removal {
  RemoveHow how = RemoveHow::Not;
  std::string folder;     /* Folder: what is deleted */
  std::string command;    /* PackageManager: the command, to show or run (needs root) */
  std::string hint;       /* ItsOwn / Not: what to tell the user */
  std::string settings;   /* the settings file, kept unless the user asks */
};
/* (3.0) the package manager's install command on this distribution (tools/distro-tag.sh's tag), shown next to «Instalar» */
inline std::string packageInstallCommand(const std::string &distro, const std::string &package) {
  if (distro == "arch") return "pkexec pacman -S --needed " + package;
  if (distro.rfind("debian", 0) == 0 || distro.rfind("ubuntu", 0) == 0) return "pkexec apt-get install " + package;
  if (distro.rfind("fedora", 0) == 0) return "pkexec dnf install " + package;
  if (distro.rfind("opensuse", 0) == 0) return "pkexec zypper install " + package;
  return {};
}
/* (3.0) the version a program in PATH says («gamescope version 3.17.0» → «3.17.0»), asked once per process; "" when it does not say */
inline std::string programVersion(const std::string &program) {
  static std::map<std::string, std::string> known;
  const auto k = known.find(program);
  if (k != known.end()) return k->second;
  std::string v;
  if (inPath(program))
    if (FILE *f = ::popen(("timeout 3 " + program + " --version 2>&1").c_str(), "r")) {
      char buf[512];
      std::string all;
      for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0 && all.size() < 8192;) all.append(buf, n);
      ::pclose(f);
      const size_t at = all.find("version ");
      if (at != std::string::npos)
        for (size_t i = at + 8; i < all.size() && (std::isdigit((unsigned char)all[i]) || all[i] == '.'); i++) v += all[i];
      while (!v.empty() && v.back() == '.') v.pop_back();
    }
  known[program] = v;
  return v;
}
/* (3.0) whether this user had the Qt workshop before 3.0 split it out: every native package up to 2.6.29 carried it, and 2.6.29's
   updater installs only the core package, so it went missing on update. Signs: the viewer's settings history says a change
   came from the workshop («por la ventana de ajustes», ajuste::registrar), or the package manager's log shows a SpatialHub
   older than 3.0 installed here */
inline bool workshopUsedBeforeNow() {
  const std::string state = envOr("XDG_STATE_HOME", home() + "/.local/state") + "/odysseyvk/";
  std::string text;
  for (const char *f : {"preferencias.log", "preferencias.log.anterior"})
    if (readText(state + f, &text) && text.find("por la ventana de ajustes") != std::string::npos) return true;
  /* pacman, dpkg, dnf and zypper: a line naming the core package with a 1.x or 2.x version */
  struct Log {
    const char *path, *before, *after;
  };
  static const Log kLogs[] = {{"/var/log/pacman.log", "spatialhub (", ""},
                              {"/var/log/dpkg.log", "spatialhub:", " "},
                              {"/var/log/dnf.rpm.log", "spatialhub-", ""},
                              {"/var/log/zypp/history", "|spatialhub|", ""}};
  for (const Log &l : kLogs) {
    if (!readText(l.path, &text)) continue;
    for (size_t at = text.find(l.before); at != std::string::npos; at = text.find(l.before, at + 1)) {
      size_t v = at + std::strlen(l.before);
      if (*l.after) {   /* dpkg: «spatialhub:amd64 2.6.29-1» */
        v = text.find(l.after, v);
        if (v == std::string::npos) break;
        v++;
      }
      if (v + 2 < text.size() && (text[v] == '1' || text[v] == '2') && text[v + 1] == '.') return true;
    }
  }
  return false;
}
/* the same, looked at once per process (the panel asks every second) */
inline bool workshopUsedBefore() {
  static const bool used = workshopUsedBeforeNow();
  return used;
}
/* the package manager's removal command on this distribution (tools/distro-tag.sh's tag) */
inline std::string packageRemoveCommand(const std::string &distro, const std::string &package, bool unattended = false) {
  if (distro == "arch") return std::string("pkexec pacman -R ") + (unattended ? "--noconfirm " : "") + package;
  if (distro.rfind("debian", 0) == 0 || distro.rfind("ubuntu", 0) == 0) return std::string("pkexec apt-get remove ") + (unattended ? "-y " : "") + package;
  if (distro.rfind("fedora", 0) == 0) return std::string("pkexec dnf remove ") + (unattended ? "-y " : "") + package;
  if (distro.rfind("opensuse", 0) == 0) return std::string("pkexec zypper ") + (unattended ? "--non-interactive " : "") + "remove " + package;
  return {};
}
inline Removal removal(const Item &it, const std::string &distro) {
  Removal r;
  r.settings = settingsPath(it.entry.id);
  switch (it.state) {
  case State::InstalledUser:
    r.how = RemoveHow::Folder, r.folder = it.installed->dir;
    break;
  case State::InstalledSystem: {
    const std::string pkg = it.entry.package.empty() ? "spatialhub-" + it.entry.id : it.entry.package;
    r.command = packageRemoveCommand(distro, pkg);
    r.how = r.command.empty() ? RemoveHow::ItsOwn : RemoveHow::PackageManager;
    if (r.command.empty()) r.hint = "Se quita con el gestor de paquetes de tu distribución: " + pkg;
    break;
  }
  case State::Detected:
    r.how = RemoveHow::ItsOwn, r.hint = it.entry.uninstallHint;
    break;
  case State::Integrated:
    r.how = RemoveHow::Not, r.hint = "Va con SpatialHub: se puede apagar, no quitar aparte.";
    break;
  case State::NotInstalled:
    break;
  }
  return r;
}
/* removes a plugin from the user's folder (never anything else) and, if asked, its settings. Asking the user first is
   the caller's. Returns false with `err` when something could not be removed */
inline bool removeUserPlugin(const Removal &r, bool settingsToo, std::string *err) {
  if (r.how != RemoveHow::Folder || r.folder.rfind(userRoot() + "/", 0) != 0) {
    if (err) *err = "not in the user's plugin folder";
    return false;
  }
  std::error_code ec;
  std::filesystem::remove_all(r.folder, ec);
  if (ec) {
    if (err) *err = ec.message();
    return false;
  }
  if (settingsToo) std::filesystem::remove(r.settings, ec);
  /* (3.0.2) the version kept for «Volver a la anterior» (plugin_updates.h) goes with it */
  const std::string id = std::filesystem::path(r.folder).filename().string();
  std::filesystem::remove_all(envOr("XDG_DATA_HOME", home() + "/.local/share") + "/spatialhub/plugin-previous/" + id, ec);
  return true;
}

}  // namespace plugins

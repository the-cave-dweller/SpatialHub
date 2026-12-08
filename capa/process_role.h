/* process_role.h — (3.1.2) is this process the game, or a launcher or helper the game's Steam line also starts?
   Rodolfo, 7 Dec 2026: Cyberpunk 2077's own launcher (REDlauncher.exe, Qt WebEngine, started by REDprelauncher.exe) came
   up black after restarting the game. Everything a game's Steam line sets (ODYSSEYVK=1, SPATIALHUB_NEURAL=1,
   NEURAL_FORGE_ENABLE=1) reaches every process the line starts: the store's launcher, its web helpers, crash reporters, the
   anticheat's bootstrapper. In all of them our layer was loaded and the neural plugin opened. They are not the game: no depth
   to share, no HUD, no upscaler, nothing for the plugin. So in them the layer stands aside exactly as with anticheat
   (spatialhub_layer.cpp, «inert»): no hooks, no extensions or features added to the device, the plugin never opened; every
   call goes straight to the layer below.

   Decided once, from the process's own name, before the first device: the hooks and the device's extensions are chosen when
   the device is created, before any swapchain exists, so a rule like «no game-sized swapchain for N seconds» cannot take back
   what the device already carries. Names are enough: a small explicit list, a few patterns that only launchers and helpers
   carry, and the game's own executable (SPATIALHUB_GAME_EXE, set by `spatialhub game`) always counts as the game, whatever
   its name looks like.

   Pure: no Vulkan, no files. tools/test_process_role.cpp tests it. */
#ifndef SPATIALHUB_PROCESS_ROLE_H
#define SPATIALHUB_PROCESS_ROLE_H

#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace procrole {

/* lower case, without the folder (Wine's argv[0] is a Windows path: «C:\Games\REDlauncher.exe» or «Z:\mnt\…») */
inline std::string baseName(const std::string &path) {
  size_t b = path.find_last_of("/\\");
  std::string n = b == std::string::npos ? path : path.substr(b + 1);
  for (char &c : n) c = (char)std::tolower((unsigned char)c);
  return n;
}

/* the name that says which program this is, from the process's argv: Wine's own loaders («wine64-preloader», «wine») carry the
   Windows program as the next argument */
inline std::string programName(const std::vector<std::string> &argv) {
  for (const std::string &a : argv) {
    const std::string n = baseName(a);
    if (n.empty()) continue;
    if (n == "wine" || n == "wine64" || n == "wine-preloader" || n == "wine64-preloader" || n == "wineserver") continue;
    return n;
  }
  return {};
}

struct Role {
  bool helper = false;   /* stand aside in this process */
  std::string name;      /* the name that decided it */
  std::string reason;    /* for the log: «the explicit list», «the pattern "launcher"», «the game's executable» */
};

/* exact names, lower case. Launchers and their web parts, store clients, Proton's and Windows' own helpers, crash reporters
   and anticheat bootstrappers that start the real game */
inline const std::vector<const char *> &explicitList() {
  static const std::vector<const char *> l = {
      // CD Projekt RED
      "redprelauncher.exe", "redlauncher.exe", "redengineerrorreporter.exe",
      // Qt WebEngine / CEF / Chromium children
      "qtwebengineprocess.exe", "cefsharp.browsersubprocess.exe", "cefprocess.exe", "cef_process.exe", "chrome_crashpad_handler.exe",
      // EA
      "eadesktop.exe", "eabackgroundservice.exe", "ealauncher.exe", "eaconnect_microsoft.exe", "origin.exe", "originwebhelperservice.exe",
      "link2ea.exe",
      // Ubisoft
      "upc.exe", "uplaywebcore.exe", "ubisoftconnect.exe", "ubisoftgamelauncher.exe", "ubisoftgamelauncher64.exe", "uplayservice.exe",
      // Epic
      "epicgameslauncher.exe", "epicwebhelper.exe", "eosbootstrapper.exe", "epiconlineservicesuserhelper.exe",
      // Rockstar
      "rockstarservice.exe", "socialclubhelper.exe", "playgtav.exe", "playrdr2.exe",
      // Paradox
      "dowser.exe",
      // Bethesda, 2K, Battle.net
      "bethesdanetlauncher.exe", "2klauncher.exe", "battle.net.exe", "agent.exe",
      // crash reporters
      "crashreportclient.exe", "unitycrashhandler64.exe", "unitycrashhandler32.exe", "crashpad_handler.exe", "werfault.exe",
      "crashsender1403.exe",
      // anticheat bootstrappers and services
      "start_protected_game.exe", "easyanticheat_eos_setup.exe", "easyanticheat_setup.exe", "beservice.exe", "beservice_x64.exe",
      // Proton, Wine and Windows' own
      "xalia.exe", "steam.exe", "explorer.exe", "services.exe", "winedevice.exe", "rundll32.exe", "conhost.exe", "plugplay.exe",
      "svchost.exe", "rpcss.exe", "tabtip.exe", "wineboot.exe", "winemenubuilder.exe", "iexplore.exe",
      // redistributable installers
      "dxsetup.exe", "vc_redist.x64.exe", "vc_redist.x86.exe", "vcredist_x64.exe", "vcredist_x86.exe",
  };
  return l;
}

/* parts of a name only launchers and helpers carry */
inline const std::vector<const char *> &patterns() {
  static const std::vector<const char *> p = {"launcher", "crashreport", "crashhandler", "crash_handler", "crashpad", "errorreporter",
                                              "webhelper", "webengine", "browsersubprocess", "cefprocess", "redist", "installer",
                                              "_setup", "setup.exe", "updater", "bootstrap"};
  return p;
}

/* BattlEye's bootstrapper: «Game_BE.exe» starts «Game.exe» */
inline bool battlEyeBootstrapper(const std::string &n) {
  return n.size() > 7 && n.compare(n.size() - 7, 7, "_be.exe") == 0;
}

/* `names`: what this process is called (its program name from argv, its 15-letter comm…); `gameExe`: the game's own
   executable when the launcher knows it, any case, with or without a folder */
inline Role classify(const std::vector<std::string> &names, const std::string &gameExe) {
  Role r;
  const std::string game = baseName(gameExe);
  for (const std::string &raw : names) {
    const std::string n = baseName(raw);
    if (!n.empty() && !game.empty() && (n == game || (n.size() == 15 && game.compare(0, 15, n) == 0))) {
      r.name = n, r.reason = "the game's executable";
      return r;
    }
  }
  for (const std::string &raw : names) {
    const std::string n = baseName(raw);
    if (n.empty()) continue;
    for (const char *e : explicitList())
      if (n == e) {
        r.helper = true, r.name = n, r.reason = "the explicit list";
        return r;
      }
    for (const char *p : patterns())
      if (n.find(p) != std::string::npos) {
        r.helper = true, r.name = n, r.reason = std::string("the pattern \"") + p + "\"";
        return r;
      }
    if (battlEyeBootstrapper(n)) {
      r.helper = true, r.name = n, r.reason = "the pattern \"_be.exe\"";
      return r;
    }
  }
  if (!names.empty()) r.name = baseName(names.front());
  return r;
}

}  // namespace procrole

#endif

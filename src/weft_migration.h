#pragma once
/* weft_migration.h — (3.0.12) every game to Weft, once. Rodolfo: «pasa todos a weft».

   The service runs it at its start (main.cpp, serve), before anything reads a game's generation. Every game SpatialHub knows a
   frame-generation choice of (a line in weft-games, a line in generacion-juegos, or a MAKO profile naming it) gets Weft as its
   model:
     - a game where MAKO or LSFG generated keeps its multiplier (x2 to x4), its Mailbox (or else just in time, the defaults' first
       presentation) and, from MAKO's adaptive pacing, Weft's adaptive target, with Weft on; any other game, Weft in x0 with what
       its line kept (or the defaults);
     - MAKO's frame generation goes off in its profile (only `frame_generation_enabled`: the scaler and the rest stay), and the
       game's line in generacion-juegos says `no`;
     - the videos' engine, MAKO FG's host, becomes «Automático» (Weft).
   Every file rewritten is copied first to ~/.config/spatialhub/backups/weft-3.0.12/. The mark ~/.config/spatialhub/weft-everywhere
   keeps it from running again (in .config: the state folder may be deleted, and running it twice would undo a MAKO chosen since).
   After it, choosing MAKO or LSFG in a game (the hub's «Dónde se generan los cuadros») writes `other` and is kept.
   The Steam launch lines follow by themselves (integ::aplicar, with Steam closed or when it closes), and the panel says it once
   (notice()). */
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "ajuste.h"
#include "fg_memory.h"
#include "mako.h"
#include "util.h"
#include "weft_profile.h"

namespace weftmigration {

inline std::string markPath() { return rutaConfigOdyssey("weft-everywhere"); }
inline std::string backupDir() { return rutaConfigOdyssey("backups/weft-3.0.12"); }
inline std::string noticePath() { return rutaEstadoOdyssey("weft-everywhere-notice"); }

struct Report {
  bool ran = false;
  int games = 0;       /* games whose model became Weft */
  int kept = 0;        /* of them, with Weft on at the multiplier MAKO or LSFG had */
  int makoOff = 0;     /* MAKO profiles whose generation went off */
  bool videos = false; /* the videos' engine went from MAKO FG to «Automático» */
  std::vector<std::string> exes;
  std::string error;
};

inline bool due() { return !fileExists(markPath()); }

/* copies `file` into the backup folder (once: an earlier copy is the one of before) */
inline void backUp(const std::string &file) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (!fs::exists(file, ec)) return;
  fs::create_directories(backupDir(), ec);
  const fs::path to = fs::path(backupDir()) / fs::path(file).filename();
  if (!fs::exists(to, ec)) fs::copy_file(file, to, ec);
}

inline Report run() {
  Report r;
  if (!due()) return r;
  r.ran = true;
  backUp(weftprofile::path());
  backUp(fgmem::path());
  const bool makoThere = mako::instalado() || fileExists(mako::rutaConf());
  if (makoThere) backUp(mako::rutaConf());
  backUp(ajuste::rutaServeConf());

  std::set<std::string> exes;
  for (const auto &kv : weftprofile::load()) exes.insert(kv.first);
  for (const auto &kv : fgmem::load()) exes.insert(kv.first);
  /* MAKO's profiles name more than games (vkcube, gamescope, mako-fg-host, a list of launchers to leave alone): only a game's
     executable, a Windows .exe or a Linux .x86_64, and not a launcher's */
  if (makoThere)
    for (const std::string &e : mako::juegosConPerfil()) {
      const std::string low = strLower(e);
      const auto ends = [&](const char *x) { const std::string t = x; return low.size() > t.size() && low.compare(low.size() - t.size(), t.size(), t) == 0; };
      static const std::set<std::string> launchers = {"launcher.exe", "redlauncher.exe", "redprelauncher.exe", "explorer.exe", "socialclubhelper.exe",
                                                      "losslessscaling.exe", "xalia.exe"};
      if (e.empty() || e[0] == '/' || launchers.count(low) || !(ends(".exe") || ends(".x86_64"))) continue;
      exes.insert(e);
    }
  const auto choices = fgmem::load();
  const auto lines = weftprofile::load();
  for (const std::string &exe : exes) {
    const auto line = lines.find(exe);
    const mako::Perfil p = makoThere ? mako::leer(exe) : mako::Perfil{};
    const auto chose = choices.find(exe);
    const bool makoGenerated = (p.existe && p.puesta) || (chose != choices.end() && chose->second && !(line != lines.end() && line->second.selected));
    const bool alreadyWeft = line != lines.end() && line->second.selected;
    if (!alreadyWeft) {
      weftprofile::Game w = line != lines.end() ? line->second : weftprofile::byDefault();
      w.selected = true;
      if (makoGenerated) {
        /* MAKO's Mailbox is a choice and is kept; otherwise just in time, the first time's (fg_defaults.h) */
        w.on = true, w.multiplier = std::max(2, std::min(4, p.existe ? p.multiplicador : 2)), w.mailbox = p.existe && p.mailbox, w.justInTime = !w.mailbox, w.presentDefault = !w.mailbox;
        w.target = p.existe && p.adaptativa ? 3 : 0;
        r.kept++;
      } else {
        w.on = false;
      }
      /* a game with no line and nothing generating already follows the default: no line is written for it */
      if (line != lines.end() || makoGenerated) {
        if (!weftprofile::store(exe, w)) r.error = "could not write " + weftprofile::path();
        r.games++, r.exes.push_back(exe);
      }
    }
    if (p.existe && p.puesta) {
      std::string err;
      if (mako::fijar(exe, {{"frame_generation_enabled", "false"}}, &err)) r.makoOff++;
      else if (r.error.empty()) r.error = "MAKO's profile of " + exe + ": " + err;
    }
    if (chose != choices.end() && chose->second) fgmem::store(exe, false);
  }
  {
    const auto sc = ajuste::leerServeConf();
    if (const auto vm = sc.find("fg_video_modelo"); vm != sc.end() && vm->second == "mako") {
      std::string err;
      r.videos = ajuste::fijarEnServeConf("fg_video_modelo", "auto", &err);
      if (!r.videos && r.error.empty()) r.error = "serve.conf: " + err;
    }
  }
  {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(markPath()).parent_path(), ec);
    std::ofstream m(markPath(), std::ios::trunc);
    m << "# SpatialHub 3.0.12 moved every game's frame generation to Weft once (" << r.games << " games); backups in " << backupDir()
      << ". Deleting this file runs it again at the service's next start.\n";
  }
  if (r.games > 0 || r.makoOff > 0 || r.videos) {
    std::ofstream n(noticePath(), std::ios::trunc);
    n << r.games << "\n";
  }
  return r;
}

/* the notice, once: true (and the file gone) if there is one to show */
inline bool notice() {
  if (!fileExists(noticePath())) return false;
  std::error_code ec;
  std::filesystem::remove(noticePath(), ec);
  return true;
}

}  // namespace weftmigration

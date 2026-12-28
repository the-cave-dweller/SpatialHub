/* crash_report.h — (3.0.56) Smoke, when a game DIES: what killed it, what to try, and a GitHub issue the user reviews and files.

   Rodolfo, 7 Dec 2026: «que smoke tenga capacidad de detectar una irregularidad que mate un juego y en base a ello, sugerir,
   elaborar un reporte para git»; «que pueda él meter el log o de pasos de cómo»; «sólo que primero pregunta, y ya luego abres el
   navegador para subirlo».

   Smoke (capa/feature_guard.h) watches a RUNNING game's frames. This is its other half, in `spatialhub game` (the launch wrapper,
   the game's parent), at the moment the game ends:
     1. DETECT. What it reads, strongest first:
          - the kernel's GPU lines that appeared during the run (NVIDIA Xid, NV_ERR_*, amdgpu ring timeouts and resets): a GPU fault;
          - VK_ERROR_DEVICE_LOST seen by the layer (the timeline's `device-lost`);
          - the game ended by a crash signal (SIGSEGV, SIGABRT, SIGBUS, SIGILL, SIGFPE, SIGTRAP; or a shell's 128+N), or the system
            kept a core dump of one of its processes during the run;
          - a frozen picture: the layer's heartbeat stood still for kStallSeconds or more while the game was alive, and the game
            then ended without closing its Vulkan device (killed, or by itself);
          - an abrupt end right after something changed: the game ended without closing its device within kRecentSeconds of a
            feature of ours starting to work, a setting changed in the panel or the 3D session changing mode;
          - a death at start: a non-zero exit within kEarlySeconds, its device still open.
        A clean device close (the layer's `device-closed`) and exit code 0 is a normal quit, whatever came before it.
     2. CORRELATE. The timeline (capa/crash_timeline.h) says what was active and what changed last. The suspect is, in order: what
        Smoke itself held responsible for a lost device; the last change within kRecentSeconds of the end; nothing («no single
        feature stands out»). Third-party layers (MAKO, lsfg-vk, gamescope's WSI layer, MangoHud, vkBasalt, the neural plugin,
        Neural Forge) are listed as present, never blamed by name, and never acted on: Smoke never switches the neural plugin's
        hook off (3.0.54, «debe excluirlo»).
     3. ASK FIRST. The finding is stored in ~/.local/state/odysseyvk/crashes (the record and the anonymised session log, nothing
        else, nowhere else) and the service asks with a notification: «Sí» / «Ver detalles» / «No». «No» is remembered for that
        crash. Nothing is opened, copied or written elsewhere before a yes.
     4. SUGGEST. The panel's report page shows the cause and, when the suspect is one of the layer's features Smoke manages (the
        depth copy, the HUD mask), the action to switch it off in that game (the same record `spatialhub smoke` writes; Smoke's
        rules about versions apply). Anything else is a suggestion in words: no button that does nothing.
     5. REPORT. After the yes: an issue in English (GitHub's language here), with the cause, the steps written from the timeline,
        expected and actual, the environment, the evidence and the log around the end in a <details> block. The user edits it on
        the report page, which opens the browser on «New issue» already filled; the user files it. Too long for an address: the
        text goes to the clipboard and the address carries a short body that says so. The whole anonymised session log is a file
        to attach by hand.

   Privacy: everything that is stored or leaves goes through anonymise(): reportcapture::Redactor (home folder, user and host
   names, Steam IDs, secrets, tokens, e-mail addresses, browser titles) plus any /home/<name>, removable-media paths, MAC and
   non-local IP addresses, serial numbers and long hexadecimal runs (EDID dumps, machine ids), and the window titles our service
   writes after « | ».

   The pure parts (classify, steps, anonymise, body, url) are tested in tools/test_crash_report.cpp. */
#pragma once

#include "../capa/crash_timeline.h"
#include "../capa/feature_guard.h"
#include "monitor.h"
#include "report_capture.h"
#include "util.h"

#include <dirent.h>
#include <signal.h>
#include <sys/utsname.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace crashreport {

inline constexpr double kStallSeconds = 10.0;    /* no frame this long while alive: the picture stopped */
inline constexpr double kRecentSeconds = 20.0;   /* a change this close to the end is the suspect */
inline constexpr double kEarlySeconds = 25.0;    /* a non-zero exit this soon, device open: died at start */
inline constexpr size_t kUrlLimit = 7000;        /* GitHub cuts longer addresses */

/* ================================================================ what does not read the computer */

/* ---- privacy ---- */

inline bool hexDigit(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

inline std::string anonymise(std::string s, const reportcapture::Redactor &r) {
  s = r.apply(s);
  using reportcapture::isAlnum;
  using reportcapture::isDigit;
  /* anyone's home and removable media: /home/<name>, /run/media/<name>, /media/<name> */
  for (const char *pre : {"/home/", "/run/media/", "/media/"}) {
    const std::string p = pre;
    for (size_t i = s.find(p); i != std::string::npos; i = s.find(p, i + 1)) {
      if (p == "/media/" && i >= 4 && s.compare(i - 4, 4, "/run") == 0) continue;
      size_t e = i + p.size();
      while (e < s.size() && s[e] != '/' && s[e] != ' ' && s[e] != '\n' && s[e] != '"' && s[e] != '\'' && s[e] != ':') e++;
      if (e == i + p.size()) continue;
      const std::string with = p == "/home/" ? "~" : p + "(user)";
      s.replace(i, e - i, with);
    }
  }
  /* MAC addresses (aa:bb:cc:dd:ee:ff) */
  for (size_t i = 0; i + 17 <= s.size(); i++) {
    bool mac = true;
    for (int k = 0; k < 17 && mac; k++) mac = (k % 3 == 2) ? s[i + k] == ':' : hexDigit(s[i + k]);
    if (mac && (i == 0 || !hexDigit(s[i - 1])) && (i + 17 == s.size() || !hexDigit(s[i + 17]))) s.replace(i, 17, "(mac removed)");
  }
  /* IPv4 other than loopback and 0.0.0.0 */
  for (size_t i = 0; i < s.size(); i++) {
    if (!isDigit(s[i]) || (i > 0 && (isDigit(s[i - 1]) || s[i - 1] == '.'))) continue;
    size_t e = i;
    int dots = 0, groups = 0;
    bool ok = true;
    while (ok) {
      size_t g = e;
      while (g < s.size() && isDigit(s[g])) g++;
      if (g == e || g - e > 3 || std::atoi(s.substr(e, g - e).c_str()) > 255) {
        ok = groups == 4;
        break;
      }
      groups++, e = g;
      if (groups == 4) break;
      if (e < s.size() && s[e] == '.') dots++, e++;
      else {
        ok = false;
        break;
      }
    }
    if (!ok || dots != 3 || (e < s.size() && (isDigit(s[e]) || s[e] == '.'))) continue;
    const std::string ip = s.substr(i, e - i);
    if (ip.rfind("127.", 0) == 0 || ip == "0.0.0.0") continue;
    s.replace(i, e - i, "(ip removed)");
  }
  /* serial numbers: «serial 0x01234567», «Serial: ABC123», «SN=…», «serial_number …» */
  {
    std::string low;
    for (char c : s) low += reportcapture::lower(c);
    for (const char *w : {"serial", "sn:", "sn="}) {
      for (size_t i = low.find(w); i != std::string::npos; i = low.find(w, i + 1)) {
        if (i > 0 && (isAlnum(low[i - 1]) || low[i - 1] == '(')) continue;   /* «(serial removed)» is ours */
        size_t v = i + std::strlen(w);
        while (v < s.size() && (isAlnum(s[v]) || s[v] == '_')) v++;   /* «serial_number», «serialno» */
        while (v < s.size() && (s[v] == ' ' || s[v] == ':' || s[v] == '=' || s[v] == '"' || s[v] == '#')) v++;
        size_t e = v;
        while (e < s.size() && (isAlnum(s[e]) || s[e] == '-' || s[e] == '_')) e++;
        if (e - v < 3) continue;
        s.replace(v, e - v, "(serial removed)"), low.replace(v, e - v, "(serial removed)");
      }
    }
  }
  /* long hexadecimal runs: EDID dumps, machine ids, hashes of the user's things */
  for (size_t i = 0; i < s.size(); i++) {
    if (!hexDigit(s[i]) || (i > 0 && (isAlnum(s[i - 1]) || s[i - 1] == '_'))) continue;
    size_t e = i;
    bool letter = false;
    while (e < s.size() && hexDigit(s[e])) letter = letter || !isDigit(s[e]), e++;
    if (e - i >= 32 && letter && (e == s.size() || !(isAlnum(s[e]) || s[e] == '_'))) s.replace(i, e - i, "(hex removed)");
    else i = e;
  }
  /* our service names the window it acts on after « | » (its title can be what the user was watching or writing) */
  {
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
      size_t e = s.find('\n', i);
      if (e == std::string::npos) e = s.size();
      std::string l = s.substr(i, e - i);
      const bool ours = l.find("[serve]") != std::string::npos || l.find("[ventana]") != std::string::npos;
      if (ours)
        if (const size_t bar = l.find(" | "); bar != std::string::npos && l.find("(title removed)", bar) == std::string::npos) {
          size_t end = l.find(" (", bar + 3);   /* «… | title (uuid) · …»: the uuid stays */
          if (end == std::string::npos) end = l.size();
          l.replace(bar + 3, end - bar - 3, "(title removed)");
        }
      out += l;
      if (e < s.size()) out += '\n';
      i = e + 1;
    }
    s = out;
  }
  return s;
}

/* ---- the ending ---- */

struct Exit {
  bool signaled = false;   /* WIFSIGNALED */
  int signal = 0;
  int code = 0;            /* WEXITSTATUS */
  double seconds = 0.0;    /* how long it ran */
};

inline const char *signalName(int s) {
  switch (s) {
    case SIGILL: return "SIGILL";
    case SIGTRAP: return "SIGTRAP";
    case SIGABRT: return "SIGABRT";
    case SIGBUS: return "SIGBUS";
    case SIGFPE: return "SIGFPE";
    case SIGKILL: return "SIGKILL";
    case SIGSEGV: return "SIGSEGV";
    case SIGTERM: return "SIGTERM";
    case SIGINT: return "SIGINT";
    case SIGHUP: return "SIGHUP";
    default: return "";
  }
}
inline bool crashSignal(int s) { return s == SIGSEGV || s == SIGABRT || s == SIGBUS || s == SIGILL || s == SIGFPE || s == SIGTRAP; }
/* the signal that ended it: its own, or a shell's «exit 128+N» */
inline int endingSignal(const Exit &x) {
  if (x.signaled) return x.signal;
  if (x.code > 128 && x.code < 160) return x.code - 128;
  return 0;
}

struct Facts {
  std::string appid, game;
  Exit exit;
  double launchedAt = 0.0, endedAt = 0.0;   /* unix time */
  std::vector<crashline::Event> timeline;
  std::string kernelGpu;   /* the kernel's GPU lines that appeared during the run */
  std::string coredumps;   /* the core dumps of the game's processes during the run */
};

enum class Kind { None, GpuFault, DeviceLost, CrashSignal, Hang, AbruptAfterChange, EarlyExit };
inline const char *kindKey(Kind k) {
  switch (k) {
    case Kind::GpuFault: return "gpu-fault";
    case Kind::DeviceLost: return "device-lost";
    case Kind::CrashSignal: return "crash";
    case Kind::Hang: return "hang";
    case Kind::AbruptAfterChange: return "abrupt";
    case Kind::EarlyExit: return "early-exit";
    default: return "none";
  }
}

struct Verdict {
  Kind kind = Kind::None;
  int confidence = 0;               /* 1 weak, 2 likely, 3 certain that it died abnormally */
  std::string cause;                /* one English sentence: «it crashed with SIGSEGV» */
  std::string evidence;             /* English lines: what was read */
  std::string suspect;              /* a key: depth-copy, hud-mask, session, framegen, effects, offload… or empty */
  std::string suspectWhat;          /* the suspect in English words */
  std::string action;               /* what the panel can do about it: «smoke-off» (a layer feature) or empty */
  std::vector<std::string> active;  /* our features that had worked in the run */
  std::vector<std::string> others;  /* third-party layers and tools present */
  double endT = 0.0;
};

/* a panel setting's id (prefs::aplicar) -> a stable key, and its English words */
inline std::pair<std::string, std::string> settingOf(const std::string &id) {
  static const struct {
    const char *prefix, *key, *words;
  } kTable[] = {{"fgw:", "framegen", "frame generation (Weft or MAKO)"}, {"fgj:", "framegen", "frame generation (Weft or MAKO)"},
                {"fgdef:", "framegen", "frame generation (Weft or MAKO)"}, {"fg:", "framegen", "frame generation (Weft or MAKO)"},
                {"efx:nf:", "neural-forge", "Neural Forge"}, {"efx:", "effects", "the effects"},
                {"offload", "offload", "Offload (work on the second card)"}, {"haz:", "beam", "ShaderBeam"},
                {"full3d", "full3d", "Full 3D"}, {"reesc:", "upscale", "upscaling"},
                {"integ:", "launch", "the game's launch options (Integraciones)"}, {"profundidad_dlss", "depth-source", "the depth source"},
                {"fuente_profundidad", "depth-source", "the depth source"}, {"hud_plano", "hud-flat", "the flat HUD"},
                {"smoke:on:", "smoke", "a feature handed back to Smoke"}, {"capa_fps_tope", "fps-cap", "the FPS cap"},
                {"fps_juego", "fps-cap", "the FPS cap"}};
  for (const auto &t : kTable)
    if (id.rfind(t.prefix, 0) == 0) return {t.key, t.words};
  return {"setting", "the setting «" + id + "»"};
}

/* the panel's own clicks that change nothing in a game: not noted */
inline bool panelNavigation(const std::string &id) {
  static const char *kSkip[] = {"informe:", "plegar:", "stores:view", "account:", "uninstall:", "plugin:", "plg:", "ajustes:", "juegos_ver",
                                "juegos_no_instalados", "integ:bug_", "wall:", "atajo:", "kwin_card:", "workshop_notice:", "crash:"};
  for (const char *k : kSkip)
    if (id.rfind(k, 0) == 0) return true;
  return false;
}

inline std::string layerFeatureWords(const std::string &k) {
  return k == "depth-copy" ? "SpatialHub's depth copy" : k == "hud-mask" ? "SpatialHub's HUD mask" : k;
}

inline std::string clock(double seconds) {
  if (seconds < 0) seconds = 0;
  const long s = (long)seconds;
  char b[32];
  if (s >= 3600) std::snprintf(b, sizeof b, "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
  else std::snprintf(b, sizeof b, "%02ld:%02ld", s / 60, s % 60);
  return b;
}

inline std::vector<std::string> splitWords(const std::string &s, char sep = ',') {
  std::vector<std::string> v;
  size_t i = 0;
  while (i <= s.size()) {
    size_t e = s.find(sep, i);
    if (e == std::string::npos) e = s.size();
    std::string w = strTrim(s.substr(i, e - i));
    if (!w.empty()) v.push_back(w);
    i = e + 1;
  }
  return v;
}

inline Verdict classify(const Facts &f) {
  Verdict v;
  const double end = f.endedAt > 0.0 ? f.endedAt : (f.timeline.empty() ? 0.0 : f.timeline.back().t);
  v.endT = end;
  /* what the timeline says */
  std::map<long, int> devices;   /* pid -> devices open */
  bool anyDevice = false, deviceLost = false, stalled = false;
  double lastChangeT = -1.0, stallFor = 0.0;
  std::string lastChangeKey, lastChangeWords, lostSuspect;
  std::set<std::string> active, others;
  for (const crashline::Event &e : f.timeline) {
    if (e.kind == "device") devices[e.pid]++, anyDevice = true;
    else if (e.kind == "device-closed") devices[e.pid]--;
    else if (e.kind == "device-lost") deviceLost = true;
    else if (e.kind == "feature") {
      /* «depth-copy started» */
      const std::string k = e.text.substr(0, e.text.find(' '));
      active.insert(k);
      lastChangeT = e.t, lastChangeKey = k, lastChangeWords = layerFeatureWords(k) + " started working";
    } else if (e.kind == "smoke") {
      /* «depth-copy off: the card was lost (VK_ERROR_DEVICE_LOST) while it worked» */
      if (e.text.find("DEVICE_LOST") != std::string::npos) lostSuspect = e.text.substr(0, e.text.find(' '));
    } else if (e.kind == "panel") {
      const auto [key, words] = settingOf(e.text.substr(0, e.text.find(' ')));
      lastChangeT = e.t, lastChangeKey = key, lastChangeWords = words + " was changed in the panel";
    } else if (e.kind == "session") {
      lastChangeT = e.t, lastChangeKey = "session", lastChangeWords = "the 3D session changed (" + e.text + ")";
    } else if (e.kind == "stall" || e.kind == "frozen") {   /* «frozen»: still stopped when the game ended, the whole time */
      stalled = true, stallFor = std::max(stallFor, std::atof(e.text.c_str()));
    } else if (e.kind == "resume") {
      stalled = false;
    } else if (e.kind == "layers" || e.kind == "options") {
      for (const std::string &w : splitWords(e.text)) {
        static const char *kThird[] = {"mako", "mako-fg", "lsfg", "lsfg-vk", "gamescope", "gamescope-wsi", "mangohud", "vkbasalt", "neural-plugin",
                                       "neural-forge", "dxvk", "vkd3d", "reshade", "own-lsfgvk", "own-wsi", "mako-loaded"};
        for (const char *t : kThird)
          if (w == t) others.insert(w);
        static const char *kOurs[] = {"weft", "weft-mailbox", "layer", "off-viewer", "off-analysis", "off-compose", "off-effects", "off-beam",
                                      "neural-ours", "head-tracking", "fps-display"};
        for (const char *o : kOurs)
          if (w == o) active.insert(w);
      }
    }
  }
  bool deviceOpen = false;
  for (const auto &[pid, n] : devices) deviceOpen = deviceOpen || n > 0;
  const bool cleanClose = anyDevice && !deviceOpen;
  v.active.assign(active.begin(), active.end());
  v.others.assign(others.begin(), others.end());
  const int sig = endingSignal(f.exit);
  const std::string gpu = reportcapture::kernelGpuSummary(f.kernelGpu);
  char buf[256];
  auto evidence = [&](const std::string &l) { v.evidence += "- " + l + "\n"; };
  if (sig) {
    std::snprintf(buf, sizeof buf, "exit: signal %d (%s)%s", sig, *signalName(sig) ? signalName(sig) : "?", f.exit.signaled ? "" : " through its launcher's exit code");
    evidence(buf);
  } else {
    evidence("exit: code " + std::to_string(f.exit.code));
  }
  evidence(std::string("Vulkan device: ") + (!anyDevice ? "the layer saw none" : cleanClose ? "closed cleanly" : "still open when the game ended"));
  if (!gpu.empty()) evidence("kernel GPU lines during the run: " + gpu);
  if (deviceLost) evidence("VK_ERROR_DEVICE_LOST seen by SpatialHub's layer");
  if (!strTrim(f.coredumps).empty()) evidence("core dump(s) during the run");
  if (stallFor > 0.0) {
    std::snprintf(buf, sizeof buf, "the picture stood still for %.0f s%s", stallFor, stalled ? " and never came back" : " and came back");
    evidence(buf);
  }
  std::snprintf(buf, sizeof buf, "ran %s", clock(f.exit.seconds).c_str());
  evidence(buf);

  /* the verdict, strongest first */
  if (!gpu.empty()) {
    v.kind = Kind::GpuFault, v.confidence = 3, v.cause = "the graphics card faulted (" + gpu + ")";
  } else if (deviceLost) {
    v.kind = Kind::DeviceLost, v.confidence = 3, v.cause = "the Vulkan device was lost (VK_ERROR_DEVICE_LOST)";
  } else if ((sig && crashSignal(sig)) || !strTrim(f.coredumps).empty()) {
    v.kind = Kind::CrashSignal, v.confidence = 3;
    v.cause = sig && crashSignal(sig) ? std::string("it crashed with ") + signalName(sig) : "it crashed (a core dump was written)";
  } else if (stalled && stallFor >= kStallSeconds && !(cleanClose && f.exit.code == 0 && !sig)) {
    v.kind = Kind::Hang, v.confidence = 2;
    std::snprintf(buf, sizeof buf, "the picture froze for %.0f s and the game then %s", stallFor,
                  sig == SIGKILL || sig == SIGTERM ? (std::string("was killed (") + signalName(sig) + ")").c_str() : "ended");
    v.cause = buf;
  } else if (anyDevice && deviceOpen && lastChangeT > 0.0 && end - lastChangeT <= kRecentSeconds && (f.exit.code != 0 || sig)) {
    v.kind = Kind::AbruptAfterChange, v.confidence = 2;
    std::snprintf(buf, sizeof buf, "it ended abruptly %.0f s after %s", end - lastChangeT, lastChangeWords.c_str());
    v.cause = buf;
  } else if (anyDevice && deviceOpen && f.exit.code != 0 && f.exit.seconds > 0.0 && f.exit.seconds < kEarlySeconds) {
    v.kind = Kind::EarlyExit, v.confidence = 2;
    std::snprintf(buf, sizeof buf, "it died %.0f s after starting (exit code %d)", f.exit.seconds, f.exit.code);
    v.cause = buf;
  }
  if (v.kind == Kind::None) return v;
  /* the suspect */
  if (!lostSuspect.empty()) {
    v.suspect = lostSuspect, v.suspectWhat = layerFeatureWords(lostSuspect) + " (it worked when the card was lost)";
  } else if (lastChangeT > 0.0 && end - lastChangeT <= kRecentSeconds) {
    std::snprintf(buf, sizeof buf, " (%.0f s before the end)", end - lastChangeT);
    v.suspect = lastChangeKey, v.suspectWhat = lastChangeWords + buf;
  }
  if (v.suspect == "depth-copy" || v.suspect == "hud-mask") v.action = "smoke-off";
  if (v.kind == Kind::AbruptAfterChange && v.suspect.empty()) v.suspect = lastChangeKey;
  return v;
}

/* ---- the steps, from the timeline ---- */

inline std::string stepOf(const crashline::Event &e) {
  if (e.kind == "launch") return "Launched " + e.text + ".";
  if (e.kind == "options") return "Options on for this game: " + e.text + ".";
  if (e.kind == "layers") return "Other layers in the game: " + e.text + ".";
  if (e.kind == "device") return "The game opened its Vulkan device: " + e.text + ".";
  if (e.kind == "swapchain") return "The game created its swapchain: " + e.text + ".";
  if (e.kind == "feature") return layerFeatureWords(e.text.substr(0, e.text.find(' '))) + " started working.";
  if (e.kind == "smoke") return "Smoke: " + e.text + ".";
  if (e.kind == "session") return "The 3D session changed: " + e.text + ".";
  if (e.kind == "panel") return "Changed " + settingOf(e.text.substr(0, e.text.find(' '))).second + " in the panel (" + e.text + ").";
  if (e.kind == "stall") return "The picture stopped: no frame for " + e.text + " while the game was still running.";
  if (e.kind == "resume") return "The picture came back after " + e.text + ".";
  if (e.kind == "device-lost") return "The Vulkan device was lost (VK_ERROR_DEVICE_LOST).";
  if (e.kind == "device-closed") return "The game closed its Vulkan device.";
  if (e.kind == "exit" || e.kind == "frozen") return "";   /* the last step says it, with the verdict */
  return e.kind + ": " + e.text + ".";
}

/* «1. Launched …», «2. 00:03:12 …», the last one the end. Repeated swapchains go together; at most `max` steps */
inline std::string steps(const Facts &f, const Verdict &v, size_t max = 16) {
  const double t0 = f.launchedAt > 0.0 ? f.launchedAt : (f.timeline.empty() ? 0.0 : f.timeline.front().t);
  std::vector<std::string> out;
  int swapchains = 0;
  std::string lastSwap;
  double lastSwapT = 0.0;
  auto flushSwap = [&] {
    if (swapchains > 1) out.push_back(clock(lastSwapT - t0) + " the game recreated its swapchain " + std::to_string(swapchains - 1) +
                                      " time(s) (last: " + lastSwap + ").");
    swapchains = 0;
  };
  for (const crashline::Event &e : f.timeline) {
    if (e.kind == "swapchain") {
      if (swapchains++ == 0) out.push_back(clock(e.t - t0) + " " + stepOf(e));
      lastSwap = e.text, lastSwapT = e.t;
      continue;
    }
    flushSwap();
    const std::string s = stepOf(e);
    if (s.empty()) continue;
    out.push_back(e.kind == "launch" ? s : clock(e.t - t0) + " " + s);
  }
  flushSwap();
  std::string last = clock((f.endedAt > 0.0 ? f.endedAt : v.endT) - t0) + " The game died: " + v.cause + ".";
  size_t dropped = 0;
  if (out.size() + 1 > max) {
    /* the launch and the last ones are what tell it */
    const size_t keep = max - 2;
    dropped = out.size() - 1 - keep;
    std::vector<std::string> k = {out.front(), "(" + std::to_string(dropped) + " earlier events are in the attached session log)"};
    k.insert(k.end(), out.end() - (std::ptrdiff_t)keep, out.end());
    out = k;
  }
  out.push_back(last);
  std::string t;
  int n = 1;
  for (const std::string &s : out) t += (s.rfind("(", 0) == 0 ? std::string("   ") : std::to_string(n++) + ". ") + s + "\n";
  return t;
}

/* ---- the issue ---- */

struct Draft {
  std::string title;      /* «[Smoke] Game (app 4242): it crashed with SIGSEGV» */
  std::string happened;   /* one line, editable on the report page («Qué pasó») */
  std::string suspect;    /* «Smoke's suspect: …», or empty */
  std::string expected;   /* editable («Qué esperabas») */
  std::string stepsText;  /* written by Smoke from the timeline */
  std::string userSteps;  /* what the user adds («Cómo repetirlo») */
  std::string details;    /* environment, evidence and the log around the end (markdown) */
};

inline std::string body(const Draft &d, const std::string &sessionFile) {
  auto o = [](const std::string &t) { return strTrim(t).empty() ? std::string("_(not written)_") : t; };
  std::string b = "### What happened\n" + o(d.happened) + (d.suspect.empty() ? "" : "\n\n" + d.suspect) +
                  "\n\n### Steps (written by Smoke from the game's timeline)\n" + o(d.stepsText) +
                  (strTrim(d.userSteps).empty() ? std::string() : "\n\nThe user adds: " + d.userSteps) + "\n\n### Expected\n" + o(d.expected) +
                  "\n\n" + d.details;
  if (!sessionFile.empty())
    b += "\nThe whole anonymised session log is in `" + sessionFile + "`: drag it into this issue.\n";
  b += "\n_Detected by Smoke (SpatialHub's crash monitor). Reviewed and filed by the user._\n";
  return b;
}

inline std::string title(const Draft &d) {
  std::string t = d.title.empty() ? d.happened.substr(0, d.happened.find('\n')) : d.title;
  if (t.size() > 100) {
    size_t c = 100;
    while (c > 0 && ((unsigned char)t[c] & 0xC0) == 0x80) c--;
    t = t.substr(0, c) + "…";
  }
  return t.empty() ? std::string("[Smoke] A game died") : t;
}

/* the «New issue» address. Too long: a short body that says the whole text is on the clipboard (`*whole` false) */
inline std::string url(const std::string &repo, const Draft &d, const std::string &sessionFile, bool *whole = nullptr, size_t limit = kUrlLimit) {
  const std::string base = repo + "/issues/new?title=" + informe::codificar(title(d)) + "&body=";
  std::string u = base + informe::codificar(body(d, sessionFile));
  if (whole) *whole = true;
  if (u.size() <= limit) return u;
  if (whole) *whole = false;
  std::string happened = d.happened;
  if (happened.size() > 600) happened = happened.substr(0, 600) + "…";
  const std::string shortBody = "### What happened\n" + happened +
                                "\n\n**The whole report was copied to the clipboard: paste it here, replacing this text.**" +
                                (sessionFile.empty() ? std::string() : "\nIt is also saved as `" + sessionFile + "`.") + "\n";
  u = base + informe::codificar(shortBody);
  if (u.size() > limit) u = base + informe::codificar("**The report was copied to the clipboard: paste it here.**\n");
  return u;
}

/* ---- the record: ~/.local/state/odysseyvk/crashes/<id>.crash ----
   key=value lines, values with «\n» for new lines. state: new (not asked yet) · asked · accepted (the user said yes) · filed (opened on GitHub) · dismissed */
struct Record {
  std::string id, state = "new", appid, game, kind, cause, suspect, suspectWhat, action, version;
  int confidence = 0;
  long when = 0;
};

inline std::string escapeValue(const std::string &s) {
  std::string o;
  for (char c : s) o += c == '\n' ? std::string("\\n") : c == '\\' ? std::string("\\\\") : std::string(1, c);
  return o;
}
inline std::string unescapeValue(const std::string &s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '\\' && i + 1 < s.size()) {
      o += s[i + 1] == 'n' ? '\n' : s[i + 1];
      i++;
    } else o += s[i];
  }
  return o;
}

inline std::string serialise(const Record &r) {
  std::string t = "# SpatialHub: a game Smoke saw die (crash_report.h)\n";
  auto kv = [&](const char *k, const std::string &v) { t += std::string(k) + "=" + escapeValue(v) + "\n"; };
  kv("id", r.id), kv("state", r.state), kv("when", std::to_string(r.when)), kv("appid", r.appid), kv("game", r.game), kv("kind", r.kind);
  kv("confidence", std::to_string(r.confidence)), kv("cause", r.cause), kv("suspect", r.suspect), kv("suspect_what", r.suspectWhat);
  kv("action", r.action), kv("version", r.version);
  return t;
}
inline Record deserialise(const std::string &text) {
  Record r;
  for (const std::string &l : reportcapture::lines(text)) {
    if (l.empty() || l[0] == '#') continue;
    const size_t eq = l.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = l.substr(0, eq), v = unescapeValue(l.substr(eq + 1));
    if (k == "id") r.id = v;
    else if (k == "state") r.state = v;
    else if (k == "when") r.when = std::atol(v.c_str());
    else if (k == "appid") r.appid = v;
    else if (k == "game") r.game = v;
    else if (k == "kind") r.kind = v;
    else if (k == "confidence") r.confidence = std::atoi(v.c_str());
    else if (k == "cause") r.cause = v;
    else if (k == "suspect") r.suspect = v;
    else if (k == "suspect_what") r.suspectWhat = v;
    else if (k == "action") r.action = v;
    else if (k == "version") r.version = v;
  }
  return r;
}

/* a section of the session log («===== name =====») */
inline std::string sectionOf(const std::string &file, const std::string &name) {
  const std::string head = "===== " + name + " =====\n";
  const size_t a = file.find(head);
  if (a == std::string::npos) return {};
  const size_t from = a + head.size();
  size_t b = file.find("\n===== ", from);
  std::string s = file.substr(from, b == std::string::npos ? std::string::npos : b + 1 - from);
  while (!s.empty() && s.back() == '\n') s.pop_back();
  return s + "\n";
}

/* the draft, from the record and its session log (only after the user's yes) */
inline Draft draftOf(const Record &r, const std::string &sessionLog) {
  Draft d;
  const std::string game = r.game.empty() ? std::string("A game") : r.game;
  d.title = "[Smoke] " + game + (r.appid.empty() ? "" : " (app " + r.appid + ")") + ": " + r.cause;
  d.happened = game + (r.appid.empty() ? "" : " (app " + r.appid + ")") + " died: " + r.cause + ".";
  d.suspect = r.suspectWhat.empty() ? std::string("Smoke's suspect: no single feature stands out.") : "Smoke's suspect: " + r.suspectWhat + ".";
  d.expected = "The game keeps running with SpatialHub's features on.";
  d.stepsText = sectionOf(sessionLog, "steps");
  if (!d.stepsText.empty() && d.stepsText.back() == '\n') d.stepsText.pop_back();
  d.details = "### Environment\n" + sectionOf(sessionLog, "environment") + "\n### Evidence\n" + sectionOf(sessionLog, "evidence");
  const std::string window = sectionOf(sessionLog, "log around the end");
  if (!strTrim(window).empty())
    d.details += "\n<details><summary>Log around the end (anonymised)</summary>\n\n```\n" + window + "```\n</details>\n";
  return d;
}

/* ================================================================ what reads the computer */

inline std::string crashDir() { return rutaEstadoOdyssey("crashes"); }
inline std::string recordPath(const std::string &id) { return crashDir() + "/" + id + ".crash"; }
inline std::string sessionLogPath(const std::string &id) { return crashDir() + "/" + id + "-session.log"; }
inline std::string draftPath(const std::string &id) { return crashDir() + "/" + id + "-report.md"; }

inline bool validId(const std::string &id) {
  if (id.empty() || id.size() > 96) return false;
  for (char c : id)
    if (!reportcapture::isAlnum(c) && c != '-' && c != '_' && c != '.') return false;
  return id.find("..") == std::string::npos;
}

inline bool writeFile(const std::string &path, const std::string &text) {
  const std::string tmp = path + ".tmp";
  FILE *f = std::fopen(tmp.c_str(), "we");
  if (!f) return false;
  const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
  if (std::fclose(f) != 0 || !ok) return false;
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}

inline bool saveRecord(const Record &r) {
  if (!validId(r.id)) return false;
  std::error_code ec;
  std::filesystem::create_directories(crashDir(), ec);
  return writeFile(recordPath(r.id), serialise(r));
}
inline bool loadRecord(const std::string &id, Record *r) {
  if (!validId(id)) return false;
  std::string t;
  if (!readSmallFile(recordPath(id), t)) return false;
  *r = deserialise(t);
  return !r->id.empty();
}
inline bool setState(const std::string &id, const std::string &state) {
  Record r;
  if (!loadRecord(id, &r)) return false;
  r.state = state;
  return saveRecord(r);
}

/* newest first */
inline std::vector<Record> records() {
  std::vector<Record> v;
  std::error_code ec;
  for (const auto &e : std::filesystem::directory_iterator(crashDir(), ec)) {
    if (e.path().extension() != ".crash") continue;
    Record r;
    if (loadRecord(e.path().stem().string(), &r)) v.push_back(r);
  }
  std::sort(v.begin(), v.end(), [](const Record &a, const Record &b) { return a.when > b.when; });
  return v;
}

// Automatic reports share the panel's five-record, seven-day retention.
inline void prune(size_t keep = 5) {
  std::error_code ec;
  if (std::filesystem::is_symlink(crashDir(), ec)) return;
  const std::vector<Record> all = records();
  const auto cutoff = std::filesystem::file_time_type::clock::now() - std::chrono::hours(24 * 7);
  for (size_t i = 0; i < all.size(); i++) {
    if (!validId(all[i].id)) continue;
    const auto stamp = std::filesystem::last_write_time(recordPath(all[i].id), ec);
    if (ec || (i < keep && stamp >= cutoff)) continue;
    std::remove(recordPath(all[i].id).c_str());
    std::remove(sessionLogPath(all[i].id).c_str());
    std::remove(draftPath(all[i].id).c_str());
  }
}

/* the one the panel shows: the newest not dismissed, of the last day */
inline bool pending(Record *out) {
  const long now = (long)std::time(nullptr);
  for (const Record &r : records())
    if (r.state != "dismissed" && r.state != "filed" && now - r.when < 24 * 3600) {
      *out = r;
      return true;
    }
  return false;
}

/* the environment, in English */
inline std::string environment(const std::string &appid, const std::string &game, double ranSeconds) {
  std::string t;
#ifdef ODYSSEYVK_VERSION
  t += std::string("- SpatialHub ") + ODYSSEYVK_VERSION + "\n";
#endif
  std::string os, name = "?";
  if (readSmallFile("/etc/os-release", os))
    if (const size_t i = os.find("PRETTY_NAME=\""); i != std::string::npos) name = os.substr(i + 13, os.find('"', i + 13) - i - 13);
  struct utsname un{};
  ::uname(&un);
  const char *desk = std::getenv("XDG_CURRENT_DESKTOP"), *ses = std::getenv("XDG_SESSION_TYPE");
  t += "- System: " + name + " · kernel " + un.release + " · " + (desk ? desk : "?") + " · " + (ses ? ses : "?") + "\n";
  std::string g;
  for (const monitor::Tarjeta &ta : monitor::leer().tarjetas) g += (g.empty() ? "" : " · ") + ta.nombre;
  std::string nv;
  if (readSmallFile("/proc/driver/nvidia/version", nv))
    if (size_t i = nv.find("x86_64"); i != std::string::npos)
      if ((i = nv.find_first_of("0123456789", i + 6)) != std::string::npos) g += " · NVIDIA driver " + nv.substr(i, nv.find_first_not_of("0123456789.", i) - i);
  t += "- Cards: " + (g.empty() ? std::string("?") : g) + "\n";
  t += "- Game: " + (game.empty() ? std::string("?") : game) + (appid.empty() ? "" : " (app " + appid + ")") + ", ran " + clock(ranSeconds) + "\n";
  const std::string pv = reportcapture::pluginVersions();
  if (!pv.empty()) t += "- Plugins: " + pv + "\n";
  return t;
}

/* the kernel's GPU lines now (to compare the end of a run with its start) */
inline std::string kernelGpuNow() { return reportcapture::kernelGpuLines(reportcapture::kernelLog(), 200); }
/* the lines of `after` that were not in `before` */
inline std::string newLines(const std::string &before, const std::string &after) {
  std::set<std::string> seen;
  for (const std::string &l : reportcapture::lines(before)) seen.insert(l);
  std::string t;
  for (const std::string &l : reportcapture::lines(after))
    if (!l.empty() && !seen.count(l)) t += l + "\n";
  return t;
}

/* the core dumps of the run whose PID is one of the game's (the layer's pids in the timeline) */
inline std::string coredumpsOf(double since, const std::set<long> &pids) {
  if (pids.empty()) return {};
  const std::string out = reportcapture::run("coredumpctl list --no-pager -q --no-legend --since @" + std::to_string((long)since), 4);
  std::string t;
  for (const std::string &l : reportcapture::lines(out)) {
    /* «Sun 2026-12-07 12:43:55 CET 12345 1000 1000 SIGSEGV present /path/exe 1.2M» */
    /* from the PID on: the date, time and time zone stay out (the zone says roughly where the user lives) */
    std::vector<std::string> w = splitWords(l, ' ');
    for (size_t k = 0; k < w.size(); k++)
      if (std::all_of(w[k].begin(), w[k].end(), [](char c) { return reportcapture::isDigit(c); }) && pids.count(std::atol(w[k].c_str()))) {
        std::string kept = "pid";
        for (size_t j = k; j < w.size(); j++) kept += " " + w[j];
        t += kept + "\n";
        break;
      }
  }
  return t;
}


/* ---- `spatialhub game`'s side ---- */
struct Run {
  std::string appid, game, session;
  double launchedAt = 0.0;
  std::string kernelAtLaunch;   /* kernelGpuNow() when the game started */
};

/* the end of a run: classified, and when it died abnormally the record and the anonymised session log are stored. Returns the
   record's id, or "" (a normal end). `why` gets one English line for the wrapper's own log either way */
inline std::string onGameEnd(const Run &run, const Exit &x, std::string *why = nullptr) {
  Facts f;
  f.appid = run.appid, f.game = run.game, f.exit = x, f.launchedAt = run.launchedAt, f.endedAt = crashline::wallNow();
  const std::string tl = crashline::timelinePath(run.session);
  f.timeline = run.session.empty() ? std::vector<crashline::Event>() : crashline::read(tl);
  std::set<long> pids;
  long lastPid = 0;
  for (const crashline::Event &e : f.timeline)
    if (e.kind == "device") pids.insert(e.pid), lastPid = e.pid;
  /* the cheap facts first; the kernel and the core dumps only when the end was not a clean one */
  Verdict v = classify(f);
  const bool clean = x.code == 0 && !endingSignal(x) && v.kind == Kind::None;
  if (!clean) {
    f.kernelGpu = newLines(run.kernelAtLaunch, kernelGpuNow());
    f.coredumps = coredumpsOf(run.launchedAt, pids);
    v = classify(f);
  }
  if (why) *why = v.kind == Kind::None ? std::string("ended normally") : std::string(kindKey(v.kind)) + ": " + v.cause;
  if (v.kind == Kind::None || v.confidence < 2) return {};
  char when[32];
  const time_t now = (time_t)f.endedAt;
  std::strftime(when, sizeof when, "%Y%m%d-%H%M%S", std::localtime(&now));
  Record r;
  r.id = (run.appid.empty() ? std::string("game") : run.appid) + "-" + when;
  if (!validId(r.id)) r.id = std::string("game-") + when;
  r.when = (long)now, r.appid = run.appid, r.game = run.game, r.kind = kindKey(v.kind), r.confidence = v.confidence;
  r.cause = v.cause, r.suspect = v.suspect, r.suspectWhat = v.suspectWhat, r.action = v.action;
#ifdef ODYSSEYVK_VERSION
  r.version = ODYSSEYVK_VERSION;
#endif
  /* the session log: what the report is written from, and the file the user attaches */
  const reportcapture::Redactor red = reportcapture::Redactor::here();
  std::vector<reportcapture::Section> s;
  std::string summary = "cause: " + v.cause + "\nkind: " + kindKey(v.kind) + " (confidence " + std::to_string(v.confidence) + " of 3)\n";
  if (!v.suspectWhat.empty()) summary += "suspect: " + v.suspectWhat + "\n";
  s.push_back({"summary", summary, 4 * 1024});
  s.push_back({"steps", steps(f, v), 8 * 1024});
  s.push_back({"environment", environment(run.appid, run.game, x.seconds), 4 * 1024});
  std::string ev = v.evidence;
  auto joined = [](const std::vector<std::string> &w) {
    std::string t;
    for (const std::string &x : w) t += (t.empty() ? "" : ", ") + x;
    return t;
  };
  ev += "- SpatialHub features active: " + (v.active.empty() ? std::string("none seen") : joined(v.active)) + "\n";
  if (!v.others.empty()) {
    const bool neural = std::find(v.others.begin(), v.others.end(), "neural-plugin") != v.others.end();
    ev += "- other layers and tools present: " + joined(v.others) + (neural ? " (Smoke never switches the neural plugin off)" : "") + "\n";
  }
  for (const fguard::Record &g : fguard::readStore(fguard::storePath()))
    if (g.app == run.appid) ev += "- Smoke's memory for this game: " + g.feature + " " + g.level + " (" + g.why + ")\n";
  s.push_back({"evidence", ev, 6 * 1024});
  std::string window;
  const std::string layerLog = lastPid > 0 ? reportcapture::capaDir() + "/capa-" + std::to_string(lastPid) + ".log" : std::string();
  if (!layerLog.empty()) window += reportcapture::tail(reportcapture::readTail(layerLog, 64 * 1024), 40, 300);
  if (!strTrim(f.kernelGpu).empty()) window += "-- kernel --\n" + reportcapture::tail(f.kernelGpu, 12, 300);
  if (!strTrim(f.coredumps).empty()) window += "-- core dumps --\n" + f.coredumps;
  s.push_back({"log around the end", window, 16 * 1024});
  std::string raw;
  readSmallFile(tl, raw);
  s.push_back({"timeline", raw, 32 * 1024});
  for (const long p : pids) {
    const std::string lp = reportcapture::capaDir() + "/capa-" + std::to_string(p) + ".log";
    s.push_back({"layer log (game process " + std::to_string(p) + ")", reportcapture::readTail(lp, 96 * 1024), 96 * 1024});
  }
  s.push_back({"kernel GPU lines during the run", f.kernelGpu, 12 * 1024});
  if (!strTrim(f.coredumps).empty()) s.push_back({"core dumps", f.coredumps, 4 * 1024});
  {
    std::string reg;
    runCapture(service::logCommand(1500).c_str(), reg);
    std::string t;
    for (const std::string &l : informe::filtrarRegistro(reg, 60)) t += l + "\n";
    s.push_back({"service log (what tells something)", t, 12 * 1024});
  }
  const std::string text = anonymise(reportcapture::render(s, red), red);
  std::error_code ec;
  std::filesystem::create_directories(crashDir(), ec);
  r.game = anonymise(r.game, red), r.cause = anonymise(r.cause, red), r.suspectWhat = anonymise(r.suspectWhat, red);
  if (!writeFile(sessionLogPath(r.id), text) || !saveRecord(r)) return {};
  prune();
  return r.id;
}

/* the panel's side: a change made while games run goes into each running game's timeline */
inline void notePanelChange(const std::string &id, int sub) {
  if (panelNavigation(id)) return;
  DIR *d = ::opendir(crashline::dir().c_str());
  if (!d) return;
  while (const dirent *e = ::readdir(d)) {
    const std::string n = e->d_name;
    if (n.rfind("timeline-", 0) != 0 || n.size() < 14 || n.compare(n.size() - 4, 4, ".log") != 0) continue;
    const std::string session = n.substr(9, n.size() - 13);
    const long wrapper = std::atol(session.c_str());
    if (wrapper <= 1 || ::kill((pid_t)wrapper, 0) != 0) continue;
    crashline::note(session, "panel", id + (sub >= 0 ? " choice " + std::to_string(sub) : std::string()));
  }
  ::closedir(d);
}

}  // namespace crashreport

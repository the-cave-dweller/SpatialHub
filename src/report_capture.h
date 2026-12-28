/* report_capture.h — (3.0.14) the game capture of a bug report: what a frozen or broken game looked like when it was reported.

   Rodolfo: «analiza si la info que se manda aún es suficiente para prevenir temas como el de Cyberpunk que tuvimos o si recomiendas
   más». The report (informe.h) carries the version, the system, the cards and the important lines of the service's log: none of
   what the real cases of December 2026 needed.
     - Cyberpunk froze: it was MAKO waiting on a fence inside vkCreateSwapchainKHR, and our neural plugin was blamed at first. It took
       the game's threads (where each one waits), the plugin's status file, the layer's log, MAKO's version, the kernel's NVRM Xid
       lines and nvidia-smi.
     - NINJA GAIDEN 2: its launch environment (ENABLE_GAMESCOPE_WSI, the DXVK/VKD3D card filters), which card it picked (the layer's
       log), amdgpu's ring timeouts in the kernel log and the game's crash files.
     - Cyberpunk opened two or three times: how many copies of the game and its launcher were running, and Steam's console log.
     - A plugin that did not update: the plugins' update state and who held them.
   This file gathers exactly that, when the user asks for it (the report's page, or `spatialhub report capture`), into one text file
   the user reads and attaches to the GitHub issue by hand. Nothing is sent by itself.

   The threads, three ways, the first that works:
     1. `eu-stack` (elfutils), read only and with a short timeout: real stacks. It needs to attach to the game, which Yama
        (kernel.yama.ptrace_scope = 1, the default on Arch, CachyOS and Ubuntu) only allows to the game's ancestors.
     2. `spatialhub game`, the launch wrapper, IS an ancestor of the game: asked through a request file in the runtime folder, it
        answers with each thread's system call, its arguments and the code address (module + offset) from /proc/PID/task/TID/syscall,
        which does not stop the game. A thread inside ioctl() on /dev/nvidiactl is a thread waiting on the driver (a fence).
     3. Anyone: each thread's name, state and the kernel function it sleeps in (wchan).
   MEASURED on 7 Dec 2026 (ptrace_scope = 1): eu-stack on another process of the same user, «Operación no permitida»;
   /proc/PID/syscall of a child readable, of plasmashell refused.

   Privacy: everything goes through Redactor before it is written: the home folder becomes «~», the user's and the computer's names
   go, and so do Steam IDs, e-mail addresses, anything named token, key, secret, password, auth, cookie or session, known token
   shapes (GitHub, GitLab, Slack, AWS, «Bearer …») and browser window titles. The environment is an allow list: only the variables
   that change how a game renders or launches, and their values are cut. The page lists every section with its size first.
   Size: each section has a budget and the whole file stays under 256 KB.
   The parts that do not read the computer are tested in tools/test_report_capture.cpp. */
#pragma once

#include "../capa/feature_guard.h"   /* (3.0.24) what Smoke switched off */
#include "informe.h"
#include "util.h"

#include <dirent.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace reportcapture {

inline constexpr size_t kTotalBudget = 256 * 1024;

/* ---------------------------------------------------------------- what does not read the computer */

inline bool isAlnum(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }
inline bool isDigit(char c) { return c >= '0' && c <= '9'; }
inline char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c; }
inline bool tokenChar(char c) { return isAlnum(c) || c == '_' || c == '-' || c == '.' || c == '/' || c == '+' || c == '='; }

inline std::vector<std::string> lines(const std::string &text) {
  std::vector<std::string> v;
  size_t i = 0;
  while (i < text.size()) {
    const size_t f = std::min(text.find('\n', i), text.size());
    v.push_back(text.substr(i, f - i));
    i = f + 1;
  }
  return v;
}

/* cut to `max` bytes without splitting a UTF-8 letter */
inline std::string cut(const std::string &s, size_t max) {
  if (s.size() <= max) return s;
  size_t c = max;
  while (c > 0 && ((unsigned char)s[c] & 0xC0) == 0x80) c--;
  return s.substr(0, c) + "…";
}

/* the last `n` lines, each cut to `width` */
inline std::string tail(const std::string &text, size_t n, size_t width = 300) {
  std::vector<std::string> v = lines(text);
  while (!v.empty() && v.back().empty()) v.pop_back();
  const size_t from = v.size() > n ? v.size() - n : 0;
  std::string out;
  for (size_t k = from; k < v.size(); k++) out += cut(v[k], width) + "\n";
  return out;
}

/* Everything that leaves the computer goes through here */
struct Redactor {
  std::string home, user, host;

  /* names whose value is a secret: «token=…», «"api_key": "…"», «Authorization: …» */
  static bool secretName(const std::string &lowerName) {
    static const char *kWords[] = {"token", "secret", "password", "passwd", "apikey", "api_key", "auth", "cookie", "session_id", "sessionid",
                                   "credential", "access_key", "private_key"};
    for (const char *w : kWords)
      if (lowerName.find(w) != std::string::npos) return true;
    return false;
  }

  /* «name = value» pairs with a secret name: the value goes */
  static std::string secretValues(std::string s) {
    for (size_t i = 0; i < s.size(); i++) {
      if (s[i] != '=' && s[i] != ':') continue;
      size_t a = i;
      while (a > 0 && (s[a - 1] == ' ' || s[a - 1] == '"' || s[a - 1] == '\'')) a--;
      size_t b = a;
      while (b > 0 && (isAlnum(s[b - 1]) || s[b - 1] == '_' || s[b - 1] == '-')) b--;
      if (b == a) continue;
      std::string name;
      for (size_t k = b; k < a; k++) name += lower(s[k]);
      if (!secretName(name)) continue;
      size_t v = i + 1;
      while (v < s.size() && (s[v] == ' ' || s[v] == '"' || s[v] == '\'')) v++;
      if (s.compare(v, 7, "Bearer ") == 0 || s.compare(v, 6, "Basic ") == 0) v = s.find(' ', v) + 1;
      size_t e = v;
      while (e < s.size() && s[e] != ' ' && s[e] != '"' && s[e] != '\'' && s[e] != '&' && s[e] != ';' && s[e] != ',' && s[e] != '\n' &&
             s[e] != '\0')
        e++;
      if (e == v) continue;
      s.replace(v, e - v, "(removed)");
      i = v + 8;
    }
    return s;
  }

  /* tokens recognisable by their shape, wherever they are */
  static std::string tokenShapes(std::string s) {
    static const char *kPrefixes[] = {"ghp_", "gho_", "ghu_", "ghs_", "ghr_", "github_pat_", "glpat-", "xoxb-", "xoxp-", "xoxa-", "xoxs-",
                                      "sk-", "AKIA", "Bearer "};
    for (const char *p : kPrefixes) {
      const size_t pl = std::strlen(p);
      for (size_t i = s.find(p); i != std::string::npos; i = s.find(p, i + 1)) {
        if (i > 0 && (isAlnum(s[i - 1]) || s[i - 1] == '_' || s[i - 1] == '-')) continue;
        size_t e = i + pl;
        while (e < s.size() && (isAlnum(s[e]) || s[e] == '_' || s[e] == '-' || s[e] == '.')) e++;
        if (e - (i + pl) < 16) continue;
        s.replace(i, e - i, "(token removed)");
      }
    }
    return s;
  }

  /* SteamID64 (7656119 and ten more digits), «[U:1:12345]» and «steamid 12345» */
  static std::string steamIds(std::string s) {
    for (size_t i = s.find("7656119"); i != std::string::npos; i = s.find("7656119", i + 1)) {
      size_t e = i;
      while (e < s.size() && isDigit(s[e])) e++;
      if (e - i == 17 && (i == 0 || !isDigit(s[i - 1]))) s.replace(i, 17, "(steam id)");
    }
    for (size_t i = s.find("[U:1:"); i != std::string::npos; i = s.find("[U:1:", i + 1)) {
      const size_t e = s.find(']', i);
      if (e != std::string::npos) s.replace(i, e - i + 1, "(steam id)");
    }
    std::string low;
    for (char c : s) low += lower(c);
    for (size_t i = low.find("steamid"); i != std::string::npos; i = low.find("steamid", i + 1)) {
      size_t v = i + 7;
      while (v < s.size() && (s[v] == ' ' || s[v] == '=' || s[v] == ':' || s[v] == '"')) v++;
      size_t e = v;
      while (e < s.size() && isDigit(s[e])) e++;
      if (e - v >= 3) {
        s.replace(v, e - v, "(steam id)"), low.replace(v, e - v, "(steam id)");
      }
    }
    return s;
  }

  static std::string emails(std::string s) {
    for (size_t at = s.find('@'); at != std::string::npos; at = s.find('@', at + 1)) {
      size_t a = at, b = at + 1;
      while (a > 0 && (isAlnum(s[a - 1]) || s[a - 1] == '.' || s[a - 1] == '_' || s[a - 1] == '%' || s[a - 1] == '+' || s[a - 1] == '-')) a--;
      size_t dot = std::string::npos;
      while (b < s.size() && (isAlnum(s[b]) || s[b] == '.' || s[b] == '-')) {
        if (s[b] == '.') dot = b;
        b++;
      }
      if (a == at || dot == std::string::npos || dot + 2 >= b) continue;
      s.replace(a, b - a, "(email removed)");
      at = a + 14;
    }
    return s;
  }

  /* a browser window's title (what was being watched or read): from the last separator before the browser's name */
  static std::string browserTitles(std::string s) {
    static const char *kBrowsers[] = {"Zen Browser", "Mozilla Firefox", "Firefox", "Google Chrome", "Chromium", "Brave", "Vivaldi", "Opera",
                                      "Microsoft Edge", "LibreWolf", "Floorp", "Waterfox", "Falkon", "Konqueror", "Epiphany"};
    for (const char *b : kBrowsers) {
      for (size_t i = s.find(b); i != std::string::npos; i = s.find(b, i + 1)) {
        /* «… — Zen Browser» or «… - Google Chrome»: the dash just before the name */
        size_t d = i;
        while (d > 0 && s[d - 1] == ' ') d--;
        bool dash = false;
        if (d >= 3 && s.compare(d - 3, 3, "\xE2\x80\x94") == 0) dash = true, d -= 3;        /* — */
        else if (d >= 3 && s.compare(d - 3, 3, "\xE2\x80\x93") == 0) dash = true, d -= 3;   /* – */
        else if (d >= 1 && s[d - 1] == '-') dash = true, d -= 1;
        if (!dash) continue;
        size_t start = d;
        while (start > 0 && s[start - 1] != '"' && s[start - 1] != '\'' && s[start - 1] != '|' && s[start - 1] != '=' && s[start - 1] != '[' &&
               s[start - 1] != '\n' && !(start >= 2 && s[start - 1] == ' ' && s[start - 2] == ':'))
          start--;
        while (start < d && s[start] == ' ') start++;
        if (d <= start || s.compare(start, d - start, "(title removed) ") == 0 || s.compare(start, d - start, "(title removed)") == 0) continue;
        s.replace(start, d - start, "(title removed) ");
        i = s.find(b, start);   /* past this browser's name: the loop's next search starts after it */
      }
    }
    return s;
  }

  std::string apply(std::string s) const {
    s = informe::limpiar(s, home, user, host);
    s = steamIds(s);
    s = secretValues(s);
    s = tokenShapes(s);
    s = emails(s);
    s = browserTitles(s);
    return s;
  }

  static Redactor here() {
    Redactor r;
    if (const char *h = std::getenv("HOME")) r.home = h;
    if (const char *u = std::getenv("USER")) r.user = u;
    char equipo[256] = "";
    ::gethostname(equipo, sizeof equipo - 1);
    r.host = equipo;
    return r;
  }
};

/* ---- the launch environment: an allow list ---- */

inline bool allowedVariable(const std::string &name) {
  static const char *kPrefixes[] = {"DXVK_", "VKD3D", "PROTON_", "WINE", "VK_", "MESA_", "RADV_", "AMD_", "__NV_", "__GL_", "__VK_", "NV_",
                                    "ODYSSEYVK", "SPATIALHUB", "NEURAL_FORGE", "LSFG", "MAKO", "ENABLE_", "DISABLE_", "GAMESCOPE", "SDL_",
                                    "PRESSURE_VESSEL_", "MANGOHUD", "VKBASALT", "DRI_PRIME", "DXIL_", "STEAM_COMPAT_APP_ID", "SteamAppId",
                                    "SteamGameId", "STEAM_COMPAT_TOOL_PATHS", "STEAM_RUNTIME", "LD_PRELOAD", "XDG_SESSION_TYPE",
                                    "XDG_CURRENT_DESKTOP", "WAYLAND_DISPLAY", "DISPLAY", "PULSE_LATENCY_MSEC", "DXGI_"};
  for (const char *p : kPrefixes)
    if (name.rfind(p, 0) == 0) return true;
  return false;
}

/* /proc/PID/environ (NUL separated) -> the allowed «NAME=value» lines, sorted, and how many were left out */
inline std::string filterEnvironment(const std::string &environ, const Redactor &r, int *omitted = nullptr) {
  std::vector<std::string> kept;
  int out = 0;
  for (size_t a = 0; a < environ.size();) {
    const size_t b = std::min(environ.find('\0', a), environ.size());
    const std::string entry = environ.substr(a, b - a);
    a = b + 1;
    const size_t eq = entry.find('=');
    if (entry.empty() || eq == std::string::npos) continue;
    const std::string name = entry.substr(0, eq);
    std::string lowName;
    for (char c : name) lowName += lower(c);
    if (!allowedVariable(name)) {
      out++;
      continue;
    }
    std::string value = Redactor::secretName(lowName) ? std::string("(removed)") : r.apply(entry.substr(eq + 1));
    kept.push_back(name + "=" + cut(value, 300));
  }
  std::sort(kept.begin(), kept.end());
  std::string t;
  for (const std::string &k : kept) t += k + "\n";
  if (omitted) *omitted = out;
  return t;
}

/* ---- threads ---- */

/* eu-stack's text grouped: the threads with the same frames go together («3 threads: 101, 102, 103»), addresses dropped, at most
   `maxFrames` frames each */
inline std::string groupStacks(const std::string &euStack, size_t maxFrames = 24) {
  std::vector<std::pair<std::string, std::vector<std::string>>> groups;   /* frames -> tids */
  std::map<std::string, size_t> where;
  std::string tid, frames;
  size_t count = 0;
  auto flush = [&] {
    if (tid.empty()) return;
    if (frames.empty()) frames = "  (no frames)\n";
    auto it = where.find(frames);
    if (it == where.end()) where[frames] = groups.size(), groups.push_back({frames, {tid}});
    else groups[it->second].second.push_back(tid);
    tid.clear(), frames.clear(), count = 0;
  };
  for (const std::string &l : lines(euStack)) {
    if (l.rfind("TID ", 0) == 0) {
      flush();
      tid = l.substr(4, l.find(':') == std::string::npos ? std::string::npos : l.find(':') - 4);
      continue;
    }
    if (tid.empty() || l.empty()) continue;
    if (l[0] == '#') {
      if (++count > maxFrames) continue;
      /* «#3  0x00007f2a1c8e2f2d __poll - /usr/lib/libc.so.6»: the address goes */
      size_t p = l.find("0x");
      std::string rest = l;
      if (p != std::string::npos) {
        size_t e = p + 2;
        while (e < l.size() && std::isxdigit((unsigned char)l[e])) e++;
        rest = l.substr(e);
      }
      while (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
      frames += "  " + std::string(count < 10 ? " " : "") + std::to_string(count - 1) + " " + (rest.empty() ? "??" : rest) + "\n";
    } else if (l.find("shown max number of frames") != std::string::npos) {
      continue;
    } else if (l.find("eu-stack:") != std::string::npos) {
      frames += "  " + l + "\n";
    } else if (l.rfind("    ", 0) == 0 && !frames.empty()) {   /* the module, on its own line */
      std::string m = l;
      while (!m.empty() && m[0] == ' ') m.erase(0, 1);
      frames.insert(frames.size() - 1, " " + m);
    }
  }
  flush();
  std::stable_sort(groups.begin(), groups.end(), [](const auto &a, const auto &b) { return a.second.size() > b.second.size(); });
  std::string out;
  for (const auto &g : groups) {
    std::string ids;
    for (size_t k = 0; k < g.second.size() && k < 8; k++) ids += (k ? ", " : "") + g.second[k];
    if (g.second.size() > 8) ids += ", …";
    out += std::to_string(g.second.size()) + (g.second.size() == 1 ? " thread: " : " threads: ") + ids + "\n" + g.first;
  }
  return out;
}

struct ThreadInfo {
  long tid = 0;
  std::string name, state, wchan, syscall;   /* syscall: decoded, only from the wrapper */
};

/* the x86-64 system calls a waiting thread is usually in */
inline std::string syscallName(long nr) {
  switch (nr) {
    case 0: return "read";
    case 1: return "write";
    case 7: return "poll";
    case 16: return "ioctl";
    case 23: return "select";
    case 35: return "nanosleep";
    case 45: return "recvfrom";
    case 47: return "recvmsg";
    case 61: return "wait4";
    case 202: return "futex";
    case 230: return "clock_nanosleep";
    case 232: return "epoll_wait";
    case 270: return "pselect6";
    case 271: return "ppoll";
    case 281: return "epoll_pwait";
    case 441: return "epoll_pwait2";
    case 449: return "futex_waitv";
    default: return "syscall " + std::to_string(nr);
  }
}

/* one line of /proc/PID/task/TID/syscall («16 0x2a 0xc0384657 … 0x7ffd… 0x7f12…»: number, six arguments, stack and code address),
   with `fdTarget` saying what a file descriptor is and `module` where an address falls */
template <class FdTarget, class Module>
inline std::string decodeSyscall(const std::string &line, FdTarget fdTarget, Module module) {
  const std::string t = strTrim(line);
  if (t.empty()) return {};
  if (t == "running") return "running";
  std::vector<std::string> f;
  for (size_t a = 0; a < t.size();) {
    const size_t b = std::min(t.find(' ', a), t.size());
    if (b > a) f.push_back(t.substr(a, b - a));
    a = b + 1;
  }
  if (f.empty()) return {};
  const long nr = std::strtol(f[0].c_str(), nullptr, 10);
  if (nr < 0) return "in user code" + (f.size() >= 3 ? " at " + module(std::strtoull(f[2].c_str(), nullptr, 16)) : std::string());
  std::string d = syscallName(nr);
  const auto arg = [&](size_t k) { return k + 1 < f.size() ? std::strtoull(f[k + 1].c_str(), nullptr, 16) : 0ull; };
  if (nr == 16) {   /* ioctl(fd, request) */
    char req[24];
    std::snprintf(req, sizeof req, "0x%llx", arg(1));
    d += "(fd " + std::to_string(arg(0)) + " " + fdTarget((int)arg(0)) + ", " + req + ")";
  } else if (nr == 0 || nr == 1 || nr == 45 || nr == 47) {
    d += "(fd " + std::to_string(arg(0)) + " " + fdTarget((int)arg(0)) + ")";
  } else if (nr == 202) {
    d += (arg(1) & 0x7f) == 0 || (arg(1) & 0x7f) == 9 ? "(wait)" : "(op " + std::to_string(arg(1) & 0x7f) + ")";
  }
  if (f.size() >= 9) d += " from " + module(std::strtoull(f[8].c_str(), nullptr, 16));
  return d;
}

/* the threads grouped by what they are doing: «12 × S futex(wait) from ntdll.so+0x1234 · wchan futex_wait_queue (names…)» */
inline std::string groupThreads(const std::vector<ThreadInfo> &threads) {
  std::vector<std::pair<std::string, std::vector<const ThreadInfo *>>> groups;
  std::map<std::string, size_t> where;
  for (const ThreadInfo &t : threads) {
    const std::string key = t.state + " · " + (t.syscall.empty() ? std::string() : t.syscall + " · ") + "wchan " + (t.wchan.empty() || t.wchan == "0" ? "-" : t.wchan);
    auto it = where.find(key);
    if (it == where.end()) where[key] = groups.size(), groups.push_back({key, {&t}});
    else groups[it->second].second.push_back(&t);
  }
  std::stable_sort(groups.begin(), groups.end(), [](const auto &a, const auto &b) { return a.second.size() > b.second.size(); });
  std::string out;
  for (const auto &g : groups) {
    std::map<std::string, int> names;
    for (const ThreadInfo *t : g.second) names[t->name]++;
    std::string n;
    int shown = 0;
    for (const auto &[name, k] : names) {
      if (shown++ == 6) {
        n += ", …";
        break;
      }
      n += (n.empty() ? "" : ", ") + name + (k > 1 ? " ×" + std::to_string(k) : "");
    }
    out += std::to_string(g.second.size()) + " × " + g.first + "  (" + n + ")\n";
  }
  return out;
}

/* ---- the kernel's GPU lines ---- */

inline bool kernelGpuLine(const std::string &l) {
  static const char *kAlways[] = {"NVRM", "Xid", "NV_ERR_", "amdgpu", "GPU reset", "gpu reset", "GPU hang", "gpu hang", "ring gfx", "ring sdma",
                                  "nouveau", "i915", "xe ", "drm:"};
  if (l.find("[UFW") != std::string::npos) return false;
  for (const char *k : kAlways)
    if (l.find(k) != std::string::npos) {
      /* amdgpu and drm say many harmless things at boot: only the failures */
      if (std::strcmp(k, "amdgpu") == 0 || std::strcmp(k, "drm:") == 0 || std::strcmp(k, "i915") == 0 || std::strcmp(k, "xe ") == 0 ||
          std::strcmp(k, "nouveau") == 0) {
        static const char *kBad[] = {"timeout", "timed out", "reset", "hang", "fault", "error", "Error", "failed", "lockup", "GPU recovery",
                                     "VM_L2", "page fault"};
        bool bad = false;
        for (const char *b : kBad) bad = bad || l.find(b) != std::string::npos;
        if (!bad) continue;
      }
      return true;
    }
  return false;
}

inline std::string kernelGpuLines(const std::string &log, size_t max = 60) {
  std::string t;
  for (const std::string &l : lines(log))
    if (kernelGpuLine(l)) t += l + "\n";
  return tail(t, max);
}

/* «Xid 13 ×2 · Xid 154 · NV_ERR_RESET_REQUIRED · amdgpu ring timeout»: one line for the issue's text */
inline std::string kernelGpuSummary(const std::string &gpuLines) {
  std::map<std::string, int> seen;
  std::vector<std::string> order;
  auto add = [&](const std::string &k) {
    if (!seen[k]++) order.push_back(k);
  };
  for (const std::string &l : lines(gpuLines)) {
    if (const size_t x = l.find("Xid"); x != std::string::npos) {
      /* «NVRM: Xid (PCI:0000:01:00): 13, pid=…»: the number after the closing parenthesis and the colon */
      size_t p = l.find("): ", x);
      p = p == std::string::npos ? l.find_first_of("0123456789", x) : p + 3;
      size_t e = p;
      while (e < l.size() && isDigit(l[e])) e++;
      if (e > p) add("Xid " + l.substr(p, e - p));
    }
    if (const size_t n = l.find("NV_ERR_"); n != std::string::npos) {
      size_t e = n;
      while (e < l.size() && (isAlnum(l[e]) || l[e] == '_')) e++;
      add(l.substr(n, e - n));
    }
    if (l.find("amdgpu") != std::string::npos && (l.find("timeout") != std::string::npos || l.find("timed out") != std::string::npos))
      add("amdgpu ring timeout");
    if (l.find("amdgpu") != std::string::npos && l.find("reset") != std::string::npos) add("amdgpu reset");
  }
  std::string s;
  for (const std::string &k : order) s += (s.empty() ? "" : " · ") + k + (seen[k] > 1 ? " ×" + std::to_string(seen[k]) : "");
  return s;
}

/* ---- Steam's console log: the launches of that game ---- */
inline std::string steamLines(const std::string &console, const std::string &appid, size_t max = 40) {
  std::string t;
  for (const std::string &l : lines(console)) {
    const bool launch = l.find("Game process added") != std::string::npos || l.find("Game process updated") != std::string::npos ||
                        l.find("Game process removed") != std::string::npos || l.find("GameAction [AppID") != std::string::npos ||
                        l.find("Starting app") != std::string::npos || l.find("App Running") != std::string::npos;
    if (!launch) continue;
    if (!appid.empty() && l.find(appid) == std::string::npos) continue;
    t += cut(l, 400) + "\n";
  }
  return tail(t, max, 400);
}

/* ---- the processes of a game: how many of each ---- */
struct Proc {
  long pid = 0, ppid = 0;
  std::string name, appid;
  long rssKb = 0;
};

/* a game's own launcher, under Wine (REDprelauncher.exe, EpicGamesLauncher.exe…): Linux programs with «launcher» in their name are not */
inline bool launcherName(const std::string &n) {
  if (n.size() < 5 || n.compare(n.size() - 4, 4, ".exe") != 0) return false;
  static const char *kLaunchers[] = {"launcher", "Launcher", "REDprelauncher", "EpicGames", "Battle.net", "UbisoftConnect", "upc.exe", "EADesktop",
                                     "Origin", "GalaxyClient", "RockstarLauncher", "PlayGTAV", "bethesda", "CrossPlatform"};
  for (const char *k : kLaunchers)
    if (n.find(k) != std::string::npos) return true;
  return false;
}

inline std::string processSummary(const std::vector<Proc> &all, const std::string &appid, const std::string &gameName) {
  std::map<std::string, int> ofGame, launchers, helpers;
  for (const Proc &p : all) {
    if (!appid.empty() && p.appid == appid) ofGame[p.name]++;
    else if (launcherName(p.name)) launchers[p.name]++;
    else if (p.name == "gamescope" || p.name == "gamescope-wl" || p.name == "steam" || p.name == "reaper" || p.name == "wineserver" ||
             p.name == "pressure-vessel" || p.name == "pv-adverb" || p.name == "mako-fg-host")
      helpers[p.name]++;
  }
  std::string t;
  if (!gameName.empty()) {
    int copies = 0;
    for (const Proc &p : all) copies += p.name == gameName;
    t += "copies of " + gameName + ": " + std::to_string(copies) + "\n";
  }
  auto list = [&](const char *title, const std::map<std::string, int> &m) {
    if (m.empty()) return;
    t += std::string(title) + ":";
    for (const auto &[n, k] : m) t += " " + n + (k > 1 ? " ×" + std::to_string(k) : "");
    t += "\n";
  };
  list(("processes of app " + (appid.empty() ? std::string("?") : appid)).c_str(), ofGame);
  list("launchers", launchers);
  list("helpers", helpers);
  return t;
}

/* ---- the file: sections ---- */
struct Section {
  std::string name, body;
  size_t budget = 16 * 1024;
};

/* the file the user attaches: each section under «===== name =====», cut to its budget (from the start: the end of a log is what
   counts, so callers give the tail already) and the whole under kTotalBudget */
inline std::string render(std::vector<Section> sections, const Redactor &r) {
  std::string out;
  for (Section &s : sections) {
    std::string body = r.apply(s.body);
    if (body.size() > s.budget) body = "(cut to the last " + std::to_string(s.budget / 1024) + " KB)\n" + body.substr(body.size() - s.budget);
    if (!body.empty() && body.back() != '\n') body += "\n";
    const std::string block = "===== " + s.name + " =====\n" + (body.empty() ? std::string("(nothing)\n") : body) + "\n";
    if (out.size() + block.size() > kTotalBudget) {
      out += "===== " + s.name + " =====\n(left out: the file reached " + std::to_string(kTotalBudget / 1024) + " KB)\n\n";
      continue;
    }
    out += block;
  }
  return out;
}

/* what the page lists: each section's name and size */
inline std::vector<std::pair<std::string, size_t>> sectionSizes(const std::string &file) {
  std::vector<std::pair<std::string, size_t>> v;
  for (const std::string &l : lines(file)) {
    if (l.rfind("===== ", 0) == 0 && l.size() > 12 && l.compare(l.size() - 6, 6, " =====") == 0) {
      v.push_back({l.substr(6, l.size() - 12), 0});
      continue;
    }
    if (!v.empty()) v.back().second += l.size() + 1;
  }
  return v;
}

/* the first section (`summary`), for the issue's text */
inline std::string summaryOf(const std::string &file, size_t max = 1500) {
  const size_t a = file.find("===== summary =====\n");
  if (a == std::string::npos) return {};
  const size_t from = a + 20, to = file.find("\n=====", from);
  return cut(file.substr(from, to == std::string::npos ? std::string::npos : to - from), max);
}

/* ---------------------------------------------------------------- what reads the computer */

/* the last `max` bytes of a file (logs can be large) */
inline std::string readTail(const std::string &path, size_t max = 256 * 1024) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return {};
  f.seekg(0, std::ios::end);
  const std::streamoff size = f.tellg();
  const std::streamoff from = size > (std::streamoff)max ? size - (std::streamoff)max : 0;
  f.seekg(from);
  std::string s((size_t)(size - from), '\0');
  f.read(s.data(), (std::streamsize)s.size());
  s.resize((size_t)f.gcount());
  if (from > 0)
    if (const size_t nl = s.find('\n'); nl != std::string::npos) s.erase(0, nl + 1);
  return s;
}

inline std::string readFile(const std::string &path, size_t max = 64 * 1024) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return {};
  std::string s(max, '\0');
  f.read(s.data(), (std::streamsize)max);
  s.resize((size_t)f.gcount());
  return s;
}

inline std::string run(const std::string &cmd, int seconds) {
  std::string out;
  runCapture("timeout -k 1 " + std::to_string(seconds) + " " + cmd + " 2>&1", out);
  return out;
}

inline std::string capaDir() { return "/tmp/odysseyvk-capa-" + std::to_string((long)::getuid()); }

inline std::string runtimeDir() {
  const char *r = std::getenv("XDG_RUNTIME_DIR");
  return std::string(r && *r ? r : "/tmp") + "/spatialhub-report";
}

/* the request a collector leaves for `spatialhub game` (its PID in the name) and where the answer goes */
inline std::string requestPath(long wrapper) { return runtimeDir() + "/threads-request-" + std::to_string(wrapper); }
inline std::string answerPath(long wrapper) { return runtimeDir() + "/threads-" + std::to_string(wrapper) + ".txt"; }

inline std::string environOf(long pid) { return readFile("/proc/" + std::to_string(pid) + "/environ", 256 * 1024); }

inline std::string envValue(const std::string &environ, const char *name) {
  const std::string want = std::string(name) + "=";
  for (size_t a = 0; a < environ.size();) {
    const size_t b = std::min(environ.find('\0', a), environ.size());
    if (environ.compare(a, want.size(), want) == 0) return environ.substr(a + want.size(), b - a - want.size());
    a = b + 1;
  }
  return {};
}

inline std::vector<Proc> processes() {
  std::vector<Proc> v;
  const uid_t me = ::getuid();
  DIR *d = ::opendir("/proc");
  if (!d) return v;
  while (dirent *e = ::readdir(d)) {
    if (!isDigit(e->d_name[0])) continue;
    const std::string base = std::string("/proc/") + e->d_name;
    struct stat st{};
    if (::stat(base.c_str(), &st) != 0 || st.st_uid != me) continue;
    Proc p;
    p.pid = std::atol(e->d_name);
    std::string stat = readFile(base + "/stat", 4096);
    const size_t close = stat.rfind(')');
    if (close == std::string::npos) continue;
    std::sscanf(stat.c_str() + close + 2, "%*c %ld", &p.ppid);
    /* the name: argv[0]'s file, which keeps «.exe» (comm cuts to 15 letters) */
    std::string cmd = readFile(base + "/cmdline", 4096);
    std::string a0 = cmd.substr(0, cmd.find('\0'));
    for (char &c : a0)
      if (c == '\\') c = '/';
    p.name = a0.substr(a0.rfind('/') == std::string::npos ? 0 : a0.rfind('/') + 1);
    if (p.name.empty()) p.name = strTrim(readFile(base + "/comm", 64));
    const std::string env = environOf(p.pid);
    p.appid = envValue(env, "SteamAppId");
    if (p.appid.empty()) p.appid = envValue(env, "ODYSSEYVK_GAME_ID");
    std::string status = readFile(base + "/status", 8192);
    if (const size_t r = status.find("VmRSS:"); r != std::string::npos) p.rssKb = std::atol(status.c_str() + r + 6);
    v.push_back(p);
  }
  ::closedir(d);
  return v;
}

/* the game: the process with our layer's log or a store's id that looks like the game itself (not Steam, Wine's services or a
   launcher), the biggest one */
inline long findGame(const std::vector<Proc> &all) {
  static const char *kHelpers[] = {"steam", "reaper", "wineserver", "winedevice.exe", "services.exe", "explorer.exe", "plugplay.exe", "svchost.exe",
                                   "rpcss.exe", "tabtip.exe", "conhost.exe", "start.exe", "steam.exe", "wine64-preloader", "wine-preloader",
                                   "pressure-vessel", "pv-adverb", "srt-bwrap", "bwrap", "python3", "proton", "spatialhub", "gamescope",
                                   "gamescope-wl", "mako-fg-host", "sh", "bash", "steam-runtime-launcher-service", "steam-launch-wrapper",
                                   "_v2-entry-point", "SteamLaunch", "xdg-desktop-portal", "rundll32.exe", "winedbg", "EpicWebHelper.exe"};
  long best = 0;
  long bestScore = -1;
  for (const Proc &p : all) {
    bool helper = launcherName(p.name);
    for (const char *h : kHelpers) helper = helper || p.name == h;
    if (helper) continue;
    const bool layer = fileExists(capaDir() + "/capa-" + std::to_string(p.pid) + ".log");
    if (!layer && p.appid.empty()) continue;
    const bool exe = p.name.size() > 4 && p.name.compare(p.name.size() - 4, 4, ".exe") == 0;
    const long score = (layer ? 4 : 0) + (!p.appid.empty() ? 2 : 0) + (exe ? 2 : 0);
    const long scaled = score * 100000000L + std::min(p.rssKb, 99999999L);
    if (scaled > bestScore) bestScore = scaled, best = p.pid;
  }
  return best;
}

/* where an address of `pid` falls: «libnvidia-glcore.so.580.95+0x1a2b3c» (the file's name only) */
inline std::string moduleAt(const std::string &maps, unsigned long long addr) {
  for (const std::string &l : lines(maps)) {
    unsigned long long a = 0, b = 0, off = 0;
    char path[512] = "";
    if (std::sscanf(l.c_str(), "%llx-%llx %*s %llx %*s %*s %511[^\n]", &a, &b, &off, path) < 3) continue;
    if (addr < a || addr >= b) continue;
    std::string p = strTrim(path);
    const std::string name = p.empty() ? std::string("anonymous") : p.substr(p.rfind('/') == std::string::npos ? 0 : p.rfind('/') + 1);
    char o[32];
    std::snprintf(o, sizeof o, "+0x%llx", addr - a + off);
    return name + o;
  }
  char o[32];
  std::snprintf(o, sizeof o, "0x%llx", addr);
  return o;
}

/* each thread of `pid`: its name, state and wchan; with `syscalls` (only an ancestor may read them) what it is doing */
inline std::vector<ThreadInfo> threadsOf(long pid, bool syscalls) {
  std::vector<ThreadInfo> v;
  const std::string base = "/proc/" + std::to_string(pid);
  const std::string maps = syscalls ? readFile(base + "/maps", 4 * 1024 * 1024) : std::string();
  DIR *d = ::opendir((base + "/task").c_str());
  if (!d) return v;
  while (dirent *e = ::readdir(d)) {
    if (!isDigit(e->d_name[0])) continue;
    const std::string t = base + "/task/" + e->d_name;
    ThreadInfo ti;
    ti.tid = std::atol(e->d_name);
    ti.name = strTrim(readFile(t + "/comm", 64));
    const std::string stat = readFile(t + "/stat", 2048);
    if (const size_t c = stat.rfind(')'); c != std::string::npos && c + 2 < stat.size()) ti.state = stat.substr(c + 2, 1);
    ti.wchan = strTrim(readFile(t + "/wchan", 128));
    if (syscalls) {
      const auto fdTarget = [&](int fd) {
        char link[512];
        const ssize_t n = ::readlink((base + "/fd/" + std::to_string(fd)).c_str(), link, sizeof link - 1);
        return n > 0 ? "→ " + std::string(link, (size_t)n) : std::string("→ ?");
      };
      const auto module = [&](unsigned long long a) { return moduleAt(maps, a); };
      ti.syscall = decodeSyscall(readFile(t + "/syscall", 512), fdTarget, module);
    }
    v.push_back(ti);
  }
  ::closedir(d);
  std::sort(v.begin(), v.end(), [](const ThreadInfo &a, const ThreadInfo &b) { return a.tid < b.tid; });
  return v;
}

/* `spatialhub game`'s side: once in its loop. A collector asked for the threads of one of its descendants: answer with their system
   calls (nothing is stopped). Only a descendant: the wrapper reads no one else */
inline void answerThreadRequest(long wrapper) {
  const std::string req = requestPath(wrapper);
  std::string body;
  if (!readSmallFile(req, body)) return;
  std::remove(req.c_str());
  const long pid = std::atol(body.c_str());
  bool descendant = false;
  for (long p = pid, hops = 0; p > 1 && hops < 64; hops++) {
    if (p == wrapper) {
      descendant = true;
      break;
    }
    const std::string stat = readFile("/proc/" + std::to_string(p) + "/stat", 2048);
    const size_t c = stat.rfind(')');
    if (c == std::string::npos || std::sscanf(stat.c_str() + c + 2, "%*c %ld", &p) != 1) break;
  }
  std::string text = descendant ? groupThreads(threadsOf(pid, true)) : "(not a process this launch started)\n";
  const std::string out = answerPath(wrapper), tmp = out + ".tmp";
  if (FILE *f = std::fopen(tmp.c_str(), "we")) {
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    std::rename(tmp.c_str(), out.c_str());
  }
}

struct Options {
  long pid = 0;            /* 0: find it */
  double sampleSeconds = 1.0;
  int stackSeconds = 6;
  bool passive = false;   // No debugger or thread requests in a support export.
};

struct Result {
  std::string text, path, summary;
  long pid = 0;
};

/* the plugins' update state (plugin_updates.h writes it): versions, status and who held them */
inline std::string pluginsState() {
  const char *x = std::getenv("XDG_STATE_HOME");
  const char *h = std::getenv("HOME");
  const std::string dir = (x && *x ? std::string(x) : std::string(h ? h : "") + "/.local/state") + "/spatialhub/plugins";
  std::string t;
  std::error_code ec;
  std::vector<std::string> names;
  for (const auto &e : std::filesystem::directory_iterator(dir, ec))
    if (e.is_directory(ec)) names.push_back(e.path().filename().string());
  std::sort(names.begin(), names.end());
  for (const std::string &n : names) {
    const std::string conf = readFile(dir + "/" + n + "/update.conf", 8192);
    if (conf.empty()) continue;
    t += "[" + n + "]\n";
    for (const std::string &l : lines(conf))
      if (!l.empty() && l[0] != '#' && l.rfind("homepage", 0) != 0 && l.rfind("staged", 0) != 0) t += "  " + l + "\n";
  }
  const std::string log = readTail(dir + "/updates.log", 16 * 1024);
  if (!log.empty()) t += "updates.log:\n" + tail(log, 20);
  return t;
}

/* one line for the report's text: «neural 0.5.4 · mako 5.0.0 · gamescope 3.17.0» */
inline std::string pluginVersions() {
  std::string s;
  for (const std::string &l : lines(pluginsState())) {
    if (l == "updates.log:") break;
    if (l.size() > 2 && l[0] == '[') s += (s.empty() ? "" : " · ") + l.substr(1, l.size() - 2);
    if (l.rfind("  installed = ", 0) == 0) s += " " + l.substr(14);
  }
  return s;
}

/* the kernel's log of this boot: the journal, or dmesg; empty when neither can be read by this user */
inline std::string kernelLog() {
  std::string k = run("journalctl -k -b --no-pager -q -n 4000", 6);
  if (k.find("No journal files") != std::string::npos || k.find("insufficient permissions") != std::string::npos) k.clear();
  if (strTrim(k).empty()) {
    k = run("dmesg", 4);
    if (k.find("Operation not permitted") != std::string::npos || k.find("no permitida") != std::string::npos || k.find("read kernel buffer failed") != std::string::npos)
      k.clear();
  }
  return k;
}

inline std::string gpuState(long gamePid) {
  std::string t;
  if (::access("/usr/bin/nvidia-smi", X_OK) == 0 || ::access("/bin/nvidia-smi", X_OK) == 0) {
    /* a stuck card can hang nvidia-smi: five seconds */
    t += run("nvidia-smi --query-gpu=index,name,driver_version,pci.bus_id,pstate,temperature.gpu,utilization.gpu,memory.used,memory.total,power.draw "
             "--format=csv",
             5);
    /* who uses the cards: only the game and the programs a report is about (not the user's other applications) */
    for (const std::string &l : lines(run("nvidia-smi --query-compute-apps=pid,process_name,used_memory --format=csv,noheader", 5))) {
      static const char *kOurs[] = {"spatialhub", "odysseyvk", "kwin", "gamescope", "mako", "neural-forge", "Xwayland"};
      bool keep = gamePid > 0 && std::atol(l.c_str()) == gamePid;
      for (const char *k : kOurs) keep = keep || l.find(k) != std::string::npos;
      if (keep) t += l + "\n";
    }
  }
  std::error_code ec;
  for (const auto &e : std::filesystem::directory_iterator("/sys/class/drm", ec)) {
    const std::string n = e.path().filename().string();
    if (n.rfind("card", 0) != 0 || n.find('-') != std::string::npos) continue;
    const std::string dev = e.path().string() + "/device";
    std::string vendor = strTrim(readFile(dev + "/vendor", 32)), busy = strTrim(readFile(dev + "/gpu_busy_percent", 32));
    char drv[256];
    const ssize_t k = ::readlink((dev + "/driver").c_str(), drv, sizeof drv - 1);
    const std::string driver = k > 0 ? std::string(drv, (size_t)k).substr(std::string(drv, (size_t)k).rfind('/') + 1) : "?";
    t += n + ": vendor " + vendor + " · driver " + driver + (busy.empty() ? "" : " · busy " + busy + " %") + "\n";
  }
  return t;
}

/* the Vulkan layers and translation layers the game has loaded (its maps), and the versions their manifests give */
inline std::string layersOf(long pid) {
  std::string t;
  std::set<std::string> loaded;
  std::string protonDir;
  for (const std::string &l : lines(readFile("/proc/" + std::to_string(pid) + "/maps", 8 * 1024 * 1024))) {
    const size_t slash = l.find('/');
    if (slash == std::string::npos || l.compare(slash, 9, "/dev/shm/") == 0) continue;
    const std::string path = l.substr(slash), name = path.substr(path.rfind('/') + 1);
    std::string low;
    for (char c : name) low += lower(c);
    static const char *kInteresting[] = {"vklayer", "layer.so", "lsfg", "mako", "mangohud", "vkbasalt", "vkdaedalus", "neural", "odysseyvk",
                                         "spatialhub", "d3d11.dll", "d3d12.dll", "d3d12core.dll", "dxgi.dll", "d3d9.dll", "nvngx", "winevulkan",
                                         "libvulkan_", "libnvidia-glcore", "libglx_nvidia", "libnvidia-gpucomp", "gamescope", "fossilize", "frog"};
    for (const char *k : kInteresting)
      if (low.find(k) != std::string::npos) loaded.insert(path);
    for (const char *marker : {"/files/lib/wine/", "/dist/lib/wine/", "/files/lib64/wine/", "/dist/lib64/wine/"})
      if (const size_t m = path.find(marker); m != std::string::npos && protonDir.empty()) protonDir = path.substr(0, m);
  }
  t += "loaded in the game:\n";
  for (const std::string &p : loaded) t += "  " + p + "\n";
  if (!protonDir.empty()) t += "Proton: " + strTrim(readFile(protonDir + "/version", 256)) + " (" + protonDir + ")\n";
  /* the implicit layers' manifests: name, version and library */
  const char *home = std::getenv("HOME");
  for (const std::string &dir : {std::string("/usr/share/vulkan/implicit_layer.d"), std::string("/etc/vulkan/implicit_layer.d"),
                                std::string(home ? home : "") + "/.local/share/vulkan/implicit_layer.d"}) {
    std::error_code ec;
    for (const auto &e : std::filesystem::directory_iterator(dir, ec)) {
      const std::string j = readFile(e.path().string(), 16384);
      auto field = [&](const char *k) {
        const size_t a = j.find(std::string("\"") + k + "\"");
        if (a == std::string::npos) return std::string();
        const size_t q1 = j.find('"', j.find(':', a) + 1), q2 = q1 == std::string::npos ? q1 : j.find('"', q1 + 1);
        return q1 == std::string::npos || q2 == std::string::npos ? std::string() : j.substr(q1 + 1, q2 - q1 - 1);
      };
      t += "manifest " + e.path().filename().string() + ": " + field("name") + " v" + field("implementation_version") + " · " + field("library_path") + "\n";
    }
  }
  /* the distribution's packages of what is in play (pacman, dpkg or rpm, whichever there is) */
  std::string pkgs;
  runCapture("timeout 4 sh -c 'if command -v pacman >/dev/null; then pacman -Q mako-render lsfg-vk gamescope vkd3d-proton dxvk mangohud vkbasalt nvidia-utils mesa; "
             "elif command -v dpkg-query >/dev/null; then dpkg-query -W gamescope mangohud libvulkan1 mesa-vulkan-drivers; "
             "elif command -v rpm >/dev/null; then rpm -q gamescope mangohud mesa-vulkan-drivers; fi' 2>/dev/null",
             pkgs);
  if (!strTrim(pkgs).empty()) t += "packages:\n" + pkgs;
  return t;
}

/* the game's crash files: names, sizes and times only (in its Wine prefix, the last two days), and the system's core dumps */
inline std::string crashFiles(const std::string &environ, const std::string &gameName) {
  std::string t;
  const std::string compat = envValue(environ, "STEAM_COMPAT_DATA_PATH");
  if (!compat.empty()) {
    const std::string root = compat + "/pfx/drive_c/users/steamuser/AppData";
    const auto since = std::filesystem::file_time_type::clock::now() - std::chrono::hours(48);
    std::error_code ec;
    int found = 0, looked = 0;
    for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
         it != std::filesystem::recursive_directory_iterator() && looked < 20000 && found < 20; it.increment(ec), looked++) {
      if (ec) break;
      if (it.depth() > 6) it.disable_recursion_pending();
      if (!it->is_regular_file(ec)) continue;
      std::string n = it->path().filename().string(), low;
      for (char c : n) low += lower(c);
      if (low.find("crash") == std::string::npos && low.find(".dmp") == std::string::npos && low.find(".mdmp") == std::string::npos) continue;
      if (low.size() > 4 && low.compare(low.size() - 4, 4, ".ini") == 0) continue;   /* Unreal's crash reporter settings, not a crash */
      if (it->last_write_time(ec) < since) continue;
      t += "  " + it->path().string() + " · " + std::to_string(it->file_size(ec) / 1024) + " KB\n";
      found++;
    }
  }
  std::string cd = run("coredumpctl list --since -2d --no-pager -q", 5);
  std::string kept;
  for (const std::string &l : lines(cd)) {
    const std::string stem = gameName.substr(0, std::min<size_t>(gameName.size(), 15));
    if (l.find("spatialhub") != std::string::npos || l.find("odysseyvk") != std::string::npos || l.find("gamescope") != std::string::npos ||
        (!stem.empty() && l.find(stem) != std::string::npos))
      kept += "  " + l + "\n";
  }
  if (!kept.empty()) t += "core dumps (two days):\n" + tail(kept, 10);
  return t.empty() ? std::string("(none in two days)\n") : t;
}

inline double cpuSeconds(long pid) {
  const std::string stat = readFile("/proc/" + std::to_string(pid) + "/stat", 2048);
  const size_t c = stat.rfind(')');
  if (c == std::string::npos) return -1.0;
  unsigned long long ut = 0, stt = 0;
  if (std::sscanf(stat.c_str() + c + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu", &ut, &stt) != 2) return -1.0;
  return (double)(ut + stt) / (double)::sysconf(_SC_CLK_TCK);
}

inline long secondsSinceWritten(const std::string &path) {
  struct stat st{};
  if (::stat(path.c_str(), &st) != 0) return -1;
  return (long)(std::time(nullptr) - st.st_mtime);
}

/* (3.0.24) Smoke, the layer's crash monitor (capa/feature_guard.h): what it switched off, this game's first, and its lines in the layer log */
inline std::string guardSection(const std::string &appid, const std::string &layerLog, std::string *summaryLine) {
  std::string mine, others;
  for (const fguard::Record &r : fguard::readStore(fguard::storePath())) {
    char when[32] = "?";
    const time_t w = (time_t)r.when;
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", std::localtime(&w));
    const std::string line = r.app + " " + r.feature + " " + r.level + " since " + when + " (SpatialHub " + r.version + "): " + r.why + "\n";
    if (!appid.empty() && r.app == appid) {
      mine += "  " + line;
      if (summaryLine) *summaryLine += (summaryLine->empty() ? "" : ", ") + r.feature;
    } else {
      others += "  " + line;
    }
  }
  std::string t = "switched off in this game:\n" + (mine.empty() ? std::string("  (nothing)\n") : mine);
  if (!others.empty()) t += "in other games:\n" + others;
  std::string guardLines;
  if (!layerLog.empty())
    for (const std::string &l : lines(readTail(layerLog, 256 * 1024)))
      if (l.rfind("[smoke]", 0) == 0) guardLines += "  " + cut(l, 300) + "\n";
  t += "Smoke in the layer log:\n" + (guardLines.empty() ? std::string("  (no decision in this run)\n") : tail(guardLines, 30));
  return t;
}

inline std::string ptraceScope() { return strTrim(readFile("/proc/sys/kernel/yama/ptrace_scope", 16)); }

/* the whole capture. Reads only; the threads through eu-stack (it attaches for an instant), else the launch wrapper, else /proc */
inline Result collect(const Options &o) {
  Result r;
  const Redactor red = Redactor::here();
  const std::vector<Proc> all = processes();
  const long pid = o.pid > 0 ? o.pid : findGame(all);
  r.pid = pid;
  std::vector<Section> s;
  std::string summary;
  char when[64];
  const time_t now = std::time(nullptr);
  std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S %z", std::localtime(&now));
#ifdef ODYSSEYVK_VERSION
  summary += std::string("SpatialHub ") + ODYSSEYVK_VERSION + " · captured " + when + "\n";
#else
  summary += std::string("captured ") + when + "\n";
#endif
  const std::string kLog = kernelLog();
  const std::string gpuLines = kernelGpuLines(kLog);
  std::string environ, gameName, appid;
  if (pid > 0) {
    environ = environOf(pid);
    for (const Proc &p : all)
      if (p.pid == pid) gameName = p.name, appid = p.appid;
    if (gameName.empty()) gameName = strTrim(readFile("/proc/" + std::to_string(pid) + "/comm", 64));
    const std::string layerLog = capaDir() + "/capa-" + std::to_string(pid) + ".log";
    const std::string status = capaDir() + "/neural-status-" + std::to_string(pid);
    /* is it moving? its CPU over a second, and when the layer and the plugin last wrote */
    const double c0 = cpuSeconds(pid);
    std::this_thread::sleep_for(std::chrono::milliseconds((int)(o.sampleSeconds * 1000.0)));
    const double c1 = cpuSeconds(pid);
    const double load = c0 >= 0.0 && c1 >= 0.0 ? 100.0 * (c1 - c0) / o.sampleSeconds : -1.0;
    const long logAge = secondsSinceWritten(layerLog), statusAge = secondsSinceWritten(status);
    char line[256];
    std::snprintf(line, sizeof line, "game: %s (pid %ld, app %s) · CPU %.0f %% of a core over %.1f s", gameName.c_str(), pid, appid.empty() ? "?" : appid.c_str(),
                  load, o.sampleSeconds);
    summary += line;
    summary += logAge >= 0 ? " · layer log written " + std::to_string(logAge) + " s ago" : " · no layer log";
    if (statusAge >= 0) summary += " · plugin status " + std::to_string(statusAge) + " s ago";
    summary += "\n";
    const bool stuck = load >= 0.0 && load < 3.0;
    if (stuck) summary += "looks frozen: the game used almost no CPU while sampled\n";
    /* the threads */
    std::string stacks, how;
    const std::string scope = ptraceScope();
    const bool euStack = ::access("/usr/bin/eu-stack", X_OK) == 0 || ::access("/bin/eu-stack", X_OK) == 0;
    if (!o.passive && euStack && (scope.empty() || scope == "0")) {
      const std::string raw = run("env LC_ALL=C eu-stack -m -n 24 -p " + std::to_string(pid), o.stackSeconds);
      if (raw.find("TID ") != std::string::npos && raw.find("#0") != std::string::npos) stacks = groupStacks(raw), how = "eu-stack";
    }
    std::string table;
    const long wrapper = std::atol(envValue(environ, "SPATIALHUB_GAME_SESSION").c_str());
    if (!o.passive && wrapper > 1 && ::kill((pid_t)wrapper, 0) == 0) {
      std::error_code ec;
      std::filesystem::create_directories(runtimeDir(), ec);
      ::chmod(runtimeDir().c_str(), 0700);
      std::remove(answerPath(wrapper).c_str());
      if (FILE *f = std::fopen(requestPath(wrapper).c_str(), "we")) {
        std::fprintf(f, "%ld\n", pid);
        std::fclose(f);
        for (int k = 0; k < 40 && !fileExists(answerPath(wrapper)); k++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        readSmallFile(answerPath(wrapper), table);
        std::remove(answerPath(wrapper).c_str()), std::remove(requestPath(wrapper).c_str());
        if (!table.empty()) how += std::string(how.empty() ? "" : " + ") + "system calls through spatialhub game (pid " + std::to_string(wrapper) + ")";
      }
    }
    if (table.empty()) table = groupThreads(threadsOf(pid, false)), how += std::string(how.empty() ? "" : " + ") + "/proc wchan";
    if (o.passive) stacks = "(passive capture)\n";
    else if (stacks.empty())
      stacks = std::string("(no stacks: ") + (!euStack ? "eu-stack (elfutils) is not installed" : "kernel.yama.ptrace_scope = " + scope + " lets only the game's parents read them") +
               ")\n";
    summary += "threads: " + how + "\n";
    s.push_back({"threads", "by what they wait on:\n" + table + "\nstacks:\n" + stacks, 64 * 1024});
    /* its start says which card and which plugins came in; its end, what it did last */
    const std::string head = readFile(layerLog, 12 * 1024);
    std::string start;
    for (const std::string &l : lines(head.substr(0, head.rfind('\n') == std::string::npos ? 0 : head.rfind('\n'))))
      if (lines(start).size() < 40) start += cut(l, 400) + "\n";
    s.push_back({"layer log (capa-" + std::to_string(pid) + ".log)", "first lines:\n" + start + "\nlast lines:\n" + tail(readTail(layerLog, 64 * 1024), 80, 400),
                 48 * 1024});
    s.push_back({"neural plugin status", readFile(status, 8192), 8 * 1024});
    {
      std::string off;
      s.push_back({"Smoke", guardSection(appid, layerLog, &off), 6 * 1024});
      if (!off.empty()) summary += "Smoke: " + off + " switched off in this game (it slowed or broke it)\n";
    }
    int omitted = 0;
    const std::string env = filterEnvironment(environ, red, &omitted);
    if (!o.passive) s.push_back({"launch environment", env + "(" + std::to_string(omitted) + " other variables left out)\n", 16 * 1024});
    s.push_back({"layers and translation", layersOf(pid), 12 * 1024});
    s.push_back({"crash files", crashFiles(environ, gameName), 6 * 1024});
  } else {
    summary += "game: none found running (a capture of the system only)\n";
  }
  const std::string gs = kernelGpuSummary(gpuLines);
  summary += "kernel GPU lines: " + (kLog.empty() ? std::string("kernel log not readable by this user") : gs.empty() ? std::string("none") : gs) + "\n";
  const std::string pv = pluginVersions();
  if (!pv.empty()) summary += "plugins: " + pv + "\n";
  s.insert(s.begin(), {"summary", summary, 4 * 1024});
  s.push_back({"kernel GPU lines (this boot)", kLog.empty() ? std::string("(journalctl -k and dmesg are not readable by this user)\n") : gpuLines, 16 * 1024});
  s.push_back({"GPU state", gpuState(pid), 8 * 1024});
  s.push_back({"processes", processSummary(all, appid, gameName), 6 * 1024});
  {
    const char *home = std::getenv("HOME");
    std::string console;
    for (const char *rel : {"/.local/share/Steam/logs/console_log.txt", "/.steam/steam/logs/console_log.txt"})
      if (console.empty()) console = readTail(std::string(home ? home : "") + rel, 1024 * 1024);
    if (!o.passive) s.push_back({"Steam console log (launches)", steamLines(console, appid), 16 * 1024});
  }
  {
    std::string m = tail(readTail(rutaEstadoOdyssey("mako-fg.log"), 32 * 1024), 60);
    const std::string conf = envValue(environ, "MAKO_CONFIG");
    if (!conf.empty()) m += "MAKO_CONFIG " + conf + ":\n" + readFile(conf, 6000) + "\n";
    s.push_back({"MAKO (mako-fg.log and its configuration)", m, 10 * 1024});
  }
  s.push_back({"plugins", pluginsState(), 8 * 1024});
  {
    std::string reg;
    runCapture(service::logCommand(3000).c_str(), reg);
    std::string t;
    for (const std::string &l : informe::filtrarRegistro(reg, 60)) t += l + "\n";
    s.push_back({"service log (what tells something)", t, 12 * 1024});
  }
  r.text = render(s, red);
  r.summary = summaryOf(r.text);
  return r;
}

/* (3.0.14) two lines the report always carries (they are cheap): the plugins' versions and the kernel's GPU failures of this boot */
inline std::string briefLines() {
  std::string t;
  const std::string pv = pluginVersions();
  if (!pv.empty()) t += "Complementos: " + pv + "\n";
  const std::string k = kernelLog();
  const std::string g = k.empty() ? std::string("(no se puede leer el registro del núcleo)") : kernelGpuSummary(kernelGpuLines(k));
  t += "Fallos de la tarjeta en el núcleo: " + (g.empty() ? std::string("ninguno") : g) + "\n";
  return Redactor::here().apply(t);
}

/* the capture's file next to the reports (informe.h keeps the last five of each) */
inline std::string save(const std::string &text, const std::string &path = std::string()) {
  std::string where = path;
  if (where.empty()) {
    const std::string dir = rutaEstadoOdyssey("informes");
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    char when[32];
    const time_t now = std::time(nullptr);
    std::strftime(when, sizeof when, "%Y%m%d-%H%M%S", std::localtime(&now));
    where = dir + "/capture-" + when + ".txt";
  }
  std::string tmp = where + ".tmp-XXXXXX";
  const int fd = ::mkstemp(tmp.data());
  if (fd < 0) return {};
  FILE *f = ::fdopen(fd, "w");
  if (!f) {
    ::close(fd);
    std::remove(tmp.c_str());
    return {};
  }
  const bool wrote = std::fwrite(text.data(), 1, text.size(), f) == text.size();
  if (std::fclose(f) != 0 || !wrote || std::rename(tmp.c_str(), where.c_str()) != 0) {
    std::remove(tmp.c_str());
    return {};
  }
  if (std::filesystem::path(where).parent_path() == rutaEstadoOdyssey("informes")) informe::pruneReports();
  return where;
}

}  // namespace reportcapture

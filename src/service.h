/* service.h — (v1.95) the background service under any init system. Rodolfo: «recuerda soportar otros sistemas de arranque populares que no son
   systemd». Until now everything about it was `systemctl --user`: without systemd install.sh ended halfway, and neither the update, nor the
   uninstall, nor the report knew of the service.

   With systemd and its user manager, as always: the unit of systemd/odysseyvk-serve.service. Without it (OpenRC, runit, dinit, s6, SysV),
   what they all have in common is the desktop session: an XDG autostart entry starts `spatialhub service run`, which keeps `spatialhub serve`
   running the way the unit does (again after 4 s if it falls; not if it left on purpose or said that this desktop cannot do it), leaves what
   it says in ~/.local/state/odysseyvk/serve.log and goes away with the session. Their own user services (rc-service --user, turnstile,
   dinitctl) are each one different and not all of them know when the desktop has come up.

   `spatialhub service status|start|stop|restart|enable|disable|log|install|remove` is the same order for both.
   The part here does not run anything (tools/prueba_service.cpp); what does, below, is in src/linux/service.cpp */
#pragma once

#include <cctype>
#include <string>
#include <vector>

namespace service {

enum class Kind { Systemd, Own };

/* `booted`: the machine was started by systemd (/run/systemd/system); `manager`: this user has its manager ($XDG_RUNTIME_DIR/systemd);
   `forced`: ODYSSEYVK_SERVICE, «systemd» or «own», for tests and for whoever prefers it */
inline Kind kindOf(bool booted, bool manager, const std::string &forced) {
  if (forced == "own") return Kind::Own;
  if (forced == "systemd") return Kind::Systemd;
  return booted && manager ? Kind::Systemd : Kind::Own;
}

/* which init system it is, only to say it: by what each one leaves in /run and by the name of process 1 */
inline std::string initName(bool systemd, bool openrc, const std::string &comm) {
  if (systemd) return "systemd";
  if (openrc || comm.rfind("openrc", 0) == 0) return "OpenRC";
  if (comm.rfind("runit", 0) == 0) return "runit";
  if (comm.rfind("dinit", 0) == 0) return "dinit";
  if (comm.rfind("s6", 0) == 0) return "s6";
  return comm.empty() || comm == "init" ? "init" : comm;
}

/* a path inside an Exec= line of a .desktop file, which has its own rules */
inline std::string execQuoted(const std::string &path) {
  std::string o = "\"";
  for (char c : path) {
    if (c == '"' || c == '`' || c == '$' || c == '\\') o += '\\';
    o += c;
    if (c == '%') o += '%';
  }
  return o + "\"";
}
inline std::string autostartText(const std::string &program) {
  return "[Desktop Entry]\n"
         "Type=Application\n"
         "Name=SpatialHub (service)\n"
         "Comment=Watches the full screen windows and puts them in 3D\n"
         "Exec=" + execQuoted(program) + " service run\n"
         "Icon=spatialhub\n"
         "NoDisplay=true\n"
         "Terminal=false\n"
         "StartupNotify=false\n"
         "X-KDE-autostart-phase=2\n"
         "X-GNOME-Autostart-enabled=true\n";
}
/* turned off without removing it, which is what the desktop's own page of autostart programs does */
inline std::string autostartHidden(std::string text, bool hidden) {
  const std::string on = "Hidden=true\n";
  const size_t at = text.find(on);
  if (hidden && at == std::string::npos) text += on;
  if (!hidden && at != std::string::npos) text.erase(at, on.size());
  return text;
}
inline bool isHidden(const std::string &text) { return text.find("Hidden=true") != std::string::npos; }

/* the unit's text, with where the program is */
inline std::string unitText(std::string text, const std::string &bindir) {
  for (size_t at = 0; (at = text.find("@BINDIR@", at)) != std::string::npos; at += bindir.size()) text.replace(at, 8, bindir);
  return text;
}
/* (3.6.28) the unit that tells the session when the service stops at its start limit (the main unit's OnFailure=): its
   name and its text. The text is here, and not only in systemd/, so that an install that was updated from inside the
   program, which brings no unit files, gets it as well (migrateLegacyCommands). systemd/odysseyvk-serve-notice.service,
   which the native packages carry, is the same text (tools/prueba_service.cpp compares them). */
constexpr char kNoticeUnit[] = "odysseyvk-serve-notice.service";
inline std::string noticeUnitText() {
  return R"([Unit]
Description=SpatialHub notice: its service stopped after too many failed starts
Documentation=https://github.com/the-cave-dweller/SpatialHub
# (3.6.28) Started by odysseyvk-serve.service's OnFailure=. The script speaks only when that unit's result is
# start-limit-hit, and says why and how (lib/odysseyvk/service-notice.sh).

[Service]
Type=oneshot
ExecStart=/bin/sh @BINDIR@/../lib/odysseyvk/service-notice.sh @BINDIR@/spatialhub
)";
}
/* the folder of the program a unit of ours starts («ExecStart=/usr/local/bin/spatialhub serve» gives /usr/local/bin):
   the notice unit of an install goes with that program, whichever program is the one writing it. Empty when the unit has
   no ExecStart= with a whole path. */
inline std::string unitBindir(const std::string &text) {
  size_t at = text.rfind("ExecStart=", 0) == 0 ? 0 : text.find("\nExecStart=");
  if (at == std::string::npos) return {};
  at = text.find('=', at) + 1;
  while (at < text.size() && (text[at] == '-' || text[at] == '@' || text[at] == '+' || text[at] == '!' || text[at] == ':')) at++;
  const size_t end = text.find_first_of(" \t\n", at);
  const std::string program = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
  const size_t bar = program.rfind('/');
  return program.empty() || program[0] != '/' || bar == 0 ? std::string() : program.substr(0, bar);
}

/* (2.6.29) Commands are English only. An Exec=, TryExec= or ExecStart= line written by an earlier version may still name
   `odysseyvk`, `odysseyvk-panel` or `odysseyvk-ajustes`, or a Spanish argument of ours (`ajustes`, `juego`, `--juegos`): it
   comes back with the current names. A legacy program given by path becomes the one next to `program` (the current main
   executable). Any other line, and any line of another program, comes back as it was. */
inline std::string modernCommandLine(const std::string &line, const std::string &program) {
  const size_t eq = line.find('=');
  if (eq == std::string::npos) return line;
  const std::string key = line.substr(0, eq);
  if (key != "Exec" && key != "TryExec" && key != "ExecStart") return line;
  std::string value = line.substr(eq + 1);
  size_t start = 0;
  while (start < value.size() && value[start] == ' ') start++;
  if (start < value.size() && (value[start] == '-' || value[start] == '@')) start++;   /* systemd's prefixes */
  const char quote = start < value.size() && (value[start] == '"' || value[start] == '\'') ? value[start] : 0;
  size_t end = quote ? value.find(quote, start + 1) : value.find(' ', start);
  if (quote && end == std::string::npos) return line;
  const std::string path = quote ? value.substr(start + 1, end - start - 1) : value.substr(start, end == std::string::npos ? std::string::npos : end - start);
  if (quote) end++;
  const size_t slash = path.rfind('/');
  const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  std::string current;
  if (name == "odysseyvk") current = "spatialhub";
  else if (name == "odysseyvk-panel") current = "spatialhub-panel";
  else if (name == "odysseyvk-ajustes") current = "spatialhub-workshop";
  else if (name != "spatialhub" && name != "spatialhub-panel" && name != "spatialhub-workshop") return line;
  std::string rest = end == std::string::npos ? std::string() : value.substr(end);
  /* the arguments: the first one is the command; options anywhere */
  std::vector<std::string> words;
  for (size_t at = 0; at < rest.size();) {
    const size_t next = rest.find(' ', at);
    words.push_back(rest.substr(at, next == std::string::npos ? std::string::npos : next - at));
    if (next == std::string::npos) break;
    at = next + 1;
  }
  bool changed = !current.empty(), first = true;
  for (std::string &word : words) {
    if (word.empty()) continue;
    if (first && (word == "ajustes" || word == "juego")) word = word == "ajustes" ? "settings" : "game", changed = true;
    else if (word == "--juegos") word = "--games", changed = true;
    first = false;
  }
  if (!changed) return line;
  std::string head = path;
  if (!current.empty()) {
    const size_t dir = program.rfind('/');
    head = slash == std::string::npos ? current : (dir == std::string::npos ? current : program.substr(0, dir + 1) + current);
  }
  std::string quoted = head;
  if (quote == '"') quoted = execQuoted(head);
  else if (quote == '\'') quoted = "'" + head + "'";
  rest.clear();
  for (size_t i = 0; i < words.size(); i++) rest += (i ? " " : "") + words[i];
  return key + "=" + value.substr(0, start) + quoted + rest;
}
/* (3.2.6) the icon name of a file of ours: an earlier source install left its own copies of the menu entries in
   ~/.local/share/applications with `Icon=odysseyvk`, and the PNGs of that name in ~/.local/share/icons, which win over the
   system's. Those entries hide the installed ones, so the menu and the task bar kept the old icon. `spatialhub` is the one
   every install ships. Only for whole files of ours (modernCommandText), never for a line on its own. */
inline std::string modernIconLine(const std::string &line) { return line == "Icon=odysseyvk" ? "Icon=spatialhub" : line; }
inline std::string modernCommandText(const std::string &text, const std::string &program) {
  std::string out;
  for (size_t at = 0; at < text.size();) {
    const size_t nl = text.find('\n', at);
    const std::string line = text.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
    out += modernIconLine(modernCommandLine(line, program));
    if (nl == std::string::npos) break;
    out += '\n';
    at = nl + 1;
  }
  return out;
}

/* what is done when `serve` ends: the unit's Restart=on-failure and RestartPreventExitStatus=3. `signaled`: it fell */
enum class Next { Again, End };
inline Next after(bool signaled, int status) { return !signaled && (status == 0 || status == 3) ? Next::End : Next::Again; }
constexpr int kWaitSeconds = 4;
/* (3.6.28) and the unit's StartLimitIntervalSec=300 with StartLimitBurst=20: a `serve` that cannot start is not started
   without end (an update of a system library left the program unable to load, and it was started 12,000 times in a day).
   `starts`: when each of the last starts was, in seconds of any steady clock; one more at `now` is allowed while fewer than
   the burst fall inside the interval. The old ones are dropped here */
constexpr int kStartLimitSeconds = 300;
constexpr int kStartLimitBurst = 20;
/* (3.6.28) A unit written by an earlier install has no start limit and names no notice, and an update from inside the
   program does not bring a new unit: it would go on starting every 4 seconds without end. Each of those keys that the
   unit lacks goes in at the top of its [Unit] section. A key that is there, whatever its value, is the user's and stays. */
inline std::string unitWithStartLimit(const std::string &text) {
  const size_t unit = text.rfind("[Unit]\n", 0) == 0 ? 0 : text.find("\n[Unit]\n");
  if (unit == std::string::npos) return text;
  const size_t at = text.find('\n', unit == 0 ? 0 : unit + 1) + 1;   /* right after the [Unit] line */
  auto has = [&text](const std::string &key) { return text.rfind(key, 0) == 0 || text.find("\n" + key) != std::string::npos; };
  std::string add;
  if (!has("StartLimitIntervalSec=") && !has("StartLimitInterval=")) add += "StartLimitIntervalSec=" + std::to_string(kStartLimitSeconds) + "\n";
  if (!has("StartLimitBurst=")) add += "StartLimitBurst=" + std::to_string(kStartLimitBurst) + "\n";
  if (!has("OnFailure=")) add += std::string("OnFailure=") + kNoticeUnit + "\n";
  return add.empty() ? text : text.substr(0, at) + add + text.substr(at);
}
inline bool mayStart(std::vector<double> &starts, double now) {
  size_t kept = 0;
  for (double t : starts)
    if (now - t < (double)kStartLimitSeconds) starts[kept++] = t;
  starts.resize(kept);
  if ((int)starts.size() >= kStartLimitBurst) return false;
  starts.push_back(now);
  return true;
}
constexpr long kLogMost = 2L << 20;   /* bytes of serve.log; then it starts again and that one stays as serve.log.1 */

/* the kernel's messages since `seconds` ago, out of dmesg's («[12345.678901] text»), for where there is no journal. `uptime`: now */
inline std::vector<std::string> since(const std::string &dmesg, double uptime, double seconds) {
  std::vector<std::string> out;
  size_t from = 0;
  while (from < dmesg.size()) {
    const size_t end = dmesg.find('\n', from) == std::string::npos ? dmesg.size() : dmesg.find('\n', from);
    const std::string line = dmesg.substr(from, end - from);
    from = end + 1;
    const size_t a = line.find('['), b = line.find(']');
    if (a == std::string::npos || b == std::string::npos || b < a) continue;
    double at = 0.0, scale = 0.0;
    bool digits = false, good = true;
    for (size_t i = a + 1; i < b && good; i++) {
      const char c = line[i];
      if (std::isdigit((unsigned char)c)) {
        digits = true;
        if (scale > 0.0) at += (c - '0') * scale, scale /= 10.0;
        else at = at * 10.0 + (c - '0');
      } else if (c == '.' && scale == 0.0) {
        scale = 0.1;
      } else {
        good = c == ' ' && !digits;   /* the time is padded on the left */
      }
    }
    if (good && digits && at >= uptime - seconds) out.push_back(line);
  }
  return out;
}

/* ---- what runs (src/linux/service.cpp) ---- */
Kind kind();
std::string initNow();
bool active();
bool enabled();
bool enabledForLogin();
bool start(std::string *err = nullptr);
bool stop();
bool restart(std::string *err = nullptr);
bool enable(bool on, std::string *err = nullptr);
/* the unit (from `unitFile`, the one of the sources) or the autostart entry, for the program in `bindir` */
bool install(const std::string &bindir, const std::string &unitFile, std::string *err);
void removeFiles();
/* the order that says the last lines of what the service wrote */
std::string logCommand(int lines, bool follow = false);
/* keeps `program serve` running until the session ends or it is told to stop; `spatialhub service run` */
int run(const std::string &program);
/* `program` with those arguments, apart from this process and from the service (which may be about to restart) */
bool apart(const std::vector<std::string> &args, const std::string &unitName, std::string *err);
/* the kernel's messages of the last `seconds`: the journal's or, without it, dmesg's */
std::string kernelSince(long seconds);
/* (2.6.29) rewrites the user unit, the autostart entry and this user's own menu entries that still name a legacy command
   or (3.2.6) the legacy icon (modernCommandText), and replaces the legacy icon files of this user's theme with the
   installed ones; one log line for each file changed */
std::vector<std::string> migrateLegacyCommands();

}  // namespace service

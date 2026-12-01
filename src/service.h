/* service.h — (v1.95) the background service under any init system. Rodolfo: «recuerda soportar otros sistemas de arranque populares que no son
   systemd». Until now everything about it was `systemctl --user`: without systemd install.sh ended halfway, and neither the update, nor the
   uninstall, nor the report knew of the service.

   With systemd and its user manager, as always: the unit of systemd/odysseyvk-serve.service. Without it (OpenRC, runit, dinit, s6, SysV),
   what they all have in common is the desktop session: an XDG autostart entry starts `odysseyvk service run`, which keeps `odysseyvk serve`
   running the way the unit does (again after 4 s if it falls; not if it left on purpose or said that this desktop cannot do it), leaves what
   it says in ~/.local/state/odysseyvk/serve.log and goes away with the session. Their own user services (rc-service --user, turnstile,
   dinitctl) are each one different and not all of them know when the desktop has come up.

   `odysseyvk service status|start|stop|restart|enable|disable|log|install|remove` is the same order for both.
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
         "Icon=odysseyvk\n"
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

/* what is done when `serve` ends: the unit's Restart=on-failure and RestartPreventExitStatus=3. `signaled`: it fell */
enum class Next { Again, End };
inline Next after(bool signaled, int status) { return !signaled && (status == 0 || status == 3) ? Next::End : Next::Again; }
constexpr int kWaitSeconds = 4;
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
bool start(std::string *err = nullptr);
bool stop();
bool restart(std::string *err = nullptr);
bool enable(bool on, std::string *err = nullptr);
/* the unit (from `unitFile`, the one of the sources) or the autostart entry, for the program in `bindir` */
bool install(const std::string &bindir, const std::string &unitFile, std::string *err);
void removeFiles();
/* the order that says the last lines of what the service wrote */
std::string logCommand(int lines, bool follow = false);
/* keeps `program serve` running until the session ends or it is told to stop; `odysseyvk service run` */
int run(const std::string &program);
/* `program` with those arguments, apart from this process and from the service (which may be about to restart) */
bool apart(const std::vector<std::string> &args, const std::string &unitName, std::string *err);
/* the kernel's messages of the last `seconds`: the journal's or, without it, dmesg's */
std::string kernelSince(long seconds);

}  // namespace service

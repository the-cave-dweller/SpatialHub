/* plugin_actions.h — (2.8.0) what the panel (Ajustes › Complementos) and `spatialhub plugin` share on top of plugin_catalog.h:
   the distribution's tag, and a command run apart (a plugin's «Descargar») that never blocks the caller. Header-only.

     - runApart() starts `/bin/sh -c COMMAND` in a session of its own, without a terminal, with its output in
       ~/.local/state/spatialhub/plugins/<id>/install.log; the caller asks apartState() later (it reaps the child) and never waits;
     - distroTag() is tools/distro-tag.sh's tag (arch, fedora-N, debian-N, ubuntu-N, opensuse-tumbleweed...), read from
       /etc/os-release in the same way; ODYSSEYVK_DISTRO says it instead (tests). */
#pragma once

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <map>
#include <string>

#include "plugin_catalog.h"

namespace pluginactions {

/* ---------------------------------------------------------------- the distribution */
inline std::string osReleaseValue(const std::string &text, const std::string &key) {
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    if (line.rfind(key + "=", 0) != 0) continue;
    std::string v = plugins::trim(line.substr(key.size() + 1));
    if (v.size() >= 2 && (v.front() == '"' || v.front() == '\'') && v.back() == v.front()) v = v.substr(1, v.size() - 2);
    return v;
  }
  return {};
}
inline bool hasWord(const std::string &list, const std::string &w) {
  for (const std::string &x : plugins::words(list))
    if (x == w) return true;
  return false;
}
/* the tag of an os-release text, as tools/distro-tag.sh gives it */
inline std::string distroTagOf(const std::string &text) {
  if (text.empty()) return "unknown";
  const std::string id = osReleaseValue(text, "ID"), like = osReleaseValue(text, "ID_LIKE"), version = osReleaseValue(text, "VERSION_ID");
  const std::string ubuntuCodename = osReleaseValue(text, "UBUNTU_CODENAME");
  if (id == "arch" || id == "archlinux" || hasWord(like, "arch") || hasWord(like, "archlinux")) return "arch";
  if (id == "opensuse-tumbleweed" || hasWord(like, "opensuse-tumbleweed")) return "opensuse-tumbleweed";
  if (id == "fedora") return "fedora-" + version;
  if (id == "debian") return "debian-" + (version.empty() ? std::string("sid") : version);
  if (id == "ubuntu") return "ubuntu-" + version;
  if (hasWord(like, "ubuntu")) {
    static const std::map<std::string, std::string> codenames = {
        {"noble", "24.04"}, {"oracular", "24.10"}, {"plucky", "25.04"}, {"questing", "25.10"}, {"resolute", "26.04"}};
    const auto c = codenames.find(ubuntuCodename);
    return "ubuntu-" + (c != codenames.end() ? c->second : version);
  }
  if (hasWord(like, "fedora")) return "fedora-" + version;
  if (hasWord(like, "debian")) return "debian-" + version;
  return (id.empty() ? std::string("unknown") : id) + "-" + (version.empty() ? std::string("rolling") : version);
}
/* this system's, found once */
inline const std::string &distroTag() {
  static const std::string tag = [] {
    if (const char *e = std::getenv("ODYSSEYVK_DISTRO"); e && *e) return std::string(e);
    std::string text;
    plugins::readText("/etc/os-release", &text);
    return distroTagOf(text);
  }();
  return tag;
}

/* ---------------------------------------------------------------- a command run apart */
enum class Apart { None, Running, Done, Failed };
struct ApartJob {
  pid_t pid = 0;
  Apart state = Apart::None;
};
inline std::map<std::string, ApartJob> &apartJobs() {
  static std::map<std::string, ApartJob> jobs;
  return jobs;
}
inline std::string installLog(const std::string &id) { return plugins::stateDir(id) + "/install.log"; }
/* starts `command` for plugin `id`; false (with `err`) when it could not start. One at a time per plugin */
inline bool runApart(const std::string &id, const std::string &command, std::string *err) {
  ApartJob &job = apartJobs()[id];
  if (job.state == Apart::Running) {
    if (err) *err = "already running";
    return false;
  }
  std::error_code ec;
  std::filesystem::create_directories(plugins::stateDir(id), ec);
  const int log = ::open(installLog(id).c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
  const int null = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
  if (log < 0 || null < 0) {
    if (log >= 0) ::close(log);
    if (null >= 0) ::close(null);
    if (err) *err = "cannot open the log";
    return false;
  }
  const char header[] = "\n--- run ---\n";
  if (::write(log, header, sizeof header - 1) < 0) {}
#ifdef _WIN32
  const pid_t pid = -1;   /* (M8) a shell command line is Linux's (the package managers); nothing to run it with here */
#else
  const pid_t pid = ::fork();
  if (pid == 0) {   /* only calls that are safe between fork and exec */
    ::setsid();
    ::dup2(null, 0), ::dup2(log, 1), ::dup2(log, 2);
    for (int fd = 3; fd < 256; fd++) ::close(fd);
    ::execl("/bin/sh", "sh", "-c", command.c_str(), (char *)nullptr);
    ::_exit(127);
  }
#endif
  ::close(log), ::close(null);
  if (pid < 0) {
    if (err) *err = "cannot start it";
    return false;
  }
  job.pid = pid, job.state = Apart::Running;
  return true;
}
/* what became of the last command of `id`; reaps it when it has ended, never waits */
inline Apart apartState(const std::string &id) {
  const auto it = apartJobs().find(id);
  if (it == apartJobs().end()) return Apart::None;
  ApartJob &job = it->second;
  if (job.state != Apart::Running) return job.state;
  int status = 0;
  const pid_t r = ::waitpid(job.pid, &status, WNOHANG);
  if (r == 0) return Apart::Running;
  job.pid = 0;
  job.state = r > 0 && WIFEXITED(status) && WEXITSTATUS(status) != 0 ? Apart::Failed : Apart::Done;
  return job.state;
}

}  // namespace pluginactions

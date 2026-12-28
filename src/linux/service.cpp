/* service.cpp — see service.h */
#include "service.h"
#include "console_login.h"

#include "util.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

namespace service {

namespace {
const char *const kUnit = "odysseyvk-serve.service";

bool exists(const std::string &p) {
  struct stat s;
  return ::stat(p.c_str(), &s) == 0;
}
std::string configHome() { return !envText("XDG_CONFIG_HOME").empty() ? envText("XDG_CONFIG_HOME") : envText("HOME") + "/.config"; }
std::string unitPath() { return configHome() + "/systemd/user/" + kUnit; }
std::string noticeUnitPath() { return configHome() + "/systemd/user/" + kNoticeUnit; }
std::string autostartPath() { return configHome() + "/autostart/odysseyvk-serve.desktop"; }
std::string lockPath() { return rutaEstadoOdyssey("service.lock"); }
std::string logPath() { return rutaEstadoOdyssey("serve.log"); }
bool writeAll(const std::string &p, const std::string &text, std::string *err) {
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(p).parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  f << text;
  f.close();
  if (!f.good() && err) *err = "could not write " + p;
  return f.good();
}
int systemctl(const std::string &what) { return std::system(("systemctl --user " + what + " 2>/dev/null").c_str()); }

/* the one that keeps the service, if there is one: it holds the lock while it lives and left its number in it */
pid_t keeper() {
  const int fd = ::open(lockPath().c_str(), O_RDWR | O_CLOEXEC);
  if (fd < 0) return 0;
  const bool free = ::flock(fd, LOCK_EX | LOCK_NB) == 0;
  char b[32] = {0};
  const ssize_t n = ::read(fd, b, sizeof b - 1);
  ::close(fd);
  return free || n <= 0 ? 0 : (pid_t)std::atol(b);
}

/* can the compositor this session came up with still be reached? Without a session there is nothing to keep */
bool sessionThere() {
  const std::string display = envText("WAYLAND_DISPLAY");
  if (display.empty()) return true;   /* not known: `serve` looks for it */
  const std::string p = display[0] == '/' ? display : envText("XDG_RUNTIME_DIR") + "/" + display;
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  if (p.size() >= sizeof a.sun_path) return true;
  std::memcpy(a.sun_path, p.c_str(), p.size());
  const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return true;
  const bool ok = ::connect(fd, (sockaddr *)&a, sizeof a) == 0;
  ::close(fd);
  return ok;
}

volatile std::sig_atomic_t g_stop = 0, g_again = 0;
void onStop(int) { g_stop = 1; }
void onAgain(int) { g_again = 1; }
}  // namespace

Kind kind() {
  return kindOf(exists("/run/systemd/system"), exists(envText("XDG_RUNTIME_DIR") + "/systemd"), envText("ODYSSEYVK_SERVICE"));
}

std::string initNow() {
  std::string comm = readFileText("/proc/1/comm");
  while (!comm.empty() && std::isspace((unsigned char)comm.back())) comm.pop_back();
  return initName(exists("/run/systemd/system"), exists("/run/openrc"), comm);
}

bool active() { return kind() == Kind::Systemd ? systemctl(std::string("is-active --quiet ") + kUnit) == 0 : keeper() > 0; }

bool enabled() {
  if (kind() == Kind::Systemd) return systemctl(std::string("is-enabled --quiet ") + kUnit) == 0;
  return exists(autostartPath()) && !isHidden(readFileText(autostartPath()));
}

// A parallel, per-user preview can have a different unit name. Only accept
// a unit linked into the graphical session that starts this exact executable.
bool enabledForLogin() {
  if (enabled()) return true;
  if (kind() != Kind::Systemd) return false;
  const std::string program = rutaProgramaPrincipal();
  const std::string dir = configHome() + "/systemd/user/graphical-session.target.wants";
  std::error_code ec;
  for (std::filesystem::directory_iterator i(dir, ec), end; !ec && i != end; i.increment(ec)) {
    const auto &file = i->path();
    std::error_code itemError;
    if (file.extension() != ".service" || !i->is_symlink(itemError) || !i->is_regular_file(itemError)) continue;
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);)
      if (line == "ExecStart=" + program + " serve" || line == "ExecStart=\"" + program + "\" serve") return true;
  }
  return false;
}

bool apart(const std::vector<std::string> &args, const std::string &unitName, std::string *err) {
  const pid_t pid = ::fork();
  if (pid < 0) {
    if (err) *err = std::strerror(errno);
    return false;
  }
  if (pid == 0) {
    const int null = ::open("/dev/null", O_RDWR);
    if (null >= 0) ::dup2(null, 0), ::dup2(null, 1), ::dup2(null, 2);
    std::vector<std::string> full;
    if (kind() == Kind::Systemd && !unitName.empty()) full = {"systemd-run", "--user", "--collect", "--quiet", "--unit=" + unitName};
    const bool own = full.empty();
    full.insert(full.end(), args.begin(), args.end());
    std::vector<char *> v;
    for (std::string &a : full) v.push_back(a.data());
    v.push_back(nullptr);
    if (own) {   /* a session of its own and an orphan: neither the service's end nor the panel's takes it away */
      ::setsid();
      const pid_t second = ::fork();
      if (second != 0) ::_exit(second > 0 ? 0 : 127);
    }
    ::execvp(v[0], v.data());
    ::_exit(127);
  }
  int st = 0;
  ::waitpid(pid, &st, 0);
  const bool ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
  if (!ok && err) *err = "could not start " + (args.empty() ? std::string() : args[0]);
  return ok;
}

/* (3.6.28) the unit stays failed after too many starts in a row (its StartLimitBurst): asked for by hand, it starts again */
static void forgetStartLimit() { systemctl(std::string("reset-failed ") + kUnit); }

bool start(std::string *err) {
  if (kind() == Kind::Systemd) return forgetStartLimit(), systemctl(std::string("start ") + kUnit) == 0;
  if (keeper() > 0) return true;
  if (!apart({rutaProgramaPrincipal(), "service", "run"}, "", err)) return false;
  for (int i = 0; i < 40; i++) {
    if (keeper() > 0) return true;
    ::usleep(50000);
  }
  if (err) *err = "it did not start: see " + logPath();
  return false;
}

bool stop() {
  if (kind() == Kind::Systemd) return systemctl(std::string("stop ") + kUnit) == 0;
  const pid_t p = keeper();
  if (p <= 0) return true;
  ::kill(p, SIGTERM);
  for (int i = 0; i < 240; i++) {   /* the viewer gives the panel and the lens back first */
    if (keeper() <= 0) return true;
    ::usleep(50000);
  }
  return false;
}

bool restart(std::string *err) {
  if (kind() == Kind::Systemd) return forgetStartLimit(), systemctl(std::string("restart ") + kUnit) == 0;
  return stop() && start(err);
}

bool enable(bool on, std::string *err) {
  if (kind() == Kind::Systemd) return systemctl(std::string(on ? "enable " : "disable ") + kUnit) == 0;
  std::string text = exists(autostartPath()) ? readFileText(autostartPath()) : autostartText(rutaProgramaPrincipal());
  return writeAll(autostartPath(), autostartHidden(text, !on), err);
}

bool install(const std::string &bindir, const std::string &unitFile, std::string *err) {
  std::error_code ec;
  if (kind() == Kind::Systemd) {
    const std::string text = readFileText(unitFile);
    if (text.empty()) {
      if (err) *err = "could not read " + unitFile;
      return false;
    }
    std::filesystem::remove(autostartPath(), ec);   /* from before, under another init system: there would be two */
    if (!writeAll(unitPath(), unitText(text, bindir), err)) return false;
    writeAll(noticeUnitPath(), unitText(noticeUnitText(), bindir), nullptr);   /* (3.6.28) the unit its OnFailure= names */
    systemctl("daemon-reload");
    return systemctl(std::string("enable ") + kUnit) == 0;
  }
  std::filesystem::remove(unitPath(), ec);
  const bool off = exists(autostartPath()) && isHidden(readFileText(autostartPath()));   /* turned off by hand: it stays so */
  return writeAll(autostartPath(), autostartHidden(autostartText(hubidentity::mainProgramIn(bindir)), off), err);
}

void removeFiles() {
  consolestart::removeLogin();
  std::error_code ec;
  if (kind() == Kind::Systemd) systemctl(std::string("disable --now ") + kUnit);
  else stop();
  std::filesystem::remove(unitPath(), ec);
  std::filesystem::remove(noticeUnitPath(), ec);
  std::filesystem::remove(autostartPath(), ec);
  if (kind() == Kind::Systemd) systemctl("daemon-reload");
}

std::string logCommand(int lines, bool follow) {
  if (kind() == Kind::Systemd)
    return std::string("journalctl --user -u odysseyvk-serve ") + (follow ? "-f" : "-b --no-pager -o cat") + " -n " + std::to_string(lines) + " 2>/dev/null";
  return std::string("tail ") + (follow ? "-F " : "") + "-n " + std::to_string(lines) + " " + shellQuoted(logPath()) + " 2>/dev/null";
}

std::vector<std::string> migrateLegacyCommands() {
  std::vector<std::string> said;
  const std::string program = rutaProgramaPrincipal();
  const std::string data = !envText("XDG_DATA_HOME").empty() ? envText("XDG_DATA_HOME") : envText("HOME") + "/.local/share";
  bool unitChanged = false, menuChanged = false;
  for (const std::string &path : {unitPath(), autostartPath(), data + "/applications/odysseyvk.desktop",
                                  data + "/applications/odysseyvk-play.desktop", data + "/applications/spatialhub.desktop"}) {
    if (!exists(path)) continue;
    const std::string before = readFileText(path), modern = modernCommandText(before, program);
    /* (3.6.28) a unit from an earlier install has no start limit and names no notice (service.h, unitWithStartLimit) */
    const std::string after = path == unitPath() && kind() == Kind::Systemd ? unitWithStartLimit(modern) : modern;
    if (after == before) continue;
    std::string err;
    if (!writeAll(path, after, &err)) {
      said.push_back("could not rewrite " + path + ": " + err);
      continue;
    }
    if (modern != before) said.push_back("rewrote the legacy commands or icon in " + path);
    if (after != modern) said.push_back("added the start limit and its notice to " + path);
    unitChanged = unitChanged || path == unitPath();
    menuChanged = menuChanged || path.find("/applications/") != std::string::npos;
  }
  /* (3.6.28) and the unit that one names, beside it, for the program the unit starts. A native package carries both in
     the system's folder, and then there is no unit of ours here. */
  if (kind() == Kind::Systemd && exists(unitPath())) {
    const std::string unit = readFileText(unitPath()), bindir = unitBindir(unit);
    if (!bindir.empty() && unit.find(std::string("\nOnFailure=") + kNoticeUnit) != std::string::npos) {
      const std::string notice = unitText(noticeUnitText(), bindir);
      std::string err;
      if (readFileText(noticeUnitPath()) == notice) {
      } else if (writeAll(noticeUnitPath(), notice, &err)) {
        said.push_back("wrote " + noticeUnitPath());
        unitChanged = true;
      } else {
        said.push_back("could not write " + noticeUnitPath() + ": " + err);
      }
    }
  }
  if (unitChanged && kind() == Kind::Systemd) systemctl("daemon-reload");
  /* (3.2.6) the same earlier source install left odysseyvk.png (and spatialhub.png) as real files in this user's icon
     theme; they win over the installed ones. Each one that differs from the installed icon of its size is replaced by it.
     A link (what install.sh makes now) and an install into this same folder (the same file) are left as they are. */
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path installed = fs::weakly_canonical(program, ec).parent_path().parent_path() / "share/icons/hicolor";
  const fs::path own = fs::path(data) / "icons/hicolor";
  auto bytes = [](const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  };
  bool iconChanged = false;
  for (const fs::directory_entry &size : fs::directory_iterator(own, ec)) {
    const fs::path source = installed / size.path().filename() / "apps/spatialhub.png";
    if (!fs::is_regular_file(source, ec)) continue;
    for (const char *name : {"odysseyvk.png", "spatialhub.png"}) {
      const fs::path mine = size.path() / "apps" / name;
      if (!fs::is_regular_file(fs::symlink_status(mine, ec)) || fs::equivalent(mine, source, ec) || bytes(mine) == bytes(source)) continue;
      if (!fs::copy_file(source, mine, fs::copy_options::overwrite_existing, ec)) {
        said.push_back("could not replace the legacy icon " + mine.string() + ": " + ec.message());
        continue;
      }
      said.push_back("replaced the legacy icon " + mine.string() + " with " + source.string());
      iconChanged = true;
    }
  }
  /* the desktop's icon caches look at the theme folder's time */
  if (iconChanged) fs::last_write_time(own, fs::file_time_type::clock::now(), ec);
  /* (3.2.8) the open KDE programs (the task bar, the menu) keep the icons they already drew until the session restarts;
     KIconLoader's own signal makes each one drop them and load them again. Without KDE nobody listens and nothing happens. */
  if (iconChanged || menuChanged) {
    const int r = std::system("dbus-send --session --type=signal /KIconLoader org.kde.KIconLoader.iconChanged int32:0 >/dev/null 2>&1");
    if (r == 0) said.push_back("asked the desktop to reload its icons");
  }
  return said;
}

std::string kernelSince(long seconds) {
  std::string out;
  auto take = [&](const std::string &order) {
    if (FILE *f = ::popen(order.c_str(), "r")) {
      char b[4096];
      for (size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) out.append(b, n);
      ::pclose(f);
    }
  };
  if (exists("/run/systemd/journal")) {
    take("journalctl -k -q --no-pager --since '" + std::to_string(seconds) + " seconds ago' 2>/dev/null");
    return out;
  }
  take("dmesg 2>/dev/null");   /* it may need kernel.dmesg_restrict = 0: without it there is nothing to say */
  double uptime = 0.0;
  if (std::sscanf(readFileText("/proc/uptime").c_str(), "%lf", &uptime) != 1) return {};
  std::string lines;
  for (const std::string &l : since(out, uptime, (double)seconds)) lines += l + "\n";
  return lines;
}

int run(const std::string &program) {
  const int lock = ::open(lockPath().c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
  if (lock < 0 || ::flock(lock, LOCK_EX | LOCK_NB) != 0) {
    std::fprintf(stderr, "[service] there is already one running\n");
    return 1;
  }
  const std::string me = std::to_string((long)::getpid()) + "\n";
  if (::ftruncate(lock, 0) != 0 || ::pwrite(lock, me.c_str(), me.size(), 0) < 0) std::fprintf(stderr, "[service] %s\n", std::strerror(errno));
  struct sigaction sa {};
  sa.sa_handler = onStop;
  ::sigaction(SIGTERM, &sa, nullptr), ::sigaction(SIGINT, &sa, nullptr);
  sa.sa_handler = onAgain;
  ::sigaction(SIGHUP, &sa, nullptr);
  const rlimit noCore{0, 0};   /* the unit's LimitCORE=0 */
  ::setrlimit(RLIMIT_CORE, &noCore);
  std::vector<double> starts;   /* (3.6.28) the unit's start limit, here too (service.h, mayStart) */
  while (!g_stop) {
    struct stat s;
    if (::stat(logPath().c_str(), &s) == 0 && s.st_size > kLogMost) ::rename(logPath().c_str(), (logPath() + ".1").c_str());
    timespec ts{};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    if (!mayStart(starts, (double)ts.tv_sec + ts.tv_nsec * 1e-9)) {
      if (FILE *log = std::fopen(logPath().c_str(), "a")) {
        std::fprintf(log, "[service] `serve` ended %d times in %d seconds: it is not started again until the next session or "
                          "`spatialhub service start`\n", kStartLimitBurst, kStartLimitSeconds);
        std::fclose(log);
      }
      /* and to the session, as the systemd unit's OnFailure= does: this program runs, so it says it itself */
      if (const pid_t teller = ::fork(); teller == 0) {
        ::execl(program.c_str(), program.c_str(), "service", "notice", (char *)nullptr);
        ::_exit(127);
      } else if (teller > 0) {
        int status = 0;
        ::waitpid(teller, &status, 0);
      }
      break;
    }
    const pid_t child = ::fork();
    if (child == 0) {
      const int log = ::open(logPath().c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644), null = ::open("/dev/null", O_RDONLY);
      if (null >= 0) ::dup2(null, 0);
      if (log >= 0) ::dup2(log, 1), ::dup2(log, 2);
      for (int sig : {SIGTERM, SIGINT, SIGHUP}) ::signal(sig, SIG_DFL);
      ::execlp(program.c_str(), program.c_str(), "serve", (char *)nullptr);
      ::_exit(127);
    }
    if (child < 0) return 1;
    int st = 0;
    bool told = false;
    for (;;) {
      const pid_t r = ::waitpid(child, &st, 0);
      if (r == child) break;
      if (r < 0 && errno != EINTR) break;
      if ((g_stop || g_again) && !told) told = true, ::kill(child, SIGTERM);
    }
    if (g_stop) break;
    if (g_again) {   /* the program may be a new one */
      g_again = 0;
      ::execlp(program.c_str(), program.c_str(), "service", "run", (char *)nullptr);
    }
    if (after(WIFSIGNALED(st), WIFEXITED(st) ? WEXITSTATUS(st) : 0) == Next::End) break;
    if (!sessionThere()) break;
    if (WIFEXITED(st) && WEXITSTATUS(st) == 127 && !exists(program)) break;   /* it was uninstalled */
    for (int i = 0; i < kWaitSeconds * 10 && !g_stop; i++) ::usleep(100000);
    if (!sessionThere()) break;
  }
  ::unlink(lockPath().c_str());
  return 0;
}

}  // namespace service

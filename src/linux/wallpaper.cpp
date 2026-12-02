/* wallpaper.cpp — see wallpaper.h */
#include "wallpaper.h"

#include "bususuario.h"
#include "pantallas.h"
#include "util.h"
#include "wm.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace wallpaper {

namespace {
std::string env(const char *k) {
  const char *v = std::getenv(k);
  return v ? v : "";
}
std::string dataHome() { return !env("XDG_DATA_HOME").empty() ? env("XDG_DATA_HOME") : env("HOME") + "/.local/share"; }
std::string keptPath() { return rutaConfigOdyssey("wallpaper"); }
std::string logPath() { return rutaEstadoOdyssey("wallpaper-download.log"); }
std::string readAll(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
bool inPath(const char *program) {
  std::stringstream dirs(env("PATH"));
  for (std::string d; std::getline(dirs, d, ':');)
    if (!d.empty() && ::access((d + "/" + program).c_str(), X_OK) == 0) return true;
  return false;
}
bool keep(const std::map<std::string, Choice> &all) {
  std::string text;
  for (const auto &[key, c] : all) text += lineOf(key, c) + "\n";
  const std::string tmp = keptPath() + ".new";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << text;
    if (!f.good()) return false;
  }
  return ::rename(tmp.c_str(), keptPath().c_str()) == 0;
}

/* Plasma's script interpreter; false if it did not answer */
bool evaluate(const std::string &script, std::string *said) {
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) < 0) return false;
  sd_bus_message *call = nullptr, *reply = nullptr;
  bool ok = sd_bus_message_new_method_call(bus, &call, "org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "evaluateScript") >= 0 &&
            sd_bus_message_set_auto_start(call, 0) >= 0 && sd_bus_message_append(call, "s", script.c_str()) >= 0 && sd_bus_call(bus, call, 4000000, nullptr, &reply) >= 0;
  const char *text = nullptr;
  if (ok && said && sd_bus_message_read(reply, "s", &text) >= 0 && text) *said = text;
  sd_bus_message_unref(reply);
  sd_bus_message_unref(call);
  sd_bus_flush_close_unref(bus);
  return ok;
#else
  (void)script, (void)said;
  return false;
#endif
}

/* where the package comes from: installed, or next to the sources */
std::string packageSource() {
  if (!env("ODYSSEYVK_PLASMA_DIR").empty()) return env("ODYSSEYVK_PLASMA_DIR") + "/" + kPackage;
  char buf[4096];
  const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
  const std::string dir = n > 0 ? std::string(buf, (size_t)n).substr(0, std::string(buf, (size_t)n).rfind('/')) : std::string("/usr/local/bin");
  for (const std::string &p : {dir + "/../share/odysseyvk/plasma/" + kPackage, dir + "/../plasma/" + kPackage})
    if (fs::exists(p + "/metadata.json")) return p;
  return {};
}
std::string packageHome() { return dataHome() + "/plasma/wallpapers/" + kPackage; }
/* for this user, as it is now: a package of an earlier version is replaced */
bool putPackage(std::string *err) {
  const std::string from = packageSource(), to = packageHome();
  if (from.empty()) {
    if (err) *err = "the wallpaper's package is not installed";
    return false;
  }
  std::error_code ec;
  bool same = fs::exists(to + "/metadata.json", ec);
  for (auto it = fs::recursive_directory_iterator(from, ec); same && !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
    if (it->is_regular_file()) same = readAll(it->path().string()) == readAll(to + it->path().string().substr(from.size()));
  if (same) return true;
  fs::remove_all(to, ec);
  fs::create_directories(to, ec);
  fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
  if (ec && err) *err = ec.message();
  return !ec;
}

/* the picture itself, of what Plasma says it is: a file, or the folder of one with several sizes */
std::string pictureOf(std::string said) {
  if (said.rfind("file://", 0) == 0) said = said.substr(7);
  std::string path;   /* as a URL it comes with its signs written as %xx */
  for (size_t i = 0; i < said.size(); i++) {
    if (said[i] == '%' && i + 2 < said.size() && std::isxdigit((unsigned char)said[i + 1]) && std::isxdigit((unsigned char)said[i + 2])) {
      path += (char)std::strtol(said.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    } else {
      path += said[i];
    }
  }
  std::error_code ec;
  if (path.empty() || !fs::exists(path, ec)) path = "/usr/share/wallpapers/Next";   /* Plasma's own, which is the one there is when nothing is said */
  if (!fs::is_directory(path, ec)) return fs::exists(path, ec) ? path : std::string();
  std::string best;
  long area = -1;
  for (auto it = fs::directory_iterator(path + "/contents/images", ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    long w = 0, h = 0;
    std::sscanf(it->path().filename().string().c_str(), "%ldx%ld", &w, &h);
    if (w > h && w * h > area) area = w * h, best = it->path().string();   /* not the ones of a phone */
  }
  return best;
}

bool placeOf(const std::string &connector, int &x, int &y) {
  WindowMonitor wm;
  if (!wm.open(nullptr)) return false;
  wm.settle(50);
  for (const WindowMonitor::Salida &o : wm.outputs())
    if (o.name == connector && o.w > 0) return x = o.x, y = o.y, true;
  return false;
}
}  // namespace

bool possible() {
  if (const std::string t = env("ODYSSEYVK_WALLPAPER_TEST"); !t.empty()) return t != "0";
  static const bool there = [] {
    std::string said;
    return evaluate("print('ok')", &said) && said.find("ok") != std::string::npos;
  }();
  return there;
}

bool canPlay() {
  if (!env("ODYSSEYVK_WALLPAPER_TEST").empty()) return true;
  static const bool there = [] {
    for (const char *d : {"/usr/lib/qt6/qml", "/usr/lib64/qt6/qml", "/usr/lib/x86_64-linux-gnu/qt6/qml", "/usr/lib/aarch64-linux-gnu/qt6/qml", "/usr/local/lib/qt6/qml"})
      if (::access((std::string(d) + "/QtMultimedia/qmldir").c_str(), R_OK) == 0) return true;
    return false;
  }();
  return there;
}

bool canDownload() { return inPath("yt-dlp"); }

Choice of(const std::string &key) {
  const auto all = parse(readAll(keptPath()));
  const auto it = all.find(key);
  return it == all.end() ? Choice{} : it->second;
}

/* ---- XScreenSaver ---- */
namespace {
std::string saversDir() {
  if (!env("ODYSSEYVK_XSCREENSAVER").empty()) return env("ODYSSEYVK_XSCREENSAVER");   /* tests */
  for (const char *d : {"/usr/lib/xscreensaver", "/usr/libexec/xscreensaver", "/usr/lib64/xscreensaver", "/usr/lib/x86_64-linux-gnu/xscreensaver"})
    if (fs::is_directory(d)) return d;
  return {};
}
std::string recordsDir() { return dataHome() + "/odysseyvk/screensavers"; }
std::string recordLog() { return rutaEstadoOdyssey("wallpaper-recording"); }
}  // namespace

std::vector<Saver> savers() {
  std::vector<Saver> out;
  const std::string dir = saversDir();
  std::error_code ec;
  if (dir.empty()) return out;
  for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    const std::string name = it->path().filename().string();
    if (!it->is_regular_file(ec) || ::access(it->path().c_str(), X_OK) != 0 || !saverName(name) || saverLeftOut(name)) continue;
    const std::string xml = readAll("/usr/share/xscreensaver/config/" + name + ".xml");
    if (xml.empty() && env("ODYSSEYVK_XSCREENSAVER").empty()) continue;   /* not one of them, but a help of theirs */
    out.push_back({name, saverLabel(xml, name), !recorded(name).empty()});
  }
  std::sort(out.begin(), out.end(), [](const Saver &a, const Saver &b) { return lower(a.label) < lower(b.label); });
  return out;
}

bool canRecord() { return inPath("Xvfb") && inPath("ffmpeg"); }

std::string recorded(const std::string &name) {
  if (!saverName(name)) return {};
  const std::string p = recordsDir() + "/" + name + ".mp4";
  return fs::exists(p) ? p : std::string();
}

Recording recording() {
  Recording r;
  struct stat s;
  if (::stat(recordLog().c_str(), &s) != 0) return r;
  std::stringstream f(readAll(recordLog()));
  long began = 0;
  std::string end;
  if (!(f >> r.name >> began)) return r;
  if (f >> end) r.ended = true, r.good = end == "done";
  const double part = (double)(::time(nullptr) - began) / (double)(kSaverSeconds + kSaverBlend + 6);
  r.percent = r.ended ? 100 : (int)std::min(99.0, 100.0 * part);
  if (!r.ended && part > 4.0) return {};                          /* it was cut */
  if (r.ended && ::time(nullptr) - s.st_mtime > 20) return {};   /* it has already been said */
  return r;
}

/* the X server without a screen, the screen saver in it, with a home of its own (it must not read pictures, nor the network, nor the settings of the
   real one), and what records it; all of them go away at the end */
bool record(const std::string &name, std::string *err) {
  const std::string dir = saversDir();
  auto fail = [&](const char *why) {
    if (err) *err = why;
    return false;
  };
  if (const Recording r = recording(); r.percent >= 0 && !r.ended) return fail("one is already being recorded");
  if (dir.empty() || !saverName(name) || ::access((dir + "/" + name).c_str(), X_OK) != 0) return fail("it is not installed");
  if (!canRecord()) return fail("Xvfb and ffmpeg are needed");
  std::error_code ec;
  fs::create_directories(recordsDir(), ec);
  const std::string log = recordLog(), home = rutaEstadoOdyssey("screensaver-home"), to = recordsDir() + "/" + name + ".mp4", part = recordsDir() + "/." + name + ".part.mp4";
  fs::create_directories(home, ec);
  std::ofstream(home + "/.xscreensaver") << "grabDesktopImages: False\nchooseRandomImages: False\ntextMode: date\n";
  const bool caged = inPath("bwrap");
  const pid_t p = ::fork();
  if (p < 0) return fail(std::strerror(errno));
  if (p == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int null = ::open("/dev/null", O_RDWR);
    if (null >= 0) ::dup2(null, 0), ::dup2(null, 1), ::dup2(null, 2);
    {
      std::ofstream f(log, std::ios::trunc);
      f << name << " " << (long)::time(nullptr) << "\n";
    }
    int display = 90;
    while (display < 160 && (fs::exists("/tmp/.X11-unix/X" + std::to_string(display)) || fs::exists("/tmp/.X" + std::to_string(display) + "-lock"))) display++;
    auto run = [](std::vector<std::string> a, bool asIs) {
      const pid_t c = ::fork();
      if (c == 0) {
        if (!asIs) ::setpgid(0, 0);
        std::vector<char *> v;
        for (std::string &s : a) v.push_back(s.data());
        v.push_back(nullptr);
        ::execvp(v[0], v.data());
        ::_exit(127);
      }
      return c;
    };
    const std::string shown = ":" + std::to_string(display);
    const pid_t x = run({"Xvfb", shown, "-screen", "0", "1920x1080x24", "-nolisten", "tcp", "-noreset"}, false);
    for (int i = 0; i < 50 && !fs::exists("/tmp/.X11-unix/X" + std::to_string(display)); i++) ::usleep(100000);
    ::setenv("DISPLAY", shown.c_str(), 1), ::setenv("HOME", home.c_str(), 1), ::unsetenv("WAYLAND_DISPLAY"), ::unsetenv("XDG_CONFIG_HOME");
    ::setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
    std::vector<std::string> order;
    if (caged) order = {"bwrap", "--ro-bind", "/", "/", "--dev", "/dev", "--proc", "/proc", "--bind", home, home, "--unshare-net", "--die-with-parent", "--"};
    order.insert(order.end(), {dir + "/" + name, "-root"});
    const pid_t saver = run(order, false);
    ::usleep(4000000);   /* it comes up, and gets going */
    const pid_t rec = run(saverRecordArgs(display, part), false);
    int st = 0;
    ::waitpid(rec, &st, 0);
    int alive = 0;
    const bool ran = ::waitpid(saver, &alive, WNOHANG) == 0;   /* one that fell leaves nothing to see */
    for (pid_t c : {saver, x}) ::kill(-c, SIGTERM), ::kill(c, SIGTERM);
    ::usleep(500000);
    for (pid_t c : {saver, x}) ::kill(-c, SIGKILL), ::kill(c, SIGKILL);
    ::waitpid(x, nullptr, 0);
    const bool good = ran && WIFEXITED(st) && WEXITSTATUS(st) == 0 && ::rename(part.c_str(), to.c_str()) == 0;
    ::unlink(part.c_str());
    {
      std::ofstream f(log, std::ios::app);
      f << (good ? "done" : "failed") << "\n";
    }
    ::_exit(0);
  }
  int st = 0;
  ::waitpid(p, &st, 0);
  return true;
}

std::string keptFile() { return keptPath(); }

std::string systemPicture(const std::string &connector, const std::string &key) {
  int x = 0, y = 0;
  std::string said;
  if (!placeOf(connector, x, y) || !evaluate(lookScript(x, y, of(key).before), &said)) return {};
  const size_t a = said.find(';'), b = a == std::string::npos ? a : said.find(';', a + 1);
  return pictureOf(a == std::string::npos ? std::string() : said.substr(a + 1, b == std::string::npos ? b : b - a - 1));
}

void depth(const std::string &connector, bool on) {
  int x = 0, y = 0;
  if (placeOf(connector, x, y)) evaluate(depthScript(x, y, on), nullptr);
}

bool choose(const std::string &connector, const std::string &key, Choice c, std::string *err, bool depth) {
  auto all = parse(readAll(keptPath()));
  const Choice was = all.count(key) ? all[key] : Choice{};
  c.before = was.before;
  int x = 0, y = 0;
  if (c.on || was.on) {
    if (!placeOf(connector, x, y)) {
      if (err) *err = "no screen is called " + connector;
      return false;
    }
    if (c.on && c.mode != kRelief) {
      if (!putPackage(err)) return false;
      std::string said, there;
      if (!c.file.empty()) {
        const bool looked = evaluate(lookScript(x, y, c.before), &said);
        if (const size_t k = said.find(';'); looked && k != std::string::npos) there = said.substr(0, k);
        if (!there.empty() && there != kPackage) c.before = there;
        if (!looked || !evaluate(applyScript(x, y, c, depth), nullptr)) {
          if (err) *err = "Plasma did not answer";
          return false;
        }
      }
    } else if (!evaluate(restoreScript(x, y, c.before), nullptr)) {   /* off, or Plasma's own in relief */
      if (err) *err = "Plasma did not answer";
      return false;
    }
  }
  all[key] = c;
  if (keep(all)) return true;
  if (err) *err = "could not write " + keptPath();
  return false;
}

std::string folder() {
  std::string videosDir;
  if (FILE *f = ::popen("xdg-user-dir VIDEOS 2>/dev/null", "r")) {
    char b[4096];
    if (std::fgets(b, sizeof b, f)) videosDir = b;
    ::pclose(f);
  }
  while (!videosDir.empty() && (videosDir.back() == '\n' || videosDir.back() == '/')) videosDir.pop_back();
  if (videosDir.empty() || videosDir == env("HOME")) videosDir = env("HOME") + "/Videos";
  return videosDir + "/Wallpapers";
}

std::vector<std::string> videos() {
  std::vector<std::string> out;
  std::error_code ec;
  for (auto it = fs::directory_iterator(folder(), ec); !ec && it != fs::directory_iterator(); it.increment(ec))
    if (it->is_regular_file(ec) && isVideo(it->path().filename().string())) out.push_back(it->path().string());
  std::sort(out.begin(), out.end(), [](const std::string &a, const std::string &b) { return lower(a) < lower(b); });
  return out;
}

bool openFolder() {
  std::error_code ec;
  fs::create_directories(folder(), ec);
  const std::string dir = folder();
  const pid_t p = ::fork();
  if (p == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    ::execlp("xdg-open", "xdg-open", dir.c_str(), (char *)nullptr);
    ::_exit(127);
  }
  int st = 0;
  if (p > 0) ::waitpid(p, &st, 0);
  return p > 0;
}

std::string copied() {
  if (const std::string t = env("ODYSSEYVK_WALLPAPER_COPIED"); !t.empty()) return t;   /* tests */
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) < 0) return {};
  sd_bus_message *reply = nullptr;
  sd_bus_error error = SD_BUS_ERROR_NULL;
  std::string out;
  const char *text = nullptr;
  if (sd_bus_call_method(bus, "org.kde.klipper", "/klipper", "org.kde.klipper.klipper", "getClipboardContents", &error, &reply, "") >= 0 &&
      sd_bus_message_read(reply, "s", &text) >= 0 && text)
    out = text;
  sd_bus_error_free(&error);
  sd_bus_message_unref(reply);
  sd_bus_flush_close_unref(bus);
  return out;
#else
  return {};
#endif
}

bool download(const std::string &link, std::string *err) {
  if (const Progress p = downloading(); p.percent >= 0 && !p.ended) {
    if (err) *err = "one is already being downloaded";
    return false;
  }
  std::error_code ec;
  fs::create_directories(folder(), ec);
  std::vector<std::string> args = downloadArgs(link, folder());
  const std::string log = logPath();
  const pid_t p = ::fork();
  if (p < 0) return false;
  if (p == 0) {   /* apart: it goes on with the panel closed; and who waits for it says how it ended */
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int out = ::open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644), null = ::open("/dev/null", O_RDONLY);
    if (null >= 0) ::dup2(null, 0);
    if (out >= 0) ::dup2(out, 1), ::dup2(out, 2);
    const char first[] = "[download] 0%\n";
    if (::write(1, first, sizeof first - 1) < 0) ::_exit(1);
    const pid_t child = ::fork();
    if (child == 0) {
      std::vector<char *> v;
      for (std::string &a : args) v.push_back(a.data());
      v.push_back(nullptr);
      ::execvp(v[0], v.data());
      ::_exit(127);
    }
    int st = 0;
    ::waitpid(child, &st, 0);
    const std::string last = "\ndone " + std::to_string(WIFEXITED(st) ? WEXITSTATUS(st) : 1) + "\n";
    if (::write(1, last.c_str(), last.size()) < 0) ::_exit(1);
    ::_exit(0);
  }
  int st = 0;
  ::waitpid(p, &st, 0);
  return true;
}

Progress downloading() {
  struct stat s;
  if (::stat(logPath().c_str(), &s) != 0) return {};
  Progress p = progress(readAll(logPath()));
  if (!p.ended && ::time(nullptr) - s.st_mtime > 120) return {};   /* it was cut: nobody says anything any more */
  if (p.ended && ::time(nullptr) - s.st_mtime > 20) return {};     /* it has already been said */
  return p;
}

void showAll(bool on) {
  const auto all = parse(readAll(keptPath()));
  for (const pantallas::Pantalla &p : pantallas::lista()) {
    const auto it = all.find(pantallas::keyOf(p.conector));
    int x = 0, y = 0;
    if (it == all.end() || !it->second.on || !placeOf(p.conector, x, y)) continue;
    if (!on) evaluate(restoreScript(x, y, it->second.before), nullptr);
    else if (it->second.mode == kVideo && !it->second.file.empty() && putPackage(nullptr)) evaluate(applyScript(x, y, it->second), nullptr);
  }
}

/* ---- (2.0) XScreenSaver from the panel: its packages ---- */
namespace {
std::string jobPath() { return rutaEstadoOdyssey("xscreensaver-job"); }
std::string oursPath() { return rutaEstadoOdyssey("xscreensaver-packages"); }
std::string hiddenPath() { return rutaEstadoOdyssey("xscreensaver-hidden"); }   /* the entries hidden for this user, one per line */
std::string configHome() { return !env("XDG_CONFIG_HOME").empty() ? env("XDG_CONFIG_HOME") : env("HOME") + "/.config"; }
/* its entries in the menu and at login, hidden for this user: it is only there to be recorded */
void hideReal() {
  std::vector<std::string> wrote = xHideIn("/usr/share/applications", dataHome() + "/applications");
  for (const std::string &w : xHideIn("/etc/xdg/autostart", configHome() + "/autostart")) wrote.push_back(w);
  std::stringstream had(readAll(hiddenPath()));
  for (std::string l; std::getline(had, l);)
    if (!l.empty() && std::find(wrote.begin(), wrote.end(), l) == wrote.end()) wrote.push_back(l);
  std::ofstream f(hiddenPath(), std::ios::trunc);
  for (const std::string &w : wrote) f << w << "\n";
}
/* and shown again: only the files SpatialHub wrote, and only if they are still its own */
int showReal() {
  int n = 0;
  std::error_code ec;
  std::stringstream had(readAll(hiddenPath()));
  for (std::string l; std::getline(had, l);)
    if (!l.empty() && readAll(l) == kXHidden && fs::remove(l, ec)) n++;
  fs::remove(hiddenPath(), ec);
  return n;
}
bool quiet(const std::string &order) { return std::system((order + " >/dev/null 2>&1").c_str()) == 0; }
/* what its repositories have, as install.sh looks for it; dnf skips by itself what it lacks */
bool available(const std::string &manager, const std::string &pkg) {
  if (manager == "pacman") return quiet("pacman -Si " + pkg);
  if (manager == "apt") return quiet("apt-cache show " + pkg);
  if (manager == "zypper") return quiet("zypper -q info " + pkg + " | grep -q '^Name'");
  return true;
}
bool installed(const std::string &manager, const std::string &pkg) {
  if (manager == "pacman") return quiet("pacman -Q " + pkg);
  if (manager == "apt") return quiet("dpkg-query -W -f='${Status}' " + pkg + " | grep -q 'install ok installed'");
  return quiet("rpm -q " + pkg);
}
int runOrder(const std::vector<std::string> &o) {
  const pid_t c = ::fork();
  if (c < 0) return -1;
  if (c == 0) {
    std::vector<char *> v;
    for (const std::string &a : o) v.push_back(const_cast<char *>(a.c_str()));
    v.push_back(nullptr);
    ::execvp(v[0], v.data());
    ::_exit(127);
  }
  int st = 0;
  while (::waitpid(c, &st, 0) < 0 && errno == EINTR) {
  }
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
void jobBegins(const char *what) { std::ofstream(jobPath(), std::ios::trunc) << what << " " << (long)::getpid() << " " << (long)::time(nullptr) << "\n"; }
void jobEnds(bool good) { std::ofstream(jobPath(), std::ios::app) << (good ? "done" : "failed") << "\n"; }
std::string joined(const std::vector<std::string> &v) {
  std::string out;
  for (const std::string &x : v) out += (out.empty() ? "" : " ") + x;
  return out;
}
}  // namespace

std::string packageManager() {
  static const std::string found = [] {   /* once: it does not change while the program runs */
    if (!env("ODYSSEYVK_PAQUETES").empty()) return env("ODYSSEYVK_PAQUETES") == "no" ? std::string() : env("ODYSSEYVK_PAQUETES");   /* tests */
    if (fs::exists("/run/ostree-booted") || inPath("steamos-readonly")) return std::string();
    for (const char *m : {"pacman", "apt-get", "dnf", "zypper"})
      if (inPath(m)) return std::string(m) == "apt-get" ? std::string("apt") : std::string(m);
    return std::string();
  }();
  return found;
}

XJob xJob() {
  XJob j = parseXJob(readAll(jobPath()));
  if (!j.what.empty() && !j.ended && (j.pid <= 0 || ::kill((pid_t)j.pid, 0) != 0)) j.ended = true, j.good = false;
  return j;
}

std::vector<std::string> xOurs() {
  std::vector<std::string> out;
  std::stringstream f(readAll(oursPath()));
  for (std::string l; f >> l;)
    if (std::find(out.begin(), out.end(), l) == out.end()) out.push_back(l);
  return out;
}

int xRecordings() {
  /* counted again only when the folder changed (a file in or out): the panel asks each time it fills its rows */
  static long long stamp = -1;
  static int n = 0;
  struct stat st {};
  const std::string dir = recordsDir();
  const long long now = ::stat(dir.c_str(), &st) == 0 ? (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec : 0;
  if (now == stamp) return n;
  stamp = now, n = 0;
  std::error_code ec;
  for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
    if (it->path().extension() == ".mp4" && saverName(it->path().stem().string())) n++;
  return n;
}

std::vector<std::string> xMissing() {
  const std::string m = packageManager();
  std::vector<std::string> out;
  for (const std::string &p : xPackages(m))
    if (available(m, p) && !installed(m, p)) out.push_back(p);
  return out;
}

bool xLaunch(const std::string &what, std::string *err) {
  /* the program: this same one if it is `odysseyvk`; otherwise (the panel), the one in its folder or the one in the PATH */
  std::error_code ec;
  const fs::path self = fs::read_symlink("/proc/self/exe", ec);
  const std::string bin = !ec && self.filename() == "odysseyvk" ? self.string()
                          : !ec && fs::exists(self.parent_path() / "odysseyvk") ? (self.parent_path() / "odysseyvk").string()
                                                                                   : std::string("odysseyvk");
  const std::string log = rutaEstadoOdyssey("xscreensaver.log");
  const pid_t p = ::fork();
  if (p < 0) {
    if (err) *err = std::strerror(errno);
    return false;
  }
  if (p == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int null = ::open("/dev/null", O_RDONLY), out = ::open(log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (null >= 0) ::dup2(null, 0);
    if (out >= 0) ::dup2(out, 1), ::dup2(out, 2);
    for (int fd = 3; fd < 1024; fd++) ::close(fd);
    ::execlp(bin.c_str(), bin.c_str(), "xscreensaver", what.c_str(), (char *)nullptr);
    ::_exit(127);
  }
  int st = 0;
  while (::waitpid(p, &st, 0) < 0 && errno == EINTR) {
  }
  return true;
}

bool xInstall(std::string *said) {
  const std::string m = packageManager();
  if (m.empty()) {
    if (said) *said = "no package manager this can use (or the system is read-only)";
    return false;
  }
  const std::vector<std::string> put = xMissing();
  if (put.empty()) {
    if (said) *said = "nothing to install: it is all there";
    return true;
  }
  jobBegins("install");
  const int rc = runOrder(xPackageOrder(m, true, put));
  std::vector<std::string> now;
  for (const std::string &p : put)
    if (installed(m, p)) now.push_back(p);   /* what really came in, also if the order ended badly halfway */
  if (!now.empty()) {
    std::vector<std::string> ours = xOurs();
    ours.insert(ours.end(), now.begin(), now.end());
    std::ofstream f(oursPath(), std::ios::trunc);
    for (const std::string &p : ours) f << p << "\n";
  }
  if (!now.empty()) hideReal();
  jobEnds(rc == 0);
  if (said) *said = (rc == 0 ? "installed: " : "not installed (" + std::to_string(rc) + "): ") + joined(put);
  return rc == 0;
}

bool xRemove(std::string *said) {
  std::error_code ec;
  int gone = 0;
  for (auto it = fs::directory_iterator(recordsDir(), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    const std::string n = it->path().filename().string();
    if (n.size() > 4 && n.compare(n.size() - 4, 4, ".mp4") == 0) gone += fs::remove(it->path(), ec) ? 1 : 0;
  }
  const std::string m = packageManager();
  std::vector<std::string> ours;   /* those SpatialHub put that are still there */
  for (const std::string &p : xOurs())
    if (!m.empty() && installed(m, p)) ours.push_back(p);
  std::string out = "recordings removed: " + std::to_string(gone) + "; entries shown again: " + std::to_string(showReal());
  bool good = true;
  if (!ours.empty()) {
    jobBegins("remove");
    const int rc = runOrder(xPackageOrder(m, false, ours));
    good = rc == 0;
    jobEnds(good);
    out += good ? "; packages removed: " + joined(ours) : "; packages not removed (" + std::to_string(rc) + ")";
  }
  if (!m.empty()) {   /* the list keeps what is still there; without a manager to ask, it stays as it was */
    std::vector<std::string> left;
    for (const std::string &p : xOurs())
      if (installed(m, p)) left.push_back(p);
    if (left.empty()) fs::remove(oursPath(), ec);
    else {
      std::ofstream f(oursPath(), std::ios::trunc);
      for (const std::string &p : left) f << p << "\n";
    }
  }
  if (said) *said = out;
  return good;
}

void restoreAll() {
  auto all = parse(readAll(keptPath()));
  bool any = false;
  for (const auto &[key, c] : all) any = any || c.on;
  if (any)   /* whatever the screens are now */
    evaluate("for (var d of desktops()) if (d.wallpaperPlugin == " + js(kPackage) + ") d.wallpaperPlugin = 'org.kde.image';", nullptr);
  std::error_code ec;
  fs::remove_all(packageHome(), ec);
}

}  // namespace wallpaper

/* wallpaper.cpp — see wallpaper.h */
#include "wallpaper.h"

#include "bususuario.h"
#include "pantallas.h"
#include "util.h"
#include "wm.h"

#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <tuple>
#include <unistd.h>

namespace fs = std::filesystem;

namespace wallpaper {

Activity::~Activity() { set(false); }

void Activity::set(bool playing) {
#ifdef HAVE_SDBUS
  if (name_.empty()) return;
  if (bus_ && sd_bus_is_open(bus_) <= 0) bus_ = sd_bus_flush_close_unref(bus_);
  if (playing == (bus_ != nullptr)) return;
  if (playing) {
    if (abrirBusUsuario(&bus_) >= 0 && sd_bus_request_name(bus_, name_.c_str(), SD_BUS_NAME_QUEUE) < 0)
      bus_ = sd_bus_flush_close_unref(bus_);
  } else {
    bus_ = sd_bus_flush_close_unref(bus_);
  }
#else
  (void)playing;
#endif
}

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
auto fileVersion(const struct stat &s) {
  return std::tie(s.st_dev, s.st_ino, s.st_size, s.st_mtim.tv_sec, s.st_mtim.tv_nsec, s.st_ctim.tv_sec, s.st_ctim.tv_nsec);
}
auto findChoice(const std::map<std::string, Choice> &all, const DisplayKeys &keys) {
  const auto exact = all.find(keys.exact);
  if (keys.alias.empty() || (exact != all.end() && !exact->second.on)) return exact;
  const auto alias = all.find(keys.alias);
  if (alias != all.end() && (exact == all.end() || !alias->second.on)) return alias;
  return exact;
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
  if (ec) {
    if (err) *err = ec.message();
    return false;
  }
  if (same) return true;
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

void refreshInstalledPackage() {
  std::error_code ec;
  if (!fs::is_directory(packageHome(), ec)) return;
  std::string error;
  if (!putPackage(&error)) std::fprintf(stderr, "[wallpaper] package refresh: %s\n", error.c_str());
}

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

DisplayKeys keysFor(const std::string &connector, const std::vector<pantallas::Pantalla> &displays) {
  const std::string key = pantallas::keyOf(connector, displays);
  return {key, pantallas::wallpaperAliasOf(connector, key, displays)};
}

struct DisplayWatch::Impl {
  std::mutex mutex;
  std::condition_variable wake;
  bool stopped = false;
  DisplayKeys keys;
  std::thread worker;

  Impl(const std::string &connector, const std::string &drmRoot) {
    const auto displays = pantallas::lista(drmRoot);
    keys = keysFor(connector, displays);
    // Check eligibility independently of the other displays so an initially ambiguous G90XF keeps watching.
    const bool canAlias = std::any_of(displays.begin(), displays.end(), [&](const pantallas::Pantalla &display) {
      return display.conector == connector && !keysFor(connector, {display}).alias.empty();
    });
    if (!canAlias) return;
    worker = std::thread([this, connector, drmRoot] {
      std::unique_lock<std::mutex> lock(mutex);
      // DRM includes connected displays that the compositor may not expose as enabled outputs.
      while (!wake.wait_for(lock, std::chrono::seconds(1), [this] { return stopped; })) {
        lock.unlock();
        auto next = keysFor(connector, pantallas::lista(drmRoot));
        lock.lock();
        keys = std::move(next);
      }
    });
  }

  ~Impl() {
    if (!worker.joinable()) return;
    {
      std::lock_guard<std::mutex> lock(mutex);
      stopped = true;
    }
    wake.notify_one();
    worker.join();
  }
};

DisplayWatch::DisplayWatch(const std::string &connector, const std::string &drmRoot) : impl(new Impl(connector, drmRoot)) {}
DisplayWatch::~DisplayWatch() = default;

bool DisplayWatch::update(DisplayKeys &keys) const {
  std::lock_guard<std::mutex> lock(impl->mutex);
  if (keys.exact == impl->keys.exact && keys.alias == impl->keys.alias) return false;
  keys = impl->keys;
  return true;
}

Choice of(const std::string &key) { return of(DisplayKeys{key, {}}); }

Choice of(const DisplayKeys &keys) {
  static std::mutex mutex;
  static std::string cachedPath;
  static struct stat cachedFile {};
  static std::map<std::string, Choice> choices;
  const std::string path = keptPath();
  std::lock_guard<std::mutex> lock(mutex);
  struct stat file {};
  if (::stat(path.c_str(), &file) != 0) {
    cachedPath.clear();
    return {};
  }
  // Reuse the parsed choices until an edit or an atomic replacement.
  if (path != cachedPath || fileVersion(file) != fileVersion(cachedFile)) {
    std::string text;
    if (!readSmallFile(path, text)) {
      cachedPath.clear();
      return {};
    }
    choices = parse(text);
    cachedFile = file;
    cachedPath = S_ISREG(file.st_mode) ? path : std::string();
  }
  const auto it = findChoice(choices, keys);
  return it == choices.end() ? Choice{} : it->second;
}

std::string keptFile() { return keptPath(); }

std::string systemPicture(const std::string &connector, const DisplayKeys &keys) {
  int x = 0, y = 0;
  std::string said;
  if (!placeOf(connector, x, y) || !evaluate(lookScript(x, y, of(keys).before), &said)) return {};
  const size_t a = said.find(';'), b = a == std::string::npos ? a : said.find(';', a + 1);
  return pictureOf(a == std::string::npos ? std::string() : said.substr(a + 1, b == std::string::npos ? b : b - a - 1));
}

void depth(const std::string &connector, bool on) {
#ifdef HAVE_MPV
  constexpr bool hasStereoDecoder = true;
#else
  constexpr bool hasStereoDecoder = false;
#endif
  int x = 0, y = 0;
  if (placeOf(connector, x, y)) evaluate(depthScript(x, y, on, hasStereoDecoder), nullptr);
}

bool choose(const std::string &connector, const DisplayKeys &keys, Choice c, std::string *err) {
  auto all = parse(readAll(keptPath()));
  const auto previous = findChoice(all, keys);
  const Choice was = previous == all.end() ? Choice{} : previous->second;
  c.before = was.before;
  int x = 0, y = 0;
  if (c.on || was.on) {
    if (!placeOf(connector, x, y)) {
      if (err) *err = "no screen is called " + connector;
      return false;
    }
    const bool audioOnly = c.on && was.on && c.mode == kVideo && was.mode == c.mode && c.file == was.file &&
                          c.loop == was.loop && c.stereo == was.stereo && (c.sound != was.sound || c.volume != was.volume);
    if (audioOnly) {
      if (!evaluate(audioScript(x, y, c), nullptr)) {
        if (err) *err = "Plasma did not answer";
        return false;
      }
    } else if (c.on && c.mode != kRelief) {
      if (!putPackage(err)) return false;
      std::string said, there;
      if (!c.file.empty()) {
        const bool looked = evaluate(lookScript(x, y, c.before), &said);
        if (const size_t k = said.find(';'); looked && k != std::string::npos) there = said.substr(0, k);
        if (!there.empty() && there != kPackage) c.before = there;
        if (!looked || !evaluate(applyScript(x, y, c), nullptr)) {
          if (err) *err = "Plasma did not answer";
          return false;
        }
      }
    } else if (!evaluate(restoreScript(x, y, c.before), nullptr)) {   /* off, or Plasma's own in relief */
      if (err) *err = "Plasma did not answer";
      return false;
    }
  }
  // A successful edit supersedes both legacy choices for an unambiguous display.
  all[keys.exact] = c;
  if (!keys.alias.empty()) all.erase(keys.alias);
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
  std::vector<std::string> args = downloadArgs(link, folder(), inPath("ffmpeg"));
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
  const auto displays = pantallas::lista();
  for (const pantallas::Pantalla &p : displays) {
    const auto it = findChoice(all, keysFor(p.conector, displays));
    int x = 0, y = 0;
    if (it == all.end() || !it->second.on || !placeOf(p.conector, x, y)) continue;
    if (!on) evaluate(restoreScript(x, y, it->second.before), nullptr);
    else if (it->second.mode == kVideo && !it->second.file.empty() && putPackage(nullptr)) evaluate(applyScript(x, y, it->second), nullptr);
  }
}

/* ---- (2.2) what 2.0 and 2.1 left of XScreenSaver for this user ---- */
void forgetXScreenSaver() {
  std::error_code ec;
  const std::string records = dataHome() + "/odysseyvk/screensavers", hidden = rutaEstadoOdyssey("xscreensaver-hidden");
  for (auto it = fs::directory_iterator(records, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
    if (it->path().extension() == ".mp4") fs::remove(it->path(), ec);   /* the recordings; the downloaded scenes are in its folder «1» */
  std::stringstream had(readAll(hidden));
  for (std::string l; std::getline(had, l);)
    if (!l.empty() && readAll(l).find("SpatialHub: XScreenSaver is only used to record") != std::string::npos) fs::remove(l, ec);
  for (const char *f : {"xscreensaver-hidden", "xscreensaver-job", "xscreensaver-packages", "wallpaper-recording", "xscreensaver.log"}) fs::remove(rutaEstadoOdyssey(f), ec);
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

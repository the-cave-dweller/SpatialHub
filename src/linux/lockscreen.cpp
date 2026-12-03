#include "lockscreen.h"

#include "bususuario.h"
#include "json_mini.h"
#include "wallpaper.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <spawn.h>
#include <sstream>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <tuple>
#include <unistd.h>
#include <vector>

extern char **environ;

namespace lockscreen {
namespace {

namespace fs = std::filesystem;
constexpr char kConfig[] = "kscreenlockerrc";
constexpr char kPluginKey[] = "WallpaperPlugin";
constexpr char kStateKey[] = "State";
constexpr char kAbsent[] = "<SpatialHub: no local wallpaper selection>";

struct Stored {
  Settings settings;
  std::optional<std::string> previousLocal;
};

std::string env(const char *name) {
  const char *value = std::getenv(name);
  return value ? value : "";
}

std::string directoryEnv(const char *name, const char *fallback) {
  std::string value = env(name);
  return value.empty() ? fallback : value;
}

fs::path configPath() {
  const fs::path xdg = env("XDG_CONFIG_HOME");
  const fs::path home = env("HOME");
  if (xdg.is_absolute()) return xdg / kConfig;
  return home.is_absolute() ? home / ".config" / kConfig : fs::path();
}

bool executableInPath(const char *name) {
  std::istringstream paths(directoryEnv("PATH", "/usr/bin:/bin"));
  for (std::string directory; std::getline(paths, directory, ':');) {
    const auto path = fs::path(directory.empty() ? "." : directory) / name;
    std::error_code error;
    if (fs::is_regular_file(path, error) && ::access(path.c_str(), X_OK) == 0) return true;
  }
  return false;
}

bool haveConfigTools() {
  static const bool found = executableInPath("kreadconfig6") && executableInPath("kwriteconfig6");
  return found;
}

bool packageReady() {
  const fs::path home = env("HOME");
  fs::path userData = env("XDG_DATA_HOME");
  if (!userData.is_absolute() && home.is_absolute()) userData = home / ".local/share";
  const auto wallpaper = fs::path("plasma/wallpapers") / kPackage;
  std::error_code error;
  if (userData.is_absolute() && fs::exists(userData / wallpaper / "metadata.json", error)) return false;

  std::istringstream paths(directoryEnv("XDG_DATA_DIRS", "/usr/local/share:/usr/share"));
  for (std::string directory; std::getline(paths, directory, ':');) {
    const fs::path data = directory;
    if (!data.is_absolute() || !fs::exists(data / wallpaper / "metadata.json", error)) continue;
    const auto package = data / "odysseyvk/plugins/lock" / kPackage;
    return fs::equivalent(data / wallpaper, package, error) &&
           fs::is_regular_file(package / "contents/config/main.xml", error) &&
           fs::is_regular_file(package / "contents/ui/main.qml", error) &&
           fs::is_regular_file(package / "contents/ui/LockScene.qml", error) &&
           fs::is_regular_file(package / "contents/ui/video/Video.qml", error) &&
           fs::is_regular_file(package / "contents/ui/video/LockAudio.qml", error);
  }
  return false;
}

bool run(std::vector<std::string> args, std::string *output = nullptr) {
  std::vector<char *> argv;
  for (auto &arg : args) argv.push_back(arg.data());
  argv.push_back(nullptr);
  int pipe[2] = {-1, -1};
  posix_spawn_file_actions_t actions;
  auto *childActions = output ? &actions : nullptr;
  if (output) {
    if (::pipe2(pipe, O_CLOEXEC) != 0) return false;
    const int initialized = ::posix_spawn_file_actions_init(&actions);
    if (initialized != 0 || ::posix_spawn_file_actions_adddup2(&actions, pipe[1], STDOUT_FILENO) != 0) {
      if (initialized == 0) ::posix_spawn_file_actions_destroy(&actions);
      ::close(pipe[0]);
      ::close(pipe[1]);
      return false;
    }
  }

  pid_t child;
  const int launched = ::posix_spawnp(&child, argv[0], childActions, nullptr, argv.data(), environ);
  if (output) {
    ::posix_spawn_file_actions_destroy(&actions);
    ::close(pipe[1]);
    output->clear();
    if (launched == 0) {
      char buffer[4096];
      for (;;) {
        const ssize_t size = ::read(pipe[0], buffer, sizeof buffer);
        if (size < 0 && errno == EINTR) continue;
        if (size <= 0) break;
        output->append(buffer, static_cast<size_t>(size));
      }
      if (!output->empty() && output->back() == '\n') output->pop_back();
    }
    ::close(pipe[0]);
  }
  if (launched != 0) return false;
  int status;
  pid_t waited;
  do { waited = ::waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
  return waited == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

std::vector<std::string> configArgs(const char *program, const std::string &file, const char *key) {
  std::vector<std::string> args{program, "--file", file, "--group", "Greeter"};
  if (std::string_view(key) == kStateKey)
    args.insert(args.end(), {"--group", "Wallpaper", "--group", kPackage, "--group", "General"});
  args.insert(args.end(), {"--key", key});
  return args;
}

bool readKey(const std::string &file, const char *key, std::string &value) {
  auto args = configArgs("kreadconfig6", file, key);
  args.insert(args.end(), {"--default", kAbsent});
  return run(std::move(args), &value);
}

bool writeKey(const std::string &file, const char *key, const std::string &value) {
  auto args = configArgs("kwriteconfig6", file, key);
  args.insert(args.end(), {"--", value});
  std::string actual;
  return run(std::move(args)) && readKey(file, key, actual) && actual == value;
}

bool deleteLocalPlugin(const fs::path &file) {
  // An absolute filename bypasses cascading so deleting the override exposes vendor defaults.
  auto args = configArgs("kwriteconfig6", file.string(), kPluginKey);
  args.push_back("--delete");
  std::string local;
  return run(std::move(args)) && readKey(file.string(), kPluginKey, local) && local == kAbsent;
}

std::string fileUrl(const std::string &path) {
  std::string url = "file://";
  constexpr char hex[] = "0123456789ABCDEF";
  for (unsigned char c : path) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') {
      url += static_cast<char>(c);
    } else {
      url += '%';
      url += hex[c >> 4];
      url += hex[c & 15];
    }
  }
  return url;
}

Stored decode(const std::string &text) {
  json::Value data;
  if (!json::parse(text, data) || !data.isObject()) return {};
  Stored stored;
  auto &settings = stored.settings;
  settings.enabled = data.flag("enabled");
  settings.source = data.text("source") == "screensaver" ? Source::Screensaver : Source::Video;
  settings.videoPath = data.text("videoPath");
  settings.sound = data.flag("sound");
  if (const auto *volume = data.get("volume"); volume && volume->kind == json::Value::Number)
    settings.volume = media_volume::parse(volume->s);
  settings.screensaver = data.text("screensaver");
  if (const auto *previous = data.get("previousLocal"); previous && previous->kind == json::Value::String)
    stored.previousLocal = previous->s;
  return stored;
}

std::string encode(const Stored &stored) {
  const auto &settings = stored.settings;
  auto data = json::Value::object();
  data.at("enabled") = json::Value::boolean(settings.enabled);
  data.at("source") = json::Value::str(settings.source == Source::Screensaver ? "screensaver" : "video");
  data.at("videoPath") = json::Value::str(settings.videoPath);
  const fs::path video(settings.videoPath);
  if (video.is_absolute()) {
    data.at("videoUrl") = json::Value::str(fileUrl(settings.videoPath));
    data.at("stereo") = json::Value::boolean(wallpaper::namedStereo(video.filename().string()));
  }
  data.at("sound") = json::Value::boolean(settings.sound);
  auto &volume = data.at("volume");
  volume.kind = json::Value::Number;
  volume.s = std::to_string(settings.volume);
  data.at("screensaver") = json::Value::str(settings.screensaver);
  if (stored.previousLocal) data.at("previousLocal") = json::Value::str(*stored.previousLocal);
  std::string text = json::write(data, 0);
  if (!text.empty() && text.back() == '\n') text.pop_back();
  return text;
}

using Stamp = std::tuple<std::string, bool, dev_t, ino_t, off_t, time_t, long, time_t, long>;

Stamp stamp(const fs::path &path) {
  struct stat info{};
  const bool exists = !path.empty() && ::stat(path.c_str(), &info) == 0;
  return {path.string(), exists, info.st_dev, info.st_ino, info.st_size,
          info.st_mtim.tv_sec, info.st_mtim.tv_nsec, info.st_ctim.tv_sec, info.st_ctim.tv_nsec};
}

std::vector<Stamp> configStamp(const fs::path &local) {
  std::vector<Stamp> result{stamp(local)};
  std::istringstream paths(directoryEnv("XDG_CONFIG_DIRS", "/etc/xdg"));
  for (std::string path; std::getline(paths, path, ':');)
    if (fs::path(path).is_absolute()) result.push_back(stamp(fs::path(path) / kConfig));
  return result;
}

class WriteLock {
public:
  explicit WriteLock(const fs::path &config) {
    const fs::path path = config.string() + ".spatialhub-lock";
    fd_ = ::open(path.c_str(), O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK | O_RDWR, 0600);
    if (fd_ < 0) return;
    struct stat info{};
    if (::fstat(fd_, &info) == 0 && S_ISREG(info.st_mode)) {
      int result;
      do { result = ::flock(fd_, LOCK_EX); } while (result != 0 && errno == EINTR);
      if (result == 0) return;
    }
    ::close(fd_);
    fd_ = -1;
  }

  ~WriteLock() { if (fd_ >= 0) ::close(fd_); }
  explicit operator bool() const { return fd_ >= 0; }
  WriteLock(const WriteLock &) = delete;
  WriteLock &operator=(const WriteLock &) = delete;

private:
  int fd_ = -1;
};

bool fail(std::string *error, const char *message) {
  if (error) *error = message;
  return false;
}

void reloadLocker() {
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) < 0) return;
  sd_bus_message *call = nullptr;
  if (sd_bus_message_new_method_call(bus, &call, "org.kde.screensaver", "/ScreenSaver", "org.kde.screensaver", "configure") >= 0) {
    sd_bus_message_set_auto_start(call, 0);
    sd_bus_message_set_expect_reply(call, 0);
    sd_bus_send(bus, call, nullptr);
  }
  sd_bus_message_unref(call);
  sd_bus_flush_close_unref(bus);
#endif
}

bool changePlugin(const fs::path &file, const std::string &expected, const std::optional<std::string> &selection,
                  std::string *error) {
  std::string plugin;
  if (!readKey(kConfig, kPluginKey, plugin)) return fail(error, "Could not read the Plasma lock screen wallpaper.");
  if (plugin != expected) {
    if (expected == kPackage) return true;
    return fail(error, "The Plasma lock screen wallpaper changed. Try again with the new selection.");
  }
  const bool changed = selection ? writeKey(kConfig, kPluginKey, *selection) : deleteLocalPlugin(file);
  if (!changed || !readKey(kConfig, kPluginKey, plugin) || (selection ? plugin != *selection : plugin == kPackage))
    return fail(error, "Could not change the Plasma lock screen wallpaper selection.");
  reloadLocker();
  return true;
}

bool update(const Settings *requested, std::string *error) {
  if (error) error->clear();
  const fs::path file = configPath();
  if (file.empty()) return fail(error, "Could not locate the Plasma configuration directory.");
  if (!haveConfigTools()) {
    if (!requested) {
      std::ifstream config(file);
      for (std::string line; std::getline(config, line);)
        if (line == std::string(kPluginKey) + '=' + kPackage)
          return fail(error, "KDE configuration tools are required to restore the lock screen wallpaper.");
      return true;
    }
    return fail(error, "KDE configuration tools are unavailable.");
  }
  std::string plugin, text;
  if (!requested) {
    if (!readKey(kConfig, kPluginKey, plugin)) return fail(error, "Could not read the Plasma lock screen wallpaper.");
    if (plugin != kPackage) return true;
  }

  if (requested && requested->enabled) {
    if (!packageReady()) return fail(error, "The packaged SpatialHub lock screen wallpaper is unavailable.");
    if (requested->source == Source::Video) {
      if (!wallpaper::canPlay()) return fail(error, "Qt Multimedia is required for lock screen video.");
      const fs::path path = requested->videoPath;
      std::error_code problem;
      if (!path.is_absolute() || path.string().find('\0') != std::string::npos || !wallpaper::isVideo(path.filename().string()) ||
          !fs::is_regular_file(path, problem) || ::access(path.c_str(), R_OK) != 0)
        return fail(error, "Choose a readable local video file for the lock screen.");
    } else if (!supportsScreensaver(requested->screensaver)) {
      return fail(error, "This screen saver is unavailable in the Plasma lock screen.");
    }
  }

  std::error_code problem;
  fs::create_directories(file.parent_path(), problem);
  const WriteLock lock(file);
  if (problem || !lock) return fail(error, "Could not lock the SpatialHub lock screen settings.");
  if (!readKey(kConfig, kPluginKey, plugin) || !readKey(file.string(), kStateKey, text))
    return fail(error, "Could not read the Plasma lock screen settings.");
  if (!requested && plugin != kPackage) return true;
  Stored stored = decode(text);
  if (requested) stored.settings = *requested;
  else stored.settings.enabled = false;
  stored.settings.volume = std::clamp(stored.settings.volume, 0, 100);
  if (stored.settings.enabled && plugin != kPackage) {
    std::string local;
    if (!readKey(file.string(), kPluginKey, local)) return fail(error, "Could not save the previous Plasma lock screen wallpaper.");
    if (local == kAbsent || local == kPackage) stored.previousLocal.reset();
    else stored.previousLocal = std::move(local);
  }
  if (!writeKey(file.string(), kStateKey, encode(stored)))
    return fail(error, "Could not save the SpatialHub lock screen settings.");

  if (stored.settings.enabled && plugin != kPackage) return changePlugin(file, plugin, std::string(kPackage), error);
  if (!stored.settings.enabled && plugin == kPackage) return changePlugin(file, plugin, stored.previousLocal, error);
  if (plugin == kPackage) reloadLocker();
  return true;
}

}  // namespace

bool available() {
  static const bool installed = haveConfigTools() && packageReady();
  return installed;
}

bool supportsScreensaver(std::string_view id) {
  return id == "bubbles" || id == "snow" || id == "stars" || id == "lights" || id == "ball";
}

Settings read() {
  const fs::path file = configPath();
  if (file.empty() || !haveConfigTools()) return {};
  static std::mutex mutex;
  static std::vector<Stamp> observed;
  static Settings cached;
  const std::lock_guard guard(mutex);
  auto current = configStamp(file);
  if (current == observed) return cached;
  observed = std::move(current);
  cached = {};
  std::string text, plugin;
  if (!readKey(file.string(), kStateKey, text) || !readKey(kConfig, kPluginKey, plugin)) return cached;
  cached = decode(text).settings;
  cached.enabled = cached.enabled && plugin == kPackage;
  return cached;
}

bool apply(const Settings &settings, std::string *error) { return update(&settings, error); }
bool restore(std::string *error) { return update(nullptr, error); }

}  // namespace lockscreen

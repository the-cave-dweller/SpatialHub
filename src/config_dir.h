/* config_dir.h — (v1.87) the folder of the settings is ~/.config/spatialhub. Rodolfo: «cambia el folder de config a spatialhub». It was
   ~/.config/odysseyvk, and it is moved whole on the first start (a rename: instant, or not at all). In its place stays a link with the
   old name: going back to an earlier version, the programs of the earlier one that were still open and the paths written by hand
   (efectos_carpeta in serve.conf) find everything where it was.
   Only the settings: the state (~/.local/state/odysseyvk) and the data (~/.local/share/odysseyvk) keep their names.
   tools/prueba_config_dir.cpp */
#pragma once

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

namespace confdir {

inline constexpr const char *kName = "spatialhub", *kOldName = "odysseyvk";

/* the settings' folder inside that ~/.config: the new one, or the old one while it could not be moved */
inline std::string in(const std::string &config) {
  std::error_code ec;
  const std::string now = config + "/" + kName, old = config + "/" + kOldName;
  return !std::filesystem::is_directory(now, ec) && std::filesystem::is_directory(old, ec) ? old : now;
}
#ifdef _WIN32
/* Windows: the settings are in %APPDATA%\spatialhub (the folder the DirectX hook reads too), with forward slashes, which
   Windows takes and the path checks of the common code look for */
inline std::string windowsFolder(const char *variable) {
  const char *v = std::getenv(variable);
  std::string s = v && *v ? v : ".";
  for (char &c : s)
    if (c == '\\') c = '/';
  return s;
}
inline std::string ofHome() { return in(windowsFolder("APPDATA")); }
inline std::string ofXdg() { return ofHome(); }
#else
inline std::string ofHome() {
  const char *h = std::getenv("HOME");
  return in(std::string(h ? h : "/home") + "/.config");
}
/* the same following XDG_CONFIG_HOME */
inline std::string ofXdg() {
  const char *x = std::getenv("XDG_CONFIG_HOME"), *h = std::getenv("HOME");
  return in(x && *x ? std::string(x) : std::string(h ? h : "") + "/.config");
}
#endif

/* serve.conf, where every reader looks: the same file as rutaConfigOdyssey("serve.conf") (util.cpp) and the service's
   loadServeCfg, which go by HOME and not by XDG_CONFIG_HOME */
inline std::string serveConfPath() { return ofHome() + "/serve.conf"; }
inline std::string serveConfText() {
  std::ifstream f(serveConfPath());
  std::stringstream t;
  t << f.rdbuf();
  return t.str();
}

/* An on/off key in serve.conf's text: the last `key = value` line rules, and only the exact key (not one that starts the
   same). On is `si`, `on` or `1`, as the service reads them; anything else, or no line, is off. A comment after the value
   does not count. */
inline bool switchIn(const std::string &text, const std::string &key) {
  std::istringstream f(text);
  bool on = false;
  for (std::string l; std::getline(f, l);) {
    const size_t a = l.find_first_not_of(" \t");
    if (a == std::string::npos || l.compare(a, key.size(), key) != 0) continue;
    const size_t eq = l.find_first_not_of(" \t", a + key.size());
    if (eq == std::string::npos || l[eq] != '=') continue;
    std::string v = l.substr(eq + 1);
    v = v.substr(0, v.find('#'));
    const size_t b = v.find_first_not_of(" \t\r"), e = v.find_last_not_of(" \t\r");
    v = b == std::string::npos ? std::string() : v.substr(b, e - b + 1);
    for (char &c : v) c = (char)std::tolower((unsigned char)c);
    on = v == "si" || v == "on" || v == "1";
  }
  return on;
}

enum class Moved { Nothing, Whole, Missing, Failed };
/* Whole: the folder has the new name. Missing: both were there, and what the new one did not have went to it (the new one's rules).
   Failed: it stays where it was, and it is used from there */
inline Moved move(const std::string &config, std::string *err = nullptr) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path now = config + "/" + kName, old = config + "/" + kOldName;
  auto link = [&] {
    std::error_code e2;
    if (!fs::exists(fs::symlink_status(old, e2))) fs::create_directory_symlink(kName, old, e2);
  };
  if (!fs::is_directory(old, ec)) {
    if (fs::is_directory(now, ec)) link();   /* the link was lost: it is put back */
    return Moved::Nothing;
  }
  if (fs::equivalent(old, now, ec)) return Moved::Nothing;   /* the link of the first time */
  if (!fs::exists(fs::symlink_status(now, ec))) {
    fs::rename(old, now, ec);
    if (!ec) {
      link();
      return Moved::Whole;
    }
    if (fs::is_directory(now, ec)) return Moved::Nothing;   /* another process did it meanwhile */
    if (err) *err = now.string() + ": " + ec.message();
    return Moved::Failed;
  }
  if (!fs::is_directory(now, ec)) {
    if (err) *err = now.string();
    return Moved::Failed;
  }
  bool any = false;
  for (const fs::directory_entry &e : fs::directory_iterator(old, ec)) {
    std::error_code e2;
    const fs::path d = now / e.path().filename();
    if (fs::exists(fs::symlink_status(d, e2))) continue;
    fs::rename(e.path(), d, e2);
    any = any || !e2;
  }
  fs::remove(old, ec);   /* only if it was left empty */
  if (!fs::exists(fs::symlink_status(old, ec))) link();
  return any ? Moved::Missing : Moved::Nothing;
}

}  // namespace confdir

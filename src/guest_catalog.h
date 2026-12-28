#pragma once

// Discover Guesthouse App Windows on Linux. The published desktop entry names
// the app and the VM. Only Guesthouse may start them, including a cold VM.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace guestcatalog {

struct Entry {
  std::string id, name, machine, appId, icon;
  std::vector<std::string> argv;
};

namespace detail {

inline std::string lower(std::string text) {
  for (char &c : text) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return text;
}

inline bool key(const std::string &s) {
  return !s.empty() && s.size() < 240 && s.front() != '-' && s.front() != '.' &&
         s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == std::string::npos;
}

inline bool appKey(const std::string &s) {
  return key(s) && s.compare(0, 11, "guesthouse-") == 0 && s.find('-', 11) != std::string::npos && s.back() != '-';
}

struct Paths {
  std::string data, executable;

  Paths() {
    const char *home = std::getenv("HOME"), *xdg = std::getenv("XDG_DATA_HOME");
    if (!home || home[0] != '/') return;
    data = xdg && xdg[0] == '/' ? std::string(xdg) : std::string(home) + "/.local/share";
    for (const std::string &candidate : std::vector<std::string>{
             std::string(home) + "/.local/bin/guesthouse", std::string(home) + "/.local/lib/guesthouse/current/guesthouse",
             "/usr/local/bin/guesthouse", "/usr/bin/guesthouse"}) {
      struct stat st{};
      if (::stat(candidate.c_str(), &st) == 0 && S_ISREG(st.st_mode) &&
          (st.st_uid == ::getuid() || st.st_uid == 0) && !(st.st_mode & 0022) && ::access(candidate.c_str(), X_OK) == 0) {
        executable = candidate;
        break;
      }
    }
  }
};

// Only the main section is relevant. Avoid blocking on pipes, accepting
// duplicate keys or treating an action's fields as part of the main entry.
inline bool readDesktop(const std::string &path, std::map<std::string, std::string> &fields) {
  int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0) return false;
  struct stat st{};
  char bytes[16384];
  const bool regular = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == ::getuid() &&
                       !(st.st_mode & 0022) && st.st_size > 0 && st.st_size < (off_t)sizeof bytes;
  const auto n = regular ? ::read(fd, bytes, sizeof bytes) : -1;
  ::close(fd);
  if (n <= 0 || n != st.st_size || std::find(bytes, bytes + n, '\0') != bytes + n) return false;
  std::istringstream lines(std::string(bytes, n));
  bool main = false;
  for (std::string line; std::getline(lines, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line.front() == '#') continue;
    if (!main) {
      if (line != "[Desktop Entry]") return false;
      main = true;
      continue;
    }
    if (line.front() == '[') break;
    const auto eq = line.find('=');
    if (eq == std::string::npos) return false;
    const auto field = line.substr(0, eq);
    if (field == "Exec" || field == "TryExec") continue;
    if (fields.count(field)) return false;
    auto &value = fields[field];
    for (size_t i = eq + 1; i < line.size(); ++i) {
      char c = line[i];
      if (c == '\\') {
        if (++i == line.size()) return false;
        c = line[i];
        if (c == 's') c = ' ';
        else if (c != '\\' && c != ';') return false;
      }
      if ((unsigned char)c < 32 || c == 127) return false;
      value += c;
    }
  }
  return main;
}

inline bool programAllowed(const std::string &program, bool menu) {
  if (program.empty() || program.size() > 2048 || program.front() == '-' || program.front() == ' ' ||
      program.find_first_of("\"<>|?*") != std::string::npos) return false;
  const auto p = lower(program);
  if (!menu && p.compare(0, 17, "shell:appsfolder\\") == 0) {
    const auto aumid = p.substr(17);
    const auto bang = aumid.find('!');
    return bang != std::string::npos && key(aumid.substr(0, bang)) && key(aumid.substr(bang + 1));
  }
  const bool drive = p.size() > 3 && p[0] >= 'a' && p[0] <= 'z' && p[1] == ':' && p[2] == '\\';
  if (!menu && (p.size() <= 4 || p.compare(p.size() - 4, 4, ".exe") != 0)) return false;
  if (!menu && !drive && p.find('\\') != std::string::npos) return false;
  const auto path = p.substr(!menu && drive ? 3 : 0);
  if (path.empty() || path.find_first_of(menu ? ":\\" : ":/") != std::string::npos) return false;
  const char separator = menu ? '/' : '\\';
  size_t from = 0;
  for (;;) {
    const auto end = path.find(separator, from);
    const auto item = path.substr(from, end - from);
    if (item.empty() || item.front() == ' ' || item.back() == ' ' || item.back() == '.') return false;
    if (end == std::string::npos) return true;
    from = end + 1;
  }
}

inline bool read(const Paths &paths, const std::string &appId, Entry &out) {
  if (paths.executable.empty() || !appKey(appId)) return false;
  std::map<std::string, std::string> f;
  if (!readDesktop(paths.data + "/applications/" + appId + ".desktop", f)) return false;
  const auto machine = f["X-Guesthouse-Machine"], program = f["X-Guesthouse-Program"];
  const auto prefix = "guesthouse-" + lower(machine) + "-";
  const bool menu = f["X-Guesthouse-Start-Menu"] == "true";
  if (f["Type"] != "Application" || f["Name"].empty() || f["Name"].size() > 512 ||
      (";" + f["Categories"] + ";").find(";Game;") == std::string::npos || !key(machine) ||
      appId != f["StartupWMClass"] || appId.compare(0, prefix.size(), prefix) != 0 ||
      !programAllowed(program, menu)) return false;
  for (const auto flag : {"Hidden", "NoDisplay", "Terminal", "X-Guesthouse-Start-Menu"})
    if (f.count(flag) && !f[flag].empty() && f[flag] != "false" && !(menu && std::string(flag) == "X-Guesthouse-Start-Menu"))
      return false;
  const auto target = lower(f["X-Guesthouse-Target"]);
  const auto basename = lower(program.substr(program.find_last_of("/\\") + 1));
  if (basename == "steamwebhelper.exe" || basename == "steamwebhelper" ||
      target.substr(target.find_last_of("/\\") + 1) == "steamwebhelper.exe" ||
      appId.compare(prefix.size(), 14, "steamwebhelper") == 0) return false;
  const auto machineFile = paths.data + "/guesthouse/machines/" + machine + "/machine.json";
  struct stat st{};
  if (::stat(machineFile.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || ::access(machineFile.c_str(), R_OK) != 0) return false;
  std::string name = f["Name"];
  const auto suffix = " (" + machine + ")";
  if (name.size() < suffix.size() || lower(name.substr(name.size() - suffix.size())) != lower(suffix)) name += suffix;
  const std::filesystem::path icon(f["Icon"]);
  const bool hasIcon = icon.string().find(paths.data + "/icons/") == 0 && icon.lexically_normal() == icon &&
                       icon.filename() == appId + ".png" && ::lstat(icon.c_str(), &st) == 0 && S_ISREG(st.st_mode);
  out = {"guesthouse:" + appId, name, machine, appId, hasIcon ? icon.string() : "", {paths.executable, "--app", machine}};
  if (menu) out.argv.emplace_back("--start-menu");
  out.argv.push_back(program);
  return true;
}

}  // namespace detail

inline std::string executable() { return detail::Paths{}.executable; }
inline bool installed() { return !executable().empty(); }

// Resolve again immediately before launch so removed or hidden shortcuts cannot run.
inline bool resolve(const std::string &id, Entry &out) {
  out = {};
  return id.compare(0, 11, "guesthouse:") == 0 && detail::read(detail::Paths{}, id.substr(11), out);
}

inline bool matches(const std::string &id, const std::string &appId) {
  return id.size() == appId.size() + 11 && id.compare(0, 11, "guesthouse:") == 0 &&
         detail::appKey(detail::lower(appId)) && detail::lower(id.substr(11)) == detail::lower(appId);
}

inline std::vector<Entry> games() {
  const detail::Paths paths;
  std::vector<Entry> entries;
  if (paths.executable.empty()) return entries;
  std::error_code ec;
  for (std::filesystem::directory_iterator it(paths.data + "/applications", ec), end; !ec && it != end; it.increment(ec)) {
    const auto &path = it->path();
    if (path.extension() != ".desktop") continue;
    Entry entry;
    if (detail::read(paths, path.stem().string(), entry)) entries.push_back(std::move(entry));
  }
  std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.id < b.id; });
  return entries;
}

}  // namespace guestcatalog

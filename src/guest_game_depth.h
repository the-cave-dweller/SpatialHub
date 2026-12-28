/* The Guesthouse companion resolves game and video profiles on Linux.
   Never infer the profile from a title or an unclassified desktop.
   No process polling in the render loop. The plugin holds a file lock only
   while the user is signed in. No permanent application rules are written. */
#pragma once

#include "guest_window.h"
#include <cerrno>
#include <sstream>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace guestwin {
inline std::string gameLease(const std::string &appId, const std::string &command) {
  if (kindOfCommand(command) != Kind::AppWindow) return {};
  const size_t end = command.find('\0', command.find('\0') + 1);
  if (end == std::string::npos) return {};
  const std::string machine = command.substr(end + 1, command.find('\0', end + 1) - (end + 1));
  if (machine.empty() || machine.size() > 128 || machine.find_first_not_of(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") != std::string::npos) return {};
  const std::string prefix = std::string(kAppWindowPrefix) + lower(machine) + "-";
  if (lower(appId).compare(0, prefix.size(), prefix) != 0) return {};
  std::string slug = lower(appId.substr(prefix.size()));
  // Guesthouse appends six hex digits for a path-qualified executable.
  if (slug.size() > 7 && slug[slug.size()-7] == '-' &&
      slug.find_first_not_of("0123456789abcdef", slug.size()-6) == std::string::npos) slug.resize(slug.size()-7);
  if (slug.empty() || slug.size() > 96 || slug.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos)
    return {};
  return "spatialhub-vm." + machine + "." + slug;
}

// A whole desktop is opt-in separately. A list of executable names
// cannot identify the active application in a single screen stream.
inline std::string selectedLease(const std::string &appId, const std::string &command) {
  if (kindOf(appId, command) == Kind::AppWindow) return gameLease(appId, command);
  if (kindOf(appId, command) != Kind::Screen || kindOfCommand(command) != Kind::Screen) return {};
  const size_t at = command.find('\0') + 1;
  const auto machine = command.substr(at, command.find('\0', at) - at);
  if (machine.empty() || machine.size() > 128 || machine.find_first_not_of(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") != std::string::npos) return {};
  return "spatialhub-vm." + machine + ".@screen";
}

struct GameSelection {
  bool enabled = false;
  std::string renderPci;
  std::string providerLease;
  bool video = false;
  bool following = false;
  std::string steam, key, viewLease;
  // A game with no verified Steam ID follows the general Games preset.
  // The panel must never infer its identity from Guesthouse's host PID.
  std::string gamePreset() const { return enabled ? (steam.empty() ? "*" : steam) : std::string(); }
  bool selected() const { return enabled || video; }
  bool waiting() const { return following && !selected(); }
  bool sameProfile(const GameSelection &other) const {
    return enabled == other.enabled && video == other.video && key == other.key &&
           following == other.following && steam == other.steam && providerLease == other.providerLease;
  }
};

// Older plugins only hold a lock. Unknown card information must never turn
// the Linux viewer's GPU into a guess about the guest's renderer.
inline std::string renderAddress(const std::string &metadata) {
  if (metadata.size() != 16 || metadata.compare(0, 4, "pci=") != 0) return {};
  const auto pci = metadata.substr(4);
  if (pci[4] != ':' || pci[7] != ':' || pci[10] != '.' || pci[11] < '0' || pci[11] > '7') return {};
  for (size_t i = 0; i < 10; ++i) {
    if (i == 4 || i == 7) continue;
    if (!((pci[i] >= '0' && pci[i] <= '9') || (pci[i] >= 'a' && pci[i] <= 'f'))) return {};
  }
  return pci;
}

// Only a live local plugin may authorize a profile. The VM cannot write
// these leases, even when it has access to the provider map directory.
inline bool heldSelection(const std::string &path, std::string &metadata) {
  metadata.clear();
  const int fd = ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) return {};
  struct stat st{};
  const bool held = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == ::getuid() &&
      (st.st_mode & 0077) == 0 && st.st_nlink == 1 && ::flock(fd, LOCK_SH | LOCK_NB) < 0 && errno == EWOULDBLOCK;
  char bytes[119];
  const ssize_t size = held ? ::pread(fd, bytes, sizeof(bytes), 0) : 0;
  if (size > 0) metadata.assign(bytes, size);
  ::close(fd);
  return held;
}

// A separate, per-machine desktop policy. Only an individual integrated app
// can use it. A whole Windows desktop never represents the host wallpaper.
enum class DesktopMode { Off, Windows, Floating };
inline DesktopMode desktopMode(const std::string &appId, const std::string &command,
                               const std::string &runtime = {}) {
  const auto lease = gameLease(appId, command);
  if (lease.empty()) return DesktopMode::Off;
  const auto prefix = lease.substr(0, lease.rfind('.')+1);
  const auto dir = runtime.empty() ? "/run/user/" + std::to_string(::getuid()) : runtime;
  std::string value;
  // No companion or an earlier version: use SpatialHub's validated alpha
  // and gap detection. A running companion can restrict this per machine.
  if (!heldSelection(dir + "/" + prefix + "@parallax", value)) return DesktopMode::Floating;
  if (value == "parallax=2") return DesktopMode::Floating;
  if (value == "parallax=1") return DesktopMode::Windows;
  return DesktopMode::Off;
}

inline GameSelection selection(const std::string &appId, long pid, const std::string &proc = "/proc",
                               const std::string &runtime = {}) {
  if (kindOf(appId) == Kind::None && !appId.empty()) return {};
  const auto lease = selectedLease(appId, commandOf(pid, proc));
  if (lease.empty()) return {};
  const auto path = (runtime.empty() ? "/run/user/" + std::to_string(::getuid()) : runtime) + "/" + lease;
  const auto dot = path.rfind('.');
  const auto prefix = path.substr(0, dot + 1);
  const auto name = path.substr(dot + 1);
  GameSelection result;
  std::string metadata;
  if (heldSelection(prefix + "@screen.follow", metadata)) {
    const bool screen = name == "@screen";
    result.following = screen;
    std::string role, id, key, extra;
    std::istringstream in(metadata.size() == 118 && metadata.compare(0, 6, "route=") == 0 ? metadata.substr(6) : "");
    if ((in >> role >> id >> key) && !(in >> extra) && (role == "G" || role == "V") &&
        (id == "S" || (id.size() <= 10 && id.find_first_not_of("0123456789") == std::string::npos)) &&
        key.size() <= 96 && key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos &&
        (screen || key == name)) {
      result.following = true;
      result.enabled = role == "G";
      result.video = role == "V";
      result.key = key;
      result.viewLease = prefix + "@screen.follow";
      if (result.enabled && id != "S" && id != "0") result.steam = id;
      if (heldSelection(prefix + "@card", metadata)) result.renderPci = renderAddress(metadata);
      if (result.enabled && heldSelection(prefix + key, metadata)) result.providerLease = prefix + key;
      return result;
    }
    if (screen) return result;
    // A KWin fullscreen app can arrive before the guest reports a match.
    // The host video profile is the fallback for a non-Steam window.
    result.video = true;
  }
  if (heldSelection(path, metadata)) {
    result.enabled = true;
    if (name != "@screen") result.key = name;
    result.video = false;
    result.providerLease = path;
    result.renderPci = renderAddress(metadata);
  } else if (heldSelection(path + ".video", metadata)) {
    result.video = true;
  }
  return result;
}

// One KWin window may show multiple consecutive guest fullscreen sessions.
// Only undo fullscreen when this instance requested it. A manual exit wins
// until the guest itself leaves fullscreen.
struct FollowWindow {
  enum class Action { None, Enter, Leave, Unconfirmed };
  static constexpr unsigned maxLeaves = 3;
  GameSelection profile;
  bool requested = false;
  bool seen = false;
  bool dismissed = false;
  unsigned leaves = 0;
  Action update(const GameSelection &next, bool full, bool mayEnter) {
    profile = next;
    if (!next.following || !next.selected()) {
      // A Wayland request only queues the state change. Keep ownership
      // until the compositor reports that this window left fullscreen.
      seen = dismissed = false;
      if (requested && full && leaves < maxLeaves) {
        ++leaves;
        return Action::Leave;
      }
      const bool failed = requested && full;
      requested = false;
      leaves = 0;
      return failed ? Action::Unconfirmed : Action::None;
    }
    if (leaves) {
      // A new guest session supersedes a pending release. A window still
      // fullscreen at this point might now belong to the user.
      requested = false;
      leaves = 0;
    }
    if (full) seen = true;
    else if (seen) {
      dismissed = true;
      requested = false;
    }
    if (!full && mayEnter && !requested && !dismissed) {
      requested = true;
      return Action::Enter;
    }
    return Action::None;
  }
};

inline bool gameDepth(const std::string &appId, long pid, const std::string &proc = "/proc",
                      const std::string &runtime = {}) {
  return selection(appId, pid, proc, runtime).enabled;
}

inline bool autoGameDepth(bool selected, bool explicitRule, bool flat) {
  return selected && !explicitRule && !flat;
}
} // namespace guestwin

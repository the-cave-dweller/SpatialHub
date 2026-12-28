/* guest_window.h — (3.5.10) the windows of Guesthouse's virtual machines, and the "vm" class a 3D session over one gets.

   Guesthouse shows a machine's screen in its own window, "Show Screen" (app id io.github.xnixy.Guesthouse.Screen; an X11
   window may have no app id, and then its command line, `guesthouse-screen MACHINE`, tells it), and the machine's programs as
   app windows (app ids `guesthouse-<machine>-<program>`, from the viewer `guesthouse-screen --app-windows MACHINE`). What is
   inside is the guest's picture: a Windows game or video that Linux cannot look into. The VM has no lens, camera or 3D
   monitor, so only Linux can give it 3D, and nothing excludes it: Guesthouse must never go into `ignore=`, which matches by
   substring and would catch the app windows and Guesthouse's own window too (the user's opt-out is
   `auto = io.github.xnixy.Guesthouse.Screen:flat`).

   The "vm" class is neither a video nor a Linux game:
   - unless the plugin identifies a video, skip the video depth network (`modelo_video`, 122 ms per map and 2.3-2.8 GB), but the image one, as with a game;
   - not a priority game: that drives the game wait, the ranking and the game profiles, all about a Linux process;
   - the controller is not the desktop mouse while the VM bridge forwards it to the machine (padGoesToGuest). The bridge sets
     setBridgeForwarding(); with no bridge, as today, it stays off and nothing changes.

   Pure but for commandOf, which reads /proc/PID/cmdline. Test: tools/test_guest_window.cpp */
#pragma once

#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

namespace guestwin {

/* Guesthouse's WINDOW_APP_ID (linux/app-core/src/screen) and the program behind it; app windows carry the prefix */
inline constexpr const char *kScreenAppId = "io.github.xnixy.Guesthouse.Screen";
inline constexpr const char *kScreenProgram = "guesthouse-screen";
inline constexpr const char *kAppWindowPrefix = "guesthouse-";
inline constexpr const char *kAppWindowsFlag = "--app-windows";

enum class Kind { None, Screen, AppWindow };

inline const char *word(Kind k) { return k == Kind::Screen ? "screen" : k == Kind::AppWindow ? "app-window" : "none"; }

inline std::string lower(std::string s) {
  for (char &c : s) c = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
  return s;
}

/* What a command line (`/proc/PID/cmdline`, NUL between words) is: `guesthouse-screen MACHINE` is a machine's screen,
   `guesthouse-screen --app-windows MACHINE` the viewer of its app windows; anything else, none */
inline Kind kindOfCommand(const std::string &cmdline) {
  std::vector<std::string> words;
  size_t at = 0;
  while (at < cmdline.size() && words.size() < 2) {
    const size_t end = cmdline.find('\0', at);
    words.push_back(cmdline.substr(at, end == std::string::npos ? std::string::npos : end - at));
    if (end == std::string::npos) break;
    at = end + 1;
  }
  if (words.size() < 2) return Kind::None;
  const std::string &program = words[0];
  const size_t slash = program.rfind('/');
  if (program.compare(slash == std::string::npos ? 0 : slash + 1, std::string::npos, kScreenProgram) != 0) return Kind::None;
  const std::string &next = words[1];
  if (next == kAppWindowsFlag) return Kind::AppWindow;
  if (next.empty() || next[0] == '-' || next.size() > 255 || next.find('/') != std::string::npos) return Kind::None;
  return Kind::Screen;
}

/* By the window's app id; the command line only decides when there is no app id (an X11 window) */
inline Kind kindOf(const std::string &appId, const std::string &cmdline = std::string()) {
  const std::string a = lower(appId);
  if (a == lower(kScreenAppId) || a == kScreenProgram) return Kind::Screen;
  const std::string prefix = kAppWindowPrefix;
  if (a.size() > prefix.size() && a.compare(0, prefix.size(), prefix) == 0) return Kind::AppWindow;
  if (!a.empty()) return Kind::None;
  return kindOfCommand(cmdline);
}

/* A process's command line, NUL between words; "" if it cannot be read. `procRoot` is /proc but in the tests */
inline std::string commandOf(long pid, const std::string &procRoot = "/proc") {
  if (pid <= 0) return {};
  FILE *f = std::fopen((procRoot + "/" + std::to_string(pid) + "/cmdline").c_str(), "rbe");
  if (!f) return {};
  char bytes[4096];
  const size_t n = std::fread(bytes, 1, sizeof bytes, f);
  std::fclose(f);
  return std::string(bytes, n);
}

/* The window's kind: /proc is read only for a window without an app id */
inline Kind kindOfWindow(const std::string &appId, long pid, const std::string &procRoot = "/proc") {
  return appId.empty() ? kindOf(std::string(), commandOf(pid, procRoot)) : kindOf(appId);
}

inline bool isGuestWindow(const std::string &appId, long pid, const std::string &procRoot = "/proc") {
  return kindOfWindow(appId, pid, procRoot) != Kind::None;
}

/* The class of what a 3D session shows, where the routes differ */
enum class Content { Video, Game, Vm };

inline const char *word(Content c) { return c == Content::Game ? "game" : c == Content::Vm ? "vm" : "video"; }

/* `linuxGame`: what the service or the viewer already decided (priorityGame, sobreJuego). A VM's window is "vm" even if
   something about its process looks like a game: the game is the guest's */
inline Content classify(bool linuxGame, Kind guest) {
  if (guest != Kind::None) return Content::Vm;
  return linuxGame ? Content::Game : Content::Video;
}

/* Only a video gets the video depth network; a window not known yet counts as a video, as before */
inline bool videoModelAllowed(bool linuxGame, Kind guest, bool selectedVideo = false) {
  return !linuxGame && (guest == Kind::None || selectedVideo);
}

/* A VM's window is never a priority game */
inline bool priorityGameAllowed(Kind guest) { return guest == Kind::None; }

/* The hook for the VM bridge (vm_pad = auto|always|off): it says here when it forwards the controller to a machine */
inline std::atomic<bool> &bridgeForwardingFlag() {
  static std::atomic<bool> on{false};
  return on;
}
inline void setBridgeForwarding(bool on) { bridgeForwardingFlag().store(on, std::memory_order_relaxed); }
inline bool bridgeForwarding() { return bridgeForwardingFlag().load(std::memory_order_relaxed); }

/* While the bridge forwards and a VM's window is in front, the controller is the machine's: not the desktop mouse */
inline bool padGoesToGuest(bool forwarding, Kind active) { return forwarding && active != Kind::None; }

/* The same for the window in front; /proc is not looked at while nothing forwards */
inline bool padGoesToGuest(const std::string &appId, long pid) {
  return bridgeForwarding() && padGoesToGuest(true, kindOfWindow(appId, pid));
}

}  // namespace guestwin

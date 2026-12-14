/* wm.cpp — (Windows, M8 of docs/PORT-WINDOWS.md) wm.h's window watcher on Win32: the desktop's top-level windows (EnumWindows),
   each with its process, title, place, states and an id that is its handle as a number (what `spatialhub capture3d --uuid` takes).

   The app id is the executable's name without «.exe», except for a game installed by Steam, which gets Linux's Proton id
   «steam_app_<appid>» (its executable lies in a library's steamapps\common\<installdir>, whose appmanifest names the appid): the
   panel and the hub find a game's settings by that id on both systems. A window's states are read from Windows: active (the
   foreground one), minimized, maximized, full screen (borderless and covering its monitor), kept above (topmost), out of the task
   bar (a tool window), and out of captures (its display affinity). Nothing is watched: each call enumerates afresh, so the
   event functions only answer. excludeOwnFromCapture sets WDA_EXCLUDEFROMCAPTURE on this process's windows (Windows 10 2004 and
   later), the same exclusion KWin's excludeFromCapture gives on Linux. */
#include "wm.h"

#include "pad_window_frame.h"
#include "windows/displays.h"
#include "../capa/anticheat.h"

#include <windows.h>
#include <dwmapi.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <mutex>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "dwmapi.lib")

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

const char *WindowInfo::stateName(uint32_t s) {
  switch (s) {
    case Active: return "active";
    case Minimized: return "minimized";
    case Maximized: return "maximized";
    case Fullscreen: return "full screen";
    case KeepAbove: return "above";
    case KeepBelow: return "below";
    case OnAllDesktops: return "all desktops";
    case DemandsAttention: return "demands attention";
    case SkipTaskbar: return "no task bar";
    case ExcludeFromCapture: return "excluded from capture";
    default: return nullptr;
  }
}

std::string WindowInfo::stateList(uint32_t s) {
  static const uint32_t kAll[] = {Active, Minimized, Maximized, Fullscreen, KeepAbove, KeepBelow, OnAllDesktops, DemandsAttention, SkipTaskbar,
                                  ExcludeFromCapture};
  std::string out;
  for (uint32_t f : kAll)
    if (s & f) out += (out.empty() ? "" : ", ") + std::string(stateName(f));
  return out.empty() ? "none" : out;
}

namespace {

std::string narrow(const std::wstring &w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)(n > 0 ? n : 0), '\0');
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

std::string idOf(HWND h) { return std::to_string((unsigned long long)(uintptr_t)h); }
HWND handleOf(const std::string &uuid) {
  if (uuid.empty() || uuid.find_first_not_of("0123456789") != std::string::npos) return nullptr;
  return (HWND)(uintptr_t)std::strtoull(uuid.c_str(), nullptr, 10);
}

/* a process's executable path, and its app id (cached by process: a game's id costs a look at Steam's manifests) */
struct ProcessIds {
  std::mutex m;
  std::map<DWORD, std::pair<ULONGLONG, std::string>> byPid;   /* pid -> (its start, app id) */
};
ProcessIds &processIds() {
  static ProcessIds p;
  return p;
}
std::string appIdOf(DWORD pid) {
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!h) return {};
  FILETIME created{}, exited{}, kernel{}, user{};
  GetProcessTimes(h, &created, &exited, &kernel, &user);
  const ULONGLONG start = ((ULONGLONG)created.dwHighDateTime << 32) | created.dwLowDateTime;
  {
    std::lock_guard<std::mutex> lock(processIds().m);
    if (const auto it = processIds().byPid.find(pid); it != processIds().byPid.end() && it->second.first == start) {
      CloseHandle(h);
      return it->second.second;
    }
  }
  wchar_t buf[MAX_PATH * 2];
  DWORD n = (DWORD)(sizeof buf / sizeof buf[0]);
  std::string id;
  if (QueryFullProcessImageNameW(h, 0, buf, &n) && n > 0) {
    const std::filesystem::path exe(std::wstring(buf, n));
    std::string stem = exe.stem().u8string();
    for (char &c : stem) c = (char)std::tolower((unsigned char)c);
    id = stem;
    /* a Steam game: steamapps\common\<installdir>\...\game.exe */
    std::filesystem::path dir = exe.parent_path();
    for (int up = 0; up < 8 && dir.has_parent_path() && dir != dir.parent_path(); up++, dir = dir.parent_path()) {
      const std::filesystem::path common = dir.parent_path();
      std::string lowCommon = common.filename().u8string(), lowSteamapps = common.parent_path().filename().u8string();
      for (char &c : lowCommon) c = (char)std::tolower((unsigned char)c);
      for (char &c : lowSteamapps) c = (char)std::tolower((unsigned char)c);
      if (lowCommon == "common" && lowSteamapps == "steamapps") {
        const std::string appid = anticheat::steamAppidOfInstallDir(common.parent_path(), dir.filename().u8string());
        if (!appid.empty()) id = "steam_app_" + appid;
        break;
      }
    }
  }
  CloseHandle(h);
  std::lock_guard<std::mutex> lock(processIds().m);
  processIds().byPid[pid] = {start, id};
  return id;
}

bool cloaked(HWND h) {
  DWORD c = 0;
  return SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &c, sizeof c)) && c != 0;
}

WindowInfo infoOf(HWND h, HWND foreground) {
  WindowInfo w;
  w.uuid = idOf(h);
  w.id = (uint32_t)(uintptr_t)h;
  wchar_t title[512];
  const int n = GetWindowTextW(h, title, (int)(sizeof title / sizeof title[0]));
  w.title = narrow(std::wstring(title, n > 0 ? (size_t)n : 0));
  DWORD pid = 0;
  GetWindowThreadProcessId(h, &pid);
  w.pid = pid;
  w.appId = appIdOf(pid);
  RECT r{};
  if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r);
  w.x = r.left, w.y = r.top, w.w = (uint32_t)std::max<LONG>(0, r.right - r.left), w.h = (uint32_t)std::max<LONG>(0, r.bottom - r.top);
  RECT c{};
  GetClientRect(h, &c);
  POINT o{0, 0};
  ClientToScreen(h, &o);
  w.client = {o.x, o.y, (uint32_t)c.right, (uint32_t)c.bottom};
  const LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE), ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
  uint32_t s = WindowInfo::Closeable | WindowInfo::Movable;
  if (h == foreground) s |= WindowInfo::Active;
  if (IsIconic(h)) s |= WindowInfo::Minimized;
  if (IsZoomed(h)) s |= WindowInfo::Maximized;
  if (ex & WS_EX_TOPMOST) s |= WindowInfo::KeepAbove;
  if (ex & WS_EX_TOOLWINDOW) s |= WindowInfo::SkipTaskbar;
  if (style & WS_THICKFRAME) s |= WindowInfo::Resizable;
  DWORD affinity = 0;
  if (GetWindowDisplayAffinity(h, &affinity) && affinity == WDA_EXCLUDEFROMCAPTURE) s |= WindowInfo::ExcludeFromCapture;
  if (!IsIconic(h) && !(style & WS_CAPTION)) {   /* full screen: no caption and its monitor covered */
    MONITORINFO mi{sizeof mi};
    if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi) && r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top &&
        r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom)
      s |= WindowInfo::Fullscreen;
  }
  w.states = s;
  w.mapped = IsWindowVisible(h) != 0;
  return w;
}

/* the desktop's windows a user sees, top first */
std::vector<WindowInfo> enumerate() {
  struct Ctx {
    std::vector<WindowInfo> out;
    HWND foreground;
  } ctx{{}, GetForegroundWindow()};
  EnumWindows(
      [](HWND h, LPARAM l) -> BOOL {
        Ctx &c = *(Ctx *)l;
        if (!IsWindowVisible(h) || cloaked(h) || GetWindow(h, GW_OWNER) != nullptr) return TRUE;
        if (GetWindowTextLengthW(h) == 0 && !(GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_APPWINDOW)) return TRUE;
        c.out.push_back(infoOf(h, c.foreground));
        return TRUE;
      },
      (LPARAM)&ctx);
  return ctx.out;
}

}  // namespace

struct WindowMonitor::Impl {
  bool open = false;
  std::function<void()> onChange;
  std::function<void(const WindowInfo &)> onGeometryChange;
};

WindowMonitor::WindowMonitor() : d(new Impl) {}
WindowMonitor::~WindowMonitor() = default;
bool WindowMonitor::open(std::string *) { return d->open = true; }
bool WindowMonitor::openOnDisplay(const char *, std::string *err) { return open(err); }
bool WindowMonitor::available() const { return d->open; }
int WindowMonitor::fd() const { return -1; }
int WindowMonitor::dispatchPending() { return 0; }
int WindowMonitor::waitAndDispatch(int timeoutMs) {
  if (timeoutMs > 0) Sleep((DWORD)std::min(timeoutMs, 50));
  return 0;
}
void WindowMonitor::flush() const {}
void WindowMonitor::settle(int, int) {}
void WindowMonitor::sincroniza() {}
std::vector<WindowInfo> WindowMonitor::windows() const { return enumerate(); }
bool WindowMonitor::find(const std::string &uuid, WindowInfo &out) const {
  HWND h = handleOf(uuid);
  if (!h || !IsWindow(h)) return false;
  out = infoOf(h, GetForegroundWindow());
  return true;
}
bool WindowMonitor::fullscreenCandidate(WindowInfo &out, const std::vector<std::string> &ignoreAppIds) const {
  const DWORD self = GetCurrentProcessId();
  for (const WindowInfo &w : enumerate()) {
    if (!w.usable() || w.pid == self) continue;
    if (std::find(ignoreAppIds.begin(), ignoreAppIds.end(), w.appId) != ignoreAppIds.end()) continue;
    out = w;
    return true;
  }
  return false;
}
bool WindowMonitor::setState(const std::string &uuid, uint32_t flags, bool on, std::string *err) {
  HWND h = handleOf(uuid);
  if (!h || !IsWindow(h)) {
    if (err) *err = "no such window";
    return false;
  }
  bool done = false;
  if (flags & WindowInfo::Minimized) done = ShowWindow(h, on ? SW_MINIMIZE : SW_RESTORE) || true;
  if (flags & WindowInfo::Maximized) done = ShowWindow(h, on ? SW_MAXIMIZE : SW_RESTORE) || true;
  if (flags & WindowInfo::KeepAbove) done = SetWindowPos(h, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE) != 0;
  if ((flags & WindowInfo::Active) && on) done = SetForegroundWindow(h) != 0;
  if (flags & WindowInfo::ExcludeFromCapture) done = SetWindowDisplayAffinity(h, on ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE) != 0;
  if (!done && err) *err = "Windows has no such order for another program's window";
  return done;
}
bool WindowMonitor::close(const std::string &uuid, std::string *err) {
  HWND h = handleOf(uuid);
  if (!h || !IsWindow(h)) {
    if (err) *err = "no such window";
    return false;
  }
  return PostMessageW(h, WM_CLOSE, 0, 0) != 0;
}
bool WindowMonitor::placeWindow(const WindowInfo &original, const padframe::Rect &destination) {
  HWND h = handleOf(original.uuid);
  if (!h || !IsWindow(h) || destination.w <= 0 || destination.h <= 0) return false;
  if (IsZoomed(h)) ShowWindow(h, SW_RESTORE);
  return SetWindowPos(h, nullptr, destination.x, destination.y, destination.w, destination.h, SWP_NOZORDER | SWP_NOACTIVATE) != 0;
}
bool WindowMonitor::showDesktop() { return false; }
int WindowMonitor::windowType(const std::string &) const { return -1; }
bool WindowMonitor::sendToOutput(const std::string &uuid, const std::string &outputName, std::string *err) {
  HWND h = handleOf(uuid);
  if (!h || !IsWindow(h)) {
    if (err) *err = "no such window";
    return false;
  }
  for (const windisplays::Display &m : windisplays::list())
    if (m.connector == outputName) {
      RECT r{};
      GetWindowRect(h, &r);
      return SetWindowPos(h, nullptr, m.x, m.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE) != 0;
    }
  if (err) *err = "no monitor called " + outputName;
  return false;
}
std::vector<std::string> WindowMonitor::outputNames() const {
  std::vector<std::string> out;
  for (const windisplays::Display &m : windisplays::list()) out.push_back(m.connector);
  return out;
}
std::vector<WindowMonitor::Salida> WindowMonitor::outputs() const {
  std::vector<Salida> out;
  for (const windisplays::Display &m : windisplays::list()) {
    Salida s;
    s.name = m.connector, s.x = m.x, s.y = m.y, s.w = m.w, s.h = m.h, s.pw = m.w, s.ph = m.h;
    out.push_back(s);
  }
  return out;
}
const std::string &WindowMonitor::desktopViewerAt(uint32_t, const Salida &) const {
  static const std::string none;
  return none;
}
void WindowMonitor::stackCapturedPadFrame(const std::string &) {}
bool WindowMonitor::excludeOwnFromCapture(bool on) {
  struct Ctx {
    DWORD pid;
    bool on, any;
  } ctx{GetCurrentProcessId(), on, false};
  EnumWindows(
      [](HWND h, LPARAM l) -> BOOL {
        Ctx &c = *(Ctx *)l;
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid == c.pid && SetWindowDisplayAffinity(h, c.on ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE)) c.any = true;
        return TRUE;
      },
      (LPARAM)&ctx);
  return ctx.any;
}
double WindowMonitor::refreshHz(const std::string &outputName) const {
  for (const windisplays::Display &m : windisplays::list())
    if (m.connector == outputName) return m.refreshHz;
  return 0.0;
}
bool WindowMonitor::stackingOrder(std::vector<std::string> *uuids, std::string *) {
  if (!uuids) return false;
  uuids->clear();
  std::vector<WindowInfo> all = enumerate();
  for (auto it = all.rbegin(); it != all.rend(); ++it) uuids->push_back(it->uuid);   /* bottom first, as KWin lists it */
  return true;
}
bool WindowMonitor::requestStackingOrder() { return true; }
bool WindowMonitor::takeStackingOrder(std::vector<std::string> &uuids) { return stackingOrder(&uuids); }
void WindowMonitor::setOnChange(std::function<void()> fn, bool) { d->onChange = std::move(fn); }
void WindowMonitor::setOnGeometryChange(std::function<void(const WindowInfo &)> fn) { d->onGeometryChange = std::move(fn); }
bool WindowMonitor::takeGeometryChanged() { return false; }

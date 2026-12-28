/* Window watcher for the KDE compositor (org_kde_plasma_window_management).
   It gives the list of windows with app_id, title, pid and states (including `fullscreen`) and the uuid the window capture
   uses later. Wayland does not let one look at another app's pixels, but it does let one ask for the windows' state if the
   compositor offers this protocol (KWin does). */
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace padframe { struct Rect; }

struct WindowInfo {
  uint32_t id = 0;
  std::string uuid;
  std::string appId;
  std::string title;
  uint32_t states = 0;
  uint32_t pid = 0;
  int x = 0, y = 0;
  uint32_t w = 0, h = 0;
  bool mapped = true;
  struct ClientGeometry {
    int x = 0, y = 0;
    uint32_t w = 0, h = 0;
  } client;

  enum State {
    Active = 0x1,
    Minimized = 0x2,
    Maximized = 0x4,
    Fullscreen = 0x8,
    KeepAbove = 0x10,
    KeepBelow = 0x20,
    OnAllDesktops = 0x40,
    DemandsAttention = 0x80,
    Closeable = 0x100,
    SkipTaskbar = 0x1000,
    Movable = 0x8000,
    Resizable = 0x10000,
    SkipSwitcher = 0x40000,
    ExcludeFromCapture = 0x200000
  };

  bool fullscreen() const { return (states & Fullscreen) != 0; }
  bool active() const { return (states & Active) != 0; }
  bool minimized() const { return (states & Minimized) != 0; }
  bool usable() const { return mapped && fullscreen() && !minimized(); }
  /* Whether the two frames share any point. A window that only straddles another one's output (its centre on the next
     monitor) still overlaps it. */
  bool overlaps(const WindowInfo &o) const {
    return w && h && o.w && o.h && (int64_t)x < (int64_t)o.x + o.w && (int64_t)o.x < (int64_t)x + w &&
           (int64_t)y < (int64_t)o.y + o.h && (int64_t)o.y < (int64_t)y + h;
  }
  static const char *stateName(uint32_t s);
  /* Readable list of the active states, for `ctl windows`. */
  static std::string stateList(uint32_t s);
};

class WindowMonitor {
public:
  static constexpr unsigned kMinimumKwinProtocolVersion = 13;

  WindowMonitor();
  ~WindowMonitor();
  WindowMonitor(const WindowMonitor &) = delete;
  WindowMonitor &operator=(const WindowMonitor &) = delete;

  /* Connects to the compositor and binds the window manager. Returns false if the compositor does not offer the protocol
     (everything else in the service can keep using `spatialhub play`). */
  bool open(std::string *err = nullptr);
  bool openOnDisplay(const char *display, std::string *err = nullptr);
  bool available() const;

  /* Descriptor to watch with poll() and the way to move the event machine. */
  int fd() const;
  int dispatchPending();
  /* Waits a little for events to arrive (for single-pass mode). */
  int waitAndDispatch(int timeoutMs);
  void flush() const;
  /* Pumps events until the compositor goes quiet (each window's details arrive in successive rounds: without this the
     list comes out empty). */
  void settle(int quietMs = 150, int maxRounds = 30);
  /* (v1.16) one more round trip with the compositor: each window's data (its app, whether it is active) arrives one round
     after the list. Without settle's fixed wait (at least `quietMs`) */
  void sincroniza();

  std::vector<WindowInfo> windows() const;
  bool find(const std::string &uuid, WindowInfo &out) const;
  /* Full screen candidate that is not a window of ours. */
  bool fullscreenCandidate(WindowInfo &out, const std::vector<std::string> &ignoreAppIds) const;

  /* Order to the compositor about a window: change a state (Fullscreen, Maximized, KeepAbove…) or close it. Useful to
     leave the video full screen before the session and to remove a test window without killing the application. */
  bool setState(const std::string &uuid, uint32_t flags, bool on, std::string *err = nullptr);
  bool close(const std::string &uuid, std::string *err = nullptr);
  bool placeWindow(const WindowInfo &original, const padframe::Rect &destination);
  bool showDesktop();
  int windowType(const std::string &uuid) const;   // KWin's NETWM window type, or -1 if unavailable.

  /* Moves a window to the output given by name ("DP-4"). Without this KWin returns the minimised window wherever it
     likes, and the weave needs THAT output pixel by pixel. */
  bool sendToOutput(const std::string &uuid, const std::string &outputName, std::string *err = nullptr);
  /* Names of the outputs the compositor offers, in registry order. */
  std::vector<std::string> outputNames() const;

  /* Output with its position and logical size in the compositor's global space. Used to know whether a window (which
     KWin reports in the same metrics) is on the panel's screen. */
  struct Salida {
    std::string name;
    int x = 0, y = 0;
    int w = 0, h = 0;
    int pw = 0, ph = 0;   /* in its own pixels, as it is turned; 0 = not said */
    bool coveredByDesktopViewer(const WindowInfo &window, uint32_t viewerPid) const {
      constexpr auto required = WindowInfo::ExcludeFromCapture | WindowInfo::KeepAbove;
      return viewerPid && window.pid == viewerPid && window.mapped && !window.minimized() &&
             (window.states & required) == required && window.x == x && window.y == y &&
             w > 0 && h > 0 && window.w == (uint32_t)w && window.h == (uint32_t)h;
    }
  };
  std::vector<Salida> outputs() const;
  // The mapped desktop viewer covering this output, or an empty ID. Valid until the next window event.
  const std::string &desktopViewerAt(uint32_t pid, const Salida &output) const;
  static void stackCapturedPadFrame(const std::string &viewer);
  static void excludePadGuide(int width, int height);
  /* (3.0.42) this process's own surfaces (the controller wheel's layer, the panel) kept out of the screen captures, or let back in: the
     Full 3D viewer captured the wheel with the desktop and showed that copy, a moment late and with relief, behind the real one */
  static bool excludeOwnFromCapture(bool on);
  double refreshHz(const std::string &outputName) const;

  /* The compositor's stacking order: asks for the list and waits for the `done`. Used to really check whether the viewer
     ended up above the video (there is no way to "activate" a window). */
  bool stackingOrder(std::vector<std::string> *uuids, std::string *err = nullptr);
  // Nonblocking variant for the Full 3D layout worker. Dispatch normally while waiting for the reply.
  bool requestStackingOrder();
  bool takeStackingOrder(std::vector<std::string> &uuids);

  /* Layout watchers also need stacking and window state changes. Geometry is consumed separately so a drag need not re-query the order. */
  void setOnChange(std::function<void()> fn, bool watchLayout = false);
  void setOnGeometryChange(std::function<void(const WindowInfo &)> fn);
  bool takeGeometryChanged();

  const std::string &lastError() const { return err_; }

private:
  struct Impl;
  std::unique_ptr<Impl> d;
  std::string err_;
};

/* teclado.cpp — the controller's on-screen keyboard as KWin's input method (see teclado.h): the process KWin starts, its panel, what it writes,
   and the service's end of the socket */
#include "teclado.h"
#include "marca.h"
#include "util.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <memory>
#include <poll.h>
#include <csignal>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

namespace {

double nowSec() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

}  // namespace

std::string keyboardSocketPath() {
  const char *x = std::getenv("XDG_RUNTIME_DIR");
  return x && *x ? std::string(x) + "/odysseyvk-teclado.sock" : std::string();
}

/* ---- the service's end ---------------------------------------------------------------------------------------------------------------- */

KeyboardLink::~KeyboardLink() { drop(); }

void KeyboardLink::drop() {
  if (fd_ >= 0) ::close(fd_);
  fd_ = -1;
  shown_ = field_ = false;
  lead_ = -1;
}

void KeyboardLink::send(const std::string &m) {
  if (fd_ < 0) return;
  if (::send(fd_, m.data(), m.size(), MSG_NOSIGNAL | MSG_DONTWAIT) < 0 && errno != EAGAIN) drop();
}

void KeyboardLink::step(double now) {
  if (fd_ < 0) {
    if (now - tried_ < 2.0) return;
    tried_ = now;
    const std::string path = keyboardSocketPath();
    if (path.empty() || path.size() >= sizeof(sockaddr_un::sun_path)) return;
    const int fd = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return;
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::memcpy(a.sun_path, path.c_str(), path.size() + 1);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0) {
      ::close(fd);
      return;
    }
    fd_ = fd;
    std::printf("[teclado] the on-screen keyboard is there: Y brings it\n");
    std::fflush(stdout);
  }
  char b[256];
  for (;;) {
    const ssize_t n = ::recv(fd_, b, sizeof b - 1, MSG_DONTWAIT);
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
      std::printf("[teclado] the on-screen keyboard went away\n");
      std::fflush(stdout);
      drop();
      return;
    }
    if (n < 0) return;
    b[n] = 0;
    int shown = 0, field = 0;
    if (std::sscanf(b, "state %d %d", &shown, &field) == 2) shown_ = shown != 0, field_ = field != 0;
  }
}

void KeyboardLink::lead(bool on) {
  if (fd_ < 0 || lead_ == (on ? 1 : 0)) return;
  lead_ = on ? 1 : 0;
  send(on ? "lead 1" : "lead 0");
}

void KeyboardLink::pad(const char *button, char kind) {
  if (fd_ < 0) return;
  send(std::string("pad ") + button + " " + kind);
}

/* ---- kwinrc ---------------------------------------------------------------------------------------------------------------------------- */

namespace {

std::string run(const std::string &cmd) {
  std::string out;
  if (FILE *p = ::popen(cmd.c_str(), "r")) {
    char b[512];
    while (std::fgets(b, sizeof b, p)) out += b;
    ::pclose(p);
  }
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
  return out;
}

std::string quoted(const std::string &s) {
  std::string q = "'";
  for (char c : s) q += c == '\'' ? std::string("'\\''") : std::string(1, c);
  return q + "'";
}

std::string readFile(const std::string &path) {
  std::string have;
  if (FILE *f = std::fopen(path.c_str(), "re")) {
    char b[512];
    size_t n;
    while ((n = std::fread(b, 1, sizeof b, f)) > 0) have.append(b, n);
    std::fclose(f);
  }
  return have;
}

void setInputMethod(const std::string &value) {
  if (value.empty()) run("kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod --delete 2>/dev/null");
  else run("kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod " + quoted(value) + " 2>/dev/null");
}

}  // namespace

std::string keyboardRegister(bool on, bool replace) {
  const std::string mine = keyboardDesktopPath(), kept = rutaEstadoOdyssey("teclado-anterior");
  const int was = keyboardRegistered();
  if (!on) {
    if (was != 1) return "";
    /* the one there was before ours, if ours replaced it */
    std::string before = readFile(kept);
    while (!before.empty() && (before.back() == '\n' || before.back() == '\r')) before.pop_back();
    setInputMethod(before);
    ::unlink(kept.c_str());
    return before.empty() ? "the on-screen keyboard is no longer KWin's input method"
                          : "the on-screen keyboard is no longer KWin's input method: " + before + " again";
  }
  if (was == 2 && !replace) return "";
  if (was == 2) {
    const std::string other = run("kreadconfig6 --file kwinrc --group Wayland --key InputMethod 2>/dev/null");
    if (FILE *f = std::fopen(kept.c_str(), "we")) std::fprintf(f, "%s\n", other.c_str()), std::fclose(f);
  }
  /* its .desktop, pointing at this very binary (an update may move it): KWin reads its Exec; System Settings lists it among the virtual
     keyboards because of X-KDE-Wayland-VirtualKeyboard */
  // The protocol argument makes KWin reload a keyboard process left running by an older build.
  const std::string want = "[Desktop Entry]\nType=Application\nName=SpatialHub\nComment=On-screen keyboard for the controller\nExec=" +
                           rutaProgramaPrincipal() + " keyboard --protocol=2\nIcon=input-keyboard-virtual\nNoDisplay=true\nX-KDE-Wayland-VirtualKeyboard=true\n";
  bool wrote = false;
  if (readFile(mine) != want) {
    ::mkdir(mine.substr(0, mine.rfind('/')).c_str(), 0755);
    if (FILE *f = std::fopen(mine.c_str(), "we")) std::fwrite(want.data(), 1, want.size(), f), std::fclose(f), wrote = true;
  }
  if (was == 1 && !wrote) return "";
  /* KWin reads it again when it is told (KConfigWatcher), and a value that does not change says nothing: when it was ours already (a new
     Exec), it goes out first */
  if (was == 1) setInputMethod("");
  setInputMethod(mine);
  return keyboardRegistered() == 1 ? "the on-screen keyboard is KWin's input method (" + mine + ")"
                                   : "could not put the on-screen keyboard in kwinrc (kwriteconfig6?)";
}

/* ---- the input method ------------------------------------------------------------------------------------------------------------------ */

#ifdef HAVE_INPUT_METHOD
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <wayland-client.h>

#include "input-method-unstable-v1-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"
#ifdef HAVE_FRACTIONAL_SCALE
#include "fractional-scale-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#endif
#include "ajuste.h"
#include "idioma.h"
#include "pad_keyboard_hud.h"
#include "preferencias.h"
#include "vkui.h"
#ifdef HAVE_SDBUS
#include "bususuario.h"
#endif

namespace {

FILE *g_log = nullptr;
/* KWin ends its input method with SIGTERM (MEASURED on Rodolfo's desktop: the socket stayed in XDG_RUNTIME_DIR): it goes on the way out */
char g_socketPath[sizeof(sockaddr_un::sun_path)] = {0};
void onTerm(int) {
  if (g_socketPath[0]) ::unlink(g_socketPath);
  ::_exit(0);
}

void note(const char *fmt, ...) {
  char b[512];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  struct timespec ts {};
  clock_gettime(CLOCK_REALTIME, &ts);
  /* stderr: KWin passes it on to its log; stdout is a pipe nobody reads (it would fill up and stop the keyboard) */
  std::fprintf(g_log ? g_log : stderr, "%ld.%03ld [teclado] %s\n", (long)ts.tv_sec, ts.tv_nsec / 1000000, b);
  std::fflush(g_log ? g_log : stderr);
}

/* content hints and purposes of text-input (zwp_text_input_v1's numbers, which KWin passes on) */
constexpr uint32_t kHintAutoCaps = 0x4, kHintLatin = 0x100;
constexpr uint32_t kPurposeDigits = 2, kPurposeNumber = 3, kPurposePhone = 4;

struct Output {
  wl_output *obj = nullptr;
  uint32_t name = 0;
  std::string connector;
  zxdg_output_v1 *xdg = nullptr;
  int lw = 0, lh = 0;   /* logical size (xdg_output) */
  int pw = 0, ph = 0;   /* its mode, in pixels */
  int scale = 1;
};

struct Buffer {
  wl_buffer *buf = nullptr;
  void *map = nullptr;
  size_t size = 0;
  int w = 0, h = 0;
  bool busy = false;
};

struct Kb {
  wl_display *dpy = nullptr;
  wl_compositor *comp = nullptr;
  uint32_t compVersion = 1;
  wl_shm *shm = nullptr;
  wl_seat *seat = nullptr;
  wl_pointer *pointer = nullptr;
  wl_touch *touch = nullptr;
  zwp_input_method_v1 *im = nullptr;
  zwp_input_panel_v1 *panel = nullptr;
  zxdg_output_manager_v1 *xdgMgr = nullptr;
#ifdef HAVE_FRACTIONAL_SCALE
  wp_fractional_scale_manager_v1 *fracMgr = nullptr;
  wp_viewporter *viewporter = nullptr;
  wp_fractional_scale_v1 *frac = nullptr;
  wp_viewport *viewport = nullptr;
#endif
  std::vector<std::unique_ptr<Output>> outs;
  Output *on = nullptr;   /* the screen the panel is on */

  /* the text field KWin gives (or the one forced with Y, in a program without them: KWin types its keys) */
  zwp_input_method_context_v1 *ctx = nullptr;
  uint32_t serial = 0, hint = 0, purpose = 0;
  std::string before;   /* the field's text before the cursor */
  bool field = false;
  padkb::FieldClick fieldClick;
  bool manuallyHidden = false;
  bool recheck = false;   /* another field while it is up: KWin is asked again to show it (it hides it when a field goes) */
  /* a program with text fields of its own (text-input), which tells KWin where its cursor is. Without them (a game, a program of
     XWayland's, Y with no field) KWin types keys for it and says so with the content type «latin, normal» alone (MEASURED in the separate
     KWin, and so in inputmethod.cpp's adoptInputMethodContext): then always at the foot */
  bool textInfo = false;

  /* the panel */
  wl_surface *surf = nullptr;
  zwp_input_panel_surface_v1 *psurf = nullptr;
  wl_callback *frameCb = nullptr;
  bool shown = false, dirty = false;
  /* Where (Rodolfo: «recuerda medir donde poner el teclado en base a la casilla de texto, o desplazar hacia arriba la casilla mientras
     se escribe»), `teclado_lugar` in serve.conf (the Mando tile's menu):
     · `abajo` (from the factory): at the foot of the screen, as KWin's toplevel panel, and KWin moves the window up (or shortens it) so that
       it is not under it, as on a phone; one at full screen it does not touch, and the keyboard goes over it (KWin's overlay layer, above
       the full screen ones);
     · `campo`: next to the field, as KWin's overlay panel, which KWin puts under the line being written (above it if it does not fit) and
       moves with the cursor (inputpanelv1window.cpp, resetPosition). It takes the panel's left edge from the cursor, so the surface is as
       wide as the screen and transparent, with the keyboard in its middle and only that taking clicks. It depends on the cursor's rectangle
       the program gives: MEASURED on Rodolfo's desktop, in his browser on GitHub, right 2 of 5 times, 1 over the field and 1 off the screen
       (with GitHub's filter list open). Hence at the foot from the factory */
  bool overlay = false;
  float surfW = 0.0f, surfH = 0.0f, offX = 0.0f, offY = 0.0f;
  double scale = 1.0;
  Buffer bufs[3];
  Hud hud;
  int lang = -1;
  std::unique_ptr<padkb::Board> board;
  padkb::Geometry geo;
  std::vector<float> acum;

  /* timers (seconds of the steady clock; < 0, none) */
  double showAt = -1.0, hideAt = -1.0, litUntil = -1.0, repeatAt = -1.0;
  /* hidden already, its surface stays until this moment so that it is seen going */
  double removeAt = -1.0;
  /* when to look again whether the circular launcher is open: the keyboard fades and takes no input while it is */
  double launcherLookAt = 0.0;
  /* (the tests) ODYSSEYVK_TECLADO_FOTO=DIR: a screenshot (spectacle) a moment after it comes out, to see where KWin put it */
  double photoAt = -1.0;
  int photos = 0;
  /* the key held (by A, the mouse or a finger), since when, and whether it already wrote its other letter */
  int heldKey = -1, heldBy = 0;
  double heldAt = 0.0;
  bool heldDone = false;
  int lit = -1, under = -1;
  bool hideUnder = false;
  float px = -1.0f, py = -1.0f;
  int32_t touchId = -1;
  bool autoShift = false;

  /* the service */
  int listenFd = -1, svcFd = -1;
  bool lead = false;
  std::string accentOutput;
  double accentReadAt = -10.0;
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
#endif

  /* ---- the screen and the size ---- */
  const Output *screen() const {
    if (on) return on;
    for (const auto &o : outs)
      if (o->lw > 0) return o.get();
    return outs.empty() ? nullptr : outs.front().get();
  }
  void updateAccent(double now) {
    if (!surf) return;
    const auto *where = screen();
    const std::string output = where ? where->connector : std::string{};
    if (output == accentOutput && now - accentReadAt < 1.0) return;
    accentOutput = output;
    accentReadAt = now;
    const auto hub = ajuste::leerEstadoHub();
    const auto pid = hub.find("runtime_viewer_pid"), output3d = hub.find("pantalla");
    const auto conf = ajuste::leerServeConf();
    const auto fast = conf.find("exp_sin_red");
    const bool performance = fast != conf.end() && (fast->second == "si" || fast->second == "suelo" || fast->second == "imagen");
    const auto accent = marca::accentForOutput(output, output3d == hub.end() ? "" : output3d->second,
        performance, rutaEstadoOdyssey("acento-cursor"), pid == hub.end() ? -1 : std::strtol(pid->second.c_str(), nullptr, 10));
    if (hud.state().controllerAccent != accent) hud.state().controllerAccent = accent, dirty = true;
  }
  void layout() {
    const Output *o = screen();
    float w = 1920.0f, h = 1080.0f;
    if (o && o->lw > 0) w = (float)o->lw, h = (float)o->lh;
    else if (o && o->pw > 0) w = (float)o->pw / (float)std::max(1, o->scale), h = (float)o->ph / (float)std::max(1, o->scale);
    const padkb::Geometry g = padkb::geometryFor(w, h, board && board->page() == padkb::Cyrillic);
    const float sw = overlay ? std::max(g.w, std::round(w)) : g.w, sh = overlay ? g.h + 8.0f : g.h;
    if (g.w != geo.w || g.h != geo.h || sw != surfW || sh != surfH) {
      geo = g, surfW = sw, surfH = sh, dirty = true;
      offX = std::round((surfW - geo.w) * 0.5f), offY = overlay ? 4.0f : 0.0f;
    }
  }
  /* serve.conf's `teclado_lugar`: next to the field, or (anything else) at the foot */
  static bool nextToField() {
    const auto conf = ajuste::leerServeConf();
    const auto it = conf.find("teclado_lugar");
    return it != conf.end() && it->second == "campo";
  }

  /* ---- talking to KWin ---- */
  /* KWin shows its input panel only when it is allowed: with a touch screen, or when asked (the systray's button, or this) */
  void forceActivate() {
    if (g_log) note("forceActivate");
#ifdef HAVE_SDBUS
    if (!bus && abrirBusUsuario(&bus) < 0) {
      bus = nullptr;
      note("no user bus: KWin is not asked to show the keyboard");
      return;
    }
    sd_bus_message *m = nullptr, *r = nullptr;
    sd_bus_error e = SD_BUS_ERROR_NULL;
    int rc = sd_bus_message_new_method_call(bus, &m, "org.kde.KWin", "/VirtualKeyboard", "org.kde.kwin.VirtualKeyboard", "forceActivate");
    if (rc >= 0) rc = sd_bus_call(bus, m, 2000000, &e, &r);
    if (rc < 0) {
      note("KWin's forceActivate: %s", e.message ? e.message : std::strerror(-rc));
      sd_bus_flush_close_unref(bus);
      bus = nullptr;
    }
    sd_bus_error_free(&e);
    if (m) sd_bus_message_unref(m);
    if (r) sd_bus_message_unref(r);
#endif
  }

  void tellService() {
    if (svcFd < 0) return;
    char b[32];
    const int n = std::snprintf(b, sizeof b, "state %d %d", shown ? 1 : 0, field ? 1 : 0);
    if (::send(svcFd, b, (size_t)n, MSG_NOSIGNAL | MSG_DONTWAIT) < 0 && errno != EAGAIN) ::close(svcFd), svcFd = -1;
  }

  /* ---- the panel ---- */
  void language() {
    const int l = idioma::cargar();
    if (l == lang && board) return;
    lang = l;
    const char *code = idioma::codigo(l);
    board = std::make_unique<padkb::Board>(code && !std::strcmp(code, "ru"));
    std::string e;
    if (!hud.buildAtlas(&e)) note("the keyboard comes out without letters: %s", e.c_str());
  }

  void show() {
    if (!panel || !comp || !shm || outs.empty()) return;
    language();
    const bool next = field && textInfo && nextToField();
    if (surf && next != overlay) remove();   /* from the foot to next to the field, or the other way round */
    overlay = next;
    /* KWin shows its panel at the foot only when allowed (a touch screen, or this), and Y with no field needs it to give a context (it types
       the keys); the one next to the field it shows by itself */
    if (!overlay || !ctx) forceActivate();
    removeAt = -1.0;
    launcherLookAt = 0.0;
    hud.state().padKbClosing = false;
    // The interface's transitions, as the panel has them set.
    hud.animaciones(prefs::leer().animaciones && !entornoOdyssey("ODYSSEYVK_SIN_ANIMACIONES"));
    if (!surf) {
      surf = wl_compositor_create_surface(comp);
      wl_surface_add_listener(surf, &kSurface, this);
#ifdef HAVE_FRACTIONAL_SCALE
      if (fracMgr) frac = wp_fractional_scale_manager_v1_get_fractional_scale(fracMgr, surf), wp_fractional_scale_v1_add_listener(frac, &kFrac, this);
      if (viewporter) viewport = wp_viewporter_get_viewport(viewporter, surf);
#endif
      psurf = zwp_input_panel_v1_get_input_panel_surface(panel, surf);
      const Output *o = screen();
      if (overlay) zwp_input_panel_surface_v1_set_overlay_panel(psurf);
      else zwp_input_panel_surface_v1_set_toplevel(psurf, o->obj, ZWP_INPUT_PANEL_SURFACE_V1_POSITION_CENTER_BOTTOM);   /* KWin uses the active screen */
    }
    const bool numbers = purpose == kPurposeDigits || purpose == kPurposeNumber || purpose == kPurposePhone;
    board->reset(numbers);
    autoShift = false;
    autoCaps();
    lit = under = -1;
    hideAt = -1.0;
    if (!shown) note("shown (%s)", overlay ? "next to the text field" : "at the foot");
    if (std::getenv("ODYSSEYVK_TECLADO_FOTO")) photoAt = nowSec() + 0.8;
    shown = true;
    manuallyHidden = false;
    fieldClick.cancel();
    geo = padkb::Geometry{}, surfW = surfH = 0.0f;
    layout();
    dirty = true;
    paint();
    tellService();
  }

  void remove() {
    if (frameCb) wl_callback_destroy(frameCb), frameCb = nullptr;
#ifdef HAVE_FRACTIONAL_SCALE
    if (viewport) wp_viewport_destroy(viewport), viewport = nullptr;
    if (frac) wp_fractional_scale_v1_destroy(frac), frac = nullptr;
#endif
    if (psurf) zwp_input_panel_surface_v1_destroy(psurf), psurf = nullptr;
    accentReadAt = -10.0;
    if (surf) wl_surface_destroy(surf), surf = nullptr;
    on = nullptr;
    hud.state().launcherCover.on = false;
    removeAt = -1.0;
    hud.state().padKbClosing = false;
    hud.forgetAnimations();   // the next time it comes out it comes in again
  }
  void hide(const char *why, bool manual = false) {
    showAt = hideAt = -1.0;
    fieldClick.cancel();
    if (manual) manuallyHidden = true;
    heldKey = -1, heldBy = 0, repeatAt = -1.0;
    lit = under = -1, litUntil = -1.0;
    // It no longer takes input, but its surface stays a moment to be seen going.
    if (shown && surf && board && hud.conAnimaciones()) {
      hud.state().padKbClosing = true;
      removeAt = nowSec() + 0.17;
      dirty = true;
    } else {
      remove();
    }
    if (shown) note("hidden (%s)", why);
    shown = false;
    tellService();
  }

  Buffer *buffer(int w, int h) {
    for (Buffer &b : bufs)
      if (b.buf && !b.busy && b.w == w && b.h == h) return &b;
    for (Buffer &b : bufs)
      if (!b.buf || (!b.busy && (b.w != w || b.h != h))) {
        if (b.buf) wl_buffer_destroy(b.buf), ::munmap(b.map, b.size), b = Buffer{};
        const size_t size = (size_t)w * (size_t)h * 4u;
        const int fd = memfd_create("odysseyvk-teclado", MFD_CLOEXEC);
        if (fd < 0) return nullptr;
        if (ftruncate(fd, (off_t)size) != 0) {
          ::close(fd);
          return nullptr;
        }
        void *map = ::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (map == MAP_FAILED) {
          ::close(fd);
          return nullptr;
        }
        wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
        b.buf = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
        wl_shm_pool_destroy(pool);
        ::close(fd);
        b.map = map, b.size = size, b.w = w, b.h = h;
        wl_buffer_add_listener(b.buf, &kBuffer, &b);
        return &b;
      }
    return nullptr;   /* all three are KWin's: it releases one soon */
  }

  void paint() {
    if (!surf || !board || !dirty) return;
    const int W = std::max(1, (int)std::ceil(surfW * scale - 0.01)), H = std::max(1, (int)std::ceil(surfH * scale - 0.01));
    Buffer *b = buffer(W, H);
    if (!b) return;
    padkb::toHud(*board, hud.state(), geo, lit, under, hideUnder, true, offX, offY);
    hud.setScale((float)scale);
    hud.begin(W, H, 0.0f);
    hud.pintarCpu(0.0f, 0.0f, W, H, acum);
    uint32_t *pix = static_cast<uint32_t *>(b->map);
    const size_t n = (size_t)W * (size_t)H;
    for (size_t i = 0; i < n; i++) {
      const float *f = &acum[i * 4u];
      auto c = [](float v) -> uint32_t { return v <= 0.0f ? 0u : v >= 1.0f ? 255u : (uint32_t)(v * 255.0f + 0.5f); };
      pix[i] = (c(f[3]) << 24) | (c(f[0]) << 16) | (c(f[1]) << 8) | c(f[2]);   /* premultiplied, as wl_shm takes it */
    }
    wl_surface_attach(surf, b->buf, 0, 0);
#ifdef HAVE_FRACTIONAL_SCALE
    if (viewport) wp_viewport_set_destination(viewport, (int)surfW, (int)surfH);
    else
#endif
      wl_surface_set_buffer_scale(surf, std::max(1, (int)std::lround(scale)));
    /* the input region: the keyboard (at the foot it is also the window's size for KWin, which places it with it) */
    wl_region *r = wl_compositor_create_region(comp);
    if (!hud.state().padKbClosing && !hud.state().launcherCover.on) wl_region_add(r, (int)offX, (int)offY, (int)geo.w, (int)geo.h);
    wl_surface_set_input_region(surf, r);
    wl_region_destroy(r);
    if (compVersion >= 4) wl_surface_damage_buffer(surf, 0, 0, W, H);
    else wl_surface_damage(surf, 0, 0, (int)surfW, (int)surfH);
    if (hud.animando() && !frameCb) frameCb = wl_surface_frame(surf), wl_callback_add_listener(frameCb, &kFrame, this);
    wl_surface_commit(surf);
    b->busy = true;
    dirty = false;
  }

  /* ---- writing ---- */
  void autoCaps() {
    if (!board || !(hint & kHintAutoCaps) || !board->lettersPage()) return;
    std::string t = before;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    const bool start = t.empty() || t.back() == '.' || t.back() == '?' || t.back() == '!' || t.back() == '\n';
    const bool spaced = before.empty() || before.back() == ' ' || before.back() == '\n';
    if (start && spaced && board->shift() == 0) board->setShift(1), autoShift = true, dirty = true;
    else if (!(start && spaced) && autoShift && board->shift() == 1) board->setShift(0), autoShift = false, dirty = true;
  }
  void commitText(const std::string &t) {
    if (!ctx || t.empty()) return;
    zwp_input_method_context_v1_commit_string(ctx, serial, t.c_str());
    before += t;
    autoShift = false;
    autoCaps();
  }
  void keysym(uint32_t sym) {
    if (!ctx) return;
    const uint32_t ms = (uint32_t)(nowSec() * 1000.0);
    zwp_input_method_context_v1_keysym(ctx, serial, ms, sym, WL_KEYBOARD_KEY_STATE_PRESSED, 0);
    zwp_input_method_context_v1_keysym(ctx, serial, ms, sym, WL_KEYBOARD_KEY_STATE_RELEASED, 0);
    if (sym == padkb::kBackSpace && !before.empty()) {
      do before.pop_back();
      while (!before.empty() && ((unsigned char)before.back() & 0xC0) == 0x80);
      autoCaps();
    } else if (sym == padkb::kReturn) {
      before += "\n";
      autoCaps();
    }
  }
  void flash(int i, double now) {
    lit = i, litUntil = now + 0.12, dirty = true;
  }
  void doKey(int i, bool held, double now) {
    if (!board) return;
    const int pageWas = board->page();
    const padkb::Board::Out o = board->press(i, held, now);
    if (!o.text.empty()) commitText(o.text);
    if (o.keysym) keysym(o.keysym);
    if (board->page() != pageWas) {
      autoCaps();
      layout();
    }
    if (board->page() == pageWas) flash(i, now);
    dirty = true;
  }
  int keyWith(padkb::Act a) const {
    if (!board) return -1;
    for (size_t i = 0; i < board->keys().size(); i++)
      if (board->keys()[i].act == a) return (int)i;
    return -1;
  }
  /* a key goes down: the ones without another letter write at once; Backspace repeats while held; the others wait to see if they are held */
  void keyDown(int i, int by, double now) {
    if (hud.state().launcherCover.on) return;   // the launcher has the controller
    if (!board || i < 0) return;
    const padkb::Key &k = board->keys()[(size_t)i];
    if (k.act == padkb::Act::Back) {
      doKey(i, false, now);
      heldKey = i, heldBy = by, repeatAt = now + 0.40, litUntil = 1e18;
      return;
    }
    if (board->writesOnPress(i)) {
      doKey(i, false, now);
      return;
    }
    heldKey = i, heldBy = by, heldAt = now, heldDone = false;
    lit = i, litUntil = 1e18, dirty = true;
  }
  void keyUp(int by, double now) {
    if (heldBy != by) return;
    if (heldKey >= 0 && repeatAt < 0.0 && !heldDone) doKey(heldKey, false, now);
    heldKey = -1, heldBy = 0, repeatAt = -1.0;
    litUntil = now + 0.08;
  }

  /* ---- the controller, through the service ---- */
  void onPad(const std::string &button, char kind, double now) {
    const bool press = kind == 'p', again = kind == 'r', up = kind == 'x';
    if (!shown) {
      if (button == "y" && press) show();
      return;
    }
    if (!board) return;
    if (button == "up" || button == "down" || button == "left" || button == "right") {
      if (press || again) {
        board->move(button == "left" ? -1 : button == "right" ? 1 : 0, button == "up" ? -1 : button == "down" ? 1 : 0);
        dirty = true;
      }
    } else if (button == "a") {
      if (press) keyDown(board->focus(), 1, now);
      else if (up) keyUp(1, now);
    } else if (button == "b") {
      const int back = keyWith(padkb::Act::Back);
      if (press) {
        keysym(padkb::kBackSpace);
        heldKey = back, heldBy = 4, repeatAt = now + 0.40, lit = back, litUntil = 1e18, dirty = true;
      } else if (up) {
        keyUp(4, now);
      }
    } else if (press && button == "x") {
      commitText(" ");
      flash(keyWith(padkb::Act::Space), now);
    } else if (press && button == "lb") {
      board->shiftTap(now), autoShift = false, dirty = true;
    } else if (press && button == "rb") {
      board->toggleSigns(), autoCaps(), layout(), dirty = true;
    } else if (press && button == "menu") {
      keysym(padkb::kReturn);
      flash(keyWith(padkb::Act::Enter), now);
    } else if (press && (button == "y" || button == "view")) {
      hide(button == "y" ? "Y" : "View", true);
    }
  }

  void onService(const char *m, double now) {
    int on = 0;
    char button[16] = {0}, kind = 0;
    if (std::sscanf(m, "lead %d", &on) == 1) {
      lead = on != 0;
    } else if (!std::strcmp(m, "show")) {
      if (!shown) show();
      else forceActivate();
    } else if (!std::strcmp(m, "field-press")) {
      if (!shown) fieldClick.press(now);
    } else if (!std::strcmp(m, "field-click")) {
      if (!shown) fieldClick.release(now);
    } else if (!std::strcmp(m, "hide")) {
      if (shown || fieldClick.deadline() >= 0.0 || showAt >= 0.0) hide("the service");
      else fieldClick.cancel();
    } else if (std::sscanf(m, "pad %15s %c", button, &kind) == 2) {
      onPad(button, kind, now);
    }
  }

  /* ---- the timers ---- */
  double nextDeadline() const {
    double t = 1e18;
    for (double d : {showAt, hideAt, fieldClick.deadline(), repeatAt, photoAt, removeAt}) if (d >= 0.0) t = std::min(t, d);
    if (litUntil >= 0.0 && litUntil < 1e17) t = std::min(t, litUntil);
    if (heldKey >= 0 && repeatAt < 0.0 && !heldDone) t = std::min(t, heldAt + padkb::kHold);
    if (shown && surf) t = std::min(t, launcherLookAt);
    return t;
  }
  void photo() {
    const char *dir = std::getenv("ODYSSEYVK_TECLADO_FOTO");
    if (!dir || !*dir || !shown) return;
    const std::string path = std::string(dir) + "/teclado-" + std::to_string(++photos) + ".png";
    note("screenshot %d (hint 0x%x, purpose %u, %zu bytes before the cursor): %s", photos, hint, purpose, before.size(), path.c_str());
    const pid_t p = ::fork();
    if (p == 0) {
      ::unsetenv("WAYLAND_SOCKET");
      ::setsid();
      ::execlp("spectacle", "spectacle", "-b", "-n", "-f", "-o", path.c_str(), (char *)nullptr);
      ::_exit(127);
    }
  }
  void timers(double now) {
    if (photoAt >= 0.0 && now >= photoAt) photoAt = -1.0, photo();
    if (recheck) {
      recheck = false;
      if (shown && field) show();   /* KWin is asked again to show it; the page that suits the new field */
    }
    if (showAt >= 0.0 && now >= showAt) {
      showAt = -1.0;
      if (field && lead && !shown && !manuallyHidden) show();
    }
    if (fieldClick.take(now) && field && textInfo && !shown) show();
    if (hideAt >= 0.0 && now >= hideAt) {
      hideAt = -1.0;
      if (!field && shown) hide("the text field went");
    }
    if (heldKey >= 0 && repeatAt < 0.0 && !heldDone && now - heldAt >= padkb::kHold) {
      doKey(heldKey, true, now);
      heldDone = true, lit = heldKey, litUntil = 1e18;
    }
    if (repeatAt >= 0.0 && now >= repeatAt) {
      keysym(padkb::kBackSpace);
      repeatAt = now + 0.06;
    }
    if (litUntil >= 0.0 && litUntil < 1e17 && now >= litUntil) lit = -1, litUntil = -1.0, dirty = true;
    if (removeAt >= 0.0 && now >= removeAt) remove();
    if (shown && surf && now >= launcherLookAt) {
      launcherLookAt = now + 0.10;
      padlauncher::Area area;
      const bool open = launcherArea(&area);
      if (open != hud.state().launcherCover.on) {
        hud.state().launcherCover.on = open;
        if (open) heldKey = -1, heldBy = 0, repeatAt = -1.0, lit = under = -1, litUntil = -1.0;
        dirty = true;
      }
    }
  }

  /* ---- Wayland's events ---- */
  static void regGlobal(void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t version) {
    Kb *k = static_cast<Kb *>(data);
    if (!std::strcmp(iface, wl_compositor_interface.name)) {
      k->compVersion = std::min<uint32_t>(version, 4);
      k->comp = static_cast<wl_compositor *>(wl_registry_bind(reg, name, &wl_compositor_interface, k->compVersion));
    } else if (!std::strcmp(iface, wl_shm_interface.name)) {
      k->shm = static_cast<wl_shm *>(wl_registry_bind(reg, name, &wl_shm_interface, 1));
    } else if (!std::strcmp(iface, wl_seat_interface.name) && !k->seat) {
      k->seat = static_cast<wl_seat *>(wl_registry_bind(reg, name, &wl_seat_interface, std::min<uint32_t>(version, 5)));
      wl_seat_add_listener(k->seat, &kSeat, k);
    } else if (!std::strcmp(iface, wl_output_interface.name)) {
      auto o = std::make_unique<Output>();
      o->name = name;
      o->obj = static_cast<wl_output *>(wl_registry_bind(reg, name, &wl_output_interface, std::min<uint32_t>(version, 2)));
      wl_output_add_listener(o->obj, &kOutput, o.get());
      if (k->xdgMgr) o->xdg = zxdg_output_manager_v1_get_xdg_output(k->xdgMgr, o->obj), zxdg_output_v1_add_listener(o->xdg, &kXdg, o.get());
      k->outs.push_back(std::move(o));
    } else if (!std::strcmp(iface, zxdg_output_manager_v1_interface.name)) {
      k->xdgMgr = static_cast<zxdg_output_manager_v1 *>(wl_registry_bind(reg, name, &zxdg_output_manager_v1_interface, std::min<uint32_t>(version, 2)));
      for (auto &o : k->outs)
        if (!o->xdg) o->xdg = zxdg_output_manager_v1_get_xdg_output(k->xdgMgr, o->obj), zxdg_output_v1_add_listener(o->xdg, &kXdg, o.get());
    } else if (!std::strcmp(iface, zwp_input_method_v1_interface.name)) {
      k->im = static_cast<zwp_input_method_v1 *>(wl_registry_bind(reg, name, &zwp_input_method_v1_interface, 1));
      zwp_input_method_v1_add_listener(k->im, &kIm, k);
    } else if (!std::strcmp(iface, zwp_input_panel_v1_interface.name)) {
      k->panel = static_cast<zwp_input_panel_v1 *>(wl_registry_bind(reg, name, &zwp_input_panel_v1_interface, 1));
    }
#ifdef HAVE_FRACTIONAL_SCALE
    else if (!std::strcmp(iface, wp_fractional_scale_manager_v1_interface.name)) {
      k->fracMgr = static_cast<wp_fractional_scale_manager_v1 *>(wl_registry_bind(reg, name, &wp_fractional_scale_manager_v1_interface, 1));
    } else if (!std::strcmp(iface, wp_viewporter_interface.name)) {
      k->viewporter = static_cast<wp_viewporter *>(wl_registry_bind(reg, name, &wp_viewporter_interface, 1));
    }
#endif
  }
  static void regRemove(void *data, wl_registry *, uint32_t name) {
    Kb *k = static_cast<Kb *>(data);
    for (size_t i = 0; i < k->outs.size(); i++)
      if (k->outs[i]->name == name) {
        if (k->on == k->outs[i].get()) k->on = nullptr;
        if (k->outs[i]->xdg) zxdg_output_v1_destroy(k->outs[i]->xdg);
        wl_output_destroy(k->outs[i]->obj);
        k->outs.erase(k->outs.begin() + (long)i);
        return;
      }
  }
  static constexpr wl_registry_listener kReg = {regGlobal, regRemove};

  static void outGeometry(void *, wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t) {}
  static void outMode(void *data, wl_output *, uint32_t flags, int32_t w, int32_t h, int32_t) {
    if (flags & WL_OUTPUT_MODE_CURRENT) static_cast<Output *>(data)->pw = w, static_cast<Output *>(data)->ph = h;
  }
  static void outDone(void *, wl_output *) {}
  static void outScale(void *data, wl_output *, int32_t s) { static_cast<Output *>(data)->scale = std::max(1, s); }
  static void outName(void *, wl_output *, const char *) {}
  static void outDescription(void *, wl_output *, const char *) {}
  static constexpr wl_output_listener kOutput = {outGeometry, outMode, outDone, outScale, outName, outDescription};

  static void xdgPosition(void *, zxdg_output_v1 *, int32_t, int32_t) {}
  static void xdgSize(void *data, zxdg_output_v1 *, int32_t w, int32_t h) { static_cast<Output *>(data)->lw = w, static_cast<Output *>(data)->lh = h; }
  static void xdgDone(void *, zxdg_output_v1 *) {}
  static void xdgName(void *data, zxdg_output_v1 *, const char *name) {
    static_cast<Output *>(data)->connector = name ? name : "";
  }
  static void xdgDescription(void *, zxdg_output_v1 *, const char *) {}
  static constexpr zxdg_output_v1_listener kXdg = {xdgPosition, xdgSize, xdgDone, xdgName, xdgDescription};

  static void surfEnter(void *data, wl_surface *, wl_output *out) {
    Kb *k = static_cast<Kb *>(data);
    for (auto &o : k->outs)
      if (o->obj == out && k->on != o.get()) {
        k->on = o.get();
        if (k->scale == 1.0 && o->scale > 1) k->scale = o->scale;
        k->layout();
        k->dirty = true;
      }
  }
  static void surfLeave(void *, wl_surface *, wl_output *) {}
  static void surfBufferScale(void *, wl_surface *, int32_t) {}
  static void surfTransform(void *, wl_surface *, uint32_t) {}
  static constexpr wl_surface_listener kSurface = {surfEnter, surfLeave, surfBufferScale, surfTransform};

#ifdef HAVE_FRACTIONAL_SCALE
  static void fracScale(void *data, wp_fractional_scale_v1 *, uint32_t s120) {
    Kb *k = static_cast<Kb *>(data);
    const double s = std::max(0.5, std::min(4.0, (double)s120 / 120.0));
    if (std::fabs(s - k->scale) > 0.001) k->scale = s, k->dirty = true;
  }
  static constexpr wp_fractional_scale_v1_listener kFrac = {fracScale};
#endif

  static void bufferRelease(void *data, wl_buffer *) { static_cast<Buffer *>(data)->busy = false; }
  static constexpr wl_buffer_listener kBuffer = {bufferRelease};

  static void frameDone(void *data, wl_callback *cb, uint32_t) {
    Kb *k = static_cast<Kb *>(data);
    wl_callback_destroy(cb);
    k->frameCb = nullptr;
    if (k->hud.animando()) k->dirty = true;
  }
  static constexpr wl_callback_listener kFrame = {frameDone};

  /* the mouse and a finger on the keys */
  void pointAt(float x, float y) {
    px = x, py = y;
    const int u = board ? board->hit(x, y, geo.gap) : -1;
    const float hx = geo.hide[0] + offX, hy = geo.hide[1] + offY;
    const bool h = x >= hx && x < hx + geo.hide[2] && y >= hy && y < hy + geo.hide[3];
    if (u != under || h != hideUnder) under = u, hideUnder = h, dirty = true;
  }
  void pointDown(int by, double now) {
    if (hud.state().launcherCover.on) return;
    if (hideUnder) {
      hide("its button", true);
      return;
    }
    const int i = board ? board->hit(px, py, geo.gap) : -1;
    if (i < 0) return;
    board->setFocus(i);
    keyDown(i, by, now);
  }
  static void ptrEnter(void *data, wl_pointer *, uint32_t, wl_surface *s, wl_fixed_t x, wl_fixed_t y) {
    Kb *k = static_cast<Kb *>(data);
    if (s == k->surf) k->pointAt((float)wl_fixed_to_double(x), (float)wl_fixed_to_double(y));
  }
  static void ptrLeave(void *data, wl_pointer *, uint32_t, wl_surface *) {
    Kb *k = static_cast<Kb *>(data);
    if (k->heldBy == 2) k->heldKey = -1, k->heldBy = 0, k->repeatAt = -1.0, k->lit = -1;
    k->under = -1, k->hideUnder = false, k->dirty = true;
  }
  static void ptrMotion(void *data, wl_pointer *, uint32_t, wl_fixed_t x, wl_fixed_t y) {
    static_cast<Kb *>(data)->pointAt((float)wl_fixed_to_double(x), (float)wl_fixed_to_double(y));
  }
  static void ptrButton(void *data, wl_pointer *, uint32_t, uint32_t, uint32_t button, uint32_t state) {
    Kb *k = static_cast<Kb *>(data);
    if (button != BTN_LEFT || !k->shown) return;
    if (state == WL_POINTER_BUTTON_STATE_PRESSED) k->pointDown(2, nowSec());
    else k->keyUp(2, nowSec());
  }
  static void ptrAxis(void *, wl_pointer *, uint32_t, uint32_t, wl_fixed_t) {}
  static void ptrFrame(void *, wl_pointer *) {}
  static void ptrAxisSource(void *, wl_pointer *, uint32_t) {}
  static void ptrAxisStop(void *, wl_pointer *, uint32_t, uint32_t) {}
  static void ptrAxisDiscrete(void *, wl_pointer *, uint32_t, int32_t) {}
  static constexpr wl_pointer_listener kPointer = {ptrEnter, ptrLeave, ptrMotion, ptrButton, ptrAxis, ptrFrame, ptrAxisSource, ptrAxisStop, ptrAxisDiscrete};

  static void touchDown(void *data, wl_touch *, uint32_t, uint32_t, wl_surface *s, int32_t id, wl_fixed_t x, wl_fixed_t y) {
    Kb *k = static_cast<Kb *>(data);
    if (s != k->surf || k->touchId >= 0) return;
    k->touchId = id;
    k->pointAt((float)wl_fixed_to_double(x), (float)wl_fixed_to_double(y));
    k->pointDown(3, nowSec());
  }
  static void touchUp(void *data, wl_touch *, uint32_t, uint32_t, int32_t id) {
    Kb *k = static_cast<Kb *>(data);
    if (id != k->touchId) return;
    k->touchId = -1;
    k->keyUp(3, nowSec());
    k->under = -1, k->hideUnder = false, k->dirty = true;
  }
  static void touchMotion(void *, wl_touch *, uint32_t, int32_t, wl_fixed_t, wl_fixed_t) {}
  static void touchFrame(void *, wl_touch *) {}
  static void touchCancel(void *data, wl_touch *) {
    Kb *k = static_cast<Kb *>(data);
    if (k->heldBy == 3) k->heldKey = -1, k->heldBy = 0, k->repeatAt = -1.0;
    k->touchId = -1;
  }
  static constexpr wl_touch_listener kTouch = {touchDown, touchUp, touchMotion, touchFrame, touchCancel};

  static void seatCaps(void *data, wl_seat *seat, uint32_t caps) {
    Kb *k = static_cast<Kb *>(data);
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !k->pointer) k->pointer = wl_seat_get_pointer(seat), wl_pointer_add_listener(k->pointer, &kPointer, k);
    if (!(caps & WL_SEAT_CAPABILITY_POINTER) && k->pointer) wl_pointer_destroy(k->pointer), k->pointer = nullptr;
    if ((caps & WL_SEAT_CAPABILITY_TOUCH) && !k->touch) k->touch = wl_seat_get_touch(seat), wl_touch_add_listener(k->touch, &kTouch, k);
    if (!(caps & WL_SEAT_CAPABILITY_TOUCH) && k->touch) wl_touch_destroy(k->touch), k->touch = nullptr;
  }
  static void seatName(void *, wl_seat *, const char *) {}
  static constexpr wl_seat_listener kSeat = {seatCaps, seatName};

  /* the text field */
  static void ctxSurrounding(void *data, zwp_input_method_context_v1 *, const char *text, uint32_t cursor, uint32_t) {
    Kb *k = static_cast<Kb *>(data);
    const std::string t = text ? text : "";
    k->before = t.substr(0, std::min<size_t>(cursor, t.size()));
    k->fieldClick.textChanged();
    if (g_log) note("surrounding text: %zu bytes, cursor %u", t.size(), cursor);
    k->autoCaps();
  }
  static void ctxReset(void *, zwp_input_method_context_v1 *) {}
  static void ctxContentType(void *data, zwp_input_method_context_v1 *, uint32_t hint, uint32_t purpose) {
    Kb *k = static_cast<Kb *>(data);
    k->hint = hint, k->purpose = purpose;
    if (g_log) note("content type: hint 0x%x, purpose %u", hint, purpose);
    const bool own = !(hint == kHintLatin && purpose == 0);
    if (own != k->textInfo && k->shown) k->recheck = true;   /* from a game to a text field (or back): the place may change */
    k->textInfo = own;
  }
  static void ctxInvokeAction(void *, zwp_input_method_context_v1 *, uint32_t, uint32_t) {}
  static void ctxCommitState(void *data, zwp_input_method_context_v1 *, uint32_t serial) {
    Kb *k = static_cast<Kb *>(data);
    k->serial = serial;
    k->fieldClick.stateCommitted();
  }
  static void ctxPreferredLanguage(void *, zwp_input_method_context_v1 *, const char *) {}
  static constexpr zwp_input_method_context_v1_listener kCtx = {ctxSurrounding, ctxReset, ctxContentType, ctxInvokeAction, ctxCommitState,
                                                                ctxPreferredLanguage};

  static void imActivate(void *data, zwp_input_method_v1 *, zwp_input_method_context_v1 *ctx) {
    Kb *k = static_cast<Kb *>(data);
    if (k->ctx) zwp_input_method_context_v1_destroy(k->ctx);
    k->ctx = ctx;
    zwp_input_method_context_v1_add_listener(ctx, &kCtx, k);
    k->serial = 0, k->hint = 0, k->purpose = 0, k->before.clear();
    k->fieldClick.contextChanged();
    k->field = true, k->textInfo = false;
    k->hideAt = -1.0;
    if (g_log) note("activate");
    /* it was up (another field of the same window, or a window that took the focus a moment): it stays, and KWin is asked again to show
       it (it hid it when the earlier field went). If not, a moment later, if the controller is still the one in use: a key of a real
       keyboard that moved the focus has had time to say so */
    if (k->shown) k->recheck = true;   /* after what KWin says with it (the kind of field) */
    else k->showAt = nowSec() + 0.12;
    k->tellService();
  }
  static void imDeactivate(void *data, zwp_input_method_v1 *, zwp_input_method_context_v1 *ctx) {
    Kb *k = static_cast<Kb *>(data);
    if (g_log) note("deactivate");
    zwp_input_method_context_v1_destroy(ctx);
    if (ctx != k->ctx) return;
    k->ctx = nullptr;
    k->fieldClick.contextChanged();
    k->field = false;
    k->showAt = -1.0;
    if (k->shown) k->hideAt = nowSec() + 0.30;
    k->tellService();
  }
  static constexpr zwp_input_method_v1_listener kIm = {imActivate, imDeactivate};

  /* ---- the service's socket ---- */
  bool listenService() {
    const std::string path = keyboardSocketPath();
    if (path.empty() || path.size() >= sizeof(sockaddr_un::sun_path)) return false;
    listenFd = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (listenFd < 0) return false;
    ::unlink(path.c_str());
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::memcpy(a.sun_path, path.c_str(), path.size() + 1);
    if (::bind(listenFd, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0 || ::listen(listenFd, 2) != 0) {
      note("no socket for the service (%s): %s", path.c_str(), std::strerror(errno));
      ::close(listenFd);
      listenFd = -1;
      return false;
    }
    ::chmod(path.c_str(), 0600);
    std::snprintf(g_socketPath, sizeof g_socketPath, "%s", path.c_str());
    std::signal(SIGCHLD, SIG_IGN);   /* the screenshots of the tests: nobody waits for them */
    struct sigaction sa {};
    sa.sa_handler = onTerm;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    return true;
  }
  void acceptService() {
    const int fd = ::accept4(listenFd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0) return;
    if (svcFd >= 0) ::close(svcFd);
    svcFd = fd;
    lead = false;
    note("the service is linked: the controller's buttons come from it");
    tellService();
  }
  void readService(double now) {
    char b[256];
    for (;;) {
      const ssize_t n = ::recv(svcFd, b, sizeof b - 1, MSG_DONTWAIT);
      if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
        ::close(svcFd);
        svcFd = -1;
        lead = false;
        note("the service went away");
        return;
      }
      if (n < 0) return;
      b[n] = 0;
      onService(b, now);
    }
  }

  int run() {
    dpy = wl_display_connect(nullptr);   /* KWin gives its input method the connection in WAYLAND_SOCKET */
    if (!dpy) {
      note("no Wayland connection");
      return 1;
    }
    wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &kReg, this);
    wl_display_roundtrip(dpy);
    wl_display_roundtrip(dpy);
    if (!im || !panel) {
      note("the compositor did not give zwp_input_method_v1 and its panel: they are only for the input method KWin starts itself");
      return 1;
    }
    language();
    listenService();
    note("ready: KWin's input method%s", listenFd >= 0 ? "" : " (without the controller: no socket)");
    for (;;) {
      while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
      if (wl_display_flush(dpy) < 0 && errno != EAGAIN) {
        wl_display_cancel_read(dpy);
        break;
      }
      const double now = nowSec(), next = nextDeadline();
      int timeout = next >= 1e17 ? -1 : (int)std::ceil(std::max(0.0, next - now) * 1000.0);
      if (dirty && surf) timeout = timeout < 0 ? 16 : std::min(timeout, 16);
      pollfd fds[3] = {{wl_display_get_fd(dpy), POLLIN, 0}, {listenFd, POLLIN, 0}, {svcFd, POLLIN, 0}};
      const int r = ::poll(fds, 3, timeout);
      if (r > 0 && (fds[0].revents & POLLIN)) {
        if (wl_display_read_events(dpy) < 0) break;
      } else {
        wl_display_cancel_read(dpy);
      }
      if (r > 0 && (fds[0].revents & (POLLERR | POLLHUP))) break;
      if (wl_display_dispatch_pending(dpy) < 0) break;
      const double t = nowSec();
      if (listenFd >= 0 && (fds[1].revents & POLLIN)) acceptService();
      if (svcFd >= 0 && (fds[2].revents & (POLLIN | POLLHUP | POLLERR))) readService(t);
      timers(t);
      updateAccent(nowSec());
      if (dirty) paint();
    }
    note("the connection closed");
    const std::string path = keyboardSocketPath();
    if (listenFd >= 0) ::close(listenFd), ::unlink(path.c_str());
    return 0;
  }
};

}  // namespace

int cmdTeclado(int argc, char **argv) {
  for (int i = 0; i + 1 < argc; i++)
    if (!std::strcmp(argv[i], "--registro")) g_log = std::fopen(argv[i + 1], "ae");
  /* what writes to stdout (the interface's atlas, a library) goes nowhere: KWin does not read that pipe */
  if (const int nul = ::open("/dev/null", O_WRONLY | O_CLOEXEC); nul >= 0) ::dup2(nul, STDOUT_FILENO), ::close(nul);
  auto kb = std::make_unique<Kb>();
  return kb->run();
}
#else
int cmdTeclado(int, char **) {
  std::fprintf(stderr, "[teclado] made without input-method-unstable-v1\n");
  return 1;
}
#endif

/* overlay.cpp — wlr-layer-shell client that paints the hub's notice card on top of any window, full-screen ones included.

   Two things make it possible:
     · the OVERLAY layer of the wlr-layer-shell protocol, which in KWin goes above full-screen windows (a normal window is
       always covered by them, and KDE's notification centre is not even seen);
     · the keyboard is NOT intercepted, so the player keeps getting space, arrows, etc. while the card is up.

   The drawing is done on the CPU: the same geometry, the same font atlas and the same colours as the Vulkan interface
   (vkui.cpp) are reused, so the card is identical to the one seen inside the viewer. Each square of the interface is an
   aligned rectangle that multiplies its colour by an atlas mask, so the rasteriser needed is four lines. */
#include "overlay.h"
#include "game_intro.h"
#include "headshare.h"
#include "column_pointer.h"
#include "attract.h"
#include "attract_gl.h"
#include "depth_preview.h"
#include "supported_monitors.h"
#include "wm.h"
#include "panel_window.h"   /* (3.1) the hub in a window of its own */
#include "pinned_tabs.h"
#include "pantallas.h"

#include <deque>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <atomic>
#include "wheel_pulse.h"   /* (3.0.14) */

#include "glutil.h"
#include "vkui.h"
#include "util.h"
#include "ajuste.h"
#include "cursor3d.h"
#include "cursor_theme.h"

#include "xdg-output-unstable-v1-client-protocol.h"

#ifdef HAVE_FRACTIONAL_SCALE
#include "fractional-scale-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#endif
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"
#ifdef HAVE_EXT_FONDO
#include "ext-background-effect-v1-client-protocol.h"
#endif
#ifdef HAVE_ALFA_MOD
#include "alpha-modifier-v1-client-protocol.h"
#endif
#ifdef HAVE_POINTER_WARP
#include "pointer-warp-v1-client-protocol.h"
#endif
#ifdef HAVE_KWIN_BLUR
#include "blur-client-protocol.h"
#endif

#include <wayland-client.h>
#ifdef HAVE_XKBCOMMON
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>
#endif

#include <linux/input-event-codes.h>

#include <algorithm>
#include <memory>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#ifdef HAVE_WAYLAND_CURSOR
#include <wayland-cursor.h>
#endif

/* ---------------- implementation ---------------- */

#ifdef HAVE_XKBCOMMON
/* (v1.15) a pressed key: its combination, written like the shortcuts ("Ctrl+Shift+K"; empty if the key only writes, like
   ñ), and what it writes (UTF-8, with Shift, AltGr and the dead keys; empty if it writes nothing). False if it gives
   nothing (a modifier alone, the first half of a dead key) */
static bool leeTeclaXkb(xkb_keymap *mapa, xkb_state *estado, xkb_compose_state *compose, xkb_keycode_t kc, std::string &combo,
                        std::string &texto) {
  const xkb_keysym_t *syms = nullptr;
  /* the key at its base level: Shift+1 is noted as Shift+1, not as «!» */
  const int n = xkb_keymap_key_get_syms_by_level(mapa, kc, xkb_state_key_get_layout(estado, kc), 0, &syms);
  if (n < 1) return false;
  const xkb_keysym_t k = syms[0];
  /* (v1.15) what it writes, with the real state (Shift, AltGr) and the dead keys */
  texto.clear();
  bool compuesta = false;
  if (compose) {
    const xkb_keysym_t sym = xkb_state_key_get_one_sym(estado, kc);
    if (sym != XKB_KEY_NoSymbol && xkb_compose_state_feed(compose, sym) == XKB_COMPOSE_FEED_ACCEPTED) {
      switch (xkb_compose_state_get_status(compose)) {
        case XKB_COMPOSE_COMPOSING:
          compuesta = true;   /* a dead key: the next one is waited for */
          break;
        case XKB_COMPOSE_COMPOSED: {
          char b[64] = {0};
          xkb_compose_state_get_utf8(compose, b, sizeof b);
          texto = b;
          compuesta = true;
          xkb_compose_state_reset(compose);
          break;
        }
        case XKB_COMPOSE_CANCELLED:
          compuesta = true;
          xkb_compose_state_reset(compose);
          break;
        default:
          break;
      }
    }
  }
  if (!compuesta) {
    char b[64] = {0};
    if (xkb_state_key_get_utf8(estado, kc, b, sizeof b) > 0) texto = b;
  }
  if (!texto.empty() && ((unsigned char)texto[0] < 0x20 || texto == "\x7f")) texto.clear();   /* Ctrl+letter, Backspace, Return... */
  std::string nombre;
  if (k >= XKB_KEY_a && k <= XKB_KEY_z) nombre = std::string(1, (char)('A' + (k - XKB_KEY_a)));
  else if (k >= XKB_KEY_A && k <= XKB_KEY_Z) nombre = std::string(1, (char)k);
  else if (k >= XKB_KEY_0 && k <= XKB_KEY_9) nombre = std::string(1, (char)k);
  else if (k >= XKB_KEY_F1 && k <= XKB_KEY_F24) nombre = "F" + std::to_string(k - XKB_KEY_F1 + 1);   /* F13..F24 since 1.12 */
  else if (k == XKB_KEY_Left) nombre = "Left";
  else if (k == XKB_KEY_Right) nombre = "Right";
  else if (k == XKB_KEY_Up) nombre = "Up";
  else if (k == XKB_KEY_Down) nombre = "Down";
  else if (k == XKB_KEY_Prior) nombre = "PgUp";
  else if (k == XKB_KEY_Next) nombre = "PgDown";
  else if (k == XKB_KEY_Home) nombre = "Home";
  else if (k == XKB_KEY_End) nombre = "End";
  else if (k == XKB_KEY_Insert) nombre = "Insert";
  else if (k == XKB_KEY_Delete) nombre = "Delete";
  else if (k == XKB_KEY_space) nombre = "Space";
  else if (k == XKB_KEY_plus) nombre = "Plus";
  /* v1.12: Pause/Break (PB), Print Screen, Scroll Lock and Menu; before, they were ignored and there was no way to set
     them */
  else if (k == XKB_KEY_Pause || k == XKB_KEY_Break) nombre = "Pause";
  else if (k == XKB_KEY_Print || k == XKB_KEY_Sys_Req) nombre = "Print";
  else if (k == XKB_KEY_Scroll_Lock) nombre = "ScrollLock";
  else if (k == XKB_KEY_Menu) nombre = "Menu";
  else if (k == XKB_KEY_BackSpace) nombre = "Backspace";   /* (v1.15) for the text fields */
  else if (k == XKB_KEY_Return || k == XKB_KEY_KP_Enter) nombre = "Return";
  else if (k == XKB_KEY_Tab || k == XKB_KEY_ISO_Left_Tab) nombre = "Tab";
  else if (k >= 0x21 && k <= 0x7e) nombre = std::string(1, (char)k);
  else if (texto.empty()) return false;   /* modifiers alone, Caps Lock, odd keys: the real one is waited for */
  auto activo = [&](const char *m) {
    return xkb_state_mod_name_is_active(estado, m, XKB_STATE_MODS_EFFECTIVE) > 0;
  };
  combo.clear();
  if (!nombre.empty()) {
    if (activo(XKB_MOD_NAME_CTRL)) combo += "Ctrl+";
    if (activo(XKB_MOD_NAME_ALT)) combo += "Alt+";
    if (activo(XKB_MOD_NAME_SHIFT)) combo += "Shift+";
    if (activo(XKB_MOD_NAME_LOGO)) combo += "Meta+";
    combo += nombre;
  }
  /* with Ctrl, Alt or Meta nothing is written (Ctrl+V pastes, it does not write a v) */
  if (activo(XKB_MOD_NAME_CTRL) || activo(XKB_MOD_NAME_ALT) || activo(XKB_MOD_NAME_LOGO)) texto.clear();
  return !(combo.empty() && texto.empty());
}
#endif

/* (3.0.48) SPATIALHUB_PAINT_TRACE=FILE: each repaint (when, how long, how much), each frame callback (how long after it was asked)
   and each wait for a free buffer, to measure the panel's own pace (the wheel lagging only over the Full 3D desktop) */
static FILE *paintTraceFile() {
  static FILE *f = [] {
    const char *p = std::getenv("SPATIALHUB_PAINT_TRACE");
    return p && *p ? std::fopen(p, "we") : nullptr;
  }();
  return f;
}
static double paintTraceNow() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}
void paintTrace(const char *fmt, ...) {
  FILE *f = paintTraceFile();
  if (!f) return;
  va_list a;
  va_start(a, fmt);
  std::fprintf(f, "%.4f ", paintTraceNow());
  std::vfprintf(f, fmt, a);
  std::fputc('\n', f);
  std::fflush(f);
  va_end(a);
}

struct Overlay::Impl {
  struct Bloque;
  bool introOnly = false;
  /* protocols */
  wl_display *dpy = nullptr;
  wl_registry *registry = nullptr;
  wl_compositor *comp = nullptr;
  wl_subcompositor *subComp = nullptr;   /* the covers at rest, on top of the panel (restShow) */
  wl_shm *shm = nullptr;
  zwlr_layer_shell_v1 *shell = nullptr;
  xdg_wm_base *wmBase = nullptr;         /* the normal window of the task bar entry (v1.04) */
  wl_surface *barraSurf = nullptr;
  xdg_surface *barraXdg = nullptr;
  xdg_toplevel *barraTop = nullptr;
  bool barraCerrada = false;
  zxdg_output_manager_v1 *xdgMgr = nullptr;
  wl_seat *seat = nullptr;
  wl_pointer *pointer = nullptr;
  /* the keyboard (v1.09): the settings panel keeps it whole while it is open (the game underneath gets no keys) and that
     way it can capture the new shortcuts */
  wl_keyboard *keyboard = nullptr;
  /* 0 = without keyboard · 1 = exclusive (the panel open) · 2 = on demand, only when the layer is clicked (the panel pinned
     on top, experimental branch; layer-shell v4, otherwise it stays at 0) */
  int tecladoPedido = 0;
  uint32_t capaVersion = 1;
  std::vector<std::string> teclas;   /* pressed combinations: "Ctrl+Shift+K", "Escape" */
  /* (v1.15) what each press writes, alongside `teclas` (UTF-8; empty if it writes nothing), for the text fields of the
     Integraciones tab. A key that only writes (ñ, a letter with an accent) goes with an empty combination */
  std::vector<std::string> textos;
  /* the repetition of the key held down (what the compositor asks for: so many per second, after so long a wait) */
  int32_t repRitmo = 25, repEspera = 600;
  uint32_t repTecla = 0;   /* the one that repeats (0 = none) */
  std::string repCombo, repTexto;
  double repSiguiente = 0.0;
#ifdef HAVE_XKBCOMMON
  xkb_context *xkbCtx = nullptr;
  xkb_keymap *xkbMapa = nullptr;
  xkb_state *xkbEstado = nullptr;
  /* the dead keys (´ + a = á; on the Spanish keyboard, ~ and ^ are dead too) */
  xkb_compose_table *composeTabla = nullptr;
  xkb_compose_state *compose = nullptr;
#endif
#ifdef HAVE_FRACTIONAL_SCALE
  wp_fractional_scale_manager_v1 *escalaMgr = nullptr;
#ifdef HAVE_EXT_FONDO
  /* (v1.18) the same through the common protocol (ext-background-effect-v1), which is the one current KWin announces.
     `fondoSabe`: the compositor said it can blur */
  ext_background_effect_manager_v1 *fondoMgr = nullptr;
  ext_background_effect_surface_v1 *fondo = nullptr;
  bool fondoSabe = false;
  static void fondoCapacidades(void *data, ext_background_effect_manager_v1 *, uint32_t flags) {
    static_cast<Impl *>(data)->fondoSabe = (flags & EXT_BACKGROUND_EFFECT_MANAGER_V1_CAPABILITY_BLUR) != 0;
  }
  static const struct ext_background_effect_manager_v1_listener fondoListener;
#endif
#ifdef HAVE_KWIN_BLUR
  org_kde_kwin_blur_manager *blurMgr = nullptr;   /* KWin blurs what is behind the region it is told */
  org_kde_kwin_blur *blur = nullptr;
#endif
  wp_viewporter *viewporter = nullptr;
  wp_viewport *viewport = nullptr;
  wp_fractional_scale_v1 *escalaSuperf = nullptr;
#endif

  /* monitors the compositor announces */
  struct Monitor {
    wl_output *obj = nullptr;
    uint32_t global = 0;                      /* the global's name: that way it is known if it disappears */
    int32_t x = 0, y = 0, ancho = 0, alto = 0;   /* in logical pixels */
    int anchoFis = 0, altoFis = 0;               /* in real pixels */
    int modeW = 0, modeH = 0;                    /* (v1.92) the mode it is in now */
    int anchoLog = 0, altoLog = 0;               /* logical size announced by xdg_output */
    zxdg_output_v1 *xdg = nullptr;
    int escala = 1;
    uint32_t transformacion = 0;
    std::string nombre, modelo;
    bool vivo = true;
  };
  std::vector<Monitor *> monitores;
  Monitor *elegido = nullptr;
  wl_output *capaEn = nullptr;   /* monitor the current layer was created for */
  int ofrecidoAncho = 0;         /* useful area the compositor offered: it gives away where it landed */
  int ofrecidoAlto = 0;
  int intentosColocacion = 0;    /* retries made to place the layer properly */
  bool avisoColocacion = false;  /* there is a notice pending for whoever runs the service */
  bool reconocido = false;       /* the chosen monitor is clearly the Odyssey's panel */
  int anchoE = 0, altoE = 0;      /* real size of the chosen monitor, in pixels */
  double escala = 1.0;            /* 1.0, 1.5, 2.0 ... */

  /* the card's surface */
  wl_surface *surf = nullptr;
  zwlr_layer_surface_v1 *layer = nullptr;
  std::string pendingPadFrameViewer;
  bool pendingPadGuide = false;
  wl_callback *padFrameMapped = nullptr;
  wl_surface *padWindowAnchor = nullptr;
  wl_subsurface *padWindowSubsurface = nullptr;
#ifdef HAVE_FRACTIONAL_SCALE
  wp_viewport *padWindowAnchorViewport = nullptr;
  Bloque *padWindowAnchorBuffer = nullptr;
#endif
  bool hayConfigure = false, cerrada = false;
  int supAncho = 0, supAlto = 0;  /* logical size the compositor assigns to us */
  int bufAncho = 0, bufAlto = 0;  /* map in real pixels */
  int margenDer = 0, margenAb = 0;
  double ox = 0.0, oy = 0.0;      /* the card's corner in the monitor's pixels */
  double escalaGeom = 0.0;        /* scale the current crop was computed with */
  /* and the MONITOR's scale then. The double-size panel carries its fixed size, so `hud.scale()` does not change when the
     compositor announces its real scale (here it goes from 1.50 to 1.80), the crop was not remade and the mouse was
     measured with one scale and the window with another: the hits fell 20 % off (the cross did not close and the slider
     jumped to its limit; Rodolfo saw it with 0.84). */
  double escalaMonGeom = 0.0;
  bool sucio = false;             /* the panel asks to be painted: it is painted ONCE per batch of events */
  enum class BufferWait { None, CurrentSize, Pool };
  BufferWait bufferWait = BufferWait::None;
  /* the veil (experimental branch): with the panel open over a game, a transparent layer that covers the whole screen under
     the panel. It keeps the mouse: the game sees neither movement nor clicks, its locked cursor is released, and a click on
     the veil closes the panel (the game gets control back). It is created before the panel's layer so as to stay under
     it. */
  wl_surface *veloSurf = nullptr;
  zwlr_layer_surface_v1 *veloLayer = nullptr;
  bool veloConfigurado = false, ratonEnVelo = false;
  /* (v1.18) the veil alone (Overlay::ponSoloVelo): what the mouse does over it, raw */
  int beamAlpha = 0;  // A separate, input-transparent desktop attenuation surface.
  bool veloCrudo = false;
  double veloX = 0.0, veloY = 0.0;
  std::deque<Overlay::Raton> ratones;
  depthdiag::PointerDrag depthPointer;
  std::optional<float> depthPointerPosition;
  int veloAncho = 0, veloAlto = 0;
#ifdef HAVE_FRACTIONAL_SCALE
  wp_viewport *veloViewport = nullptr;
#endif
  /* the theme's arrow: KWin does not put it by itself, and over a game that hides its cursor nothing was seen */
#ifdef HAVE_WAYLAND_CURSOR
  wl_cursor_theme *temaCursor = nullptr;
  int temaEscala = 0;
#endif
  wl_surface *cursorSurf = nullptr;
  /* (v1.58) the hub's cursor (cursor3d.h) */
#ifdef HAVE_FRACTIONAL_SCALE
  wp_viewport *cursorViewport = nullptr;
#endif
#ifdef HAVE_POINTER_WARP
  wp_pointer_warp_v1 *warper = nullptr;
#endif
  bool warpPending = false;   /* (v1.59) */
  bool bigShown = true;
  int styleShown = 1;   /* (2.0) the hub's or the controller's (Overlay::cursorStyle) */
  std::string cursorLogged;   /* (3.1) the last shape said in the log */
  bool cursorOculto = false, pointerIn = false, colourSet = false, pulsePending = false;
  float colour[3] = {0.40f, 0.72f, 1.0f}, colourShown[3] = {-1.0f, -1.0f, -1.0f};
  double pulseFrom = -1.0, cursorAt = -1.0;
  bool conexionCaida = false;     /* the compositor closed the layer's connection */

  // Leave room for a resize even when the compositor still holds all three current buffers.
  static constexpr int maxBuffersPerSize = 3;
  static constexpr size_t maxCanvasBuffers = 4;
  struct Bloque {
    wl_shm_pool *pozo = nullptr;
    wl_buffer *buf = nullptr;
    uint8_t *mapa = nullptr;
    size_t tam = 0;
    int fd = -1;
    int ancho = 0, alto = 0;
    bool libre = true;
    Impl *canvasOwner = nullptr;
    /* (v1.18) repainting by areas: `pintado` = it carries a whole frame of this same box; `falta` (x0, y0, x1, y1), what was
       repainted in the frames that went to other canvases while this one waited: it is due when it is used again */
    bool pintado = false;
    int falta[4] = {0, 0, 0, 0};
  };
  std::vector<Bloque *> bloques;
  Bloque *ultimoBloque = nullptr;   /* the one being seen: that of the last frame sent */
  /* (v1.18) the box the last frame was painted with (if it changes, everything again) and wl_compositor's version (since 4
     it can be said which piece of the canvas changed) */
  double pintOx = -1.0, pintOy = -1.0;
  int pintAncho = 0, pintAlto = 0;
  uint32_t compVersion = 1;
  /* (v1.18) the animations' pace: after sending a frame with something still on its way the compositor is asked to say when
     it has painted it, and the next one is painted then: one per screen frame, no more and no less */
  wl_callback *animationFrame = nullptr;
  double tCuadroPedidoMono = 0.0;   /* (3.0.48) for the paint trace */
  double tCuadroPedido = 0.0;
  /* (v1.18) the compositor has a whole frame of ours up: false on removing the card, on remaking the layer or if a frame
     could not be sent. Without it no pieces are valid: the frame that comes is painted and sent whole */
  bool lienzoPuesto = false;
  /* (v1.18) The panel's appearance, made by the compositor. Before, the panel was repainted whole on each frame of the
     appearance (MEASURED on 4K: 9 frames of 12-20 ms of painting plus 3-5 of conversion, at ~23 ms each: 43 per second).
     Now it is painted ONCE, already whole, on a canvas with `filasDeMas` rows of veil below, and on each frame the
     compositor is only told which piece to show (wp_viewport: `filaFuente` rows further down, that is the interface further
     up) and with how much opacity (wp_alpha_modifier_surface_v1). The same movement as before comes out: everything rises
     from the pill and becomes opaque. The viewport and the opacity protocol are needed (KWin has them); otherwise, the
     earlier way */
  int filasDeMas = 0;
  double filaFuente = 0.0;
  bool fuentePuesta = false;
  bool aparSola = false;   /* whoever shows the panel asked for this appearance (Overlay::aparicion) */
#ifdef HAVE_ALFA_MOD
  wp_alpha_modifier_v1 *alfaMgr = nullptr;
  wp_alpha_modifier_surface_v1 *alfaSup = nullptr;
#endif
  int altoLienzo() const { return bufAlto + filasDeMas; }
  bool matchesCanvas(const Bloque &block) const {
    return block.ancho == bufAncho && block.alto == altoLienzo();
  }
  void setCanvasSize(int width, int height, int extraRows) {
    if (width != bufAncho || height + extraRows != altoLienzo()) bufferWait = BufferWait::None;
    bufAncho = width;
    bufAlto = height;
    filasDeMas = extraRows;
    if (extraRows == 0) filaFuente = 0.0;
  }
  bool puedeAparecerSola() const {
#if defined(HAVE_ALFA_MOD) && defined(HAVE_FRACTIONAL_SCALE)
    static const bool no = entornoOdyssey("ODYSSEYVK_APARICION_PINTADA") != nullptr;   /* the earlier way, to compare */
    return alfaMgr && viewport && !no;
#else
    return false;
#endif
  }
  /* the piece of the canvas shown: its `bufAlto` rows from `filaFuente` (it goes with the next commit) */
  void ponFuente() {
#ifdef HAVE_FRACTIONAL_SCALE
    if (!viewport) return;
    if (filasDeMas > 0 && bufAncho > 0 && bufAlto > 0) {
      const double f = std::max(0.0, std::min((double)filasDeMas, filaFuente));
      wp_viewport_set_source(viewport, wl_fixed_from_int(0), wl_fixed_from_double(f), wl_fixed_from_int(bufAncho), wl_fixed_from_int(bufAlto));
      fuentePuesta = true;
    } else if (fuentePuesta) {
      wp_viewport_set_source(viewport, wl_fixed_from_int(-1), wl_fixed_from_int(-1), wl_fixed_from_int(-1), wl_fixed_from_int(-1));
      fuentePuesta = false;
    }
#endif
  }
  static void cuadroAnim(void *data, wl_callback *cb, uint32_t) {
    paintTrace("callback %.1f ms", (paintTraceNow() - static_cast<Impl *>(data)->tCuadroPedidoMono) * 1000.0);
    static_cast<Impl *>(data)->animationFrame = nullptr;
    wl_callback_destroy(cb);
  }
  static const struct wl_callback_listener cuadroAnimListener;
  Bloque *barraBloque = nullptr;   /* the pixel of the task bar entry (v1.04) */
  Bloque *veloBloque = nullptr;    /* the veil's transparent canvas (experimental branch) */
  std::vector<float> acum;        /* premultiplied RGBA, to blend as the GPU does */

  Hud hud;
  bool atlasListo = false;
  bool tarjetaPuesta = false;
  int golpeVisto = Hud::HitNone;
  /* the settings panel: the slider being dragged, what was under the mouse last time (so as not to repaint too much) and
     the hits waiting for whoever shows it */
  /* (v1.16, PR #1) the slider being dragged lives in the interface's state: hud.state().arrastrando */
  /* moving the panel: it is grabbed by the header and the layer follows the mouse changing its margins */
  bool moviendo = false, panelMontado = false;
  /* resizing the panel with its corner (experimental branch): the size it started from, in canvas points, and where it was
     grabbed; and whether the corner's arrow is on */
  bool redimensionando = false, cursorEsquina = false;
  /* (v1.61, Noa3's PR #5) the panel's bar on the right: held with the left button, where it was taken inside the thumb, and whether the
     pointer is on it (for the up and down cursor) */
  bool arrastrandoScroll = false, cursorBarra = false;
  bool draggingLetters = false;   /* (v1.74) */
  /* (v1.79) an option pressed (-1 = none): let go where it was it is a click, and moved it is dragged to another place; where it was pressed.
     And the interface's edges: when one was last let go without moving it (the second time, the width it comes with) */
  int tilePressed = -1;
  int tabPressed = -1;   /* A release over the tab opens it if the gesture stayed a click. */
  double tabX = 0.0;
  bool edgeMoved = false;
  double tileX = 0.0, edgeX = 0.0, edgeClick = -1.0;
  int cursorShape = 0;   /* 0 the usual one, 1 an edge, 2 an option in the hand */
  float scrollAgarre = 0.0f;
  float agarreAncho = 0.0f, agarreAlto = 0.0f;
  uint32_t serialPuntero = 0;
  bool esperaMov = false;
  bool resizePending = false;
  double tMov = 0.0;
  static void cuadroMov(void *data, wl_callback *cb, uint32_t) {
    static_cast<Impl *>(data)->esperaMov = false;
    wl_callback_destroy(cb);
  }
  static const struct wl_callback_listener cuadroMovListener;
  double agarreX = 0.0, agarreY = 0.0, supX = 0.0, supY = 0.0;
  /* (3.1) the window taken by its edges: which (panelwindow::Edge bits), the window then and where the pointer was on the screen */
  int resizeEdges = 0, cursorEdges = 0;
  panelwindow::Box resizeFrom;
  double resizeFromX = 0.0, resizeFromY = 0.0;
  /* (3.1) the tab row managed by dragging: a category's tile pressed (its row; it is a click if let go without moving) and the row's ground */
  int cardPressed = -1;
  bool rowPressed = false;
  double pressX = 0.0, pressY = 0.0;
  int margenIzq = 0, margenArr = 0, logAncho = 0, logAlto = 0;
  int panelMode = -1;   /* (3.1) the panel's last placing: 1 the whole screen, 0 its window */
  long firmaVista = -1;
  std::vector<Overlay::Golpe> golpes;
  double ratonX = -1.0, ratonY = -1.0;
  padframe::Control padWindowPressed = padframe::Control::None;
  bool padWindowHover = false, padWindowGripHover = false, padCursor = false;
  bool ratonDentro = false;
  std::string accion;
  std::string titulo, cuerpo;
  std::string aviso;
  std::string pistaMonitor;

  ~Impl() {
    rest.phase = attract::Rest::Off;
    restTick();
    quitaVelo();
#ifdef HAVE_WAYLAND_CURSOR
    if (temaCursor) wl_cursor_theme_destroy(temaCursor);
#endif
#ifdef HAVE_FRACTIONAL_SCALE
    if (cursorViewport) wp_viewport_destroy(cursorViewport);
#endif
#ifdef HAVE_POINTER_WARP
    if (warper) wp_pointer_warp_v1_destroy(warper);
#endif
    for (Bloque *k : cursorBlocks) freeBlock(k);
    cursorBlocks.clear();
    if (cursorSurf) wl_surface_destroy(cursorSurf);
    quitaBarra();
    if (wmBase) xdg_wm_base_destroy(wmBase);
    limpiaTarjeta();
    if (padFrameMapped) wl_callback_destroy(padFrameMapped);
    if (padWindowSubsurface) wl_subsurface_destroy(padWindowSubsurface);
#ifdef HAVE_FRACTIONAL_SCALE
    if (padWindowAnchorViewport) wp_viewport_destroy(padWindowAnchorViewport);
    if (padWindowAnchorBuffer) freeBlock(padWindowAnchorBuffer);
#endif
    if (padWindowAnchor) wl_surface_destroy(padWindowAnchor);
    liberaBloques(true);
#ifdef HAVE_FRACTIONAL_SCALE
    if (escalaSuperf) wp_fractional_scale_v1_destroy(escalaSuperf);
    if (viewport) wp_viewport_destroy(viewport);
    if (viewporter) wp_viewporter_destroy(viewporter);
    if (escalaMgr) wp_fractional_scale_manager_v1_destroy(escalaMgr);
#ifdef HAVE_EXT_FONDO
    if (fondo) ext_background_effect_surface_v1_destroy(fondo);
    if (fondoMgr) ext_background_effect_manager_v1_destroy(fondoMgr);
#endif
#ifdef HAVE_ALFA_MOD
    if (alfaSup) wp_alpha_modifier_surface_v1_destroy(alfaSup);
    if (alfaMgr) wp_alpha_modifier_v1_destroy(alfaMgr);
#endif
#ifdef HAVE_KWIN_BLUR
    if (blur) org_kde_kwin_blur_release(blur);
    if (blurMgr) org_kde_kwin_blur_manager_destroy(blurMgr);
#endif
#endif
    if (surf) wl_surface_destroy(surf);
    if (pointer) wl_pointer_destroy(pointer);
    if (keyboard) wl_keyboard_destroy(keyboard);
#ifdef HAVE_XKBCOMMON
    if (xkbEstado) xkb_state_unref(xkbEstado);
    if (xkbMapa) xkb_keymap_unref(xkbMapa);
    if (xkbCtx) xkb_context_unref(xkbCtx);
#endif
    if (seat) wl_seat_destroy(seat);
    for (Monitor *m : monitores)
      if (m->obj) wl_output_destroy(m->obj);   /* the compositor destroys the zxdg_output ones */
    if (shell) zwlr_layer_shell_v1_destroy(shell);
    if (shm) wl_shm_destroy(shm);
    if (comp) wl_compositor_destroy(comp);
    if (registry) wl_registry_destroy(registry);
    if (dpy) wl_display_disconnect(dpy);
    for (Monitor *m : monitores) delete m;
    monitores.clear();
  }

  /* ---------- the task bar entry (v1.04) ---------- */
  static void wmPing(void *, xdg_wm_base *b, uint32_t serie) { xdg_wm_base_pong(b, serie); }
  static void barraConfigura(void *data, xdg_surface *xs, uint32_t serie) {
    Impl *s = static_cast<Impl *>(data);
    xdg_surface_ack_configure(xs, serie);
    if (s->barraBloque && s->barraSurf) {
      wl_surface_attach(s->barraSurf, s->barraBloque->buf, 0, 0);
      wl_surface_damage(s->barraSurf, 0, 0, 1, 1);
      wl_surface_commit(s->barraSurf);
    }
  }
  static void topConfigura(void *, xdg_toplevel *, int32_t, int32_t, wl_array *) {}
  static void topCierra(void *data, xdg_toplevel *) { static_cast<Impl *>(data)->barraCerrada = true; }
  static void topLimites(void *, xdg_toplevel *, int32_t, int32_t) {}
  static void topCapacidades(void *, xdg_toplevel *, wl_array *) {}
  void ponBarra(const std::string &titulo) {
    if (barraTop) {   /* it is already there: only the new title (v1.07: on changing language) */
      xdg_toplevel_set_title(barraTop, titulo.c_str());
      wl_display_flush(dpy);
      return;
    }
    if (!wmBase || !comp || !shm) return;
    static const xdg_wm_base_listener wl = {wmPing};
    static const xdg_surface_listener sl = {barraConfigura};
    static const xdg_toplevel_listener tl = {topConfigura, topCierra, topLimites, topCapacidades};
    xdg_wm_base_add_listener(wmBase, &wl, this);
    barraSurf = wl_compositor_create_surface(comp);
    std::string e;
    barraBloque = nuevoBloque(shm, 1, 1, &e);   /* a transparent pixel: the window is not seen */
    wl_region *nada = wl_compositor_create_region(comp);
    wl_surface_set_input_region(barraSurf, nada);   /* and the mouse goes through it */
    wl_region_destroy(nada);
    barraXdg = xdg_wm_base_get_xdg_surface(wmBase, barraSurf);
    xdg_surface_add_listener(barraXdg, &sl, this);
    barraTop = xdg_surface_get_toplevel(barraXdg);
    xdg_toplevel_add_listener(barraTop, &tl, this);
    xdg_toplevel_set_title(barraTop, titulo.c_str());
    xdg_toplevel_set_app_id(barraTop, hubidentity::kAppId);
    wl_surface_commit(barraSurf);
    wl_display_flush(dpy);
  }
  void quitaBarra() {
    if (barraTop) xdg_toplevel_destroy(barraTop);
    if (barraXdg) xdg_surface_destroy(barraXdg);
    if (barraSurf) wl_surface_destroy(barraSurf);
    barraTop = nullptr, barraXdg = nullptr, barraSurf = nullptr;
    if (barraBloque) {
      wl_buffer_destroy(barraBloque->buf);
      wl_shm_pool_destroy(barraBloque->pozo);
      ::munmap(barraBloque->mapa, barraBloque->tam);
      ::close(barraBloque->fd);
      delete barraBloque;
      barraBloque = nullptr;
    }
    if (dpy) wl_display_flush(dpy);
  }

  /* ---------- the veil and the arrow (experimental branch) ---------- */
  static void veloConfigure(void *data, zwlr_layer_surface_v1 *ls, uint32_t serial, uint32_t w, uint32_t h) {
    Impl *s = static_cast<Impl *>(data);
    zwlr_layer_surface_v1_ack_configure(ls, serial);
    if (w == 0 || h == 0 || (s->veloConfigurado && (int)w == s->veloAncho && (int)h == s->veloAlto)) return;
    s->veloAncho = (int)w, s->veloAlto = (int)h;
    std::string e;
    /* transparent: with the window's crop a pixel stretched to the screen is enough; without it, a canvas of the logical
       size (zeros = transparent) */
    bool estirado = false;
#ifdef HAVE_FRACTIONAL_SCALE
    if (s->viewporter) {
      if (!s->veloViewport) s->veloViewport = wp_viewporter_get_viewport(s->viewporter, s->veloSurf);
      wp_viewport_set_destination(s->veloViewport, (int)w, (int)h);
      estirado = s->veloViewport != nullptr;
    }
#endif
    if (s->veloBloque) {
      wl_buffer_destroy(s->veloBloque->buf);
      wl_shm_pool_destroy(s->veloBloque->pozo);
      ::munmap(s->veloBloque->mapa, s->veloBloque->tam);
      ::close(s->veloBloque->fd);
      delete s->veloBloque;
      s->veloBloque = nullptr;
    }
    if (s->beamAlpha && !estirado) return;
    s->veloBloque = nuevoBloque(s->shm, estirado ? 1 : (int)w, estirado ? 1 : (int)h, &e);
    if (!s->veloBloque) {
      if (s->beamAlpha) s->quitaVelo();
      std::fprintf(stderr, "[velo] sin lienzo: %s\n", e.c_str());
      return;
    }
    if (s->beamAlpha) {
      *reinterpret_cast<uint32_t *>(s->veloBloque->mapa) = uint32_t(s->beamAlpha) << 24;
    }
    wl_surface_attach(s->veloSurf, s->veloBloque->buf, 0, 0);
    wl_surface_damage(s->veloSurf, 0, 0, (int)w, (int)h);
    wl_surface_commit(s->veloSurf);
    s->veloConfigurado = true;
  }
  static void veloCerrado(void *data, zwlr_layer_surface_v1 *) { static_cast<Impl *>(data)->quitaVelo(); }

  /* ---------- (v1.72) the panel at rest: the covers (attract.h), in a layer of their own drawn on the card ---------- */
  wl_surface *restSurf = nullptr;
  wl_subsurface *restSub = nullptr;           /* of the panel's surface; a layer of its own only without wl_subcompositor */
  zwlr_layer_surface_v1 *restLayer = nullptr;
  wl_callback *restFrame = nullptr;
#ifdef HAVE_FRACTIONAL_SCALE
  wp_viewport *restViewport = nullptr;
#endif
  std::unique_ptr<AttractGl> restGl;
  std::vector<AttractGl::Cover> restCovers;
  AttractGl::Cover restCaption;   /* (v1.81) */
  attract::Rest rest;
  attract::Head restFace;
  bool headSeen = false;
  double headCm[3] = {0.0, 0.0, 60.0};
  double headAt = -1.0;   /* (1.98) when the last line of the face came: without any for a second, there is no camera */
  /* (1.98) the rest as the controller's carousel: in a box of the panel, turned by hand (`carTurn`), with the name of the one in front */
  bool carousel = false;
  double carTurn = 0.0;
  AttractGl::Cover carLabel;
  /* what it drew, for the log (measure before supposing): frames, the longest gap between two, how many took over a refresh and a half more
     than the usual one, and how many times the compositor called */
  double restCall = 0.0, restCalled = -1.0;
  int restSkip = 0;
  long restFrames = 0, restCalls = 0, restLate = 0;
  double restGap = 0.0, restUsual = 0.0;
  bool restHere = false;          /* the mouse is on it (with a layer of its own) */
  bool restMouse = false;         /* (subsurface) the mouse is still the panel's, hidden and without hovering anything */
  int restW = 0, restH = 0;
  double restX = 0.0, restY = 0.0, restAt = 0.0, restDrawn = -1.0, touched = clockNow();
  static void restConfigure(void *data, zwlr_layer_surface_v1 *ls, uint32_t serial, uint32_t w, uint32_t h) {
    zwlr_layer_surface_v1_ack_configure(ls, serial);
    static_cast<Impl *>(data)->restOpen((int)w, (int)h);
  }
  /* `w` x `h`: the size of the whole monitor in the compositor's points */
  void restOpen(int w, int h, int boxW = 0, int boxH = 0) {
    if (restGl || w <= 0 || h <= 0) return;
    int pw = w, ph = h;
#ifdef HAVE_FRACTIONAL_SCALE
    if (viewporter) {
      if (!restViewport) restViewport = wp_viewporter_get_viewport(viewporter, restSurf);
      wp_viewport_set_destination(restViewport, w, h);
      pw = std::max(w, anchoE), ph = std::max(h, altoE);
      if (boxW > 0 && boxH > 0) pw = boxW, ph = boxH;   /* (1.98) the carousel's box, in the screen's pixels */
    }
#endif
    std::string e;
    auto gl = std::make_unique<AttractGl>();
    if (!gl->open(dpy, restSurf, pw, ph, restCovers, &e, restCaption.w > 0 ? &restCaption : nullptr)) {
      std::printf("[rest] the covers cannot be drawn: %s\n", e.c_str());
      std::fflush(stdout);
      rest.phase = attract::Rest::Off;
      return;   /* it is taken away outside the callback (restTick) */
    }
    restCovers.clear(), restCaption = AttractGl::Cover{};
    restGl = std::move(gl);
    if (carousel) restGl->label(carLabel);
    restAt = clockNow(), rest.since = restAt;
    restPaint();
  }
  static void restClosed(void *data, zwlr_layer_surface_v1 *) { static_cast<Impl *>(data)->rest.phase = attract::Rest::Off; }
  static const struct zwlr_layer_surface_v1_listener restListener;
  static void restDone(void *data, wl_callback *cb, uint32_t) {
    Impl *s = static_cast<Impl *>(data);
    wl_callback_destroy(cb);
    s->restFrame = nullptr;
    if (s->rest.shown()) s->restPaint();
  }
  static const struct wl_callback_listener restFrameListener;
  void restPaint() {
    if (!restGl || !restSurf) return;
    const double now = clockNow();
    rest.step(now, now, 1.0, true);   /* from one phase to the next */
    if (!rest.shown()) return;
    restFrame = wl_surface_frame(restSurf);
    wl_callback_add_listener(restFrame, &restFrameListener, this);
    restCalls++;
    /* each refresh of the screen, or one of every two (three, four) over 100 Hz: always the same number, as a cap in between shows some
       twice. `restCall` is the compositor's own pace */
    if (restCalled > 0.0) restCall = restCall > 0.0 ? restCall + 0.1 * (std::min(now - restCalled, 2.0 * restCall) - restCall) : now - restCalled;
    restCalled = now;
    const int each = restCall > 0.0 ? std::max(1, (int)std::ceil(0.0099 / restCall - 0.05)) : 1;
    if (restDrawn >= 0.0 && ++restSkip < each) {   /* 60 a second are enough for an ornament */
      wl_surface_commit(restSurf);
      return;
    }
    if (restDrawn >= 0.0) {
      const double gap = now - restDrawn;
      restUsual = restUsual > 0.0 ? restUsual + 0.05 * (std::min(gap, 2.0 * restUsual) - restUsual) : gap;
      restGap = std::max(restGap, gap), restLate += gap > 1.5 * restUsual;
    }
    restFrames++;
    restSkip = 0;
    /* (1.98) without a camera the covers still move a little, as a seated person looking at them would (Rodolfo, with the test's fake face:
       «que si se muevan como aqui, pero solo poco agresivo, sin la camara», «justo como ahorita en el nuevo»): that face's path, 18 cm to
       the sides and 2.5 up and down, slowly. With a camera, its face (and without one in sight, back to the middle, as always) */
    const double faceDt = restDrawn >= 0.0 ? now - restDrawn : 0.0;
    if (carousel) {
      float accent[3];
      hud.cursorAccent(accent);
      restGl->steer(carTurn, accent);
    }
    if (!carousel && (headAt < 0.0 || now - headAt > 1.0)) {
      const double t = now - restAt;
      restFace.follow(true, 18.0 * std::sin(1.3 * t), 2.5 * std::sin(0.5 * t), 60.0, faceDt);
    } else {
      restFace.follow(headSeen, headCm[0], headCm[1], headCm[2], faceDt);
    }
    restGl->head(restFace.x, restFace.y);
    restDrawn = now;
    std::string e;
    if (!restGl->draw(rest.amount(now), now - restAt, &e)) {
      std::printf("[rest] %s\n", e.c_str());
      std::fflush(stdout);
      rest.phase = attract::Rest::Off;
    }
  }
  /* as a subsurface it never takes the mouse (KWin sends no enter for one that appears under a mouse that is still, nor another one for the
     panel when it goes): it stays on the panel, which wakes it. These are what that enter and that leave did */
  /* (1.98) not the carousel: it is a box of the panel, whose mouse it does not take (the panel lets it go when the mouse is used) */
  bool restRules() const { return restSub && !carousel && (rest.phase == attract::Rest::Entering || rest.phase == attract::Rest::On); }
  void restTakesMouse() {
    if (carousel) return;   /* (1.98) the carousel is only a box of the panel: the mouse goes on being the panel's (and moving it wakes it) */
    restMouse = true;
    restX = restY = -1.0;
    if (ratonDentro && escala > 0.0) restX = (ratonX - ox) / escala, restY = (ratonY - oy) / escala;
    hud.setMouse(-1.0f, -1.0f);
    firmaVista = -1;
    if (pointer && pointerIn && !ratonEnVelo) wl_pointer_set_cursor(pointer, serialPuntero, nullptr, 0, 0);
  }
  void restGivesMouse() {
    if (!restMouse) return;
    restMouse = false;
    if (ratonDentro) hud.restoreMouse((float)ratonX, (float)ratonY);
    firmaVista = -1;
    cursorEsquina = cursorBarra = false, cursorShape = 0;
    if (pointerIn && !ratonEnVelo) ponCursor(serialPuntero);
  }
  /* they go back; from now on the mouse is the panel's again */
  void restOut() {
    const double now = clockNow();
    if (!carousel) touched = now;
    if (rest.phase != attract::Rest::Entering && rest.phase != attract::Rest::On) return;
    rest.wake(now);
    restGivesMouse();
    if (restLayer && restSurf && comp) {
      wl_region *none = wl_compositor_create_region(comp);
      wl_surface_set_input_region(restSurf, none);
      wl_region_destroy(none);
      wl_surface_commit(restSurf);
    }
  }
  /* outside the callbacks: what has gone is taken away */
  void restTick() {
    if (restRules() && elegido && elegido->anchoLog > 0 && (elegido->anchoLog != restW || elegido->altoLog != restH)) restOut();   /* the monitor's scale or mode has changed */
    // A hidden subsurface can stop getting frame callbacks during the fade. Release it on
    // the panel clock too, so the next controller visit can create a fresh carousel.
    if (restSurf && rest.phase == attract::Rest::Leaving) {
      const double now = clockNow();
      rest.step(now, now, 0.0, false);
    }
    if (!restSurf || rest.shown()) return;
    restGivesMouse();
    if (restFrames > 1) {
      std::printf("[rest] %ld frames in %.1f s (%ld calls of the compositor): the usual gap %.1f ms, the longest %.1f, %ld late\n", restFrames, clockNow() - restAt, restCalls, 1000.0 * restUsual,
                  1000.0 * restGap, restLate);
      std::fflush(stdout);
    }
    restFrames = restCalls = restLate = 0, restGap = restUsual = restCall = 0.0, restCalled = -1.0, restSkip = 0;
    restGl.reset();
    restCovers.clear();
    if (restFrame) wl_callback_destroy(restFrame);
    restFrame = nullptr;
#ifdef HAVE_FRACTIONAL_SCALE
    if (restViewport) wp_viewport_destroy(restViewport);
    restViewport = nullptr;
#endif
    if (restSub) wl_subsurface_destroy(restSub);
    if (restLayer) zwlr_layer_surface_v1_destroy(restLayer);
    if (restSurf) wl_surface_destroy(restSurf);
    restSub = nullptr, restLayer = nullptr, restSurf = nullptr, restHere = false, restDrawn = -1.0;
    if (!carousel) touched = clockNow();  // Closing a controller view is not mouse input.
    carousel = false, carLabel = AttractGl::Cover{};
    if (dpy) wl_display_flush(dpy);
  }
  static const struct zwlr_layer_surface_v1_listener veloListener;
  void ponVelo() {
    if (veloSurf || !comp || !shell || !shm) return;
    pulsePending = !beamAlpha;
    veloSurf = wl_compositor_create_surface(comp);
    veloLayer = zwlr_layer_shell_v1_get_layer_surface(shell, veloSurf, elegido ? elegido->obj : nullptr,
                                                      ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, beamAlpha ? "spatialhub-desktop-beam" : "odysseyvk-velo");
    if (!veloLayer) {
      wl_surface_destroy(veloSurf);
      veloSurf = nullptr;
      return;
    }
    zwlr_layer_surface_v1_add_listener(veloLayer, &veloListener, this);
    zwlr_layer_surface_v1_set_anchor(veloLayer, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
                                                    ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_size(veloLayer, 0, 0);
    zwlr_layer_surface_v1_set_exclusive_zone(veloLayer, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(veloLayer, 0);
    if (beamAlpha) {
      wl_region *empty = wl_compositor_create_region(comp);
      wl_surface_set_input_region(veloSurf, empty);
      wl_region_destroy(empty);
    }
    wl_surface_commit(veloSurf);
    if (beamAlpha) { wl_display_flush(dpy); return; }
    for (int intento = 0; intento < 40 && !veloConfigurado && veloSurf; ++intento)
      if (esperar(50) < 0) break;
    std::printf("[velo] %s\n", !veloConfigurado ? "el compositor no lo configuro"
                                : veloCrudo ? "puesto: el raton es de la pastilla y el juego sigue siendo la ventana activa"
                                            : "puesto: el raton es del panel mientras este abierto");
    std::fflush(stdout);
  }
  void quitaVelo() {
#ifdef HAVE_FRACTIONAL_SCALE
    if (veloViewport) wp_viewport_destroy(veloViewport);
    veloViewport = nullptr;
#endif
    if (veloLayer) zwlr_layer_surface_v1_destroy(veloLayer);
    if (veloSurf) wl_surface_destroy(veloSurf);
    veloLayer = nullptr, veloSurf = nullptr;
    veloConfigurado = false, ratonEnVelo = false;
    veloCrudo = false;
    warpPending = false;   /* (v1.69) a «to the centre» nobody came in for is not the next veil's */
    ratones.clear();
    if (veloBloque) {
      wl_buffer_destroy(veloBloque->buf);
      wl_shm_pool_destroy(veloBloque->pozo);
      ::munmap(veloBloque->mapa, veloBloque->tam);
      ::close(veloBloque->fd);
      delete veloBloque;
      veloBloque = nullptr;
    }
    if (dpy) wl_display_flush(dpy);
  }
  std::vector<Bloque *> cursorBlocks;
  static double clockNow() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
  }
  /* (v1.58) the hub's own cursor, at the screen's pixels. False if it cannot be (then, the theme's) */
  bool putJewel(uint32_t serial) {
    if (!pointer || !shm || !comp) return false;
    float rgb[3] = {colour[0], colour[1], colour[2]};
    if (!colourSet) hud.cursorAccent(rgb);
    const double now = clockNow();
    double pulse = pulseFrom >= 0.0 ? (now - pulseFrom) / cursor3d::kPulse : -1.0;
    if (pulse >= 1.0) pulse = pulseFrom = -1.0;
    const int tall = elegido && elegido->altoFis > 0 ? elegido->altoFis : altoE > 0 ? altoE : 1080;
    double sc = elegido && elegido->anchoLog > 0 && elegido->anchoFis > 0 ? (double)elegido->anchoFis / elegido->anchoLog : escala;
    if (elegido && (elegido->transformacion & 1u) && elegido->altoLog > 0) sc = (double)elegido->anchoFis / elegido->altoLog;
    sc = std::max(1.0, std::min(4.0, sc));
    /* (3.1) the controller's pointer over an edge that resizes (or the scroll bar, the interface's width): the same double arrow as the
       mouse's theme cursor there (panel_window.h arrowFor), drawn in its style */
    const int arrow = panelwindow::arrowForName(cursorName());
    const int style = effectiveCursorStyle();
    const cursor3d::Image im = arrow != panelwindow::NoArrow ? cursor3d::drawResize(cursor3d::sizeFor(tall), rgb, arrow, style != 2)
                               : style == 2 ? cursor3d::drawDot(cursor3d::sizeFor(tall), rgb, (float)pulse)
                                            : cursor3d::draw(cursor3d::sizeFor(tall), rgb, (float)pulse);
    Bloque *b = nullptr;
    for (Bloque *k : cursorBlocks)
      if (k->libre && k->ancho == im.w && k->alto == im.h) b = k;
    if (!b) {
      for (size_t i = 0; i < cursorBlocks.size();) {   /* those of another size that are no longer on the screen */
        Bloque *k = cursorBlocks[i];
        if (k->libre && cursorBlocks.size() > 3) freeBlock(k), cursorBlocks.erase(cursorBlocks.begin() + (long)i);
        else i++;
      }
      std::string e;
      b = nuevoBloque(shm, im.w, im.h, &e);
      if (!b) return false;
      cursorBlocks.push_back(b);
    }
    std::memcpy(b->mapa, im.bgra.data(), im.bgra.size());
    b->libre = false;
    if (!cursorSurf) cursorSurf = wl_compositor_create_surface(comp);
    int whole = 1;
#ifdef HAVE_FRACTIONAL_SCALE
    if (viewporter) {
      if (!cursorViewport) cursorViewport = wp_viewporter_get_viewport(viewporter, cursorSurf);
      wp_viewport_set_destination(cursorViewport, std::max(1, (int)std::lround(im.w / sc)), std::max(1, (int)std::lround(im.h / sc)));
    } else
#endif
      whole = (int)std::lround(sc) == 2 ? 2 : (int)std::lround(sc) == 4 ? 4 : 1, sc = whole;
    wl_surface_set_buffer_scale(cursorSurf, whole);
    wl_surface_attach(cursorSurf, b->buf, 0, 0);
    wl_surface_damage(cursorSurf, 0, 0, im.w, im.h);
    wl_surface_commit(cursorSurf);
    wl_pointer_set_cursor(pointer, serial, cursorSurf, (int)std::lround(im.hotX / sc), (int)std::lround(im.hotY / sc));
    for (int k = 0; k < 3; k++) colourShown[k] = rgb[k];
    cursorAt = now;
    return true;
  }
  static void freeBlock(Bloque *k) {
    wl_buffer_destroy(k->buf);
    wl_shm_pool_destroy(k->pozo);
    ::munmap(k->mapa, k->tam);
    ::close(k->fd);
    delete k;
  }
  int effectiveCursorStyle() const {
    // A decoration can remain mapped after the physical mouse takes over.
    if (hud.state().padWindowFrame.canvas.w > 0) return padCursor ? 2 : 0;
    return Overlay::cursorStyle(padCursor);
  }
  const char *cursorName() const {
    if (const char *e = panelwindow::cursorFor(cursorEdges)) return e;
    return cursorEsquina ? "se-resize" : cursorBarra ? "ns-resize" : cursorShape == 1 ? "ew-resize" : cursorShape == 2 ? "grabbing" : nullptr;
  }
  /* the ring, while it opens, and the colour if the mode changed */
  void cursorTick() {
    if (!pointerIn || cursorOculto || restMouse) return;
    const int style = effectiveCursorStyle();
    if (style != 2 && (cursorEsquina || cursorBarra || cursorShape != 0 || cursorEdges != 0) && styleShown != 2) return;
    if (style != styleShown) {
      styleShown = style, bigShown = style != 0;
      ponCursor(serialPuntero, cursorName());
      wl_display_flush(dpy);
    }
    if (!bigShown) return;
    const double now = clockNow();
    if (now - cursorAt < 0.015) return;
    float rgb[3] = {colour[0], colour[1], colour[2]};
    if (!colourSet) hud.cursorAccent(rgb);
    if (pulseFrom < 0.0 && rgb[0] == colourShown[0] && rgb[1] == colourShown[1] && rgb[2] == colourShown[2]) return;
    putJewel(serialPuntero);
    wl_display_flush(dpy);
  }
  /* the theme's arrow (XCURSOR_THEME / XCURSOR_SIZE), at double or triple if the screen is scaled */
  void ponCursor(uint32_t serial, const char *forma = nullptr) {
    if (cursorOculto && pointer) {   /* (v1.58) the viewer draws its own */
      wl_pointer_set_cursor(pointer, serial, nullptr, 0, 0);
      return;
    }
    styleShown = effectiveCursorStyle(), bigShown = styleShown != 0;
    {   /* (3.1) each change of shape in the log: which cursor the pointer was given, the theme's or the drawn one */
      const std::string now = std::string(forma ? forma : "default") + "/" + std::to_string(styleShown);
      if (now != cursorLogged) {
        cursorLogged = now;
        std::printf("[cursor] %s (%s)\n", forma ? forma : "default",
                    styleShown != 0 && panelwindow::arrowForName(forma) != panelwindow::NoArrow ? (styleShown == 2 ? "the controller's, drawn as a resize arrow" : "the hub's, drawn as a resize arrow")
                    : styleShown == 2 ? "the controller's dot" : forma ? "the theme's" : styleShown == 1 ? "the hub's" : "the theme's");
        std::fflush(stdout);
      }
    }
    /* (3.1) the hub's own cursors (the jewel and the controller's dot) on an edge that resizes: their own double arrow, in their style */
    if ((!forma || styleShown == 2 || panelwindow::arrowForName(forma) != panelwindow::NoArrow) && bigShown && putJewel(serial)) return;
#ifdef HAVE_FRACTIONAL_SCALE
    if (cursorViewport) wp_viewport_set_destination(cursorViewport, -1, -1);
#endif
#ifdef HAVE_WAYLAND_CURSOR
    if (!pointer || !shm || !comp) return;
    const char *tam = std::getenv("XCURSOR_SIZE");
    int base = tam ? std::atoi(tam) : 24;
    if (base <= 0) base = 24;
    auto flecha = [&](int esc) -> wl_cursor_image * {
      if (!temaCursor || temaEscala != esc) {
        if (temaCursor) wl_cursor_theme_destroy(temaCursor);
        temaCursor = wl_cursor_theme_load(std::getenv("XCURSOR_THEME"), base * esc, shm);
        temaEscala = esc;
      }
      if (!temaCursor) return nullptr;
      wl_cursor *c = forma ? wl_cursor_theme_get_cursor(temaCursor, forma) : nullptr;
      if (!c && forma) {   /* (3.1) a theme with the old X names only */
        static const char *const names[][2] = {{"w-resize", "left_side"}, {"e-resize", "right_side"}, {"n-resize", "top_side"}, {"s-resize", "bottom_side"},
                                               {"nw-resize", "top_left_corner"}, {"ne-resize", "top_right_corner"}, {"sw-resize", "bottom_left_corner"},
                                               {"se-resize", "bottom_right_corner"}};
        for (const auto &n : names)
          if (!std::strcmp(forma, n[0])) c = wl_cursor_theme_get_cursor(temaCursor, n[1]);
      }
      if (!c && forma) c = wl_cursor_theme_get_cursor(temaCursor, "size_fdiag");
      if (!c) c = wl_cursor_theme_get_cursor(temaCursor, "default");
      if (!c) c = wl_cursor_theme_get_cursor(temaCursor, "left_ptr");
      if (!c || c->image_count == 0) return nullptr;
      wl_cursor_image *im = c->images[0];
      /* a scaled surface's canvas has to be a multiple of its scale */
      return ((int)im->width % esc == 0 && (int)im->height % esc == 0) ? im : nullptr;
    };
    int esc = std::max(1, (int)std::ceil(escala - 0.01));
    wl_cursor_image *im = flecha(esc);
    if (!im && esc > 1) im = flecha(esc = 1);
    if (!im) return;
    wl_buffer *b = wl_cursor_image_get_buffer(im);
    if (!b) return;
    if (!cursorSurf) cursorSurf = wl_compositor_create_surface(comp);
    wl_surface_set_buffer_scale(cursorSurf, esc);
    wl_surface_attach(cursorSurf, b, 0, 0);
    wl_surface_damage(cursorSurf, 0, 0, (int)im->width, (int)im->height);
    wl_surface_commit(cursorSurf);
    wl_pointer_set_cursor(pointer, serial, cursorSurf, (int)im->hotspot_x / esc, (int)im->hotspot_y / esc);
#else
    (void)serial, (void)forma;
#endif
  }
  /* (3.1) the panel's window, for next time on this monitor (panel_window.h, util.cpp: ~/.config/spatialhub/panel-ventana, a line per
     monitor by its EDID key, in fractions of that screen). Its place is the layer's margins; its size the hud's box, in logical points */
  std::string windowKey() const {
    const std::string connector = elegido ? elegido->nombre : std::string();
    std::string key = pantallas::keyOf(connector);
    return key.empty() ? (connector.empty() ? std::string("default") : connector) : key;
  }
  double hudToLogical() const { return (double)hud.scale() / std::max(0.25, escala); }
  panelwindow::Box windowNow() const {
    const double k = hudToLogical();
    return {(float)margenIzq, (float)margenArr, (float)(hud.panelAnchoVisto() * k), (float)(hud.panelAltoVisto() * k)};
  }
  void guardaVentana() {
    if (logAncho <= 0 || logAlto <= 0 || !hud.state().windowLayout()) return;
    setPanelWindowKept(windowKey(), panelwindow::keep(windowNow(), (float)logAncho, (float)logAlto));
  }
  /* the window this monitor remembers, or the one it comes with; its size goes to the hud (in its points) */
  panelwindow::Box leeVentana() {
    panelwindow::Kept k;
    const float lw = (float)std::max(1, logAncho), lh = (float)std::max(1, logAlto);
    const panelwindow::Box b = panelWindowKept(windowKey(), &k) ? panelwindow::from(k, lw, lh) : panelwindow::first(lw, lh);
    const double k2 = hudToLogical();
    hud.state().panelAncho = (float)(b.w / k2), hud.state().panelAlto = (float)(b.h / k2);
    return b;
  }
  void ponMargenes(int izq, int arr) {
    margenIzq = izq, margenArr = arr;
    if (layer) zwlr_layer_surface_v1_set_margin(layer, margenArr, 0, 0, margenIzq);
  }

  /* ---------- shared memory ---------- */

  static Bloque *nuevoBloque(wl_shm *shm, int w, int h, std::string *err, Impl *canvasOwner = nullptr) {
    const int stride = w * 4;
    const size_t tam = (size_t)stride * (size_t)h;
    /* (v1.13) the name is deleted as soon as it is created: the compositor only needs the descriptor. Before, it stayed in
       /dev/shm for ever (in RAM): MEASURED on 26 Nov, 1183 files and 7.8 GB from one day of use, one for each canvas of the
       pill, the panel or the cards */
    char plantilla[] = "/dev/shm/odysseyvk-XXXXXX";
    int fd = ::mkstemp(plantilla);
    if (fd >= 0) ::unlink(plantilla);
    if (fd < 0) {
      char plantilla2[] = "/tmp/odysseyvk-XXXXXX";
      fd = ::mkstemp(plantilla2);
      if (fd >= 0) ::unlink(plantilla2);
      if (fd < 0) {
        if (err) *err = "no se pudo crear el mapa de memoria";
        return nullptr;
      }
    }
    if (::ftruncate(fd, (off_t)tam) != 0) {
      ::close(fd);
      if (err) *err = "no se pudo dar tamaño al mapa de memoria";
      return nullptr;
    }
    void *p = ::mmap(nullptr, tam, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
      ::close(fd);
      if (err) *err = "no se pudo mapear la memoria compartida";
      return nullptr;
    }
    wl_shm_pool *pozo = wl_shm_create_pool(shm, fd, (int32_t)tam);
    if (!pozo) {
      ::munmap(p, tam);
      ::close(fd);
      if (err) *err = "el compositor rechazó el charco de memoria compartida";
      return nullptr;
    }
    wl_buffer *b = wl_shm_pool_create_buffer(pozo, 0, w, h, stride, WL_SHM_FORMAT_ARGB8888);
    if (!b) {
      wl_shm_pool_destroy(pozo);
      ::munmap(p, tam);
      ::close(fd);
      if (err) *err = "el compositor rechazó el lienzo";
      return nullptr;
    }
    Bloque *bl = new Bloque();
    bl->pozo = pozo;
    bl->buf = b;
    bl->mapa = static_cast<uint8_t *>(p);
    bl->tam = tam;
    bl->fd = fd;
    bl->ancho = w;
    bl->alto = h;
    bl->canvasOwner = canvasOwner;
    std::memset(bl->mapa, 0, tam);
    wl_buffer_add_listener(b, &bufferListener, bl);
    return bl;
  }

  static void bufferReleased(void *data, wl_buffer *) {
    Bloque *bl = static_cast<Bloque *>(data);
    bl->libre = true;
    if (Impl *owner = bl->canvasOwner) {
      if (owner->matchesCanvas(*bl)) {
        owner->bufferWait = BufferWait::None;
      } else {
        owner->liberaBloques(false);
        if (owner->bufferWait == BufferWait::Pool) owner->bufferWait = BufferWait::None;
      }
    }
  }

  bool createPadWindowAnchor() {
#ifdef HAVE_FRACTIONAL_SCALE
    if (!subComp || !viewporter) return true;
    padWindowAnchorBuffer = nuevoBloque(shm, 1, 1, nullptr);
    if (!padWindowAnchorBuffer) return false;
    padWindowAnchor = wl_compositor_create_surface(comp);
    if (!padWindowAnchor) return false;
    padWindowAnchorViewport = wp_viewporter_get_viewport(viewporter, padWindowAnchor);
    if (!padWindowAnchorViewport) return false;
    wl_region *empty = wl_compositor_create_region(comp);
    if (!empty) return false;
    wl_surface_set_input_region(padWindowAnchor, empty);
    wl_region_destroy(empty);
    padWindowSubsurface = wl_subcompositor_get_subsurface(subComp, surf, padWindowAnchor);
    if (!padWindowSubsurface) return false;
#endif
    return true;
  }

  void placePadWindow(int x, int y) {
    if (padWindowSubsurface) wl_subsurface_set_position(padWindowSubsurface, x, y);
    else zwlr_layer_surface_v1_set_margin(layer, y, 0, 0, x);
  }

  void commitCanvas() {
    if (resizePending) {
      if (wl_callback *cb = wl_surface_frame(surf)) wl_callback_add_listener(cb, &cuadroMovListener, this);
      esperaMov = true;
      tMov = ahoraSeg();
      resizePending = false;
    }
    wl_surface_commit(surf);
    if (padWindowAnchor) wl_surface_commit(padWindowAnchor);
    if ((!pendingPadFrameViewer.empty() || pendingPadGuide) && !padFrameMapped) {
      // KWin can identify the layer window after it processes the first mapped buffer.
      static const wl_callback_listener mapped = {[](void *data, wl_callback *callback, uint32_t) {
        auto &s = *static_cast<Impl *>(data);
        wl_callback_destroy(callback);
        s.padFrameMapped = nullptr;
        if (std::exchange(s.pendingPadGuide, false))
          std::thread(WindowMonitor::excludePadGuide, s.supAncho, s.supAlto).detach();
        else if (!s.pendingPadFrameViewer.empty())
          std::thread(WindowMonitor::stackCapturedPadFrame, std::exchange(s.pendingPadFrameViewer, {})).detach();
      }};
      padFrameMapped = wl_display_sync(dpy);
      if (padFrameMapped) wl_callback_add_listener(padFrameMapped, &mapped, this);
    }
  }

  void updatePadWindowHover() {
    const auto &frame = hud.state().padWindowFrame;
    if (frame.canvas.w <= 0) return;
    const bool hover = ratonDentro && frame.close.contains(ratonX / escala, ratonY / escala);
    const bool gripHover = ratonDentro && frame.grip().contains(ratonX / escala, ratonY / escala);
    if (hover != padWindowHover || gripHover != padWindowGripHover) sucio = true;
    padWindowHover = hover;
    padWindowGripHover = gripHover;
  }

  static const struct wl_buffer_listener bufferListener;

  void liberaBloques(bool todos) {
    for (size_t i = 0; i < bloques.size();) {
      Bloque *bl = bloques[i];
      if (!todos && (!bl->libre || bl == ultimoBloque || matchesCanvas(*bl))) {
        ++i;
        continue;
      }
      if (bl == ultimoBloque) ultimoBloque = nullptr;
      freeBlock(bl);
      bloques.erase(bloques.begin() + (long)i);
    }
  }

  /* ---------- drawing the card ---------- */

  /* Desktop height in logical points. The monitor is 3840x2160 physical but with the desktop's scale at 150 % the desktop
     measures 1440 high: the card is measured there, otherwise it comes out 50 % larger than any normal window. */
  int regionCuadrada[4] = {-1, -1, -1, -1};  /* the last input box sent to the layer */
#ifdef HAVE_SDBUS
  ColumnPointer columnPointer;
#endif
  std::array<int, 4> lastPassEditorRegion{};
  int regionRaya[4] = {0, 0, 0, 0};          /* (v1.23) and the strip of the preview's line */
  int regionDicha = -1;                      /* (3.0.10) what the log last said: 1 the card, 0 none */
  /* (v1.18) the blur of what is behind: `desenfoqueQuerido` (serve.conf's `desenfoque` setting) and whether the last region
     sent carried it */
  bool desenfoqueQuerido = true;
  int desenfoqueMandado = -1;

  float altoLogico() const { return (float)altoE / (escala > 0.25 ? escala : 1.0); }

  /* The layer's canvas reaches the screen's edge and what is not card is transparent, but without telling the compositor
     anything it is clicked all the same: it swallowed the clicks and the wheel that fell on it. The input region leaves the
     layer clickable only over the card; the rest of the canvas lets the mouse through to the window behind. The coordinates
     are logical ones of the canvas (real pixels over the scale the compositor announced). */
  void poneRegionEntrada() {
    if (!surf || !comp) return;
    if (const auto &frame = hud.state().padWindowFrame; frame.canvas.w > 0) {
      if (wl_region *region = wl_compositor_create_region(comp)) {
        const auto &close = frame.close;
        const auto grip = frame.grip();
        // Keep the application's title, borders and content in KWin's input path.
        if (padCursor && grip.w > 0) wl_region_add(region, grip.x, grip.y, grip.w, grip.h);
        if (padCursor && close.w > 0) wl_region_add(region, close.x, close.y, close.w, close.h);
        wl_surface_set_input_region(surf, region);
        wl_region_destroy(region);
      }
      return;
    }
    float ax = 0.0f, ay = 0.0f, aw = 0.0f, ah = 0.0f;
    const double e = escala > 0.25 ? escala : 1.0;
    const bool desktopDepth = hud.state().desktopDepthView;
    const bool passive = !hud.state().passiveNotice.empty() || hud.state().padLauncher.visible || desktopDepth || hud.state().padDeskHints ||
                         hud.state().padGameGuide != pad::GameGuideView::Hidden;
    int caja[4] = {0, 0, 0, 0};
    if (tarjetaPuesta && hud.state().padLauncher.visible && hud.state().dashboard.console) {
      caja[2] = supAncho;
      caja[3] = supAlto;
    } else if (tarjetaPuesta && ((hud.state().padLauncher.visible && !hud.state().padLauncher.pulse &&
               hud.state().dashboard.acceptsPointer() && hud.askBounds(&ax, &ay, &aw, &ah)) ||
               (!passive && hud.flotanteBounds(&ax, &ay, &aw, &ah)))) {
      caja[0] = (int)std::floor((ax - (float)ox) / e);
      caja[1] = (int)std::floor((ay - (float)oy) / e);
      caja[2] = (int)std::ceil(aw / e);
      caja[3] = (int)std::ceil(ah / e);
    }
    /* ODYSSEYVK_SIN_DESENFOQUE=1: without asking the compositor for the blur (to measure what it costs) */
    static const bool sinDesenfoque = entornoOdyssey("ODYSSEYVK_SIN_DESENFOQUE") != nullptr;
    /* (v1.18) only behind the full-screen panel, which is where it is seen (Hud::fondoVelado) */
    const bool desenfoca = desenfoqueQuerido && !sinDesenfoque && tarjetaPuesta && hud.fondoVelado() && caja[2] > 0 && caja[3] > 0;
    /* (v1.23) and the preview's line, which goes outside the card (in the column): a strip to be able to grab it */
    int raya[4] = {0, 0, 0, 0};
    if (tarjetaPuesta && desktopDepth) {
      const double center = (hud.state().depthDivider.position * anchoE - ox) / e;
      const double radius = depthdiag::kGrabRadius * hud.scale() / e;
      const int left = std::clamp((int)std::ceil(center - radius), 0, supAncho);
      const int right = std::clamp((int)std::floor(center + radius), left, supAncho);
      raya[0] = left, raya[2] = right - left, raya[3] = supAlto;
    } else if (!passive && tarjetaPuesta && hud.rayaBounds(&ax, &ay, &aw, &ah)) {
      raya[0] = (int)std::floor((ax - (float)ox) / e), raya[1] = (int)std::floor((ay - (float)oy) / e);
      raya[2] = (int)std::ceil(aw / e), raya[3] = (int)std::ceil(ah / e);
    }
    std::array<int, 4> editor{};
    if (!passive && tarjetaPuesta && hud.passEditorBounds(&ax, &ay, &aw, &ah)) {
      editor = {(int)std::floor((ax - ox) / e), (int)std::floor((ay - oy) / e), (int)std::ceil(aw / e), (int)std::ceil(ah / e)};
    }
    if (editor == lastPassEditorRegion && caja[0] == regionCuadrada[0] && caja[1] == regionCuadrada[1] && caja[2] == regionCuadrada[2] &&
        caja[3] == regionCuadrada[3] && (int)desenfoca == desenfoqueMandado && raya[0] == regionRaya[0] &&
        raya[1] == regionRaya[1] && raya[2] == regionRaya[2] &&
        raya[3] == regionRaya[3])
      return;  /* the same box as the previous frame: there is nothing to send */
    struct wl_region *r = wl_compositor_create_region(comp);
    if (!r) return;
    lastPassEditorRegion = editor;
    if (editor[2] > 0) wl_region_add(r, editor[0], editor[1], editor[2], editor[3]);
    regionRaya[0] = raya[0], regionRaya[1] = raya[1], regionRaya[2] = raya[2], regionRaya[3] = raya[3];
    desenfoqueMandado = (int)desenfoca;
    if (!hud.state().padDeskHints && !hud.state().compactDepthCard && caja[2] > 0 && caja[3] > 0) wl_region_add(r, caja[0], caja[1], caja[2], caja[3]);
    const bool hasStrip = raya[2] > 0 && raya[3] > 0;
    if (desktopDepth && hasStrip) wl_region_add(r, raya[0], raya[1], raya[2], raya[3]);
    wl_surface_set_input_region(surf, r);  /* empty box = nothing is clicked here: everything goes through */
    if (!desktopDepth && hasStrip) {   /* (the blur's region, below, is only the card: another one is sent for the input) */
      struct wl_region *r2 = wl_compositor_create_region(comp);
      if (r2) {
        if (caja[2] > 0 && caja[3] > 0) wl_region_add(r2, caja[0], caja[1], caja[2], caja[3]);
        if (editor[2] > 0) wl_region_add(r2, editor[0], editor[1], editor[2], editor[3]);
        wl_region_add(r2, raya[0], raya[1], raya[2], raya[3]);
        wl_surface_set_input_region(surf, r2);
        wl_region_destroy(r2);
      }
    }
#ifdef HAVE_EXT_FONDO
    /* (v1.18) and the same box, blurred behind, through the common protocol (ext-background-effect-v1: that of Plasma 6.8's
       KWin, which no longer brings its own). It goes with the next commit. Without a veil, it is removed */
    if (fondoMgr && (desenfoca || fondo)) {
      if (!fondo) fondo = ext_background_effect_manager_v1_get_background_effect(fondoMgr, surf);
      if (fondo) ext_background_effect_surface_v1_set_blur_region(fondo, desenfoca ? r : nullptr);
    }
#endif
#ifdef HAVE_KWIN_BLUR
    /* and the same box, blurred behind (v0.91): the pill and the panel are translucent and the video is seen through; with
       KWin's blur they read better and look like glass. It is sent with the surface's next commit. */
    if (blurMgr && (desenfoca || blur)) {
      if (!blur) blur = org_kde_kwin_blur_manager_create(blurMgr, surf);
      if (blur) {
        if (desenfoca) {
          org_kde_kwin_blur_set_region(blur, r);
          org_kde_kwin_blur_commit(blur);
        } else {
          /* (v1.18) outside the veil, without blur: in this protocol a null region is «the whole surface» */
          org_kde_kwin_blur_manager_unset(blurMgr, surf);
          org_kde_kwin_blur_release(blur);
          blur = nullptr;
        }
      }
    }
#endif
    wl_region_destroy(r);
    /* (3.0.10) said when it changes, not on every send: while the preview's line moves, the strip is sent again each frame
       (MEASURED: 121 lines in 3 s with the Effects page open over a game) */
    const int dicha = (caja[2] > 0 && caja[3] > 0) ? 1 : 0;
    if (!desktopDepth && dicha != regionDicha) {
      std::printf("[capa] input region: %s\n", dicha ? "the card only" : "none (the notice is not up)");
      std::fflush(stdout);
    }
    regionDicha = dicha;
    regionCuadrada[0] = caja[0]; regionCuadrada[1] = caja[1];
    regionCuadrada[2] = caja[2]; regionCuadrada[3] = caja[3];
  }

  // A controller guide steps aside while the circular launcher of another process is carried over it: its area is looked
  // up a few times a second and handed to the Hud, which fades what it covers.
  double launcherCoverLooked = -1.0;
  void launcherCoverTick() {
    Hud::State &st = hud.state();
    const bool guide = tarjetaPuesta && !st.padLauncher.visible && (st.padDeskHints || st.padGameGuide != pad::GameGuideView::Hidden);
    if (!guide && !st.launcherCover.on) return;
    const double now = ahoraSeg();
    if (guide && now - launcherCoverLooked < 0.08) return;
    launcherCoverLooked = now;
    padlauncher::Area area;
    Hud::State::LauncherCover cover;
    if (guide && launcherArea(&area) && (area.output.empty() || !elegido || area.output == elegido->nombre))
      cover = {true, area.x, area.y, area.radius};
    if (cover == st.launcherCover) return;
    st.launcherCover = cover;
    sucio = true;
  }

  bool canPaint() const {
    return surf && !cerrada && !conexionCaida && (!layer || hayConfigure) &&
           bufAncho > 0 && bufAlto > 0 && bufferWait == BufferWait::None;
  }

  // A blocked repaint waits for Wayland events, including when a frame callback times out.
  int paintDelay() const {
    if (!tarjetaPuesta || !canPaint()) return -1;
    const bool animating = hud.animando();
    if (!sucio && !animating) return -1;
    if (!animating || !animationFrame) return 0;
    /* (3.0.50) a frame callback the compositor holds back waits one refresh at most (it waited 50 ms): moving UI never paces on it */
    return std::max(0, (int)std::ceil((tCuadroPedido + 0.016 - ahoraSeg()) * 1000.0));
  }

  void paintPending() {
    if (paintDelay() != 0) return;
    // Keep the outstanding callback if the compositor delays it while the surface is covered.
    if (animationFrame && hud.animando()) tCuadroPedido = ahoraSeg();
    pintar();
  }

  void pintar() {
    if (!canPaint()) {
      sucio = true;
      return;
    }
    const bool windowFrame = hud.state().padWindowFrame.canvas.w > 0;
    if (supAncho <= 0) supAncho = bufAncho;
    if (supAlto <= 0) supAlto = bufAlto;
    /* the layout is deterministic: same window, same card, same pixels */
    if (windowFrame) hud.begin(bufAncho, bufAlto, (float)supAlto);
    else hud.begin(anchoE, altoE, altoLogico());
    if (!windowFrame && tarjetaPuesta && (std::fabs(hud.scale() - escalaGeom) > 0.01 || std::fabs(escala - escalaMonGeom) > 0.001)) {
      /* the compositor announced its scale after setting the window up: the card is drawn at another size and has to be
         cropped again, otherwise the letters leave the boxes */
      std::printf("[overlay] Resizing the canvas after the HUD scale changed from %.2f to %.2f\n",
                  escalaGeom, hud.scale());
      ajustaGeometria();
    } else if (!windowFrame && tarjetaPuesta && hud.state().panel && panelMode >= 0 &&
               (hud.state().marco && !hud.state().windowLayout() ? 1 : 0) != panelMode) {
      /* (3.1) the panel changed between the full card and its window while open (the title bar's pill, or the controller taking over):
         its canvas and place are laid out again. Before, only the drawing changed: the window sat in the middle of a canvas as big as the
         screen, which could only move as far as that canvas let it (and its edges were not its own) */
      std::printf("[capa] panel %s: canvas laid out again\n", hud.state().windowLayout() ? "to its window" : "to the full card");
      ajustaGeometria();
    }
    liberaBloques(false);
    // Start from the last committed image if Wayland has already released it.
    Bloque *bl = ultimoBloque && ultimoBloque->libre && matchesCanvas(*ultimoBloque) ? ultimoBloque : nullptr;
    int matching = 0;
    if (!bl) {
      for (Bloque *candidate : bloques) {
        if (!matchesCanvas(*candidate)) continue;
        ++matching;
        if (candidate->libre) {
          bl = candidate;
          break;
        }
      }
    }
    if (!bl) {
      if (matching >= maxBuffersPerSize) {
        bufferWait = BufferWait::CurrentSize;
      } else if (bloques.size() >= maxCanvasBuffers) {
        // An obsolete frame may still be cached for screenshots even after release.
        if (ultimoBloque && ultimoBloque->libre && !matchesCanvas(*ultimoBloque)) {
          ultimoBloque = nullptr;
          liberaBloques(false);
        } else {
          bufferWait = BufferWait::Pool;
        }
      }
      if (bufferWait != BufferWait::None) {
        paintTrace("buffer-wait %s", bufferWait == BufferWait::Pool ? "pool" : "size");
        // Leave the damage history at the last commit and redraw the latest HUD state on release.
        sucio = true;
        return;
      }
      std::string err;
      bl = nuevoBloque(shm, bufAncho, altoLienzo(), &err, this);
      if (!bl) {
        sucio = false;
        aviso = err;
        return;
      }
      bloques.push_back(bl);
    }
    sucio = false;
    if (entornoOdyssey("ODYSSEYVK_DEBUG_UI"))
      std::printf("[depurar capa] al dibujar: hud %.2f | recorte ox=%.0f buf=%dx%d\n",
                  hud.scale(), ox, bufAncho, bufAlto);
    static const bool medirPintado = entornoOdyssey("ODYSSEYVK_DEBUG_UI") != nullptr;
    /* (v1.18) Only what changed since the previous frame is repainted (Hud::zonaCambiada): a row's highlight or a cover
       that tilts are a piece of the screen, and painting the panel's 8 million points on 4K for that (MEASURED: ~19 ms the
       painting and as much the conversion and the sending) does not let anything be animated smoothly.
       ODYSSEYVK_PINTA_TODO=1 goes back to the earlier way; ODYSSEYVK_PINTA_COMPRUEBA=1 also paints the whole frame and says
       whether the canvas, made of pieces, is equal */
    static const bool pintaTodo = entornoOdyssey("ODYSSEYVK_PINTA_TODO") != nullptr;
    static const bool comprueba = entornoOdyssey("ODYSSEYVK_PINTA_COMPRUEBA") != nullptr;
    float zx = 0.0f, zy = 0.0f, zw = 0.0f, zh = 0.0f;
    const bool cambio = hud.zonaCambiada(&zx, &zy, &zw, &zh);
    const bool mismaCaja = !pintaTodo && lienzoPuesto && ultimoBloque && matchesCanvas(*ultimoBloque) &&
                           ox == pintOx && oy == pintOy && bufAncho == pintAncho && bufAlto == pintAlto;
    if (!mismaCaja)
      for (Bloque *b : bloques) b->pintado = false;
    /* this frame's area in canvas points (with one of slack) and what this canvas is due: that plus what was lost while it
       waited, or everything if it does not carry a whole frame yet */
    int zona[4] = {0, 0, 0, 0};
    if (cambio) {
      zona[0] = std::max(0, (int)std::floor(zx - (float)ox) - 1), zona[1] = std::max(0, (int)std::floor(zy - (float)oy) - 1);
      zona[2] = std::min(bufAncho, (int)std::ceil(zx + zw - (float)ox) + 1), zona[3] = std::min(bufAlto, (int)std::ceil(zy + zh - (float)oy) + 1);
      if (zona[2] <= zona[0] || zona[3] <= zona[1]) zona[0] = zona[1] = zona[2] = zona[3] = 0;
    }
    auto une = [](int *a, const int *b) {
      if (b[2] <= b[0] || b[3] <= b[1]) return;
      if (a[2] <= a[0] || a[3] <= a[1]) {
        a[0] = b[0], a[1] = b[1], a[2] = b[2], a[3] = b[3];
        return;
      }
      a[0] = std::min(a[0], b[0]), a[1] = std::min(a[1], b[1]), a[2] = std::max(a[2], b[2]), a[3] = std::max(a[3], b[3]);
    };
    int toca[4] = {0, 0, bufAncho, bufAlto};
    if (bl->pintado) {
      toca[0] = zona[0], toca[1] = zona[1], toca[2] = zona[2], toca[3] = zona[3];
      une(toca, bl->falta);
    }
    for (Bloque *b : bloques)
      if (b != bl && b->pintado) une(b->falta, zona);
    const int tw = toca[2] - toca[0], th = toca[3] - toca[1];
    /* after sending a frame with something on its way, let the compositor say when it paints it: the next one goes then */
    auto pideCuadro = [&] {
      if (!hud.animando() || animationFrame) return;
      if ((animationFrame = wl_surface_frame(surf))) {
        wl_callback_add_listener(animationFrame, &cuadroAnimListener, this);
        tCuadroPedido = ahoraSeg(), tCuadroPedidoMono = paintTraceNow();
      }
    };
    if (tw <= 0 || th <= 0) {
      /* nothing to paint: the canvas being seen already is this frame. The rest (the input region) goes all the same */
      poneRegionEntrada();
      pideCuadro();
      commitCanvas();
      return;
    }
    const size_t npx = (size_t)tw * (size_t)th;
    const auto tP0 = std::chrono::steady_clock::now();
    hud.pintarCpu((float)ox + (float)toca[0], (float)oy + (float)toca[1], tw, th, acum);   /* the same painting as `ctl hud --png` */
    const auto tP1 = std::chrono::steady_clock::now();
    bl->pintado = true;
    bl->falta[0] = bl->falta[1] = bl->falta[2] = bl->falta[3] = 0;
    /* each row of the piece, to its place in the canvas */
    uint32_t *const lienzo = reinterpret_cast<uint32_t *>(bl->mapa);
    const size_t saltoFila = (size_t)bufAncho, anchoTrozo = (size_t)tw;
    uint32_t *const pinta0 = lienzo + (size_t)toca[1] * saltoFila + (size_t)toca[0];
    const float *fuente = acum.data();
    /* (v1.16) faster and in several threads: MEASURED on 4K full screen, this pass cost 50-55 ms per frame (four
       std::lround and four products per point, and with the veil all the points go through here), and it was what made the
       panel's animation over a video slow. The rounding (x + 0.5 truncated) gives the same as lround for positive values */
    /* (v1.18) by rows of the piece: each one goes to its place in the canvas */
    auto convierte = [pinta0, fuente, saltoFila, anchoTrozo](size_t filaDesde, size_t filaHasta) {
      for (size_t fila = filaDesde; fila < filaHasta; fila++) {
        uint32_t *pinta = pinta0 + fila * saltoFila;
        const float *f = fuente + fila * anchoTrozo * 4u;
        for (size_t p = 0; p < anchoTrozo; p++, f += 4) {
          const float A = f[3];
          if (A <= 0.0001f) {
            pinta[p] = 0u;
            continue;
          }
          const float k = 255.0f / A;
          auto canal = [k](float c) -> uint32_t {
            const float v = c * k;
            return v <= 0.0f ? 0u : (v >= 255.0f ? 255u : (uint32_t)(v + 0.5f));
          };
          const uint32_t aa = A >= 1.0f ? 255u : (uint32_t)(A * 255.0f + 0.5f);
          pinta[p] = (aa << 24) | (canal(f[0]) << 16) | (canal(f[1]) << 8) | canal(f[2]);
        }
      }
    };
    const size_t filas = (size_t)th;
    const unsigned hilos = npx >= 300000u ? std::max(1u, std::min({8u, std::thread::hardware_concurrency(), (unsigned)(npx / 150000u)})) : 1u;
    if (hilos <= 1) {
      convierte(0, filas);
    } else {
      std::vector<std::thread> trabajo;
      const size_t trozo = (filas + hilos - 1) / hilos;
      for (unsigned h = 1; h < hilos; h++) trabajo.emplace_back(convierte, std::min(filas, h * trozo), std::min(filas, (h + 1) * trozo));
      convierte(0, std::min(filas, trozo));
      for (std::thread &t : trabajo) t.join();
    }

    /* (v1.18) the extra rows (the appearance by the compositor): veil, like the last painted row. Only when painting the
       whole canvas; nobody touches them afterwards */
    if (filasDeMas > 0 && tw == bufAncho && th == bufAlto) {
      const uint32_t *ultima = lienzo + (size_t)(bufAlto - 1) * saltoFila;
      for (int f = 0; f < filasDeMas; f++) std::memcpy(lienzo + (size_t)(bufAlto + f) * saltoFila, ultima, saltoFila * sizeof(uint32_t));
    }
    if (comprueba) {
      /* the whole frame, painted apart: the canvas made of pieces has to be the same (one level of slack) */
      std::vector<float> todo;
      hud.pintarCpu((float)ox, (float)oy, bufAncho, bufAlto, todo);
      size_t distintos = 0;
      int peor = 0;
      for (size_t p = 0; p < (size_t)bufAncho * (size_t)bufAlto; p++) {
        const float A = todo[p * 4u + 3u];
        uint32_t v = 0u;
        if (A > 0.0001f) {
          const float k = 255.0f / A;
          auto canal = [k](float cc) -> uint32_t {
            const float q = cc * k;
            return q <= 0.0f ? 0u : (q >= 255.0f ? 255u : (uint32_t)(q + 0.5f));
          };
          const uint32_t aa = A >= 1.0f ? 255u : (uint32_t)(A * 255.0f + 0.5f);
          v = (aa << 24) | (canal(todo[p * 4u]) << 16) | (canal(todo[p * 4u + 1u]) << 8) | canal(todo[p * 4u + 2u]);
        }
        int dif = 0;
        for (int k = 0; k < 4; k++) dif = std::max(dif, std::abs((int)((v >> (8 * k)) & 0xFFu) - (int)((lienzo[p] >> (8 * k)) & 0xFFu)));
        /* with very little opacity the colour (which goes unmultiplied) varies more: what is seen is looked at, colour
           times opacity */
        if (dif > 1 && ((v >> 24) > 8u || (lienzo[p] >> 24) > 8u)) distintos++, peor = std::max(peor, dif);
      }
      std::printf("[capa] comprueba: zona %dx%d en %d,%d de %dx%d · %s\n", tw, th, toca[0], toca[1], bufAncho, bufAlto,
                  distintos == 0 ? "igual que el cuadro entero" : ("DISTINTO en " + std::to_string(distintos) + " puntos (hasta " + std::to_string(peor) + " niveles)").c_str());
      std::fflush(stdout);
    }
    poneRegionEntrada();  /* it goes in the same sending as the canvas */
    ponFuente();          /* (v1.18) and the piece of the canvas shown, if it carries extra rows */
    wl_surface_attach(surf, bl->buf, 0, 0);
    /* (v1.18) the piece that changed, in canvas points (with two of slack: the surface may be scaled); an old compositor
       knows nothing of pieces of the canvas: the whole surface */
    if (compVersion >= 4 && (tw < bufAncho || th < bufAlto))
      wl_surface_damage_buffer(surf, std::max(0, toca[0] - 2), std::max(0, toca[1] - 2), tw + 4, th + 4);
    else
      wl_surface_damage(surf, 0, 0, supAncho, supAlto);
    pideCuadro();
    bl->libre = false;   /* it is the compositor's until it releases it */
    commitCanvas();
    paintTrace("commit %dx%d", tw, th);
    ultimoBloque = bl;
    lienzoPuesto = true;
    pintOx = ox, pintOy = oy, pintAncho = bufAncho, pintAlto = bufAlto;
    if (!mismaCaja) liberaBloques(false);
    if (medirPintado) {
      const auto tP2 = std::chrono::steady_clock::now();
      static double tAnterior = 0.0;
      const double tAhora = ahoraSeg();
      std::printf("[depurar capa] frame of %dx%d, area of %dx%d: painting %.1f ms, conversion and sending %.1f ms · %.1f ms after the previous one%s\n", bufAncho,
                  bufAlto, tw, th, std::chrono::duration<double, std::milli>(tP1 - tP0).count(),
                  std::chrono::duration<double, std::milli>(tP2 - tP1).count(), (tAhora - tAnterior) * 1000.0, hud.animando() ? " · animating" : "");
      tAnterior = tAhora;
    }
  }

  /* ---------- placing the card ---------- */

  /* Crop of the canvas and size of the card's window, taken from the layout the hud computed. It is called again when
     drawing: the compositor announces its scale after setting the window up (here it went from 1.50 to 1.80) and with the
     new scale the card is drawn larger; if the crop stays with the old scale, the letters come out cut on the left and
     leave their boxes. */
  bool positionedCard() const {
    const auto &st = hud.state();
    if (st.panel || st.desktopDepthView || st.padLauncher.visible || st.padKeyboard) return false;
    if (st.compactDepthCard) return hud.layout[hudlayout::Diagnostics].custom;
    if (st.padDeskHints || st.padGameGuide != pad::GameGuideView::Hidden) return hud.layout[hudlayout::Guide].custom;
    return hud.layout[hudlayout::Notices].custom;
  }

  bool ajustaGeometria() {
    float ax = 0, ay = 0, aw = 0, ah = 0;
    const bool fullPanel = hud.state().panel && hud.state().marco && !hud.state().windowLayout();
    // The desktop depth layer also uses screen coordinates when its divider moves.
    // The circular launcher can be carried anywhere and glows past its box: its canvas is the whole screen too.
    if (fullPanel || hud.state().desktopDepthView || hud.state().padLauncher.visible) {
      aw = (float)anchoE;
      ah = (float)altoE;
    } else if (!hud.flotanteBounds(&ax, &ay, &aw, &ah)) {
      return false;
    }
    const float holgura = 4.0f * (float)std::max(1.0, escala);   /* for the smooth edge */
    ax -= holgura;
    ay -= holgura;
    aw += 2.0f * holgura;
    ah += 2.0f * holgura;
    if (ax < 0.0f) {
      aw += ax;
      ax = 0.0f;
    }
    if (ay < 0.0f) {
      ah += ay;
      ay = 0.0f;
    }
    aw = std::min(aw, (float)anchoE - ax);
    ah = std::min(ah, (float)altoE - ay);
    /* The canvas reaches the screen's edge and the gap to the edge is left INSIDE the canvas, in a transparent area. With
       `set_margin` the compositor multiplies the margin by its scale, which does not always match ours, and the excess was
       eaten from the card: it came out shrunk and with the letters outside the boxes. */
    /* The settings panel goes in the centre and its canvas is exactly its box; the card goes in the corner and its canvas
       reaches the screen's edge (what follows). */
    const bool esPanel = hud.state().panel;
    const bool sideGuide = !hud.layout[hudlayout::Guide].custom &&
                           (hud.state().padDeskHints || hud.state().padGameGuide != pad::GameGuideView::Hidden);
    // Keep a small layer even for a notice at the opposite corner of a 4K output.
    const bool positioned = positionedCard();
    const int nAncho = (int)std::lround(esPanel || positioned ? aw : (float)anchoE - ax);
    const int nAlto = (int)std::lround(esPanel || sideGuide || positioned ? ah : (float)altoE - ay);
    if (nAncho < 16 || nAlto < 16) return false;
    /* (v1.18) with the appearance by the compositor, the full-screen panel's canvas carries below the rows the interface
       rises on appearing (plus one of slack); they stay while that panel lasts */
    const int nDeMas = esPanel && aparSola && puedeAparecerSola() && hud.fondoVelado()
                           ? (int)std::ceil(hud.subidaAparicion()) + 1 : 0;
    const bool cambio = (nAncho != bufAncho || nAlto != bufAlto || nDeMas != filasDeMas);
    setCanvasSize(nAncho, nAlto, nDeMas);
    if (positioned && layer && (ax != ox || ay != oy || escalaMonGeom != escala))
      zwlr_layer_surface_v1_set_margin(layer,aQuiere(ay),0,0,aQuiere(ax));
    ox = ax;
    oy = sideGuide ? (float)(altoE - nAlto) * 0.5f : ay;
    escalaGeom = hud.scale();
    escalaMonGeom = escala;
    if (esPanel)
      std::printf("[capa] panel: lienzo %dx%d px · escala del monitor %.2f · dibujo a %.2f\n", nAncho, nAlto, escala,
                  hud.scale());
    margenDer = margenAb = 0;
    const int width = aQuiere(bufAncho), height = aQuiere(bufAlto);
    const bool logicalSizeChanged = width != supAncho || height != supAlto;
    supAncho = width;
    supAlto = height;
    if (layer && (cambio || logicalSizeChanged)) {
      zwlr_layer_surface_v1_set_size(layer, (uint32_t)supAncho, (uint32_t)supAlto);
#ifdef HAVE_FRACTIONAL_SCALE
      if (viewport) wp_viewport_set_destination(viewport, supAncho, supAlto);
#endif
    }
    /* (3.1) the panel from the whole screen to its window or back, from the title bar's pill: the window where it was left (or centred),
       the whole screen from the corner */
    const int mode = !esPanel ? -1 : fullPanel ? 1 : 0;
    if (layer && mode >= 0 && panelMode >= 0 && mode != panelMode) {
      // Width grips and window edges use different coordinate spaces and never share a drag or a cached frame.
      hud.state().resizingWidth = false;
      edgeMoved = redimensionando = moviendo = false;
      edgeClick = -1.0;
      resizeEdges = cursorEdges = cursorShape = 0;
      cursorEsquina = cursorBarra = false;
      if (pointerIn && !ratonEnVelo) ponCursor(serialPuntero);
      lienzoPuesto = false;
      panelMode = mode;
      if (mode == 0) {   /* (3.1) the size first (the hud's box), then the place this monitor remembers */
        const panelwindow::Box b = leeVentana();
        hud.begin(anchoE, altoE, altoLogico());
        ajustaGeometria();
        ponMargenes((int)std::lround(b.x), (int)std::lround(b.y));
      } else {
        ponMargenes(0, 0);
      }
    }
    if (mode >= 0) panelMode = mode;
    return true;
  }

  int32_t aQuiere(double pixelesReales) const {
    return (int32_t)std::lround(pixelesReales / std::max(0.25, escala));
  }

  void resetCanvas() {
    stopDesktopDepthDrag();
    sucio = false;
    bufferWait = BufferWait::None;
    resizePending = false;
    lienzoPuesto = false;
    ultimoBloque = nullptr;
    if (animationFrame) wl_callback_destroy(std::exchange(animationFrame, nullptr));
  }

  void quitaEscuchaLayer() {
    if (restSub) rest.phase = attract::Rest::Off;   /* the covers are the panel's surface's and go with its layer; restTick takes them away */
    if (layer) {
      zwlr_layer_surface_v1_destroy(layer);
      layer = nullptr;
      capaEn = nullptr;
    }
    ofrecidoAncho = ofrecidoAlto = 0;
    hayConfigure = false;   /* the new layer has to wait for its own confirmation */
    resetCanvas();
  }

  void limpiaTarjeta() {
    quitaEscuchaLayer();
    if (surf) {
      wl_surface_attach(surf, nullptr, 0, 0);
      wl_surface_commit(surf);
    }
    tarjetaPuesta = false;
  }

  static std::string minusc(std::string v) {
    for (char &c : v) c = (char)std::tolower(c);
    return v;
  }
  /* The 3D monitor's panel is the only one that can do 3D, so the card has to land there ALWAYS. "The monitor with most
     pixels" was enough while there was only one, but with two screens connected (or when the compositor announces the
     output again after changing the lens's mode) that put the card on the wrong monitor. The words that recognise the panel
     are the table's (supported_monitors.h); if they do not match, it is fixed with pantalla=DP-4 in
     ~/.config/spatialhub/serve.conf or with ODYSSEYVK_PANTALLA=DP-4. */
  static bool esPanelOdyssey(const Monitor &m) { return supported::outputNamed(m.modelo) || supported::outputNamed(m.nombre); }
  static long areaDe(const Monitor &m) {
    const long a = m.anchoFis > 0 ? m.anchoFis : m.ancho;
    const long b = m.altoFis > 0 ? m.altoFis : m.alto;
    return a * b;
  }

  void eligeMonitor() {
    if (pistaMonitor.empty()) {
      if (const char *e = entornoOdyssey("ODYSSEYVK_PANTALLA"); e && e[0]) pistaMonitor = e;
    }
    Monitor *exactOutput = nullptr, *porPista = nullptr, *porPanel = nullptr, *elGrande = nullptr;
    const std::string aguja = minusc(pistaMonitor);
    for (Monitor *m : monitores) {
      if (!m->vivo || !m->obj) continue;
      if (!elGrande || areaDe(*m) > areaDe(*elGrande)) elGrande = m;
      if (esPanelOdyssey(*m) && (!porPanel || areaDe(*m) > areaDe(*porPanel))) porPanel = m;
      if (!aguja.empty()) {
        const std::string bus = minusc(m->nombre);
        if (bus == aguja) exactOutput = m;
        else if (bus.find(aguja) != std::string::npos || minusc(m->modelo).find(aguja) != std::string::npos)
          if (!porPista || areaDe(*m) > areaDe(*porPista)) porPista = m;
      }
    }
    /* the hint rules; if it matches nothing (the screen has just been announced and does not bring a name yet) it goes on
       with the Odyssey panel or the one with most pixels, and never with the first of the list: that is how the card
       slipped onto the other monitor */
    if (exactOutput) porPista = exactOutput;
    elegido = porPista ? porPista : (porPanel ? porPanel : elGrande);
    reconocido = porPista || porPanel;
    if (!elegido && !monitores.empty()) {
      for (Monitor *m : monitores)
        if (m->obj) { elegido = m; break; }
    }
    if (elegido) {
      anchoE = elegido->anchoFis > 0 ? elegido->anchoFis : elegido->ancho;
      altoE = elegido->altoFis > 0 ? elegido->altoFis : elegido->alto;
      /* The real scale is real pixels over logical pixels: with the desktop at 150 % wl_output announces the integer above
         (2) and everything would come out of place. */
      escala = 0.0;
      if (elegido->anchoLog > 0 && elegido->anchoFis > 0)
        escala = (double)elegido->anchoFis / (double)elegido->anchoLog;
      if (escala <= 0.25) escala = (double)std::max(1, elegido->escala);
    }
  }

  /* a protocol error (size or canvas badly set) closes the compositor's connection: without giving notice of this the card
     "is put" according to the log but never appears again, which is exactly what happened when the card stopped coming
     out */
  void marcaConexionCaida() {
    if (conexionCaida) return;
    conexionCaida = true;
    aviso = "el compositor cerró la conexión de la capa superpuesta";
  }

  int esperar(int ms) {
    if (!dpy) return -1;
    if (wl_display_get_error(dpy) != 0) {
      marcaConexionCaida();
      return -1;
    }
    while (wl_display_prepare_read(dpy) != 0)
      if (wl_display_dispatch_pending(dpy) < 0) {
        marcaConexionCaida();
        return -1;
      }
    wl_display_flush(dpy);
    struct pollfd p{wl_display_get_fd(dpy), POLLIN, 0};
    const int n = ::poll(&p, 1, ms);
    if (n > 0) {
      wl_display_read_events(dpy);
      return wl_display_dispatch_pending(dpy);
    }
    wl_display_cancel_read(dpy);
    return 0;
  }

  /* ---------- listeners ---------- */

  static void registryGlobal(void *data, wl_registry *reg, uint32_t name, const char *iface,
                             uint32_t version) {
    Impl *s = static_cast<Impl *>(data);
    if (!std::strcmp(iface, wl_compositor_interface.name))
      s->comp = static_cast<wl_compositor *>(
          wl_registry_bind(reg, name, &wl_compositor_interface, s->compVersion = std::min<uint32_t>(version, 4)));
    else if (!std::strcmp(iface, wl_subcompositor_interface.name))
      s->subComp = static_cast<wl_subcompositor *>(wl_registry_bind(reg, name, &wl_subcompositor_interface, 1));
    else if (!std::strcmp(iface, wl_shm_interface.name))
      s->shm = static_cast<wl_shm *>(wl_registry_bind(reg, name, &wl_shm_interface, std::min<uint32_t>(version, 1)));
    else if (!std::strcmp(iface, xdg_wm_base_interface.name))
      s->wmBase = static_cast<xdg_wm_base *>(wl_registry_bind(reg, name, &xdg_wm_base_interface, std::min<uint32_t>(version, 2)));
    else if (!std::strcmp(iface, zwlr_layer_shell_v1_interface.name)) {
      s->shell = static_cast<zwlr_layer_shell_v1 *>(
          wl_registry_bind(reg, name, &zwlr_layer_shell_v1_interface, std::min<uint32_t>(version, 4)));
      s->capaVersion = std::min<uint32_t>(version, 4);   /* v4 brings the «on demand» keyboard (pinned panel) */
    }
    else if (!s->beamAlpha && !std::strcmp(iface, wl_seat_interface.name)) {
      s->seat = static_cast<wl_seat *>(wl_registry_bind(reg, name, &wl_seat_interface, std::min<uint32_t>(version, 6)));
      if (s->seat) wl_seat_add_listener(s->seat, &s->seatListener, s);
    } else if (!std::strcmp(iface, zxdg_output_manager_v1_interface.name)) {
      s->xdgMgr = static_cast<zxdg_output_manager_v1 *>(
          wl_registry_bind(reg, name, &zxdg_output_manager_v1_interface, std::min<uint32_t>(version, 2)));
    } else if (!std::strcmp(iface, wl_output_interface.name)) {
      Monitor *m = new Monitor();
      m->global = name;
      m->obj = static_cast<wl_output *>(
          wl_registry_bind(reg, name, &wl_output_interface, std::min<uint32_t>(version, 4)));
      if (m->obj) wl_output_add_listener(m->obj, &s->outputListener, m);
      /* a screen announced late (another one connected, a lens mode change): its logical size is requested right now,
         otherwise the card would come out at the wrong scale */
      if (m->obj && s->xdgMgr && !m->xdg) {
        m->xdg = zxdg_output_manager_v1_get_xdg_output(s->xdgMgr, m->obj);
        if (m->xdg) zxdg_output_v1_add_listener(m->xdg, &s->xdgListener, m);
      }
      s->monitores.push_back(m);
    }
#ifdef HAVE_EXT_FONDO
    else if (!std::strcmp(iface, ext_background_effect_manager_v1_interface.name)) {
      s->fondoMgr = static_cast<ext_background_effect_manager_v1 *>(
          wl_registry_bind(reg, name, &ext_background_effect_manager_v1_interface, std::min<uint32_t>(version, 1)));
      if (s->fondoMgr) ext_background_effect_manager_v1_add_listener(s->fondoMgr, &fondoListener, s);
    }
#endif
#ifdef HAVE_KWIN_BLUR
    else if (!std::strcmp(iface, org_kde_kwin_blur_manager_interface.name))
      s->blurMgr = static_cast<org_kde_kwin_blur_manager *>(
          wl_registry_bind(reg, name, &org_kde_kwin_blur_manager_interface, std::min<uint32_t>(version, 1)));
#endif
#ifdef HAVE_FRACTIONAL_SCALE
    else if (!std::strcmp(iface, wp_fractional_scale_manager_v1_interface.name))
      s->escalaMgr = static_cast<wp_fractional_scale_manager_v1 *>(wl_registry_bind(
          reg, name, &wp_fractional_scale_manager_v1_interface, std::min<uint32_t>(version, 1)));
#ifdef HAVE_ALFA_MOD
    else if (!std::strcmp(iface, wp_alpha_modifier_v1_interface.name))
      s->alfaMgr = static_cast<wp_alpha_modifier_v1 *>(wl_registry_bind(reg, name, &wp_alpha_modifier_v1_interface, std::min<uint32_t>(version, 1)));
#endif
#ifdef HAVE_POINTER_WARP
    else if (!std::strcmp(iface, wp_pointer_warp_v1_interface.name))
      s->warper = static_cast<wp_pointer_warp_v1 *>(wl_registry_bind(reg, name, &wp_pointer_warp_v1_interface, 1));
#endif
    else if (!std::strcmp(iface, wp_viewporter_interface.name))
      s->viewporter = static_cast<wp_viewporter *>(
          wl_registry_bind(reg, name, &wp_viewporter_interface, std::min<uint32_t>(version, 1)));
#endif
  }
  static void registryGlobalRemove(void *data, wl_registry *, uint32_t name) {
    Impl *s = static_cast<Impl *>(data);
    for (Monitor *m : s->monitores) {
      if (m->global != name) continue;
      /* the compositor has already destroyed the object on the server's side: the client has to release its own and stop
         counting that screen */
      m->vivo = false;
      const bool capaAqui = s->capaEn && m->obj && s->capaEn == m->obj;
      if (m->obj) { wl_output_destroy(m->obj); m->obj = nullptr; }
      if (s->elegido == m) s->elegido = nullptr;
      if (capaAqui) {
        /* the layer was on that screen: it is removed and on the next notice it will be put on the one still standing */
        s->quitaEscuchaLayer();
        if (s->layer) { zwlr_layer_surface_v1_destroy(s->layer); s->layer = nullptr; }
        s->lienzoPuesto = false;
        s->capaEn = nullptr;
        s->tarjetaPuesta = false;
      }
      return;
    }
  }

  static const struct wl_registry_listener registryListener;

  static void outGeometry(void *data, wl_output *, int32_t x, int32_t y, int32_t, int32_t, int32_t,
                          const char *, const char *, int32_t transform) {
    Monitor *m = static_cast<Monitor *>(data);
    m->x = x;
    m->y = y;
    m->transformacion = (uint32_t)transform;
  }
  static void outMode(void *data, wl_output *, uint32_t flags, int32_t w, int32_t h, int32_t) {
    Monitor *m = static_cast<Monitor *>(data);
    if (flags & WL_OUTPUT_MODE_CURRENT) m->modeW = (int)w, m->modeH = (int)h;
    if ((long)w * (long)h > (long)m->anchoFis * (long)m->altoFis) {
      m->anchoFis = (int)w;
      m->altoFis = (int)h;
    }
  }
  static void outDone(void *data, wl_output *) {
    Monitor *m = static_cast<Monitor *>(data);
    m->vivo = true;
  }
  static void outScale(void *data, wl_output *, int32_t f) {
    Monitor *m = static_cast<Monitor *>(data);
    m->escala = f > 0 ? (int)f : 1;
  }
  static void outName(void *data, wl_output *, const char *nombre) {
    Monitor *m = static_cast<Monitor *>(data);
    if (nombre) m->nombre = nombre;
  }
  static void outDescription(void *data, wl_output *, const char *desc) {
    Monitor *m = static_cast<Monitor *>(data);
    if (desc) m->modelo = desc;
  }

  static void xdgPosicion(void *data, zxdg_output_v1 *, int32_t x, int32_t y) {
    Monitor *m = static_cast<Monitor *>(data);
    m->x = x;
    m->y = y;
  }
  static void xdgTamano(void *data, zxdg_output_v1 *, int32_t w, int32_t h) {
    Monitor *m = static_cast<Monitor *>(data);
    m->anchoLog = (int)w;
    m->altoLog = (int)h;
  }
  static void xdgNombre(void *data, zxdg_output_v1 *, const char *nombre) {
    Monitor *m = static_cast<Monitor *>(data);
    if (nombre && m->nombre.empty()) m->nombre = nombre;
  }
  static void xdgDescripcion(void *data, zxdg_output_v1 *, const char *desc) {
    Monitor *m = static_cast<Monitor *>(data);
    if (desc && m->modelo.empty()) m->modelo = desc;
  }
  static void xdgTermina(void *data, zxdg_output_v1 *) {
    /* all of this monitor's data have arrived */
    Monitor *m = static_cast<Monitor *>(data);
    (void)m;
  }

  static const struct zxdg_output_v1_listener xdgListener;
  static const struct wl_output_listener outputListener;

  static void layerConfigure(void *data, zwlr_layer_surface_v1 *, uint32_t serial, uint32_t w, uint32_t h) {
    Impl *s = static_cast<Impl *>(data);
    s->ofrecidoAncho = (int)w;
    s->ofrecidoAlto = (int)h;
    /* What the compositor offers is the useful area of the screen where it put the layer, not the card's size, and besides
       it gives it in ITS scale (here it offered 668x224 for a window of ours of 800x267: the same pixels counted with scale
       1.80 instead of 1.50). Trimming to that figure shrank the card and the letters came out of their boxes, so it is only
       kept as the screen's fingerprint and the requested size is not touched. */
    (void)w;
    (void)h;
    s->hayConfigure = true;
    zwlr_layer_surface_v1_ack_configure(s->layer, serial);
    if (s->tarjetaPuesta && !s->lienzoPuesto) s->sucio = true;
#ifdef HAVE_FRACTIONAL_SCALE
    if (s->padWindowAnchor) {
      const int width = w > 0 ? (int)w : std::max(1, s->aQuiere(s->anchoE));
      const int height = h > 0 ? (int)h : std::max(1, s->aQuiere(s->altoE));
      wp_viewport_set_destination(s->padWindowAnchorViewport, width, height);
      wl_surface_attach(s->padWindowAnchor, s->padWindowAnchorBuffer->buf, 0, 0);
      wl_surface_damage(s->padWindowAnchor, 0, 0, width, height);
      wl_surface_commit(s->padWindowAnchor);
    }
    if (s->viewport && s->supAncho > 0 && s->supAlto > 0)
      wp_viewport_set_destination(s->viewport, s->supAncho, s->supAlto);
#endif
  }
  static void layerClosed(void *data, zwlr_layer_surface_v1 *) {
    Impl *s = static_cast<Impl *>(data);
    s->layer = nullptr;   /* the compositor has already destroyed it */
    s->resetCanvas();
    s->tarjetaPuesta = false;
    s->cerrada = true;
  }

  static const struct zwlr_layer_surface_v1_listener layerListener;

#ifdef HAVE_FRACTIONAL_SCALE
  static void escalaSuperficie(void *data, wp_fractional_scale_v1 *, uint32_t nueva) {
    Impl *s = static_cast<Impl *>(data);
    /* the protocol sends it in 120ths (150 % = 180), not in hundredths: with /100 it came out 1.80 on a monitor at 150 %
       and the panel's mouse fell off, more the further down to the right (Rodolfo: «mouse desfasado en el escritorio») */
    const double scale = (double)nueva / 120.0;
    if (scale != s->escala) {
      s->bufferWait = BufferWait::None;  // The new scale can make a different buffer size usable.
      if (s->hud.state().padDeskHints || s->hud.state().padGameGuide != pad::GameGuideView::Hidden) s->sucio = true;
    }
    s->escala = scale;
  }
  static const struct wp_fractional_scale_v1_listener escalaListener;
#endif

  /* (v1.62) the mouse and the keyboard are asked for when the compositor says there are ones, as the protocol wants. Until here they
     were asked for at once: MEASURED with GNOME Shell 51 without a keyboard, that brought the whole desktop down */
  static void seatCapabilities(void *data, wl_seat *seat, uint32_t caps) {
    Impl *s = static_cast<Impl *>(data);
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !s->pointer) {
      s->pointer = wl_seat_get_pointer(seat);
      if (s->pointer) wl_pointer_add_listener(s->pointer, &s->pointerListener, s);
    } else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && s->pointer) {
      s->stopDesktopDepthDrag();
      wl_pointer_destroy(s->pointer);
      s->pointer = nullptr, s->pointerIn = s->ratonEnVelo = false;
    }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !s->keyboard) {
      s->keyboard = wl_seat_get_keyboard(seat);
      if (s->keyboard) wl_keyboard_add_listener(s->keyboard, &s->keyboardListener, s);
    } else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && s->keyboard) {
      wl_keyboard_destroy(s->keyboard);
      s->keyboard = nullptr;
    }
  }
  static void seatName(void *, wl_seat *, const char *) {}
  static const struct wl_seat_listener seatListener;

  static void ptrEnter(void *data, wl_pointer *, uint32_t serial, wl_surface *sobre, wl_fixed_t sx, wl_fixed_t sy) {
    Impl *s = static_cast<Impl *>(data);
    s->serialPuntero = serial;
    if (sobre && sobre == s->restSurf) {   /* (v1.72) the covers came out under the mouse, which has not moved */
      s->restHere = true, s->restX = wl_fixed_to_double(sx), s->restY = wl_fixed_to_double(sy);
      wl_pointer_set_cursor(s->pointer, serial, nullptr, 0, 0);
      return;
    }
    if (s->restRules() && sobre == s->surf) {   /* the covers are out and the mouse comes in, from another monitor */
      s->pointerIn = s->ratonDentro = true, s->ratonEnVelo = false;
      s->restX = wl_fixed_to_double(sx), s->restY = wl_fixed_to_double(sy);
      s->ratonX = s->ox + s->restX * s->escala, s->ratonY = s->oy + s->restY * s->escala;
      wl_pointer_set_cursor(s->pointer, serial, nullptr, 0, 0);
      return;
    }
    if (s->restSurf == nullptr) s->touched = clockNow();
    s->cursorEsquina = s->cursorBarra = false;   /* it has just come in with the arrow: what it is on decides in the next movement */
    s->pointerIn = true;
    if (s->pulsePending) s->pulsePending = false, s->pulseFrom = clockNow();   /* (v1.58) the mouse has just been taken */
    const bool depthStrip = sobre == s->surf && s->hud.state().desktopDepthView;
    if (depthStrip) s->cursorShape = 1;
    s->ponCursor(serial, depthStrip ? "ew-resize" : nullptr);
    if (sobre && sobre == s->veloSurf) {   /* the veil: outside the panel, nothing is highlighted */
      s->ratonEnVelo = true;
#ifdef HAVE_POINTER_WARP
      if (s->warpPending && s->warper && s->elegido && s->elegido->anchoLog > 0 && s->elegido->altoLog > 0)
        wp_pointer_warp_v1_warp_pointer(s->warper, s->veloSurf, s->pointer, wl_fixed_from_int(s->elegido->anchoLog / 2),
                                        wl_fixed_from_int(s->elegido->altoLog / 2), serial);
#endif
      s->warpPending = false;
      if (s->veloCrudo) {
        s->veloX = wl_fixed_to_double(sx), s->veloY = wl_fixed_to_double(sy);
        s->ratones.push_back({2, 0, s->veloX, s->veloY});
      }
      return;
    }
    s->ratonEnVelo = false;
    s->ratonDentro = true;
    s->supX = wl_fixed_to_double(sx), s->supY = wl_fixed_to_double(sy);   /* (3.1) a press right after entering takes the window from here */
    s->ratonX = s->ox + wl_fixed_to_double(sx) * s->escala;
    s->ratonY = s->oy + wl_fixed_to_double(sy) * s->escala;
    s->hud.restoreMouse((float)s->ratonX, (float)s->ratonY);
    s->updatePadWindowHover();
  }
  static void ptrLeave(void *data, wl_pointer *, uint32_t, wl_surface *sobre) {
    Impl *s = static_cast<Impl *>(data);
    if (sobre && sobre == s->restSurf) {
      s->restHere = false;
      return;
    }
    s->pointerIn = false;
    if (sobre && sobre == s->veloSurf) {
      s->ratonEnVelo = false;
      if (s->veloCrudo) s->ratones.push_back({-2, 0, s->veloX, s->veloY});
      return;
    }
    s->ratonDentro = false;
    s->stopDesktopDepthDrag();
    s->updatePadWindowHover();
    s->ratonX = s->ratonY = -1.0;
    s->hud.setMouse(-1.0f, -1.0f);
    if (s->tarjetaPuesta && s->hud.state().panel && s->hud.state().arrastrando < 0 && s->hud.state().moviendoFila < 0) {
      s->firmaVista = -1;
      s->pintar();   /* the highlight of what was under the mouse is turned off */
      return;
    }
    if (s->tarjetaPuesta && s->golpeVisto != Hud::HitNone) {
      s->golpeVisto = Hud::HitNone;
      s->pintar();
    }
  }
  void panelMovimiento() {
    if (hud.layoutEditor.open) {
      hud.layoutEditor.move(float(ratonX) / hud.scale(), float(ratonY) / hud.scale());
      sucio = true;
      return;
    }
    /* resizing: the layer does not move (its margins stay), so the mouse is always measured against the same top left
       corner; the panel grows to the right and downwards */
    if (redimensionando && layer && resizeEdges != panelwindow::None) {
      /* (3.1) the window by any edge or corner: measured on the screen (the margins plus the pointer inside the surface), since pulling the
         left or top edge moves the surface under the pointer. The opposite edges stay; the size goes to the hud, the place to the margins, in
         the same commit */
      struct timespec ts;
      clock_gettime(CLOCK_MONOTONIC, &ts);
      const double ahora = (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
      if (esperaMov && ahora - tMov < 0.08) return;
      const float dx = (float)(margenIzq + supX - resizeFromX), dy = (float)(margenArr + supY - resizeFromY);
      const panelwindow::Box b = panelwindow::resized(resizeFrom, resizeEdges, dx, dy, (float)logAncho, (float)logAlto);
      const double k = hudToLogical();
      const float w = (float)(b.w / k), h = (float)(b.h / k);
      if (std::fabs(w - hud.state().panelAncho) < 1.0f && std::fabs(h - hud.state().panelAlto) < 1.0f && (int)std::lround(b.x) == margenIzq &&
          (int)std::lround(b.y) == margenArr)
        return;
      hud.state().panelAncho = w, hud.state().panelAlto = h;
      esperaMov = true;
      tMov = ahora;
      hud.begin(anchoE, altoE, altoLogico());
      if (ajustaGeometria()) {
        ponMargenes((int)std::lround(b.x), (int)std::lround(b.y));
        resizePending = true;
        pintar();
      }
      return;
    }
    if (redimensionando && layer) {
      struct timespec ts;
      clock_gettime(CLOCK_MONOTONIC, &ts);
      const double ahora = (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
      if (esperaMov && ahora - tMov < 0.08) return;
      const double k = escala / std::max(0.25, (double)hud.scale());   /* logical points -> canvas points */
      const float w = agarreAncho + (float)((supX - agarreX) * k), h = agarreAlto + (float)((supY - agarreY) * k);
      if (std::fabs(w - hud.state().panelAncho) < 2.0f && std::fabs(h - hud.state().panelAlto) < 2.0f) return;
      hud.state().panelAncho = w, hud.state().panelAlto = h;
      esperaMov = true;
      tMov = ahora;
      hud.begin(anchoE, altoE, altoLogico());
      if (ajustaGeometria()) {
        resizePending = true;
        pintar();
      }
      return;
    }
    if (moviendo && layer) {
      /* the layer moves with the mouse, so the mouse's position INSIDE it does not change: what it has moved from the grab
         is exactly what has to be shifted. But the compositor takes a frame to move the layer, and the mouse movements that
         arrive meanwhile come measured against the OLD place: adding them again shifted the panel twice and gave a jerk
         (Rodolfo saw it with 0.86). After each shift the compositor is waited for to paint that frame (or 80 ms, in case it
         does not say) before looking at another. */
      struct timespec ts;
      clock_gettime(CLOCK_MONOTONIC, &ts);
      const double ahora = (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
      if (esperaMov && ahora - tMov < 0.08) return;
      if (std::lround(supX - agarreX) == 0 && std::lround(supY - agarreY) == 0) return;
      esperaMov = true;
      tMov = ahora;
      if (wl_callback *cb = wl_surface_frame(surf)) wl_callback_add_listener(cb, &cuadroMovListener, this);
      /* (3.1) anywhere on the screen, as long as its title bar stays in reach (panel_window.h). Before, the window kept to the screen with
         margins never under 0 and, being nearly as big as the screen, could hardly move left or up (Rodolfo: «no lo puedo arrastrar a la
         izquierda de la pantalla», «ni arriba») */
      panelwindow::Box b = windowNow();
      b.x += (float)std::lround(supX - agarreX), b.y += (float)std::lround(supY - agarreY);
      b = panelwindow::placed(b, (float)logAncho, (float)logAlto);
      static const bool trace = entornoOdyssey("ODYSSEYVK_DEBUG_UI") != nullptr;
      if (trace) std::printf("[capa] window moved by %.0f,%.0f to %.0f,%.0f (%.0fx%.0f)\n", supX - agarreX, supY - agarreY, (double)b.x, (double)b.y, (double)b.w, (double)b.h);
      ponMargenes((int)std::lround(b.x), (int)std::lround(b.y));
      wl_surface_commit(surf);
      return;
    }
    if (draggingLetters) {   /* (v1.74) */
      hud.toLetter((float)ratonY);
      sucio = true;
      return;
    }
    if (hud.state().resizingWidth) {   /* (v1.79) */
      edgeMoved = edgeMoved || std::fabs(ratonX - edgeX) > 3.0 * hud.scale();   /* a click with a shaky hand does not move it */
      if (edgeMoved) hud.dragEdge((float)ratonX);
      sucio = true;
      return;
    }
    if (tilePressed >= 0) {
      if (hud.state().movingTile < 0 && std::fabs(ratonX - tileX) > 7.0 * hud.scale()) hud.grabTile(tilePressed, (float)tileX);
      if (hud.state().movingTile >= 0) sucio = true;
      return;
    }
    if (cardPressed >= 0) {   /* (3.1) */
      if (hud.state().movingCard < 0 && std::hypot(ratonX - pressX, ratonY - pressY) > 10.0 * hud.scale()) hud.grabCard(cardPressed, (float)ratonX, (float)ratonY);
      if (hud.state().movingCard >= 0) sucio = true;
      return;
    }
    if (rowPressed) {
      if (!hud.state().movingRow && std::hypot(ratonX - pressX, ratonY - pressY) > 12.0 * hud.scale()) hud.state().movingRow = true;
      if (hud.state().movingRow) sucio = true;
      return;
    }
    if (tabPressed >= 0) {
      /* (3.1) any way: along the row, out of it, or to another edge */
      if (hud.state().movingTab < 0 && std::hypot(ratonX - tabX, ratonY - pressY) > 9.0 * hud.scale())
        hud.grabTab(tabPressed, (float)tabX, (float)pressY);
      if (hud.state().movingTab >= 0) {
        sucio = true;
        return;
      }
    }
    /* (v1.18) dragging an effect by its handle: it is only repainted (the line of where it would fall follows the mouse) */
    if (hud.state().moviendoFila >= 0) {
      sucio = true;
      return;
    }
    /* (v1.23) dragging the preview's line: it goes with the mouse */
    if (hud.state().arrastrandoRaya) {
      hud.arrastraRaya((float)ratonX);
      sucio = true;
      return;
    }
    /* (v1.61) dragging the bar on the right: the list follows the thumb */
    if (arrastrandoScroll) {
      hud.arrastraScroll((float)ratonY, scrollAgarre);
      sucio = true;
      return;
    }
    const int arrastrando = hud.state().arrastrando;
    if (arrastrando >= 0) {
      const float f = hud.fracDeslizador(arrastrando, (float)ratonX);
      if ((size_t)arrastrando < hud.state().items.size()) hud.state().items[(size_t)arrastrando].frac = f;
      golpes.push_back({(int)Hud::HitPanelItem, arrastrando, 0, f, false});
      sucio = true;
      return;
    }
    int item = -1, sub = 0;
    float fr = 0.0f;
    const Hud::Hit h = hud.hitDetalle((float)ratonX, (float)ratonY, &item, &sub, &fr);
    const long firma = (long)h * 1000000L + (long)(item + 1) * 1000L + sub;
    if (firma != firmaVista) {   /* it is only repainted if what is under the mouse changes */
      firmaVista = firma;
      sucio = true;
    }
    /* (v1.18) or if what is underneath follows the mouse: a cover, which tilts towards it */
    if (hud.ratonVivo((float)ratonX, (float)ratonY)) sucio = true;
    if (hud.stripSide()) sucio = true;   /* (v1.77) the strip changes side: the margins and the header are all the same hit */
  }
  void panelContext() {
    const auto &lib = hud.state().library;
    if (lib.shelfMenu) {
      golpes.push_back({Hud::HitPanelItem,lib.row,desktophome::Dismiss,0,true});
      return;
    }
    desktophome::ShelfPoint point;
    const int row = hud.shelfAt(float(ratonX),float(ratonY),point);
    if (row >= 0) golpes.push_back({Hud::HitShelfMenu,row,0,0,true,point});
  }
  void panelBoton(bool apretado) {
    if (hud.layoutEditor.open) {
      auto &editor = hud.layoutEditor;
      if (apretado) {
        const int id = editor.press(float(ratonX) / hud.scale(), float(ratonY) / hud.scale());
        if (id >= 0) golpes.push_back({Hud::HitLayoutAction, id, 0, 0, true});
      } else editor.dragging = false;
      sucio = true;
      return;
    }
    int &arrastrando = hud.state().arrastrando;
    if (!apretado) {
      if (moviendo || redimensionando) {
        guardaVentana();
        std::printf("[capa] panel window at %d,%d (screen %dx%d)\n", margenIzq, margenArr, logAncho, logAlto);
        std::fflush(stdout);
      }
      moviendo = redimensionando = false, resizeEdges = 0;
      if (hud.state().arrastrandoRaya) {   /* (v1.23) the line is released: the panel notes it */
        hud.state().arrastrandoRaya = false;
        golpes.push_back({(int)Hud::HitPanelRaya, -1, 0, 0.0f, true});
        sucio = true;
      }
      draggingLetters = false;   /* (v1.74) */
      if (hud.state().resizingWidth) {   /* (v1.79) an edge of the interface is let go: the panel notes the width */
        const bool still = !edgeMoved;
        hud.state().resizingWidth = false;
        if (still && clockNow() - edgeClick < 0.45) hud.state().contentW = 0.0f, edgeClick = -1.0;   /* twice: the one it comes with */
        else edgeClick = still ? clockNow() : -1.0;
        golpes.push_back({(int)Hud::HitPanelWidth, -1, 0, 0.0f, true});
        sucio = true;
      }
      // A release can arrive before a repaint. Lay out the drop at the latest pointer position.
      if (hud.state().movingTab >= 0 || hud.state().movingCard >= 0 || hud.state().movingRow) {
        if (hud.state().padWindowFrame.canvas.w > 0 && bufAncho > 0 && bufAlto > 0)
          hud.begin(bufAncho, bufAlto, (float)(supAlto > 0 ? supAlto : bufAlto));
        else if (anchoE > 0 && altoE > 0)
          hud.begin(anchoE, altoE, altoLogico());
      }
      const auto drop = (pinnedtabs::Drop)hud.tabDrop();
      auto sideDrop = [&] {
        if (drop != pinnedtabs::Drop::ToTop && drop != pinnedtabs::Drop::ToBottom && drop != pinnedtabs::Drop::ToLeft && drop != pinnedtabs::Drop::ToRight) return false;
        golpes.push_back({(int)Hud::HitPanelTabsSide, -1, (int)pinnedtabs::sideOf(drop, (pinnedtabs::Side)hud.tabSide()), 0.0f, true});
        return true;
      };
      if (tabPressed >= 0) {
        const int pressed = tabPressed;
        tabPressed = -1;
        if (const int i = hud.state().movingTab; i >= 0) {
          if (drop == pinnedtabs::Drop::Reorder) golpes.push_back({(int)Hud::HitPanelTabMoved, i, hud.tabSlot(), 0.0f, true});
          else if (drop == pinnedtabs::Drop::TabToTop || drop == pinnedtabs::Drop::TabToBottom || drop == pinnedtabs::Drop::TabToSide) {
            golpes.push_back({(int)Hud::HitPanelTabBand, i, hud.dropBefore(), (float)hud.dropBand(), true});
          } else if (drop == pinnedtabs::Drop::Unpin || drop == pinnedtabs::Drop::KeepSettings)
            golpes.push_back({(int)Hud::HitPanelUnpin, -1, i, 0.0f, true});
          hud.state().movingTab = -1;
          sucio = true;
        } else {
          int sub = -1;
          if (hud.hitDetalle((float)ratonX, (float)ratonY, nullptr, &sub, nullptr) == Hud::HitPanelPestana && sub == pressed)
            golpes.push_back({(int)Hud::HitPanelPestana, -1, pressed, 0.0f, true});
        }
      }
      if (cardPressed >= 0) {
        const int item = cardPressed;
        cardPressed = -1;
        if (hud.state().movingCard == item) {
          if (drop == pinnedtabs::Drop::Pin || drop == pinnedtabs::Drop::Full)
            golpes.push_back({(int)Hud::HitPanelTileDrop, item, drop == pinnedtabs::Drop::Full ? -2 : hud.dropBefore(), (float)hud.dropBand(), true});
        } else {
          golpes.push_back({(int)Hud::HitPanelItem, item, 0, 0.0f, true});   /* not moved: the tile's click */
        }
        hud.state().movingCard = -1;
        sucio = true;
      }
      if (rowPressed) {
        rowPressed = false;
        if (hud.state().movingRow) sideDrop();
        hud.state().movingRow = false;
        sucio = true;
      }
      if (tilePressed >= 0) {
        const int k = tilePressed;
        tilePressed = -1;
        if (hud.state().movingTile == k) {   /* dragged: to where it falls */
          golpes.push_back({(int)Hud::HitPanelTileMoved, k, hud.tileSlot(), 0.0f, true});
        } else {
          int item = -1, sub = 0;
          float fr = 0.0f;
          if (hud.hitDetalle((float)ratonX, (float)ratonY, &item, &sub, &fr) == Hud::HitPanelTesela && sub == k) golpes.push_back({(int)Hud::HitPanelTesela, -1, k, 0.0f, true});
        }
        sucio = true;
      }
      if (arrastrandoScroll) {   /* (v1.61) the bar is let go: the panel already has the list scrolled */
        arrastrandoScroll = false;
        sucio = true;
      }
      /* (v1.18) se suelta un efecto que se arrastraba: su fila y el puesto donde cae (el sub 200 + el puesto) */
      if (int &mf = hud.state().moviendoFila; mf >= 0) {
        const int k = hud.destinoFila();
        if (k >= 0 && (size_t)mf < hud.state().items.size()) golpes.push_back({(int)Hud::HitPanelItem, mf, 200 + k, 0.0f, true});
        mf = -1;
        sucio = true;
      }
      if (arrastrando >= 0 && (size_t)arrastrando < hud.state().items.size()) {
        /* (v1.16, PR #1) it is saved where the knob is seen (the list may have been remade meanwhile) */
        golpes.push_back({(int)Hud::HitPanelItem, arrastrando, 0, hud.state().items[(size_t)arrastrando].frac, true});
        sucio = true;
      }
      arrastrando = -1;
      return;
    }
    int item = -1, sub = 0;
    float fr = 0.0f;
    const Hud::Hit h = hud.hitDetalle((float)ratonX, (float)ratonY, &item, &sub, &fr);
    if (static const bool traceHits = entornoOdyssey("ODYSSEYVK_DEBUG_UI") != nullptr; traceHits) std::printf("[capa] press at %.0f,%.0f: hit %d sub %d\n", ratonX, ratonY, (int)h, sub);
    if (h == Hud::HitPanelRaya) {   /* (v1.23) the preview's line is grabbed */
      hud.state().arrastrandoRaya = true;
      hud.arrastraRaya((float)ratonX);
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelWidth) {   /* (v1.79) an edge of the interface is taken */
      edgeX = ratonX, edgeMoved = false;
      hud.grabEdge(sub, (float)ratonX);
      sucio = true;
      return;
    }
    /* (v1.86) a tab, which may be dragged (also one in grey); with a list hanging open, the click only closes it */
    tabPressed = h == Hud::HitPanelPestana || h == Hud::HitPanel ? hud.tabAt((float)ratonX, (float)ratonY) : -1;
    if (hud.state().menuIdioma || hud.state().desplegado >= 0 || hud.state().teselaMenu >= 0) tabPressed = -1;
    tabX = ratonX, pressX = ratonX, pressY = ratonY;
    if (tabPressed >= 0) return;
    if (h == Hud::HitPanelResize && sub != 0 && hud.state().windowLayout()) {   /* (3.1) the window by an edge or a corner */
      redimensionando = true;
      resizeEdges = sub;
      resizeFrom = windowNow();
      resizeFromX = margenIzq + supX, resizeFromY = margenArr + supY;
      return;
    }
    /* (3.1) the row's empty ground: taken to another edge it carries the row there */
    if (tabPressed < 0 && h == Hud::HitPanel && hud.onTabRow((float)ratonX, (float)ratonY) && !hud.state().menuIdioma) {
      rowPressed = true;
      return;
    }
    /* (3.1) a category's tile that can go in the row: a click if let go where it was, dragged onto the row it is pinned there */
    if (h == Hud::HitPanelItem && sub == 0 && item >= 0 && (size_t)item < hud.state().items.size() && hud.state().items[(size_t)item].tipo == Hud::ItemPanel::Mosaico &&
        !hud.state().items[(size_t)item].pinKey.empty() && hud.state().items[(size_t)item].pin != 2) {
      cardPressed = item;
      return;
    }
    if (h == Hud::HitPanelTesela && sub < 1000) {   /* an option: what it is, on letting it go */
      tilePressed = sub, tileX = ratonX;
      return;
    }
    if (h == Hud::HitPanelEdge || h == Hud::HitPanelBack || h == Hud::HitPanelPage || h == Hud::HitShelfTurn || h == Hud::HitPanelDebugView) {   /* (v1.76, v1.77; 2.2 the pages' buttons; 3.1 the 3D page's debug view) */
      golpes.push_back({(int)h, -1, sub, 0.0f, true});
      sucio = true;
      return;
    }
    if (h == Hud::HitSettingsFaded) {   /* (3.0.56) a faded row of Ajustes' list: its section comes into focus first */
      hud.settingsFocus(sub);
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelLetters) {   /* (v1.74) the strip of letters: pressed or dragged, the list goes to that letter */
      draggingLetters = true;
      hud.toLetter((float)ratonY, (float)ratonX);   /* (3.0.56) which strip, with Juegos in its half */
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelScroll) {   /* (v1.61) the bar on the right is taken */
      arrastrandoScroll = true;
      scrollAgarre = hud.agarreScroll((float)ratonY);
      hud.arrastraScroll((float)ratonY, scrollAgarre);
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelItem && sub == 0 && item >= 0 && (size_t)item < hud.state().items.size() &&
        hud.state().items[(size_t)item].tipo == Hud::ItemPanel::Deslizador) {   /* (v1.16) sub 1: its arrow */
      arrastrando = item;
      hud.state().items[(size_t)item].frac = fr;
      golpes.push_back({(int)h, item, 0, fr, false});
      sucio = true;
      return;
    }
    /* (v1.18) an effect's handle: it starts being dragged (released above) */
    if (h == Hud::HitPanelItem && sub == 2 && item >= 0 && (size_t)item < hud.state().items.size() &&
        hud.state().items[(size_t)item].arrastrable) {
      hud.state().moviendoFila = item;
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelTitulo) {
      moviendo = true;
      agarreX = supX, agarreY = supY;
      return;
    }
    if (h == Hud::HitPanelRedimensionar) {   /* the corner: resizing (experimental branch) */
      redimensionando = true;
      agarreX = supX, agarreY = supY;
      agarreAncho = hud.panelAnchoVisto(), agarreAlto = hud.panelAltoVisto();
      return;
    }
    /* the header's buttons too (the globe, its list and the update arrow never reached the panel's loop; the pin is from
       the experimental branch), and any other click with the language list open, which closes it */
    if (h == Hud::HitPanelConsole || h == Hud::HitPanelKey || h == Hud::HitPanelCerrar || h == Hud::HitPanelPestana || h == Hud::HitPanelItem || h == Hud::HitPanelIdioma ||
        h == Hud::HitPanelIdiomaOpcion || h == Hud::HitPanelActualizar || h == Hud::HitPanelFijar || h == Hud::HitPanelPinPestana || h == Hud::HitPanelStore || h == Hud::HitPanelStoreSync || h == Hud::HitPanelError || h == Hud::HitPanelPantalla || h == Hud::HitPanelFull3d || h == Hud::HitPanelPuerto3D ||
        h == Hud::HitPanelModoRed || h == Hud::HitPanelTesela ||   /* (v1.16) the new panel's small tiles */
        h == Hud::HitPanel2D || h == Hud::HitPanelShaderHub || h == Hud::HitPanelUnpin || h == Hud::HitPanelWindowMode ||   /* (3.1) the 2D mode's switch under the monitor's chip; a tab's ✕ */
        (h == Hud::HitPanelEspera && sub < 2) ||   /* (3.1) the covers' wait: its arrows */
        h == Hud::HitPanelCopiar ||   /* (v1.16) the Copiar of Juegos' footer: since 1.14 it did not arrive */
        h == Hud::HitPanelVolver ||   /* (v1.16) the arrow back to the pill */
        h == Hud::HitHeadCalClose ||   /* (3.2.7) the head calibration's way back */
        h == Hud::HitMakoInstall || h == Hud::HitMakoSkip ||   /* (1.98) the MAKO FG offer's buttons */
        h == Hud::HitPickerRow || h == Hud::HitPickerMain || h == Hud::HitPickerSkip ||   /* (2.8.2) the first-run plugin picker */
        h == Hud::HitFull3dHint ||   /* (2.2) the Full 3D hint's card */
        (hud.state().menuIdioma && (h == Hud::HitPanel || h == Hud::HitPanelTitulo)) ||
        ((hud.state().desplegado >= 0 || hud.state().teselaMenu >= 0) && h == Hud::HitPanel))   /* (v1.16) a click beside it closes the networks' drop-down */
      golpes.push_back({(int)h, item, sub, fr, true});
  }
  void stopDesktopDepthDrag() {
    if (!depthPointer.active) return;
    depthPointer.active = false;
    hud.state().depthDivider.dragging = false;
    sucio = true;
  }

  static void ptrMotion(void *data, wl_pointer *, uint32_t, wl_fixed_t sx, wl_fixed_t sy) {
    Impl *s = static_cast<Impl *>(data);
    if (s->restHere) {
      if (std::hypot(wl_fixed_to_double(sx) - s->restX, wl_fixed_to_double(sy) - s->restY) >= attract::kStill) s->restOut();
      return;
    }
    if (s->restRules() && !s->ratonEnVelo) {
      const double x = wl_fixed_to_double(sx), y = wl_fixed_to_double(sy);
      s->ratonX = s->ox + x * s->escala, s->ratonY = s->oy + y * s->escala;
      if (s->restX < 0.0) s->restX = x, s->restY = y;
      if (std::hypot(x - s->restX, y - s->restY) >= attract::kStill) s->restOut();
      return;
    }
    if (s->restLayer) s->restOut();   /* on the panel, with the covers out: their layer has been left behind it */
    s->touched = clockNow();
    if (s->ratonEnVelo && s->veloCrudo) {   /* (v1.18) the veil alone: the movement, raw (the last one overwrites the previous) */
      s->veloX = wl_fixed_to_double(sx), s->veloY = wl_fixed_to_double(sy);
      if (!s->ratones.empty() && s->ratones.back().que == 0) s->ratones.back() = {0, 0, s->veloX, s->veloY};
      else s->ratones.push_back({0, 0, s->veloX, s->veloY});
      return;
    }
    if (s->ratonEnVelo && s->tarjetaPuesta && s->logAncho > 0 &&
        s->hud.followColumnPointer((float)wl_fixed_to_double(sx) / s->logAncho)) {
      s->firmaVista = -1;
      s->pintar();
    }
    if (!s->tarjetaPuesta || s->ratonEnVelo) return;
    s->ratonX = s->ox + wl_fixed_to_double(sx) * s->escala;
    s->ratonY = s->oy + wl_fixed_to_double(sy) * s->escala;
    s->hud.setMouse((float)s->ratonX, (float)s->ratonY);
    if (s->hud.state().desktopDepthView) {
      auto &divider = s->hud.state().depthDivider;
      const float previous = divider.position;
      // Wayland's implicit button grab keeps delivering motion beyond the input strip.
      s->depthPointer.move(divider, (float)s->ratonX / s->hud.scale(), s->anchoE / s->hud.scale());
      if (divider.position != previous) {
        s->depthPointerPosition = divider.position;
        s->sucio = true;
      }
      return;
    }
    if (s->hud.state().padWindowFrame.canvas.w > 0) {
      s->updatePadWindowHover();
      return;
    }
    s->supX = wl_fixed_to_double(sx), s->supY = wl_fixed_to_double(sy);
    if (s->hud.state().panel) {
      int hItem = -1, hSub = 0;
      float hFr = 0.0f;
      const Hud::Hit h = s->hud.hitDetalle((float)s->ratonX, (float)s->ratonY, &hItem, &hSub, &hFr);
      /* (3.1) the window's edges and corners: each its arrows, also while it is pulled */
      const int edges = s->resizeEdges != 0 ? s->resizeEdges : h == Hud::HitPanelResize ? hSub : 0;
      const bool esquina = edges == 0 && (s->redimensionando || h == Hud::HitPanelRedimensionar);
      /* (v1.61) the bar on the right: the up and down cursor, also while it is dragged */
      const bool barra = !esquina && (s->arrastrandoScroll || h == Hud::HitPanelScroll);
      /* (v1.79) the edges of the interface, and an option being dragged */
      const int shape = s->hud.state().resizingWidth || (h == Hud::HitPanelWidth && s->tilePressed < 0) ? 1 : s->hud.state().movingTile >= 0 || s->hud.state().movingTab >= 0 || s->hud.state().movingCard >= 0 || s->hud.state().movingRow ? 2 : 0;
      if (esquina != s->cursorEsquina || barra != s->cursorBarra || shape != s->cursorShape || edges != s->cursorEdges) {
        s->cursorEsquina = esquina;
        s->cursorBarra = barra;
        s->cursorShape = shape;
        s->cursorEdges = edges;
        s->ponCursor(s->serialPuntero, s->cursorName());
      }
      s->panelMovimiento();
      return;
    }
    /* it is only redrawn if the button under the mouse changes */
    const Hud::Hit h = s->hud.hit((float)s->ratonX, (float)s->ratonY);
    if (h != s->golpeVisto) {
      s->golpeVisto = h;
      s->pintar();
    }
  }
  static void ptrButton(void *data, wl_pointer *, uint32_t, uint32_t, uint32_t boton, uint32_t estado) {
    Impl *s = static_cast<Impl *>(data);
    s->touched = clockNow();
    if (const auto &frame = s->hud.state().padWindowFrame; frame.canvas.w > 0) {
      if (boton != BTN_LEFT) return;
      const auto target = frame.controlAt(s->ratonX / s->escala, s->ratonY / s->escala);
      if (estado == WL_POINTER_BUTTON_STATE_PRESSED) {
        s->padWindowPressed = target;
      } else {
        if (std::exchange(s->padWindowPressed, padframe::Control::None) == target) {
          if (target == padframe::Control::Close) s->accion = "close";
          if (target == padframe::Control::Grip) s->accion = "place";
        }
      }
      return;
    }
    if (s->restSurf && s->rest.phase != attract::Rest::Leaving) {   /* the click that wakes it clicks nothing */
      s->restOut();
      return;
    }
    if (s->ratonEnVelo && s->veloCrudo) {   /* (v1.18) the veil alone: the button, raw */
      s->ratones.push_back({estado == WL_POINTER_BUTTON_STATE_PRESSED ? 1 : -1, boton == BTN_LEFT ? 0 : boton == BTN_RIGHT ? 1 : 2,
                            s->veloX, s->veloY});
      return;
    }
    if (s->ratonEnVelo) {   /* a click outside the panel: whoever shows it closes it */
      if (estado == WL_POINTER_BUTTON_STATE_PRESSED) s->golpes.push_back({Overlay::kClicFuera, -1, 0, 0.0f, true});
      return;
    }
    if (s->tarjetaPuesta && s->hud.state().desktopDepthView) {
      if (boton != BTN_LEFT) return;
      if (estado == WL_POINTER_BUTTON_STATE_PRESSED) {
        auto &divider = s->hud.state().depthDivider;
        if (s->ratonDentro && s->depthPointer.press(divider, (float)s->ratonX / s->hud.scale(), s->anchoE / s->hud.scale())) {
          divider.dragging = true;
          s->depthPointerPosition = divider.position;
          s->sucio = true;
        }
      } else {
        s->stopDesktopDepthDrag();
      }
      return;
    }
    if (s->tarjetaPuesta && s->hud.state().padLauncher.visible && !s->hud.state().padLauncher.pulse && s->hud.state().dashboard.acceptsPointer()) {
      if (estado == WL_POINTER_BUTTON_STATE_RELEASED && s->ratonDentro) {
        int item = -1;
        if (boton == BTN_RIGHT)
          s->golpes.push_back({Hud::HitConsoleKey, pad::B, 0, 0.f, true});
        else if (boton == BTN_LEFT) {
          const auto hit = s->hud.hitDetalle(s->ratonX, s->ratonY, &item, nullptr, nullptr);
          if (hit != Hud::HitNone) s->golpes.push_back({hit, item, 0, 0.f, true});
        }
      }
      return;
    }
    if (s->tarjetaPuesta && s->hud.state().panel) {
      if (boton == BTN_LEFT) s->panelBoton(estado == WL_POINTER_BUTTON_STATE_PRESSED);
      else if (boton == BTN_RIGHT && estado == WL_POINTER_BUTTON_STATE_PRESSED && s->ratonDentro)
        s->panelContext();
      return;
    }
    if (boton != BTN_LEFT || estado != WL_POINTER_BUTTON_STATE_PRESSED || !s->tarjetaPuesta) return;
    const Hud::Hit h = s->hud.hit((float)s->ratonX, (float)s->ratonY);
    switch (h) {
      case Hud::HitAskSbs: s->accion = "sbs"; break;
      case Hud::HitAskTop: s->accion = "tb"; break;
      case Hud::HitAskFlat: s->accion = "flat"; break;
      case Hud::HitAskConv: s->accion = "conv"; break;
      case Hud::HitAskClose: s->accion = "close"; break;
      case Hud::HitAskActualizar: s->accion = "actualizar"; break;   /* the update's card (v0.95) */
      case Hud::HitAskLuego: s->accion = "luego"; break;
      case Hud::HitAskNoAvisar: s->accion = "noavisar"; break;
      case Hud::HitAskDont:
        s->hud.state().remember = !s->hud.state().remember;
        s->pintar();
        break;
      default: break;
    }
  }
  static void ptrAxis(void *data, wl_pointer *, uint32_t, uint32_t eje, wl_fixed_t v) {
    /* the wheel scrolls the settings panel's list (axis 0 = vertical) */
    Impl *s = static_cast<Impl *>(data);
    s->touched = clockNow();
    if (s->restSurf && s->rest.phase != attract::Rest::Leaving) {
      s->restOut();
      return;
    }
    const auto &board = s->hud.state().dashboard;
    if (s->tarjetaPuesta && s->hud.state().padLauncher.visible && !s->hud.state().padLauncher.pulse &&
        board.acceptsPointer() && board.browsing() && !board.confirming && !board.picking() && s->ratonDentro && eje == 0 && v) {
      const auto key = board.listView ? (v > 0 ? pad::Down : pad::Up) : (v > 0 ? pad::Right : pad::Left);
      s->golpes.push_back({Hud::HitConsoleKey, key, 0, 0.f, true});
      return;
    }
    // A sideways wheel or two fingers across the favourites row turn it too.
    if (eje == 1 && s->tarjetaPuesta && s->hud.state().panel && !s->ratonEnVelo && !s->hud.state().library.modal() &&
        s->hud.shelfWheel((float)wl_fixed_to_double(v) * 2.5f)) {
      s->firmaVista = -1;
      s->sucio = true;
      return;
    }
    if (!s->tarjetaPuesta || !s->hud.state().panel || eje != 0 || s->ratonEnVelo || s->hud.state().library.modal()) return;
    {   /* (3.1) the wheel over the covers' wait (Juegos' footer) changes it instead of scrolling the list: up, more */
      int item = -1, sub = 0;
      float fr = 0.0f;
      if (s->hud.hitDetalle((float)s->ratonX, (float)s->ratonY, &item, &sub, &fr) == Hud::HitPanelEspera) {
        const double w = wl_fixed_to_double(v);
        if (w != 0.0) s->golpes.push_back({(int)Hud::HitPanelEspera, -1, w < 0.0 ? 1 : 0, 0.0f, true});
        return;
      }
    }
    s->hud.correr((float)wl_fixed_to_double(v) * 2.5f);
    s->firmaVista = -1;
    s->sucio = true;
  }
  static void ptrFrame(void *, wl_pointer *) {}
  static void ptrAxisSource(void *, wl_pointer *, uint32_t) {}
  static void ptrAxisStop(void *, wl_pointer *, uint32_t, uint32_t) {}
  static void ptrAxisDiscrete(void *, wl_pointer *, uint32_t, int32_t) {}

  static const struct wl_pointer_listener pointerListener;

  /* ---- keyboard ---- */
  static void kbKeymap(void *data, wl_keyboard *, uint32_t formato, int32_t fd, uint32_t tam) {
#ifdef HAVE_XKBCOMMON
    Impl *s = static_cast<Impl *>(data);
    if (formato == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
      void *m = mmap(nullptr, tam, PROT_READ, MAP_PRIVATE, fd, 0);
      if (m != MAP_FAILED) {
        if (!s->xkbCtx) s->xkbCtx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        xkb_keymap *km = s->xkbCtx ? xkb_keymap_new_from_string(s->xkbCtx, (const char *)m, XKB_KEYMAP_FORMAT_TEXT_V1,
                                                                XKB_KEYMAP_COMPILE_NO_FLAGS)
                                   : nullptr;
        munmap(m, tam);
        if (km) {
          if (s->xkbEstado) xkb_state_unref(s->xkbEstado);
          if (s->xkbMapa) xkb_keymap_unref(s->xkbMapa);
          s->xkbMapa = km;
          s->xkbEstado = xkb_state_new(km);
          if (!s->composeTabla) {
            const char *loc = std::getenv("LC_ALL");
            if (!loc || !*loc) loc = std::getenv("LC_CTYPE");
            if (!loc || !*loc) loc = std::getenv("LANG");
            s->composeTabla = xkb_compose_table_new_from_locale(s->xkbCtx, loc && *loc ? loc : "C", XKB_COMPOSE_COMPILE_NO_FLAGS);
            if (s->composeTabla) s->compose = xkb_compose_state_new(s->composeTabla, XKB_COMPOSE_STATE_NO_FLAGS);
          }
        }
      }
    }
#else
    (void)data, (void)formato, (void)tam;
#endif
    close(fd);
  }
  static void kbEnter(void *, wl_keyboard *, uint32_t, wl_surface *, wl_array *) {}
  static void kbLeave(void *data, wl_keyboard *, uint32_t, wl_surface *) { static_cast<Impl *>(data)->repTecla = 0; }
  static double ahoraSeg() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
  }
  void ponTecla(const std::string &combo, const std::string &texto) {
    teclas.push_back(combo);
    textos.push_back(texto);
  }
  static void kbKey(void *data, wl_keyboard *, uint32_t, uint32_t, uint32_t tecla, uint32_t estado) {
    Impl *s = static_cast<Impl *>(data);
    if (estado != WL_KEYBOARD_KEY_STATE_PRESSED) {
      if (tecla == s->repTecla) s->repTecla = 0;
      return;
    }
    if (s->tecladoPedido == 0) return;
    s->repTecla = 0;
    s->touched = clockNow();
    if (s->restSurf && s->rest.phase != attract::Rest::Leaving) {   /* nor does the key do anything else, not even Escape */
      s->restOut();
      return;
    }
    if (tecla == KEY_ESC) {   /* without xkb too: Esc closes or cancels */
      s->ponTecla("Escape", "");
      return;
    }
#ifdef HAVE_XKBCOMMON
    if (!s->xkbMapa || !s->xkbEstado) return;
    const xkb_keycode_t kc = tecla + 8;
    std::string combo, texto;
    if (!leeTeclaXkb(s->xkbMapa, s->xkbEstado, s->compose, kc, combo, texto)) return;
    s->ponTecla(combo, texto);
    /* the one held down repeats (as the compositor says) */
    // A held Enter must not also confirm launching a game.
    if (s->hud.state().dashboard.console && combo != "Left" && combo != "Right" && combo != "Up" && combo != "Down") return;
    if (s->repRitmo > 0 && xkb_keymap_key_repeats(s->xkbMapa, kc)) {
      s->repTecla = tecla, s->repCombo = combo, s->repTexto = texto;
      s->repSiguiente = ahoraSeg() + (double)s->repEspera / 1000.0;
    }
#endif
  }
  static void kbModifiers(void *data, wl_keyboard *, uint32_t, uint32_t dep, uint32_t lat, uint32_t blo, uint32_t grupo) {
#ifdef HAVE_XKBCOMMON
    Impl *s = static_cast<Impl *>(data);
    if (s->xkbEstado) xkb_state_update_mask(s->xkbEstado, dep, lat, blo, 0, 0, grupo);
#else
    (void)data, (void)dep, (void)lat, (void)blo, (void)grupo;
#endif
  }
  static void kbRepeat(void *data, wl_keyboard *, int32_t ritmo, int32_t espera) {
    Impl *s = static_cast<Impl *>(data);
    s->repRitmo = std::max(0, ritmo), s->repEspera = std::max(0, espera);
  }
  /* (v1.15) the repetition due: one more press of the key still down */
  void repetir() {
    if (repTecla == 0 || repRitmo <= 0 || tecladoPedido == 0) return;
    const double t = ahoraSeg();
    if (t < repSiguiente) return;
    ponTecla(repCombo, repTexto);
    repSiguiente += 1.0 / (double)repRitmo;
    if (repSiguiente < t) repSiguiente = t + 1.0 / (double)repRitmo;   /* very late: they are not chained at once */
  }
  static const struct wl_keyboard_listener keyboardListener;
  /* ask for or release the keyboard: the layer takes it exclusively (layer-shell v1: 1 = yes) */
  /* the value the compositor understands: «on demand» (2) only exists since the protocol's version 4; the request is v1's
     same one with another number, so having bound v4 is enough */
  uint32_t modoTecladoCapa() const {
    if (tecladoPedido == 2) return capaVersion >= 4 ? 2u : 0u;
    return tecladoPedido == 1 ? 1u : 0u;
  }
  void aplicaTeclado() {
    if (!layer) return;
    zwlr_layer_surface_v1_set_keyboard_interactivity(layer, modoTecladoCapa());
    wl_surface_commit(surf);
    wl_display_flush(dpy);
  }
};

const struct wl_registry_listener Overlay::Impl::registryListener = {
    Impl::registryGlobal, Impl::registryGlobalRemove};

const struct zxdg_output_v1_listener Overlay::Impl::xdgListener = {
    Impl::xdgPosicion, Impl::xdgTamano, Impl::xdgTermina, Impl::xdgNombre, Impl::xdgDescripcion};

const struct wl_output_listener Overlay::Impl::outputListener = {
    Impl::outGeometry, Impl::outMode, Impl::outDone, Impl::outScale, Impl::outName, Impl::outDescription};

const struct zwlr_layer_surface_v1_listener Overlay::Impl::layerListener = {Impl::layerConfigure,
                                                                            Impl::layerClosed};
const struct zwlr_layer_surface_v1_listener Overlay::Impl::veloListener = {Impl::veloConfigure, Impl::veloCerrado};

const struct zwlr_layer_surface_v1_listener Overlay::Impl::restListener = {Overlay::Impl::restConfigure, Overlay::Impl::restClosed};
const struct wl_callback_listener Overlay::Impl::restFrameListener = {Overlay::Impl::restDone};
const struct wl_keyboard_listener Overlay::Impl::keyboardListener = {
    Overlay::Impl::kbKeymap, Overlay::Impl::kbEnter,     Overlay::Impl::kbLeave,
    Overlay::Impl::kbKey,    Overlay::Impl::kbModifiers, Overlay::Impl::kbRepeat};

const struct wl_seat_listener Overlay::Impl::seatListener = {Overlay::Impl::seatCapabilities, Overlay::Impl::seatName};
const struct wl_pointer_listener Overlay::Impl::pointerListener = {
    Impl::ptrEnter, Impl::ptrLeave, Impl::ptrMotion, Impl::ptrButton, Impl::ptrAxis,
    Impl::ptrFrame, Impl::ptrAxisSource, Impl::ptrAxisStop, Impl::ptrAxisDiscrete};

const struct wl_buffer_listener Overlay::Impl::bufferListener = {Impl::bufferReleased};
const struct wl_callback_listener Overlay::Impl::cuadroMovListener = {Impl::cuadroMov};
const struct wl_callback_listener Overlay::Impl::cuadroAnimListener = {Impl::cuadroAnim};
#ifdef HAVE_EXT_FONDO
const struct ext_background_effect_manager_v1_listener Overlay::Impl::fondoListener = {Impl::fondoCapacidades};
#endif

#ifdef HAVE_FRACTIONAL_SCALE
const struct wp_fractional_scale_v1_listener Overlay::Impl::escalaListener = {Impl::escalaSuperficie};
#endif

/* ---------------- public API ---------------- */

Overlay::Overlay() : d(new Impl()) {}

Overlay::~Overlay() = default;

bool Overlay::open(std::string *err) {
  d->dpy = wl_display_connect(nullptr);
  if (!d->dpy) {
    if (err) *err = "no hay sesión de Wayland a la que conectarse (WAYLAND_DISPLAY)";
    return false;
  }
  d->registry = wl_display_get_registry(d->dpy);
  wl_registry_add_listener(d->registry, &Impl::registryListener, d.get());
  wl_display_roundtrip(d->dpy);
  /* the monitors are already bound: we request their logical size now, so it does not depend on the order the compositor
     announces the protocols in */
  if (d->xdgMgr) {
    for (Impl::Monitor *m : d->monitores)
      if (m->obj && !m->xdg) {
        m->xdg = zxdg_output_manager_v1_get_xdg_output(d->xdgMgr, m->obj);
        if (m->xdg) zxdg_output_v1_add_listener(m->xdg, &Impl::xdgListener, m);
      }
  }
  wl_display_roundtrip(d->dpy);
  wl_display_roundtrip(d->dpy);   /* each monitor's details arrive in several rounds */
  d->eligeMonitor();

  if (!d->shell || !d->comp || !d->shm) {
    if (err) {
      std::string falta;
      if (!d->shell) falta += " wlr-layer-shell";
      if (!d->comp) falta += " compositor";
      if (!d->shm) falta += " memoria compartida";
      *err = "el compositor no ofrece:" + falta;
    }
    return false;
  }
  if (d->anchoE <= 0 || d->altoE <= 0) {
    if (err) *err = "no se conoció el tamaño de ningún monitor";
    return false;
  }
  if (d->beamAlpha || d->introOnly) return true;
  d->surf = wl_compositor_create_surface(d->comp);
#ifdef HAVE_FRACTIONAL_SCALE
  if (d->escalaMgr) {
    d->escalaSuperf = wp_fractional_scale_manager_v1_get_fractional_scale(d->escalaMgr, d->surf);
    if (d->escalaSuperf) wp_fractional_scale_v1_add_listener(d->escalaSuperf, &Impl::escalaListener, d.get());
  }
  if (d->viewporter) d->viewport = wp_viewporter_get_viewport(d->viewporter, d->surf);
  wl_display_roundtrip(d->dpy);
#endif
  std::string e;
  d->atlasListo = d->hud.buildAtlas(&e);
  if (!d->atlasListo && err) *err = "la interfaz saldrá sin texto: " + e;
  return true;
}

bool Overlay::showGameIntro(const std::string &output, const gameintro::Cover &art, const std::string &title,
                            bool animate, bool track, const std::atomic<bool> &cancelled) {
  if (output.empty() || cancelled) return false;
  Overlay overlay;
  Impl &s = *overlay.d;
  s.introOnly = true;
  s.pistaMonitor = output;
  if (!overlay.open()) return false;
  Impl::Monitor *monitor = nullptr;
  for (auto *m : s.monitores)
    if (m->vivo && m->obj && m->nombre == output) monitor = m;
  // A disconnected or renamed output must never fall back to the other one.
  if (!monitor || cancelled) return false;
  bool scale = false;
#ifdef HAVE_FRACTIONAL_SCALE
  scale = s.viewporter != nullptr;
#endif
  int width = monitor->anchoLog, height = monitor->altoLog;
  if (width <= 0 || height <= 0) {
    const int factor = std::max(1,monitor->escala);
    width = (monitor->modeW > 0 ? monitor->modeW : monitor->anchoFis) / factor;
    height = (monitor->modeH > 0 ? monitor->modeH : monitor->altoFis) / factor;
    if (monitor->transformacion & 1u) std::swap(width,height);
  }
  const auto card = gameintro::compose(art, title, width, height, scale);
  if (card.pixels.empty() || cancelled) return false;

  struct State { bool ready = false, closed = false; } state;
  static const zwlr_layer_surface_v1_listener listener = {
    [](void *data, zwlr_layer_surface_v1 *layer, uint32_t serial, uint32_t, uint32_t) {
      zwlr_layer_surface_v1_ack_configure(layer, serial);
      static_cast<State *>(data)->ready = true;
    },
    [](void *data, zwlr_layer_surface_v1 *) { static_cast<State *>(data)->closed = true; }
  };
  auto *surface = wl_compositor_create_surface(s.comp);
  if (!surface) return false;
  auto *layer = zwlr_layer_shell_v1_get_layer_surface(s.shell, surface, monitor->obj,
      ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "spatialhub-game-intro");
  auto *empty = wl_compositor_create_region(s.comp);
  if (!layer || !empty) {
    if (layer) zwlr_layer_surface_v1_destroy(layer);
    if (empty) wl_region_destroy(empty);
    wl_surface_destroy(surface);
    return false;
  }
  wl_surface_set_input_region(surface, empty);
  wl_region_destroy(empty);
  zwlr_layer_surface_v1_add_listener(layer, &listener, &state);
  zwlr_layer_surface_v1_set_keyboard_interactivity(layer, 0);
  zwlr_layer_surface_v1_set_exclusive_zone(layer, -1);
  zwlr_layer_surface_v1_set_anchor(layer, ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
  zwlr_layer_surface_v1_set_size(layer, card.logicalW, card.logicalH);
  zwlr_layer_surface_v1_set_margin(layer, 0, 0, 10, 12);
#ifdef HAVE_FRACTIONAL_SCALE
  wp_viewport *viewport = scale ? wp_viewporter_get_viewport(s.viewporter, surface) : nullptr;
  if (viewport) wp_viewport_set_destination(viewport, card.logicalW, card.logicalH);
#endif
  wl_surface_commit(surface);
  std::vector<Impl::Bloque *> buffers;
  gameintro::Motion motion;
  const double opened = Impl::ahoraSeg();
  double start = -1., next = 0.;
  bool shown = false;
  while (!cancelled && monitor->vivo && !state.closed) {
    const double now = Impl::ahoraSeg();
    if (!state.ready && now-opened > 1.5) break;
    if (state.ready && start < 0.) start = now;
    if (start >= 0. && now-start >= gameintro::duration) break;
    if (state.ready && (!shown || (animate && now >= next))) {
      Impl::Bloque *buffer = nullptr;
      for (auto *b : buffers) if (b->libre) { buffer = b; break; }
      if (!buffer && buffers.size() < 2) {
        buffer = Impl::nuevoBloque(s.shm,card.w,card.h,nullptr);
        if (!buffer) break;
        buffers.push_back(buffer);
      }
      if (buffer) {
        headshare::Pose pose;
        const bool seen = animate && track && headshare::read(pose, .22) && pose.seen &&
            std::isfinite(pose.cm[0]) && std::isfinite(pose.cm[1]) && std::isfinite(pose.cm[2]) && pose.cm[2]>0;
        motion.update(now-start,animate,seen,pose.cm);
        gameintro::render(card, reinterpret_cast<uint32_t *>(buffer->mapa), motion);
        buffer->libre = false;
        wl_surface_attach(surface,buffer->buf,0,0);
        wl_surface_damage(surface,0,0,card.logicalW,card.logicalH);
        wl_surface_commit(surface);
        shown = true;
      }
      next = now + 1./40.;
    }
    const int wait = !shown || !animate ? 40 : std::clamp(int(std::ceil(1000.*(next-Impl::ahoraSeg()))),1,26);
    if (overlay.waitAndDispatch(wait) < 0) break;
  }
#ifdef HAVE_FRACTIONAL_SCALE
  if (viewport) wp_viewport_destroy(viewport);
#endif
  zwlr_layer_surface_v1_destroy(layer);
  wl_surface_destroy(surface);
  for (auto *buffer : buffers) Impl::freeBlock(buffer);
  wl_display_flush(s.dpy);
  return shown;
}

void Overlay::setPantalla(const std::string &pista) {
  if (!d) return;
  d->pistaMonitor = pista;
  d->eligeMonitor();
}

bool Overlay::pantallaReconocida() const { return d && d->reconocido; }

bool Overlay::available() const { return d && d->shell && d->comp && d->shm && d->surf; }

int Overlay::fd() const { return d->dpy ? wl_display_get_fd(d->dpy) : -1; }

int Overlay::dispatchPending() {
  if (!d->dpy) return -1;
  const int r = wl_display_dispatch_pending(d->dpy);
  if (wl_display_get_error(d->dpy) != 0) d->marcaConexionCaida();
  else {
    d->paintPending();
    wl_display_flush(d->dpy);
  }
  return r;
}

int Overlay::waitAndDispatch(int ms) {
  if (!d->dpy) return -1;
  d->restTick();   /* (v1.72) */
  d->cursorTick();   /* (v1.58) */
  d->launcherCoverTick();
#ifdef HAVE_SDBUS
  const bool watchColumns = d->tarjetaPuesta && d->hud.floatingColumns() && !d->veloSurf;
  d->columnPointer.enable(watchColumns);
  if (watchColumns && d->elegido) {
    const int x = d->columnPointer.read(d->elegido->nombre);
    if (x >= 0 && d->hud.followColumnPointer(x / 100.0f)) {
      d->firmaVista = -1;
      d->pintar();
    }
  }
#endif
  /* with the connection broken, `prepare_read` does not stop failing and neither does `dispatch_pending`: the earlier loop
     kept turning for ever (the panel did not close even with SIGTERM; seen in a separate KWin on remaking the layer with
     the canvas still attached) */
  if (wl_display_get_error(d->dpy) != 0) {
    d->marcaConexionCaida();
    return -1;
  }
  while (wl_display_prepare_read(d->dpy) != 0)
    if (wl_display_dispatch_pending(d->dpy) < 0) {
      d->marcaConexionCaida();
      return -1;
    }
  wl_display_flush(d->dpy);
  /* with a key down, it wakes up in time for its repetition (v1.15) */
  if (d->repTecla != 0 && d->repRitmo > 0 && d->tecladoPedido != 0) {
    const int repeatMs = std::max(0, (int)std::ceil((d->repSiguiente - Impl::ahoraSeg()) * 1000.0));
    ms = ms < 0 ? repeatMs : std::min(ms, repeatMs);
  }
  const int paintMs = d->paintDelay();
  if (paintMs >= 0) ms = ms < 0 ? paintMs : std::min(ms, paintMs);
  struct pollfd p{wl_display_get_fd(d->dpy), POLLIN, 0};
  int n = ::poll(&p, 1, ms);
  int r = 0;
  if (n > 0) {
    wl_display_read_events(d->dpy);
    r = dispatchPending();
  } else {
    wl_display_cancel_read(d->dpy);
    if (paintMs >= 0) {
      d->paintPending();
      wl_display_flush(d->dpy);
    }
  }
  d->repetir();
  if (d->beamAlpha && !d->veloLayer) return -1;
  return r;
}

void Overlay::showAsk(const std::string &titulo, const std::string &cuerpo) {
  if (!available()) return;
  Impl &s = *d;
  const bool launcher = s.hud.state().padLauncher.visible;
  if (!launcher && !s.hud.state().desktopDepthView)
    s.hud.layout = hudlayout::fromSettings(ajuste::leerServeConf());
  const bool fullDepth = s.hud.state().desktopDepthView;
  const bool sideGuide = s.hud.state().padDeskHints || s.hud.state().padGameGuide != pad::GameGuideView::Hidden;
  const bool passive = !s.hud.state().passiveNotice.empty() || launcher || fullDepth || sideGuide;
  s.titulo = titulo;
  s.cuerpo = cuerpo;
  s.hud.state().ask = !passive;
  s.hud.state().overlayOn = false;
  s.hud.setAskText(s.titulo, s.cuerpo);
  s.hud.begin(s.anchoE, s.altoE, s.altoLogico());

  /* The desktop may have changed since the service started (another screen connected, the lens's 3D mode, a suspend): the
     monitor is chosen again and, if the layer was on another one, it is remade so that the card does not end up on the
     wrong screen. */
  s.eligeMonitor();
  for (int esperarNombre = 0; esperarNombre < 4 && s.elegido &&
                               (s.elegido->nombre.empty() || s.elegido->anchoFis <= 0); ++esperarNombre) {
    /* the screen has just been announced and does not bring a name or modes yet: without those data the choice is made
       blindly and may fall on the wrong monitor */
    s.esperar(60);
    s.eligeMonitor();
  }
  if (passive && !s.pistaMonitor.empty() && (!s.elegido || s.elegido->nombre != s.pistaMonitor)) {
    s.limpiaTarjeta();
    return;
  }
  if (s.layer && s.capaEn != (s.elegido ? s.elegido->obj : nullptr))
    s.quitaEscuchaLayer();   /* destroys the layer: it will be created again on the right monitor */

  s.hud.begin(s.anchoE, s.altoE, s.altoLogico());   /* in case the monitor changed size */
  if (!s.ajustaGeometria()) return;
  if (entornoOdyssey("ODYSSEYVK_DEBUG_UI"))
    std::printf("[depurar capa] lienzo %dx%d escala %.2f hud %.2f | recorte ox=%.0f oy=%.0f buf=%dx%d | ventana %dx%d\n",
                s.anchoE, s.altoE, s.escala, s.hud.scale(), s.ox, s.oy, s.bufAncho, s.bufAlto,
                s.supAncho, s.supAlto);

  if (!s.layer) {
    const uint32_t depthLayer = fullDepth ? ZWLR_LAYER_SHELL_V1_LAYER_TOP : ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;
    s.layer = zwlr_layer_shell_v1_get_layer_surface(s.shell, s.surf, s.elegido ? s.elegido->obj : nullptr,
                                                    depthLayer, "odysseyvk");
    if (!s.layer) {
      d->aviso = "el compositor rechazó la capa superpuesta";
      return;
    }
    zwlr_layer_surface_v1_add_listener(s.layer, &Impl::layerListener, d.get());
    s.capaEn = s.elegido ? s.elegido->obj : nullptr;
  }
  uint32_t anchor = ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
  if (!sideGuide) anchor |= ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM;
  const bool positioned = s.positionedCard();
  if (positioned) anchor = ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT;
  zwlr_layer_surface_v1_set_anchor(s.layer, anchor);
  zwlr_layer_surface_v1_set_margin(s.layer,positioned ? s.aQuiere(s.oy) : 0,0,0,positioned ? s.aQuiere(s.ox) : 0);
  /* Let KWin place the launcher above any reserved space, like the controller hints. */
  zwlr_layer_surface_v1_set_exclusive_zone(s.layer, !positioned && !s.hud.state().dashboard.console && !fullDepth && !sideGuide &&
      (passive || s.hud.state().compactDepthCard) ? 0 : -1);
  if (passive) zwlr_layer_surface_v1_set_keyboard_interactivity(s.layer, 0);
  zwlr_layer_surface_v1_set_size(s.layer, (uint32_t)s.supAncho, (uint32_t)s.supAlto);
#ifdef HAVE_FRACTIONAL_SCALE
  if (s.viewport) wp_viewport_set_destination(s.viewport, s.supAncho, s.supAlto);
#endif
  s.hayConfigure = false;
  s.lienzoPuesto = false;
  wl_surface_commit(s.surf);

  /* the compositor has to confirm the size before the canvas is put on top */
  const int attempts = passive ? 5 : 100;
  for (int intento = 0; intento < attempts && !s.hayConfigure && !s.cerrada; ++intento)
    if (s.esperar(50) < 0) break;
  if (passive && (!s.hayConfigure || s.cerrada)) return;
  s.tarjetaPuesta = true;
  s.cerrada = false;
  s.pintar();
}

Hud &Overlay::hud() { return d->hud; }

bool Overlay::padWindowHasAnchor() const { return d->padWindowSubsurface != nullptr; }

bool Overlay::padWindowPointerOnControl() const {
  // The shell only sends pointer enter over the two interactive rectangles.
  return d->ratonDentro;
}

void Overlay::movePadWindowFrame(int x, int y) {
  auto &s = *d;
  auto &canvas = s.hud.state().padWindowFrame.canvas;
  if (canvas.x == x && canvas.y == y) return;
  canvas.x = x;
  canvas.y = y;
  s.padWindowPressed = padframe::Control::None;
  s.placePadWindow(x, y);
  wl_surface_commit(s.padWindowAnchor ? s.padWindowAnchor : s.surf);
  wl_display_flush(s.dpy);
}

bool Overlay::showPadWindowFrame(const padframe::Layout &frame, bool flat, const std::array<float, 3> &accent,
                                 const std::string &captureViewer) {
  if (!available() || frame.canvas.w <= 0 || frame.canvas.h <= 0 || d->cerrada) return false;
  Impl &s = *d;
  const bool captured = !captureViewer.empty();
  const uint32_t layerType = captured || frame.shade.w > 0 ? ZWLR_LAYER_SHELL_V1_LAYER_TOP : ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;
  const bool first = !s.layer;
  if (!s.layer) {
    s.eligeMonitor();
    if (!s.elegido || s.elegido->nombre != s.pistaMonitor) return false;
    if (!s.createPadWindowAnchor()) return false;
    s.pendingPadFrameViewer = captureViewer;
    wl_surface *anchor = s.padWindowAnchor ? s.padWindowAnchor : s.surf;
    // Only this service's captured controller frame uses KWin's utility window type.
    s.layer = zwlr_layer_shell_v1_get_layer_surface(s.shell, anchor, s.elegido->obj, layerType,
                                                    captured ? "utility" : "odysseyvk");
    if (!s.layer) return false;
    zwlr_layer_surface_v1_add_listener(s.layer, &Impl::layerListener, d.get());
    s.capaEn = s.elegido->obj;
    uint32_t edges = ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT;
    if (s.padWindowAnchor) {
      edges |= ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
      zwlr_layer_surface_v1_set_size(s.layer, 0, 0);
    }
    zwlr_layer_surface_v1_set_anchor(s.layer, edges);
    zwlr_layer_surface_v1_set_exclusive_zone(s.layer, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(s.layer, 0);
  }
  auto &state = s.hud.state();
  double renderScale = 1.0;
#ifdef HAVE_FRACTIONAL_SCALE
  if (s.viewport) renderScale = s.escala;
#endif
  const auto &previous = state.padWindowFrame;
  const bool layerChanged = !first && ((frame.shade.w > 0) != (previous.shade.w > 0));
#ifdef ZWLR_LAYER_SURFACE_V1_SET_LAYER_SINCE_VERSION
  if (layerChanged && s.capaVersion >= ZWLR_LAYER_SURFACE_V1_SET_LAYER_SINCE_VERSION)
    zwlr_layer_surface_v1_set_layer(s.layer, layerType);
#endif
  const bool resized = frame.canvas.w != previous.canvas.w || frame.canvas.h != previous.canvas.h;
  const bool moved = frame.canvas.x != previous.canvas.x || frame.canvas.y != previous.canvas.y;
  const bool redraw = !s.tarjetaPuesta || !frame.sameContent(previous) || flat != state.pastilla2D ||
                      state.controllerAccent != accent ||
                      std::fabs(renderScale - state.padWindowScale) > 0.001;
  if (moved || !(frame.close == previous.close) || !(frame.grip() == previous.grip()))
    s.padWindowPressed = padframe::Control::None;
  state.padWindowFrame = frame;
  state.padWindowScale = (float)renderScale;
  state.pastilla2D = flat;
  state.controllerAccent = accent;
  if (resized || !s.tarjetaPuesta) {
    s.supAncho = frame.canvas.w;
    s.supAlto = frame.canvas.h;
    if (!s.padWindowAnchor) zwlr_layer_surface_v1_set_size(s.layer, (uint32_t)s.supAncho, (uint32_t)s.supAlto);
#ifdef HAVE_FRACTIONAL_SCALE
    if (s.padWindowAnchor && s.viewport) wp_viewport_set_destination(s.viewport, s.supAncho, s.supAlto);
#endif
  }
  if (moved || !s.tarjetaPuesta) s.placePadWindow(frame.canvas.x, frame.canvas.y);
  if (redraw) {
    s.setCanvasSize(std::max(1, (int)std::lround(s.supAncho * renderScale)),
                    std::max(1, (int)std::lround(s.supAlto * renderScale)), 0);
    s.sucio = true;
  }
  if (s.padWindowAnchor) {
    if (first || (!redraw && moved)) wl_surface_commit(s.padWindowAnchor);
  } else if (resized || moved || first || layerChanged) {
    wl_surface_commit(s.surf);
  }
  if (moved && !redraw) wl_display_flush(s.dpy);
  s.tarjetaPuesta = true;
  return true;
}

void Overlay::showPadHints(bool keyboard, bool keyboardUp, bool video, bool youtube, bool collapsed, bool capturedOutput) {
  if (!d) return;
  if (!d->layer && capturedOutput) d->pendingPadGuide = true;
  const bool sameRows = askVisible() && d->hud.state().padDeskHints && d->hud.state().padDeskKeyboard == keyboard &&
                        d->hud.state().padDeskVideo == video && d->hud.state().padDeskYoutube == youtube;
  d->hud.state().padDeskHints = true;
  d->hud.state().padDeskKeyboard = keyboard;
  d->hud.state().padDeskKeyboardUp = keyboardUp;
  d->hud.state().padDeskVideo = video;
  d->hud.state().padDeskYoutube = youtube;
  d->hud.state().padGuideCollapsed = collapsed;
  if (sameRows) dirty();
  else showAsk({}, {});
}

void Overlay::showGameGuide(pad::GameGuideView view) {
  d->hud.state().padGameGuide = view;
  if (askVisible()) dirty();
  else showAsk({}, {});
}

struct GameGuideOverlay::Impl {
  std::mutex mutex;
  std::condition_variable changed;
  std::thread worker;
  pad::GameGuideView view = pad::GameGuideView::Hidden;
  std::string output;
  std::array<float, 3> accent{};
  bool stop = false;

  ~Impl() {
    {
      std::lock_guard<std::mutex> lock(mutex);
      stop = true;
    }
    changed.notify_one();
    if (worker.joinable()) worker.join();
  }

  void run() {
    using View = pad::GameGuideView;
    using namespace std::chrono_literals;
    std::unique_ptr<Overlay> overlay;
    std::string shownOutput;
    auto shownView = View::Hidden;
    std::array<float, 3> shownAccent{};
    for (;;) {
      View requested;
      std::string screen;
      std::array<float, 3> tone;
      {
        std::unique_lock<std::mutex> lock(mutex);
        if (view == View::Hidden) {
          lock.unlock();
          overlay.reset();
          shownView = View::Hidden;
          lock.lock();
          changed.wait(lock, [&] { return stop || view != View::Hidden; });
        }
        if (stop) return;
        requested = view;
        screen = output;
        tone = accent;
      }
      if (screen != shownOutput) overlay.reset();
      if (!overlay) {
        overlay = std::make_unique<Overlay>();
        overlay->setPantalla(screen);
        shownOutput = screen;
        shownView = View::Hidden;
        if (!overlay->open()) overlay.reset();
      }
      if (overlay && (shownView != requested || shownAccent != tone)) {
        overlay->hud().state().controllerAccent = tone;
        overlay->showGameGuide(requested);
        if (overlay->askVisible()) shownView = requested, shownAccent = tone;
        else overlay.reset();
      }
      if (overlay && overlay->waitAndDispatch(16) >= 0 && overlay->askVisible()) continue;
      overlay.reset();
      std::unique_lock<std::mutex> lock(mutex);
      changed.wait_for(lock, 400ms, [&] { return stop || requested != view || screen != output || tone != accent; });
    }
  }
};

struct WheelPulseOverlay::Impl {
  std::thread worker;
  std::atomic<bool> stop{false}, running{false};
  ~Impl() {
    stop = true;
    if (worker.joinable()) worker.join();
  }
  void run(std::string output, std::array<float, 3> accent, float posX, float posY) {
    Overlay overlay;
    overlay.setPantalla(output);
    if (overlay.open()) {
      Hud::State &st = overlay.hud().state();
      st.controllerAccent = accent;
      st.padLauncher = {};
      st.padLauncher.visible = true, st.padLauncher.pulse = true, st.padLauncher.posX = posX, st.padLauncher.posY = posY;
      const auto start = std::chrono::steady_clock::now();
      overlay.showAsk({}, {});
      while (!stop && overlay.askVisible()) {
        const float t = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
        if (t >= wheelpulse::kSeconds) break;
        st.padLauncher.pulseT = t;
        overlay.dirty();
        if (overlay.waitAndDispatch(16) < 0) break;
      }
    }
    running = false;
  }
};

WheelPulseOverlay::WheelPulseOverlay() = default;
WheelPulseOverlay::~WheelPulseOverlay() = default;
void WheelPulseOverlay::play(const std::string &output, const std::array<float, 3> &accent, float posX, float posY) {
  if (playing()) return;
  d = std::make_unique<Impl>();   /* the last one, finished, is joined here */
  d->running = true;
  d->worker = std::thread([impl = d.get(), output, accent, posX, posY] { impl->run(output, accent, posX, posY); });
}
void WheelPulseOverlay::stop() {
  if (d) d->stop = true;
}
bool WheelPulseOverlay::playing() const { return d && d->running; }

GameGuideOverlay::GameGuideOverlay() = default;
GameGuideOverlay::~GameGuideOverlay() = default;

void GameGuideOverlay::show(pad::GameGuideView view, const std::string &output, const std::array<float, 3> &accent) {
  if (!d) {
    if (view == pad::GameGuideView::Hidden) return;
    d = std::make_unique<Impl>();
  }
  {
    std::lock_guard<std::mutex> lock(d->mutex);
    if (d->view == view && d->output == output && d->accent == accent) return;
    d->view = view;
    d->output = output;
    d->accent = accent;
  }
  if (!d->worker.joinable()) d->worker = std::thread([impl = d.get()] { impl->run(); });
  d->changed.notify_one();
}

/* (v1.72) */
double Overlay::lastTouch() const { return d ? d->touched : 0.0; }
void Overlay::touch() {
  if (d) d->touched = Impl::clockNow();
}
void Overlay::dirty() {
  if (d) d->sucio = true;
}
bool Overlay::restShown() const { return d && d->restSurf != nullptr; }
void Overlay::restHead(bool seen, double cmX, double cmY, double cmZ) {
  if (d) d->headSeen = seen, d->headCm[0] = cmX, d->headCm[1] = cmY, d->headCm[2] = cmZ, d->headAt = Impl::clockNow();
}
void Overlay::restWake() {
  if (d) d->restOut();
}
void Overlay::canvas(int *w, int *h) const { *w = d ? d->anchoE : 0, *h = d ? d->altoE : 0; }
bool Overlay::restShow(const std::vector<RestCover> &covers, std::string *err, const RestCover *caption) {
  if (!available() || d->restSurf) return false;
  Impl &s = *d;
  s.restCovers.clear(), s.restCaption = AttractGl::Cover{};
  if (caption) s.restCaption.rgba = caption->rgba, s.restCaption.w = caption->w, s.restCaption.h = caption->h;
  for (const RestCover &c : covers) {
    AttractGl::Cover q;
    q.rgba = c.rgba, q.w = c.w, q.h = c.h, q.inGrid = c.inGrid, q.x = c.x, q.y = c.y, q.gw = c.gw, q.gh = c.gh;
    s.restCovers.push_back(std::move(q));
  }
  s.restSurf = wl_compositor_create_surface(s.comp);
  s.restFace = attract::Head{}, s.headSeen = false;
  s.rest.phase = attract::Rest::Entering, s.rest.since = s.restAt = Impl::clockNow();
  s.restDrawn = -1.0;
  /* a subsurface of the panel's, always on top of it. In a layer of its own KWin put it UNDER the panel as soon as the panel had been clicked:
     what appears without taking the focus goes under the active window, also in the same layer. SEEN in a separate KWin (6.8.3): the covers
     turning behind the settings, and the mouse, which was on the panel, did not wake them (Rodolfo: «el sistema acaba de mostrar el 3d view de
     los juegos detras de la pantalla principal de settings») */
  /* the monitor's size now, not that of when the panel was opened */
  s.restW = s.elegido && s.elegido->anchoLog > 0 ? s.elegido->anchoLog : s.logAncho, s.restH = s.elegido && s.elegido->altoLog > 0 ? s.elegido->altoLog : s.logAlto;
  if (s.subComp && s.layer && s.lienzoPuesto && s.restW > 0 && s.restH > 0) {
    s.restSub = wl_subcompositor_get_subsurface(s.subComp, s.restSurf, s.surf);
    wl_subsurface_set_position(s.restSub, -s.margenIzq, -s.margenArr);
    wl_subsurface_set_desync(s.restSub);   /* it draws at its own pace: the panel is not painted meanwhile */
    wl_region *none = wl_compositor_create_region(s.comp);
    wl_surface_set_input_region(s.restSurf, none);   /* the mouse goes through it: see restRules */
    wl_region_destroy(none);
    wl_surface_commit(s.surf);             /* its place takes effect with the panel's commit */
    s.restTakesMouse();
    s.restOpen(s.restW, s.restH);
    wl_display_flush(s.dpy);
    if (s.rest.shown()) return true;
    s.restTick();
    return (err && (*err = "the covers cannot be drawn", true)), false;
  }
  s.restLayer = zwlr_layer_shell_v1_get_layer_surface(s.shell, s.restSurf, s.elegido ? s.elegido->obj : nullptr, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "odysseyvk-rest");
  if (!s.restLayer) {
    wl_surface_destroy(s.restSurf);
    s.restSurf = nullptr;
    s.rest.phase = attract::Rest::Off;
    return (err && (*err = "no layer", true)), false;
  }
  zwlr_layer_surface_v1_add_listener(s.restLayer, &Impl::restListener, &s);
  zwlr_layer_surface_v1_set_anchor(s.restLayer, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
  zwlr_layer_surface_v1_set_size(s.restLayer, 0, 0);
  zwlr_layer_surface_v1_set_exclusive_zone(s.restLayer, -1);
  zwlr_layer_surface_v1_set_keyboard_interactivity(s.restLayer, 0);   /* the keyboard stays the panel's */
  wl_surface_commit(s.restSurf);
  wl_display_flush(s.dpy);
  return true;
}
bool Overlay::carouselShow(const std::vector<RestCover> &covers, float x, float y, float w, float h, double turned, std::string *err) {
  if (!available() || d->restSurf) return false;
  Impl &s = *d;
  if (!s.subComp || !s.layer || !s.lienzoPuesto || s.escala <= 0.0) return (err && (*err = "no subsurface for the box", true)), false;
  const double k = (double)s.hud.scale();
  /* the box, from canvas points to the panel surface's logical points, and to the screen's pixels for its buffer */
  const int lx = (int)std::lround((x * k - s.ox) / s.escala), ly = (int)std::lround((y * k - s.oy) / s.escala);
  const int lw = (int)std::lround(w * k / s.escala), lh = (int)std::lround(h * k / s.escala);
  if (lw < 64 || lh < 64) return (err && (*err = "the box is too small", true)), false;
  s.restCovers.clear(), s.restCaption = AttractGl::Cover{};
  for (const RestCover &c : covers) {
    AttractGl::Cover q;
    q.rgba = c.rgba, q.w = c.w, q.h = c.h;
    s.restCovers.push_back(std::move(q));
  }
  s.carousel = true, s.carTurn = turned;
  s.restSurf = wl_compositor_create_surface(s.comp);
  s.restFace = attract::Head{}, s.headSeen = false;
  s.rest.phase = attract::Rest::Entering, s.rest.since = s.restAt = Impl::clockNow();
  s.restDrawn = -1.0;
  s.restW = lw, s.restH = lh;
  s.restSub = wl_subcompositor_get_subsurface(s.subComp, s.restSurf, s.surf);
  wl_subsurface_set_position(s.restSub, lx, ly);
  wl_subsurface_set_desync(s.restSub);
  wl_region *none = wl_compositor_create_region(s.comp);
  wl_surface_set_input_region(s.restSurf, none);   /* the mouse goes through it to the panel */
  wl_region_destroy(none);
  wl_surface_commit(s.surf);
  s.restOpen(lw, lh, (int)std::lround(w * k), (int)std::lround(h * k));
  wl_display_flush(s.dpy);
  if (s.rest.shown()) return true;
  s.restTick();
  return (err && (*err = "the covers cannot be drawn", true)), false;
}
bool Overlay::carouselShown() const { return d && d->restSurf && d->carousel && d->rest.shown(); }
void Overlay::carouselTurn(double turned) {
  if (d) d->carTurn = turned;
}
bool Overlay::carouselCover(int slot, const RestCover &c) {
  if (!d || !d->carousel || !d->restGl) return false;
  AttractGl::Cover q;
  q.rgba = c.rgba, q.w = c.w, q.h = c.h;
  return d->restGl->setCover(slot, q);
}
void Overlay::carouselLabel(const RestCover &c) {
  if (!d) return;
  d->carLabel.rgba = c.rgba, d->carLabel.w = c.w, d->carLabel.h = c.h;
  if (d->carousel && d->restGl) d->restGl->label(d->carLabel);
}
void Overlay::carouselOff() {
  if (d && d->carousel) d->restOut();
}
bool Overlay::restPng(const std::string &path, std::string *err) {
  std::vector<uint8_t> px;
  int w = 0, h = 0;
  if (!d || !d->restGl || !d->restGl->draw(d->rest.amount(Impl::clockNow()), Impl::clockNow() - d->restAt, err, false) || !d->restGl->read(px, &w, &h)) return false;
  if (glPngSave(path, w, h, px.data())) return true;
  if (err) *err = "the PNG could not be written";
  return false;
}

void Overlay::desenfoque(bool si) {
  if (d) d->desenfoqueQuerido = si;
}

bool Overlay::puedeAparecerSola() const { return d && d->puedeAparecerSola(); }
bool Overlay::lienzoPuesto() const { return d && d->lienzoPuesto; }

bool Overlay::aparicion(float a) {
#if defined(HAVE_ALFA_MOD) && defined(HAVE_FRACTIONAL_SCALE)
  if (!d || !d->puedeAparecerSola() || !d->surf) return false;
  Impl &s = *d;
  a = std::max(0.0f, std::min(1.0f, a));
  s.aparSola = true;
  if (!s.alfaSup) s.alfaSup = wp_alpha_modifier_v1_get_surface(s.alfaMgr, s.surf);
  if (!s.alfaSup) return false;
  /* the same as dibujaPanel did: the interface, (1 - a)^2 of its rise further up, and everything at that opacity */
  s.filaFuente = s.filasDeMas > 0 ? (double)((1.0f - a) * (1.0f - a)) * (double)s.hud.subidaAparicion() : 0.0;
  wp_alpha_modifier_surface_v1_set_multiplier(s.alfaSup, a >= 1.0f ? UINT32_MAX : (uint32_t)((double)a * 4294967295.0));
  if (!(s.layer && !s.hayConfigure)) {
    /* the first canvas could not be sent if the layer was not confirmed yet (it always happens on opening): it is painted
       now, as each turn's repaint used to do. Afterwards, without a new canvas: painting costs nothing */
    if (!s.lienzoPuesto && s.tarjetaPuesta) s.pintar();
    else if (s.lienzoPuesto) {
      // A resize can be pending while the previous buffer is still attached.
      if (s.ultimoBloque && s.matchesCanvas(*s.ultimoBloque) && s.bufAlto == s.pintAlto) s.ponFuente();
      wl_surface_commit(s.surf);
    }
  }
  wl_display_flush(s.dpy);
  return true;
#else
  (void)a;
  return false;
#endif
}

void Overlay::repaint() {
  if (d && d->tarjetaPuesta) d->pintar();
}

bool Overlay::hasPendingHits() const { return d && !d->golpes.empty(); }

bool Overlay::takeGolpe(Golpe &g) {
  if (!d || d->golpes.empty()) return false;
  g = d->golpes.front();
  d->golpes.erase(d->golpes.begin());
  return true;
}

/* The settings panel: the same set-up as the card, but without anchors (centred) and with the canvas exactly its box. */
void Overlay::showPanel(bool grande, bool velo) {
  if (!available()) return;
  Impl &s = *d;
  s.hud.state().panel = true;
  s.hud.state().ask = false;
  s.hud.state().overlayOn = false;
  /* (v1.16) at double, but without exceeding what fits of the 1280x720 design: on the lens's 4K it is 2.00, and on a
     smaller screen the frame shrank (to 0.5 at 1280x720) without what is inside the card following it */
  auto escalaGrande = [&s] {
    if (s.anchoE <= 0 || s.altoE <= 0) return 2.0f;
    return std::max(1.0f, std::min(2.0f, std::min((float)s.anchoE / 1280.0f, (float)s.altoE / 720.0f)));
  };
  s.hud.setScale(grande ? escalaGrande() : 0.0f);
  s.hud.begin(s.anchoE, s.altoE, s.altoLogico());

  /* The desktop may have changed since the service started (another screen connected, the lens's 3D mode, a suspend): the
     monitor is chosen again and, if the layer was on another one, it is remade so that the card does not end up on the
     wrong screen. */
  s.eligeMonitor();
  for (int esperarNombre = 0; esperarNombre < 4 && s.elegido &&
                               (s.elegido->nombre.empty() || s.elegido->anchoFis <= 0); ++esperarNombre) {
    /* the screen has just been announced and does not bring a name or modes yet: without those data the choice is made
       blindly and may fall on the wrong monitor */
    s.esperar(60);
    s.eligeMonitor();
  }
  if (s.layer && s.capaEn != (s.elegido ? s.elegido->obj : nullptr))
    s.quitaEscuchaLayer();   /* destroys the layer: it will be created again on the right monitor */

  if (grande) s.hud.setScale(escalaGrande());   /* with the monitor already chosen */
  s.logAncho = (s.elegido && s.elegido->anchoLog > 0) ? s.elegido->anchoLog : (int)(s.anchoE / std::max(0.25, s.escala));
  s.logAlto = (s.elegido && s.elegido->altoLog > 0) ? s.elegido->altoLog : (int)(s.altoE / std::max(0.25, s.escala));
  /* (3.1) the window this monitor remembers (its size to the hud now, its place below), or the one it comes with */
  panelwindow::Box remembered{-1.0f, -1.0f, 0.0f, 0.0f};
  const bool inWindow = s.hud.state().marco && s.hud.state().windowLayout();
  if (!s.panelMontado && inWindow) remembered = s.leeVentana();
  s.hud.begin(s.anchoE, s.altoE, s.altoLogico());   /* in case the monitor changed size */
  if (!s.ajustaGeometria()) return;
  if (entornoOdyssey("ODYSSEYVK_DEBUG_UI"))
    std::printf("[depurar capa] lienzo %dx%d escala %.2f hud %.2f | recorte ox=%.0f oy=%.0f buf=%dx%d | ventana %dx%d\n",
                s.anchoE, s.altoE, s.escala, s.hud.scale(), s.ox, s.oy, s.bufAncho, s.bufAlto,
                s.supAncho, s.supAlto);

  /* the veil goes before the panel's layer: in the same compositor layer, the last one put goes on top */
  if (velo) {
    /* the panel's is remade on top of the veil; its canvas is released first, as a new layer cannot bring one attached
       before its first configuration (a protocol error, measured in a separate KWin) */
    if (s.layer && !s.veloSurf) s.limpiaTarjeta();
    s.ponVelo();
  }
  if (!s.layer) {
    s.layer = zwlr_layer_shell_v1_get_layer_surface(s.shell, s.surf, s.elegido ? s.elegido->obj : nullptr,
                                                    ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "odysseyvk");
    if (!s.layer) {
      d->aviso = "el compositor rechazó la capa superpuesta";
      return;
    }
    zwlr_layer_surface_v1_add_listener(s.layer, &Impl::layerListener, d.get());
    s.capaEn = s.elegido ? s.elegido->obj : nullptr;
  }
  /* Anchored at the top left and placed with margins: that way it can be moved by dragging its title (v0.86). It starts in
     the centre. */
  zwlr_layer_surface_v1_set_anchor(s.layer, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
  s.logAncho = (s.elegido && s.elegido->anchoLog > 0) ? s.elegido->anchoLog : (int)(s.anchoE / std::max(0.25, s.escala));
  s.logAlto = (s.elegido && s.elegido->altoLog > 0) ? s.elegido->altoLog : (int)(s.altoE / std::max(0.25, s.escala));
  /* already set up (its layer is remade on top of the veil when the pin is removed): it stays where it was */
  if (!s.panelMontado) {
    if (inWindow && remembered.w > 0.0f) {   /* (3.1) where it was left on this monitor */
      s.margenIzq = (int)std::lround(remembered.x), s.margenArr = (int)std::lround(remembered.y);
    } else if (s.hud.state().marco && !inWindow) {
      s.margenIzq = s.margenArr = 0;
    } else {
      s.margenIzq = std::max(0, (s.logAncho - s.supAncho) / 2);
      s.margenArr = std::max(0, (s.logAlto - s.supAlto) / 2);
    }
  }
  s.panelMontado = true;
  zwlr_layer_surface_v1_set_margin(s.layer, s.margenArr, 0, 0, s.margenIzq);
  zwlr_layer_surface_v1_set_exclusive_zone(s.layer, -1);
  zwlr_layer_surface_v1_set_size(s.layer, (uint32_t)s.supAncho, (uint32_t)s.supAlto);
  zwlr_layer_surface_v1_set_keyboard_interactivity(s.layer, s.modoTecladoCapa());
#ifdef HAVE_FRACTIONAL_SCALE
  if (s.viewport) wp_viewport_set_destination(s.viewport, s.supAncho, s.supAlto);
#endif
  s.hayConfigure = false;
  s.lienzoPuesto = false;
  wl_surface_commit(s.surf);

  /* the compositor has to confirm the size before the canvas is put on top */
  for (int intento = 0; intento < 100 && !s.hayConfigure && !s.cerrada; ++intento)
    if (s.esperar(50) < 0) break;
  s.tarjetaPuesta = true;
  s.cerrada = false;
  s.pintar();
}


void Overlay::clicPrueba(float x, float y) {
  if (!d || !d->hud.state().panel) return;
  d->ratonX = x * d->hud.scale();
  d->ratonY = y * d->hud.scale();
  d->panelBoton(true);
  d->panelBoton(false);
}

void Overlay::ratonPrueba(int que, float x, float y) {
  if (!d || !d->hud.state().panel) return;
  if (que == -2) {
    d->tabPressed = d->cardPressed = -1;
    d->hud.state().movingTab = d->hud.state().movingCard = -1;
    d->sucio = true;
    return;
  }
  if (que >= 0) {
    d->ratonX = x * d->hud.scale();
    d->ratonY = y * d->hud.scale();
    d->hud.setMouse((float)d->ratonX, (float)d->ratonY);
  }
  if (que == 2) d->panelContext();
  else if (que == 1) d->panelBoton(true);
  else if (que == 0) d->panelMovimiento();
  else d->panelBoton(false);
}

void Overlay::contestaPrueba(const std::string &accion) {
  if (!d || !d->hud.state().ask) return;
  d->accion = accion == "3d" ? "conv" : (accion == "2d" ? "flat" : "close");
}

void Overlay::tomarTeclado(bool si) { modoTeclado(si ? 1 : 0); }

void Overlay::modoTeclado(int modo) {
  if (!d || d->tecladoPedido == modo) return;
  d->tecladoPedido = modo;
  if (modo == 0) d->teclas.clear();
  d->aplicaTeclado();
}

int Overlay::pruebaTeclado(const char *distribucion) {
#ifdef HAVE_XKBCOMMON
  /* (v1.15) without a compositor: the `distribucion` keyboard with the usual rules and some presses, to see which
   combination and which text each one gives (the dead keys, AltGr, ñ) */
  xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  xkb_rule_names nombres{};
  nombres.layout = distribucion;
  xkb_keymap *mapa = ctx ? xkb_keymap_new_from_names(ctx, &nombres, XKB_KEYMAP_COMPILE_NO_FLAGS) : nullptr;
  if (!mapa) {
    std::fprintf(stderr, "no se pudo armar el teclado «%s»\n", distribucion);
    return 1;
  }
  xkb_state *estado = xkb_state_new(mapa);
  const char *loc = std::getenv("LC_ALL");
  if (!loc || !*loc) loc = std::getenv("LC_CTYPE");
  if (!loc || !*loc) loc = std::getenv("LANG");
  xkb_compose_table *tabla = xkb_compose_table_new_from_locale(ctx, loc && *loc ? loc : "C", XKB_COMPOSE_COMPILE_NO_FLAGS);
  xkb_compose_state *compose = tabla ? xkb_compose_state_new(tabla, XKB_COMPOSE_STATE_NO_FLAGS) : nullptr;
  std::printf("teclado «%s», composicion de «%s»: %s\n", distribucion, loc ? loc : "C", compose ? "si" : "no");
  struct Paso {
    const char *que;
    std::vector<uint32_t> mods, teclas;   /* evdev codes */
  };
  const Paso pasos[] = {
      {"a", {}, {KEY_A}},
      {"Mayus+a", {KEY_LEFTSHIFT}, {KEY_A}},
      {"´ y a", {}, {KEY_APOSTROPHE, KEY_A}},
      {"¨ y u", {KEY_LEFTSHIFT}, {KEY_APOSTROPHE}},
      {"(sigue) u", {}, {KEY_U}},
      {"AltGr+2", {KEY_RIGHTALT}, {KEY_2}},
      {"AltGr+4", {KEY_RIGHTALT}, {KEY_4}},
      {"ñ", {}, {KEY_SEMICOLON}},
      {"Mayus+1", {KEY_LEFTSHIFT}, {KEY_1}},
      {"Mayus+7", {KEY_LEFTSHIFT}, {KEY_7}},
      {"tecla de -", {}, {KEY_SLASH}},
      {"Mayus+tecla de -", {KEY_LEFTSHIFT}, {KEY_SLASH}},
      {"` y espacio", {}, {KEY_LEFTBRACE, KEY_SPACE}},
      {"espacio", {}, {KEY_SPACE}},
      {"Ctrl+V", {KEY_LEFTCTRL}, {KEY_V}},
      {"Ctrl+A", {KEY_LEFTCTRL}, {KEY_A}},
      {"Retroceso", {}, {KEY_BACKSPACE}},
      {"Intro", {}, {KEY_ENTER}},
      {"Supr", {}, {KEY_DELETE}},
      {"flecha izquierda", {}, {KEY_LEFT}},
      {"Mayus solo", {}, {KEY_LEFTSHIFT}},
  };
  for (const Paso &p : pasos) {
    for (uint32_t m : p.mods) xkb_state_update_key(estado, m + 8, XKB_KEY_DOWN);
    std::string dice;
    for (uint32_t t : p.teclas) {
      std::string combo, texto;
      const bool hay = leeTeclaXkb(mapa, estado, compose, t + 8, combo, texto);
      dice += hay ? "[" + combo + "|" + texto + "] " : std::string("[nada] ");
    }
    for (uint32_t m : p.mods) xkb_state_update_key(estado, m + 8, XKB_KEY_UP);
    std::printf("  %-18s %s\n", p.que, dice.c_str());
  }
  if (compose) xkb_compose_state_unref(compose);
  if (tabla) xkb_compose_table_unref(tabla);
  xkb_state_unref(estado);
  xkb_keymap_unref(mapa);
  xkb_context_unref(ctx);
  return 0;
#else
  (void)distribucion;
  std::fprintf(stderr, "compilado sin xkbcommon\n");
  return 1;
#endif
}

bool Overlay::tecladoAPedido() const { return d && d->capaVersion >= 4; }

void Overlay::quitarVelo() {
  if (d) d->quitaVelo();
}

/* (v1.18) see overlay.h */
void Overlay::cursorToCentre() {
  if (d) d->warpPending = true;
}
int Overlay::cursorStyle(bool controller) {
  if (controller || cursortheme::desktopControllerActive()) return 2;
  // Check for changes to the configured pointer at most once a second.
  static thread_local int on = 1;
  static thread_local double at = -10.0;
  static thread_local long long mark = -1;
  const double now = Impl::clockNow();
  if (now - at >= 1.0) {
    at = now;
    struct stat sb{};
    const long long m = ::stat(ajuste::rutaServeConf().c_str(), &sb) == 0 ? (long long)sb.st_mtim.tv_sec * 1000000000LL + sb.st_mtim.tv_nsec + sb.st_size : 0;
    if (m != mark) {
      mark = m;
      const auto conf = ajuste::leerServeConf();
      const auto it = conf.find("cursor_3d");
      const std::string v = it == conf.end() ? std::string() : strLower(it->second);
      on = v == "no" || v == "0" ? 0 : v == "mando" ? 2 : 1;
    }
  }
  return on;
}
void Overlay::controllerCursor(bool active) {
  if (!d || d->padCursor == active) return;
  d->padCursor = active;
  if (d->surf && d->hud.state().padWindowFrame.canvas.w > 0) {
    d->padWindowPressed = padframe::Control::None;
    d->poneRegionEntrada();
    wl_surface_commit(d->surf);
    wl_display_flush(d->dpy);
  }
}
void Overlay::cursorColour(const float rgb[3]) {
  if (!d) return;
  d->colourSet = true;
  for (int k = 0; k < 3; k++) d->colour[k] = rgb[k];
}
void Overlay::cursorHidden(bool hidden) {
  if (!d || d->cursorOculto == hidden) return;
  d->cursorOculto = hidden;
  if (d->pointerIn) d->ponCursor(d->serialPuntero);
}
bool Overlay::openDesktopBeam(const std::string &output, int alpha) {
#ifdef HAVE_FRACTIONAL_SCALE
  d->beamAlpha = std::clamp(alpha, 1, 254);
  setPantalla(output);
  if (!open() || !d->viewporter || connector() != output) return false;
  d->ponVelo();
  return d->veloLayer != nullptr;
#else
  (void)output;
  (void)alpha;
  return false;
#endif
}
bool Overlay::ponSoloVelo() {
  if (!available()) return false;
  if (d->veloSurf) return d->veloConfigurado;
  d->veloCrudo = true;
  d->ratones.clear();
  d->ponVelo();
  if (!d->veloConfigurado) d->quitaVelo();
  return d->veloConfigurado;
}
void Overlay::ratonPruebaVelo(const Raton &r) {
  if (d && d->veloCrudo) d->ratones.push_back(r);
}
std::vector<std::pair<std::string, std::pair<int, int>>> Overlay::modes() const {
  std::vector<std::pair<std::string, std::pair<int, int>>> v;
  if (d)
    for (const Impl::Monitor *m : d->monitores)
      if (!m->nombre.empty() && m->modeW > 0 && m->modeH > 0) v.push_back({m->nombre, (m->transformacion & 1) ? std::make_pair(m->modeH, m->modeW) : std::make_pair(m->modeW, m->modeH)});
  return v;
}
bool Overlay::veloPuesto() const { return d && d->veloSurf && d->veloConfigurado; }
bool Overlay::ratonEnVelo() const { return d && d->ratonEnVelo; }
bool Overlay::takeRaton(Raton &r) {
  if (!d || d->ratones.empty()) return false;
  r = d->ratones.front();
  d->ratones.pop_front();
  return true;
}

DesktopDepthPointer Overlay::takeDesktopDepthPointer() {
  return {std::exchange(d->depthPointerPosition, std::nullopt), d->depthPointer.active};
}

bool Overlay::takeTecla(std::string &combo) {
  std::string texto;
  return takeTecla(combo, texto);
}

bool Overlay::takeTecla(std::string &combo, std::string &texto) {
  if (!d || d->teclas.empty()) return false;
  combo = d->teclas.front();
  d->teclas.erase(d->teclas.begin());
  texto.clear();
  if (!d->textos.empty()) {
    texto = d->textos.front();
    d->textos.erase(d->textos.begin());
  }
  return true;
}

void Overlay::hideAsk() {
  if (!d) return;
  d->limpiaTarjeta();
}

bool Overlay::askVisible() const { return d->tarjetaPuesta; }

bool Overlay::conexionCaida() const { return d && d->conexionCaida; }
void Overlay::ponEntradaBarra(const std::string &titulo) { if (d) d->ponBarra(titulo); }
void Overlay::quitaEntradaBarra() { if (d) d->quitaBarra(); }
bool Overlay::entradaCerrada() const { return d && d->barraCerrada; }

bool Overlay::remember() const { return d && d->hud.state().remember; }

void Overlay::setRemember(bool v) {
  if (!d) return;
  d->hud.state().remember = v;
  if (d->tarjetaPuesta) d->pintar();
}

std::string Overlay::takeAction() {
  std::string out = d->accion;
  d->accion.clear();
  return out;
}

bool Overlay::dumpPng(const std::string &ruta, std::string *err) {
  if (!d->tarjetaPuesta || !d->ultimoBloque) {
    if (err) *err = "no hay nada dibujado que volcar";
    return false;
  }
  // A pending resize can have different dimensions from the last committed frame.
  const uint32_t *pinta = reinterpret_cast<const uint32_t *>(d->ultimoBloque->mapa);
  std::vector<uint8_t> rgba((size_t)d->pintAncho * (size_t)d->pintAlto * 4u);
  for (size_t p = 0; p < rgba.size() / 4u; p++) {
    const uint32_t v = pinta[p];
    rgba[p * 4u + 0u] = (uint8_t)((v >> 16) & 0xFF);
    rgba[p * 4u + 1u] = (uint8_t)((v >> 8) & 0xFF);
    rgba[p * 4u + 2u] = (uint8_t)(v & 0xFF);
    rgba[p * 4u + 3u] = (uint8_t)((v >> 24) & 0xFF);
  }
  if (!glPngSave(ruta, d->pintAncho, d->pintAlto, rgba.data())) {
    if (err) *err = "no se pudo escribir " + ruta;
    return false;
  }
  return true;
}

std::vector<std::pair<std::string, std::string>> Overlay::namedOutputs() const {
  std::vector<std::pair<std::string, std::string>> result;
  if (d) for (const auto *m : d->monitores) {
    if (!m->vivo || !m->obj || m->nombre.empty()) continue;
    std::string label = m->modelo;
    if (m->modeW > 0 && m->modeH > 0)
      label += (label.empty() ? "" : "   ·   ") + std::to_string(m->modeW) + " × " + std::to_string(m->modeH);
    result.emplace_back(m->nombre, label);
  }
  return result;
}

std::vector<std::string> Overlay::pantallas() const {
  std::vector<std::string> out;
  if (!d) return out;
  for (const Impl::Monitor *m : d->monitores) {
    if (!m->vivo || !m->obj) continue;
    std::string linea = m->nombre.empty() ? "(sin nombre)" : m->nombre;
    if (!m->modelo.empty()) linea += " (" + m->modelo + ")";
    linea += " ";
    linea += std::to_string(m->anchoFis > 0 ? m->anchoFis : m->ancho);
    linea += "x";
    linea += std::to_string(m->altoFis > 0 ? m->altoFis : m->alto);
    out.push_back(linea);
  }
  return out;
}

/* The compositor sends in the configure the useful area of the screen where it put the layer. If that area is clearly
   LARGER than the window we asked for, the layer is on another screen: it is remade on the requested screen (two attempts
   at most) and the reason is kept. */
bool Overlay::corrigeColocacion() {
  if (!d || !d->layer || !d->tarjetaPuesta || d->intentosColocacion >= 2 || !d->elegido) return false;
  if (d->ofrecidoAncho <= 0 || d->ofrecidoAlto <= 0 || d->ofrecidoAncho > 8192) return false;
  /* An offer LARGER than the requested card is the fingerprint of another screen's useful area. A smaller one is the
     compositor adjusting margins or counting in its own scale: that does not mean the layer is on another monitor. */
  if (d->ofrecidoAncho <= d->supAncho + 8 && d->ofrecidoAlto <= d->supAlto + 8) return false;
  const int intentos = ++d->intentosColocacion;
  char texto[240];
  std::snprintf(texto, sizeof texto,
                "el compositor puso la capa en otra pantalla: ofrecio %dx%d y la tarjeta pide "
                "%dx%d para %s; se intenta de nuevo (%d de 2)",
                d->ofrecidoAncho, d->ofrecidoAlto, d->supAncho, d->supAlto,
                d->elegido->nombre.c_str(), intentos);
  d->aviso = texto;
  err_ = texto;
  d->avisoColocacion = true;
  const std::string titulo = d->titulo, cuerpo = d->cuerpo;
  d->quitaEscuchaLayer();
  showAsk(titulo, cuerpo);
  d->intentosColocacion = intentos;
  return true;
}

bool Overlay::hayAvisoColocacion() {
  if (!d || !d->avisoColocacion) return false;
  d->avisoColocacion = false;
  return true;
}

std::string Overlay::connector() const { return d->elegido ? d->elegido->nombre : std::string(); }

std::string Overlay::outputName() const {
  if (!d->elegido) return "ninguno";
  std::string out = d->elegido->nombre;
  if (!d->elegido->modelo.empty()) out += " (" + d->elegido->modelo + ")";
  out += " " + std::to_string(d->anchoE) + "x" + std::to_string(d->altoE);
  return out;
}

double Overlay::scale() const { return d ? d->escala : 1.0; }

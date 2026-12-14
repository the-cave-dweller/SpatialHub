/* overlay.cpp — (Windows, M8 of docs/PORT-WINDOWS.md) overlay.h on Win32: the hub's card, the controller's wheel and the settings
   panel above everything, without taking the focus.

   Linux puts them in a wlr-layer-shell surface (src/linux/overlay.cpp). Here each is a layered, topmost, non-activating popup
   window (WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE), painted on the CPU by the same Hud as on Linux (vkui.h: begin, then
   pintarCpu into a premultiplied BGRA bitmap) and handed to the compositor with UpdateLayeredWindowIndirect, only the part that
   changed (Hud::zonaCambiada). Pixels the Hud leaves transparent let the mouse through to the window behind, as Linux's input
   region does. The veil under the panel (`velo`) is a second layered window over the whole monitor at an opacity of 1/255:
   invisible, but it takes the clicks, which come out as kClicFuera, and keeps them from the game.

   What it shares with Linux: the geometry (the panel's box cut from a canvas the size of the monitor, its window's place in logical
   points kept per monitor by panel_window.h), and the pointer's handling of the panel (panelMovimiento and panelBoton below follow
   linux/overlay.cpp's step for step: tabs, tiles and cards dragged, sliders, the list's bar, the letters, the window moved and
   resized). Keys come out written as Linux writes them («Ctrl+Shift+K», «Escape», «Return»), with what they type.

   Not here yet: the covers at rest and the controller's carousel (attract.h's layer: restShow and carouselShow answer false, so the
   panel stays as it is), the desktop's depth beam, the pad window frame, the compositor's blur and appearance (the panel animates
   by repainting, its older way). DPI: the program is per-monitor aware (spatialhub.manifest), so the monitor's pixels are the
   canvas's and its scale is its DPI over 96. */
#include "overlay.h"

#include "depth_preview.h"
#include "glutil.h"
#include "pantallas.h"
#include "panel_window.h"
#include "pinned_tabs.h"
#include "util.h"
#include "windows/displays.h"

#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <thread>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

namespace {

double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

std::wstring widen(const std::string &s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)(n > 0 ? n : 0), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
std::string narrowOf(const wchar_t *w, int n) {
  if (!w || n <= 0) return {};
  const int k = WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr);
  std::string s((size_t)(k > 0 ? k : 0), '\0');
  if (k > 0) WideCharToMultiByte(CP_UTF8, 0, w, n, s.data(), k, nullptr, nullptr);
  return s;
}
std::string lower(std::string s) {
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

/* a virtual key as Linux's overlay names it (xkb's names, linux/overlay.cpp: leeTeclaXkb); empty for a modifier alone */
std::string keyName(UINT vk) {
  if (vk >= 'A' && vk <= 'Z') return std::string(1, (char)vk);
  if (vk >= '0' && vk <= '9') return std::string(1, (char)vk);
  if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
  if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return std::string(1, (char)('0' + vk - VK_NUMPAD0));
  switch (vk) {
    case VK_LEFT: return "Left";
    case VK_RIGHT: return "Right";
    case VK_UP: return "Up";
    case VK_DOWN: return "Down";
    case VK_PRIOR: return "PgUp";
    case VK_NEXT: return "PgDown";
    case VK_HOME: return "Home";
    case VK_END: return "End";
    case VK_INSERT: return "Insert";
    case VK_DELETE: return "Delete";
    case VK_SPACE: return "Space";
    case VK_ADD: case VK_OEM_PLUS: return "Plus";
    case VK_PAUSE: return "Pause";
    case VK_SNAPSHOT: return "Print";
    case VK_SCROLL: return "ScrollLock";
    case VK_APPS: return "Menu";
    case VK_BACK: return "Backspace";
    case VK_RETURN: return "Return";
    case VK_TAB: return "Tab";
    case VK_ESCAPE: return "Escape";
    case VK_OEM_MINUS: case VK_SUBTRACT: return "-";
    case VK_OEM_COMMA: return ",";
    case VK_OEM_PERIOD: case VK_DECIMAL: return ".";
    default: break;
  }
  /* the rest by what the key writes without modifiers (its base level, as xkb's level 0) */
  const UINT ch = MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0x7fff;
  if (ch >= 0x21 && ch <= 0x7e) return std::string(1, (char)ch);
  return {};
}

const wchar_t kClass[] = L"SpatialHubOverlay";
const wchar_t kVeilClass[] = L"SpatialHubOverlayVeil";

}  // namespace

/* (3.0.48) SPATIALHUB_PAINT_TRACE=FILE: the panel's pace, as on Linux (each repaint and what it covered) */
static FILE *paintTraceFile() {
  static FILE *f = [] {
    const char *path = std::getenv("SPATIALHUB_PAINT_TRACE");
    return path && *path ? std::fopen(path, "a") : nullptr;
  }();
  return f;
}
void paintTrace(const char *fmt, ...) {
  FILE *f = paintTraceFile();
  if (!f) return;
  va_list a;
  va_start(a, fmt);
  std::fprintf(f, "%.4f ", clockNow());
  std::vfprintf(f, fmt, a);
  std::fputc('\n', f);
  std::fflush(f);
  va_end(a);
}

struct Overlay::Impl {
  Hud hud;
  HWND wnd = nullptr, veil = nullptr;
  std::vector<windisplays::Display> monitors;
  int chosen = -1;
  std::string hint;
  bool recognised = false;
  int anchoE = 0, altoE = 0, monX = 0, monY = 0;
  double escala = 1.0;
  int logAncho = 0, logAlto = 0;
  /* the canvas: the part of the monitor-sized Hud drawing the window shows, and where the window is on the monitor */
  int bufAncho = 0, bufAlto = 0;
  float ox = 0.0f, oy = 0.0f;
  int margenIzq = 0, margenArr = 0;   /* the panel's window, logical points from the monitor's corner */
  bool panelMontado = false;
  int panelMode = -1;
  HDC memdc = nullptr;
  HBITMAP dib = nullptr, oldBitmap = nullptr;
  uint32_t *bits = nullptr;
  int dibW = 0, dibH = 0;
  std::vector<float> acum;
  bool tarjetaPuesta = false, sucio = false, lienzoPuesto = false, shownWindow = false;
  float pintOx = -1.0f, pintOy = -1.0f;
  int pintW = 0, pintH = 0;
  /* input */
  double ratonX = 0, ratonY = 0, supX = 0, supY = 0;
  bool ratonDentro = false, tracking = false;
  bool velo = false, veloCrudo = false, ratonEnVelo = false;
  double veloX = 0, veloY = 0;
  std::vector<Overlay::Golpe> golpes;
  std::vector<Overlay::Raton> ratones;
  std::vector<std::string> teclas, textos;
  bool lastKeyOpen = false;   /* the last key pushed may still get the text its WM_CHAR brings */
  std::string accion, titulo, cuerpo, aviso;
  int teclado = 0;
  double touched = 0.0;
  bool centreCursor = false;
  bool barra = false, barraCerrada = false;
  std::string barraTitulo;
  /* the panel's pointer, as linux/overlay.cpp keeps it */
  bool moviendo = false, redimensionando = false, esperaMov = false;
  double tMov = 0.0;
  int resizeEdges = 0;
  panelwindow::Box resizeFrom{};
  double resizeFromX = 0, resizeFromY = 0;
  double agarreX = 0, agarreY = 0;
  float agarreAncho = 0, agarreAlto = 0;
  bool draggingLetters = false, arrastrandoScroll = false;
  float scrollAgarre = 0.0f;
  int tilePressed = -1, cardPressed = -1, tabPressed = -1;
  bool rowPressed = false;
  double tileX = 0, tabX = 0, pressX = 0, pressY = 0;
  bool edgeMoved = false;
  double edgeX = 0, edgeClick = -1.0;
  long firmaVista = -1;
  int golpeVisto = -1;

  ~Impl() {
    if (veil) DestroyWindow(veil);
    if (wnd) DestroyWindow(wnd);
    freeDib();
  }

  float altoLogico() const { return (float)altoE / (float)(escala > 0.25 ? escala : 1.0); }
  double hudToLogical() const { return (double)hud.scale() / std::max(0.25, escala); }

  /* ---------- the monitor ---------- */
  void eligeMonitor() {
    monitors = windisplays::list();
    chosen = -1;
    recognised = false;
    const std::string want = lower(hint.empty() ? (std::getenv("ODYSSEYVK_PANTALLA") ? std::getenv("ODYSSEYVK_PANTALLA") : "") : hint);
    for (size_t i = 0; i < monitors.size() && chosen < 0 && !want.empty(); i++)
      if (lower(monitors[i].connector) == want || lower(monitors[i].name).find(want) != std::string::npos) chosen = (int)i, recognised = true;
    for (size_t i = 0; i < monitors.size() && chosen < 0; i++) {   /* as on Linux: the Odyssey by its name */
      const std::string n = lower(monitors[i].name);
      if (n.find("odyssey") != std::string::npos || n.find("syncmaster") != std::string::npos || n.find("g90") != std::string::npos)
        chosen = (int)i, recognised = true;
    }
    if (chosen < 0 && !monitors.empty()) chosen = 0;   /* the primary */
    if (chosen >= 0) {
      const windisplays::Display &m = monitors[(size_t)chosen];
      monX = m.x, monY = m.y, anchoE = m.w, altoE = m.h;
      escala = std::max(1.0, (double)m.dpi / 96.0);
    } else {
      monX = monY = 0, anchoE = GetSystemMetrics(SM_CXSCREEN), altoE = GetSystemMetrics(SM_CYSCREEN), escala = 1.0;
    }
    logAncho = (int)std::lround(anchoE / escala), logAlto = (int)std::lround(altoE / escala);
  }
  std::string connectorNow() const { return chosen >= 0 ? monitors[(size_t)chosen].connector : std::string(); }
  std::string windowKey() const {
    const std::string connector = connectorNow();
    std::string key = pantallas::keyOf(connector);
    return key.empty() ? (connector.empty() ? std::string("default") : connector) : key;
  }
  panelwindow::Box windowNow() const {
    const double k = hudToLogical();
    return {(float)margenIzq, (float)margenArr, (float)(hud.panelAnchoVisto() * k), (float)(hud.panelAltoVisto() * k)};
  }
  void guardaVentana() {
    if (logAncho <= 0 || logAlto <= 0 || !hud.state().windowLayout()) return;
    setPanelWindowKept(windowKey(), panelwindow::keep(windowNow(), (float)logAncho, (float)logAlto));
  }
  panelwindow::Box leeVentana() {
    panelwindow::Kept k;
    const float lw = (float)std::max(1, logAncho), lh = (float)std::max(1, logAlto);
    const panelwindow::Box b = panelWindowKept(windowKey(), &k) ? panelwindow::from(k, lw, lh) : panelwindow::first(lw, lh);
    const double k2 = hudToLogical();
    hud.state().panelAncho = (float)(b.w / k2), hud.state().panelAlto = (float)(b.h / k2);
    return b;
  }

  /* ---------- the windows ---------- */
  static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)l)->lpCreateParams);
    Impl *s = (Impl *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (s) {
      LRESULT r = 0;
      if (s->message(h, m, w, l, r)) return r;
    }
    return DefWindowProcW(h, m, w, l);
  }
  static bool registerClasses() {
    static const bool done = [] {
      WNDCLASSEXW c{};
      c.cbSize = sizeof c;
      c.lpfnWndProc = proc;
      c.hInstance = GetModuleHandleW(nullptr);
      c.hCursor = LoadCursor(nullptr, IDC_ARROW);
      c.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
      c.lpszClassName = kClass;
      bool ok = RegisterClassExW(&c) != 0;
      c.lpszClassName = kVeilClass;
      c.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
      ok = RegisterClassExW(&c) != 0 && ok;
      return ok;
    }();
    return done;
  }
  bool makeWindows(std::string *err) {
    if (!registerClasses()) {
      if (err) *err = "could not register the overlay's window class";
      return false;
    }
    const DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    wnd = CreateWindowExW(ex, kClass, L"SpatialHub", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), this);
    veil = CreateWindowExW(ex, kVeilClass, L"SpatialHub", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), this);
    if (!wnd || !veil) {
      if (err) *err = "CreateWindowEx failed (" + std::to_string(GetLastError()) + ")";
      return false;
    }
    SetLayeredWindowAttributes(veil, 0, 1, LWA_ALPHA);   /* invisible, but the mouse lands on it */
    return true;
  }
  void freeDib() {
    if (memdc) {
      if (oldBitmap) SelectObject(memdc, oldBitmap);
      DeleteDC(memdc);
    }
    if (dib) DeleteObject(dib);
    memdc = nullptr, dib = nullptr, oldBitmap = nullptr, bits = nullptr, dibW = dibH = 0;
  }
  bool ensureDib(int w, int h) {
    if (dib && w == dibW && h == dibH) return true;
    freeDib();
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w, bi.bmiHeader.biHeight = -h;   /* top-down */
    bi.bmiHeader.biPlanes = 1, bi.bmiHeader.biBitCount = 32, bi.bmiHeader.biCompression = BI_RGB;
    void *p = nullptr;
    HDC screen = GetDC(nullptr);
    dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &p, nullptr, 0);
    memdc = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);
    if (!dib || !memdc || !p) {
      freeDib();
      return false;
    }
    oldBitmap = (HBITMAP)SelectObject(memdc, dib);
    bits = (uint32_t *)p, dibW = w, dibH = h;
    std::memset(bits, 0, (size_t)w * (size_t)h * 4u);
    lienzoPuesto = false;
    return true;
  }
  /* where the window goes on the desktop, in physical pixels */
  void windowPlace(int *x, int *y) const {
    const bool panel = hud.state().panel;
    const bool fullPanel = panel && hud.state().marco && !hud.state().windowLayout();
    if (panel && !fullPanel) {
      *x = monX + (int)std::lround(margenIzq * escala), *y = monY + (int)std::lround(margenArr * escala);
    } else {
      *x = monX + (int)std::lround(ox), *y = monY + (int)std::lround(oy);
    }
  }

  /* the canvas's box in the Hud's drawing, as linux/overlay.cpp's ajustaGeometria */
  bool ajustaGeometria() {
    float ax = 0, ay = 0, aw = 0, ah = 0;
    const bool fullPanel = hud.state().panel && hud.state().marco && !hud.state().windowLayout();
    if (fullPanel || hud.state().desktopDepthView || hud.state().padLauncher.visible) {
      aw = (float)anchoE, ah = (float)altoE;
    } else if (!hud.flotanteBounds(&ax, &ay, &aw, &ah)) {
      return false;
    }
    const float slack = 4.0f * (float)std::max(1.0, escala);
    ax -= slack, ay -= slack, aw += 2.0f * slack, ah += 2.0f * slack;
    if (ax < 0.0f) aw += ax, ax = 0.0f;
    if (ay < 0.0f) ah += ay, ay = 0.0f;
    aw = std::min(aw, (float)anchoE - ax);
    ah = std::min(ah, (float)altoE - ay);
    const bool esPanel = hud.state().panel;
    const bool sideGuide = hud.state().padDeskHints || hud.state().padGameGuide != pad::GameGuideView::Hidden;
    const int w = (int)std::lround(esPanel ? aw : (float)anchoE - ax);
    const int h = (int)std::lround(esPanel || sideGuide ? ah : (float)altoE - ay);
    if (w < 16 || h < 16) return false;
    bufAncho = w, bufAlto = h;
    ox = ax;
    oy = sideGuide ? (float)(altoE - h) * 0.5f : ay;
    const int mode = !esPanel ? -1 : fullPanel ? 1 : 0;
    if (mode >= 0 && panelMode >= 0 && mode != panelMode) {
      hud.state().resizingWidth = false;
      edgeMoved = redimensionando = moviendo = false;
      edgeClick = -1.0;
      resizeEdges = 0;
      panelMode = mode;
      if (mode == 0) {
        const panelwindow::Box b = leeVentana();
        hud.begin(anchoE, altoE, altoLogico());
        ajustaGeometria();
        margenIzq = (int)std::lround(b.x), margenArr = (int)std::lround(b.y);
      } else {
        margenIzq = margenArr = 0;
      }
    }
    if (mode >= 0) panelMode = mode;
    return true;
  }

  /* ---------- painting ---------- */
  void pintar() {
    if (!wnd || !tarjetaPuesta) {
      sucio = true;
      return;
    }
    hud.begin(anchoE, altoE, altoLogico());
    if (hud.state().panel && panelMode >= 0 && (hud.state().marco && !hud.state().windowLayout() ? 1 : 0) != panelMode) {
      std::printf("[capa] panel %s: canvas laid out again\n", hud.state().windowLayout() ? "to its window" : "to the full card");
      ajustaGeometria();
    }
    sucio = false;
    if (!ensureDib(bufAncho, bufAlto)) {
      aviso = "could not make the canvas's bitmap";
      return;
    }
    float zx = 0, zy = 0, zw = 0, zh = 0;
    const bool changed = hud.zonaCambiada(&zx, &zy, &zw, &zh);
    const bool same = lienzoPuesto && ox == pintOx && oy == pintOy && bufAncho == pintW && bufAlto == pintH;
    int t[4] = {0, 0, bufAncho, bufAlto};
    if (same) {
      if (!changed) {
        placeWindow(nullptr, true);
        return;
      }
      t[0] = std::max(0, (int)std::floor(zx - ox) - 1), t[1] = std::max(0, (int)std::floor(zy - oy) - 1);
      t[2] = std::min(bufAncho, (int)std::ceil(zx + zw - ox) + 1), t[3] = std::min(bufAlto, (int)std::ceil(zy + zh - oy) + 1);
      if (t[2] <= t[0] || t[3] <= t[1]) {
        placeWindow(nullptr, true);
        return;
      }
    }
    const int tw = t[2] - t[0], th = t[3] - t[1];
    hud.pintarCpu(ox + (float)t[0], oy + (float)t[1], tw, th, acum);
    const uint8_t floor = velo && !hud.state().panel ? 1 : 0;
    for (int y = 0; y < th; y++) {
      uint32_t *row = bits + (size_t)(t[1] + y) * (size_t)bufAncho + (size_t)t[0];
      const float *f = acum.data() + (size_t)y * (size_t)tw * 4u;
      for (int x = 0; x < tw; x++, f += 4) {
        auto c8 = [](float v) -> uint32_t { return v <= 0.0f ? 0u : v >= 1.0f ? 255u : (uint32_t)(v * 255.0f + 0.5f); };
        const uint32_t a = c8(f[3]);
        uint32_t r = std::min(c8(f[0]), a), g = std::min(c8(f[1]), a), b = std::min(c8(f[2]), a);
        row[x] = (std::max<uint32_t>(a, floor) << 24) | (r << 16) | (g << 8) | b;
      }
    }
    pintOx = ox, pintOy = oy, pintW = bufAncho, pintH = bufAlto;
    RECT dirty{t[0], t[1], t[2], t[3]};
    placeWindow(lienzoPuesto ? &dirty : nullptr);
    lienzoPuesto = true;
    paintTrace("paint %dx%d of %dx%d", tw, th, bufAncho, bufAlto);
  }
  int placedX = INT_MIN, placedY = INT_MIN;
  void placeWindow(const RECT *dirty, bool moveOnly = false) {
    int x = 0, y = 0;
    windowPlace(&x, &y);
    if (moveOnly) {
      if (x == placedX && y == placedY) return;
      SetWindowPos(wnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      placedX = x, placedY = y;
      return;
    }
    placedX = x, placedY = y;
    POINT dst{x, y}, src{0, 0};
    SIZE size{bufAncho, bufAlto};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UPDATELAYEREDWINDOWINFO u{};
    u.cbSize = sizeof u;
    u.pptDst = &dst, u.psize = &size, u.hdcSrc = memdc, u.pptSrc = &src, u.pblend = &blend, u.dwFlags = ULW_ALPHA, u.prcDirty = dirty;
    if (!UpdateLayeredWindowIndirect(wnd, &u) && dirty) {   /* a dirty box is only valid with the same size: the whole then */
      u.prcDirty = nullptr;
      UpdateLayeredWindowIndirect(wnd, &u);
    }
    if (!shownWindow) {
      ShowWindow(wnd, SW_SHOWNOACTIVATE);
      SetWindowPos(wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
      shownWindow = true;
    }
  }
  void hideAll() {
    if (wnd) ShowWindow(wnd, SW_HIDE);
    if (veil) ShowWindow(veil, SW_HIDE);
    shownWindow = false, tarjetaPuesta = false, lienzoPuesto = false, velo = false, ratonEnVelo = false;
  }
  void showVeil() {
    if (!veil) return;
    SetWindowPos(veil, HWND_TOPMOST, monX, monY, anchoE, altoE, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (wnd && shownWindow) SetWindowPos(wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);   /* the panel above it */
    velo = true;
  }
  void quitaVelo() {
    if (veil) ShowWindow(veil, SW_HIDE);
    velo = false, veloCrudo = false, ratonEnVelo = false;
  }

  /* ---------- the keyboard ---------- */
  void applyKeyboard() {
    if (!wnd) return;
    LONG_PTR ex = GetWindowLongPtrW(wnd, GWL_EXSTYLE);
    const LONG_PTR want = teclado == 0 ? (ex | WS_EX_NOACTIVATE) : (ex & ~(LONG_PTR)WS_EX_NOACTIVATE);
    if (want != ex) SetWindowLongPtrW(wnd, GWL_EXSTYLE, want);
    if (teclado == 1 && shownWindow) {
      SetForegroundWindow(wnd);
      SetFocus(wnd);
    }
  }
  void pushKey(const std::string &combo, const std::string &text) {
    teclas.push_back(combo), textos.push_back(text);
  }

  /* ---------- the panel's pointer (linux/overlay.cpp's, step for step) ---------- */
  void panelMovimiento() {
    if (redimensionando && resizeEdges != panelwindow::None) {
      const double now = clockNow();
      if (esperaMov && now - tMov < 0.016) return;
      const float dx = (float)(margenIzq + supX - resizeFromX), dy = (float)(margenArr + supY - resizeFromY);
      const panelwindow::Box b = panelwindow::resized(resizeFrom, resizeEdges, dx, dy, (float)logAncho, (float)logAlto);
      const double k = hudToLogical();
      const float w = (float)(b.w / k), h = (float)(b.h / k);
      if (std::fabs(w - hud.state().panelAncho) < 1.0f && std::fabs(h - hud.state().panelAlto) < 1.0f && (int)std::lround(b.x) == margenIzq &&
          (int)std::lround(b.y) == margenArr)
        return;
      hud.state().panelAncho = w, hud.state().panelAlto = h;
      esperaMov = true, tMov = now;
      hud.begin(anchoE, altoE, altoLogico());
      if (ajustaGeometria()) {
        /* the surface moves with its left or top edge: the pointer, measured against it, keeps its screen place */
        supX += margenIzq - std::lround(b.x), supY += margenArr - std::lround(b.y);
        margenIzq = (int)std::lround(b.x), margenArr = (int)std::lround(b.y);
        lienzoPuesto = false;
        pintar();
      }
      return;
    }
    if (redimensionando) {
      const double now = clockNow();
      if (esperaMov && now - tMov < 0.016) return;
      const double k = escala / std::max(0.25, (double)hud.scale());
      const float w = agarreAncho + (float)((supX - agarreX) * k), h = agarreAlto + (float)((supY - agarreY) * k);
      if (std::fabs(w - hud.state().panelAncho) < 2.0f && std::fabs(h - hud.state().panelAlto) < 2.0f) return;
      hud.state().panelAncho = w, hud.state().panelAlto = h;
      esperaMov = true, tMov = now;
      hud.begin(anchoE, altoE, altoLogico());
      if (ajustaGeometria()) {
        lienzoPuesto = false;
        pintar();
      }
      return;
    }
    if (moviendo) {
      /* Windows moves the window at once: what the pointer moved from the grab is what the window moves (and the pointer, measured
         inside the window, is back where it was grabbed) */
      if (std::lround(supX - agarreX) == 0 && std::lround(supY - agarreY) == 0) return;
      panelwindow::Box b = windowNow();
      b.x += (float)std::lround(supX - agarreX), b.y += (float)std::lround(supY - agarreY);
      b = panelwindow::placed(b, (float)logAncho, (float)logAlto);
      supX -= b.x - margenIzq, supY -= b.y - margenArr;
      margenIzq = (int)std::lround(b.x), margenArr = (int)std::lround(b.y);
      placeWindow(nullptr, true);
      return;
    }
    if (draggingLetters) {
      hud.toLetter((float)ratonY);
      sucio = true;
      return;
    }
    if (hud.state().resizingWidth) {
      edgeMoved = edgeMoved || std::fabs(ratonX - edgeX) > 3.0 * hud.scale();
      if (edgeMoved) hud.dragEdge((float)ratonX);
      sucio = true;
      return;
    }
    if (tilePressed >= 0) {
      if (hud.state().movingTile < 0 && std::fabs(ratonX - tileX) > 7.0 * hud.scale()) hud.grabTile(tilePressed, (float)tileX);
      if (hud.state().movingTile >= 0) sucio = true;
      return;
    }
    if (cardPressed >= 0) {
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
      if (hud.state().movingTab < 0 && std::hypot(ratonX - tabX, ratonY - pressY) > 9.0 * hud.scale()) hud.grabTab(tabPressed, (float)tabX, (float)pressY);
      if (hud.state().movingTab >= 0) {
        sucio = true;
        return;
      }
    }
    if (hud.state().moviendoFila >= 0) {
      sucio = true;
      return;
    }
    if (hud.state().arrastrandoRaya) {
      hud.arrastraRaya((float)ratonX);
      sucio = true;
      return;
    }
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
    if (firma != firmaVista) firmaVista = firma, sucio = true;
    if (hud.ratonVivo((float)ratonX, (float)ratonY)) sucio = true;
    if (hud.stripSide()) sucio = true;
  }
  void panelBoton(bool apretado) {
    int &arrastrando = hud.state().arrastrando;
    if (!apretado) {
      if (moviendo || redimensionando) {
        guardaVentana();
        std::printf("[capa] panel window at %d,%d (screen %dx%d)\n", margenIzq, margenArr, logAncho, logAlto);
        std::fflush(stdout);
      }
      moviendo = redimensionando = false, resizeEdges = 0;
      if (hud.state().arrastrandoRaya) {
        hud.state().arrastrandoRaya = false;
        golpes.push_back({(int)Hud::HitPanelRaya, -1, 0, 0.0f, true});
        sucio = true;
      }
      draggingLetters = false;
      if (hud.state().resizingWidth) {
        const bool still = !edgeMoved;
        hud.state().resizingWidth = false;
        if (still && clockNow() - edgeClick < 0.45) hud.state().contentW = 0.0f, edgeClick = -1.0;
        else edgeClick = still ? clockNow() : -1.0;
        golpes.push_back({(int)Hud::HitPanelWidth, -1, 0, 0.0f, true});
        sucio = true;
      }
      if (hud.state().movingTab >= 0 || hud.state().movingCard >= 0 || hud.state().movingRow) hud.begin(anchoE, altoE, altoLogico());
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
          else if (drop == pinnedtabs::Drop::TabToTop || drop == pinnedtabs::Drop::TabToBottom || drop == pinnedtabs::Drop::TabToSide)
            golpes.push_back({(int)Hud::HitPanelTabBand, i, hud.dropBefore(), (float)hud.dropBand(), true});
          else if (drop == pinnedtabs::Drop::Unpin || drop == pinnedtabs::Drop::KeepSettings)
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
          golpes.push_back({(int)Hud::HitPanelItem, item, 0, 0.0f, true});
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
        if (hud.state().movingTile == k) {
          golpes.push_back({(int)Hud::HitPanelTileMoved, k, hud.tileSlot(), 0.0f, true});
        } else {
          int item = -1, sub = 0;
          float fr = 0.0f;
          if (hud.hitDetalle((float)ratonX, (float)ratonY, &item, &sub, &fr) == Hud::HitPanelTesela && sub == k) golpes.push_back({(int)Hud::HitPanelTesela, -1, k, 0.0f, true});
        }
        sucio = true;
      }
      if (arrastrandoScroll) arrastrandoScroll = false, sucio = true;
      if (int &mf = hud.state().moviendoFila; mf >= 0) {
        const int k = hud.destinoFila();
        if (k >= 0 && (size_t)mf < hud.state().items.size()) golpes.push_back({(int)Hud::HitPanelItem, mf, 200 + k, 0.0f, true});
        mf = -1;
        sucio = true;
      }
      if (arrastrando >= 0 && (size_t)arrastrando < hud.state().items.size()) {
        golpes.push_back({(int)Hud::HitPanelItem, arrastrando, 0, hud.state().items[(size_t)arrastrando].frac, true});
        sucio = true;
      }
      arrastrando = -1;
      return;
    }
    int item = -1, sub = 0;
    float fr = 0.0f;
    const Hud::Hit h = hud.hitDetalle((float)ratonX, (float)ratonY, &item, &sub, &fr);
    if (h == Hud::HitPanelRaya) {
      hud.state().arrastrandoRaya = true;
      hud.arrastraRaya((float)ratonX);
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelWidth) {
      edgeX = ratonX, edgeMoved = false;
      hud.grabEdge(sub, (float)ratonX);
      sucio = true;
      return;
    }
    tabPressed = h == Hud::HitPanelPestana || h == Hud::HitPanel ? hud.tabAt((float)ratonX, (float)ratonY) : -1;
    if (hud.state().menuIdioma || hud.state().desplegado >= 0 || hud.state().teselaMenu >= 0) tabPressed = -1;
    tabX = ratonX, pressX = ratonX, pressY = ratonY;
    if (tabPressed >= 0) return;
    if (h == Hud::HitPanelResize && sub != 0 && hud.state().windowLayout()) {
      redimensionando = true;
      resizeEdges = sub;
      resizeFrom = windowNow();
      resizeFromX = margenIzq + supX, resizeFromY = margenArr + supY;
      return;
    }
    if (h == Hud::HitPanel && hud.onTabRow((float)ratonX, (float)ratonY) && !hud.state().menuIdioma) {
      rowPressed = true;
      return;
    }
    if (h == Hud::HitPanelItem && sub == 0 && item >= 0 && (size_t)item < hud.state().items.size() && hud.state().items[(size_t)item].tipo == Hud::ItemPanel::Mosaico &&
        !hud.state().items[(size_t)item].pinKey.empty() && hud.state().items[(size_t)item].pin != 2) {
      cardPressed = item;
      return;
    }
    if (h == Hud::HitPanelTesela && sub < 1000) {
      tilePressed = sub, tileX = ratonX;
      return;
    }
    if (h == Hud::HitPanelEdge || h == Hud::HitPanelBack || h == Hud::HitPanelPage || h == Hud::HitPanelDebugView) {
      golpes.push_back({(int)h, -1, sub, 0.0f, true});
      sucio = true;
      return;
    }
    if (h == Hud::HitSettingsFaded) {
      hud.settingsFocus(sub);
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelLetters) {
      draggingLetters = true;
      hud.toLetter((float)ratonY, (float)ratonX);
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelScroll) {
      arrastrandoScroll = true;
      scrollAgarre = hud.agarreScroll((float)ratonY);
      hud.arrastraScroll((float)ratonY, scrollAgarre);
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelItem && sub == 0 && item >= 0 && (size_t)item < hud.state().items.size() &&
        hud.state().items[(size_t)item].tipo == Hud::ItemPanel::Deslizador) {
      arrastrando = item;
      hud.state().items[(size_t)item].frac = fr;
      golpes.push_back({(int)h, item, 0, fr, false});
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelItem && sub == 2 && item >= 0 && (size_t)item < hud.state().items.size() && hud.state().items[(size_t)item].arrastrable) {
      hud.state().moviendoFila = item;
      sucio = true;
      return;
    }
    if (h == Hud::HitPanelTitulo) {
      moviendo = true;
      agarreX = supX, agarreY = supY;
      return;
    }
    if (h == Hud::HitPanelRedimensionar) {
      redimensionando = true;
      agarreX = supX, agarreY = supY;
      agarreAncho = hud.panelAnchoVisto(), agarreAlto = hud.panelAltoVisto();
      return;
    }
    if (h == Hud::HitPanelCerrar || h == Hud::HitPanelPestana || h == Hud::HitPanelItem || h == Hud::HitPanelIdioma ||
        h == Hud::HitPanelIdiomaOpcion || h == Hud::HitPanelActualizar || h == Hud::HitPanelFijar || h == Hud::HitPanelPinPestana ||
        h == Hud::HitPanelError || h == Hud::HitPanelPantalla || h == Hud::HitPanelFull3d || h == Hud::HitPanelPuerto3D ||
        h == Hud::HitPanelModoRed || h == Hud::HitPanelTesela || h == Hud::HitPanel2D || h == Hud::HitPanelShaderHub ||
        h == Hud::HitPanelUnpin || h == Hud::HitPanelWindowMode || (h == Hud::HitPanelEspera && sub < 2) || h == Hud::HitPanelCopiar ||
        h == Hud::HitPanelVolver || h == Hud::HitMakoInstall || h == Hud::HitMakoSkip || h == Hud::HitPickerRow ||
        h == Hud::HitPickerMain || h == Hud::HitPickerSkip || h == Hud::HitFull3dHint ||
        (hud.state().menuIdioma && (h == Hud::HitPanel || h == Hud::HitPanelTitulo)) ||
        ((hud.state().desplegado >= 0 || hud.state().teselaMenu >= 0) && h == Hud::HitPanel))
      golpes.push_back({(int)h, item, sub, fr, true});
  }

  /* ---------- messages ---------- */
  bool message(HWND h, UINT m, WPARAM w, LPARAM l, LRESULT &r) {
    const bool onVeil = h == veil;
    switch (m) {
      case WM_MOUSEACTIVATE:
        r = teclado == 0 ? MA_NOACTIVATE : MA_ACTIVATE;
        return true;
      case WM_SETCURSOR: {
        if (LOWORD(l) != HTCLIENT || onVeil) return false;
        const int edges = resizeEdges;
        const panelwindow::Arrow a = panelwindow::arrowFor(edges);
        const LPCTSTR c = a == panelwindow::ArrowWE ? IDC_SIZEWE : a == panelwindow::ArrowNS ? IDC_SIZENS : a == panelwindow::ArrowNWSE ? IDC_SIZENWSE
                           : a == panelwindow::ArrowNESW ? IDC_SIZENESW : arrastrandoScroll ? IDC_SIZENS : IDC_ARROW;
        SetCursor(LoadCursor(nullptr, c));
        r = TRUE;
        return true;
      }
      case WM_MOUSEMOVE: {
        touched = clockNow();
        const double x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        if (!tracking) {
          TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
          TrackMouseEvent(&t);
          tracking = true;
          if (onVeil && veloCrudo) ratones.push_back({2, 0, x / escala, y / escala});
          if (centreCursor && !onVeil) {
            centreCursor = false;
            SetCursorPos(monX + anchoE / 2, monY + altoE / 2);
          }
        }
        if (onVeil) {
          ratonEnVelo = true;
          if (veloCrudo) {
            veloX = x / escala, veloY = y / escala;
            if (!ratones.empty() && ratones.back().que == 0) ratones.back() = {0, 0, veloX, veloY};
            else ratones.push_back({0, 0, veloX, veloY});
          } else if (tarjetaPuesta && logAncho > 0 && hud.followColumnPointer((float)(x / escala) / (float)logAncho)) {
            firmaVista = -1;
            sucio = true;
          }
          return true;
        }
        ratonEnVelo = false, ratonDentro = true;
        if (!tarjetaPuesta) return true;
        ratonX = ox + x, ratonY = oy + y;
        supX = x / escala, supY = y / escala;
        hud.setMouse((float)ratonX, (float)ratonY);
        if (hud.state().panel) {
          int hItem = -1, hSub = 0;
          float hFr = 0.0f;
          const Hud::Hit hit = hud.hitDetalle((float)ratonX, (float)ratonY, &hItem, &hSub, &hFr);
          if (!redimensionando) resizeEdges = hit == Hud::HitPanelResize ? hSub : 0;
          panelMovimiento();
          return true;
        }
        const Hud::Hit hit = hud.hit((float)ratonX, (float)ratonY);
        if ((int)hit != golpeVisto) golpeVisto = (int)hit, sucio = true;
        return true;
      }
      case WM_MOUSELEAVE:
        tracking = false;
        if (onVeil) {
          if (veloCrudo) ratones.push_back({-2, 0, veloX, veloY});
          ratonEnVelo = false;
        } else {
          ratonDentro = false;
          hud.setMouse(-1000.0f, -1000.0f);
          firmaVista = -1;
          sucio = true;
        }
        return true;
      case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_MBUTTONDOWN: case WM_MBUTTONUP: {
        touched = clockNow();
        const bool down = m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN || m == WM_MBUTTONDOWN;
        const int button = m == WM_LBUTTONDOWN || m == WM_LBUTTONUP ? 0 : m == WM_RBUTTONDOWN || m == WM_RBUTTONUP ? 1 : 2;
        if (down) SetCapture(h);
        else ReleaseCapture();
        if (onVeil) {
          if (veloCrudo) ratones.push_back({down ? 1 : -1, button, GET_X_LPARAM(l) / escala, GET_Y_LPARAM(l) / escala});
          else if (down) golpes.push_back({Overlay::kClicFuera, -1, 0, 0.0f, true});
          return true;
        }
        if (!tarjetaPuesta || button != 0) return true;
        ratonX = ox + GET_X_LPARAM(l), ratonY = oy + GET_Y_LPARAM(l);
        if (hud.state().panel && velo && down) {
          /* the whole-screen panel's canvas covers the veil: a press outside the card is the veil's, as Linux's input region makes it */
          float bx = 0, by = 0, bw = 0, bh = 0;
          if (hud.flotanteBounds(&bx, &by, &bw, &bh) && !(ratonX >= bx && ratonX <= bx + bw && ratonY >= by && ratonY <= by + bh)) {
            golpes.push_back({Overlay::kClicFuera, -1, 0, 0.0f, true});
            return true;
          }
        }
        if (hud.state().panel) {
          panelBoton(down);
          return true;
        }
        if (!down) return true;
        switch (hud.hit((float)ratonX, (float)ratonY)) {
          case Hud::HitAskSbs: accion = "sbs"; break;
          case Hud::HitAskTop: accion = "tb"; break;
          case Hud::HitAskFlat: accion = "flat"; break;
          case Hud::HitAskConv: accion = "conv"; break;
          case Hud::HitAskClose: accion = "close"; break;
          case Hud::HitAskActualizar: accion = "actualizar"; break;
          case Hud::HitAskLuego: accion = "luego"; break;
          case Hud::HitAskNoAvisar: accion = "noavisar"; break;
          case Hud::HitAskDont:
            hud.state().remember = !hud.state().remember;
            sucio = true;
            break;
          default: break;
        }
        return true;
      }
      case WM_MOUSEWHEEL: {
        touched = clockNow();
        if (onVeil || !tarjetaPuesta || !hud.state().panel) return true;
        const double notches = -(double)GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA;   /* Wayland's sign: positive scrolls down */
        int item = -1, sub = 0;
        float fr = 0.0f;
        if (hud.hitDetalle((float)ratonX, (float)ratonY, &item, &sub, &fr) == Hud::HitPanelEspera) {
          if (notches != 0.0) golpes.push_back({(int)Hud::HitPanelEspera, -1, notches < 0.0 ? 1 : 0, 0.0f, true});
          return true;
        }
        hud.correr((float)(notches * 12.0) * 2.5f);
        firmaVista = -1;
        sucio = true;
        return true;
      }
      case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        if (teclado == 0) return false;
        touched = clockNow();
        const UINT vk = (UINT)w;
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN || vk == VK_CAPITAL) return true;
        const std::string name = keyName(vk);
        lastKeyOpen = false;
        if (name.empty()) return false;
        /* AltGr comes as Ctrl+Alt: it writes, it is no shortcut */
        const bool altGr = GetKeyState(VK_RMENU) < 0;
        const bool ctrl = GetKeyState(VK_CONTROL) < 0 && !altGr, alt = GetKeyState(VK_MENU) < 0 && !altGr;
        const bool shift = GetKeyState(VK_SHIFT) < 0, meta = GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0;
        std::string combo;
        if (name != "Escape") {   /* Esc closes or cancels, whatever is held (as on Linux) */
          if (ctrl) combo += "Ctrl+";
          if (alt) combo += "Alt+";
          if (shift) combo += "Shift+";
          if (meta) combo += "Meta+";
        }
        combo += name;
        pushKey(combo, "");
        lastKeyOpen = !ctrl && !alt && !meta;   /* with Ctrl, Alt or Meta nothing is written (Ctrl+V pastes) */
        return m == WM_SYSKEYDOWN ? true : false;   /* WM_KEYDOWN goes on to TranslateMessage's WM_CHAR */
      }
      case WM_CHAR: {
        if (teclado == 0) return false;
        const wchar_t c = (wchar_t)w;
        if (c < 0x20 || c == 0x7f) return true;   /* Ctrl+letter, Backspace, Return: their combination already went */
        static wchar_t high = 0;
        std::string text;
        if (c >= 0xD800 && c <= 0xDBFF) {
          high = c;
          return true;
        }
        if (c >= 0xDC00 && c <= 0xDFFF && high) {
          const wchar_t pair[2] = {high, c};
          text = narrowOf(pair, 2);
          high = 0;
        } else {
          text = narrowOf(&c, 1);
        }
        if (lastKeyOpen && !textos.empty() && textos.back().empty()) textos.back() = text;
        else pushKey("", text);   /* a key that only writes (ñ, an accented letter), as on Linux: its combination empty */
        lastKeyOpen = false;
        return true;
      }
      case WM_CLOSE:
        if (h == wnd && barra) barraCerrada = true;
        r = 0;
        return true;
      case WM_DISPLAYCHANGE: case WM_DPICHANGED:
        sucio = true;
        return false;
      default:
        return false;
    }
  }
  void pump() {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
};

Overlay::Overlay() : d(new Impl) {}
Overlay::~Overlay() = default;

bool Overlay::open(std::string *err) {
  if (!d->makeWindows(err)) {
    if (err) err_ = *err;
    return false;
  }
  d->eligeMonitor();
  d->hud.begin(d->anchoE, d->altoE, d->altoLogico());
  return true;
}
bool Overlay::available() const { return d && d->wnd; }
bool Overlay::openDesktopBeam(const std::string &, int) { return false; }
int Overlay::fd() const { return -1; }   /* Windows waits on its message queue: waitAndDispatch */
int Overlay::dispatchPending() {
  d->pump();
  if (d->sucio && d->tarjetaPuesta) d->pintar();
  return 0;
}
int Overlay::waitAndDispatch(int timeoutMs) {
  if (d->sucio && d->tarjetaPuesta) d->pintar();
  MsgWaitForMultipleObjectsEx(0, nullptr, (DWORD)std::max(0, timeoutMs), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
  d->pump();
  if (d->sucio && d->tarjetaPuesta) d->pintar();
  return 0;
}

void Overlay::showAsk(const std::string &titulo, const std::string &cuerpo) {
  if (!available()) return;
  Impl &s = *d;
  const bool launcher = s.hud.state().padLauncher.visible;
  const bool sideGuide = s.hud.state().padDeskHints || s.hud.state().padGameGuide != pad::GameGuideView::Hidden;
  const bool passive = !s.hud.state().passiveNotice.empty() || launcher || s.hud.state().desktopDepthView || sideGuide;
  s.titulo = titulo, s.cuerpo = cuerpo;
  s.hud.state().ask = !passive;
  s.hud.state().overlayOn = false;
  s.hud.setAskText(s.titulo, s.cuerpo);
  s.eligeMonitor();
  s.hud.begin(s.anchoE, s.altoE, s.altoLogico());
  if (!s.ajustaGeometria()) return;
  s.tarjetaPuesta = true;
  s.lienzoPuesto = false;
  s.pintar();
}
void Overlay::showPadHints(bool, bool, bool, bool, bool) {}
bool Overlay::showPadWindowFrame(const padframe::Layout &, bool, const std::array<float, 3> &, const std::string &) { return false; }
bool Overlay::padWindowHasAnchor() const { return false; }
bool Overlay::padWindowPointerOnControl() const { return false; }
void Overlay::movePadWindowFrame(int, int) {}
void Overlay::showGameGuide(pad::GameGuideView) {}
void Overlay::hideAsk() {
  d->hud.state().ask = false;
  d->hideAll();
}
bool Overlay::askVisible() const { return d->tarjetaPuesta; }
bool Overlay::remember() const { return d && d->hud.state().remember; }
void Overlay::setRemember(bool v) {
  d->hud.state().remember = v;
  d->sucio = true;
}
std::string Overlay::takeAction() {
  std::string out = d->accion;
  d->accion.clear();
  return out;
}
Hud &Overlay::hud() { return d->hud; }

void Overlay::showPanel(bool grande, bool velo) {
  if (!available()) return;
  Impl &s = *d;
  s.hud.state().panel = true;
  s.hud.state().ask = false;
  s.hud.state().overlayOn = false;
  auto big = [&s] {
    if (s.anchoE <= 0 || s.altoE <= 0) return 2.0f;
    return std::max(1.0f, std::min(2.0f, std::min((float)s.anchoE / 1280.0f, (float)s.altoE / 720.0f)));
  };
  s.eligeMonitor();
  s.hud.setScale(grande ? big() : 0.0f);
  panelwindow::Box remembered{-1.0f, -1.0f, 0.0f, 0.0f};
  const bool inWindow = s.hud.state().marco && s.hud.state().windowLayout();
  s.hud.begin(s.anchoE, s.altoE, s.altoLogico());
  if (!s.panelMontado && inWindow) remembered = s.leeVentana();
  s.hud.begin(s.anchoE, s.altoE, s.altoLogico());
  if (!s.ajustaGeometria()) return;
  if (!s.panelMontado) {
    if (inWindow && remembered.w > 0.0f) {
      s.margenIzq = (int)std::lround(remembered.x), s.margenArr = (int)std::lround(remembered.y);
    } else if (s.hud.state().marco && !inWindow) {
      s.margenIzq = s.margenArr = 0;
    } else {
      s.margenIzq = std::max(0, (s.logAncho - (int)std::lround(s.bufAncho / s.escala)) / 2);
      s.margenArr = std::max(0, (s.logAlto - (int)std::lround(s.bufAlto / s.escala)) / 2);
    }
  }
  s.panelMontado = true;
  if (velo) s.showVeil();
  std::printf("[capa] panel: canvas %dx%d px on %s · monitor scale %.2f · drawn at %.2f\n", s.bufAncho, s.bufAlto,
              s.connectorNow().c_str(), s.escala, s.hud.scale());
  std::fflush(stdout);
  s.tarjetaPuesta = true;
  s.lienzoPuesto = false;
  s.pintar();
  s.applyKeyboard();
}
void Overlay::repaint() {
  if (d && d->tarjetaPuesta) d->pintar();
}
void Overlay::desenfoque(bool) {}
bool Overlay::puedeAparecerSola() const { return false; }
bool Overlay::lienzoPuesto() const { return d && d->lienzoPuesto; }
bool Overlay::aparicion(float) { return false; }
bool Overlay::takeGolpe(Golpe &g) {
  if (!d || d->golpes.empty()) return false;
  g = d->golpes.front();
  d->golpes.erase(d->golpes.begin());
  return true;
}
double Overlay::lastTouch() const { return d ? d->touched : 0.0; }
void Overlay::touch() { d->touched = clockNow(); }
void Overlay::dirty() { d->sucio = true; }
bool Overlay::restShow(const std::vector<RestCover> &, std::string *err, const RestCover *) {
  if (err) *err = "the covers at rest are not on Windows yet";
  return false;
}
void Overlay::canvas(int *w, int *h) const { *w = d ? d->anchoE : 0, *h = d ? d->altoE : 0; }
std::vector<std::pair<std::string, std::pair<int, int>>> Overlay::modes() const {
  std::vector<std::pair<std::string, std::pair<int, int>>> out;
  for (const windisplays::Display &m : windisplays::list()) out.push_back({m.connector, {m.w, m.h}});
  return out;
}
void Overlay::restHead(bool, double, double, double) {}
void Overlay::restWake() {}
bool Overlay::carouselShow(const std::vector<RestCover> &, float, float, float, float, double, std::string *err) {
  if (err) *err = "the carousel is not on Windows yet";
  return false;
}
bool Overlay::carouselShown() const { return false; }
void Overlay::carouselTurn(double) {}
bool Overlay::carouselCover(int, const RestCover &) { return false; }
void Overlay::carouselLabel(const RestCover &) {}
void Overlay::carouselOff() {}
bool Overlay::restShown() const { return false; }
bool Overlay::restPng(const std::string &, std::string *err) {
  if (err) *err = "the covers at rest are not on Windows yet";
  return false;
}
void Overlay::tomarTeclado(bool si) { modoTeclado(si ? 1 : 0); }
void Overlay::modoTeclado(int modo) {
  if (!d || d->teclado == modo) return;
  d->teclado = modo;
  d->applyKeyboard();
}
bool Overlay::tecladoAPedido() const { return true; }   /* a click activates the window, a click elsewhere gives the keyboard back */
void Overlay::quitarVelo() { d->quitaVelo(); }
void Overlay::cursorColour(const float *) {}
void Overlay::cursorHidden(bool) {}
void Overlay::cursorToCentre() { d->centreCursor = true; }
int Overlay::cursorStyle(bool) { return 0; }
void Overlay::controllerCursor(bool) {}
bool Overlay::ponSoloVelo() {
  if (!available()) return false;
  d->eligeMonitor();
  d->veloCrudo = true;
  d->showVeil();
  return true;
}
bool Overlay::veloPuesto() const { return d && d->velo; }
bool Overlay::ratonEnVelo() const { return d && d->ratonEnVelo; }
bool Overlay::takeRaton(Raton &r) {
  if (!d || d->ratones.empty()) return false;
  r = d->ratones.front();
  d->ratones.erase(d->ratones.begin());
  return true;
}
DesktopDepthPointer Overlay::takeDesktopDepthPointer() { return {}; }
void Overlay::ratonPruebaVelo(const Raton &r) { d->ratones.push_back(r); }
bool Overlay::takeTecla(std::string &combo) {
  std::string text;
  return takeTecla(combo, text);
}
bool Overlay::takeTecla(std::string &combo, std::string &texto) {
  if (!d || d->teclas.empty()) return false;
  combo = d->teclas.front();
  texto = d->textos.empty() ? std::string() : d->textos.front();
  d->teclas.erase(d->teclas.begin());
  if (!d->textos.empty()) d->textos.erase(d->textos.begin());
  return true;
}
int Overlay::pruebaTeclado(const char *) {
  std::fprintf(stderr, "the keyboard's test is Wayland's (xkbcommon): Windows names its keys itself\n");
  return 1;
}
bool Overlay::dumpPng(const std::string &ruta, std::string *err) {
  if (!d->tarjetaPuesta || !d->bits) {
    if (err) *err = "nothing drawn to dump";
    return false;
  }
  std::vector<uint8_t> rgba((size_t)d->dibW * (size_t)d->dibH * 4u);
  for (size_t p = 0; p < rgba.size() / 4u; p++) {
    const uint32_t v = d->bits[p];
    const uint32_t a = v >> 24;
    auto straight = [a](uint32_t c) { return (uint8_t)(a ? std::min<uint32_t>(255u, (c * 255u + a / 2u) / a) : 0u); };
    rgba[p * 4u + 0u] = straight((v >> 16) & 0xFF);
    rgba[p * 4u + 1u] = straight((v >> 8) & 0xFF);
    rgba[p * 4u + 2u] = straight(v & 0xFF);
    rgba[p * 4u + 3u] = (uint8_t)a;
  }
  if (!glPngSave(ruta, d->dibW, d->dibH, rgba.data())) {
    if (err) *err = "could not write " + ruta;
    return false;
  }
  return true;
}
void Overlay::clicPrueba(float x, float y) {
  if (!d || !d->hud.state().panel) return;
  d->ratonX = x * d->hud.scale(), d->ratonY = y * d->hud.scale();
  d->panelBoton(true);
  d->panelBoton(false);
}
void Overlay::contestaPrueba(const std::string &accion) {
  if (!d || !d->hud.state().ask) return;
  d->accion = accion == "3d" ? "conv" : (accion == "2d" ? "flat" : "close");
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
    d->ratonX = x * d->hud.scale(), d->ratonY = y * d->hud.scale();
    d->hud.setMouse((float)d->ratonX, (float)d->ratonY);
  }
  if (que == 1) d->panelBoton(true);
  else if (que == 0) d->panelMovimiento();
  else d->panelBoton(false);
}
void Overlay::setPantalla(const std::string &pista) { d->hint = pista; }
bool Overlay::pantallaReconocida() const { return d && d->recognised; }
bool Overlay::conexionCaida() const { return false; }
void Overlay::ponEntradaBarra(const std::string &titulo) {
  if (!d->wnd) return;
  d->barra = true, d->barraTitulo = titulo;
  SetWindowTextW(d->wnd, widen(titulo).c_str());
  LONG_PTR ex = GetWindowLongPtrW(d->wnd, GWL_EXSTYLE);
  ex = (ex & ~(LONG_PTR)WS_EX_TOOLWINDOW) | WS_EX_APPWINDOW;
  SetWindowLongPtrW(d->wnd, GWL_EXSTYLE, ex);
  if (d->shownWindow) {   /* the task bar takes the new style when the window is shown again */
    ShowWindow(d->wnd, SW_HIDE);
    ShowWindow(d->wnd, SW_SHOWNOACTIVATE);
  }
}
void Overlay::quitaEntradaBarra() {
  if (!d->wnd || !d->barra) return;
  d->barra = false;
  LONG_PTR ex = GetWindowLongPtrW(d->wnd, GWL_EXSTYLE);
  ex = (ex & ~(LONG_PTR)WS_EX_APPWINDOW) | WS_EX_TOOLWINDOW;
  SetWindowLongPtrW(d->wnd, GWL_EXSTYLE, ex);
}
bool Overlay::entradaCerrada() const { return d && d->barraCerrada; }
bool Overlay::corrigeColocacion() { return false; }
bool Overlay::hayAvisoColocacion() { return false; }
std::vector<std::string> Overlay::pantallas() const {
  std::vector<std::string> out;
  for (const windisplays::Display &m : windisplays::list()) out.push_back(m.connector + (m.name.empty() ? "" : " · " + m.name));
  return out;
}
std::string Overlay::outputName() const {
  if (!d || d->chosen < 0) return {};
  const windisplays::Display &m = d->monitors[(size_t)d->chosen];
  return m.name.empty() ? m.connector : m.name + " (" + m.connector + ")";
}
std::string Overlay::connector() const { return d ? d->connectorNow() : std::string(); }
double Overlay::scale() const { return d ? d->escala : 1.0; }

/* ---- the wheel's pulse and the game guide: their own passive layers on Linux; not drawn on Windows yet ---- */
struct WheelPulseOverlay::Impl {
  bool running = false;
};
WheelPulseOverlay::WheelPulseOverlay() = default;
WheelPulseOverlay::~WheelPulseOverlay() = default;
void WheelPulseOverlay::play(const std::string &, const std::array<float, 3> &, float, float) {}
void WheelPulseOverlay::stop() {}
bool WheelPulseOverlay::playing() const { return false; }

struct GameGuideOverlay::Impl {
  int unused = 0;
};
GameGuideOverlay::GameGuideOverlay() = default;
GameGuideOverlay::~GameGuideOverlay() = default;
void GameGuideOverlay::show(pad::GameGuideView, const std::string &, const std::array<float, 3> &) {}

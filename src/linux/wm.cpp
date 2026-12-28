#include "wm.h"
#include "plugin_desktop.h"

#include "bususuario.h"
#include "pad_window_frame.h"
#include "plasma-window-management-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"

#include <wayland-client.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <poll.h>
#include <utility>
#include <unistd.h>

/* ---------------- state helpers ---------------- */

const char *WindowInfo::stateName(uint32_t s) {
  switch (s) {
    case Active: return "activa";
    case Minimized: return "minimizada";
    case Maximized: return "maximizada";
    case Fullscreen: return "pantalla completa";
    case KeepAbove: return "encima";
    case KeepBelow: return "debajo";
    case OnAllDesktops: return "todos los escritorios";
    case DemandsAttention: return "pide atencion";
    case SkipTaskbar: return "sin barra de tareas";
    case ExcludeFromCapture: return "excluida de captura";
    default: return nullptr;
  }
}

std::string WindowInfo::stateList(uint32_t s) {
  static const uint32_t kAll[] = {Active,   Minimized, Maximized,  Fullscreen,   KeepAbove,
                                  KeepBelow, OnAllDesktops, DemandsAttention, SkipTaskbar,
                                  ExcludeFromCapture};
  std::string out;
  for (uint32_t f : kAll)
    if (s & f) {
      if (!out.empty()) out += ", ";
      out += stateName(f);
    }
  if (out.empty()) out = "ninguno";
  return out;
}

/* ---------------- implementation ---------------- */

struct WindowMonitor::Impl {
  desktopplugin::Adapter adapter;
  bool adapterStackPending = false;
  int dispatchAdapter(int timeout) {
    const int status = adapter.dispatch(timeout);
    if (status != 0) {
      geometryChanged = true;
      if (onGeometryChange)
        for (const auto &window : adapter.data.windows) onGeometryChange(window);
      if (onChange) onChange();
    }
    return status;
  }
  struct Entry {
    org_kde_plasma_window *obj = nullptr;
    WindowInfo info;
  };

  wl_display *dpy = nullptr;
  wl_registry *registry = nullptr;
  org_kde_plasma_window_management *mgr = nullptr;
  std::vector<Entry *> entries; /* in order of appearance */
  std::function<void()> onChange;
  std::function<void(const WindowInfo &)> onGeometryChange;
  bool watchLayout = false, geometryChanged = false;
  std::string err;

  /* The compositor's outputs. The name ("DP-4") is not given by wl_output: xdg_output is asked for it, and with the
     wl_output in hand we can send a window to THAT output. */
  struct Out {
    uint32_t globalName = 0;
    wl_output *obj = nullptr;
    zxdg_output_v1 *xdg = nullptr;
    std::string name;
    int x = 0, y = 0;         /* place in the compositor's global space */
    int ancho = 0, alto = 0;  /* logical size (with the desktop's scale applied) */
    int modeW = 0, modeH = 0, transform = 0;
    int refreshMilliHz = 0;
  };
  std::vector<Out> outs;
  zxdg_output_manager_v1 *xdgMgr = nullptr;
  uint32_t xdgMgrGlobal = 0;

  Out *outByName(const std::string &nombre) {
    for (Out &o : outs)
      if (o.name == nombre) return &o;
    return nullptr;
  }
  Out *outByObject(wl_output *o) {
    for (Out &m : outs)
      if (m.obj == o) return &m;
    return nullptr;
  }
  /* We bind xdg_output on an output already bound (it arrives in any order). */
  void etiquetaSalida(Out &o) {
    if (o.xdg || !xdgMgr || !o.obj) return;
    o.xdg = zxdg_output_manager_v1_get_xdg_output(xdgMgr, o.obj);
    if (o.xdg) zxdg_output_v1_add_listener(o.xdg, &Impl::xdgListener, this);
  }

  static void destroyOutput(const Out &o) {
    if (o.xdg) zxdg_output_v1_destroy(o.xdg);
    if (!o.obj) return;
    if (wl_output_get_version(o.obj) >= WL_OUTPUT_RELEASE_SINCE_VERSION) wl_output_release(o.obj);
    else wl_output_destroy(o.obj);
  }

  ~Impl() {
#ifdef ORG_KDE_PLASMA_WINDOW_MANAGEMENT_GET_STACKING_ORDER_SINCE_VERSION
    if (pendingStack) org_kde_plasma_stacking_order_destroy(pendingStack);
#endif
    for (Entry *e : entries)
      if (e->obj) org_kde_plasma_window_destroy(e->obj);
    for (Entry *e : entries) delete e;
    for (const Out &o : outs) destroyOutput(o);
    if (xdgMgr) zxdg_output_manager_v1_destroy(xdgMgr);
    if (mgr) org_kde_plasma_window_management_destroy(mgr);
    if (registry) wl_registry_destroy(registry);
    if (dpy) wl_display_disconnect(dpy);
  }

  Entry *byObject(org_kde_plasma_window *o) {
    for (Entry *e : entries)
      if (e->obj == o) return e;
    return nullptr;
  }
  Entry *byUuid(const std::string &uuid) {
    for (Entry *e : entries)
      if (e->info.uuid == uuid) return e;
    return nullptr;
  }
  Entry *byInternalId(uint32_t id) {
    for (Entry *e : entries)
      if (e->info.id == id) return e;
    return nullptr;
  }

  /* The compositor announces each window with an internal id; the object that gives details has to be requested with
     get_window / get_window_by_uuid. KWin sends both variants, so if we already had the window we keep the first one and
     throw the duplicate away. */
  void track(org_kde_plasma_window *obj, uint32_t id, const char *uuid) {
    if (!obj) return;
    if (Entry *e = byInternalId(id)) {
      org_kde_plasma_window_destroy(obj);
      if (uuid && e->info.uuid.empty()) e->info.uuid = uuid;
      return;
    }
    Entry *e = new Entry();
    e->obj = obj;
    e->info.id = id;
    if (uuid) e->info.uuid = uuid;
    entries.push_back(e);
    org_kde_plasma_window_add_listener(obj, &windowListener, this);
    changed();
  }

  void drop(org_kde_plasma_window *obj) {
    Entry *e = byObject(obj);
    if (!e) return;
    org_kde_plasma_window_destroy(e->obj);
    e->obj = nullptr;
    entries.erase(std::find(entries.begin(), entries.end(), e));
    delete e;
    changed();
  }
  void changed() { if (onChange) onChange(); }

  /* ------- manager listeners ------- */
  static void mgrShowDesktop(void *, org_kde_plasma_window_management *, uint32_t) {}
  static void mgrStacking(void *data, org_kde_plasma_window_management *, struct wl_array *) { stackChanged(data); }
  static void mgrStackingUuid(void *data, org_kde_plasma_window_management *, const char *) { stackChanged(data); }
  static void mgrStacking2(void *data, org_kde_plasma_window_management *) { stackChanged(data); }
  static void stackChanged(void *data) {
    auto *s = static_cast<Impl *>(data);
    if (s->watchLayout) s->changed();
  }
  static void mgrWindow(void *data, org_kde_plasma_window_management *mgr, uint32_t id) {
    Impl *s = static_cast<Impl *>(data);
    if (org_kde_plasma_window *obj = org_kde_plasma_window_management_get_window(mgr, id))
      s->track(obj, id, nullptr);
  }
  static void mgrWindowWithUuid(void *data, org_kde_plasma_window_management *mgr, uint32_t id,
                                const char *uuid) {
    Impl *s = static_cast<Impl *>(data);
    if (org_kde_plasma_window *obj = org_kde_plasma_window_management_get_window_by_uuid(mgr, uuid))
      s->track(obj, id, uuid);
  }

  /* ------- stacking order (answer to get_stacking_order) ------- */
  struct Stack {
    std::vector<std::string> *uuids = nullptr;
    bool done = false;
  };
#ifdef ORG_KDE_PLASMA_WINDOW_MANAGEMENT_GET_STACKING_ORDER_SINCE_VERSION   /* (2.0) version 17: older XMLs do not have it */
  std::vector<std::string> pendingOrder;
  Stack pendingReply;
  org_kde_plasma_stacking_order *pendingStack = nullptr;
  std::chrono::steady_clock::time_point requestedAt{};

  org_kde_plasma_stacking_order *askStackingOrder(Stack &result) {
    auto *request = org_kde_plasma_window_management_get_stacking_order(mgr);
    if (request) org_kde_plasma_stacking_order_add_listener(request, &stackListener, &result);
    return request;
  }
  static void stackWindow(void *data, org_kde_plasma_stacking_order *, const char *uuid) {
    Stack *s = static_cast<Stack *>(data);
    if (s && s->uuids && uuid) s->uuids->push_back(uuid);
  }
  static void stackDone(void *data, org_kde_plasma_stacking_order *) {
    Stack *s = static_cast<Stack *>(data);
    if (s) s->done = true;
  }
  static const org_kde_plasma_stacking_order_listener stackListener;
#endif

  /* ------- each output's mode ------- */
  static void outGeometry(void *data, wl_output *obj, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t transform) {
    if (Out *o = static_cast<Impl *>(data)->outByObject(obj)) o->transform = transform;
  }
  static void outMode(void *data, wl_output *obj, uint32_t flags, int32_t w, int32_t h, int32_t refresh) {
    if (!(flags & WL_OUTPUT_MODE_CURRENT)) return;
    if (Out *o = static_cast<Impl *>(data)->outByObject(obj)) {
      o->modeW = w;
      o->modeH = h;
      o->refreshMilliHz = refresh;
    }
  }
  static void outDone(void *, wl_output *) {}
  static void outScale(void *, wl_output *, int32_t) {}
  static void outName(void *, wl_output *, const char *) {}
  static void outDescription(void *, wl_output *, const char *) {}
  static const wl_output_listener outputListener;

  /* ------- name of each output ------- */
  static void xdgNombre(void *data, zxdg_output_v1 *obj, const char *nombre) {
    Impl *s = static_cast<Impl *>(data);
    for (Out &o : s->outs)
      if (o.xdg == obj) {
        o.name = nombre ? nombre : "";
        return;
      }
  }
  static void xdgPosicion(void *data, zxdg_output_v1 *obj, int32_t x, int32_t y) {
    Impl *s = static_cast<Impl *>(data);
    for (Out &o : s->outs)
      if (o.xdg == obj) {
        o.x = x;
        o.y = y;
        return;
      }
  }
  static void xdgTamano(void *data, zxdg_output_v1 *obj, int32_t w, int32_t h) {
    Impl *s = static_cast<Impl *>(data);
    for (Out &o : s->outs)
      if (o.xdg == obj) {
        o.ancho = w;
        o.alto = h;
        return;
      }
  }
  static void xdgHueco(void *, zxdg_output_v1 *, const char *) {}
  static void xdgTermina(void *, zxdg_output_v1 *) {}
  static const zxdg_output_v1_listener xdgListener;

  /* libwayland aborts if an event's function is missing, so we declare empty ones explicitly for what does not interest
     us. */
  static void noOp(void *, org_kde_plasma_window *) {}
  static void noOpStr(void *, org_kde_plasma_window *, const char *) {}
  static void noOpU32(void *, org_kde_plasma_window *, uint32_t) {}
  static void noOpI32(void *, org_kde_plasma_window *, int32_t) {}
  static void noOpParent(void *, org_kde_plasma_window *, org_kde_plasma_window *) {}
  static void noOpMenu(void *, org_kde_plasma_window *, const char *, const char *) {}

  /* ------- listeners of each window ------- */
  static void winTitle(void *data, org_kde_plasma_window *obj, const char *title) {
    Entry *e = static_cast<Impl *>(data)->byObject(obj);
    if (e) e->info.title = title ? title : "";
  }
  static void winAppId(void *data, org_kde_plasma_window *obj, const char *appId) {
    Entry *e = static_cast<Impl *>(data)->byObject(obj);
    if (e) e->info.appId = appId ? appId : "";
  }
  static void winState(void *data, org_kde_plasma_window *obj, uint32_t flags) {
    Impl *s = static_cast<Impl *>(data);
    Entry *e = s->byObject(obj);
    if (!e || e->info.states == flags) return;
    bool wasFull = e->info.fullscreen();
    e->info.states = flags;
    if (s->watchLayout || wasFull != e->info.fullscreen()) s->changed();
  }
  static void winUnmapped(void *data, org_kde_plasma_window *obj) {
    static_cast<Impl *>(data)->drop(obj);
  }
  static void winMapped(void *data, org_kde_plasma_window *obj) {
    Entry *e = static_cast<Impl *>(data)->byObject(obj);
    if (e) e->info.mapped = true;
  }
  static void winGeometry(void *data, org_kde_plasma_window *obj, int32_t x, int32_t y, uint32_t w,
                          uint32_t h) {
    auto *s = static_cast<Impl *>(data);
    Entry *e = s->byObject(obj);
    if (!e) return;
    if (e->info.x == x && e->info.y == y && e->info.w == w && e->info.h == h) return;
    e->info.x = x; e->info.y = y; e->info.w = w; e->info.h = h;
    s->geometryChanged = true;
    if (s->onGeometryChange) s->onGeometryChange(e->info);
  }
  static void winClientGeometry(void *data, org_kde_plasma_window *obj, int32_t x, int32_t y, uint32_t w, uint32_t h) {
    if (Entry *e = static_cast<Impl *>(data)->byObject(obj)) e->info.client = {x, y, w, h};
  }
  static void winPid(void *data, org_kde_plasma_window *obj, uint32_t pid) {
    Entry *e = static_cast<Impl *>(data)->byObject(obj);
    if (e) e->info.pid = pid;
  }

  /* ------- compositor registry ------- */
  static void onGlobal(void *data, wl_registry *registry, uint32_t name, const char *iface, uint32_t version);
  static void onGlobalRemove(void *data, wl_registry *registry, uint32_t name);

  /* Slots in this order: title, app_id, state, virtual_desktop, themed_icon, unmapped,
     initial_state, parent, geometry, icon, pid, vd_entered, vd_left, menu, activity_in,
     activity_out, resource_name, client_geometry, mapped */
  static const org_kde_plasma_window_listener windowListener;
};

/* (2.0) the events newer than what Debian 13 or Ubuntu's plasma-wayland-protocols have, only when its XML brings them: they go at the end, in
   this order, and each version adds them there. With an older XML the manager is asked for no more than its version (see onGlobal), so the
   compositor does not send what this does not know */
const org_kde_plasma_window_listener WindowMonitor::Impl::windowListener = {
    /* title_changed        */ &Impl::winTitle,
    /* app_id_changed       */ &Impl::winAppId,
    /* state_changed        */ &Impl::winState,
    /* virtual_desktop      */ &Impl::noOpI32,
    /* themed_icon_name     */ &Impl::noOpStr,
    /* unmapped             */ &Impl::winUnmapped,
    /* initial_state        */ &Impl::noOp,
    /* parent_window        */ &Impl::noOpParent,
    /* geometry             */ &Impl::winGeometry,
    /* icon_changed         */ &Impl::noOp,
    /* pid_changed          */ &Impl::winPid,
    /* vd_entered           */ &Impl::noOpStr,
    /* vd_left              */ &Impl::noOpStr,
#ifdef ORG_KDE_PLASMA_WINDOW_APPLICATION_MENU_SINCE_VERSION
    /* application_menu     */ &Impl::noOpMenu,
#endif
#ifdef ORG_KDE_PLASMA_WINDOW_ACTIVITY_ENTERED_SINCE_VERSION
    /* activity_entered     */ &Impl::noOpStr,
    /* activity_left        */ &Impl::noOpStr,
#endif
#ifdef ORG_KDE_PLASMA_WINDOW_RESOURCE_NAME_CHANGED_SINCE_VERSION
    /* resource_name        */ &Impl::noOpStr,
#endif
#ifdef ORG_KDE_PLASMA_WINDOW_CLIENT_GEOMETRY_SINCE_VERSION
    /* client_geometry      */ &Impl::winClientGeometry,
#endif
#ifdef ORG_KDE_PLASMA_WINDOW_MAPPED_SINCE_VERSION
    /* mapped               */ &Impl::winMapped,
#endif
};

#ifdef ORG_KDE_PLASMA_WINDOW_MANAGEMENT_GET_STACKING_ORDER_SINCE_VERSION
const org_kde_plasma_stacking_order_listener WindowMonitor::Impl::stackListener = {
    /* window */ &Impl::stackWindow,
    /* done   */ &Impl::stackDone};
#endif

const wl_output_listener WindowMonitor::Impl::outputListener = {&Impl::outGeometry, &Impl::outMode, &Impl::outDone, &Impl::outScale, &Impl::outName, &Impl::outDescription};

/* Slots in this order: logical_position, logical_size, done, name, description */
const zxdg_output_v1_listener WindowMonitor::Impl::xdgListener = {
    /* logical_position */ &Impl::xdgPosicion,
    /* logical_size     */ &Impl::xdgTamano,
    /* done             */ &Impl::xdgTermina,
    /* name             */ &Impl::xdgNombre,
    /* description      */ &Impl::xdgHueco};

void WindowMonitor::Impl::onGlobalRemove(void *data, wl_registry *, uint32_t name) {
  Impl *s = static_cast<Impl *>(data);
  if (s->xdgMgr && s->xdgMgrGlobal == name) {
    // Existing xdg_output objects survive the removal of their manager.
    zxdg_output_manager_v1_destroy(s->xdgMgr);
    s->xdgMgr = nullptr;
    s->xdgMgrGlobal = 0;
    return;
  }
  const auto output = std::find_if(s->outs.begin(), s->outs.end(), [name](const Out &o) { return o.globalName == name; });
  if (output == s->outs.end()) return;
  destroyOutput(*output);
  s->outs.erase(output);
}

void WindowMonitor::Impl::onGlobal(void *data, wl_registry *registry, uint32_t name, const char *iface,
                                   uint32_t version) {
  Impl *s = static_cast<Impl *>(data);
  if (!std::strcmp(iface, wl_output_interface.name)) {
    Out o;
    o.globalName = name;
    o.obj = static_cast<wl_output *>(
        wl_registry_bind(registry, name, &wl_output_interface, std::min(version, 4u)));
    if (o.obj) {
      s->outs.push_back(o);
      wl_output_add_listener(o.obj, &Impl::outputListener, s);
      s->etiquetaSalida(s->outs.back());
    }
    return;
  }
  if (!std::strcmp(iface, zxdg_output_manager_v1_interface.name)) {
    if (!s->xdgMgr) {
      s->xdgMgr = static_cast<zxdg_output_manager_v1 *>(wl_registry_bind(
          registry, name, &zxdg_output_manager_v1_interface, std::min(version, 2u)));
      if (s->xdgMgr) {
        s->xdgMgrGlobal = name;
        for (Out &o : s->outs) s->etiquetaSalida(o);
      }
    }
    return;
  }
  if (s->mgr || std::strcmp(iface, "org_kde_plasma_window_management") != 0) return;
  if (version < WindowMonitor::kMinimumKwinProtocolVersion) {
    s->err = "KWin window management requires protocol version " +
             std::to_string(WindowMonitor::kMinimumKwinProtocolVersion) + " or later";
    return;
  }
  s->mgr = static_cast<org_kde_plasma_window_management *>(
      wl_registry_bind(registry, name, &org_kde_plasma_window_management_interface, std::min({version, 21u, (uint32_t)org_kde_plasma_window_management_interface.version})));
  /* slots: show_desktop_changed, window, stacking_order_changed, stacking_order_uuid_changed,
     window_with_uuid, stacking_order_changed_2 */
  static const org_kde_plasma_window_management_listener ml = {
      /* show_desktop_changed      */ &Impl::mgrShowDesktop,
      /* window                    */ &Impl::mgrWindow,
      /* stacking_order_changed    */ &Impl::mgrStacking,
      /* stacking_order_uuid       */ &Impl::mgrStackingUuid,
      /* window_with_uuid          */ &Impl::mgrWindowWithUuid,
#ifdef ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STACKING_ORDER_CHANGED_2_SINCE_VERSION   /* (2.0) as the window's, above */
      /* stacking_order_changed_2  */ &Impl::mgrStacking2,
#endif
  };
  org_kde_plasma_window_management_add_listener(s->mgr, &ml, s);
}

/* ---------------- public API ---------------- */

WindowMonitor::WindowMonitor() : d(new Impl()) {}
WindowMonitor::~WindowMonitor() = default;

void WindowMonitor::setOnChange(std::function<void()> fn, bool watchLayout) {
  d->onChange = std::move(fn);
  d->watchLayout = watchLayout;
}

void WindowMonitor::setOnGeometryChange(std::function<void(const WindowInfo &)> fn) {
  d->onGeometryChange = std::move(fn);
}

bool WindowMonitor::takeGeometryChanged() { return std::exchange(d->geometryChanged, false); }

bool WindowMonitor::available() const { return d->adapter || d->mgr != nullptr; }

int WindowMonitor::fd() const { return d->adapter ? d->adapter.fd() : d->dpy ? wl_display_get_fd(d->dpy) : -1; }

int WindowMonitor::dispatchPending() { return d->adapter ? d->dispatchAdapter(0) : d->dpy ? wl_display_dispatch_pending(d->dpy) : -1; }

void WindowMonitor::flush() const {
  if (d->dpy) wl_display_flush(d->dpy);
}

int WindowMonitor::waitAndDispatch(int timeoutMs) {
  if (d->adapter) return d->dispatchAdapter(timeoutMs);
  if (!d->dpy) return -1;
  wl_display_flush(d->dpy);
  struct pollfd p{wl_display_get_fd(d->dpy), POLLIN, 0};
  if (poll(&p, 1, timeoutMs) <= 0) return 0;
  return wl_display_dispatch(d->dpy);
}

void WindowMonitor::sincroniza() {
  if (d->adapter) { d->dispatchAdapter(0); return; }
  if (d && d->dpy) wl_display_roundtrip(d->dpy);
}

void WindowMonitor::settle(int quietMs, int maxRounds) {
  for (int i = 0; i < maxRounds; ++i)
    if (waitAndDispatch(quietMs) <= 0) break;
}

std::vector<WindowInfo> WindowMonitor::windows() const {
  if (d->adapter) return d->adapter.data.windows;
  std::vector<WindowInfo> out;
  out.reserve(d->entries.size());
  for (const Impl::Entry *e : d->entries) out.push_back(e->info);
  return out;
}

bool WindowMonitor::find(const std::string &uuid, WindowInfo &out) const {
  if (d->adapter) {
    for (const auto &w : d->adapter.data.windows)
      if (w.uuid == uuid) { out = w; return true; }
    return false;
  }
  for (const Impl::Entry *e : d->entries)
    if (e->info.uuid == uuid) {
      out = e->info;
      return true;
    }
  return false;
}

bool WindowMonitor::fullscreenCandidate(WindowInfo &out, const std::vector<std::string> &ignoreAppIds) const {
  if (d->adapter) {
    const WindowInfo *candidate = nullptr;
    for (const auto &w : d->adapter.data.windows)
      if (w.usable() && std::find(ignoreAppIds.begin(), ignoreAppIds.end(), w.appId) == ignoreAppIds.end() &&
          (!candidate || (w.active() && !candidate->active()))) candidate = &w;
    if (candidate) out = *candidate;
    return candidate != nullptr;
  }
  const Impl::Entry *best = nullptr;
  for (const Impl::Entry *e : d->entries) {
    if (!e->info.usable()) continue;
    if (std::find(ignoreAppIds.begin(), ignoreAppIds.end(), e->info.appId) != ignoreAppIds.end()) continue;
    if (!best || (e->info.active() && !best->info.active())) best = e;
  }
  if (!best) return false;
  out = best->info;
  return true;
}

bool WindowMonitor::setState(const std::string &uuid, uint32_t flags, bool on, std::string *err) {
  if (d->adapter) {
    if (flags & ~0x7fu) { if (err) *err = "Unsupported desktop state"; return false; }
    return d->adapter.request(SHD_SET_STATE, uuid, err, flags, on);
  }
  if (!d->mgr) {
    if (err) *err = "el compositor no ofrece el protocolo de ventanas";
    return false;
  }
  Impl::Entry *e = d->byUuid(uuid);
  if (!e || !e->obj) {
    if (err) *err = "no se encontró la ventana " + uuid;
    return false;
  }
  org_kde_plasma_window_set_state(e->obj, flags, on ? flags : 0);
  flush();
  return true;
}

bool WindowMonitor::showDesktop() {
  if (d->adapter) return d->adapter.request(SHD_SHOW_DESKTOP, {});
  if (!d->mgr) return false;
  org_kde_plasma_window_management_show_desktop(d->mgr, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_SHOW_DESKTOP_ENABLED);
  flush();
  return true;
}

int WindowMonitor::windowType(const std::string &uuid) const {
  if (d->adapter) {
    const auto &types = d->adapter.data.types;
    return types.count(uuid) ? types.at(uuid) : -1;
  }
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) < 0) return -1;
  sd_bus_set_method_call_timeout(bus, 75000);
  sd_bus_message *reply = nullptr;
  int32_t type = -1;
  if (sd_bus_call_method(bus, "org.kde.KWin", "/KWin", "org.kde.KWin", "getWindowInfo",
                         nullptr, &reply, "s", uuid.c_str()) >= 0 &&
      sd_bus_message_enter_container(reply, 'a', "{sv}") > 0) {
    while (sd_bus_message_enter_container(reply, 'e', "sv") > 0) {
      const char *key = nullptr;
      if (sd_bus_message_read(reply, "s", &key) <= 0) break;
      if (std::strcmp(key, "type") == 0) {
        if (sd_bus_message_read(reply, "v", "i", &type) <= 0) type = -1;
        break;
      }
      if (sd_bus_message_skip(reply, "v") < 0 || sd_bus_message_exit_container(reply) < 0) break;
    }
  }
  sd_bus_message_unref(reply);
  sd_bus_flush_close_unref(bus);
  return type;
#else
  (void)uuid;
  return -1;
#endif
}

bool WindowMonitor::close(const std::string &uuid, std::string *err) {
  if (d->adapter) return d->adapter.request(SHD_CLOSE, uuid, err);
  if (!d->mgr) {
    if (err) *err = "el compositor no ofrece el protocolo de ventanas";
    return false;
  }
  Impl::Entry *e = d->byUuid(uuid);
  if (!e || !e->obj) {
    if (err) *err = "no se encontró la ventana " + uuid;
    return false;
  }
  org_kde_plasma_window_close(e->obj);
  flush();
  return true;
}

#ifdef HAVE_SDBUS
namespace {
std::mutex windowScriptLock;

template <class Writer>
bool runWindowScript(const char *pattern, Writer writeScript) {
  const char *runtime = std::getenv("XDG_RUNTIME_DIR");
  if (!runtime || !*runtime) return false;
  std::string path = std::string(runtime) + "/" + pattern;
  const int fd = ::mkstemp(path.data());
  if (fd < 0) return false;
  FILE *file = ::fdopen(fd, "w");
  if (!file) {
    ::close(fd);
    ::unlink(path.c_str());
    return false;
  }
  const bool written = writeScript(file);
  const bool saved = std::fclose(file) == 0 && written;
  sd_bus *bus = nullptr;
  bool ran = false;
  if (saved && abrirBusUsuario(&bus) >= 0) {
    std::lock_guard<std::mutex> guard(windowScriptLock);
    sd_bus_set_method_call_timeout(bus, 180000);
    constexpr const char *service = "org.kde.KWin";
    constexpr const char *scriptingPath = "/Scripting";
    constexpr const char *scripting = "org.kde.kwin.Scripting";
    // With gaps in KWin's list, loadScript can return an already exported
    // path. Running it would address an unrelated script. Reserve the
    // conflicting number until a new path is available, then release only
    // the registrations of this short-lived request.
    const std::string name = std::strrchr(path.c_str(), '/') + 1;
    std::vector<std::string> registered;
    sd_bus_message *listing = nullptr;
    const char *xml = nullptr;
    if (sd_bus_call_method(bus, service, scriptingPath, "org.freedesktop.DBus.Introspectable",
                           "Introspect", nullptr, &listing, "") >= 0 && sd_bus_message_read(listing, "s", &xml) > 0) {
      for (int attempt = 0; attempt < 5; ++attempt) {
        const std::string tag = name + "-" + std::to_string(attempt);
        sd_bus_message *result = nullptr;
        int id = -1;
        const bool loaded = sd_bus_call_method(bus, service, scriptingPath, scripting, "loadScript", nullptr,
                                               &result, "ss", path.c_str(), tag.c_str()) >= 0 &&
                            sd_bus_message_read(result, "i", &id) > 0 && id >= 0;
        sd_bus_message_unref(result);
        if (!loaded) break;
        registered.push_back(tag);
        const std::string node = "Script" + std::to_string(id);
        if (std::strstr(xml, ("name=\"" + node + "\"").c_str())) continue;
        const std::string scriptPath = std::string(scriptingPath) + "/" + node;
        ran = sd_bus_call_method(bus, service, scriptPath.c_str(), "org.kde.kwin.Script", "run",
                                 nullptr, nullptr, "") >= 0;
        break;
      }
    }
    sd_bus_message_unref(listing);
    for (auto it = registered.rbegin(); it != registered.rend(); ++it) {
      sd_bus_message *unload = nullptr;
      if (sd_bus_message_new_method_call(bus, &unload, service, scriptingPath, scripting, "unloadScript") >= 0 &&
          sd_bus_message_append(unload, "s", it->c_str()) >= 0 && sd_bus_message_set_expect_reply(unload, 0) >= 0)
        sd_bus_send(bus, unload, nullptr);
      sd_bus_message_unref(unload);
    }
    sd_bus_flush_close_unref(bus);
  }
  ::unlink(path.c_str());
  return ran;
}
}  // namespace
#endif

bool WindowMonitor::placeWindow(const WindowInfo &original, const padframe::Rect &destination) {
  if (d->adapter) {
    WindowInfo w;
    if (!find(original.uuid, w) || !w.active() || !w.mapped || !(w.states & WindowInfo::Movable) ||
        (w.states & (WindowInfo::Fullscreen | WindowInfo::Maximized | WindowInfo::Minimized)) ||
        original.x != w.x || original.y != w.y || original.w != w.w || original.h != w.h ||
        destination.w <= 0 || destination.h <= 0) return false;
    return d->adapter.request(SHD_PLACE, w.uuid, nullptr, 0, false, {}, destination.x, destination.y, destination.w, destination.h);
  }
#ifdef HAVE_SDBUS
  WindowInfo current;
  const auto &uuid = original.uuid;
  if (uuid.empty() || uuid.find_first_not_of("0123456789abcdefABCDEF{}-") != std::string::npos ||
      !find(uuid, current) || !current.active() || !current.mapped ||
      (current.states & (WindowInfo::Fullscreen | WindowInfo::Maximized | WindowInfo::Minimized)) ||
      !(current.states & WindowInfo::Movable) ||
      current.x != original.x || current.y != original.y || current.w != original.w || current.h != original.h ||
      destination.w <= 0 || destination.h <= 0) return false;
  const auto deadline = std::chrono::time_point_cast<std::chrono::milliseconds>(
      std::chrono::system_clock::now() + std::chrono::milliseconds(420)).time_since_epoch().count();
  // Revalidate inside KWin in case focus or geometry changed after the Wayland event.
  return runWindowScript("spatialhub-placement-XXXXXX", [&](FILE *file) {
    return std::fprintf(file, R"js(
(() => {
    const window = workspace.activeWindow;
    const normalize = value => String(value).replace(/[{}]/g, "").toLowerCase();
    if (Date.now() > %lld || !window || window.deleted || window.fullScreen ||
        window.minimized || window.move || window.resize || !window.moveable ||
        normalize(window.internalId) !== normalize("%s")) return;
    const frame = window.frameGeometry;
    const near = (value, expected) => Math.abs(value - expected) <= 1;
    if (!near(frame.x, %d) || !near(frame.y, %d) ||
        !near(frame.width, %u) || !near(frame.height, %u)) return;
    const width = window.resizeable ? %d : frame.width;
    const height = window.resizeable ? %d : frame.height;
    window.frameGeometry = {x: %d, y: %d, width, height};
})();
)js", (long long)deadline, uuid.c_str(), original.x, original.y, original.w, original.h,
      destination.w, destination.h, destination.x, destination.y) >= 0;
  });
#else
  (void)original;
  (void)destination;
  return false;
#endif
}

const std::string &WindowMonitor::desktopViewerAt(uint32_t pid, const Salida &output) const {
  static const std::string none;
  if (!pid) return none;
#ifdef HAVE_SDBUS
  for (const Impl::Entry *entry : d->entries) {
    if (output.coveredByDesktopViewer(entry->info, pid)) return entry->info.uuid;
  }
#else
  (void)output;
#endif
  return none;
}

bool WindowMonitor::excludeOwnFromCapture(bool on) {
#ifdef HAVE_SDBUS
  return runWindowScript("spatialhub-uncaptured-XXXXXX", [&](FILE *file) {
    return std::fprintf(file, R"js(
(() => {
    const seen = new Set();
    const all = [].concat(workspace.stackingOrder || [], workspace.windowList ? workspace.windowList() : []);
    for (const w of all) {
        if (!w || w.deleted || seen.has(w) || w.pid !== %ld || !("excludeFromCapture" in w)) continue;
        seen.add(w);
        w.excludeFromCapture = %s;
    }
})();
)js", (long)::getpid(), on ? "true" : "false") >= 0;
  });
#else
  (void)on;
  return false;
#endif
}

// The service also owns the captured window outline. Exclude only its
// right-anchored, vertically centred guide, never every surface of this PID.
void WindowMonitor::excludePadGuide(int width, int height) {
#ifdef HAVE_SDBUS
  if (width <= 0 || height <= 0) return;
  runWindowScript("spatialhub-guide-XXXXXX", [&](FILE *file) {
    return std::fprintf(file, R"js(
(() => {
    const windows = [].concat(workspace.stackingOrder || [], workspace.windowList ? workspace.windowList() : []);
    for (const w of windows) {
        if (!w || w.deleted || w.pid !== %ld || w.utility || !w.output || !("excludeFromCapture" in w)) continue;
        const g = w.frameGeometry, d = w.output.geometry;
        if (!g || !d || Math.abs(g.width - %d) > 1 || Math.abs(g.height - %d) > 1) continue;
        if (Math.abs(g.x + g.width - d.x - d.width) <= 1 &&
            Math.abs(g.y + g.height * 0.5 - d.y - d.height * 0.5) <= 1) {
            w.excludeFromCapture = true;
            return;
        }
    }
})();
)js", (long)::getpid(), width, height) >= 0;
  });
#else
  (void)width;
  (void)height;
#endif
}

void WindowMonitor::stackCapturedPadFrame(const std::string &viewer) {
#ifdef HAVE_SDBUS
  if (viewer.empty() || viewer.find_first_not_of("0123456789abcdefABCDEF{}-") != std::string::npos) return;
  runWindowScript("spatialhub-frame-XXXXXX", [&](FILE *file) {
    return std::fprintf(file, R"js(
(() => {
    if (typeof workspace.constrain !== "function") return;
    const windows = workspace.windowList();
    const id = value => String(value).replace(/[{}]/g, "").toLowerCase();
    const viewer = windows.find(w => !w.deleted && id(w.internalId) === id("%s") && w.excludeFromCapture && w.keepAbove);
    if (!viewer) return;
    for (const frame of windows) {
        if (!frame.deleted && frame.pid === %ld && frame.utility && frame.skipTaskbar &&
            frame.skipSwitcher && frame.output === viewer.output) workspace.constrain(frame, viewer);
    }
})();
)js", viewer.c_str(), (long)::getpid()) >= 0;
  });
#else
  (void)viewer;
#endif
}

std::vector<std::string> WindowMonitor::outputNames() const {
  if (d->adapter) {
    std::vector<std::string> names;
    for (const auto &out : d->adapter.data.outputs) names.push_back(out.name);
    return names;
  }
  std::vector<std::string> out;
  for (const Impl::Out &o : d->outs)
    if (!o.name.empty()) out.push_back(o.name);
  return out;
}

std::vector<WindowMonitor::Salida> WindowMonitor::outputs() const {
  if (d->adapter) return d->adapter.data.outputs;
  std::vector<Salida> out;
  for (const Impl::Out &o : d->outs) {
    if (o.name.empty()) continue;
    Salida s;
    s.name = o.name;
    s.x = o.x;
    s.y = o.y;
    s.w = o.ancho;
    s.h = o.alto;
    s.pw = o.transform & 1 ? o.modeH : o.modeW;
    s.ph = o.transform & 1 ? o.modeW : o.modeH;
    out.push_back(s);
  }
  return out;
}

double WindowMonitor::refreshHz(const std::string &outputName) const {
  if (d->adapter) {
    const auto &rates = d->adapter.data.rates;
    return rates.count(outputName) ? rates.at(outputName) / 1000.0 : 0.0;
  }
  if (outputName.empty()) return 0.0;
  const Impl::Out *out = d->outByName(outputName);
  return out ? out->refreshMilliHz / 1000.0 : 0.0;
}

bool WindowMonitor::sendToOutput(const std::string &uuid, const std::string &outputName,
                                 std::string *err) {
  if (d->adapter) return d->adapter.request(SHD_MOVE_OUTPUT, uuid, err, 0, false, outputName);
  if (!d->mgr) {
    if (err) *err = "el compositor no ofrece el protocolo de ventanas";
    return false;
  }
  Impl::Entry *e = d->byUuid(uuid);
  if (!e || !e->obj) {
    if (err) *err = "no se encontró la ventana " + uuid;
    return false;
  }
  if (org_kde_plasma_window_get_version(e->obj) < ORG_KDE_PLASMA_WINDOW_SEND_TO_OUTPUT_SINCE_VERSION) {
    if (err) *err = "This KWin window protocol does not support moving windows to another output";
    return false;
  }
  /* The output's name comes in separate events: if we do not have it yet, we pump for a while. */
  Impl::Out *o = d->outByName(outputName);
  if (!o) {
    for (int intento = 0; !o && intento < 12; ++intento) {
      if (waitAndDispatch(50) < 0) break;
      o = d->outByName(outputName);
    }
    // Dispatch can remove the window while we wait for the output to appear.
    e = d->byUuid(uuid);
    if (!e || !e->obj) {
      if (err) *err = "no se encontró la ventana " + uuid;
      return false;
    }
  }
  if (!o) {
    std::string Tenemos;
    for (const Impl::Out &m : d->outs) {
      if (!Tenemos.empty()) Tenemos += ", ";
      Tenemos += m.name.empty() ? "(sin nombre)" : m.name;
    }
    if (err) *err = "el compositor no ofrece la salida " + outputName + " (ofrece: " + Tenemos + ")";
    return false;
  }
  org_kde_plasma_window_send_to_output(e->obj, o->obj);
  flush();
  return true;
}

bool WindowMonitor::stackingOrder(std::vector<std::string> *uuids, std::string *err) {
  if (d->adapter && uuids) {
    if (!d->adapter.has(SHD_STACK)) { if (err) *err = "No stacking order available"; return false; }
    uuids->clear();
    for (const auto &w : d->adapter.data.windows) uuids->push_back(w.uuid);
    return true;
  }
  if (!d->mgr || !uuids) {
    if (err) *err = "el compositor no ofrece el protocolo de ventanas";
    return false;
  }
#ifndef ORG_KDE_PLASMA_WINDOW_MANAGEMENT_GET_STACKING_ORDER_SINCE_VERSION
  if (err) *err = "built with a plasma-wayland-protocols without the stacking order (version 17)";
  return false;
#else
  if (wl_proxy_get_version((wl_proxy *)d->mgr) < ORG_KDE_PLASMA_WINDOW_MANAGEMENT_GET_STACKING_ORDER_SINCE_VERSION) {
    if (err) *err = "the compositor's window protocol has no stacking order (version 17)";
    return false;
  }
  Impl::Stack acum;
  acum.uuids = uuids;
  org_kde_plasma_stacking_order *pila = d->askStackingOrder(acum);
  if (!pila) {
    if (err) *err = "el compositor no devolvio el orden de apilamiento";
    return false;
  }
  flush();
  for (int ronda = 0; ronda < 40 && !acum.done; ++ronda)
    if (waitAndDispatch(100) <= 0) break;
  org_kde_plasma_stacking_order_destroy(pila);
  if (!acum.done) {
    if (err) *err = "el compositor no termino de mandar el orden de apilamiento";
    return false;
  }
  return true;
#endif
}

bool WindowMonitor::requestStackingOrder() {
  if (d->adapter) {
    if (!d->adapter.has(SHD_STACK) || d->adapterStackPending) return false;
    d->adapterStackPending = true;
    return true;
  }
#ifdef ORG_KDE_PLASMA_WINDOW_MANAGEMENT_GET_STACKING_ORDER_SINCE_VERSION
  if (!d->mgr || wl_proxy_get_version((wl_proxy *)d->mgr) < ORG_KDE_PLASMA_WINDOW_MANAGEMENT_GET_STACKING_ORDER_SINCE_VERSION)
    return false;
  const auto now = std::chrono::steady_clock::now();
  if (d->pendingStack) {
    if (d->pendingReply.done || now - d->requestedAt < std::chrono::milliseconds(250)) return false;
    org_kde_plasma_stacking_order_destroy(d->pendingStack);
  }
  d->pendingOrder.clear();
  d->pendingReply = {&d->pendingOrder, false};
  d->pendingStack = d->askStackingOrder(d->pendingReply);
  if (!d->pendingStack) return false;
  d->requestedAt = now;
  flush();
  return true;
#else
  return false;
#endif
}

bool WindowMonitor::takeStackingOrder(std::vector<std::string> &uuids) {
  if (d->adapter) return std::exchange(d->adapterStackPending, false) && stackingOrder(&uuids);
#ifdef ORG_KDE_PLASMA_WINDOW_MANAGEMENT_GET_STACKING_ORDER_SINCE_VERSION
  if (!d->pendingStack || !d->pendingReply.done) return false;
  org_kde_plasma_stacking_order_destroy(d->pendingStack);
  d->pendingStack = nullptr;
  uuids.swap(d->pendingOrder);
  return true;
#else
  (void)uuids;
  return false;
#endif
}

bool WindowMonitor::open(std::string *err) {
  return openOnDisplay(nullptr, err);
}

bool WindowMonitor::openOnDisplay(const char *display, std::string *err) {
  // A named display may be a nested compositor. Never reuse a session adapter there.
  const auto fallback = [&] {
    return !display && d->adapter.open();
  };
  d->dpy = wl_display_connect(display);
  if (!d->dpy) {
    if (fallback()) return true;
    std::string m = "no se pudo conectar al compositor Wayland (WAYLAND_DISPLAY no esta definido o no hay sesion grafica)";
    if (err) *err = m;
    err_ = m;
    return false;
  }
  d->registry = wl_display_get_registry(d->dpy);
  static const wl_registry_listener kRegistryListener = {&Impl::onGlobal, &Impl::onGlobalRemove};
  wl_registry_add_listener(d->registry, &kRegistryListener, d.get());
  wl_display_roundtrip(d->dpy);
  if (!d->mgr) {
    if (fallback()) return true;
    std::string m = d->err.empty() ? "el compositor no ofrece org_kde_plasma_window_management (esto es especifico de KWin/KDE)"
                                   : d->err;
    if (err) *err = m;
    err_ = m;
    return false;
  }
  wl_display_roundtrip(d->dpy); /* let the already open windows arrive */
  return true;
}

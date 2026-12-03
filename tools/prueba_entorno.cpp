/* prueba_entorno.cpp — entorno.h: given what can be seen of a desktop, what works. It does not look at this one: the
   lists are written by hand. gamescope's is what `wayland-info` gave inside gamescope 3.17 on 28 Nov; the others are what
   each case needs (a desktop with nothing from KDE and no layer shell, like GNOME; one with a layer shell and wlroots
   windows, like Sway).
   g++ -std=c++17 -O1 -Isrc tools/prueba_entorno.cpp -o /tmp/entorno && /tmp/entorno */
#include "entorno.h"

#include <cstdio>

static int fallos = 0;
#define MIRA(c, que)                                         \
  do {                                                       \
    const bool bien_ = (c);                                  \
    if (!bien_) ++fallos;                                    \
    std::printf("%s  %s\n", bien_ ? "bien " : "MAL  ", que); \
  } while (0)

static entorno::Estado de(const std::vector<entorno::Funcion> &f, const char *id) {
  for (const entorno::Funcion &x : f)
    if (x.id == id) return x.estado;
  return entorno::No;
}
static std::string detalle(const std::vector<entorno::Funcion> &f, const char *id) {
  for (const entorno::Funcion &x : f)
    if (x.id == id) return x.detalle;
  return "?";
}
static bool dice(const std::string &t, const char *que) { return t.find(que) != std::string::npos; }

int main() {
  using namespace entorno;
  const Visto kde = deTexto("KDE|wl_compositor,xdg_wm_base,zwlr_layer_shell_v1,org_kde_plasma_window_management@20,zkde_screencast_unstable_v1,"
                            "kde_output_management_v2,zwp_pointer_constraints_v1|org.kde.kglobalaccel,org.kde.StatusNotifierWatcher,"
                            "org.kde.klipper,org.freedesktop.portal.Desktop,org.freedesktop.Notifications|kscreen-doctor,notify-send");
  const std::vector<Funcion> fk = evalua(kde);
  bool todo = true;
  for (const Funcion &x : fk) todo = todo && x.estado == Si && x.detalle.empty();
  MIRA(servicioPuede(kde) && todo && resumen(fk) == "todo", "en KDE Plasma funciona todo y no hay nada que explicar");

  const Visto oldWindowApi = deTexto("LXQt:kwin_wayland|org_kde_plasma_window_management@12,zkde_screencast_unstable_v1||");
  const auto oldCapabilities = evalua(oldWindowApi);
  MIRA(!servicioPuede(oldWindowApi) && de(oldCapabilities, "servicio") == No &&
       dice(detalle(oldCapabilities, "servicio"), "version 13") && de(oldCapabilities, "captura") == Si,
       "KWin capture remains visible when the window management version is too old for the service");
  const Visto firstWindowApi = deTexto("LXQt:kwin_wayland|org_kde_plasma_window_management@13||");
  MIRA(servicioPuede(firstWindowApi) && !full3d(firstWindowApi),
       "the KWin service needs protocol version 13 independently of the shell name");

  const Visto gnome = deTexto("GNOME|wl_compositor,xdg_wm_base,zwp_pointer_constraints_v1|org.freedesktop.portal.Desktop,"
                              "org.freedesktop.Notifications,org.gnome.Shell|notify-send");
  const std::vector<Funcion> fg = evalua(gnome);
  MIRA(!servicioPuede(gnome) && de(fg, "servicio") == No && dice(detalle(fg, "servicio"), "No recognized Wayland window tracking protocol"),
       "the watcher reports that it recognizes no window interface");
  MIRA(de(fg, "captura") == No && dice(detalle(fg, "captura"), "ScreenCast window support is unverified"),
       "the desktop portal bus name does not establish window capture support");
  MIRA(de(fg, "capa") == No && de(fg, "cursor") == No, "sin layer-shell no hay tarjeta, pastilla ni panel");
  MIRA(de(fg, "atajos") == No && dice(detalle(fg, "atajos"), "GlobalShortcuts support is unverified"),
       "the desktop portal bus name does not establish global shortcut support");
  MIRA(de(fg, "visor") == Si && dice(detalle(fg, "visor"), "native mode manually") && de(fg, "modo") == AMedias,
       "manual Wayland viewing is available with the panel configured manually");
  MIRA(de(fg, "avisos") == AMedias && de(fg, "bandeja") == No && de(fg, "portapapeles") == No,
       "los avisos, por las notificaciones del escritorio; ni bandeja ni portapapeles");
  MIRA(resumen(fg) == "falta servicio, captura, full3d, capa, cursor, atajos, bandeja, portapapeles · a medias modo, avisos",
       "y el resumen en un renglon lo dice todo");

  const Visto sway = deTexto("sway|wl_compositor,xdg_wm_base,zwlr_layer_shell_v1,zwlr_foreign_toplevel_manager_v1,ext_foreign_toplevel_list_v1,"
                             "ext_image_copy_capture_manager_v1,zwlr_output_manager_v1|org.freedesktop.Notifications|wl-copy,notify-send");
  const std::vector<Funcion> fs = evalua(sway);
  MIRA(de(fs, "servicio") == No && dice(detalle(fs, "servicio"), "zwlr_foreign_toplevel_manager_v1"),
       "the advertised wlroots protocol is a candidate for a future window tracker");
  MIRA(!dice(detalle(fs, "captura"), "ext_image_copy_capture_manager_v1") && dice(detalle(fs, "modo"), "zwlr_output_manager_v1"),
       "a copy manager without a window source is insufficient for window capture");
  MIRA(de(fs, "capa") == Si && de(fs, "cursor") == AMedias && de(fs, "avisos") == Si && de(fs, "portapapeles") == Si,
       "con layer-shell hay capa y avisos; el cursor, sin medir fuera de KWin; wl-copy vale de portapapeles");

  const Visto cosmic = deTexto("COSMIC|wl_compositor,wl_shm,xdg_wm_base,zwlr_layer_shell_v1,ext_foreign_toplevel_list_v1,"
                               "zcosmic_toplevel_info_v1@3,ext_image_copy_capture_manager_v1,ext_foreign_toplevel_image_capture_source_manager_v1|"
                               "org.freedesktop.portal.Desktop|");
  const auto fc = evalua(cosmic);
  MIRA(de(fc, "servicio") == No && dice(detalle(fc, "servicio"), "zcosmic_toplevel_info_v1") && !full3d(cosmic),
       "COSMIC window state is an integration candidate for the watcher");
  MIRA(de(fc, "captura") == No && dice(detalle(fc, "captura"), "ext_image_copy_capture_manager_v1") &&
       dice(detalle(fc, "captura"), "ScreenCast window support is unverified"), "native window capture and the unprobed portal are independent candidates");
  Visto filtered = cosmic;
  filtered.globales.erase("ext_foreign_toplevel_list_v1");
  MIRA(!dice(detalle(evalua(filtered), "captura"), "ext_image_copy_capture_manager_v1"),
       "a window image source manager also needs a way to obtain foreign toplevel handles");
  const auto listOnly = evalua(deTexto("COSMIC|ext_foreign_toplevel_list_v1||"));
  MIRA(de(listOnly, "servicio") == No && dice(detalle(listOnly, "servicio"), "ext_foreign_toplevel_list_v1") &&
       !dice(detalle(listOnly, "servicio"), "zcosmic_toplevel_info_v1"), "the desktop name cannot supply missing window state");

  const Visto gs = deTexto("|gamescope_control,wl_compositor,wl_data_device_manager,wl_drm,wl_output,wl_seat,wl_shm,wp_presentation,"
                           "xdg_wm_base,zwlr_layer_shell_v1,zwp_linux_dmabuf_v1,zwp_pointer_constraints_v1||");
  const std::vector<Funcion> fgs = evalua(gs);
  MIRA(!servicioPuede(gs) && de(fgs, "capa") == Si && de(fgs, "captura") == No && !gs.busUsuario,
       "gamescope (lo medido): capa si, servicio y captura no");

  const Visto mezcla = deTexto("GNOME|wl_compositor,xdg_wm_base,zwlr_layer_shell_v1|org.kde.kglobalaccel|");
  const std::vector<Funcion> fm = evalua(mezcla);
  MIRA(de(fm, "atajos") == No && dice(detalle(fm, "atajos"), "needs KWin to receive key events"),
       "KGlobalAccel appearing on another compositor's bus does not enable shortcuts");

  /* (2.0) Full 3D mode: only where the compositor gives what it needs */
  const Visto oldKde = deTexto("KDE|wl_compositor,xdg_wm_base,zwlr_layer_shell_v1,org_kde_plasma_window_management@18,zkde_screencast_unstable_v1||");
  MIRA(full3d(kde) && de(fk, "full3d") == Si, "Full 3D mode, in KDE");
  MIRA(!full3d(gnome) && !full3d(sway) && !full3d(gs) && de(fg, "full3d") == No && dice(detalle(fs, "full3d"), "KDE"), "not in GNOME, Sway or gamescope, and it says why");
  MIRA(!full3d(oldKde) && dice(detalle(evalua(oldKde), "full3d"), "20"), "nor in a KDE that cannot leave a window out of the captures");
  MIRA(!full3d(deTexto("KDE|wl_compositor,org_kde_plasma_window_management@20,zkde_screencast_unstable_v1||")) && !full3d(deTexto("KDE|||")), "nor without a layer on top, nor in X11");

  const Visto nada = deTexto("");
  const std::vector<Funcion> fn = evalua(nada);
  bool ninguna = true;
  for (const Funcion &x : fn) ninguna = ninguna && (x.estado == No || x.id == "modo");
  MIRA(!nada.wayland && !nada.x11DisplaySet && !servicioPuede(nada) && ninguna && de(fn, "visor") == No,
       "without Wayland or DISPLAY there is no manual viewer route");

  const auto x11 = evalua(deTexto("GNOME||||:79"));
  MIRA(de(x11, "visor") == AMedias && dice(detalle(x11, "visor"), "reachable X server") &&
       dice(detalle(x11, "visor"), "OpenGL") && dice(detalle(x11, "visor"), "Vulkan"),
       "DISPLAY alone makes the manual viewer conditional on the X server and graphics support");
  MIRA(de(x11, "servicio") == No && de(x11, "capa") == No && de(x11, "captura") == No && de(x11, "full3d") == No,
       "an X11 display does not enable Wayland integrations");
  const auto both = evalua(deTexto("GNOME|wl_compositor,xdg_wm_base|||:79"));
  MIRA(de(both, "visor") == Si && dice(detalle(both, "visor"), "native mode manually"),
       "a native Wayland viewer takes precedence when Xwayland also sets DISPLAY");

  const std::string t = texto(gnome, fg);
  MIRA(dice(t, "escritorio: GNOME") && dice(t, "NO        Automatic 3D") && dice(t, "a medias  Los avisos") &&
       dice(t, "si        Manual 3D viewer (spatialhub play, spatialhub test)"),
       "the table includes the desktop, feature status and current manual viewer commands");
  std::printf("%s\n", fallos ? "HAY FALLOS" : "todo bien");
  return fallos ? 1 : 0;
}

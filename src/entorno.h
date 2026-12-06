/* entorno.h — (v1.18) what this desktop offers and what works on it.
   Rodolfo: «tambien prepara o revisa que tan bien corren en linux otros entornos de escritorio como gnome».
   OdysseyVK was made on KDE Plasma and several pieces speak protocols only KWin has. MEASURED on 28 Nov inside gamescope (a
   compositor that is not KWin): `serve` quit with «el compositor no ofrece org_kde_plasma_window_management» and systemd
   launched it again every 4 seconds, endlessly and telling the user nothing.
   Here, from what is seen of the desktop (the interfaces the compositor announces, the names on the user's bus and some
   programs), what works, what does not and what there is instead that could be used. It serves three things: the command
   `spatialhub environment`, which anyone can run on their desktop and paste; the service, which where it cannot work says so
   once and stays quiet; and the table in docs/ESCRITORIOS.md.
   The part here does not touch the system (tools/prueba_entorno.cpp); looking at it belongs to each platform:
   src/linux/entorno.cpp */
#pragma once

#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "wm.h"

namespace entorno {

struct Visto {
  std::string escritorio;            /* XDG_CURRENT_DESKTOP */
  bool wayland = false;              /* a Wayland compositor could be reached */
  bool busUsuario = false;           /* the user's bus could be opened */
  std::set<std::string> globales;    /* the interfaces the compositor announces */
  std::map<std::string, unsigned> versions;   /* (2.0) and the version of each one; without it, not known (0) */
  std::set<std::string> bus;         /* the names on the user's bus: owned or activatable */
  std::set<std::string> programas;   /* of those looked for, the ones in PATH */
  bool x11DisplaySet = false;        /* DISPLAY is nonempty. X11 connectivity is untested. */
};

enum Estado { Si, AMedias, No };
struct Funcion {
  std::string id, nombre;
  Estado estado;
  std::string detalle;   /* why not, or under which condition; empty if it just works */
};

/* what is seen of this desktop (src/linux/entorno.cpp) */
Visto mira();

inline bool tiene(const std::set<std::string> &s, const char *k) { return s.count(k) > 0; }

/* the service (turning 3D on by itself) needs to know which windows there are, and that is only done for KWin */
inline bool servicioPuede(const Visto &v) {
  const auto it = v.versions.find("org_kde_plasma_window_management");
  return v.wayland && it != v.versions.end() && it->second >= WindowMonitor::kMinimumKwinProtocolVersion;
}

/* (2.0) Full 3D mode (desk3d.h): the whole screen captured without our own window, which windows there are, where and in which order, and a
   layer on top that lets the mouse through. Today only KWin gives it, and from the version of its protocol that can leave a window out of the
   captures. Rodolfo: «considera excluir del full 3d mode todo entorno que no es kde si es que aun no lo soporta». It is told by what the
   compositor offers, not by the desktop's name: a KDE that is too old is left out too, and another desktop will come in when it is written */
constexpr unsigned kExcludeVersion = 20;
inline bool full3d(const Visto &v) {
  const auto it = v.versions.find("org_kde_plasma_window_management");
  return servicioPuede(v) && tiene(v.globales, "zkde_screencast_unstable_v1") && tiene(v.globales, "zwlr_layer_shell_v1") && it != v.versions.end() && it->second >= kExcludeVersion;
}

/* (1.98) the wallpapers and the screen savers: Plasma, and knowing where the windows are */
inline bool desktop(const Visto &v) { return servicioPuede(v) && tiene(v.globales, "zwlr_layer_shell_v1"); }

inline std::vector<Funcion> evalua(const Visto &v) {
  std::vector<Funcion> f;
  const auto &g = v.globales;
  const bool kwin = tiene(g, "org_kde_plasma_window_management");
  const bool capa = v.wayland && tiene(g, "zwlr_layer_shell_v1");
  const bool portal = tiene(v.bus, "org.freedesktop.portal.Desktop");

  {
    std::string d;
    const bool service = servicioPuede(v);
    if (kwin && !service) {
      d = "The service requires KWin window management protocol version " +
          std::to_string(WindowMonitor::kMinimumKwinProtocolVersion) + " or later.";
    } else if (!kwin) {
      d = "The service tracks windows through KWin's org_kde_plasma_window_management.";
      if (tiene(g, "zwlr_foreign_toplevel_manager_v1"))
        d += " A future window tracker could use the advertised zwlr_foreign_toplevel_manager_v1.";
      else if (tiene(g, "zcosmic_toplevel_info_v1"))
        d += " A future COSMIC tracker could read focus and fullscreen state from zcosmic_toplevel_info_v1.";
      else if (tiene(g, "ext_foreign_toplevel_list_v1"))
        d += " ext_foreign_toplevel_list_v1 identifies windows. The service also needs focus and fullscreen state.";
      else
        d += " No recognized Wayland window tracking protocol was advertised.";
    }
    f.push_back({"servicio", "Automatic 3D for fullscreen windows (service)", service ? Si : No, d});
  }
  {
    const bool si = v.wayland && tiene(g, "zkde_screencast_unstable_v1");
    std::string d;
    if (!si) {
      d = "SpatialHub captures windows through KWin's zkde_screencast_unstable_v1.";
      // Window capture needs a toplevel handle and its image source as well as the copy manager.
      if (tiene(g, "ext_image_copy_capture_manager_v1") &&
          tiene(g, "ext_foreign_toplevel_image_capture_source_manager_v1") && tiene(g, "ext_foreign_toplevel_list_v1"))
        d += " A future window capture adapter could use the advertised ext_image_copy_capture_manager_v1.";
      if (portal)
        d += " The desktop portal is listed on D-Bus. ScreenCast window support is unverified and portal capture is not implemented.";
    }
    f.push_back({"captura", "Window capture for 3D games and ShaderHub", si ? Si : No, d});
  }
  {
    const auto it = v.versions.find("org_kde_plasma_window_management");
    const bool old = kwin && tiene(g, "zkde_screencast_unstable_v1") && (it == v.versions.end() || it->second < kExcludeVersion);
    f.push_back({"full3d", "Full 3D mode (el escritorio en 3D)", full3d(v) ? Si : No,
                 full3d(v) ? "" : old ? "hace falta un KWin que deje fuera de las capturas a una ventana (org_kde_plasma_window_management 20)" : "solo esta hecho para KDE Plasma"});
  }
  f.push_back({"capa", "La tarjeta, la pastilla y el panel encima del juego", capa ? Si : No,
               capa ? "" : "este compositor no ofrece zwlr_layer_shell_v1: no hay como poner nada encima de un juego sin ser una ventana mas"});
  f.push_back({"cursor", "Usar el panel sin que el juego pierda el foco", !capa ? No : kwin ? Si : AMedias,
               !capa ? "va con la capa de encima"
                     : kwin ? "" : "sin medir fuera de KWin: depende de que el compositor suelte el cursor atrapado al pasar por una capa"});
  {
    /* KGlobalAccel gets the keys from KWin: its name being on the bus (KDE installed alongside, or a nested session) is
       not enough. MEASURED inside gamescope with Plasma's bus: the name was there and nobody gives it keys */
    const bool nombre = tiene(v.bus, "org.kde.kglobalaccel");
    const bool si = nombre && kwin;
    std::string d;
    if (!si) {
      d = nombre ? "KGlobalAccel is listed on D-Bus and needs KWin to receive key events." : "SpatialHub uses KGlobalAccel for global shortcuts.";
      if (portal) d += " The desktop portal is listed on D-Bus. GlobalShortcuts support is unverified and portal shortcuts are not implemented.";
    }
    f.push_back({"atajos", "Global shortcuts", si ? Si : No, d});
  }
  bool modo = false;
  {
    modo = tiene(v.programas, "kscreen-doctor") && tiene(g, "kde_output_management_v2");
    std::string d;
    if (!modo) {
      d = "a mano antes de entrar en 3D: 3840x2160, escala 1 y sin rotar (solo esta hecho con kscreen-doctor, de KDE)";
      if (tiene(g, "zwlr_output_manager_v1")) d += "; este compositor ofrece zwlr_output_manager_v1: se podria escribir";
    }
    f.push_back({"modo", "Poner el panel en su modo nativo al entrar en 3D", modo ? Si : AMedias, d});
  }
  {
    Estado state = No;
    std::string detail;
    if (v.wayland && tiene(g, "wl_compositor") && tiene(g, "xdg_wm_base")) {
      state = Si;
      if (!modo) detail = "Set the 3D panel to its native mode manually.";
    } else if (v.x11DisplaySet) {
      state = AMedias;
      detail = "DISPLAY is set. The viewer requires a reachable X server and GLFW with X11 support. "
               "spatialhub play hands files to the mpv player and the service. The default test pattern needs Vulkan presentation on that display.";
    } else {
      detail = "The viewer needs Wayland with wl_compositor and xdg_wm_base, or a working X11 display.";
    }
    f.push_back({"visor", "Manual 3D viewer (spatialhub play, spatialhub test)", state, detail});
  }
  {
    const bool otros = portal || tiene(v.bus, "org.freedesktop.Notifications") || tiene(v.programas, "notify-send");
    f.push_back({"avisos", "Los avisos", capa ? Si : otros ? AMedias : No,
                 capa ? "" : otros ? "sin la tarjeta propia: por las notificaciones del escritorio, que quedan debajo de un juego a pantalla completa"
                                   : "ni capa de encima ni notificaciones del escritorio"});
  }
  {
    /* (v1.62) the service puts it up: without the service there is none, even if the tray would take it */
    const bool hay = tiene(v.bus, "org.kde.StatusNotifierWatcher"), si = hay && servicioPuede(v);
    f.push_back({"bandeja", "El icono de la bandeja", si ? Si : No,
                 si ? "" : hay ? "lo pone el servicio, que aqui no arranca" : "no hay bandeja de StatusNotifierItem (en GNOME hace falta la extension AppIndicator)"});
  }
  {
    const bool si = tiene(v.bus, "org.kde.klipper") || tiene(v.programas, "wl-copy");
    f.push_back({"portapapeles", "Copiar y pegar en el panel", si ? Si : No, si ? "" : "ni Klipper (KDE) ni wl-copy (paquete wl-clipboard)"});
  }
  return f;
}

/* the table, for the command and for the service's log */
inline std::string texto(const Visto &v, const std::vector<Funcion> &f) {
  std::string t = "escritorio: " + (v.escritorio.empty() ? std::string("(sin XDG_CURRENT_DESKTOP)") : v.escritorio) +
                  " · Wayland: " + (v.wayland ? "si" : "NO") + " · bus del usuario: " + (v.busUsuario ? "si" : "NO") + "\n";
  for (const Funcion &x : f) {
    t += std::string("  ") + (x.estado == Si ? "si        " : x.estado == AMedias ? "a medias  " : "NO        ") + x.nombre + "\n";
    if (!x.detalle.empty()) t += "            " + x.detalle + "\n";
  }
  return t;
}

/* in one line: «todo», or what is missing and what half works (by its id) */
inline std::string resumen(const std::vector<Funcion> &f) {
  std::string no, medias;
  for (const Funcion &x : f) {
    if (x.estado == No) no += (no.empty() ? "" : ", ") + x.id;
    if (x.estado == AMedias) medias += (medias.empty() ? "" : ", ") + x.id;
  }
  if (no.empty() && medias.empty()) return "todo";
  std::string r;
  if (!no.empty()) r = "falta " + no;
  if (!medias.empty()) r += (r.empty() ? "" : " · ") + std::string("a medias ") + medias;
  return r;
}

/* Simulate a desktop with "DESKTOP|global,global|bus.name,other|program,program" and an optional fifth DISPLAY field. */
inline Visto deTexto(const std::string &t) {
  Visto v;
  std::vector<std::string> campo(1);
  for (char c : t) {
    if (c == '|') campo.emplace_back();
    else campo.back().push_back(c);
  }
  campo.resize(5);
  auto lista = [](const std::string &s, std::set<std::string> &a) {
    std::string p;
    for (size_t i = 0; i <= s.size(); i++) {
      if (i == s.size() || s[i] == ',' || s[i] == ' ') {
        if (!p.empty()) a.insert(p);
        p.clear();
      } else {
        p.push_back(s[i]);
      }
    }
  };
  v.escritorio = campo[0];
  lista(campo[1], v.globales);
  for (const std::string &g : std::set<std::string>(v.globales))   /* (2.0) «name@20»: with its version */
    if (const size_t a = g.find('@'); a != std::string::npos) {
      v.globales.erase(g);
      v.globales.insert(g.substr(0, a));
      v.versions[g.substr(0, a)] = (unsigned)std::strtoul(g.c_str() + a + 1, nullptr, 10);
    }
  lista(campo[2], v.bus);
  lista(campo[3], v.programas);
  v.x11DisplaySet = !campo[4].empty();
  v.wayland = !v.globales.empty();
  v.busUsuario = !v.bus.empty();
  return v;
}

}  // namespace entorno

/* bandeja.h — OdysseyVK's icon in the system tray (v1.03).

   It is a StatusNotifierItem (the protocol of KDE's tray and of almost every desktop's) over the session's D-Bus: the service puts it
   up while it runs. A click opens the settings panel; the middle click, its Games tab; the right click (v1.61, Noa3's PR #4) a menu
   (com.canonical.dbusmenu) with the current window's 3D, the videos by themselves, the panel and quitting the service. */
#pragma once
#include <functional>
#include <string>

struct sd_bus;
struct sd_bus_slot;

class Bandeja {
 public:
  Bandeja() = default;
  ~Bandeja();
  Bandeja(const Bandeja &) = delete;
  Bandeja &operator=(const Bandeja &) = delete;
  /* registers the icon; false if there is no bus or no tray that takes it (it can be tried again) */
  bool poner(std::string *err = nullptr);
  void quitar();
  bool puesta() const { return bus_ != nullptr; }
  /* what happens on a click: `clic` (the left one) and `medio` */
  void alPicar(std::function<void(const std::string &)> fn) { alPicar_ = std::move(fn); }
  /* the right click menu: `3d` (the current window's, the other way round), `videos` (videos and YouTube by themselves), `hub` (the panel)
     and `salir` (quit the service) */
  void alMenu(std::function<void(const std::string &)> fn) { alMenu_ = std::move(fn); }
  /* the state the menu paints when it opens: -1 = there is no viewer with 3D, 0 = the 3D is off, 1 = on; and whether the videos go by
     themselves */
  void alEstado3D(std::function<int()> fn) { estado3D_ = std::move(fn); }
  void alEstadoVideos(std::function<bool()> fn) { estadoVideos_ = std::move(fn); }
  int estado3DMenu() const { return estado3D_ ? estado3D_() : -1; }
  bool estadoVideosMenu() const { return estadoVideos_ ? estadoVideos_() : false; }
  /* for the service's loop: what arrives is attended to, without blocking */
  void atender();
  void picado(const std::string &como) { if (alPicar_) alPicar_(como); }
  void menuElegido(const std::string &como) { if (alMenu_) alMenu_(como); }
  /* the menu is not as it was: whoever shows it asks for it again */
  void menuChanged();
  void menuStates();   /* its two switches, as they are now */
  unsigned menuRevision() const { return menuRevision_; }

 private:
  sd_bus *bus_ = nullptr;
  sd_bus_slot *objeto_ = nullptr;
  sd_bus_slot *menuObjeto_ = nullptr;   /* the com.canonical.dbusmenu object */
  std::string nombre_;
  unsigned menuRevision_ = 1;
  std::function<void(const std::string &)> alPicar_;
  std::function<void(const std::string &)> alMenu_;
  std::function<int()> estado3D_;
  std::function<bool()> estadoVideos_;
};

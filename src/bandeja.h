/* bandeja.h — OdysseyVK's icon in the system tray (v1.03).

   It is a StatusNotifierItem (the protocol of KDE's trays and almost all desktops') over the session D-Bus: the service
   puts it while it runs. A click opens the settings panel; a middle click opens the panel on the Juegos tab. Without a menu
   of its own (the panel already has everything). */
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
  /* registers the icon; false if there is no bus or no tray to take it in (it can be retried) */
  bool poner(std::string *err = nullptr);
  void quitar();
  bool puesta() const { return bus_ != nullptr; }
  /* what happens on clicking: `clic` (left) and `medio` */
  void alPicar(std::function<void(const std::string &)> fn) { alPicar_ = std::move(fn); }
  /* for the service's loop: attend to what arrives without blocking */
  void atender();
  void picado(const std::string &como) { if (alPicar_) alPicar_(como); }

 private:
  sd_bus *bus_ = nullptr;
  sd_bus_slot *objeto_ = nullptr;
  std::string nombre_;
  std::function<void(const std::string &)> alPicar_;
};

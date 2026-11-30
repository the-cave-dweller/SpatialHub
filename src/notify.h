/* Notifications through the desktop portal (org.freedesktop.portal.Notification).
   The portal is used instead of talking to plasmashell directly so that it works on any desktop. Buttons whose name does
   not start with "app." come back to us through the ActionInvoked signal, so there is no need to register as a D-Bus
   application. */
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

struct sd_bus;
struct sd_bus_slot;

class Notifier {
public:
  Notifier() = default;
  ~Notifier();
  Notifier(const Notifier &) = delete;
  Notifier &operator=(const Notifier &) = delete;

  bool open(std::string *err = nullptr);
  bool available() const { return bus_ != nullptr; }
  unsigned version() const { return portalVersion_; }

  using ActionFn = std::function<void(const std::string &id, const std::string &action)>;
  void setOnAction(ActionFn fn);

  /* Buttons: (internal identifier, visible label). At most three look good. */
  bool send(const std::string &id, const std::string &title, const std::string &body,
            const std::vector<std::pair<std::string, std::string>> &buttons, std::string *err = nullptr);
  bool remove(const std::string &id);

  /* The ActionInvoked signal comes from outside; the D-Bus handler forwards it. */
  void dispatchAction(const std::string &id, const std::string &action);

  /* To integrate it in the service's poll() loop. */
  int fd() const;
  int process();
  void flush() const;

private:
  sd_bus *bus_ = nullptr;
  sd_bus_slot *match_ = nullptr;
  unsigned portalVersion_ = 0;
  ActionFn onAction_;
};

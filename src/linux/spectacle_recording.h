#pragma once

#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#ifdef HAVE_SDBUS
#include <systemd/sd-bus.h>
#endif

namespace uipresentation {
// Spectacle 6.8 creates a dedicated Active/SystemServices tray item during
// recording and drops it after export. The icon can be animated and its
// tooltip is localized. Neither one is a reliable recording indicator.
#ifdef HAVE_SDBUS
inline bool sameExecutable(sd_bus *bus, const char *service, const char *binary) {
  sd_bus_creds *creds = nullptr;
  if (sd_bus_get_name_creds(bus,service,SD_BUS_CREDS_PID | SD_BUS_CREDS_EUID,&creds)<0) return false;
  pid_t pid = -1;
  uid_t uid{};
  const bool own = sd_bus_creds_get_pid(creds,&pid)>=0 && pid>0 &&
                   sd_bus_creds_get_euid(creds,&uid)>=0 && uid==::geteuid();
  sd_bus_creds_unref(creds);
  struct stat expected{}, actual{};
  return own && ::stat(binary,&expected)==0 && ::stat(("/proc/"+std::to_string(pid)+"/exe").c_str(),&actual)==0 &&
         actual.st_dev==expected.st_dev && actual.st_ino==expected.st_ino;
}

inline bool trayRecording(sd_bus *bus, const char *binary = "/usr/bin/spectacle") {
  // A unique connection, separate from org.kde.Spectacle, owns the item.
  // Never activate an application, request a stream or inspect its media.
  char **items = nullptr;
  if (sd_bus_get_property_strv(bus,"org.kde.StatusNotifierWatcher","/StatusNotifierWatcher",
      "org.kde.StatusNotifierWatcher","RegisteredStatusNotifierItems",nullptr,&items)<0) return false;
  bool recording = false;
  for (char **entry=items; entry && *entry; ++entry) {
    if (!recording) {
      const std::string id(*entry);
      const auto path = id.find('/');
      if (path!=id.npos && id.substr(path)=="/StatusNotifierItem" && id.front()==':') {
        const auto service = id.substr(0,path);
        const auto is = [&](const char *property,const char *wanted) {
          char *value = nullptr;
          const bool ok = sd_bus_get_property_string(bus,service.c_str(),"/StatusNotifierItem",
              "org.kde.StatusNotifierItem",property,nullptr,&value)>=0 && value && std::string(value)==wanted;
          std::free(value);
          return ok;
        };
        recording = sameExecutable(bus,service.c_str(),binary) &&
                    is("Category","SystemServices") && is("Status","Active");
      }
    }
    std::free(*entry);
  }
  std::free(items);
  return recording;
}

class Spectacle {
  sd_bus *bus_ = nullptr;
public:
  Spectacle() = default;
  Spectacle(const Spectacle &)=delete;
  Spectacle &operator=(const Spectacle &)=delete;
  ~Spectacle() { sd_bus_flush_close_unref(bus_); }
  bool connect() {
    if (::access("/usr/bin/spectacle", X_OK) || sd_bus_open_user(&bus_)<0) return false;
    sd_bus_set_method_call_timeout(bus_,250000);
    return true;
  }
  bool recording() const { return trayRecording(bus_); }
};
#endif
} // namespace uipresentation

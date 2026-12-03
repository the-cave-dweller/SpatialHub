// Read-only session lock state for desktop media.
#pragma once

#if defined(__linux__) && defined(HAVE_SDBUS)
#include "bususuario.h"

#include <atomic>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <poll.h>
#include <sys/eventfd.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#endif

namespace screenlock {

class Watch {
public:
#if defined(__linux__) && defined(HAVE_SDBUS)
  Watch() : stopFd(eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)) {
    if (stopFd >= 0) worker = std::thread([this] { run(); });
    else blocked = false;
  }

  ~Watch() {
    if (stopFd < 0) return;
    const uint64_t stop = 1;
    while (::write(stopFd, &stop, sizeof(stop)) < 0 && errno == EINTR) {}
    worker.join();
    ::close(stopFd);
  }

  bool blocksPlayback() const { return blocked.load(); }
#else
  bool blocksPlayback() const { return false; }
#endif

  Watch(const Watch &) = delete;
  Watch &operator=(const Watch &) = delete;
#if !defined(__linux__) || !defined(HAVE_SDBUS)
  Watch() = default;
#endif

private:
#if defined(__linux__) && defined(HAVE_SDBUS)
  static constexpr char service[] = "org.freedesktop.ScreenSaver";
  static constexpr char path[] = "/ScreenSaver";
  std::atomic<bool> blocked{true};
  bool sawLocker = false;  // Owned by the observer thread.
  int stopFd;
  std::thread worker;

  struct Connection {
    Watch &watch;
    sd_bus *bus = nullptr;
    sd_bus_slot *pending = nullptr;

    ~Connection() {
      sd_bus_slot_unref(pending);
      sd_bus_unref(bus);
    }

    void apply(int active) {
      watch.sawLocker = true;
      watch.blocked = active != 0;
    }

    static int activeChanged(sd_bus_message *message, void *data, sd_bus_error *) {
      auto &self = *static_cast<Connection *>(data);
      int active = 0;
      if (sd_bus_message_read(message, "b", &active) > 0) {
        self.pending = sd_bus_slot_unref(self.pending);
        self.apply(active);
      }
      return 0;
    }

    static int initialState(sd_bus_message *message, void *data, sd_bus_error *) {
      auto &self = *static_cast<Connection *>(data);
      int active = 0;
      if (sd_bus_message_read(message, "b", &active) > 0) self.apply(active);
      else if (!self.watch.sawLocker &&
               (sd_bus_message_is_method_error(message, SD_BUS_ERROR_SERVICE_UNKNOWN) > 0 ||
                sd_bus_message_is_method_error(message, SD_BUS_ERROR_NAME_HAS_NO_OWNER) > 0 ||
                sd_bus_message_is_method_error(message, SD_BUS_ERROR_UNKNOWN_OBJECT) > 0 ||
                sd_bus_message_is_method_error(message, SD_BUS_ERROR_UNKNOWN_METHOD) > 0))
        self.watch.blocked = false;
      self.pending = sd_bus_slot_unref(self.pending);
      return 0;
    }

    void query(const char *owner) {
      pending = sd_bus_slot_unref(pending);
      sd_bus_message *message = nullptr;
      if (sd_bus_message_new_method_call(bus, &message, owner, path, service, "GetActive") >= 0 &&
          sd_bus_message_set_auto_start(message, 0) >= 0)
        sd_bus_call_async(bus, &pending, message, initialState, this, 1000000);
      sd_bus_message_unref(message);
    }

    static int ownerChanged(sd_bus_message *message, void *data, sd_bus_error *) {
      auto &self = *static_cast<Connection *>(data);
      const char *name = nullptr, *oldOwner = nullptr, *owner = nullptr;
      if (sd_bus_message_read(message, "sss", &name, &oldOwner, &owner) <= 0) return 0;
      self.watch.blocked = true;
      // Requery even when the name disappears so the initial no-locker case can settle.
      self.query(*owner ? owner : service);
      return 0;
    }

    bool open() {
      if (abrirBusUsuario(&bus) < 0 ||
          sd_bus_set_method_call_timeout(bus, 1000000) < 0 ||
          sd_bus_add_match(bus, nullptr, "type='signal',sender='org.freedesktop.ScreenSaver',path='/ScreenSaver',"
                          "interface='org.freedesktop.ScreenSaver',member='ActiveChanged'", activeChanged, this) < 0 ||
          sd_bus_add_match(bus, nullptr, "type='signal',sender='org.freedesktop.DBus',path='/org/freedesktop/DBus',"
                          "interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='org.freedesktop.ScreenSaver'", ownerChanged, this) < 0)
        return false;
      query(service);
      return true;
    }
  };

  static int busTimeout(sd_bus *bus) {
    uint64_t deadline = UINT64_MAX;
    if (sd_bus_get_timeout(bus, &deadline) < 0 || deadline == UINT64_MAX) return -1;
    timespec now{};
    ::clock_gettime(CLOCK_MONOTONIC, &now);
    const uint64_t current = uint64_t(now.tv_sec) * 1000000 + uint64_t(now.tv_nsec) / 1000;
    if (deadline <= current) return 0;
    const uint64_t ms = (deadline - current + 999) / 1000;
    return ms > INT_MAX ? INT_MAX : int(ms);
  }

  bool stopped(sd_bus *bus) const {
    pollfd fds[] = {{stopFd, POLLIN, 0}, {-1, 0, 0}};
    if (bus) fds[1] = {sd_bus_get_fd(bus), short(sd_bus_get_events(bus)), 0};
    int result;
    do result = ::poll(fds, bus ? 2 : 1, bus ? busTimeout(bus) : 1000);
    while (result < 0 && errno == EINTR);
    return result < 0 || (fds[0].revents & POLLIN);
  }

  void run() {
    for (;;) {
      {
        Connection connection{*this};
        if (connection.open()) {
          for (;;) {
            const int result = sd_bus_process(connection.bus, nullptr);
            if (result < 0) break;
            if (result == 0 && stopped(connection.bus)) return;
          }
        }
      }
      blocked = sawLocker;
      if (stopped(nullptr)) return;
    }
  }
#endif
};

}  // namespace screenlock

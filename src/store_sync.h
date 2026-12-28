#pragma once

#include "accounts.h"
#include "idioma.h"
#include "library_schedule.h"
#include "stores.h"
#include "util.h"
#include <array>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

// Disk scans and online account updates have independent clocks. In particular,
// a successful scan must never hide a failed network request.
namespace storesync {
inline std::string stamp(long long seconds) {
  if (seconds <= 0) return {};
  const auto time = static_cast<std::time_t>(seconds);
  std::tm local{};
#ifdef _WIN32
  if (localtime_s(&local,&time)) return {};
#else
  if (!localtime_r(&time,&local)) return {};
#endif
  char value[40]{};
  return std::strftime(value,sizeof(value),"%Y-%m-%d %H:%M",&local) ? value : "";
}

struct State {
  static constexpr int idle = -2;
  Schedule schedule;
  int selected = idle, pending = idle;
  bool online = false, connected = false, failed = false, running = false;
  long long updated = 0;
  std::array<long long,stores::kCount+1> scans{};
  std::array<double,accounts::kCount> starting{};
  std::array<bool,stores::kCount+1> read{};

  static std::filesystem::path file(int store) {
    const std::string name = std::string("library-scan-") + (store < 0 ? "all" : stores::info(store).key);
    return std::filesystem::u8path(rutaEstadoOdyssey(name.c_str()));
  }
  void invalidate() { selected = idle; online = running = false; }
  void select(int store) {
    if (store < -1 || store >= stores::kCount) store = -1;
    if (store == selected) return;
    selected = store;
    online = connected = failed = running = false;
    updated = 0;
    if (store >= stores::kEpic && store <= stores::kAmazon) {
      const auto a = store - stores::kEpic;
      const auto status = accounts::status(a);
      online = status.signedIn && accounts::available(a);
      if (online) {
        updated = status.updated;
        failed = !status.error.empty();
        running = status.refreshing;
        if (running) starting[a] = 0;
        return;
      }
    }
#ifndef _WIN32
    // All should not parse three large catalogues just to draw the button.
    if (store < 0) for (int a=0; a<accounts::kCount; ++a) {
      const auto status = accounts::status(a,false);
      if (!status.signedIn || !accounts::available(a)) continue;
      // The oldest complete account timestamp is the last common sync.
      if (!connected || status.updated < updated) updated = status.updated;
      connected = true;
      running |= status.refreshing;
      failed |= !status.error.empty();
      if (status.refreshing) starting[a] = 0;
    }
#endif
    if (connected) return;
    if (!read[store+1]) {
      read[store+1] = true;
      long long value = 0;
      if (std::ifstream(file(store)) >> value && value > 0 && value <= std::time(nullptr)) scans[store+1]=value;
    }
    updated = scans[store+1];
  }
  bool busy() const {
    if (pending != idle || running) return true;
    if (selected == -1) for (const auto deadline : starting) if (deadline > 0) return true;
    return online && starting[selected-stores::kEpic] > 0;
  }
  bool poll(double now) {
    bool changed = false;
    for (double &deadline : starting) {
      if (deadline > 0 && now >= deadline) { deadline = 0; changed = true; }
    }
    if (changed) invalidate();
    return changed;
  }
  // A local rescan never sends credentials or starts a login.
  enum class Request { None, Local, Account };
  Request start(double now) {
    if (selected == idle || busy()) return Request::None;
    if (online) {
      const int a = selected-stores::kEpic;
      const auto status = accounts::status(a);
      if (status.refreshing || !status.signedIn || !accounts::available(a)) {
        invalidate();
        return Request::None;
      }
      starting[a] = now + 2.5;  // Cover the interval before the worker creates its marker.
      accounts::startRefresh(a);
      return Request::Account;
    }
#ifndef _WIN32
    // Explicit All updates the shared index and only previously connected accounts.
    if (selected == -1) for (int a=0; a<accounts::kCount; ++a) {
      const auto status = accounts::status(a,false);
      if (!status.signedIn || status.refreshing || !accounts::available(a)) continue;
      starting[a] = now + 2.5;
      accounts::startRefresh(a);
    }
#endif
    pending = selected;
    return Request::Local;
  }
  bool startLocalIfDue(double now) {
    if (!schedule.localDue(now) || busy()) return false;
    pending = -1;
    return true;
  }
  void finishLocal() {
    if (pending == idle) return;
    const auto now = std::time(nullptr);
    const int target = pending;
    pending = idle;
    auto record = [&](int t) {
      scans[t+1] = now;
      read[t+1] = true;
      const auto path = file(t);
      auto temp = path;
      temp += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
      std::error_code ec;
      std::filesystem::create_directories(path.parent_path(),ec);
      if (ec) return;
      std::ofstream out(temp);
      out << now << '\n';
      out.close();
      if (out) std::filesystem::rename(temp,path,ec);
      if (!out || ec) std::filesystem::remove(temp,ec);
    };
    record(target);
    if (target < 0) for (int t=0; t<stores::kCount; ++t) record(t);
    invalidate();
  }
  template<class Panel> void describe(Panel &st) {
    st.storeSyncLabel.clear();
    st.storeSyncNote.clear();
    st.storeSyncBusy = false;
    if (st.pestana != 1 || !st.onDesktop || !st.marco || st.halves) return;
    select(st.storeView>=0 && size_t(st.storeView)<st.stores.size() ? st.stores[st.storeView].id : -1);
    st.storeSyncBusy = busy();
    st.storeSyncLabel = st.storeSyncBusy ? idioma::tr("Sincronizando…") : idioma::tr("Sincronizar librerías");
    const auto date = stamp(updated);
    if (!date.empty())
      st.storeSyncNote = idioma::trf(online || connected ? "Última sincronización · {}" : "Última lectura local · {}", {date});
    if (failed && !st.storeSyncBusy)
      st.storeSyncNote = std::string(idioma::tr("No se pudo sincronizar")) + (date.empty() ? "" : " · "+date);
  }
};
} // namespace storesync

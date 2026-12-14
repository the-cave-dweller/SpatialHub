/* panel_asks.h — what another process asks of an open settings panel (`spatialhub settings`): close, wake (the desktop's
   shortcut) or toggle (the bare launcher again). Linux sends it SIGTERM, SIGUSR1 and SIGUSR2; Windows has no such signals, so
   the open panel listens on three named events of the session, one per request and process (panel_ajustes.cpp,
   listenPanelAsks), and the viewer and the panel name them here alike (M8). */
#pragma once

#include <string>

#ifdef _WIN32
#include "plataforma.h"
#else
#include <signal.h>
#include <sys/types.h>
#endif

#ifdef _WIN32
enum PanelAsk { kPanelClose = 1, kPanelWake = 2, kPanelToggle = 3 };
inline std::string panelAskName(long pid, int ask) {
  return "spatialhub-panel-" + std::to_string(pid) + (ask == kPanelClose ? "-close" : ask == kPanelWake ? "-wake" : "-toggle");
}
/* false when the panel does not listen (it is not running, or is too old to) */
inline bool askPanel(long pid, int ask) { return plat::sendSignal(panelAskName(pid, ask)); }
#else
enum PanelAsk { kPanelClose = SIGTERM, kPanelWake = SIGUSR1, kPanelToggle = SIGUSR2 };
inline bool askPanel(long pid, int ask) { return ::kill((pid_t)pid, ask) == 0; }
#endif

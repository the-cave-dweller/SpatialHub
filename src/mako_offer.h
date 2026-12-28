#pragma once
// MAKO FG is an optional download. Only a user action can open this dialog.
#include "mako.h"
#include "util.h"
#include "vkui.h"

#include <cstdio>
#include <ctime>
#include <string>

namespace makooffer {

using Offer = Hud::State::MakoOffer;

/* the card as it comes out: the offer */
inline void start(Offer &o) {
  o = Offer{};
  o.on = true;
  o.layer = mako::instalado();
  o.megas = (mako::bytesGenerador() + 999999) / 1000000;
  o.total = mako::bytesGenerador();
}

/* the installation as the card shows it, from what `spatialhub mako install` notes (mako::leerInstalacion). `asked` = when
   this card started it (seconds since 1970): an end noted before that is an earlier one's. Returns whether it changed */
inline bool follow(Offer &o, const mako::Instalacion &in, long asked, long now) {
  const Offer before = o;
  if (in.enMarcha) {
    o.phase = Offer::Downloading, o.done = in.hecho;
    if (in.total > 0) o.total = in.total;
  } else if (in.hora >= asked && in.lista) {
    o.phase = Offer::Installed;
  } else if (in.hora >= asked && !in.error.empty()) {
    o.phase = Offer::Failed, o.error = in.error;
  } else if (now - asked > 15) {   /* in 15 s without a line of its own: it did not start (like the viewer's button) */
    o.phase = Offer::Failed, o.error = rutaEstadoOdyssey("mako-fg.log");
  }
  return o.phase != before.phase || o.done != before.done || o.error != before.error;
}

/* the main button (install, retry or, once installed, close) or the other one (skip, close). Returns whether the
   installation was started, so that the rows show it */
inline bool answer(Offer &o, bool main, long *asked) {
  if (!main || o.phase == Offer::Installed) {
    std::printf("[ajustes] MAKO FG offer: %s\n", o.phase == Offer::Offered || o.phase == Offer::Failed ? "skipped (it stays in Ajustes)" : "closed");
    std::fflush(stdout);
    o.on = false;
    return false;
  }
  if (o.phase == Offer::Downloading) return false;
  std::string err;
  if (!mako::lanzarInstalacion(&err)) {
    o.phase = Offer::Failed, o.error = err;
    std::printf("[ajustes] MAKO FG offer: the installation did not start: %s\n", err.c_str());
    std::fflush(stdout);
    return false;
  }
  *asked = (long)std::time(nullptr);
  o.phase = Offer::Downloading, o.done = 0, o.error.clear();
  std::printf("[ajustes] MAKO FG offer: installing MAKO FG %s (spatialhub mako install, %ld bytes to %s)\n", mako::kVersionGenerador,
              mako::bytesGenerador(), mako::carpetaGenerador().c_str());
  std::fflush(stdout);
  return true;
}

}  // namespace makooffer

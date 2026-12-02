#pragma once
/* mako_offer.h — (1.98) the offer of MAKO's pieces the first time the interface opens. Rodolfo: «La primera vez que se abra
   la interfaz pon un popup que ofrezca instalar los componentes de mako para las funciones de framegen y reescalado, solo un
   popup de una vez con un boton de saltar, comenta que si se salta la opción estará en las settings».

   What installs from here is MAKO FG (mako.h): the same `odysseyvk mako instalar` the FG tab's button starts, under HOME and
   without asking for the password. MAKO's layer (games' frame generation and upscaling) is a system package that asks for
   it, so the card only says so when it is missing: MAKO FG alone already generates frames in the videos.

   Once: the mark `mako-oferta` in the state folder is written as soon as the card comes out, whatever is answered. It does
   not come out with MAKO FG already there (MAKO's, OdysseyVK's or $MAKO_FG_HOST) or being installed, nor over a game or a 3D
   session: only on opening the interface on the desktop, the new panel (State::marco). If skipped, the same install stays
   in Ajustes → En los juegos → MAKO FG (the FG tab is grey on the desktop) and in the FG tab.
   ODYSSEYVK_MAKO_OFERTA=1 brings it out whatever there is (the tests), =0 never. */
#include "mako.h"
#include "util.h"
#include "vkui.h"

#include <cstdio>
#include <ctime>
#include <string>

namespace makooffer {

using Offer = Hud::State::MakoOffer;

inline std::string markPath() { return rutaEstadoOdyssey("mako-oferta"); }

/* not shown yet and there is something to install */
inline bool due() {
  if (const char *f = entornoOdyssey("ODYSSEYVK_MAKO_OFERTA"); f && *f) return f[0] != '0';
  if (fileExists(markPath())) return false;
  if (mako::generadorInstalado()) return false;
  return !mako::leerInstalacion().enMarcha;
}

inline void markShown() {
  const std::string path = markPath();
  if (FILE *f = std::fopen(path.c_str(), "we")) {
    std::fprintf(f, "# the offer of MAKO FG came out the first time the interface opened (mako_offer.h): it is not shown again\nhora = %ld\n",
                 (long)std::time(nullptr));
    std::fclose(f);
  }
}

/* the card as it comes out: the offer */
inline void start(Offer &o) {
  o = Offer{};
  o.on = true;
  o.layer = mako::instalado();
  o.megas = (mako::bytesGenerador() + 999999) / 1000000;
  o.total = mako::bytesGenerador();
}

/* the installation as the card shows it, from what `odysseyvk mako instalar` notes (mako::leerInstalacion). `asked` = when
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
  std::printf("[ajustes] MAKO FG offer: installing MAKO FG %s (odysseyvk mako instalar, %ld bytes to %s)\n", mako::kVersionGenerador,
              mako::bytesGenerador(), mako::carpetaGenerador().c_str());
  std::fflush(stdout);
  return true;
}

}  // namespace makooffer

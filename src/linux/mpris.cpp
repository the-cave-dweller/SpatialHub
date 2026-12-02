#include "mpris.h"
#include "bususuario.h"

#ifdef HAVE_SDBUS
#include "sdbus.h"

#include <cstring>
#include <vector>
#endif

#include <cstdio>

namespace {

const char kPlayerIface[] = "org.mpris.MediaPlayer2.Player";

#ifdef HAVE_SDBUS
/* A text property of a player ("" if it could not be read). */
std::string propiedad(sd_bus *bus, const char *nombre, const char *iface, const char *prop) {
  sd_bus_error error = SD_BUS_ERROR_NULL;
  sd_bus_message *reply = nullptr;
  std::string out;
  if (sd_bus_call_method(bus, nombre, "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "Get", &error,
                         &reply, "ss", iface, prop) >= 0) {
    const char *v = nullptr;
    if (sd_bus_message_read(reply, "v", "s", &v) >= 0 && v) out = v;
    sd_bus_message_unref(reply);
  }
  sd_bus_error_free(&error);
  return out;
}

std::string minusculas(std::string s) {
  for (char &c : s) {
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    if (c == '-' || c == '_') c = ' ';
  }
  return s;
}

/* A player's score. It used to keep the first one whose NAME had "chrom", "firefox"... and never let go: Electron apps
   (Claude's, Discord, VS Code) publish org.mpris.MediaPlayer2.chromium.instanceN and almost always say Stopped, so with
   the video in Firefox the watcher read "Stopped" from the wrong app and closed the 3D session after 4 s (v0.60, 25 Nov
   07:01). Now the Identity (Claude's is "Claude", Firefox's "Mozilla firefox") and the state are looked at, and the hint
   of the video's window rules if there is one. */
int puntos(sd_bus *bus, const char *nombre, const std::string &pista) {
  const std::string ident = minusculas(propiedad(bus, nombre, "org.mpris.MediaPlayer2", "Identity"));
  const std::string estado = propiedad(bus, nombre, "org.mpris.MediaPlayer2.Player", "PlaybackStatus");
  const std::string n = minusculas(nombre);
  int p = 0;
  if (!pista.empty() && (ident.find(pista) != std::string::npos || n.find(pista) != std::string::npos)) p += 8;
  static const char *navegadores[] = {"firefox", "zen", "chrome", "chromium", "brave", "epiphany",
                                      "midori",  "vivaldi", "opera", "edge"};
  for (const char *b : navegadores)
    if (ident.find(b) != std::string::npos) { p += 4; break; }
  if (estado == "Playing") p += 2;
  else if (estado == "Paused") p += 1;
  return p;
}
#endif

}  // namespace

Mpris::~Mpris() {
#ifdef HAVE_SDBUS
  if (bus_) sd_bus_flush_close_unref(bus_);
#endif
}

bool Mpris::open(std::string *err, uint64_t callTimeoutUs) {
#ifdef HAVE_SDBUS
  if (bus_) return refresh(err);
  int r = abrirBusUsuario(&bus_);
  if (r < 0) {
    if (err) *err = "no hay bus del usuario";
    bus_ = nullptr;
    return false;
  }
  if (callTimeoutUs) sd_bus_set_method_call_timeout(bus_, callTimeoutUs);
  return refresh(err);
#else
  (void)err;
  (void)callTimeoutUs;
  return false;
#endif
}

bool Mpris::refresh(std::string *err) {
#ifdef HAVE_SDBUS
  if (!bus_) {
    if (err) *err = "sin conexion al bus";
    return false;
  }
  sd_bus_error error = SD_BUS_ERROR_NULL;
  sd_bus_message *reply = nullptr;
  int r = sd_bus_call_method(bus_, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                             "ListNames", &error, &reply, nullptr);
  if (r < 0) {
    if (err) *err = error.message ? error.message : "no se pudo listar los nombres del bus";
    sd_bus_error_free(&error);
    return false;
  }
  sd_bus_error_free(&error);
  std::vector<std::string> nombres;
  if (sd_bus_message_enter_container(reply, 'a', "s") >= 0) {
    const char *n = nullptr;
    while (sd_bus_message_read(reply, "s", &n) > 0)
      if (n && std::strncmp(n, "org.mpris.MediaPlayer2.", 23) == 0) nombres.push_back(n);
    sd_bus_message_exit_container(reply);
  }
  sd_bus_message_unref(reply);
  const std::string pista = minusculas(pista_);
  std::string elegido;
  int mejor = -1;
  for (const std::string &n : nombres) {
    /* on a tie the one we already had stays, so as not to jump between them */
    const int p = puntos(bus_, n.c_str(), pista) * 2 + (n == name_ ? 1 : 0);
    if (p > mejor) {
      mejor = p;
      elegido = n;
    }
  }
  name_ = elegido;
  if (name_.empty() && err) *err = "no hay ningun reproductor MPRIS en sesion";
  return !name_.empty();
#else
  (void)err;
  return false;
#endif
}

bool Mpris::status(std::string *state, std::string *err) {
#ifdef HAVE_SDBUS
  if (state) state->clear();
  if (!bus_ || name_.empty()) {
    if (err) *err = "no hay reproductor MPRIS";
    return false;
  }
  sd_bus_error error = SD_BUS_ERROR_NULL;
  sd_bus_message *reply = nullptr;
  int r = sd_bus_call_method(bus_, name_.c_str(), "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties",
                             "Get", &error, &reply, "ss", kPlayerIface, "PlaybackStatus");
  if (r < 0) {
    if (err) *err = error.message ? error.message : "no se pudo leer el estado del reproductor";
    sd_bus_error_free(&error);
    return false;
  }
  sd_bus_error_free(&error);
  const char *v = nullptr;
  if (sd_bus_message_read(reply, "v", "s", &v) >= 0 && v && state) *state = v;
  sd_bus_message_unref(reply);
  return !state || !state->empty();
#else
  (void)state;
  (void)err;
  return false;
#endif
}

bool Mpris::titulo(std::string *t) {
  if (t) t->clear();
#ifdef HAVE_SDBUS
  if (!bus_ || name_.empty()) return false;
  sd_bus_error error = SD_BUS_ERROR_NULL;
  sd_bus_message *reply = nullptr;
  const int r = sd_bus_call_method(bus_, name_.c_str(), "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties",
                                   "Get", &error, &reply, "ss", kPlayerIface, "Metadata");
  sd_bus_error_free(&error);
  if (r < 0) return false;
  bool hay = false;
  /* a variant with a dictionary of variants: xesam:title is looked for and the rest is skipped */
  if (sd_bus_message_enter_container(reply, 'v', "a{sv}") >= 0 && sd_bus_message_enter_container(reply, 'a', "{sv}") >= 0) {
    while (!hay && sd_bus_message_enter_container(reply, 'e', "sv") > 0) {
      const char *clave = nullptr;
      if (sd_bus_message_read_basic(reply, 's', &clave) < 0) break;
      if (clave && std::string(clave) == "xesam:title") {
        const char *v = nullptr;
        if (sd_bus_message_read(reply, "v", "s", &v) >= 0 && v) {
          if (t) *t = v;
          hay = true;
        }
      } else if (sd_bus_message_skip(reply, "v") < 0) {
        break;
      }
      sd_bus_message_exit_container(reply);
    }
  }
  sd_bus_message_unref(reply);
  return hay;
#else
  return false;
#endif
}

bool Mpris::playPause(std::string *err) {
#ifdef HAVE_SDBUS
  if (!bus_ || name_.empty()) {
    if (err) *err = "no hay reproductor MPRIS";
    return false;
  }
  sd_bus_error error = SD_BUS_ERROR_NULL;
  sd_bus_message *reply = nullptr;
  int r = sd_bus_call_method(bus_, name_.c_str(), "/org/mpris/MediaPlayer2", kPlayerIface, "PlayPause", &error, &reply,
                             nullptr);
  sd_bus_message_unref(reply);
  if (r >= 0) {
    sd_bus_error_free(&error);
    return true;
  }
  sd_bus_error_free(&error);
  if (err) *err = error.message ? error.message : "el reproductor no acepta pausa/reproduccion";
  return false;
#else
  if (err) *err = "compilado sin soporte MPRIS";
  return false;
#endif
}

bool Mpris::resumeIfNeeded(std::string *err) {
  std::string st;
  if (!status(&st, err)) return false;
  if (st == "Playing") return false;             /* it was already running */
#ifdef HAVE_SDBUS
  /* Some players do not implement "Play"; if it fails, we try PlayPause. */
  sd_bus_error error = SD_BUS_ERROR_NULL;
  sd_bus_message *reply = nullptr;
  int r = sd_bus_call_method(bus_, name_.c_str(), "/org/mpris/MediaPlayer2", kPlayerIface, "Play", &error, &reply,
                             nullptr);
  sd_bus_message_unref(reply);
  sd_bus_error_free(&error);
  if (r >= 0) return true;
#endif
  return playPause(err);
}

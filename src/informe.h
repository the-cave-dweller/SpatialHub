/* informe.h — (v1.18) the bug report for GitHub.
   Rodolfo: «añade un boton de bug al fondo a la izquierda de la pantalla, que al presionarlo abra y mande los errores a
   nuestro github para arreglar si algo salio mal, que pida lo que deba pedir en descripcion, recuerda solo recolectar y
   guardar logs basicos e importantes».
   How it goes: the button opens a panel page that asks what happened, what was expected and how to repeat it, shows what is
   attached and opens the browser on the repository's «New issue» with everything already written. It is sent by the user
   with their account, after reading it: OdysseyVK sends nothing by itself nor keeps GitHub keys.
   What is attached, and nothing else:
     - OdysseyVK's version, the system (distribution, kernel, desktop and session type) and the graphics cards;
     - whether the 3D monitor, its lens, its scaler and its camera are there (yes or no, by their USB identifiers);
     - what the watcher says now (the `hub` file: session, mode, screen, network);
     - from this boot's service log, only the lines that tell something (failures, warnings, sessions that start and why
       they close), the last 30, cut to 200 letters, without the window's title and without repeating those that come in a
       row;
     - the crashes of OdysseyVK or gamescope in the last two days (when and which program, without the dump).
   Before leaving, everything goes through limpiar(): the home folder becomes «~», and the user's and the computer's names
   are out.
   Not included: serve.conf, the Steam lines, window titles, captures or dumps.
   A copy of each opened report stays in ~/.local/state/odysseyvk/informes (the last five).
   What does not read the computer is tested apart: tools/prueba_informe.cpp */
#pragma once

#include "monitor.h"
#include "service.h"
#include "supported_monitors.h"
#include "util.h"

#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace informe {

struct Datos {
  std::string que, esperaba, pasos;   /* what the user writes */
};

/* ---- what does not read the computer ---- */

inline std::string reemplazar(std::string s, const std::string &de, const std::string &a) {
  if (de.empty()) return s;
  for (size_t i = s.find(de); i != std::string::npos; i = s.find(de, i + a.size())) s.replace(i, de.size(), a);
  return s;
}

/* without the home folder, the user or the computer's name (a name of fewer than 3 letters is left alone: it would come
   out of the inside of other words) */
inline std::string limpiar(std::string s, const std::string &casa, const std::string &usuario, const std::string &equipo) {
  if (casa.size() > 1) s = reemplazar(s, casa, "~");
  /* the computer before the user: if its name carries the user's inside («torre-de-ana»), the other way round was left half
   done */
  if (equipo.size() >= 3) s = reemplazar(s, equipo, "equipo");
  if (usuario.size() >= 3) s = reemplazar(s, "/home/" + usuario, "~"), s = reemplazar(s, usuario, "usuario");
  return s;
}

/* from the service's log, the lines that tell something: at most `tope`, the last ones, each one cut to 200 */
inline std::vector<std::string> filtrarRegistro(const std::string &registro, size_t tope = 30) {
  static const char *kCuenta[] = {"error", "Error", "fall", "no se pudo", "No se pudo", "[serve] lanzando", "[serve] la sesion",
                                  "cerramos la sesion", "Xid", "DEVICE_LOST", "perdio la pantalla completa",
                                  "tarjeta de aviso", "no encontr", "se corto", "NO:"};
  std::vector<std::string> v;
  size_t i = 0;
  while (i < registro.size()) {
    const size_t f = std::min(registro.find('\n', i), registro.size());
    std::string l = registro.substr(i, f - i);
    i = f + 1;
    bool cuenta = false;
    for (const char *k : kCuenta) cuenta = cuenta || l.find(k) != std::string::npos;
    /* what comes every second does not belong in a report even if it says «error» (the tracking's is its measure, in
       pixels) */
    if (!cuenta || l.find("[rastreo]") != std::string::npos || l.find("[fps]") != std::string::npos) continue;
    /* MEASURED with Rodolfo's log: «[serve] lanzando 3D por zen | <el titulo del video> — Zen Browser» carried what he was
       watching. The window's title does not come out: it is cut at the bar */
    if (l.find("[serve] lanzando 3D") != std::string::npos)
      if (const size_t barra = l.find(" | "); barra != std::string::npos) l = l.substr(0, barra) + " | (título quitado)";
    /* the same thing in a row (a session that goes in and out in a loop) is counted, not repeated */
    if (!v.empty() && v.back().rfind(l, 0) == 0) {
      const size_t x = v.back().rfind(" (x");
      const int n = x != std::string::npos && x >= l.size() ? std::atoi(v.back().c_str() + x + 3) : 1;
      v.back() = l + " (x" + std::to_string(n + 1) + ")";
      continue;
    }
    if (l.size() > 200) {
      size_t c = 200;
      while (c > 0 && ((unsigned char)l[c] & 0xC0) == 0x80) c--;   /* without splitting a letter */
      l = l.substr(0, c) + "…";
    }
    v.push_back(l);
  }
  if (v.size() > tope) v.erase(v.begin(), v.end() - (ptrdiff_t)tope);
  return v;
}

/* the issue's text: the three questions with what was written and, below, what was collected */
inline std::string cuerpo(const Datos &d, const std::string &diagnostico) {
  auto o = [](const std::string &t) { return t.empty() ? std::string("_(sin escribir)_") : t; };
  return "### Qué pasó\n" + o(d.que) + "\n\n### Qué esperabas\n" + o(d.esperaba) + "\n\n### Cómo repetirlo\n" + o(d.pasos) +
         "\n\n### Lo que adjunta OdysseyVK\n```\n" + diagnostico + "```\n";
}

inline std::string titulo(const Datos &d) {
  std::string t = d.que.substr(0, d.que.find('\n'));
  if (t.size() > 80) {
    size_t c = 80;
    while (c > 0 && ((unsigned char)t[c] & 0xC0) == 0x80) c--;
    t = t.substr(0, c) + "…";
  }
  return t.empty() ? std::string("Informe de un error") : t;
}

inline std::string codificar(const std::string &s) {
  static const char *hex = "0123456789ABCDEF";
  std::string r;
  for (unsigned char c : s) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') r.push_back((char)c);
    else r.push_back('%'), r.push_back(hex[c >> 4]), r.push_back(hex[c & 15]);
  }
  return r;
}

/* the «New issue» address with the title and the body. GitHub cuts long addresses: if it does not fit in `tope`, lines are
   removed from the end of the log in the diagnosis (the computer's part comes first) and it is said */
inline std::string url(const std::string &repo, const Datos &d, std::string diagnostico, size_t tope = 7000) {
  const std::string base = repo + "/issues/new?title=" + codificar(titulo(d)) + "&body=";
  std::string u = base + codificar(cuerpo(d, diagnostico));
  bool cortado = false;
  while (u.size() > tope && !diagnostico.empty()) {
    const size_t fin = diagnostico.rfind('\n', diagnostico.size() >= 2 ? diagnostico.size() - 2 : 0);
    if (fin == std::string::npos) break;
    diagnostico.erase(fin + 1), cortado = true;
    u = base + codificar(cuerpo(d, diagnostico + "(recortado: el informe entero quedó copiado en el portapapeles)\n"));
  }
  (void)cortado;
  return u;
}

/* ---- what reads the computer ---- */

inline bool hayUsb(const char *fabricante, const char *producto) {
  std::error_code ec;
  for (const auto &e : std::filesystem::directory_iterator("/sys/bus/usb/devices", ec)) {
    std::string v, p;
    if (readSmallFile((e.path() / "idVendor").string(), v) && readSmallFile((e.path() / "idProduct").string(), p) &&
        strTrim(v) == fabricante && strTrim(p) == producto)
      return true;
  }
  return false;
}

inline std::string diagnostico() {
  std::string t;
  auto renglon = [&](const std::string &k, const std::string &v) { t += k + ": " + v + "\n"; };
#ifdef ODYSSEYVK_VERSION
  renglon("OdysseyVK", ODYSSEYVK_VERSION);
#endif
  {
    std::string os, nombre = "?";
    if (readSmallFile("/etc/os-release", os))
      if (const size_t i = os.find("PRETTY_NAME=\""); i != std::string::npos) nombre = os.substr(i + 13, os.find('"', i + 13) - i - 13);
    struct utsname un{};
    ::uname(&un);
    const char *esc = std::getenv("XDG_CURRENT_DESKTOP"), *ses = std::getenv("XDG_SESSION_TYPE");
    renglon("Sistema", nombre + " · " + un.release + " · " + (esc ? esc : "?") + " · " + (ses ? ses : "?"));
  }
  {
    std::string g;
    for (const monitor::Tarjeta &ta : monitor::leer().tarjetas) g += (g.empty() ? "" : " · ") + ta.nombre;
    std::string nv;
    if (readSmallFile("/proc/driver/nvidia/version", nv)) {   /* «... Kernel Module for x86_64  620.73.04  Release Build» */
      size_t i = nv.find("x86_64");
      if (i != std::string::npos) {
        i = nv.find_first_of("0123456789", i + 6);
        if (i != std::string::npos) g += " · NVIDIA " + nv.substr(i, nv.find_first_not_of("0123456789.", i) - i);
      }
    }
    renglon("Tarjetas", g.empty() ? "?" : g);
  }
  {
    bool scaler = false;
    std::error_code ec;
    for (const auto &e : std::filesystem::directory_iterator("/sys/class/scsi_generic", ec)) {
      std::string v;
      if (readSmallFile((e.path() / "device" / "vendor").string(), v) && v.find("GCREADER") != std::string::npos) scaler = true;
    }
    auto sn = [](bool b) { return std::string(b ? "sí" : "no"); };
    /* the confirmed monitors' as a plain yes; a candidate's says whose it is */
    std::string lens = "no", camera = "no";
    auto has = [](const supported::UsbId &u) { return hayUsb(u.text().substr(0, 4).c_str(), u.text().substr(5).c_str()); };
    for (const supported::Monitor &m : supported::all()) {
      const std::string whose = m.confirmed ? std::string() : std::string(" (") + m.name + ", candidato)";
      if (lens == "no" && has(m.lens)) lens = sn(true) + whose;
      for (const supported::UsbId &c : m.cameras)
        if (camera == "no" && has(c)) camera = sn(true) + whose;
    }
    renglon("Monitor 3D", "lente " + lens + " · scaler " + sn(scaler) + " · cámara " + camera);
  }
  {
    std::string hub;
    if (readSmallFile(rutaEstadoOdyssey("hub"), hub)) {
      t += "Vigilante:\n";
      size_t i = 0;
      while (i < hub.size()) {
        const size_t f = std::min(hub.find('\n', i), hub.size());
        const std::string l = hub.substr(i, f - i);
        if (!l.empty() && l[0] != '#') t += "  " + l + "\n";
        i = f + 1;
      }
    }
  }
  {
    std::string reg;
    runCapture(service::logCommand(1500).c_str(), reg);   /* (v1.95) the journal's or, without systemd, its own log */
    const std::vector<std::string> v = filtrarRegistro(reg);
    t += "Registro del servicio (" + std::to_string(v.size()) + " renglones):\n";
    for (const std::string &l : v) t += "  " + l + "\n";
  }
  {
    std::string cd;
    runCapture("coredumpctl list --since -2d --no-pager -q 2>/dev/null | grep -E 'odysseyvk|gamescope' | tail -5 | awk '{print $2, $3, $(NF-3), $(NF-1)}'", cd);
    if (!strTrim(cd).empty()) {
      t += "Caídas de los dos últimos días:\n";
      size_t i = 0;
      while (i < cd.size()) {
        const size_t f = std::min(cd.find('\n', i), cd.size());
        if (f > i) t += "  " + cd.substr(i, f - i) + "\n";
        i = f + 1;
      }
    }
  }
  const char *casa = std::getenv("HOME"), *usu = std::getenv("USER");
  char equipo[256] = "";
  ::gethostname(equipo, sizeof equipo - 1);
  return limpiar(t, casa ? casa : "", usu ? usu : "", equipo);
}

// Only prune our timestamped automatic files, never exports selected by the user.
inline void pruneReports() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const auto root = fs::path(rutaEstadoOdyssey("informes"));
  if (fs::is_symlink(root, ec)) return;
  const auto cutoff = fs::file_time_type::clock::now() - std::chrono::hours(24 * 7);
  for (const std::string prefix : {"informe-", "capture-"}) {
    std::vector<fs::path> files;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
      const auto &item = *it;
      const auto path = item.path();
      const auto name = path.stem().string();
      if (name.rfind(prefix, 0) != 0 || path.extension() != (prefix == "informe-" ? ".md" : ".txt") ||
          name.size() != prefix.size() + 15 || name[prefix.size() + 8] != '-' ||
          name.find_first_not_of("0123456789", prefix.size()) != prefix.size() + 8 ||
          name.find_first_not_of("0123456789", prefix.size() + 9) != std::string::npos ||
          !fs::is_regular_file(item.symlink_status(ec))) continue;
      const auto stamp = item.last_write_time(ec);
      if (ec) continue;
      if (stamp < cutoff) fs::remove(path, ec);
      else files.push_back(path);
    }
    std::sort(files.begin(), files.end());
    for (size_t k = 0; k + 5 < files.size(); ++k) fs::remove(files[k], ec);
  }
}

inline std::string guardar(const std::string &texto) {
  const std::string dir = rutaEstadoOdyssey("informes");
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  char cuando[32];
  const time_t ahora = std::time(nullptr);
  std::strftime(cuando, sizeof cuando, "%Y%m%d-%H%M%S", std::localtime(&ahora));
  const std::string ruta = dir + "/informe-" + cuando + ".md";
  FILE *f = std::fopen(ruta.c_str(), "we");
  if (!f) return {};
  std::fwrite(texto.data(), 1, texto.size(), f);
  std::fclose(f);
  pruneReports();
  return ruta;
}

}  // namespace informe

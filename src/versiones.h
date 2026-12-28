/* versiones.h — (v1.18) the previous versions kept on install (tools/versiones.sh), seen from the program:
   `spatialhub rollback` and the error report page list them with this. Rodolfo: «implementa un sistema de fallback
   que permita regresar hasta dos versiones si el programa funcionaba previo al error».
   The script lives in PREFIX/lib/odysseyvk/versiones.sh and what is kept in PREFIX/lib/odysseyvk/anteriores. The prefix is
   the running binary's (/usr/local), or ODYSSEYVK_PREFIJO in the tests. */
#pragma once

#include "util.h"

#include <unistd.h>

#include <cstdlib>
#include <string>
#include <vector>

namespace versiones {

struct Guardada {
  std::string carpeta, version, fecha;
  bool funcionaba = false;   /* there was a one-minute 3D session with it (the service notes it) */
};

inline std::string prefijo() {
  if (const char *p = std::getenv("ODYSSEYVK_PREFIJO"); p && *p) return p;
  char propio[512] = {0};
  const ssize_t n = ::readlink("/proc/self/exe", propio, sizeof propio - 1);
  const std::string bin = n > 0 ? std::string(propio, (size_t)n) : std::string("/usr/local/bin/spatialhub");
  const std::string bindir = bin.substr(0, bin.rfind('/'));
  return bindir.substr(0, bindir.rfind('/'));
}
inline std::string guion() { return prefijo() + "/lib/odysseyvk/versiones.sh"; }
inline std::string comillas(const std::string &s) {
  std::string r = "'";
  for (char c : s) r += c == '\'' ? std::string("'\\''") : std::string(1, c);
  return r + "'";
}

/* the ones kept, newest first (two at most) */
inline std::vector<Guardada> lista() {
  std::vector<Guardada> v;
  std::string t;
  if (::access(guion().c_str(), R_OK) != 0) return v;
  runCapture("sh " + comillas(guion()) + " lista " + comillas(prefijo()) + " 2>/dev/null", t);
  size_t i = 0;
  while (i < t.size()) {
    const size_t f = std::min(t.find('\n', i), t.size());
    const std::string l = t.substr(i, f - i);
    i = f + 1;
    const size_t a = l.find('|'), b = a == std::string::npos ? a : l.find('|', a + 1), c = b == std::string::npos ? b : l.find('|', b + 1);
    if (c == std::string::npos) continue;
    v.push_back({l.substr(0, a), l.substr(a + 1, b - a - 1), l.substr(b + 1, c - b - 1), l.substr(c + 1) == "si"});
  }
  return v;
}

/* Notes that the installed binary worked (the service, after a one-minute 3D session): one line per binary in `ruta`,
   with its checksum (`cksum`, the same one install.sh looks at). The checksum and not the version number: many binaries
   come out of 1.18, and one of them working says nothing about the next. The last 20 lines are kept */
inline void apuntarFuncionaba(const std::string &ruta) {
  std::string suma;
  const std::string bin = prefijo() + "/bin/";
  const std::string current = bin + "spatialhub";
  const std::string executable = ::access(current.c_str(), R_OK) == 0 ? current : bin + "odysseyvk";
  runCapture("cksum < " + comillas(executable) + " 2>/dev/null", suma);
  while (!suma.empty() && (suma.back() == '\n' || suma.back() == ' ')) suma.pop_back();
  if (suma.empty()) return;
  std::string t;
  readSmallFile(ruta, t);
  if (("\n" + t).find("\n" + suma + "\n") != std::string::npos) return;
  t += suma + "\n";
  size_t renglones = 0;
  for (char c : t) renglones += c == '\n';
  for (; renglones > 20; renglones--) t.erase(0, t.find('\n') + 1);
  if (FILE *f = std::fopen(ruta.c_str(), "we")) {
    std::fwrite(t.data(), 1, t.size(), f);
    std::fclose(f);
  }
}

}  // namespace versiones

#pragma once
/* fgauto.h — (v1.18) MAKO frame generation's flow scale and performance mode, tried automatically.
   Rodolfo: «en el de mako solo pregunte la cifra de multiplicacion, el resto de los valores se prueban solos y se
   almacenan en un perfil automaticamente en el fondo» and «que si se considere la calidad al definir el valor de flujo».

   What the user picks in the FPS box menu is the multiplier. With it, the viewer tries the combinations of `flow_scale` and
   `performance_mode` one after another in the running game (each takes effect live: MAKO re-reads its conf.toml), measures
   the frames MAKO outputs with each one (the layer's counter: real + generated) and keeps the HIGHEST QUALITY one that
   does not cost frames, not the fastest. The choice goes into the game's MAKO profile (what MAKO uses) and is noted in
   ~/.config/odysseyvk/fg-auto.conf, so it is not tried again the next time that multiplier is picked in that game
   (clicking the multiplier already selected tries it again).

   Quality order: without performance mode before with it (it is another model, lighter and worse), and within each one,
   more flow before less (the flow scale is the resolution at which motion is computed).
   The rule (elegir): `mejor` = the most any of them output; 95 % of that is enough, or 97 % of the monitor's Hz if that is
   less (anything beyond is not seen). Of those without performance mode, the one with the most flow that is enough.
   Performance mode only if it outputs over 10 % more than the best without it: otherwise, the one with the most flow
   within 5 % of the best without it. And performance mode is only tried at all if the monitor's Hz were not reached
   without it (hacenFaltaMas).
   Here, only what touches neither MAKO nor the viewer, so it can be tested alone: tools/prueba_fgauto.cpp */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace fgauto {

struct Candidato {
  int flujo = 85;            /* % */
  bool rendimiento = false;
};
struct Medida {
  Candidato c;
  double salida = 0.0;       /* frames per second coming out of MAKO (real + generated) */
};

/* the two batches, each from highest to lowest quality */
inline std::vector<Candidato> primeros() { return {{100, false}, {85, false}, {75, false}, {50, false}}; }
inline std::vector<Candidato> segundos() { return {{100, true}, {75, true}, {50, true}}; }

/* how long a combination must settle before it is measured, and how many readings (one per second) are averaged */
constexpr double kAsiento = 1.8;
constexpr int kLecturas = 3;

/* after the first batch: performance mode has to be tried too (none reached the monitor's Hz) */
inline bool hacenFaltaMas(const std::vector<Medida> &m, double hz) {
  if (!(hz > 0.0)) return false;   /* with unknown Hz there is nothing to reach: quality rules */
  for (const Medida &x : m)
    if (x.salida >= 0.97 * hz) return false;
  return true;
}

/* the chosen one (its index in `m`), or -1 if no measurement is usable */
inline int elegir(const std::vector<Medida> &m, double hz) {
  double mejor = 0.0, mejorSin = 0.0, mejorCon = 0.0;
  for (const Medida &x : m) {
    mejor = std::max(mejor, x.salida);
    (x.c.rendimiento ? mejorCon : mejorSin) = std::max(x.c.rendimiento ? mejorCon : mejorSin, x.salida);
  }
  if (!(mejor > 1.0)) return -1;
  const bool usaRendimiento = mejorCon > 1.10 * mejorSin;
  const double referencia = usaRendimiento ? mejor : mejorSin;
  double basta = 0.95 * referencia;
  if (hz > 0.0) basta = std::min(basta, 0.97 * hz);
  /* in quality order: without performance mode and from most to least flow; then with it */
  int elegida = -1;
  auto mejorQue = [&](int a, int b) {   /* a is of higher quality than b */
    if (b < 0) return true;
    if (m[(size_t)a].c.rendimiento != m[(size_t)b].c.rendimiento) return !m[(size_t)a].c.rendimiento;
    return m[(size_t)a].c.flujo > m[(size_t)b].c.flujo;
  };
  for (int i = 0; i < (int)m.size(); i++) {
    if (m[(size_t)i].c.rendimiento && !usaRendimiento) continue;
    if (m[(size_t)i].salida < basta) continue;
    if (mejorQue(i, elegida)) elegida = i;
  }
  return elegida;
}

/* ---- the test, step by step (the viewer runs it in its loop; here without MAKO, for tools/prueba_fgauto.cpp) ----
   empezar() returns the first combination to apply; paso() is called on every pass with what MAKO outputs now and says
   whether to wait, apply the next one (`c`), or that it finished (`c` = the chosen one). SinMedida: it finished without
   being able to measure */
struct Prueba {
  enum Que { Esperar, Poner, Acabada, SinMedida };
  bool activa = false;
  std::vector<Candidato> cola;
  size_t i = 0;
  std::vector<Medida> hechas;
  bool segunda = false;
  double tPuesto = 0.0, tLectura = 0.0, suma = 0.0;
  int n = 0;

  Candidato empezar(double now) {
    *this = Prueba{};
    activa = true, cola = primeros(), tPuesto = now;
    return cola[0];
  }
  Que paso(double now, double salida, double hz, Candidato *c) {
    if (!activa) return Esperar;
    if (now - tPuesto < kAsiento || now - tLectura < 1.0) return Esperar;
    tLectura = now, suma += salida, n++;
    if (n < kLecturas) return Esperar;
    hechas.push_back({cola[i], suma / (double)n});
    i++, suma = 0.0, n = 0;
    if (i >= cola.size() && !segunda && hacenFaltaMas(hechas, hz)) {
      segunda = true;
      for (const Candidato &x : segundos()) cola.push_back(x);
    }
    if (i < cola.size()) {
      tPuesto = now;
      if (c) *c = cola[i];
      return Poner;
    }
    activa = false;
    const int e = elegir(hechas, hz);
    if (e < 0) return SinMedida;
    if (c) *c = hechas[(size_t)e].c;
    return Acabada;
  }
};

/* ---- the notes: one line «exe|model|xN = flow performance» per combination already tried ---- */
inline std::string clave(const std::string &exe, int modelo, int multiplicador) {
  return exe + "|" + (modelo == 0 ? "lsfg" : "mako-fg") + "|x" + std::to_string(multiplicador);
}
inline std::map<std::string, Candidato> leerTodo(const std::string &ruta) {
  std::map<std::string, Candidato> r;
  std::ifstream f(ruta);
  std::string l;
  while (std::getline(f, l)) {
    if (l.empty() || l[0] == '#') continue;
    const size_t ig = l.rfind(" = ");
    if (ig == std::string::npos) continue;
    int flujo = 0, rend = 0;
    if (std::sscanf(l.c_str() + ig + 3, "%d %d", &flujo, &rend) != 2 || flujo < 25 || flujo > 100) continue;
    r[l.substr(0, ig)] = {flujo, rend != 0};
  }
  return r;
}
inline bool leer(const std::string &ruta, const std::string &k, Candidato *c) {
  const std::map<std::string, Candidato> t = leerTodo(ruta);
  const auto it = t.find(k);
  if (it == t.end()) return false;
  if (c) *c = it->second;
  return true;
}
inline bool guardar(const std::string &ruta, const std::string &k, const Candidato &c) {
  std::map<std::string, Candidato> t = leerTodo(ruta);
  t[k] = c;
  const std::string tmp = ruta + ".nuevo";
  {
    std::ofstream o(tmp, std::ios::trunc);
    if (!o) return false;
    o << "# OdysseyVK: el flujo y el modo rendimiento de la generacion de cuadros que el visor probo solo, por juego,\n"
         "# modelo y multiplicador (exe|modelo|xN = flujo% rendimiento). Borrar una linea la vuelve a probar\n";
    for (const auto &[kk, v] : t) o << kk << " = " << v.flujo << " " << (v.rendimiento ? 1 : 0) << "\n";
    if (!o) return false;
  }
  return std::rename(tmp.c_str(), ruta.c_str()) == 0;
}

}  // namespace fgauto

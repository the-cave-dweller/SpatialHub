#pragma once
/* (v1.17; a file of its own since 1.38, for the panel's preview) The FPS box's rows with what is watched: each chosen card
   (its usage and, if asked for, temperature, memory and power), the processor, the system memory and the game's frame
   time. */
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "idioma.h"
#include "monitor.h"
#include "vkui.h"

inline std::vector<Hud::State::FilaMonitor> filasMonitor(const monitor::Lectura &l, const std::set<std::string> &el,
                                                         float fpsJuego) {
  auto num = [](double v, int dec) {
    char b[32];
    std::snprintf(b, sizeof b, "%.*f", dec, v);
    std::string s = b;
    for (char &c : s)
      if (c == '.') c = idioma::decimal();
    return s;
  };
  const std::string nada = "—";
  std::vector<Hud::State::FilaMonitor> f;
  for (const monitor::Tarjeta &t : l.tarjetas) {
    if (!el.count(t.clave)) continue;
    Hud::State::FilaMonitor r;
    r.rotulo = t.nombre;
    r.valores.push_back({t.uso >= 0 ? std::to_string(t.uso) : nada, "%"});
    if (el.count(monitor::kTemp)) r.valores.push_back({t.tempC >= 0.0 ? num(t.tempC, 0) : nada, "°C"});
    if (el.count(monitor::kVram)) r.valores.push_back({t.usadaMiB >= 0 ? num(t.usadaMiB / 1024.0, 1) : nada, "GB"});
    if (el.count(monitor::kVatios)) r.valores.push_back({t.vatios >= 0.0 ? num(t.vatios, 0) : nada, "W"});
    f.push_back(r);
  }
  if (el.count(monitor::kCpu) || el.count(monitor::kCpuTemp)) {
    Hud::State::FilaMonitor r;
    r.rotulo = "CPU";
    if (el.count(monitor::kCpu)) r.valores.push_back({l.cpu >= 0.0 ? num(l.cpu, 0) : nada, "%"});
    if (el.count(monitor::kCpuTemp)) r.valores.push_back({l.cpuTempC >= 0.0 ? num(l.cpuTempC, 0) : nada, "°C"});
    f.push_back(r);
  }
  if (el.count(monitor::kRam)) {
    Hud::State::FilaMonitor r;
    r.rotulo = "RAM";
    r.valores.push_back({l.ramUsadaMiB >= 0 ? num(l.ramUsadaMiB / 1024.0, 1) : nada, "GB"});
    f.push_back(r);
  }
  if (el.count(monitor::kMs) && fpsJuego > 0.5f) {
    Hud::State::FilaMonitor r;
    r.rotulo = idioma::tr("Cuadro");
    r.valores.push_back({num(1000.0 / fpsJuego, 1), "ms"});
    f.push_back(r);
  }
  return f;
}

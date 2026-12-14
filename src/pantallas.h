/* pantallas.h — (v1.18) the connected displays and which of them does 3D.
   Rodolfo: «nuevo major change, sistema de displays, que en el tope vkodyssey detecte y muestre enlistados los display,
   que si no son 3d (la mayoria) deshabilite en ellos cualquier cosa relacionada al 3d y que funcione como gestor
   independiente de shader y juegos, que en casos donde no halla un monitor 3d sea la pestaña por defecto, tambien analiza
   si monitores 3d como el acer spatialabs o el de sony pueden tener su modo 3d».
   They are read from the kernel (/sys/class/drm/cardN-CONNECTOR: `status` and `edid`), without the compositor: it works in
   the panel, in the service and on the command line. From each EDID, the maker (the three PNP letters), the monitor's name
   (descriptor 0xFC) and its native resolution (the first detailed timing).
   The classes (which monitor is which: the table of supported_monitors.h):
     Con3D       the confirmed ones, today the Odyssey 3D (SAM · «Odyssey G90XF»): what OdysseyVK knows how to put in 3D; and
                 a candidate of the table if the user asked to try its 3D (`probar_3d = si`, `trial`);
     Candidata   a glasses-free 3D monitor not supported yet (Acer SpatialLabs, Sony Spatial Reality Display): it is said,
                 and it is treated as a normal display;
     Normal      the others: nothing of the 3D.
   MEASURED on Rodolfo's computer on 28 Nov: card2-DP-4 = SAM 7860 «Odyssey G90XF» 3840x2160 (EDID of 384 bytes) and
   card0-DP-7 = SUN «X7149A» 1600x1200; and over USB the lens board is 354b:0116 «Dimenco BV SR Lens Switch Board»: the
   Odyssey 3D carries Dimenco's SR platform, the same as the Acer SpatialLabs ones (see CAMBIOS.md). To test it without
   monitors: ODYSSEYVK_PANTALLAS_PRUEBA="DP-4|SAM|Odyssey G90XF|3840x2160;HDMI-A-1|GSM|LG ULTRAGEAR|2560x1440" (or empty:
   none; a fifth field is the product code in hex: «DP-1|ACR||3840x2160|0002»), and tools/prueba_pantallas.cpp */
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "supported_monitors.h"

namespace pantallas {

enum Clase { Normal = 0, Con3D = 1, Candidata = 2 };

struct Pantalla {
  std::string conector;     /* DP-4 */
  std::string fabricante;   /* SAM */
  std::string nombre;       /* Odyssey G90XF */
  int ancho = 0, alto = 0;  /* the native resolution */
  unsigned producto = 0;    /* the EDID's product code */
  Clase clase = Normal;
  /* (v1.18) how it declares its 3D in the EDID (see estereoDeEdid), and the whole EDID, for the «port the 3D» report */
  std::vector<std::string> estereo;
  std::string edid;
  bool forzada = false;     /* it does 3D, but it was asked to be treated as a normal one (`sin_3d = si`) */
  const supported::Monitor *row = nullptr;   /* its row of the table, if it has one */
  bool trial = false;       /* a candidate whose 3D the user asked to try (`probar_3d = si`) */
  double edidPitch = 0.0;   /* pixel pitch in cm by the size the EDID declares, which is rounded; 0 = it does not say */
  std::string rotulo() const {
    return conector + (nombre.empty() ? (fabricante.empty() ? std::string() : " · " + fabricante) : " · " + nombre);
  }
};

inline std::string minusculas(std::string s) {
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

inline bool digitalFlatPanelForBeam(const Pantalla &p) {
  // A digital adapter can retain the tube's model name while advertising a digital input.
  const std::string name = minusculas(p.nombre);
  if (name == "x7149a" || name.find("crt") != std::string::npos ||
      name.find("trinitron") != std::string::npos || name.find("diamondtron") != std::string::npos)
    return false;
  return p.edid.size() >= 128 && (static_cast<unsigned char>(p.edid[20]) & 0x80) != 0;
}

/* which class of display it is, by its maker, its name and its product code (`producto` < 0 = not known): its row of the table,
   and besides those, the 3D monitors that are known but have no row */
inline Clase clasifica(const std::string &fabricante, const std::string &nombre, int producto = -1) {
  if (const supported::Monitor *m = supported::byEdid(fabricante, nombre, producto)) return m->confirmed ? Con3D : Candidata;
  const std::string n = minusculas(nombre);
  auto tiene = [&](const char *t) { return n.find(t) != std::string::npos; };
  if (tiene("spatiallabs") || tiene("asv15")) return Candidata;   /* Acer SpatialLabs View, the 15.6" one */
  if (tiene("elf-sr")) return Candidata;                          /* Sony Spatial Reality Display */
  return Normal;
}

/* (v1.18) How a monitor that does 3D says so, read from its EDID (Rodolfo: «consider to also log the way this monitors
  handle 3d so we can bring new support as they are usually not 3d lens free 3d»). Almost none has a lens like the Odyssey:
  those with glasses declare it in three places:
    - the base block's detailed timing (byte 17, bits 6, 5 and 0): field sequential, interleaved or side by side;
    - the HDMI block of the CTA-861 extension (OUI 00-0C-03): `3D_present` and the formats (frame packing, top and bottom,
      half side by side);
    - DisplayID's «Stereo Display Interface» block (0x10 in 1.x, 0x27 in 2.0), with its method.
  The Odyssey 3D declares none of that (MEASURED: its CTA extension carries FreeSync and its DisplayID the timings): its 3D
  goes over USB (Dimenco's lens board), and that is looked at apart */
inline std::vector<std::string> estereoDeEdid(const std::string &edid) {
  std::vector<std::string> v;
  auto pon = [&](const std::string &t) {
    if (std::find(v.begin(), v.end(), t) == v.end()) v.push_back(t);
  };
  if (edid.size() < 128) return v;
  const unsigned char *e = (const unsigned char *)edid.data();
  for (int o : {54, 72, 90, 108}) {
    const unsigned char *b = e + o;
    if (!(b[0] | b[1])) continue;
    const int modo = ((b[17] >> 5) & 3) * 2 + (b[17] & 1);   /* bits 6, 5 and 0 */
    static const char *nombres[8] = {nullptr, nullptr, "EDID: campo secuencial, derecha con la sincronia", "EDID: entrelazado de 2 vias, derecha en las pares",
                                     "EDID: campo secuencial, izquierda con la sincronia", "EDID: entrelazado de 2 vias, izquierda en las pares",
                                     "EDID: entrelazado de 4 vias", "EDID: lado a lado entrelazado"};
    if (nombres[modo]) pon(nombres[modo]);
  }
  for (size_t k = 1; k * 128 + 128 <= edid.size(); k++) {
    const unsigned char *b = e + k * 128;
    if (b[0] == 0x02) {   /* CTA-861 */
      const int fin = std::min<int>(b[2], 127);
      for (int i = 4; i < fin;) {
        const int tipo = b[i] >> 5, n = b[i] & 31;
        if (i + 1 + n > 127) break;
        if (tipo == 3 && n >= 8 && b[i + 1] == 0x03 && b[i + 2] == 0x0C && b[i + 3] == 0x00) {   /* the HDMI block */
          const unsigned char *h = b + i + 1;   /* h[0..2] OUI, h[3..4] address, h[5] flags, h[6] TMDS, h[7] latencies and video */
          int j = 8;
          if (n > 7 && (h[7] & 0x20)) {   /* HDMI_Video_present */
            if (h[7] & 0x80) j += 2;
            if (h[7] & 0x40) j += 2;
            if (j < n && (h[j] & 0x80)) {
              pon("HDMI: 3D presente (3D_present)");
              const int multi = (h[j] >> 5) & 3;
              const int vics = j + 1 < n ? h[j + 1] >> 5 : 0;
              const int q = j + 2 + vics;
              if ((multi == 1 || multi == 2) && q + 1 < n) {
                const unsigned todos = ((unsigned)h[q] << 8) | h[q + 1];
                if (todos & 0x0001) pon("HDMI: empaquetado de cuadros (frame packing)");
                if (todos & 0x0040) pon("HDMI: arriba y abajo (top-and-bottom)");
                if (todos & 0x0100) pon("HDMI: lado a lado a medias (side-by-side half)");
              }
            }
          }
        }
        i += n + 1;
      }
    } else if (b[0] == 0x70) {   /* DisplayID */
      const int largo = std::min<int>(b[2], 121);
      for (int i = 5; i + 3 <= 5 + largo;) {
        const int tag = b[i], n = b[i + 2];
        if (tag == 0 && n == 0) break;
        if ((tag == 0x10 || tag == 0x27) && n >= 1 && i + 3 + n <= 127) {
          static const char *m[6] = {"campo secuencial", "lado a lado", "entrelazado de pixeles", "dos interfaces", "multivista", "cuadros apilados"};
          const int metodo = b[i + 3 + (tag == 0x10 ? 0 : 0)] & 0xFF;
          pon(std::string("DisplayID: interfaz estereo, ") + (metodo < 6 ? m[metodo] : "metodo " + std::to_string(metodo)));
        }
        i += 3 + n;
      }
    }
  }
  return v;
}

/* (v1.18) `sin_3d = si` in serve.conf (the «Monitor 3D sin soporte» switch in Ajustes): the 3D display is treated as a
   normal one, and everything goes to ShaderHub. It is read here, without more dependencies, because the panel, the service
   and the command line look at it */
inline bool forzado2D() { return supported::confSwitch("sin_3d", "ODYSSEYVK_SIN_3D"); }

/* a display, from its EDID (the 128-byte base block; the rest is not needed) */
inline Pantalla deEdid(const std::string &conector, const std::string &edid) {
  Pantalla p;
  p.conector = conector;
  if (edid.size() < 128) return p;
  const unsigned char *e = (const unsigned char *)edid.data();
  const unsigned m = ((unsigned)e[8] << 8) | e[9];
  for (int s : {10, 5, 0}) {
    const char c = (char)(((m >> s) & 31) + 64);
    if (c >= 'A' && c <= 'Z') p.fabricante.push_back(c);
  }
  for (int o : {54, 72, 90, 108}) {
    const unsigned char *b = e + o;
    if (b[0] == 0 && b[1] == 0) {
      if (b[3] != 0xFC) continue;
      std::string n((const char *)b + 5, 13);
      n = n.substr(0, n.find('\n'));
      while (!n.empty() && (n.back() == ' ' || n.back() == '\0')) n.pop_back();
      p.nombre = n;
    } else if (p.ancho == 0) {
      p.ancho = b[2] | ((b[4] & 0xF0) << 4);
      p.alto = b[5] | ((b[7] & 0xF0) << 4);
      const int mm = b[12] | ((b[14] & 0xF0) << 4);
      if (mm > 0 && p.ancho > 0) p.edidPitch = mm / 10.0 / p.ancho;
    }
  }
  p.producto = (unsigned)e[10] | ((unsigned)e[11] << 8);
  p.edid = edid;
  p.estereo = estereoDeEdid(edid);
  p.row = supported::byEdid(p.fabricante, p.nombre, (int)p.producto);
  p.clase = clasifica(p.fabricante, p.nombre, (int)p.producto);
  /* the one that declares a 3D in its EDID and is not the Odyssey: a 3D monitor not supported yet */
  if (p.clase == Normal && !p.estereo.empty()) p.clase = Candidata;
  return p;
}

/* the test's: «CONNECTOR|MAKER|NAME|WIDTHxHEIGHT|PRODUCT» separated by «;» (the last two may be missing) */
inline std::vector<Pantalla> deTexto(const std::string &t) {
  std::vector<Pantalla> v;
  size_t a = 0;
  while (a < t.size()) {
    size_t b = t.find(';', a);
    if (b == std::string::npos) b = t.size();
    const std::string una = t.substr(a, b - a);
    a = b + 1;
    std::vector<std::string> c;
    size_t i = 0;
    while (i <= una.size()) {
      size_t j = una.find('|', i);
      if (j == std::string::npos) j = una.size();
      c.push_back(una.substr(i, j - i));
      i = j + 1;
    }
    if (c.empty() || c[0].empty()) continue;
    Pantalla p;
    p.conector = c[0];
    if (c.size() > 1) p.fabricante = c[1];
    if (c.size() > 2) p.nombre = c[2];
    if (c.size() > 3) std::sscanf(c[3].c_str(), "%dx%d", &p.ancho, &p.alto);
    const bool code = c.size() > 4 && std::sscanf(c[4].c_str(), "%x", &p.producto) == 1;
    p.row = supported::byEdid(p.fabricante, p.nombre, code ? (int)p.producto : -1);
    p.clase = clasifica(p.fabricante, p.nombre, code ? (int)p.producto : -1);
    v.push_back(p);
  }
  return v;
}

/* the user's two switches: the candidates of the table, with 3D (`probar_3d = si`); and after it, none with 3D (`sin_3d = si`) */
inline void applySwitches(std::vector<Pantalla> &v) {
  for (Pantalla &p : v)
    if (p.clase == Candidata && p.row && supported::askedToTry()) p.clase = Con3D, p.trial = true;
  if (forzado2D())
    for (Pantalla &p : v)
      if (p.clase == Con3D) p.clase = Candidata, p.forzada = true, p.trial = false;
}

#ifdef _WIN32
/* (Windows, M8) the monitors of Windows' display configuration, with their EDIDs (src/windows/displays.cpp) */
std::vector<Pantalla> windowsDisplays();
#endif

/* the connected ones, the 3D one first (a confirmed one before one on trial) and the others by their connector. `raiz`:
   /sys/class/drm (another, to test it) */
inline std::vector<Pantalla> lista(const std::string &raiz = "/sys/class/drm") {
  if (const char *p = std::getenv("ODYSSEYVK_PANTALLAS_PRUEBA")) {
    std::vector<Pantalla> t = deTexto(p);
    applySwitches(t);
    return t;
  }
#ifdef _WIN32
  (void)raiz;
  std::vector<Pantalla> v = windowsDisplays();
#else
  namespace fs = std::filesystem;
  std::vector<Pantalla> v;
  std::error_code ec;
  for (const fs::directory_entry &c : fs::directory_iterator(raiz, ec)) {
    const std::string n = c.path().filename().string();
    const size_t g = n.find('-');
    if (n.rfind("card", 0) != 0 || g == std::string::npos) continue;
    std::ifstream st(c.path() / "status");
    std::string estado;
    std::getline(st, estado);
    if (estado != "connected") continue;
    std::ifstream ed(c.path() / "edid", std::ios::binary);
    const std::string edid((std::istreambuf_iterator<char>(ed)), std::istreambuf_iterator<char>());
    v.push_back(deEdid(n.substr(g + 1), edid));
  }
#endif
  applySwitches(v);
  std::stable_sort(v.begin(), v.end(), [](const Pantalla &a, const Pantalla &b) {
    if ((a.clase == Con3D) != (b.clase == Con3D)) return a.clase == Con3D;
    if (a.trial != b.trial) return b.trial;
    return a.conector < b.conector;
  });
  return v;
}

namespace detail {

inline std::string edidKey(const Pantalla &p) {
  if (p.fabricante.empty() || p.edid.size() < 128) return {};
  const unsigned char *e = (const unsigned char *)p.edid.data();
  const unsigned serial = (unsigned)e[12] | ((unsigned)e[13] << 8) | ((unsigned)e[14] << 16) | ((unsigned)e[15] << 24);
  char b[48];
  std::snprintf(b, sizeof b, "%s-%04x-%08x", p.fabricante.c_str(), p.producto, serial);
  return b;
}

inline bool hasEdidSerial(std::string_view key) {
  const auto serial = key.substr(key.size() - 8);
  return serial != "00000000" && serial != "01010101";
}

}  // namespace detail

/* (v1.80) what a monitor's own settings are kept by: its maker, product and serial number, so that they go with it to another connector;
   without a serial number (or with one like it plugged in as well) the connector too, and without an EDID the connector alone */
inline std::string keyOf(const std::string &connector, const std::vector<Pantalla> &v = lista()) {
  for (const Pantalla &p : v) {
    if (p.conector != connector) continue;
    const std::string k = detail::edidKey(p);
    if (k.empty()) break;
    bool alone = detail::hasEdidSerial(k);
    for (const Pantalla &q : v) alone = alone && (&q == &p || detail::edidKey(q) != k);
    return alone ? k : k + "-" + connector;
  }
  return connector;
}

namespace detail {

inline constexpr size_t kEdidKeyLength = 17;

inline std::string_view g90xfAlternateProduct(std::string_view product) {
  if (product == "SAM-7860-") return "SAM-7861-";
  if (product == "SAM-7861-") return "SAM-7860-";
  return {};
}

inline bool isGameDisplayKey(std::string_view key, std::string_view connector) {
  // keyOf uses MAKER-product-serial, optionally followed by the connector.
  constexpr std::string_view hex = "0123456789abcdef";
  if (key.size() < kEdidKeyLength || key[3] != '-' || key[8] != '-' ||
      key.substr(0, 3).find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ") != std::string_view::npos ||
      key.substr(4, 4).find_first_not_of(hex) != std::string_view::npos ||
      key.substr(9, 8).find_first_not_of(hex) != std::string_view::npos) return false;
  return key.size() == kEdidKeyLength || (key[kEdidKeyLength] == '-' && key.substr(kEdidKeyLength + 1) == connector);
}

inline bool uniqueGameConnector(const std::string &connector, const std::vector<Pantalla> &displays) {
  return std::count_if(displays.begin(), displays.end(), [&](const Pantalla &display) {
    return display.conector == connector;
  }) == 1;
}

inline bool gameDisplayKeysMatch(std::string_view saved, std::string_view current, const Pantalla &display) {
  if (saved == current) return true;
  if (current.size() != kEdidKeyLength || saved.substr(9) != current.substr(9)) return false;
  // The G90XF reports either product code depending on its mode. Require the same serial.
  return saved.substr(0, 9) == g90xfAlternateProduct(current.substr(0, 9)) &&
         minusculas(display.nombre).find("g90xf") != std::string::npos;
}

}  // namespace detail

// The wallpaper can follow a G90XF across its two EDIDs when the inventory identifies a single display.
inline std::string wallpaperAliasOf(const std::string &connector, std::string_view key,
                                    const std::vector<Pantalla> &displays) {
  const auto product = detail::g90xfAlternateProduct(key.substr(0, 9));
  if (product.empty() || key.size() != detail::kEdidKeyLength || !detail::hasEdidSerial(key)) return {};
  const auto target = std::find_if(displays.begin(), displays.end(), [&](const Pantalla &p) { return p.conector == connector; });
  if (target == displays.end() || detail::edidKey(*target) != key) return {};
  const std::string name = minusculas(target->nombre);
  if (name != "odyssey g90xf" && name != "g90xf") return {};

  std::string alias(product);
  alias.append(key.substr(9));
  for (const Pantalla &p : displays) {
    if (&p == &*target) continue;
    const std::string other = detail::edidKey(p);
    if (p.conector == connector || other == key || other == alias) return {};
  }
  return alias;
}

inline std::string resolveGameDisplay(const std::string &connector, const std::string &identity,
                                      const std::vector<Pantalla> &displays) {
  const std::string_view record(identity);
  const size_t separator = record.find('|');
  // A different configured connector takes precedence over the saved identity.
  if (separator == std::string_view::npos || separator == 0 || record.substr(0, separator) != connector ||
      record.find('|', separator + 1) != std::string_view::npos) return connector;
  const std::string_view key = record.substr(separator + 1);
  if (!detail::isGameDisplayKey(key, connector)) return connector;

  if (key.size() > detail::kEdidKeyLength)
    return detail::uniqueGameConnector(connector, displays) && keyOf(connector, displays) == key ? connector : std::string();

  if (!detail::hasEdidSerial(key)) return {};
  // Count matching EDIDs before keyOf adds any connector suffixes for duplicates.
  const Pantalla *match = nullptr;
  for (const Pantalla &display : displays) {
    if (!detail::gameDisplayKeysMatch(key, detail::edidKey(display), display)) continue;
    if (match) return {};
    match = &display;
  }
  return match && !match->conector.empty() && detail::uniqueGameConnector(match->conector, displays) ? match->conector : std::string();
}

inline std::string resolveHubDisplay(const std::string &configured, const std::string &selected, const std::string &identity,
                                     const std::vector<Pantalla> &displays, std::initializer_list<std::string_view> viewerOutputs) {
  const auto available = [&](std::string_view output) {
    return !output.empty() && (displays.empty() || std::any_of(displays.begin(), displays.end(), [&](const Pantalla &display) {
      return display.conector == output;
    }));
  };
  for (const auto output : viewerOutputs)
    if (available(output)) return std::string(output);
  const auto chosen = resolveGameDisplay(selected, identity, displays);
  return available(chosen) ? chosen : configured;
}

inline std::string gameDisplayIdentity(const std::string &connector, const std::vector<Pantalla> &displays) {
  if (connector.empty() || connector.find('|') != std::string::npos) return {};
  const std::string key = keyOf(connector, displays);
  if (key == connector || !detail::isGameDisplayKey(key, connector)) return {};

  const std::string identity = connector + "|" + key;
  return resolveGameDisplay(connector, identity, displays) == connector ? identity : std::string();
}

inline bool hay3D(const std::vector<Pantalla> &v) {
  return std::any_of(v.begin(), v.end(), [](const Pantalla &p) { return p.clase == Con3D; });
}

/* (3.2.7) Whether OUTPUT is a confirmed 3D display. An output that is not in the list is not 3D: a full-screen window
   whose monitor the kernel could not identify must never start the 3D viewer on another monitor's output. `known` says
   whether the output was there at all, for a caller that needs to tell "not 3D" from "no data". */
inline bool is3D(const std::string &output, const std::vector<Pantalla> &v, bool *known = nullptr) {
  if (known) *known = false;
  if (output.empty()) return false;
  for (const Pantalla &p : v)
    if (p.conector == output) {
      if (known) *known = true;
      return p.clase == Con3D;
    }
  return false;
}

inline int selectedIndex(const std::vector<Pantalla> &displays, const std::string &connector) {
  const auto selected = std::find_if(displays.begin(), displays.end(), [&](const Pantalla &p) { return p.conector == connector; });
  return selected == displays.end() ? (displays.empty() ? -1 : 0) : (int)std::distance(displays.begin(), selected);
}

inline bool ambiguousLens(const std::string &output, const std::vector<Pantalla> &displays) {
  for (const Pantalla &target : displays) {
    if (target.clase != Con3D || !target.row || (!output.empty() && target.conector != output)) continue;
    const auto lens = target.row->lens.text();
    if (std::any_of(displays.begin(), displays.end(), [&](const Pantalla &other) {
      return &other != &target && other.clase == Con3D && other.row && other.row->lens.text() == lens;
    })) return true;
  }
  return false;
}

/* the row of the table a 3D session on that output goes by: its own, if its 3D may be used; otherwise that of the 3D monitor
   there is (a confirmed one before one on trial); and knowing of none, the Odyssey's, as always. It is never null */
inline const supported::Monitor *monitorOf(const std::string &connector, const std::vector<Pantalla> &v = lista()) {
  const supported::Monitor *other = nullptr;
  bool otherOnTrial = false;
  for (const Pantalla &p : v) {
    if (p.clase != Con3D || !p.row) continue;
    if (p.conector == connector) return p.row;
    if (!other || (otherOnTrial && !p.trial)) other = p.row, otherOnTrial = p.trial;
  }
  return other ? other : &supported::standard();
}

/* the output of the candidate whose 3D is being tried, if there is no confirmed monitor connected; empty otherwise */
inline std::string trialConnector(const std::vector<Pantalla> &v = lista()) {
  std::string c;
  for (const Pantalla &p : v) {
    if (p.clase == Con3D && !p.trial) return {};
    if (p.trial && c.empty()) c = p.conector;
  }
  return c;
}

/* a connected candidate of the table, on trial or not; nullptr: there is none */
inline const Pantalla *candidateOf(const std::vector<Pantalla> &v) {
  for (const Pantalla &p : v)
    if (p.row && !p.row->confirmed) return &p;
  return nullptr;
}

/* the size its EDID declares does not go with the pixel pitch of its row (the EDID rounds to the centimetre, so 5 % is given):
   it is another model with the same code and its 3D cannot come out well with that row */
inline bool pitchMismatch(const Pantalla &p) {
  return p.row && p.edidPitch > 0.0 && (p.edidPitch < p.row->pxPcm * 0.95 || p.edidPitch > p.row->pxPcm * 1.05);
}

}  // namespace pantallas

/* prueba_pantallas.cpp — the displays and their class (src/pantallas.h), with handmade EDIDs and a fake /sys/class/drm.
   g++ -std=c++17 -O1 -Isrc tools/prueba_pantallas.cpp -o /tmp/pantallas && /tmp/pantallas [TEST_FOLDER] */
#include "pantallas.h"

#include <cstdio>

static int fallos = 0;
#define MIRA(c, que)                                         \
  do {                                                       \
    const bool bien_ = (c);                                  \
    if (!bien_) ++fallos;                                    \
    std::printf("%s  %s\n", bien_ ? "bien " : "MAL  ", que); \
  } while (0)

/* a 128-byte EDID with that manufacturer, that name and that resolution */
static std::string edid(const char *fab, const char *nombre, int ancho, int alto) {
  std::string e(128, '\0');
  const unsigned m = (unsigned)((fab[0] - 64) << 10 | (fab[1] - 64) << 5 | (fab[2] - 64));
  e[8] = (char)(m >> 8), e[9] = (char)(m & 255);
  unsigned char *d = (unsigned char *)&e[54];   /* the timing descriptor */
  d[0] = 1, d[1] = 1;
  d[2] = (unsigned char)(ancho & 255), d[4] = (unsigned char)((ancho >> 8) << 4);
  d[5] = (unsigned char)(alto & 255), d[7] = (unsigned char)((alto >> 8) << 4);
  unsigned char *n = (unsigned char *)&e[72];   /* the name */
  n[3] = 0xFC;
  std::string t = nombre;
  t += '\n';
  while (t.size() < 13) t += ' ';
  for (int i = 0; i < 13; i++) n[5 + i] = (unsigned char)t[(size_t)i];
  return e;
}

int main(int argc, char **argv) {
  using namespace pantallas;
  {
    const Pantalla p = deEdid("DP-4", edid("SAM", "Odyssey G90XF", 3840, 2160));
    MIRA(p.fabricante == "SAM" && p.nombre == "Odyssey G90XF" && p.ancho == 3840 && p.alto == 2160, "el EDID del Odyssey: fabricante, nombre y resolucion");
    MIRA(p.clase == Con3D && p.rotulo() == "DP-4 · Odyssey G90XF", "y es la de 3D");
  }
  MIRA(deEdid("DP-7", edid("SUN", "X7149A", 1600, 1200)).clase == Normal, "el otro monitor de Rodolfo (SUN X7149A), normal");
  MIRA(clasifica("SAM", "Odyssey G7") == Normal, "un Odyssey sin lente (G7) no es de 3D");
  MIRA(clasifica("SAM", "Odyssey 3D") == Con3D, "un Samsung con «3D» en el nombre, si");
  MIRA(clasifica("ACR", "SpatialLabs View") == Candidata && clasifica("ACR", "ASV27-2P") == Candidata, "Acer SpatialLabs: candidata");
  MIRA(clasifica("SNY", "ELF-SR2") == Candidata, "Sony ELF-SR2: candidata");
  MIRA(deEdid("HDMI-A-1", "corto").nombre.empty() && deEdid("HDMI-A-1", "corto").clase == Normal, "sin EDID entero: normal y sin nombre");
  {
    const std::vector<Pantalla> v = deTexto("HDMI-A-1|GSM|LG ULTRAGEAR|2560x1440;DP-4|SAM|Odyssey G90XF|3840x2160");
    MIRA(v.size() == 2 && !hay3D({v[0]}) && hay3D(v) && v[0].ancho == 2560, "las de la prueba, de su texto");
    MIRA(deTexto("").empty() && !hay3D({}), "ninguna pantalla: sin 3D");
  }
  {   /* (v1.18) how a glasses monitor declares its 3D: the timing descriptor, the HDMI block and DisplayID */
    std::string e = edid("GSM", "LG 3D TV", 1920, 1080);
    MIRA(estereoDeEdid(e).empty() && deEdid("HDMI-A-1", e).clase == Normal, "sin nada de estereo en el EDID: normal");
    std::string f = e;
    f[54 + 17] = (char)0x20;   /* bits 6-5 = 01: field sequential */
    MIRA(estereoDeEdid(f).size() == 1 && deEdid("HDMI-A-1", f).clase == Candidata, "el detalle de tiempos con estereo: candidata");
    std::string h = e + std::string(128, '\0');
    unsigned char *x = (unsigned char *)&h[128];
    x[0] = 0x02, x[1] = 3, x[2] = 4 + 1 + 13;   /* a CTA extension with a 13-byte HDMI block */
    const unsigned char hdmi[14] = {(3 << 5) | 13, 0x03, 0x0C, 0x00, 0x10, 0x00, 0x00, 0x00, 0x20 /* HDMI_Video_present */,
                                    0x80 | 0x20 /* 3D_present, multi = 1 */, 0x00 /* without VIC or 3D_LEN */, 0x01, 0x41 /* half SBS, top and bottom, frame packed */, 0};
    for (int i = 0; i < 14; i++) x[4 + i] = hdmi[i];
    const std::vector<std::string> v = estereoDeEdid(h);
    MIRA(v.size() == 4 && v[0].find("3D_present") != std::string::npos, "el bloque de HDMI: 3D presente y sus tres formatos");
    std::string d = e + std::string(128, '\0');
    unsigned char *y = (unsigned char *)&d[128];
    y[0] = 0x70, y[1] = 0x20, y[2] = 5;
    y[5] = 0x27, y[6] = 0, y[7] = 2, y[8] = 1 /* side by side */;
    MIRA(estereoDeEdid(d).size() == 1 && estereoDeEdid(d)[0].find("lado a lado") != std::string::npos, "DisplayID: la interfaz estereo y su metodo");
    MIRA(deEdid("DP-4", edid("SAM", "Odyssey G90XF", 3840, 2160)).producto == 0, "y el producto sale del EDID");
  }
  if (argc > 1) {   /* a fake /sys/class/drm: two connected and one unplugged */
    namespace fs = std::filesystem;
    const std::string r = argv[1];
    auto pon = [&](const char *c, const char *estado, const std::string &e) {
      fs::create_directories(r + "/" + c);
      std::ofstream(r + "/" + c + "/status") << estado << "\n";
      std::ofstream(r + "/" + c + "/edid", std::ios::binary) << e;
    };
    pon("card0-DP-7", "connected", edid("SUN", "X7149A", 1600, 1200));
    pon("card2-DP-4", "connected", edid("SAM", "Odyssey G90XF", 3840, 2160));
    pon("card2-HDMI-A-1", "disconnected", "");
    fs::create_directories(r + "/card2");
    const std::vector<Pantalla> v = lista(r);
    MIRA(v.size() == 2 && v[0].conector == "DP-4" && v[0].clase == Con3D && v[1].conector == "DP-7", "del nucleo: las dos conectadas, la de 3D primero");
    ::setenv("ODYSSEYVK_SIN_3D", "1", 1);   /* (v1.18) «Monitor 3D sin soporte»: the 3D one is treated as a normal one */
    const std::vector<Pantalla> w = lista(r);
    MIRA(w.size() == 2 && !hay3D(w) && w[0].conector == "DP-4" && w[0].clase == Candidata && w[0].forzada, "forzado a 2D: ninguna hace 3D y la del Odyssey queda marcada");
    ::unsetenv("ODYSSEYVK_SIN_3D");
  }
  std::printf("%s\n", fallos ? "HAY FALLOS" : "todo bien");
  return fallos ? 1 : 0;
}

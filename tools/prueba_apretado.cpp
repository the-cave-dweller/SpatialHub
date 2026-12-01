/* prueba_apretado.cpp — (v1.18) src/apretado.h without the viewer: the titles, the measurement on images made here (a
   texture without direction, and the same one squeezed to half its width) and the decision. Given a folder of raw RGBA
   frames (from a real video, reduced without distortion) it says what it measures in each one.

   build and use:
     g++ -O2 -std=c++17 -Isrc tools/prueba_apretado.cpp -o /tmp/prueba_apretado && /tmp/prueba_apretado
     /tmp/prueba_apretado WIDTH HEIGHT X0 X1 Y0 Y1 frame1.rgba frame2.rgba ...
*/
#include "apretado.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>

static int fallos = 0;
static void dice(bool bien, const char *que) {
  std::printf("%s %s\n", bien ? "bien" : "MAL ", que);
  if (!bien) fallos++;
}
/* a texture with no preferred direction: round blobs of several sizes; `aprieta` leaves them at half width */
static std::vector<uint8_t> textura(int w, int h, unsigned semilla, bool aprieta, bool rayas = false) {
  std::mt19937 g(semilla);
  std::uniform_real_distribution<float> u(0.0f, 1.0f);
  std::vector<float> l((size_t)w * h, 90.0f);
  for (int k = 0; k < 260; k++) {
    const float cx = u(g) * w * (aprieta ? 2.0f : 1.0f), cy = u(g) * h, r = 4.0f + 26.0f * u(g) * u(g), v = 150.0f * (u(g) - 0.5f);
    for (int y = std::max(0, (int)(cy - r)); y < std::min(h, (int)(cy + r) + 1); y++)
      for (int x = 0; x < w; x++) {
        const float xr = aprieta ? 2.0f * x : (float)x;
        const float d = std::hypot(xr - cx, y - cy);
        if (d < r) l[(size_t)y * w + x] += v * std::min(1.0f, (r - d) / 3.0f);
      }
  }
  if (rayas)   /* a horizon and some blinds: a lot of change from top to bottom */
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) l[(size_t)y * w + x] += ((y / 9) % 2) ? 28.0f : -28.0f;
  std::vector<uint8_t> px((size_t)w * h * 4);
  for (size_t i = 0; i < (size_t)w * h; i++) {
    const uint8_t c = (uint8_t)std::max(0.0f, std::min(255.0f, l[i]));
    px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = c, px[i * 4 + 3] = 255;
  }
  return px;
}

int main(int argc, char **argv) {
  if (argc > 7) {
    const int w = std::atoi(argv[1]), h = std::atoi(argv[2]), x0 = std::atoi(argv[3]), x1 = std::atoi(argv[4]), y0 = std::atoi(argv[5]), y1 = std::atoi(argv[6]);
    DetectorApretado d;
    double t = 0.0;
    for (int i = 7; i < argc; i++) {
      std::ifstream f(argv[i], std::ios::binary);
      std::vector<uint8_t> px((size_t)w * h * 4);
      f.read((char *)px.data(), (std::streamsize)px.size());
      const apretado::Medida m = apretado::medir(px.data(), w, x0, x1, y0, y1);
      d.muestra(m, t += 6.0);
      std::printf("%s: %s lr %+.2f oblicuos %.2f -> estado %d (media %+.2f con %zu)\n", argv[i], m.vale ? "vale" : "no vale", m.lr, m.oblicuos, d.estado, d.media, d.lr.size());
    }
    return 0;
  }
  using apretado::pistaDelTitulo;
  dice(pistaDelTitulo("Край космоса (VR Версия) - Edge of Space (VR Edition)") == 1, "el titulo del video de Rodolfo dice «sin apretar»");
  dice(pistaDelTitulo("Avatar 3D Trailer [Half-SBS] 4K") == -1 && pistaDelTitulo("demo HSBS 1080p") == -1, "Half-SBS y HSBS: apretado");
  dice(pistaDelTitulo("3D Full SBS demo") == 1 && pistaDelTitulo("clip.FSBS.mkv") == 1, "Full SBS y FSBS: sin apretar");
  dice(pistaDelTitulo("VR Half SBS movie") == -1, "si dice las dos cosas, manda el Half");
  dice(pistaDelTitulo("Roller coaster VR180 3D") == 0 && pistaDelTitulo("VR 360 video") == 0, "VR180 y 360 no cuentan");
  dice(pistaDelTitulo("3D SBS nature 4K") == 0 && pistaDelTitulo("Oliver Twist") == 0 && pistaDelTitulo("") == 0, "y lo demas no dice nada");

  /* the measurement: the same texture, not squeezed and squeezed */
  double sSin = 0, sCon = 0;
  for (unsigned k = 0; k < 6; k++) {
    const auto a = textura(240, 270, 10 + k, false), b = textura(240, 270, 10 + k, true);
    const apretado::Medida ma = apretado::medir(a.data(), 240, 0, 240, 0, 270), mb = apretado::medir(b.data(), 240, 0, 240, 0, 270);
    sSin += ma.lr / 6, sCon += mb.lr / 6;
    if (k == 0) std::printf("     textura sin apretar: lr %+.2f, oblicuos %.2f · apretada: lr %+.2f, oblicuos %.2f\n", ma.lr, ma.oblicuos, mb.lr, mb.oblicuos);
  }
  dice(std::fabs(sSin) < 0.12 && sCon > 0.38, "una textura sin direccion mide cerca de 0, y apretada, muy por encima");
  {
    std::vector<uint8_t> liso(240 * 270 * 4, 20);
    dice(!apretado::medir(liso.data(), 240, 0, 240, 0, 270).vale, "una escena lisa no cuenta");
  }
  /* the decision, without a title */
  {
    DetectorApretado d;
    double t = 0;
    for (unsigned k = 0; k < 16; k++) {
      const auto a = textura(240, 270, 100 + k, true);
      d.muestra(apretado::medir(a.data(), 240, 0, 240, 0, 270), t += 2.0);
    }
    dice(d.estado == 1, "dieciseis escenas apretadas, sin titulo: apretado");
  }
  {
    DetectorApretado d;
    double t = 0;
    for (unsigned k = 0; k < 20; k++) {
      const auto a = textura(240, 270, 200 + k, false);
      d.muestra(apretado::medir(a.data(), 240, 0, 240, 0, 270), t += 2.0);
    }
    std::printf("     veinte escenas sin apretar y sin direccion, sin titulo: media %+.2f -> estado %d\n", d.media, d.estado);
    dice(d.estado == 0, "sin apretar pero sin titulo y sin linea horizontal: no se atreve (se queda como siempre)");
  }
  {
    DetectorApretado d;
    double t = 0;
    int a12 = -1;
    for (unsigned k = 0; k < 20; k++) {
      const auto a = textura(240, 270, 300 + k, false, true);
      d.muestra(apretado::medir(a.data(), 240, 0, 240, 0, 270), t += 2.0);
      if (k == 10) a12 = d.estado;
    }
    std::printf("     con mucha linea horizontal, sin titulo: media %+.2f -> estado %d\n", d.media, d.estado);
    dice(a12 == 0 && d.estado == 2, "muy por debajo de lo que daria un apretado: sin apretar, pero no antes de doce escenas");
  }
  /* with a title */
  {
    DetectorApretado d;
    dice(d.titulo("Edge of Space (VR Edition)") && d.estado == 2, "con «VR» en el titulo: sin apretar desde el primer momento");
    double t = 0;
    for (unsigned k = 0; k < 12; k++) {
      const auto a = textura(240, 270, 400 + k, false);
      d.muestra(apretado::medir(a.data(), 240, 0, 240, 0, 270), t += 2.0);
    }
    dice(d.estado == 2, "y la imagen no lo desmiente");
    DetectorApretado e;
    e.titulo("3D VR movie");
    t = 0;
    for (unsigned k = 0; k < 12; k++) {
      const auto a = textura(240, 270, 500 + k, true);
      e.muestra(apretado::medir(a.data(), 240, 0, 240, 0, 270), t += 2.0);
    }
    dice(e.estado == 1, "un titulo con «VR» pero la imagen claramente apretada: gana la imagen");
    dice(e.titulo("otro video cualquiera") && e.estado == 0 && e.lr.empty(), "y al cambiar de video se empieza de cero");
  }
  {
    DetectorApretado d;
    const auto a = textura(240, 270, 1, true);
    const apretado::Medida m = apretado::medir(a.data(), 240, 0, 240, 0, 270);
    for (int k = 0; k < 40; k++) d.muestra(m, 0.3 * k);
    dice(d.lr.size() == 3, "la misma toma repetida solo cuenta cada 5 s");
  }
  std::printf(fallos ? "%d fallos\n" : "todo bien\n", fallos);
  return fallos ? 1 : 0;
}

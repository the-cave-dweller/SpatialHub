/* prueba_motas.cpp — motas.h: g++ -O2 -std=c++17 -Isrc tools/prueba_motas.cpp -o /tmp/prueba_motas && /tmp/prueba_motas [mapa.pgm salida.pgm area] */
#include "motas.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
int main(int argc, char **argv) {
  int mal = 0;
  auto ver = [&](bool ok, const char *q) { std::printf("%s %s\n", ok ? "bien" : "MAL ", q); mal += !ok; };
  if (argc > 2) {
    FILE *f = std::fopen(argv[1], "rb");
    int w = 0, h = 0, m = 0;
    if (!f || std::fscanf(f, "P5 %d %d %d", &w, &h, &m) != 3) return 2;
    std::fgetc(f);
    std::vector<uint8_t> b((size_t)w * h);
    if (std::fread(b.data(), 1, b.size(), f) != b.size()) return 2;
    std::fclose(f);
    std::vector<float> v(b.size());
    for (size_t i = 0; i < b.size(); i++) v[i] = (float)b[i] / 255.0f;
    const auto t0 = std::chrono::steady_clock::now();
    motas::quitar(v, w, argc > 3 ? std::atoi(argv[3]) : 12);
    std::printf("%.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    for (size_t i = 0; i < b.size(); i++) b[i] = (uint8_t)(v[i] * 255.0f + 0.5f);
    f = std::fopen(argv[2], "wb");
    std::fprintf(f, "P5\n%d %d\n255\n", w, h), std::fwrite(b.data(), 1, b.size(), f), std::fclose(f);
    return 0;
  }
  const int L = 64;
  std::vector<float> v((size_t)L * L, 0.1f);
  auto en = [&](int x, int y) -> float & { return v[(size_t)y * L + x]; };
  for (int y = 4; y < 60; y++) en(20, y) = 0.4f;            /* un poste de un punto */
  en(40, 40) = 0.9f, en(41, 40) = 0.8f;                     /* una mota suelta */
  en(20, 30) = 0.9f;                                        /* una mota sobre el poste */
  for (int y = 10; y < 14; y++) for (int x = 50; x < 54; x++) en(x, y) = 0.7f;   /* un objeto de 16 puntos */
  motas::quitar(v, L, 12);
  ver(en(40, 40) < 0.11f && en(41, 40) < 0.11f, "la mota suelta baja a su fondo");
  ver(en(20, 30) > 0.39f && en(20, 30) < 0.41f, "la mota del poste baja al poste");
  ver(en(20, 10) == 0.4f && en(20, 59) == 0.4f, "el poste de un punto no cambia");
  ver(en(51, 12) == 0.7f, "un objeto de 16 puntos no cambia");
  ver(en(0, 0) == 0.1f, "el fondo no cambia");
  return mal;
}

/* motas.h — (v1.32) quitar las motas de la profundidad del juego. Rodolfo, con Stray: «pero salen estos cuadros», «igual».
   MEDIDO con el mapa guardado de su sesion (Ctrl+Mayus+9): la profundidad que da la capa trae puntos sueltos, de 1 a 8 del
   mapa, hasta 12 veces mas cercanos que su entorno (507 de un solo punto en un cuadro). El afinado de los cantos los toma
   por objetos y cada uno se ve como un cuadro corrido. De donde salen no se sabe.
   Es una apertura por area: se quita todo pico de cercania que ocupe menos de `area` puntos, rebajandolo al nivel en que
   ya se junta con lo de alrededor. Un poste de un punto de ancho ocupa decenas y se queda igual; una mota pegada a un poste
   se queda en el nivel del poste. Con union por niveles (de mas cerca a mas lejos), vecindad de 8 */
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace motas {

inline void quitar(std::vector<float> &v, int lado, int area) {
  const int n = lado * lado;
  if (area < 2 || lado < 3 || (int)v.size() != n) return;
  constexpr int kNiv = 1024;
  std::vector<uint16_t> q((size_t)n);
  std::vector<int> cuenta((size_t)kNiv + 1, 0), orden((size_t)n), padre((size_t)n, -1), tam((size_t)n, 0);
  for (int i = 0; i < n; i++) {
    const float x = v[(size_t)i];
    q[(size_t)i] = (uint16_t)(!(x > 0.0f) ? 0 : x >= 1.0f ? kNiv - 1 : (int)(x * (float)(kNiv - 1)));
    cuenta[(size_t)(kNiv - 1 - q[(size_t)i]) + 1]++;
  }
  for (int k = 1; k <= kNiv; k++) cuenta[(size_t)k] += cuenta[(size_t)k - 1];
  for (int i = 0; i < n; i++) orden[(size_t)cuenta[(size_t)(kNiv - 1 - q[(size_t)i])]++] = i;   /* de mas cerca a mas lejos */
  auto raiz = [&](int x) {
    int r = x;
    while (padre[(size_t)r] != r) r = padre[(size_t)r];
    while (padre[(size_t)x] != r) {
      const int s = padre[(size_t)x];
      padre[(size_t)x] = r, x = s;
    }
    return r;
  };
  /* (Meijster y Wilkinson) la raiz de un conjunto es siempre su ultimo punto: el mas lejano. Un conjunto que ya llega a
     `area` deja de crecer hacia abajo: su nivel se queda */
  for (int k = 0; k < n; k++) {
    const int p = orden[(size_t)k];
    padre[(size_t)p] = p, tam[(size_t)p] = 1;
    const int x = p % lado, y = p / lado;
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++) {
        const int a = x + dx, b = y + dy;
        if ((!dx && !dy) || a < 0 || b < 0 || a >= lado || b >= lado) continue;
        const int w = b * lado + a;
        if (padre[(size_t)w] < 0) continue;   /* mas lejano: todavia no */
        const int r = raiz(w);
        if (r == p) continue;
        if (tam[(size_t)r] < area || q[(size_t)r] == q[(size_t)p]) {
          padre[(size_t)r] = p;
          tam[(size_t)p] = std::min(area, tam[(size_t)p] + tam[(size_t)r]);
        } else {
          tam[(size_t)p] = area;
        }
      }
  }
  /* de mas lejos a mas cerca, cada punto toma el nivel de su raiz; los que no bajan conservan su valor exacto */
  for (int k = n - 1; k >= 0; k--) {
    const int p = orden[(size_t)k], s = padre[(size_t)p];
    if (s == p) continue;
    q[(size_t)p] = std::min(q[(size_t)p], q[(size_t)s]);
    v[(size_t)p] = std::min(v[(size_t)p], (float)(q[(size_t)p] + 1) / (float)(kNiv - 1));
  }
}

}  // namespace motas

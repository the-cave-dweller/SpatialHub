/* prueba_freno.cpp — the brake of the game that loses full screen when the 3D comes in (src/frenojuego.h), with the times
   of Rodolfo's log of 27 Nov (Cyberpunk): sessions of 3-4 s the service relaunched 4 s after the game went back to full
   screen, seven in a row. Without windows or card: only the clock.
   g++ -std=c++17 -O1 -Isrc tools/prueba_freno.cpp -o /tmp/freno && /tmp/freno   */
#include "frenojuego.h"

#include <cstdio>

static int fallos = 0;
#define MIRA(c, que)                                                        \
  do {                                                                      \
    const bool bien_ = (c); /* only once: the conditions call cierre() */ \
    if (!bien_) ++fallos;                                                   \
    std::printf("%s  %s\n", bien_ ? "bien " : "MAL  ", que);                \
  } while (0)

/* the earlier service and the current one over the same story: the game goes back to full screen 0.4 s after each closing,
   the 3D is launched 4 s after seeing it like that (if there is no brake) and each session lasts `dura` seconds. It counts
   how many times the 3D comes in over `total` seconds */
static int vueltas(bool conFreno, double dura, double total, bool juego) {
  FrenoJuego f;
  const std::string u = "{972491ad-24e4-44de-a640-f47129d9ce96}";
  int n = 0;
  double t = 0.0;
  while (t < total) {
    if (conFreno && f.frenada(u, t)) {
      t += 0.2;   /* one turn of the service's loop */
      continue;
    }
    ++n;         /* it launches */
    t += dura;   /* and the session closes because of leaving full screen */
    if (conFreno) f.cierre(u, dura, true, juego, t);
    t += 0.4 + 4.0;
  }
  return n;
}

int main() {
  MIRA(FrenoJuego::enterWait(true, true, false) == 1.5 && FrenoJuego::enterWait(true, false, false) == 4.0,
       "a game placed by the hub can enter 3D sooner when it fills the output");
  MIRA(FrenoJuego::enterWait(false, true, false) == 4.0 && FrenoJuego::enterWait(true, false, true) == 1.0,
       "unsettled geometry keeps the original guard and a stable ShaderHub game is quicker");
  MIRA(FrenoJuego::missingWindowWait(false, true, true) == 0.15 &&
       FrenoJuego::missingWindowWait(false, false, true) == 1.5 && FrenoJuego::missingWindowWait(false, true, false) == 1.5,
       "early exit applies to a settled session on the 2D desktop, outside the Full 3D handoff");
  const std::string a = "{a}", b = "{b}";
  {
    FrenoJuego f;
    MIRA(f.cierre(a, 3.1, true, true, 10.0) == 0.0 && !f.frenada(a, 10.0), "el primer cierre corto no frena");
    MIRA(f.cierre(a, 3.3, true, true, 18.0) == 60.0 && f.frenada(a, 18.1), "el segundo seguido frena un minuto");
    MIRA(f.frenada(a, 77.9) && !f.frenada(a, 78.0), "y al minuto se le vuelve a lanzar");
    MIRA(f.cierre(a, 3.2, true, true, 85.0) == 300.0 && f.frenada(a, 384.9) && !f.frenada(a, 385.0),
         "el tercero, cinco minutos");
    MIRA(!f.frenada(b, 90.0), "otra ventana no lleva freno");
    MIRA(f.cierre(a, 40.0, false, true, 500.0) == 0.0 && !f.frenada(a, 500.0) && f.cortasSeguidas == 0,
         "una sesion que aguanta 15 s lo borra");
    MIRA(f.cierre(a, 3.0, true, true, 510.0) == 0.0, "y la cuenta empieza de cero");
  }
  {
    FrenoJuego f;
    f.cierre(a, 3.0, true, false, 1.0);
    MIRA(f.cierre(a, 3.0, true, false, 9.0) == 0.0 && !f.frenada(a, 9.0),
         "un video que sale de pantalla completa dos veces no se frena (lo hace el usuario)");
    f.cierre(b, 3.0, false, true, 20.0);
    MIRA(f.cierre(b, 3.0, false, true, 28.0) == 0.0 && !f.frenada(b, 28.0),
         "un juego cuya sesion se cierra por otra cosa tampoco (eso lo cuenta el enfriado de las muertes)");
  }
  {
    FrenoJuego f;
    f.cierre(a, 3.0, true, true, 1.0);
    f.cierre(b, 3.0, true, true, 5.0);
    MIRA(f.cierre(a, 3.0, true, true, 9.0) == 0.0, "los cierres han de ser seguidos en la misma ventana");
  }
  {
    FrenoJuego f;
    f.cierre(a, 3.0, true, true, 1.0);
    f.cierre(a, 3.0, true, true, 9.0);
    f.podar({a, b});
    MIRA(f.frenada(a, 10.0), "la ventana que solo salio de pantalla completa conserva el freno");
    f.podar({b});
    MIRA(!f.frenada(a, 10.0) && f.cortasSeguidas == 0, "la que ya no existe se olvida");
  }
  {
    /* what was measured: 7 entries in 54 s (18:26:53-18:27:47) */
    const int antes = vueltas(false, 3.4, 54.0, true), ahora = vueltas(true, 3.4, 54.0, true);
    std::printf("       en 54 s: antes %d entradas del 3D, ahora %d\n", antes, ahora);
    MIRA(antes == 7 && ahora == 2, "en los 54 s del registro: de 7 entradas a 2");
    const int hora = vueltas(true, 3.4, 3600.0, true);
    std::printf("       en una hora de bucle: %d entradas (sin freno, %d)\n", hora, vueltas(false, 3.4, 3600.0, true));
    MIRA(hora <= 14, "en una hora, una cada cinco minutos como mucho");
    MIRA(vueltas(true, 3.4, 54.0, false) == 7, "y a un video no se le toca");
  }
  std::printf("%s\n", fallos ? "HAY FALLOS" : "todo bien");
  return fallos ? 1 : 0;
}

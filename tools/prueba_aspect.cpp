/* prueba_aspect.cpp — the shape of a game on a 4:3 monitor (src/aspect.h): what size it is given on each monitor, what is told from
   the bars of the image, and gamescope's line. Without windows or card.
   g++ -std=c++17 -O1 -Isrc tools/prueba_aspect.cpp src/util.cpp -o /tmp/aspect && XDG_STATE_HOME=/tmp/aspect-st /tmp/aspect   */
#include "aspect.h"

#include <filesystem>

using namespace aspect;

static int bad = 0;
static void check(bool ok, const char *what) {
  if (!ok) ++bad;
  std::printf("%s  %s\n", ok ? "bien " : "MAL  ", what);
}
static std::string str(Size s) { return std::to_string(s.w) + "x" + std::to_string(s.h); }

int main() {
  const Kept nothing, no{kAuto, -1}, yes{kAuto, 1};
  /* the CRT, 2048x1536 */
  check(str(inner({3840, 2160}, 2048, 1536, nothing)) == "2048x1536", "4K en el CRT, sin ver aun: 4:3 a 2048x1536");
  check(str(inner({3840, 2160}, 2048, 1536, no)) == "2560x1600", "4K en el CRT y no llena el 4:3: 2560x1600");
  check(str(inner({2560, 1440}, 2048, 1536, no)) == "2560x1600", "1440p: 2560x1600");
  check(str(inner({1920, 1080}, 2048, 1536, no)) == "1920x1200" && str(inner({1920, 1080}, 2048, 1536, yes)) == "1920x1440", "1080p: 1920x1200 o 1920x1440");
  check(str(inner({1280, 720}, 1600, 1200, no)) == "1280x800" && str(inner({1280, 720}, 1600, 1200, yes)) == "1280x960", "720p: 1280x800 o 1280x960");
  check(str(inner({3840, 2160}, 2048, 1536, {k169, 0})) == "2560x1440" && str(inner({3840, 2160}, 2048, 1536, {k43, -1})) == "2048x1536", "lo elegido manda");
  check(str(inner({2048, 1536}, 2048, 1536, nothing)) == "2048x1536" && str(inner({3440, 1440}, 2048, 1536, no)) == "3440x1440", "una linea en otra forma se deja");
  check(str(inner({2560, 1600}, 2048, 1536, no)) == "2560x1600" && str(inner({2560, 1600}, 2048, 1536, yes)) == "2048x1536", "una de 16:10, como la de 16:9");
  /* the Odyssey, 3840x2160 (2560x1440 logical), and others */
  check(str(inner({3840, 2160}, 2560, 1440, no)) == "3840x2160", "de vuelta en 16:9: lo de su linea");
  check(str(inner({2560, 1600}, 2560, 1440, yes)) == "2560x1440", "de vuelta en 16:9 con una linea de 16:10: 16:9");
  check(str(inner({2560, 1600}, 1920, 1200, yes)) == "2560x1600", "en un monitor 16:10, lo de su linea");
  check(str(inner({3840, 2160}, 1440, 2560, no)) == "3840x2160", "en un monitor girado no se toca");
  /* how it is fitted */
  check(scalerFor({3840, 2160}, 2048, 1536, {2048, 1536}) == 3 && scalerFor({3840, 2160}, 2048, 1536, {2560, 1600}) == 3, "4:3 y 16:10 con una linea de 16:9 en el CRT: fill");
  check(scalerFor({3840, 2160}, 2048, 1536, {2560, 1440}) == 2 && scalerFor({2560, 1600}, 2048, 1536, {2560, 1600}) == 2, "en la forma de su linea: fit");
  check(scalerFor({2560, 1600}, 2560, 1440, {2560, 1440}) == 3 && scalerFor({3840, 2160}, 2560, 1440, {3840, 2160}) == 2, "16:9 con una linea de 16:10 en el Odyssey: fill; lo suyo: fit");
  check(scalerOf("stretch") == 4 && scalerOf("") == 0, "el de su linea, de vuelta");
  /* gamescope's line */
  auto line = [](std::vector<std::string> a) { return gsmode::lineOf(a); };
  check(str(line({"gamescope", "-w", "3840", "-h", "2160", "-W", "3840", "-H", "2160", "-S", "fit", "-f", "--", "x", "-w", "1"}).own) == "3840x2160", "la linea de Raji");
  check(str(line({"gamescope", "-W", "2560", "-H", "1440", "-f", "--", "x"}).own) == "2560x1440" && str(line({"gamescope", "--", "x"}).own) == "1280x720", "sin -w -h y sin nada");
  check(str(line({"gamescope", "-h", "1080", "-H", "2160", "--"}).own) == "1920x1080" && line({"gamescope", "--scaler=stretch", "--"}).scaler == "stretch", "solo el alto; --scaler=");
  /* the bars */
  auto rows = [](int bar) {
    std::vector<uint8_t> r(256, 0);
    for (int y = std::max(0, bar); y < 256; y++) r[(size_t)y] = 80;
    return r;
  };
  check(barOf(rows(192), rows(192), rows(0)) == 192 && barOf(rows(300), rows(300), rows(0)) == -1, "la barra, con el contador de una esquina encima");
  auto run = [](Watch &w, int top, int bottom, int n) {
    int v = 0;
    for (int k = 0; k < n && !v; k++) v = w.look(top, bottom, 1536);
    return v;
  };
  {
    Watch w;
    check(run(w, 192, 192, 7) == 0 && run(w, 192, 192, 1) == -1, "barras de 16:9 ocho veces: no lo llena");
  }
  {
    Watch w;
    check(run(w, 128, 129, 8) == -1, "barras de 16:10: no lo llena");
  }
  {
    Watch w;
    check(run(w, 0, 0, 19) == 0 && run(w, 0, 3, 1) == 1, "imagen hasta el canto veinte veces: lo llena");
    check(run(w, 192, 192, 19) == 0 && run(w, 192, 192, 1) == -1, "pero el juego, luego, no: veinte seguidas lo corrigen");
  }
  {
    Watch w;
    check(run(w, -1, -1, 100) == 0 && run(w, 250, 250, 100) == 0 && run(w, 192, 60, 100) == 0, "todo negro, una escena de cine o algo a un lado: nada");
    check(run(w, 192, 192, 6) == 0 && run(w, 0, 0, 1) == 0 && run(w, 192, 192, 7) == 0, "una imagen llena entre medias empieza de nuevo");
  }
  /* what is kept */
  std::filesystem::create_directories(std::filesystem::path(path()).parent_path());
  std::filesystem::remove(path());
  check(of("730390").choice == kAuto && of("730390").fills == 0, "sin nada apuntado");
  check(learn("730390", false) && of("730390").fills == -1 && choose("", k1610) && of("730390").choice == k1610 && of("5").choice == k1610, "lo visto, y lo de todos los juegos");
  check(choose("730390", k43) && of("730390").choice == k43 && of("730390").fills == -1 && of("5").choice == k1610, "lo de este juego manda y lo visto se queda");
  check(choose("730390", kAuto) && of("730390").fills == -1 && choose("730390", kAuto) && of("730390").fills == 0, "Auto dos veces: se vuelve a mirar");
  noteOriginal((long)::getpid(), {3840, 2160});
  noteOriginal(1, {1280, 720});
  check(str(originalOf((long)::getpid())) == "3840x2160" && !originalOf(99999999).valid(), "lo que tenia antes un gamescope");
  std::printf("%s\n", bad ? "HAY FALLOS" : "todo bien");
  return bad ? 1 : 0;
}

/* prueba_aspect.cpp — the shape of a game on a 4:3 monitor (src/aspect.h): what size it is given on each monitor, what is told from
   the bars of the image, and gamescope's line. Without windows or card, and in a home of its own, made and deleted here: what is
   kept goes to ~/.config/spatialhub, and with the real one it would be written there.
   g++ -std=c++17 -O1 -Isrc tools/prueba_aspect.cpp src/util.cpp -o /tmp/aspect && /tmp/aspect   */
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
  std::string home = (std::filesystem::temp_directory_path() / "aspect-XXXXXX").string();
  if (!mkdtemp(home.data())) return 2;
  ::setenv("HOME", home.c_str(), 1);
  ::unsetenv("XDG_STATE_HOME");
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
  /* a line that says no size goes at the monitor's */
  check(line({"gamescope", "-f", "--force-grab-cursor", "--", "env", "A=1", "/usr/local/bin/odysseyvk", "juego", "x", "-w", "1"}).native &&
            line({"gamescope", "-F", "linear", "--", "/usr/bin/spatialhub", "game", "x"}).native,
        "canonical and legacy game wrappers both use the monitor's resolution without a size");
  check(line({"gamescope", "--", "/usr/bin/env", "NOTE=spatialhub game", "gamemoderun", "mangohud", "--dlsym", "/usr/bin/spatialhub", "game", "--", "x"}).native,
        "known launchers can forward to the native game wrapper");
  for (const auto &options : std::vector<std::vector<std::string>>{{}, {"--"}, {"-n", "5"}, {"-n+5", "--"}, {"--adjustment=-2"}, {"--adjustment", "7"}, {"-5"}}) {
    std::vector<std::string> args{"gamescope", "--", "env", "A=1", "/usr/bin/nice"};
    args.insert(args.end(), options.begin(), options.end());
    args.insert(args.end(), {"odysseyvk", "juego", "game.exe"});
    check(line(args).native, "nice forwards its child with a known adjustment or separator");
  }
  check(!line({"gamescope", "--", "nice", "-n", "spatialhub", "game", "x"}).native &&
        !line({"gamescope", "--", "nice", "--unknown", "odysseyvk", "juego", "x"}).native &&
        !line({"gamescope", "--", "nice", "--", "./launcher", "spatialhub", "game"}).native,
        "invalid nice options and arguments of its child never select native sizing");
  check(!line({"gamescope", "--", "./launcher", "--profile", "spatialhub", "game", "--windowed"}).native &&
            !line({"gamescope", "--", "env", "A=1", "gamemoderun", "./launcher", "odysseyvk", "juego"}).native &&
            !line({"gamescope", "--", "env", "-u", "spatialhub", "game"}).native,
        "launcher options and game arguments do not select native sizing");
  check(!line({"gamescope", "-W", "2560", "-H", "1440", "--", "odysseyvk", "juego", "x"}).native && !line({"gamescope", "--nested-width=1", "--", "odysseyvk", "juego"}).native &&
            !line({"gamescope", "-F", "fsr", "--", "odysseyvk", "juego"}).native && !line({"gamescope", "-U", "--", "odysseyvk", "juego"}).native &&
            !line({"gamescope", "-S", "fit", "--", "odysseyvk", "juego"}).native && !line({}).native,
        "with one, with a scaler, with something to upscale with or not readable: not");
  check(!line({"gamescope", "-f", "--", "x"}).native && !line({"gamescope", "-f", "--", "odysseyvk"}).native, "one that is not ours: not, nothing would size it before it starts");
  check(str(inner(nativeOn(3840, 2160), 3840, 2160, no)) == "3840x2160" && str(inner(nativeOn(3440, 1440), 3440, 1440, no)) == "3440x1440" && str(inner(nativeOn(2560, 1600), 2560, 1600, no)) == "2560x1600" &&
            str(inner(nativeOn(1440, 2560), 1440, 2560, no)) == "1440x2560",
        "the monitor's own, whatever its shape");
  check(str(inner(nativeOn(2048, 1536), 2048, 1536, nothing)) == "2048x1536" && str(inner(nativeOn(2048, 1536), 2048, 1536, no)) == "2048x1280" && str(inner(nativeOn(2048, 1536), 2048, 1536, {k169, 0})) == "2048x1152" &&
            str(inner(nativeOn(1600, 1200), 1600, 1200, yes)) == "1600x1200",
        "on a 4:3 one, the shape that is due, at its width");
  check(scalerFor({1280, 720}, 3840, 2160, {3840, 2160}) == 2 && scalerFor({1280, 720}, 3440, 1440, {3440, 1440}) == 3 && scalerFor({1280, 720}, 2048, 1536, {2048, 1536}) == 3, "and filling it: gamescope's own shape is 16:9");
  /* what is given to a game nothing is known of: 4:3 if it starts there; live, 16:10, unless it is known to follow */
  check(str(inner({3840, 2160}, 2048, 1536, nothing, false)) == "2560x1600" && str(inner({3840, 2160}, 2048, 1536, {kAuto, 0, -1}, false)) == "2048x1536", "pasado en marcha: 16:10; si se sabe que sigue, se prueba 4:3");
  check(str(inner({3840, 2160}, 2048, 1536, {kAuto, 0, 1}, true)) == "2560x1600" && str(inner({3840, 2160}, 2048, 1536, {kAuto, 1, 1}, true)) == "2048x1536", "uno fijo arranca en 16:10, o en 4:3 si se sabe que lo llena");
  /* the bars, and the shape of the image */
  auto rows = [](int bar) {
    std::vector<uint8_t> r(384, 0);
    for (int y = std::max(0, bar); y < 384; y++) r[(size_t)y] = 80;
    return r;
  };
  check(barOf(rows(192), rows(192)) == 192 && barOf(rows(192), rows(0)) == 0 && barOf(rows(400), rows(400)) == -1, "las barras");
  const Size crt{2048, 1536}, odyssey{3840, 2160};
  check(std::fabs(imageShape(crt, 192, 192, 0, 0) - 16.0 / 9.0) < 0.01 && std::fabs(imageShape(crt, 128, 128, 0, 0) - 1.6) < 0.01 && std::fabs(imageShape(odyssey, 0, 0, 192, 192) - 1.6) < 0.01, "la forma de la imagen");
  check(imageShape(crt, -1, 192, 0, 0) == 0.0 && imageShape(crt, 192, 60, 0, 0) == 0.0, "a oscuras o de un lado solo: no se sabe");
  auto run = [](Watch &w, double image, Size given, Size started, Kept k, int n, bool toggled = false) {
    Watch::Said v = Watch::kNothing;
    for (int i = 0; i < n && !v; i++) v = w.look(image, given, started, k, toggled);
    return v;
  };
  const double wide = 16.0 / 9.0;
  const Kept follows{kAuto, 0, kFollowsIt}, tryIt{kAuto, 0, kTryToggle};
  {
    Watch w;
    check(run(w, wide, {2560, 1600}, {3840, 2160}, no, 5) == Watch::kNothing && run(w, wide, {2560, 1600}, {3840, 2160}, no, 1) == Watch::kRigid, "Raji: se le da 16:10 y sigue en 16:9: no lo toma");
    check(run(w, wide, {2560, 1600}, {3840, 2160}, tryIt, 50) == Watch::kNothing, "con Alt+Enter por probar, se espera");
    check(run(w, wide, {2560, 1600}, {3840, 2160}, tryIt, 9, true) == Watch::kRigid, "probado y sigue en 16:9: fijo");
    check(run(w, 1.6, {2560, 1600}, {3840, 2160}, tryIt, 5, true) == Watch::kToggles, "o con Alt+Enter lo toma");
  }
  {
    Watch w;
    check(run(w, 1.6, {2560, 1600}, {3840, 2160}, nothing, 5) == Watch::kFollows, "uno que lo toma: sigue");
    check(run(w, 4.0 / 3.0, crt, {3840, 2160}, follows, 12) == Watch::kFills, "y luego llena el 4:3");
  }
  {
    Watch w;
    check(run(w, wide, crt, {3840, 2160}, follows, 15) == Watch::kDoesNot, "o pinta sus barras: no lo llena");
  }
  {
    Watch w;
    check(run(w, 1.6, crt, crt, nothing, 15) == Watch::kDoesNot, "arranco en 4:3 y pinta barras de 16:10: no lo llena");
  }
  {
    Watch w;
    check(run(w, 4.0 / 3.0, crt, crt, nothing, 44) == Watch::kNothing && run(w, 4.0 / 3.0, crt, crt, nothing, 1) == Watch::kFills, "arranco en 4:3 y lo llena");
  }
  {
    Watch w;
    check(run(w, 0.0, {2560, 1600}, {3840, 2160}, nothing, 50) == Watch::kNothing && run(w, 2.39, {2560, 1600}, {3840, 2160}, nothing, 50) == Watch::kNothing, "a oscuras o con barras de cine: nada");
    check(run(w, wide, {3840, 2160}, {2560, 1600}, nothing, 5) == Watch::kFollows, "de vuelta en el Odyssey, uno que sigue");
  }
  {
    Watch w;
    check(run(w, 1.6, {3840, 2160}, {2560, 1600}, nothing, 6) == Watch::kRigid, "de vuelta en el Odyssey con barras a los lados: no lo toma");
  }
  {
    Watch w;
    check(run(w, wide, {2560, 1600}, {2560, 1600}, no, 29) == Watch::kNothing && run(w, wide, {2560, 1600}, {2560, 1600}, no, 1) == Watch::kForces, "arranco en 16:10 y dibuja en 16:9: lo fuerza el juego");
    check(run(w, 1.6, {2560, 1600}, {2560, 1600}, no, 100) == Watch::kNothing, "arranco en 16:10 y va en 16:10: bien");
  }
  check(!Watch::needed({3840, 2160}, {3840, 2160}, nothing, false) && Watch::needed({2560, 1600}, {3840, 2160}, no, false) && !Watch::needed({2560, 1600}, {3840, 2160}, {kAuto, -1, kRigidIt}, false), "cuando hay algo que mirar");
  check(!Watch::needed({2560, 1600}, {3840, 2160}, tryIt, false) && Watch::needed({2560, 1600}, {3840, 2160}, tryIt, true) && !Watch::needed(crt, {3840, 2160}, {kAuto, 0, kTogglesIt}, false), "con Alt+Enter de por medio");
  /* what is kept */
  std::filesystem::create_directories(std::filesystem::path(path()).parent_path());
  std::filesystem::remove(path());
  check(of("730390").choice == kAuto && of("730390").fills == 0 && of("730390").rigid == 0, "sin nada apuntado");
  check(learn("730390", -1, 0) && learn("730390", 0, kTryToggle) && of("730390").rigid == kTryToggle && learn("730390", 0, kTogglesIt) && of("730390").rigid == kTogglesIt && learn("730390", 0, 1) && of("730390").fills == -1 && of("730390").rigid == 1 && choose("", k1610) && of("730390").choice == k1610 && of("5").choice == k1610, "lo visto, y lo de todos los juegos");
  check(choose("730390", k43) && of("730390").choice == k43 && of("730390").rigid == 1 && of("5").choice == k1610, "lo de este juego manda y lo visto se queda");
  check(choose("730390", kAuto) && of("730390").fills == -1 && choose("730390", kAuto) && of("730390").fills == 0 && of("730390").rigid == 0, "Auto dos veces: se vuelve a mirar");
  std::filesystem::remove(heldPath());
  hold((long)::getpid(), {{3840, 2160}, {2560, 1600}});
  hold(1, {{1280, 720}, {1280, 720}});
  check(str(heldOf((long)::getpid()).original) == "3840x2160" && str(heldOf((long)::getpid()).started) == "2560x1600" && !heldOf(99999999).valid(), "lo que tenia y con lo que arranco un gamescope");
  check(upscaled({1600, 1000}, 2048, 1536) == Size{2048, 1280} && upscaled({2560, 1600}, 2048, 1536) == Size{2048, 1280} && upscaled({1280, 960}, 2048, 1536) == Size{2048, 1536} &&
            upscaled({1920, 1080}, 2048, 1536) == Size{2048, 1152} && upscaled({1280, 960}, 1600, 1200) == Size{1600, 1200} && !upscaled({0, 0}, 10, 10).valid(),
        "what each shape is upscaled to, by the mode the monitor is in");
  std::filesystem::remove_all(home);
  std::printf("%s\n", bad ? "HAY FALLOS" : "todo bien");
  return bad ? 1 : 0;
}

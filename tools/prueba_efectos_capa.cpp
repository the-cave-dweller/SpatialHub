/* prueba_efectos_capa.cpp — (2.6.20) the effects inside the game: the config written for vkDaedalus's or vkBasalt's layer from the
   Efectos menu's settings (efectos::textoCapa), and that saving the effects rewrites the configs already there. Without a card or
   windows, in a home of its own, made and deleted here.
   g++ -std=c++17 -O1 -Isrc -Ithird_party/reshadefx tools/prueba_efectos_capa.cpp src/efectos.cpp src/ajuste.cpp src/util.cpp \
       BUILD/libreshadefx.a -o /tmp/capa && /tmp/capa   (BUILD: a configured build folder, `ninja reshadefx`) */
#include "efectos.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

static int failures = 0;
static void check(bool ok, const char *what, const std::string &got = std::string()) {
  if (!ok) ++failures;
  std::printf("%s  %s%s%s\n", ok ? "ok   " : "FAIL ", what, ok || got.empty() ? "" : "\n         ", ok ? "" : got.c_str());
}
static bool has(const std::string &s, const char *x) { return s.find(x) != std::string::npos; }
static std::string readAll(const std::string &path) {
  std::ifstream f(path);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

int main() {
  std::string home = (std::filesystem::temp_directory_path() / "capa-XXXXXX").string();
  if (!mkdtemp(home.data())) return 2;
  ::setenv("HOME", home.c_str(), 1);
  for (const char *v : {"XDG_STATE_HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME"}) ::unsetenv(v);

  efectos::Ajustes a;
  a.puestos = true;
  a.lista.push_back({"CRT", false, {{"Gamma", "2.4"}}, {{"PI", "3.14"}}});
  a.lista.push_back({"DPX", true, {{"Saturation", "2.25"}, {"Angle[1]", "0.2"}}, {}});
  a.lista.push_back({"Missing", true, {}, {}});
  a.lista.push_back({efectos::kReescalado, true, {}, {}});
  const std::map<std::string, std::string> disp = {{"CRT", "/fx/Shaders/CRT.fx"}, {"DPX", "/fx/Shaders/SweetFX/DPX.fx"}};
  std::string t = efectos::textoCapa(a, disp, "/fx", true, "300");
  check(has(t, "\neffects = CRT:DPX\n") && has(t, "\ndisabledEffects = CRT\n"), "vkDaedalus: the whole list, the off ones in disabledEffects", t);
  check(has(t, "\nCRT = /fx/Shaders/CRT.fx\n") && has(t, "\nDPX = /fx/Shaders/SweetFX/DPX.fx\n") && has(t, "\nDPX.Angle[1] = 0.2\n") && has(t, "\nCRT@PI = 3.14\n"),
        "each effect with its path, its values and its #defines", t);
  check(!has(t, "Missing") && !has(t, efectos::kReescalado), "what is not in the folder, and the video upscaling, stay out", t);
  check(has(t, "\nenableOnLaunch = true\n") && has(t, "\ndepthCapture = off\n") && has(t, "\nreshadeIncludePath = /fx/Shaders\n") &&
            has(t, "\nreshadeTexturePath = /fx/Textures\n"),
        "on at launch, without the depth, and with the folders", t);
  t = efectos::textoCapa(a, disp, "/fx", false, "300");
  check(has(t, "\neffects = DPX\n") && !has(t, "disabledEffects") && !has(t, "CRT") && !has(t, "@"), "vkBasalt: only those that are on, and no #defines it does not know", t);
  a.puestos = false;
  check(has(efectos::textoCapa(a, disp, "/fx", true, "300"), "\nenableOnLaunch = false\n"), "the general switch off: the layer starts with them off");

  /* written, and rewritten when the effects are saved (with an effect in the folder, which is made here the first time) */
  const std::string folder = efectos::carpeta();
  std::ofstream(folder + "/Shaders/Clarity.fx") << "// a test effect\n";
  check(efectos::disponibles().count("Clarity") == 1, "the effects folder of this home has the test effect", folder);
  const std::string layer = home + "/.config/spatialhub/effects/layer/";
  std::string err;
  check(efectos::escribirCapa("300", layer + "300.conf", true, &err) && has(readAll(layer + "300.conf"), "for vkDaedalus"), "written for a game", err);
  check(efectos::escribirCapa("301", layer + "301.conf", false, &err) && has(readAll(layer + "301.conf"), "for vkBasalt"), "and for another", err);
  efectos::Ajustes all;
  all.puestos = true;
  all.lista.push_back({"Clarity", true, {{"Strength", "0.7"}}, {}});
  check(efectos::guardar("", all, &err), "everybody's saved", err);
  check(has(readAll(layer + "300.conf"), "Clarity.Strength = 0.7") && has(readAll(layer + "301.conf"), "Clarity.Strength = 0.7") &&
            has(readAll(layer + "301.conf"), "for vkBasalt"),
        "the games that take everybody's follow them, each for its own layer", readAll(layer + "300.conf"));
  efectos::Ajustes own = all;
  own.lista[0].valores = {{"Strength", "0.2"}};
  check(efectos::guardar("300", own, &err), "a game's own saved", err);
  all.lista[0].valores = {{"Strength", "0.9"}};
  check(efectos::guardar("", all, &err), "everybody's saved again", err);
  check(has(readAll(layer + "300.conf"), "Clarity.Strength = 0.2") && has(readAll(layer + "301.conf"), "Clarity.Strength = 0.9"),
        "the game with its own keeps them; the other follows everybody's", readAll(layer + "300.conf"));
  check(efectos::quitarPropios("300") && has(readAll(layer + "300.conf"), "Clarity.Strength = 0.9"), "back to everybody's, its layer config too",
        readAll(layer + "300.conf"));

  std::filesystem::remove_all(home);
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all right");
  return failures ? 1 : 0;
}

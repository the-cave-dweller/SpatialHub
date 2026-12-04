#include "integraciones.h"

#include <cstdio>

int main(int argc, char **) {
  integ::Estado state;
  state.juegos["101"].nfExe = "Saved Game.exe";
  state.juegos["104"].nfExe = "Old.exe";
  const auto check = [&](const char *id, const char *expected) {
    const auto actual = integ::exeDe(state, id);
    if (actual == expected) return true;
    std::fprintf(stderr, "App %s: expected '%s', got '%s'\n", id, expected, actual.c_str());
    return false;
  };
  if (argc > 1) return check("101", "Saved Game.exe") ? 0 : 1;
  return check("101", "Saved Game.exe") && check("102", "") && check("103", "") &&
         check("104", "Game A.exe,Game B.exe") && check("105", "Game (Linux)") ? 0 : 1;
}

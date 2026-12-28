// c++ -std=c++17 -Iinclude -Isrc tools/test_pad_cover.cpp -o /tmp/test-pad-cover
#include "pad_cover.h"

#include <cassert>
#include <cstdio>

int main() {
  Hud::State s;
  s.panel = s.pad = true;
  s.pestana = 1;
  s.pestanas = {"", "Games", "Integrations", "Settings"};
  s.pestanaGris.assign(4, false);
  s.items.resize(2);
  auto &cover = s.items[1];
  cover.tipo = Hud::ItemPanel::Juego;
  cover.ayudas = {"Game options"};
  const std::vector<std::string> ids{"", "juego:store:42"};
  assert(padcover::target(s, ids, 1, "") == ids[1]);
  assert(padcover::target(s, ids, -1, "").empty());
  assert(padcover::target(s, ids, 2, "").empty());
  assert(padcover::target(s, ids, 0, "").empty());
  assert(padcover::target(s, {}, 1, "").empty());
  assert(padcover::target(s, {"", "other:42"}, 1, "").empty());
  cover.gris = true;
  assert(!padcover::available(s, 1));
  cover.gris = false;
  cover.ayudas[0].clear();
  assert(!padcover::available(s, 1));
  cover.ayudas[0] = "Game options";
  s.padCarousel = true;
  assert(padcover::target(s, ids, 1, "other") == "juego:other");
  assert(padcover::target(s, ids, 1, "").empty());
  for (bool carousel : {false, true}) {
    s.padCarousel = carousel;
    auto blocked = [&] { assert(padcover::target(s, ids, 1, "other").empty()); };
    s.picker.on = true; blocked(); s.picker.on = false;
    s.makoOffer.on = true; blocked(); s.makoOffer.on = false;
    s.menuIdioma = true; blocked(); s.menuIdioma = false;
    s.chipMenu = 0; blocked(); s.chipMenu = -1;
    s.teselaMenu = 0; blocked(); s.teselaMenu = -1;
    s.desplegado = 0; blocked(); s.desplegado = -1;
    s.onDesktop = false; blocked(); s.onDesktop = true;
    s.pestanaGris[2] = true; blocked(); s.pestanaGris[2] = false;
    s.pestana = 5; blocked(); s.pestana = 1;
    s.padPointer = true; blocked(); s.padPointer = false;
    assert(!padcover::target(s, ids, 1, "other").empty());
  }
  s.padCarousel = false;
  const std::vector<std::string> duplicates{"", "juego:store:42", "", "juego:store:42"};
  assert(padcover::returnRow(duplicates, 3, ids[1]) == 3);
  assert(padcover::returnRow(duplicates, 2, ids[1]) == 1);
  assert(padcover::returnRow(duplicates, 3, "juego:removed") == -1);
  std::puts("PASS cover and carousel shortcuts, disabled controls, pointer and modal guards");
}

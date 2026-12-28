// c++ -std=c++17 -Iinclude -Isrc tools/test_pad_order.cpp -o test_pad_order
#include "pad_order.h"
#include <cassert>
#include <cstdio>

int main() {
  Hud::State s;
  s.panel = s.marco = s.pad = true;
  s.pestana = 5;
  s.teselas = {{"tracking", "Tracking"}, {"stats", "FPS"}, {"language", "Language"}};
  using Item = Hud::ItemPanel;
  const auto effect = [](const char *name, int index) {
    Item item;
    item.tipo = Item::Interruptor;
    item.arrastrable = item.plegable = true;
    item.rotulo = name;
    item.bloque = index;
    return item;
  };
  s.items = {effect("A", 0), Item{}, Item{}, effect("B", 2), effect("C", 4)};
  padorder::Move m;
  Hud::PadTarget t;
  t.hit = Hud::HitPanelItem;
  t.item = 3; t.sub = 1;
  s.corrida = 45.0f;
  assert(m.arm(s, t) && m.valid(s));
  assert(!s.padOrder.active());
  m.start(s);
  assert(s.padOrder.slot == 1 && s.padOrder.count == 3);
  assert(!m.step(s, 1, 0));
  assert(m.step(s, 0, 1) && !m.step(s, 0, 1));
  assert(m.destination(s) == 4 && m.change(s).sub == 204 && m.change(s).item == 3);
  assert(m.step(s, 0, -1) && m.change(s).hit == Hud::HitNone);
  assert(m.step(s, 0, -1) && !m.step(s, 0, -1));
  assert(m.destination(s) == 0 && m.change(s).sub == 200);
  s.corrida = 160;
  m.cancel(s);
  assert(!s.padOrder.active() && s.corrida == 45 && s.padItem == 3 && s.padSub == 1);
  assert(s.items[0].rotulo == "A" && s.items[3].rotulo == "B");
  puts("PASS effects skip child controls, respect filtered chain positions, clamp and cancel");
  assert(m.arm(s, t));
  m.start(s);
  std::swap(s.items[0], s.items[4]);
  assert(!m.valid(s) && m.change(s).hit == Hud::HitNone);
  m.cancel(s);
  std::swap(s.items[0], s.items[4]);
  t.sub = 3;
  assert(!m.arm(s, t));
  t.item = 1; t.sub = 0;
  assert(!m.arm(s, t));
  t.hit = Hud::HitPanelTesela; t.item = -1; t.sub = 1001;
  assert(!m.arm(s, t));
  t.sub = 1;
  assert(m.arm(s, t));
  m.start(s);
  assert(!m.step(s, 0, 1) && m.step(s, 1, 0) && !m.step(s, 1, 0));
  assert(m.change(s).hit == Hud::HitPanelTileMoved && m.change(s).sub == 2 && m.change(s).item == 1);
  assert(s.teselas[1].id == "stats");
  std::swap(s.teselas[0], s.teselas[2]);
  assert(m.change(s).hit == Hud::HitNone);
  m.cancel(s);
  assert(m.arm(s, t));
  m.start(s);
  s.makoOffer.on = true;
  assert(!m.valid(s) && m.change(s).hit == Hud::HitNone);
  m.cancel(s);
  assert(!m.arm(s,t));
  s.makoOffer.on = false;
  s.padPointer = true;
  assert(!m.arm(s,t));
  s.padPointer = false;
  s.teselas[1].apagada = true;
  assert(!m.arm(s,t));
  puts("PASS title bar, unchanged order before confirmation, menu arrows, stale targets and modal guards");
}

#include "fx_modules.h"
#include "viewer_guard.h"

#include <cassert>
#include <iostream>
#include <sstream>

struct Fx {
  std::string nombre;
  bool activo = true;
  int value = 0;
};
struct Texture {
  std::string unique_name = "Kernel::tFlow", semantic;
  bool render_target = false, storage_access = false;
  int type = 2, format = 3, width = 160, height = 90, depth = 1, levels = 1;
};
struct Ui {
  struct Hud {
    bool oemPill = true, oemAsk = true;
    int depthSource = 4;
    Hud &state() { return *this; }
  } hud;
  bool inputChanged = false, oemOn = true, layerPresent = true, oemFromMemory = true, alternarModelo = true;
  int oemAsked = 1, oemAnswer = 1, depthSourceAsked = 3;
};

int main() {
  namespace guard = viewerguard;
  for (int i = 0; i < 8; ++i)
    assert(guard::outside(i & 1, i & 2, !(i & 4)) == (i != 0));
  for (int row = 0; row <= 16; ++row)
    assert(guard::frameControl(row, 0) == (row == 0 || row == 2 || row == 3 || row == 6));
  for (int code=2; code<=6; ++code) assert(guard::frameControl(0, code));
  assert(!guard::frameControl(0, 7));
  assert(guard::frameControl(2, 5) && guard::frameControl(2, 6) && guard::frameControl(2, 7) && !guard::frameControl(2, 8));
  assert(guard::frameControl(3, 3) && !guard::frameControl(6, 3));
  assert(!guard::frameControl(6, -1));
  Ui ui;
  guard::suppressGameDepth(ui);
  assert(ui.inputChanged && !ui.hud.oemAsk && !ui.hud.oemPill && !ui.hud.depthSource);
  assert(!ui.layerPresent && !ui.oemOn && !ui.oemAsked && !ui.oemAnswer && !ui.depthSourceAsked && !ui.alternarModelo);
  std::istringstream config("[10]\nefectos_solo_visor = 0\n[101]\r\n efectos_solo_visor = 1\r\n[2]\nefectos_solo_visor=0\n");
  assert(guard::requested(config, "101"));
  config.clear();
  config.seekg(0);
  assert(!guard::requested(config, "10"));

  std::vector<Fx> input{{"first"}, {"lumenite_LSAO"}, {"lumenite_SSSR"}, {"lumenite_Kernel", true, 7},
                        {"lumenite_PocketAO"}, {"lumenite_TRAA", false}, {"last"}};
  const auto chain = fxmodules::ordered(input);
  assert(chain.size() == 7 && chain[0].nombre == "first" && chain.back().nombre == "last");
  assert(chain[1].nombre == "lumenite_Kernel" && chain[1].value == 7 && chain[2].nombre == "lumenite_LSAO");
  assert(chain[4].nombre == "lumenite_PocketMV" && chain[5].nombre == "lumenite_PocketAO");
  assert(input[1].nombre == "lumenite_LSAO" && input[3].value == 7);
  assert(fxmodules::ordered(std::vector<Fx>{{"lumenite_TRAA", false}}).empty());
  assert(fxmodules::ordered(std::vector<Fx>{{"lumenite_AnamorphicBloom"}}).size() == 1);
  assert(!fxmodules::viewerModule("unknown") && !fxmodules::viewerModule("foo.addon64"));
  Texture source, sampler;
  source.render_target = true;
  assert(fxmodules::compatible(source, sampler));
  sampler.width++;
  assert(!fxmodules::compatible(source, sampler));
  sampler = {};
  sampler.unique_name = "PocketMV::tFlow";
  assert(!fxmodules::compatible(source, sampler));
  sampler = {};
  sampler.render_target = true;
  assert(!fxmodules::compatible(source, sampler));
  std::cout << "FX dependencies and viewer guard passed\n";
}

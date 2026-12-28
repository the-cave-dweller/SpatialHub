// Use a fresh temporary HOME and set SPATIALHUB_GAME_EFFECTS to assets/game-effects.
#include "efectos.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <iostream>

int main() {
  namespace fs=std::filesystem;
  using namespace efectos;
  if (!std::getenv("SPATIALHUB_GAME_EFFECTS") || !std::getenv("SPATIALHUB_TEST_EMPTY_HOME") ||
      fs::exists(carpetaPropia()) || fs::exists(rutaAjustes(""))) return 2;
  assert(!cargar(kDesktop).puestos && !cargar(kVideos).puestos);
  const auto a = cargar("100");
  assert(!a.propio && a.puestos && a.lista.size()==2);
  assert(a.lista[0].nombre=="Clarity" && a.lista[0].activo && a.lista[0].valores.empty());
  assert(a.lista[1].nombre=="RGB Sharpening" && a.lista[1].activo);
  const auto &e=a.lista[1];
  assert(*e.valor("MAX_SHARPEN_STRENGTH")=="0.2" && *e.valor("rgb_sharpening_strength")=="5.1");
  assert(*e.valor("luma_sharpening_strength")=="20.6" && *e.valor("SHARPEN_RADIUS")=="0.1");
  const auto m=disponibles();
  assert(m.size()==2 && gamePack()==GamePack::Installed);
  for(const auto &p:m) {
    auto program=compilar(p.second,3840,2160,{});
    if(!program->ok) std::cerr << p.first << " " << program->error << "\n";
    assert(program->ok && !program->spirv.empty());
  }
  std::string why;
  Ajustes saved;
  assert(guardar("101",saved,&why));
  assert(!cargar("101").puestos);
  assert(setGamePack(false,&why) && gamePack()==GamePack::Available);
  assert(!cargar("100").puestos && disponibles().empty());
  assert(setGamePack(true,&why) && gamePack()==GamePack::Installed);
  assert(cargar("100").puestos && !cargar("101").puestos && !cargar(kVideos).puestos);
  assert(aLaPapelera(m.at("Clarity"),nullptr,&why));
  assert(cargar("100").lista.size()==1 && disponibles().size()==1);
  assert(setGamePack(false,&why) && setGamePack(true,&why));
  assert(cargar("100").lista.size()==1);
  assert(sacarDePapelera("Clarity.fx",nullptr,&why));
  assert(cargar("100").lista.size()==2);
  assert(guardar("",saved,&why) && !cargar("102").puestos);
  std::ofstream(carpeta()+"/Shaders/Clarity.fx") << "// user";
  assert(setGamePack(false,&why) && fs::exists(carpeta()+"/Shaders/Clarity.fx"));
  assert(setGamePack(true,&why) && !cargar("102").puestos && !cargar(kDesktop).puestos);
  std::cout << "Game pack: 4K SPIR-V, defaults, scope, user overrides, removal and restore OK\n";
}

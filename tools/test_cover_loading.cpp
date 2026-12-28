// Linux integration test. Link against the panel objects except panel_main.
#include "preferencias.h"
#include "panel_cache.h"
#include <png.h>
#undef NDEBUG
#include <cassert>
#include <fstream>
#include <iostream>

int main() {
  namespace fs = std::filesystem;
  char path[]="/tmp/spatialhub-covers-XXXXXX";
  assert(mkdtemp(path));
  const fs::path home(path), root=home/".local/share/Steam", apps=root/"steamapps";
  const auto cache=root/"appcache/librarycache", config=root/"userdata/1/config";
  fs::create_directories(apps);
  fs::create_directories(config/"grid");
  std::ofstream(apps/"libraryfolders.vdf")<<"\"libraryfolders\" {}";
  setenv("HOME",path,1);
  setenv("XDG_CACHE_HOME",(home/"cache").c_str(),1);
  setenv("ODYSSEYVK_STEAM_RAIZ",root.c_str(),1);
  setenv("ODYSSEYVK_STEAM_LOCALCONFIG",(config/"localconfig.vdf").c_str(),1);
  unsetenv("SPATIALHUB_NO_PANEL_CACHE");

  auto png=[](const fs::path &p,int w,int h,uint8_t shade) {
    fs::create_directories(p.parent_path());
    std::vector<uint8_t> pixels(w*h*4,shade);
    for (size_t i=3;i<pixels.size();i+=4) pixels[i]=255;
    png_image image{};
    image.version=PNG_IMAGE_VERSION;
    image.format=PNG_FORMAT_RGBA;
    image.width=w;
    image.height=h;
    assert(png_image_write_to_file(&image,p.c_str(),0,pixels.data(),0,nullptr));
    png_image_free(&image);
  };
  auto verify=[](uint8_t shade,int width,int height,bool reused=false) {
    prefs::Juego game;
    game.id="31";
    panelcache::BatchScope batch;
    prefs::loadPanelCover(game);
    assert(game.cara && game.caraW==280 && game.caraH==420);
    assert(game.cara->at((210*280+140)*4)==shade);
    assert(batch.counters.reused==size_t(reused));
    assert(batch.counters.saved==size_t(!reused) && batch.counters.decoded==size_t(!reused));
    std::vector<uint8_t> pixels;
    int w=0,h=0;
    assert(prefs::coverWhole(game.id,pixels,w,h));
    assert(w==width && h==height && pixels.at(((h/2)*w+w/2)*4)==shade);
  };
  std::ofstream(apps/"appmanifest_31.acf")<<"\"AppState\" { \"appid\" \"31\" \"installdir\" \"Example Game\" }";
  // Generate a stable local poster when there is no art at all, then
  // invalidate it on a rename and replace it when a real file arrives.
  auto load=[](const std::string &name, bool hit) {
    prefs::Juego game;
    game.id="31"; game.nombre=name;
    panelcache::BatchScope batch;
    prefs::loadPanelCover(game);
    assert(game.cara && game.caraW==280 && game.caraH==420);
    assert(batch.counters.reused==size_t(hit) && batch.counters.saved==size_t(!hit));
    std::vector<uint8_t> whole;
    int w=0,h=0;
    assert(prefs::coverWhole(game.id,whole,w,h,name));
    assert(w==280 && h==420 && whole==*game.cara);
    return whole;
  };
  auto missing=load("Example: Edition",false);
  assert(missing==load("Example: Edition",true));
  assert(missing!=load("Other name",false));
  png(apps/"common/Example Game/ExampleGame.png",32,32,135);
  auto icon=load("Example: Edition",false);
  assert(icon!=missing && icon==load("Example: Edition",true));
  assert(icon!=load("Other name",false));
  verify(135,280,420);
  verify(135,280,420,true);
  auto portrait=cache/"31/library_600x900.jpg", custom=config/"grid/31p.png";
  png(portrait,200,300,101);
  verify(101,200,300);
  verify(101,200,300,true);
  png(portrait,220,330,102);
  verify(102,220,330);
  png(custom,400,400,182);
  verify(182,400,600);
  verify(182,400,600,true);
  png(custom,300,450,202);
  verify(202,300,450);
  std::ofstream(custom,std::ios::binary)<<"not a PNG";
  verify(102,220,330,true);
  std::ofstream(portrait,std::ios::binary)<<"broken JPEG";
  png(cache/"31_library_capsule.png",320,480,203);
  verify(203,320,480);
  fs::remove_all(home);
  std::cout<<"Thumbnail, preview, cache reuse, new artwork, signature and corrupt-file recovery passed\n";
}

// Standalone C++17 smoke test for Linux and Windows.
#include "cover_art.h"
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>

int main() {
  namespace fs = std::filesystem;
  const auto root=fs::temp_directory_path()/("cover-fixture-"+std::to_string(
    std::chrono::steady_clock::now().time_since_epoch().count()));
  assert(fs::create_directory(root));
  const auto cache=root/"appcache"/"librarycache", app=cache/"31";
  const auto grid=root/"config"/"grid", custom=grid/"31p.png";
  const auto portrait=app/"nested"/"library_600x900.jpg", alt=app/"library_capsule.PNG";
  const auto flat=cache/"31_library_600x900.jpg", header=app/"header.jpg";
  const auto album=app/(std::string(40,'a')+".jpg"), icon=app/(std::string(40,'b')+".jpg");
  auto write=[](const fs::path &p,size_t n=1) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p,std::ios::binary);
    f<<std::string(n,'T');
    assert(f.good());
  };
  for (const auto &file:{custom,portrait,alt,flat,header,icon}) write(file);
  write(album,33000);
  const std::vector<fs::path> order{custom,portrait,alt,flat,album,header,icon};
  std::vector<fs::path> seen;
  auto tryFile=[&](const std::string &file) {
    seen.push_back(fs::u8path(file));
    return seen.back()==icon;
  };
  const auto home=coverart::utf8(root), config=coverart::utf8(grid.parent_path()/"localconfig.vdf");
  assert(!coverart::steam(home,"../31",config,tryFile) && seen.empty());
  assert(coverart::steam(home,"31",config,tryFile) && seen==order);
  assert(coverart::steam(home,"31",{},[&](const std::string &file) {
    assert(fs::u8path(file)==portrait);
    return true;
  }));
  const auto apps=root/"steamapps", game=apps/"common"/fs::u8path("Example Game \xc3\xa9");
  write(game/"ExampleGame.png");
  write(game/"icon.png");
  write(game/"screenshot.png");
  seen.clear();
  for (const char *bad:{"","..","../Example","x\\y","Z:bad"})
    assert(!coverart::installIcon(apps,bad,tryFile) && seen.empty());
  assert(!coverart::installIcon(apps,coverart::utf8(game.filename()),tryFile));
  assert(seen.size()==2 && seen[0]==game/"ExampleGame.png" && seen[1]==game/"icon.png");
  int w=32,h=32;
  std::vector<uint8_t> rgba(w*h*4,0);
  for (int y=6;y<26;++y) for (int x=6;x<26;++x)
    for (int c=0;c<4;++c) rgba[(y*w+x)*4+c]=255;
  coverart::frame(rgba,w,h);
  assert(w==280 && h==420 && rgba.size()==280*420*4);
  assert(rgba.front()<100 && rgba[(135*280+140)*4]==255 && rgba[(385*280+140)*4]<90);
  for (size_t a=3;a<rgba.size();a+=4) assert(rgba[a]==255);
  // Opaque photographs use the entire width. The old box had dark margins.
  w=h=48;
  rgba.assign(w*h*4,175);
  for (size_t i=3;i<rgba.size();i+=4) rgba[i]=255;
  coverart::frame(rgba,w,h);
  assert(w==280 && h==420 && rgba[140*280*4]==175 && rgba[(140*280+279)*4]==175);
  const auto background=[](unsigned seed) {
    std::vector<uint8_t> pixels;
    int x=0,y=0;
    coverart::backdrop(pixels,x,y,seed);
    assert(x==280 && y==420);
    return pixels;
  };
  assert(background(4)==background(4) && background(4)!=background(9));
  w=64; h=96;
  rgba.assign(w*h*4,255);
  coverart::frame(rgba,w,h);
  assert(w==64 && h==96);
  w=400; h=400;
  rgba.assign(w*h*4,255);
  coverart::frame(rgba,w,h);
  assert(w==400 && h==400);
  const auto square=rgba;
  coverart::album(rgba,w,h);
  assert(w==400 && h==600 && rgba.size()==size_t(w)*h*4);
  assert(std::equal(square.begin(),square.end(),rgba.begin()+100*400*4));
  assert(rgba.front()<80 && rgba[rgba.size()-4]<80 && rgba[99*400*4]==255);
  w=h=257;
  rgba.assign(w*h*4,255);
  coverart::album(rgba,w,h);
  assert(w==257 && h==386 && rgba.size()==size_t(w)*h*4);
  fs::remove_all(root);
  std::cout<<"Artwork priority, fallback, path checks and framing passed\n";
}

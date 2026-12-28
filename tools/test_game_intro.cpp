// CPU-only launch card and settings checks. Link with the panel objects except panel_main.
// Supply a fresh HOME for --settings. --layer is for a separate test compositor.
#include "../src/game_intro.h"
#include "../src/overlay.h"
#include "../src/preferencias.h"
#include "../src/idioma.h"
#include "../src/ajuste.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <set>
#include <cstdio>

static void check(bool ok, const char *what) {
  if (!ok) throw std::runtime_error(what);
}
static gameintro::Cover demo() {
  gameintro::Cover art;
  art.w = 420; art.h = 630;
  for (int j=0; j<art.h; ++j) for (int i=0; i<art.w; ++i) {
    const float x = float(i)/art.w, y = float(j)/art.h;
    const bool sun = std::hypot(x-.62f,(y-.38f)*1.5f) < .24f;
    int r = sun ? 255 : int(18+191*y), g = sun ? 221 : int(32+88*y), b = sun ? 166 : int(104+68*y);
    for (int k=0;k<4;++k) if (y>.48f+.117f*k+.07f*std::sin(x*6+k*3.8f)+.023f*std::sin(x*26+k*6.f))
      r=84-23*k,g=43-9*k,b=122-21*k;
    for (int channel : {r,g,b,255}) art.rgba.push_back(uint8_t(channel));
  }
  return art;
}
static void preview(const std::string &path, const gameintro::Card &card, const std::vector<uint32_t> &image) {
  std::ofstream file(path,std::ios::binary);
  file << "P6\n" << card.w << " " << card.h << "\n255\n";
  for (auto p : image) {
    auto q = gameintro::over(0xff364151,p);
    for (int shift : {16,8,0}) file.put(char(q>>shift));
  }
  check(bool(file),"preview");
}
int main(int argc, char **argv) {
  using namespace gameintro;
  auto art = demo();
  const std::string title = "Solstice Valley";
  if (argc == 3 && std::string(argv[1])=="--layer") {
    std::atomic<bool> cancelled{false};
    return Overlay::showGameIntro(argv[2],art,title,true,false,cancelled) ? 0 : 1;
  }
  if (argc == 2 && std::string(argv[1])=="--settings") {
    std::string msg;
    bool close = false;
    check(!std::filesystem::exists(ajuste::rutaServeConf()),"requires a fresh config");
    check(prefs::leer().gameIntro,"on by default");
    check(prefs::aplicar("game_intro",0,0,true,{},&msg,&close) && !prefs::leer().gameIntro,"off persisted");
    check(prefs::aplicar("game_intro",0,0,true,{},&msg,&close) && prefs::leer().gameIntro,"on persisted");
    check(!close,"no restart");
  }
  const auto card = compose(art,title,1920,1080,true);
  check(card.w>0 && card.h>0 && card.logicalW<500 && card.logicalH<240,"compact geometry");
  dashboard::Game playing{"sample",title,std::make_shared<std::vector<uint8_t>>(art.rgba),art.w,art.h};
  preparePlayingPanel(playing,"Now Playing");
  check(playing.panel && playing.panel->coverW>0,"active game mat");
  const auto original = compose(art,title,1920,1620,true);
  const auto &panel = *playing.panel;
  check(panel.w==original.w && panel.h==original.h && panel.center==original.paneCenter &&
        panel.coverW==original.cw && panel.coverH==original.ch,"same launch card and cover geometry");
  check(panel.rgba.size()==size_t(panel.w)*panel.h*4,"dashboard texture");
  const auto english = playing.panel;
  preparePlayingPanel(playing,"Jugando ahora");
  check(playing.panel && playing.panel->rgba!=english->rgba,"localized heading");
  playing.pixels.reset();
  preparePlayingPanel(playing,"Jugando ahora");
  check(playing.panel && !playing.panel->coverW,"text-only fallback");
  // The jacket's drop shadow must fade continuously beyond the glass.
  for (int y=0; y<card.h; ++y) {
    if (std::abs(y-card.cy) < card.ch*.5f) continue;
    const int a = card.pixels[y*card.w+int(card.cx)] >> 24;
    const int prev = y ? int(card.pixels[(y-1)*card.w+int(card.cx)] >> 24) : 0;
    check(std::abs(a-prev)<12 && (y!=card.h-1 || !a),"unclipped shadow");
  }
  check(compose(art,"",1920,1080,true).pixels.empty(),"missing title");
  check(!compose({},"A long title without artwork",1280,720,false).pixels.empty(),"missing cover");
  check(!compose(art,"日出の谷 · Пролог · La forêt",3840,2160,true).pixels.empty(),"title scripts");
  std::set<std::string> labels;
  for (int lang=0;lang<idioma::kLenguas;++lang) {
    idioma::poner(lang);
    labels.insert(idioma::tr("Mostrar portada al iniciar un juego"));
    check(compose(art,title,1920,1080,true).pixels==card.pixels,"library title unchanged");
  }
  check(labels.size()==idioma::kLenguas,"localized setting");
  const double position[3] = {22,4,55};
  Motion m;
  int corners=0;
  std::vector<uint32_t> pixels(card.pixels.size());
  std::ofstream clip;
  if (argc==3 && std::string(argv[1])=="--clip") clip.open(argv[2], std::ios::binary);
  std::vector<uint32_t> frame;
  if (clip.is_open()) frame.resize(size_t(card.w)*card.h);
  for (int i=0; i<=152; ++i) {
    m.update(i*.025,true,false,position);
    if (std::abs(m.x)>.3f && std::abs(m.y)>.3f) corners |= 1<<((m.x>0)+2*(m.y>0));
    render(card,pixels.data(),m);
    if (i==0 || i==152) check(std::all_of(pixels.begin(),pixels.end(),[](uint32_t p){return !p;}),"fade");
    if (clip.is_open() && i<152) {
      for (size_t n=0; n<frame.size(); ++n) frame[n]=over(0xff364151,pixels[n]);
      clip.write(reinterpret_cast<const char *>(frame.data()),frame.size()*sizeof(frame[0]));
      check(bool(clip),"test video frame");
    }
    if (i==24 && argc==3 && std::string(argv[1])=="--preview") preview(argv[2],card,pixels);
  }
  check(corners==15,"four-corner fallback");
  Motion face;
  for (int i=0;i<56;++i) face.update(i*.025,true,true,position);
  check(face.x>.8 && std::abs(face.y)<.01,"tracked placement");
  face.update(1.5,false,true,position);
  check(face.x==0 && face.y==0 && face.opacity==1,"reduced motion");
  std::puts("Game intro checks passed");
}

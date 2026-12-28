// Link against the same objects as test_desktop_home_panel.cpp.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "vkui.h"
#include "panel_keyboard.h"
#include <cassert>
#include <cstdio>

int main() {
  Hud hud;
  std::string error;
  assert(hud.buildAtlas(&error));
  auto &state = hud.state();
  auto &wheel = state.padLauncher;
  wheel.visible = true;
  auto &d = state.dashboard;
  d.reset(wheel);
  for (int i=0; i<24; ++i) d.games.push_back({std::to_string(i), std::string(1, 'A'+i)});
  d.indexGames();
  d.page = dashboard::Games;
  d.compose(wheel);
  assert(d.browsing() && d.currentLetter() == 0);
  double now = 1;
  for (int hz : {60, 165, 30, 120, 0}) {
    hud.animaciones(hz > 0);
    for (bool open : {false,true,false,true,false}) {
      d.active = open;
      int flips = 0;
      bool settled = false;
      for (int frame=0; frame<(hz ? hz : 5); ++frame) {
        if (open && frame == hz/2 && hz) d.selectCover(23);
        if (open && frame == hz*3/4 && hz) d.selectCover(0);
        hud.relojDePrueba(now += 1. / std::max(hz,1));
        hud.begin(1280,720);
        float x, y, radius;
        hud.padLauncherArea(&x,&y,&radius);
        const bool reached = (radius > .5f) == open;
        if (settled && !reached) ++flips;
        settled = reached;
      }
      std::printf("%d Hz, open %d, reversals %d, settled %d\n", hz, open, flips, settled);
      std::fflush(stdout);
      assert(flips == 0 && settled);
    }
  }
  d.active=true;
  hud.animaciones(false);
  for (bool console : {false,true}) {
    d.console=console;
    d.listView=true;
    d.selectCover(0);
    hud.begin(1280,720);
    bool search=false, tile=false;
    for (int x=0;x<1280;x+=6) for (int y=0;y<720;y+=6) {
      int i=-1;
      const auto hit=hud.hitDetalle(x,y,&i,nullptr,nullptr);
      search |= hit==Hud::HitConsoleKey && i==pad::L3;
      tile |= hit==Hud::HitConsoleTile && i==1;
    }
    assert(search && tile && d.beginFind());
    d.findTitle("h");
    assert(d.found && d.position==7 && !d.confirming);
    d.findTitle("zz");
    assert(!d.found && d.position==0);
    d.findTitle("Q");
    d.endFind(false);
    assert(d.position==0);
    padkb::PanelKeyboard kb;
    assert(d.beginFind());
    kb.open(false);
    kb.sync(state,0,0,1280/hud.scale(),720/hud.scale());
    d.findTitle("C");
    hud.begin(1280,720);
    assert(!state.padKeys.empty());
    int i=-1;
    const auto &k=state.padKeys.front();
    assert(hud.hitDetalle((k.x+k.w*.5f)*hud.scale(), (k.y+k.h*.5f)*hud.scale(), &i,nullptr,nullptr)==Hud::HitPanelKey && i==0);
    kb.close(state);
    d.endFind(true);
    assert(d.position==2 && !d.confirming);
  }
  std::puts("Dashboard selection, search, cancel, keyboard and pointer routing passed");
}

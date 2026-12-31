// CPU integration test. Link with the panel objects in place of panel_main.cpp.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "panel_layout.h"
#include "pinned_tabs.h"
#include "library_focus.h"
#include "ajuste.h"
#include "preferencias.h"
#include "stores.h"
#include "store_sync.h"
#include "util.h"
#include "vkui.h"

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <set>

int main() {
  char root[] = "/tmp/spatialhub-home-XXXXXX";
  if (!mkdtemp(root)) return 1;
  for (const auto *key : {"HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR"})
    setenv(key, root, 1);
  setenv("SPATIALHUB_OFFLINE", "1", 1);
  const int home = panellayout::kDesktopHome;
  assert(pestanaInicio(home) == home && pestanaInicio() == 1);
  fijarPestanaInicio(3);
  assert(pestanaInicio(home) == 3);
  fijarPestanaInicio(home);
  assert(pestanaInicio(1) == home);
  Hud hud;
  std::string err;
  assert(hud.buildAtlas(&err));
  hud.animaciones(false);
  auto &state = hud.state();
  state.panel = state.marco = state.onDesktop = true;
  state.ask = false;
  state.pestana = home;
  std::vector<prefs::Juego> games(4);
  games[0].id = "81201";
  games[0].nombre = "Example";
  games[0].ultimaVez = 1000;
  games[1].id = "guesthouse:app";
  games[1].store = stores::kGuesthouse;
  games[1].nombre = "Guest";
  games[2].id = "heroic:gog:22";
  games[2].store = stores::kHeroic;
  games[2].nombre = "Other";
  games[3].id = "epic:fixture";
  games[3].store = stores::kEpic;
  games[3].nombre = "Download";
  games[3].installed = false;
  std::vector<std::string> ids;
  auto render = [&]() {
    prefs::llenar(state, prefs::leer(), games, ids);
    assert(ids.size() == state.items.size());
    hud.begin(1280, 720);
  };
  render();
  assert(state.unifiedGames && state.pestana == 1 && !state.halves);
  {
    assert(prefs::excludedFrom3D(prefs::leer(), "org.kde.gwenview.desktop"));
    assert(!prefs::toggleDesktop3D("org.gnome.Loupe", nullptr));
    assert(prefs::excludedFrom3D(prefs::leer(), "org.gnome.Loupe"));
    storesync::State sync;
    sync.describe(state);
    assert(state.storeSyncLabel==idioma::tr("Sincronizar librerías") && !state.storeSyncBusy && state.storeSyncNote.empty());
    hud.begin(1280,720);
    bool found = false;
    for (int y=0; y<360 && !found; y+=4)
      for (int x=0; x<1280; x+=4) {
        int item=-1, sub=-1;
        if (hud.hitDetalle(x,y,&item,&sub,nullptr)==Hud::HitPanelStoreSync) { found=true; break; }
      }
    assert(found);
    assert(sync.start(10)==storesync::State::Request::Local);
    assert(sync.start(11)==storesync::State::Request::None);
    sync.describe(state);
    assert(state.storeSyncBusy);
    sync.finishLocal();
    storesync::State reopened;
    reopened.describe(state);
    assert(!state.storeSyncBusy && !state.storeSyncNote.empty());
    assert(!reopened.startLocalIfDue(100));
    assert(!reopened.startLocalIfDue(21699));
    assert(reopened.startLocalIfDue(21700));
    assert(!reopened.startLocalIfDue(21701));
    reopened.describe(state);
    assert(state.storeSyncBusy);
    reopened.schedule.scanned(21702);
    reopened.finishLocal();
    assert(!reopened.startLocalIfDue(21703));
    state.storeSyncLabel.clear();
    state.storeSyncNote.clear();
    render();
  }
  assert(ids.size() == 7 && ids.front() == "juego:81201" && ids[4] == "pick:81201");
  assert(ids[5] == "pick:guesthouse:app" && ids[6] == "pick:heroic:gog:22");
  assert(std::count(state.ordenPestanas.begin(),state.ordenPestanas.end(),home)==0);
  assert(ids[1]=="integ:library_search" && ids[2]=="library:lists" && ids[3]=="library:stores" && desktophome::firstCover==4);
  {
    using namespace desktophome;
    auto &lib = state.library;
    bool close = false;
    auto filter = [&](int slot) {
      assert(prefs::aplicar("stores:view",slot,0,true,games,&err,&close));
      render();
      assert(state.unifiedGames);
    };
    assert(state.stores.size()==4);
    assert(state.stores[0].id==stores::kSteam && state.stores[1].id==stores::kHeroic);
    assert(state.stores[2].id==stores::kGog && state.stores[3].id==stores::kGuesthouse);
    for (auto &entry : state.stores) assert(entry.games==1);
    // Filter slots stay aligned even with gaps. No Epic button for a download alone.
    auto history = std::make_shared<std::vector<prefs::Juego>>();
    for (auto j : {games[0],games[2]}) {
      j.installed = false;
      j.id += "6";
      history->push_back(j);
    }
    lib.history = history;
    filter(1);
    assert(ids.size()==5 && ids[0]=="juego:heroic:gog:22" && state.storeView==1);
    lib.list = List::Available;
    filter(2);
    assert(ids.size()==5 && ids[4]=="pick:heroic:gog:226" && state.storeView==2);
    filter(0);
    assert(ids.size()==5 && ids[4]=="pick:812016" && ids[3]=="library:steam-library");
    filter(0);
    assert(ids.size()==7 && state.storeView==-1);
    lib.list = List::All;
    filter(2);
    assert(ids.size()==6 && lib.scope==List::All);
    filter(int(state.stores.size()));
    assert(ids.size()==10 && state.storeView==-1);
    lib.list = List::Installed;
    filter(0);
    assert(ids[3]=="library:steam" && ids.size()==5);
    games.front().installed=false;
    render();
    assert(state.storeView==-1 && ids.size()==6);
    games.front().installed=true;
    state.selectedGame=games.front().id;
    lib.history.reset();
    prefs::accountView(-1);
    render();
    assert(!state.unifiedGames && ids.front()=="stores:back");
    assert(prefs::aplicar("stores:back",0,0,true,games,&err,&close));
    render();
    assert(state.unifiedGames && ids.size()==7);
    // Exercise every store across all six scopes. Hidden and starred state
    // belongs to a full provider ID, even when the title is identical.
    const auto original = games;
    games.clear();
    auto prefsForTest = prefs::leer();
    auto available = std::make_shared<std::vector<prefs::Juego>>();
    const std::string prefixes[] = {"", "heroic:sideload:", "lutris:", "faugus:", "epic:", "gog:", "amazon:", "guesthouse:"};
    static_assert(std::size(prefixes)==stores::kCount);
    for (int t=0; t<stores::kCount; ++t) {
      prefs::Juego j;
      j.store=t;
      j.nombre="Game";
      j.id=prefixes[t]+"100";
      j.ultimaVez=5;
      prefsForTest.juegosFavoritos.push_back(j.id);
      games.push_back(j);
      j.id=prefixes[t]+"102";
      prefsForTest.juegosOcultos.push_back(j.id);
      games.push_back(j);
      if (t==stores::kGuesthouse) continue;
      j.installed=false;
      j.id=prefixes[t]+"101";
      if (t>=stores::kEpic) games.push_back(j);
      else available->push_back(j);
    }
    lib.history=available;
    for (int t=0; t<stores::kCount; ++t) {
      assert(prefs::aplicar("stores:view",t,0,true,games,&err,&close));
      for (List list : {List::Installed,List::Stars,List::Recent,List::Hidden,List::Available,List::All}) {
        lib.list=list;
        prefs::llenar(state,prefsForTest,games,ids);
        assert(state.unifiedGames && state.storeView==t && state.stores[t].games==2);
        const bool downloads=t!=stores::kGuesthouse;
        const int n=list==List::Available ? int(downloads) : 1+int(list==List::All && downloads);
        assert(int(ids.size())==firstCover+n);
        if (n > 0) {
          const auto suffix=list==List::Hidden ? "102" : list==List::Available ? "101" : "100";
          assert(std::count(ids.begin(),ids.end(),"pick:"+prefixes[t]+suffix)==1);
        }
        if (n==2) assert(std::count(ids.begin(),ids.end(),"pick:"+prefixes[t]+"101")==1);
      }
      prefs::probarEdicion("library_search","game");
      prefs::llenar(state,prefsForTest,games,ids);
      assert(lib.global() && int(ids.size())==firstCover+1+(t!=stores::kGuesthouse));
      prefs::clearLibrarySearch();
    }
    assert(prefs::aplicar("stores:view",stores::kCount,0,true,games,&err,&close));
    games=original;
    state.selectedGame=games.front().id;
    lib.list=List::Installed;
    lib.history.reset();
    render();
    hud.animaciones(true);
    hud.setMouse(560,318);
    hud.begin(1280,720);
    hud.resetPanelMotion();
    hud.restoreMouse(560,318);
    hud.begin(1280,720);
    assert(hud.pointerX()<0 && hud.subidaAparicion()==0);
    hud.setMouse(562,318);
    assert(hud.pointerX()==562);
    hud.begin(800,600);
    hud.restoreMouse(562,318);
    assert(hud.pointerX()<0);
    hud.animaciones(false);
    render();
    hud.setMouse(-1,-1);
  }
  // The pin and the tab body are separate pointer targets. The previous
  // startup pin remains reachable while hovering over another tab.
  {
    auto findTarget = [&](int kind, int tab, int width, int height) {
      for (int y=0; y<height; y+=3) for (int x=0; x<width; x+=3) {
        int item=-1, sub=-1;
        if (hud.hitDetalle(x,y,&item,&sub,nullptr)==kind && sub==tab) return std::pair{x,y};
      }
      return std::pair{-1,-1};
    };
    auto checkCorner = [&](int tab,int w,int h) {
      auto [px,py]=findTarget(Hud::HitPanelPinPestana,tab,w,h);
      auto [tx,ty]=findTarget(Hud::HitPanelPestana,tab,w,h);
      assert(px>tx && tx>=0 && ty>=0 && py==ty);
      auto hit = [&](int x,int y,int kind) {
        int item=-1, sub=-1;
        return hud.hitDetalle(x,y,&item,&sub,nullptr)==kind && sub==tab;
      };
      int right=px;
      while (right<w && hit(right,py,Hud::HitPanelPinPestana)) ++right;
      int bottom=py;
      while (bottom<h && hit(px,bottom,Hud::HitPanelPinPestana)) ++bottom;
      assert(right>px+4 && bottom>py+4);
      assert(!hit(right,py,Hud::HitPanelPestana));
      assert(hit(right-1,bottom,Hud::HitPanelPestana));
    };
    state.pestanaInicio=1;
    for (auto [w,h] : {std::pair{1280,720}, std::pair{800,600}, std::pair{1920,1080}}) {
      hud.setMouse(-20,-20);
      hud.begin(w,h);
      checkCorner(1,w,h);
      auto settings=findTarget(Hud::HitPanelPestana,3,w,h);
      assert(settings.first>=0);
      hud.setMouse(settings.first,settings.second);
      hud.begin(w,h);
      checkCorner(3,w,h);
      checkCorner(1,w,h);
      hud.setMouse(-20,-20);
      state.pestanaInicio=3;
      hud.begin(w,h);
      // An active tab which is not pinned has no idle pin.
      assert(findTarget(Hud::HitPanelPinPestana,1,w,h).first<0);
      checkCorner(3,w,h);
      state.pestanaInicio=1;
    }
    state.controllerLayout=true;
    hud.begin(1280,720);
    assert(findTarget(Hud::HitPanelPinPestana,1,1280,720).first<0);
    state.controllerLayout=false;
    hud.begin(1280,720);
  }
  bool hits[7][6]{};
  for (int y = 0; y < 720; y += 4)
    for (int x = 0; x < 1280; x += 4) {
      int item = -1, sub = 0;
      if (hud.hitDetalle(x, y, &item, &sub, nullptr) != Hud::HitPanelItem) continue;
      assert(item >= 0 && item < 7 && sub >= 0 && sub < 6);
      if (item >= desktophome::firstCover) assert(sub == 0 || sub == 2 || sub == 5);
      hits[item][sub] = true;
    }
  for (const auto &hit : hits) assert(hit[0]);
  assert(hits[0][1] == !state.items[0].noChip && hits[0][2] && hits[0][5]);
  for (int i = desktophome::firstCover; i < 7; ++i) assert(hits[i][2] && hits[i][5]);
  using namespace desktophome;
  auto &lib = state.library;
  // Track the actual projected hit targets at opposite pointer positions.
  // The card stays in the same row and the buttons never overlap.
  {
    constexpr int row = firstCover;
    auto &poster = state.items.at(row);
    poster.img = std::make_shared<std::vector<uint8_t>>(40*60*4,255);
    poster.imgW = 40;
    poster.imgH = 60;
    auto findButton = [&](int action) {
      int left=1280, right=-1, top=720, bottom=-1;
      for (int y=200;y<360;++y) for (int x=330;x<660;++x) {
        int item=-1, sub=-1;
        if (hud.hitDetalle(x,y,&item,&sub,nullptr)==Hud::HitPanelItem && item==row && sub==action) {
          left=std::min(left,x); right=std::max(right,x);
          top=std::min(top,y); bottom=std::max(bottom,y);
        }
      }
      assert(right-left >= 24 && bottom-top >= 24);
      return std::pair<int,int>{(left+right)/2,(top+bottom)/2};
    };
    hud.begin(1280,720);
    auto star=findButton(Star), gear=findButton(Profile);
    assert(gear.first-star.first>40);
    double clock=1;
    auto hover = [&](auto point, int action) {
      hud.setMouse(point.first,point.second);
      for(int n=0;n<35;++n) {
        hud.relojDePrueba(clock+=1./60);
        hud.begin(1280,720);
        int item=-1,sub=-1;
        assert(hud.hitDetalle(point.first,point.second,&item,&sub,nullptr)==Hud::HitPanelItem);
        assert(item==row && sub==action);
      }
    };
    hud.animaciones(true);
    hover(star,Star);
    const auto tilted=findButton(Profile);
    hover(gear,Profile);
    assert(findButton(Profile)!=tilted);
    hud.animaciones(false);
    hud.setMouse(-1,-1);
    hud.begin(1280,720);
    assert(findButton(Star)==star && findButton(Profile)==gear);
  }
  // Exercise the continuous grid against real HUD hit targets, including clip edges.
  for (int i=0; i<36; ++i) {
    auto g = games.front();
    g.id = std::to_string(90000+i);
    g.nombre = "Extra "+g.id;
    g.ultimaVez -= 1+i;
    games.push_back(g);
  }
  render();
  assert(ids.size() == firstCover + 39);
  const auto findRow = [&](int row) {
    for (int y=0;y<720;y+=4) for (int x=0;x<1280;x+=4) {
      int item=-1, sub=-1;
      if (hud.hitDetalle(x,y,&item,&sub,nullptr)==Hud::HitPanelItem && item == row && sub==0)
        return std::pair<int,int>{x,y};
    }
    return std::pair<int,int>{-1,-1};
  };
  const auto top = findRow(firstCover), hero = findRow(0), search = findRow(1);
  const int last = int(ids.size())-1;
  assert(hero.first>0 && top.first>hero.first && findRow(last).first<0);
  int second = firstCover;
  while (second < last && findRow(second).first >= top.first) ++second;
  assert(findRow(second).first > 0 && findRow(second).first < top.first && findRow(second).second > top.second);
  hud.setMouse(hero.first,hero.second);
  hud.correr(10000);
  render();
  assert(state.corrida>0 && findRow(last).first>0 && findRow(firstCover).first<0);
  assert(findRow(0).first<0 && findRow(1).first==search.first && findRow(1).second<search.second);
  // The removed thumb must not retain an invisible drag target.
  hud.arrastraScroll(0,0);
  assert(state.corrida>0);
  hud.correr(-10000);
  render();
  assert(state.corrida==0 && findRow(firstCover)==top && findRow(0)==hero);
  hud.setMouse(-1,-1);
  state.corrida=0;
  games.resize(4);
  render();
  auto modalTargets = [&] {
    assert(lib.modal() && lib.row >= 0);
    std::vector<int> found;
    for (int y = 0; y < 720; y += 5)
      for (int x = 0; x < 1280; x += 5) {
        int item = -1, sub = 0;
        const auto hit = hud.hitDetalle(x, y, &item, &sub, nullptr);
        if (hit == Hud::HitPanel) continue;
        assert(hit == Hud::HitPanelItem && item == lib.row && sub != 0 && lib.offers(sub));
        if (std::find(found.begin(),found.end(),sub)==found.end()) found.push_back(sub);
      }
    assert(found.size() == lib.actions.size()+1);
    assert(std::find(found.begin(),found.end(),Dismiss)!=found.end());
  };
  lib.lists = true;
  render();
  modalTargets();
  assert(lib.actions.size() == int(List::Count));
  lib.move(-1);
  assert(lib.current()==ListBase+int(List::All));
  lib.close();
  lib.game = games[0].id;
  render();
  modalTargets();
  assert(lib.offers(Product) && lib.offers(Shield) && lib.offers(Profile) && lib.offers(Effects));
  assert(lib.offers(Mode) == !state.items[0].noChip);
  lib.close();
  lib.game = games[1].id;
  render();
  modalTargets();
  assert(lib.offers(Profile) && !lib.offers(Product) && !lib.offers(Effects) && !lib.offers(Shield));
  assert(state.selectedGame == games[0].id);
  games[1].installed=false;
  render();
  assert(!lib.modal());
  games[1].installed=true;
  lib.list = List::Available;
  render();
  assert(ids.size()==5 && ids.front()=="juego:epic:fixture" && state.items[0].notInstalled);
  assert(ids[3]=="library:stores" && ids.back()=="pick:epic:fixture");
  assert(state.selectedGame == games[0].id);
  auto records = std::make_shared<std::vector<prefs::Juego>>();
  auto item = games.front();
  item.installed = false;
  records->push_back(item);
  item.id = "9999";
  item.nombre = "A game";
  records->push_back(item);
  records->push_back(item);
  lib.history = records;
  state.selectedGame = item.id;
  render();
  assert(ids.size()==6 && ids.front()=="juego:9999" && ids[4]=="pick:9999");
  assert(state.items[0].notInstalled && !state.items[0].valorTexto.empty() && !state.items[0].viewerEffects);
  state.selectedGame = games.front().id;
  lib.list = List::Recent;
  render();
  assert(ids.size()==5 && ids.back()=="pick:81201" && state.items.back().letter.empty());
  lib.list = List::Installed;
  render();
  assert(state.items[4].letter=="E" && state.items[5].letter=="G");
  bool close = false;
  assert(prefs::aplicar(ids[1],0,0,true,games,&err,&close) && prefs::editandoTexto());
  assert(prefs::teclaTexto("G","g",games,&err));
  render();
  assert(lib.global() && lib.editing && ids.size()==6 && ids.back()=="pick:guesthouse:app");
  assert(ids[firstCover]=="pick:9999" && state.items[firstCover].notInstalled);
  bool matchHit=false, clearHit=false;
  for (int y=200; y<700; y+=3) for (int x=0;x<1280;x+=3) {
    int item=-1,sub=-1;
    if (hud.hitDetalle(x,y,&item,&sub,nullptr)!=Hud::HitPanelItem) continue;
    if (sub==SearchPick) {
      assert(item>=firstCover && item<int(ids.size()));
      matchHit=true;
    }
    if (sub==ClearSearch) {
      assert(item==1);
      clearHit=true;
    }
  }
  assert(matchHit && clearHit);
  prefs::probarEdicion("library_search","");
  render();
  assert(ids.size()==firstCover+5);
  int matchX=-1,matchY=-1;
  for (int y=210; y<690 && matchX<0; y+=3) for (int x=0;x<650;x+=3) {
    int item=-1,sub=-1;
    if (hud.hitDetalle(x,y,&item,&sub,nullptr)==Hud::HitPanelItem && sub==SearchPick) {
      matchX=x; matchY=y;
      break;
    }
  }
  assert(matchX>=0);
  hud.setMouse(matchX,matchY);
  const auto before=state.corrida;
  hud.correr(28);
  render();
  assert(lib.match>0 && before==state.corrida);
  hud.setMouse(-1,-1);
  prefs::probarEdicion("library_search","Download");
  render();
  assert(lib.global() && ids.size()==5 && ids.back()=="pick:epic:fixture");
  assert(state.items.front().notInstalled && !state.items.front().viewerEffects);
  prefs::probarEdicion("library_search","nonexistent");
  render();
  assert(ids.size()==firstCover && state.items[0].gris);
  prefs::cancelarTexto();
  render();
  assert(ids.size()==7);
  const bool mode = state.items[0].valor;
  if (!state.items[0].noChip) {
    assert(prefs::aplicar(ids.front(), 1, 0, true, games, &err, &close) && !close);
    render();
    assert(state.items[0].valor != mode);
  }
  assert(prefs::aplicar(ids[0], 5, 0, true, games, &err, &close) && !close);
  render();
  assert(state.items[0].favourite && state.items[firstCover].favourite);
  // The starred game takes the row beside the feature. Its jacket there
  // stands for its cover, which now starts the grid below.
  assert(lib.shelf == std::vector<int>{firstCover});
  {
    hud.begin(1280,720);
    std::vector<int> lines;
    int left = 1280;
    for (int y = 0; y < 720; y += 2) for (int x = 0; x < 1280; x += 2) {
      int item = -1, sub = -1;
      if (hud.hitDetalle(x,y,&item,&sub,nullptr) != Hud::HitPanelItem || item != firstCover || sub != 0) continue;
      if (lines.empty() || lines.back() != y) lines.push_back(y);
      left = std::min(left, x);
    }
    int gap = 0, jacket = 0;
    for (size_t n = 1; n < lines.size(); ++n)
      if (lines[n]-lines[n-1] > gap) gap = lines[n]-lines[n-1], jacket = int(n);
    assert(gap >= 26 && jacket >= 40 && int(lines.size())-jacket >= 40);
    // The cover fell to the first column, under the feature.
    assert(left < findRow(0).first + 4);
    int item = -1, sub = -1;
    const auto jacketAt = [&](int y) {
      for (int x = 0; x < 1280; x += 2)
        if (hud.hitDetalle(x,y,&item,&sub,nullptr) == Hud::HitPanelItem && item == firstCover && sub == 0) return x;
      return -1;
    };
    assert(jacketAt(lines[size_t(jacket)/2]) > findRow(0).first);
    // The same game has separate hit regions on the shelf and in the grid.
    ShelfPoint point;
    const auto upper = lines[size_t(jacket)/2], lower = lines[(size_t(jacket)+lines.size())/2];
    assert(hud.shelfAt(jacketAt(lower),lower,point) == -1);
    assert(hud.shelfAt(jacketAt(upper),upper,point) == firstCover);
    const auto old = point;
    render();
    assert(!lib.openShelf(firstCover,ids,old));
    assert(hud.shelfAt(jacketAt(upper),upper,point) == firstCover);
    const auto saved = prefs::leer().juegosFavoritos;
    const auto selected = state.selectedGame;
    assert(lib.openShelf(firstCover,ids,point));
    hud.begin(1280,720);
    modalTargets();
    assert(lib.actions == std::vector<int>{RemoveFavourite} && !lib.offers(0) && !lib.offers(Star));
    assert(hud.shelfAt(old.x,old.y,point) == -1);
    assert(lib.row == firstCover && lib.game == "81201" && state.selectedGame == selected);
    assert(prefs::leer().juegosFavoritos == saved);
    lib.close();
    assert(!lib.modal() && !lib.shelfMenu && prefs::leer().juegosFavoritos == saved);
    render();
    assert(hud.shelfAt(jacketAt(upper),upper,point) == firstCover);
    assert(lib.openShelf(firstCover,ids,point));
    const auto oldName = games[0].nombre;
    games[0].nombre = "Z Example";
    render();
    assert(lib.shelfMenu && lib.game == "81201" && lib.row != firstCover && ids[lib.row]=="pick:81201");
    modalTargets();
    // If it disappears during a refresh, close and never toggle the star back on.
    assert(prefs::aplicar("juego:81201",RemoveFavourite,0,true,games,&err,&close) && !close);
    assert(prefs::aplicar("juego:81201",RemoveFavourite,0,true,games,&err,&close) && !close);
    render();
    assert(!lib.modal() && !lib.shelfMenu && lib.shelf.empty() && !state.items[0].favourite);
    assert(ids[0]=="juego:81201" && games[0].installed);
    games[0].nombre = oldName;
    assert(prefs::aplicar("juego:81201",Star,0,true,games,&err,&close) && !close);
    render();
    assert(prefs::leer().juegosFavoritos == saved);
  }
  // One favourite: nothing to turn.
  const auto turns = [&] {
    hud.begin(1280,720);
    std::set<int> found;
    for (int y = 0; y < 720; y += 2) for (int x = 0; x < 1280; x += 2) {
      int way = 0;
      if (hud.hitDetalle(x,y,nullptr,&way,nullptr) == Hud::HitShelfTurn) found.insert(way);
    }
    return found;
  };
  assert(turns().empty() && !hud.shelfTurn(1) && !hud.shelfTurn(-1));
  {
    // A second one gives the row an arrow towards the jacket behind. The wheel
    // over the row turns it, and at the row's end the page takes the wheel.
    const std::string featured = ids[0], other = ids[firstCover+1];
    assert(other.rfind("pick:",0)==0);
    state.selectedGame = other.substr(5);   // A click on its cover.
    render();
    assert(ids[0]!=featured && prefs::aplicar(ids[0],5,0,true,games,&err,&close) && !close);
    render();
    assert(lib.shelf.size()==2);
    const auto arrows = turns();
    assert(arrows.size()==1);
    // A side jacket can be managed without replacing the selected hero.
    {
      ShelfPoint point;
      int target = -1;
      for (int y=0; y<720 && target<0; y+=3) for (int x=0; x<1280; x+=3) {
        int row = hud.shelfAt(x,y,point);
        if (row >= firstCover && !state.items[row].propio) { target=row; break; }
      }
      assert(target >= firstCover && lib.openShelf(target,ids,point));
      hud.begin(1280,720);
      assert(!hud.shelfTurn(1) && !hud.shelfTurn(-1));
      assert(lib.game == ids[target].substr(5) && lib.game != state.selectedGame);
      assert(ids[0] == "juego:" + state.selectedGame);
      modalTargets();
      lib.close();
      hud.begin(1280,720);
    }
    const int way = *arrows.begin();
    int px = -1, py = -1;
    for (int y = 0; y < 720 && px < 0; y += 2) for (int x = 0; x < 1280; x += 2) {
      int item = -1, part = -1;
      if (hud.hitDetalle(x,y,&item,&part,nullptr) == Hud::HitPanelItem && part == 0 &&
          std::find(lib.shelf.begin(),lib.shelf.end(),item) != lib.shelf.end()) {
        px = x, py = y + 12;
        break;
      }
    }
    assert(px >= 0);
    hud.setMouse(px,py);
    hud.begin(1280,720);
    const auto page = state.corrida;
    hud.correr(way*40.f);
    assert(state.corrida == page && turns() == std::set<int>{-way});
    assert(!hud.shelfWheel(way*40.f) && hud.shelfWheel(-way*40.f) && turns() == arrows);
    assert(hud.shelfTurn(way) && !hud.shelfTurn(way) && turns() == std::set<int>{-way});
    {
      // Towards an end of the band the pointer carries the row there. Over the
      // jacket in front it stays where it is.
      int edge = -1;
      for (int y = 0; y < 720; y += 2) for (int x = 0; x < 1280; x += 2) {
        int way = 0;
        if (hud.hitDetalle(x,y,nullptr,&way,nullptr) == Hud::HitShelfTurn) edge = std::max(edge,x);
      }
      const auto jacket = [&](int x, int y) {
        int item = -1, part = -1;
        return hud.hitDetalle(x,y,&item,&part,nullptr) == Hud::HitPanelItem && part == 0 ? item : -1;
      };
      // The jacket in front is the tallest: the first one met from the top.
      const int front = jacket(px,py);
      assert(edge > px && std::find(lib.shelf.begin(),lib.shelf.end(),front) != lib.shelf.end());
      int left = px, right = px, low = py;
      while (jacket(left-1,py) == front) --left;
      while (jacket(right+1,py) == front) ++right;
      while (jacket(px,low+1) == front) ++low;
      const int cx = (left+right)/2, cy = (py-12+low)/2;
      double time = 100;
      const auto rest = [&](int x) {
        hud.setMouse(x,cy);
        for (int n = 0; n < 90; ++n) hud.relojDePrueba(time += 1./60), hud.begin(1280,720);
      };
      hud.animaciones(true);
      rest(cx);
      assert(turns() == std::set<int>{-way});
      rest(left+3);
      assert(turns() == std::set<int>{-way});
      rest(cx+way*(edge-cx-4));   // Nothing further that way.
      assert(turns() == std::set<int>{-way});
      rest(cx-way*(edge-cx-4));
      assert(turns() == std::set<int>{way});
      hud.animaciones(false);
      assert(hud.shelfTurn(way) && turns() == std::set<int>{-way});
    }
    hud.setMouse(-1,-1);
    hud.begin(1280,720);
    assert(!hud.shelfWheel(-way*40.f));
    assert(prefs::aplicar(ids[0],5,0,true,games,&err,&close) && !close);
    render();
    state.selectedGame = featured.substr(featured.find(':')+1);
    render();
    assert(ids[0]==featured && lib.shelf == std::vector<int>{firstCover} && turns().empty());
  }
  lib.list = List::Stars;
  render();
  assert(ids.size()==5 && ids.back()=="pick:81201" && lib.shelf.empty());
  assert(prefs::aplicar(ids.front(), Visibility, 0, true, games, &err, &close) && !close);
  render();
  assert(ids.size()==4 && ids.front().empty() && state.items.front().gris);
  lib.list = List::Hidden;
  render();
  assert(ids.size()==5 && state.items[0].hidden && state.items[4].hidden);
  prefs::probarEdicion("library_search","Guest");
  render();
  assert(lib.scope==List::Hidden && ids.size()==firstCover);
  prefs::clearLibrarySearch();
  render();
  assert(prefs::aplicar(ids.front(), Visibility, 0, true, games, &err, &close) && !close);
  render();
  assert(ids.size()==4 && ids.front().empty());
  lib.list = List::Installed;
  libraryfocus::save("guesthouse:app");
  assert(libraryfocus::load(std::time(nullptr)+100).empty());
  state.selectedGame.clear();
  render();
  assert(ids.front()=="juego:guesthouse:app" && state.items[0].noChip && state.virtualSurface);
  assert(ids[4]=="pick:81201" && state.items[4].favourite && lib.shelf == std::vector<int>{firstCover});
  games[1].installed = false;
  render();
  assert(ids.front()=="juego:81201");
  // One library: the earlier list is no longer a second page behind a button.
  assert(state.unifiedGames && std::find(ids.begin(),ids.end(),"library:manage")==ids.end());
  for (const auto status : {"runtime_activity = game", "runtime_activity = full3d\njuego = steam_app_123"}) {
    std::ofstream(ajuste::rutaHub()) << status << '\n';
    assert(libraryfocus::gameRunning(ajuste::leerEstadoHub()));
    close = false;
    assert(!prefs::aplicar("juego:81201",0,0,true,games,&err,&close) && !close);
  }
  state.controllerLayout = true;
  render();
  assert(!state.unifiedGames && state.pestana == 1);
  state.controllerLayout = false;
  state.pestana = home;
  games.clear();
  render();
  assert(state.pestana == 1 && state.unifiedGames && ids.size() == 4 && ids.front().empty());
  for (int k=0; k<52; ++k) {
    prefs::Juego j;
    j.nombre = std::string(1,char('A'+k/2)) + std::to_string(k);
    j.id = std::to_string(k+100);
    j.ultimaVez = 1000 + k;
    games.push_back(j);
  }
  render();
  // Move the strip to both edges, including a round trip through an unindexed list.
  auto checkStrip = [&](bool left, bool indexed) {
    hud.setMouse(left ? 120.f : 1160.f, 350.f);
    hud.begin(1280,720);
    hud.begin(1280,720);
    bool letter = false, bar = false;
    for (int y=0;y<720;y+=4) for (int x=0;x<1280;x+=4) {
      const auto hit = hud.hitDetalle(x,y,nullptr,nullptr,nullptr);
      if (hit == Hud::HitPanelScroll) bar = true;
      if (hit != Hud::HitPanelLetters) continue;
      assert((x < 640) == left);
      hud.toLetter(y,x);
      letter = true;
    }
    assert(letter == indexed && bar != indexed);
    if (!indexed) {
      hud.arrastraScroll(720,0);
      assert(state.corrida > 100);
      hud.arrastraScroll(0,0);
      assert(state.corrida == 0);
    } else {
      assert(state.corrida > 100);
      hud.correr(-10000);
      assert(state.corrida == 0);
    }
  };
  checkStrip(false, true);
  checkStrip(true, true);
  lib.list = List::Recent;
  render();
  checkStrip(true, false);
  lib.list = List::Installed;
  render();
  checkStrip(false, true);
  hud.setMouse(-1,-1);
  lib.game = games.back().id;
  render();
  modalTargets();
  lib.close();
  state.corrida=0;
  state.pestana=2;
  state.useNoticeCache = state.steamLibraryPending = true;
  state.steamChecksRequested = false;
  prefs::integracionesDe("");
  render();
  assert(state.steamChecksRequested && !state.steamCheckLabel.empty());
  assert(std::find(ids.begin(),ids.end(),"plegar:integ-reescalado") != ids.end());
  assert(std::none_of(ids.begin(),ids.end(),[](auto &id) {
    return !id.empty() && id.rfind("guesthouse:",0)!=0 && id.rfind("plegar:",0)!=0;
  }));
  assert(prefs::aplicar("plegar:integ-reescalado",0,0,true,games,&err,&close));
  render();
  assert(std::find(ids.begin(),ids.end(),"integ:reescalar") == ids.end());
  prefs::integracionesDe(games.front().id);
  render();
  assert(std::find(ids.begin(),ids.end(),"plegar:integ-reescalado") == ids.end());
  prefs::integracionesDe("");
  state.steamLibraryPending = state.useNoticeCache = false;
  render();
  assert(std::find(ids.begin(),ids.end(),"integ:reescalar") != ids.end());
  assert(state.steamCheckLabel.empty());
  assert(std::find(ids.begin(),ids.end(),"integ:escribir") != ids.end());
  state.pestana=3;
  // A category on the tab row is that tab alone: it has no stops to walk
  // and Ajustes neither lists it nor steps into it.
  prefs::settingsSection("smoothness");
  render();
  assert(state.categoryTab && state.categoryIndex.size()==1 && state.settingsHere=="smoothness");
  assert(!hud.settingsStep(1) && !hud.settingsStep(-1) && state.requestedCategory.empty());
  prefs::settingsSection("camera");
  render();
  assert(!state.categoryTab && state.categoryIndex.size()>1 && state.settingsHere=="camera");
  for (const auto &entry : state.categoryIndex) assert(entry.text!="smoothness" && entry.text!="display");
  assert(std::count_if(state.items.begin(),state.items.end(),[](const auto &item){return !item.letter.empty();})==1);
  assert(hud.settingsStep(1));
  auto next = state.requestedCategory;
  assert(!next.empty() && next!="camera");
  prefs::settingsSection(next);
  render();
  assert(state.settingsHere==next && state.corrida==0 && state.requestedCategory.empty());
  assert(hud.settingsStep(-1) && state.requestedCategory=="camera");
  prefs::settingsSection("");
  render();
  assert(state.categoryIndex.empty() && state.requestedCategory.empty());
  // The tiles are the categories that are not tabs.
  for (const auto &id : ids) assert(id!="ajustes:abrir:smoothness" && id!="ajustes:abrir:display" && id!="ajustes:abrir:games");
  assert(std::count(ids.begin(),ids.end(),"ajustes:abrir:camera")==1 && std::count(ids.begin(),ids.end(),"ajustes:abrir:program")==1);
  // Opening one from a notice or a link lands on its tab, not on a page inside Ajustes.
  assert(prefs::aplicar("ajustes:abrir:smoothness",0,0,true,games,&err,&close));
  assert(prefs::tomarPestana()==pinnedtabs::tabOf("ajustes:smoothness"));
  // A category is one page: every action of the controller's rows is on it at once. Its one way out is back to the tiles, and a
  // category that is a tab of its own has none.
  const auto wayBack = [&](int width, int height) {
    hud.begin(width, height);
    for (int y=0; y<height; y+=8) for (int x=0; x<width; x+=8)
      if (hud.hitDetalle(x,y,nullptr,nullptr,nullptr)==Hud::HitPanelBack) return true;
    return false;
  };
  int inside = 0, asTab = 0;
  for (const std::string section : {"plugins", "display", "smoothness", "offload", "camera", "smoke", "interface", "program", "integrations"}) {
    state.pestana = section == "integrations" ? 2 : 3;
    prefs::settingsSection(state.pestana == 3 ? section : "");
    state.pad = true;
    render();
    std::set<std::string> original(ids.begin(), ids.end());
    state.pad = false;
    render();
    const std::set<std::string> page(ids.begin(), ids.end());
    for (const auto &id : original) if (!page.count(id)) std::fprintf(stderr, "%s missing control %s\n", section.c_str(), id.c_str());
    for (const auto &id : page) if (!original.count(id)) std::fprintf(stderr, "%s additional control %s\n", section.c_str(), id.c_str());
    assert(page == original);
    const bool led = state.pestana == 3 && !state.categoryTab;
    assert(!led || state.categoryIndex.size() > 4);
    if (state.pestana == 3) assert(state.settingsHere == section), (led ? inside : asTab)++;
    if (state.pestana == 3) assert(wayBack(800,600) == led && wayBack(1280,720) == led);
    state.ultrawide = true;
    render();
    hud.begin(3440,1440);
    assert(state.halves && !state.games.empty());
    state.ultrawide = false;
    render();
  }
  assert(inside > 0 && asTab > 0);
  std::filesystem::remove_all(root);
  std::puts("Desktop library, saved selection, controls, fallback and launch guard passed");
}

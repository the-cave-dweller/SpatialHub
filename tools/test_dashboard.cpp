#include "pad_dashboard.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace dashboard;

int main() {
  assert(padlauncher::wheelFirst(false, false, false));
  assert(padlauncher::wheelFirst(true, true, false));
  assert(!padlauncher::wheelFirst(false, true, false));
  assert(!padlauncher::wheelFirst(false, false, true));
  {
    padlauncher::State desktop;
    Model hub;
    hub.reset(desktop);
    hub.pins = {A::Controller, A::Settings, A::Interface};
    for (bool console : {false, true}) {
      hub.console = console;
      hub.compose(desktop);
      for (int i = 0; i < 3; ++i)
        assert(hub.tiles[i + 1].x == 0 && hub.tiles[i + 1].action == hub.pins[i]);
    }
    hub.focus = 2;
    assert(!hub.settingsHint() && hub.enter(desktop) && hub.section() == Options);
    assert(hub.current().action == A::Controller && hub.back(desktop) && hub.focus == 2);
    hub.focus = 0;
    hub.outputs = {{"DP-1", "4K"}, {"DP-2", "1080p"}};
    hub.output = "DP-2";
    hub.pickScreen(0);
    assert(hub.picking() && hub.screen == 1);
    hub.turn(1, desktop);
    assert(hub.section() == Home);
    hub.move(pad::Right);
    assert(hub.screen == 0 && hub.back(desktop) && !hub.picking() && hub.output == "DP-2");
    hub.console = false;
    hub.compose(desktop);
    assert(hub.enter(desktop) && hub.section() == Games && hub.nested());
    assert(hub.enter(desktop) && hub.storeView && hub.current().action == A::SteamStore);
    assert(hub.back(desktop) && !hub.storeView);
    assert(hub.back(desktop) && hub.section() == Home);
    hub.games = {{"1", "Zeta"}, {"2", "Ágata"}, {"3", "Alba"}, {"4", "Bosque"}, {"5", "9 Lives"}, {"6", "Echo"}};
    hub.games[2].store = "GOG";
    hub.games[3].store = "Heroic";
    hub.indexGames();
    hub.compose(desktop);
    assert(hub.current().game == 0);
    hub.turn(1, desktop);
    assert(hub.browsing() && hub.order.size() == 6 && hub.letters.size() == 5);
    assert(hub.current().game == 1);
    hub.move(pad::Right);
    assert(hub.current().game == 2);
    hub.move(pad::Down);
    assert(hub.current().game == 3);
    hub.move(pad::Up);
    assert(hub.current().game == 1);
    hub.move(pad::Left);
    assert(hub.current().game == 4);
    hub.changeView();
    assert(hub.current().game == 4 && hub.listView && hub.tiles.size() == 6 && hub.focus == 5);
    hub.move(pad::Down);
    assert(hub.current().game == 1 && hub.tiles.size() == 6 && hub.focus == 0);
    hub.move(pad::Right);
    assert(hub.current().game == 3);
    hub.confirming = true;
    hub.showStores(desktop);
    hub.pickScreen(1);
    hub.move(pad::Up);
    assert(!hub.picking() && !hub.storeView && hub.current().game == 3 && hub.back(desktop));
    hub.showStores(desktop);
    hub.focus = 2;
    hub.settings(desktop);
    assert(hub.section() == Options && hub.back(desktop) && hub.storeView && hub.focus == 2);
    assert(hub.back(desktop) && hub.current().game == 3 && hub.listView);
    hub.showStores(desktop);
    hub.focus = 2;
    assert(hub.enter(desktop) && hub.filter == "GOG" && hub.current().game == 2);
    hub.showStores(desktop);
    hub.focus = 0;
    assert(hub.enter(desktop) && hub.filter.empty() && hub.current().game == 2);
    hub.filter = "Removed";
    hub.indexGames();
    assert(hub.filter.empty() && hub.order.size() == 6);
    hub.restore("1");
    hub.compose(desktop);
    assert(hub.current().game == 0);
    assert(hub.pins.size() == 3);
  }
  for (int n = 1; n <= 100; ++n) {
    padlauncher::State ctx;
    Model hub;
    hub.reset(ctx);
    for (int i = 0; i < n; ++i) hub.games.push_back({std::to_string(i), std::string(1, 'A' + (i % 26))});
    hub.turn(1, ctx);
    for (bool list : {false, true}) {
      if (list) hub.changeView();
      std::set<int> found;
      for (int i = 0; i < n; ++i) {
        assert(int(hub.tiles.size()) == std::min(n, list ? Model::listCapacity : Model::capacity));
        assert(hub.current().game == hub.order[i]);
        if (list) for (int j = 0; j < int(hub.tiles.size()); ++j)
          assert(hub.tiles[j].game == hub.order.at(i - hub.focus + j));
        assert(found.insert(hub.current().game).second);
        hub.showStores(ctx);
        assert(hub.back(ctx) && hub.current().game == hub.order[i]);
        hub.move(list ? pad::Down : pad::Right);
      }
      assert(hub.position == 0);
    }
  }
  int cases = 0;
  for (int mode = 0; mode < 4; ++mode)
    for (int flags = 0; flags < 512; ++flags) {
      padlauncher::State s;
      s.game = mode >= 2;
      s.media = mode == 1 || mode == 2;
      s.steam = s.game && (flags & 1);
      s.videoFormatAvailable = mode == 1 && (flags & 2);
      s.frameGenAvailable = flags & 4;
      s.kdeShortcuts = flags & 8;
      s.placementAvailable = flags & 16;
      s.exclusionAvailable = flags & 32;
      s.vmGuide = s.game && (flags & 64);
      Model d;
      d.neural = flags & 32;
      d.offload = flags & 64;
      d.fonds = flags & 128;
      d.depth = flags & 2;
      d.reset(s);
      const int installed = (flags & 256) ? (mode == 0 ? 6 : s.game ? 5 : 0) : 0;
      for (int j = 0; j < installed; ++j)
        d.games.push_back({std::to_string(j), "Sample"});
      d.compose(s);
      assert(d.current().action == (mode == 0 ? (installed ? A::Play : A::Library) : A::Resume));
      assert(d.playing == (mode != 0));
      if (s.game)
        assert(s.aim(0, -1) == A::Hub);
      std::set<A> seen, categories;
      assert(d.settingsHint());
      d.focus = 3;
      d.settings(s);
      assert(d.section() == Options && d.current().action == A::Controller);
      assert(!d.settingsHint() && !d.canOpenSettings());
      d.move(pad::Right);
      const int category = d.focus;
      d.settings(s);
      assert(d.focus == category && d.parent.page == Home && !d.enter(s));
      assert(d.back(s) && d.page == Home && d.focus == 3);
      d.focus = 0;
      for (int page = 0; page < d.pages(); ++page) {
        auto tiles = d.tiles;
        assert(d.pages() == (mode == 1 ? 4 : 5));
        if (d.nowPlaying()) {
          assert(s.game && tiles.size() == 1 && d.current().action == A::Resume);
          assert(d.current().game == (installed ? 0 : -1));
          d.indexGames();
          d.showStores(s);
          d.selectCover(3);
          d.jump(1);
          d.changeView();
          d.covers();
          assert(!d.browsing() && !d.storeView && !d.listView && d.order.empty());
          assert(!d.enter(s) && !d.confirming && d.current().action == A::Resume);
          for (auto a : {A::Play,A::Library,A::BigPicture,A::Stores,A::SteamStore,A::Account,A::Filter,A::Integrations})
            assert(!d.available(a,s));
        } else assert(tiles.size() >= 2 && tiles.size() <= 12);
        if (d.browsing()) {
          for (const auto &t : tiles) assert(t.action == A::Play && t.game >= 0 && t.game < installed);
          seen.insert(A::Play);
          d.turn(1, s);
          continue;
        }
        std::set<int> reachable{0};
        for (int i = 0; i < 12; ++i)
          for (int k : std::set<int>(reachable))
            for (auto key : {pad::Left, pad::Right, pad::Up, pad::Down}) {
              d.focus = k;
              d.move(key);
              reachable.insert(d.focus);
            }
        assert(reachable.size() == tiles.size());
        for (const auto &t : tiles) {
          assert(t.x >= 0 && t.y >= 0 && t.x + t.w <= 12 && t.y + t.h <= 6);
          assert(t.action != A::None && d.available(t.action, s));
          assert(t.game < installed);
          for (const auto &v : tiles)
            if (&t != &v) {
              assert(t.x + t.w <= v.x || v.x + v.w <= t.x || t.y + t.h <= v.y || v.y + v.h <= t.y);
              assert(t.action != v.action || t.action == A::Play);
            }
          assert(t.action != A::Settings);
          if (d.section() != Home) assert(categories.insert(t.action).second);
          if (d.section() == Options)
            assert(t.action == A::Controller || t.action == A::Interface || t.action == A::Background || t.action == A::Program);
          seen.insert(t.action);
        }
        d.turn(1, s);
      }
      assert(!d.page && seen.count(A::Effects) && seen.count(A::Controller) && !seen.count(A::Settings));
      assert(categories.count(A::Interface) && categories.count(A::Program) && categories.count(A::Plugins));
      assert(categories.count(A::Camera) == d.depth);
      assert(categories.count(A::Neural) == d.neural && categories.count(A::Offload) == d.offload);
      assert(seen.count(A::Play) == (mode == 0 && installed > 0));
      assert(seen.count(A::Hub) == s.game);
      assert(seen.count(A::Upscaling) == (mode == 1));
      assert(seen.count(A::FrameGen) == (s.media && s.frameGenAvailable));
      assert(seen.count(A::RecenterFace) == s.game);
      assert(seen.count(A::VideoFormat) == s.videoFormatAvailable);
      assert(seen.count(A::Steam) == s.steam);
      assert(seen.count(A::Background) == (!d.playing && d.fonds));
      if (!d.playing) {
        d.turn(1, s);
        d.showStores(s);
        bool integrations = false;
        for (const auto &t : d.tiles) integrations |= t.action == A::Integrations;
        assert(integrations);
        d.turn(-1, s);
      } else assert(!seen.count(A::Integrations));
      if (d.playing) {
        d.outputs = {{"test", ""}};
        d.pickScreen(0);
        assert(!d.picking());
      }
      ++cases;
    }
  std::cout << cases << " context, layout and navigation combinations passed\n";
}

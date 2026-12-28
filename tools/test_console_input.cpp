#include "console_input.h"
#include "pad_dashboard.h"
#include <iostream>
#include <cassert>
using namespace dashboard;
int main() {
  for (int size : {0, 1, 5, 7, 24}) {
    padlauncher::State ctx;
    Model d;
    d.reset(ctx);
    d.games.resize(size);
    d.pins = {A::Controller, A::Settings, A::Effects};
    const auto has = [&](A a) {
      return std::any_of(d.tiles.begin(), d.tiles.end(), [&](const Tile &t) { return t.action == a; });
    };
    d.compose(ctx);
    assert(has(A::Console) && !has(A::SteamStore) && !pinnable(A::Console));
    const auto slot = std::find_if(d.tiles.begin(),d.tiles.end(),[](const auto &t){return t.action==A::Console;})-d.tiles.begin();
    assert(d.acceptsPointer());
    d.console = true;
    d.compose(ctx);
    assert(d.tiles[slot].action == A::ExitConsole);
    assert(!has(A::Desktop) && !has(A::Console));
    for (auto a : {A::ExitConsole, A::SteamStore, A::SteamFriends, A::BigPicture})
      assert(has(a) && !pinnable(a));
    d.turn(3, ctx);
    assert(has(A::ExitConsole) && !has(A::Desktop));
    d.turn(-2, ctx);
    assert(d.section() == Games && d.tiles.size() == (size ? std::min(5,size) : 2));
    if (size>1) {
      for (bool console : {false,true}) {
        d.console=console;
        for (bool list : {false,true}) {
          d.listView=list;
          d.selectCover(0);
          assert(!d.clickTile(d.focus+1) && d.position==1);
          assert(d.clickTile(d.focus));
          d.confirming=true;
          assert(!d.clickTile(d.focus));
          d.confirming=false;
        }
      }
    }
    ctx.game = true;
    d.reset(ctx);
    d.compose(ctx);
    assert(!d.acceptsPointer() && !d.clickTile(0));
    assert(!d.console && !has(A::SteamStore) && !has(A::Console));
  }
  for (int i=0; i<pad::kButtons; ++i) {
    const auto key = pad::Button(i);
    assert(consoleinput::enterFromDesktop({key, pad::Event::Press}, true) == (key == pad::A || key == pad::Menu || pad::isDirection(key)));
    assert(consoleinput::enterFromDesktop({key, pad::Event::Press}, false) == (key == pad::A || key == pad::Menu));
    for (bool library : {false, true}) {
      assert(!consoleinput::enterFromDesktop({key, pad::Event::Repeat}, library));
      assert(!consoleinput::enterFromDesktop({key, pad::Event::Release}, library));
    }
  }
  {
    // The pointer leaves Console only after a controller was used there.
    consoleinput::PointerReturn pointer;
    assert(!pointer.moved(100, 100, 1) && !pointer.moved(900, 700, 2));
    pointer.controller(10);
    assert(!pointer.moved(900, 700, 10.4) && !pointer.moved(930, 720, 10.5) && pointer.moved(948, 700, 10.6));
    pointer.controller(20);
    assert(!pointer.moved(948, 700, 20.4) && !pointer.moved(-1, -1, 20.5) && !pointer.moved(10, 10, 20.6) && pointer.moved(10, 58, 20.7));
    // The pointer the stick was driving may still be coming to a stop: travel
    // counts from where it is once the controller has been quiet.
    pointer.controller(30);
    assert(!pointer.moved(10, 58, 30.05) && !pointer.moved(400, 400, 30.2) && !pointer.moved(400, 400, 30.31) &&
           !pointer.moved(420, 400, 30.4) && pointer.moved(448, 400, 30.5));
  }
  assert(consoleinput::key("F6") == pad::View);
  std::vector<pad::Event> events;
  for (const auto *name : {"Left", "Tab", "Shift+Tab", "Up", "X", "Y", "PgDown", "PgUp", "Return", "Escape", "Ctrl+Q"})
    consoleinput::tap(events, consoleinput::key(name));
  assert(events.size() == 20 && events[2].button == pad::RB && events[4].button == pad::LB &&
         events[16].button == pad::A && events[19].button == pad::B && events[19].kind == pad::Event::Release);
  std::cout << "Console actions, keyboard and mode boundaries passed\n";
}

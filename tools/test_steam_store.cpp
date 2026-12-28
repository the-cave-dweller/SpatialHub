// c++ -std=c++17 -Isrc tools/test_steam_store.cpp -o test_steam_store
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "console_route.h"
#include "steam_store.h"
#include <cassert>
#include <cstdio>

int main() {
  using namespace steamstore;
  using namespace consoleroute;
  auto install = Request::install("480");
  assert(install && install->clientURI()=="steam://install/480" && !install->store() && !install->webURL());
  assert(!Route(*install,false).next(false,true));
  const auto library = Request::library();
  assert(!library.controller() && !library.store() && !library.webURL() && library.clientURI() == "steam://open/games");
  assert(!Route(library, false).next(false, true));
  const auto desktop = Request::home(Surface::Desktop);
  const auto controller = Request::home(Surface::Controller);
  assert(desktop.clientURI() == "steam://store");
  assert(desktop.webURL() == "https://store.steampowered.com/");
  assert(desktop.webURL() == controller.webURL());
  assert(!Request::friends().webURL() && !Request::bigPicture().webURL());

  for (auto id : {"", "0", "01", "-1", "+2", " 4", "1 ", "5/6", "480?x=1", "480#x", "1\n", "45.3",
                  "steam://run/480", "heroic:gog:480", "epic:480", "guesthouse:480", "lutris:1", "4294967296",
                  "18446744073709551615", "42949672961", "1;echo"}) {
    assert(!Request::product(Surface::Desktop, id));
    assert(!Request::install(id));
  }
  assert(!Request::product(Surface::Controller, std::string_view("48\0X", 4)));
  assert(Request::product(Surface::Desktop,"4294967295"));
  const auto product = Request::product(Surface::Controller,"480");
  assert(product && product->clientURI() == "steam://store/480");
  assert(product->webURL() == "https://store.steampowered.com/app/480/");

  const Window active{"steam", true, true, false, true};
  const Window editor{"editor", true, true};
  assert(steamFocused({active}));
  assert(!steamFocused({editor, {"",true,true,false,true}, {"own",true,true,false,true,true},
                        {"idle",false,true,false,true}, {"hidden",true,false,false,true}, {"min",true,true,true,true}}));
  assert(clientWindow("steam") && clientWindow("com.valvesoftware.steam"));
  assert(!clientWindow("steamwebhelper") && !clientWindow("steam_app_480") && !clientWindow("steam-other"));

  Route cold(controller, true);
  assert(cold.fullscreen() && !cold.pending());
  assert(cold.next(false,false)->clientURI() == "steam://open/bigpicture");
  assert(cold.pending() && !cold.next(false,false));
  assert(cold.next(true,false)->clientURI() == "steam://open/bigpicture/store");
  assert(!cold.pending() && !cold.next(true,false) && !cold.next(false,false));
  Route warm(controller,true);
  assert(warm.next(true,false)->clientURI() == "steam://open/bigpicture/store" && !warm.pending());
  Route specific(*product,true);
  assert(specific.next(false,false)->clientURI() == "steam://open/bigpicture");
  assert(specific.next(true,false)->clientURI() == "steam://store/480");
  Route unobserved(controller,false);
  assert(!unobserved.fullscreen() && unobserved.next(false,false)->clientURI() == "steam://store");
  assert(!unobserved.pending());
  Route direct(desktop,true);
  assert(!direct.fullscreen() && direct.next(false,false)->clientURI() == "steam://store");
  Route friends(Request::friends(),true);
  assert(!friends.fullscreen() && friends.next(false,false)->clientURI() == "steam://open/friends");
  Route big(Request::bigPicture(),true);
  assert(big.fullscreen() && big.next(false,false)->clientURI() == "steam://open/bigpicture" && !big.pending());

  for (const auto request : {controller,desktop,*product,Request::friends(),Request::bigPicture()}) {
    Route blocked(request,true);
    assert(!blocked.next(false,true) && !blocked.next(true,false));
  }
  Route interrupted(controller,true);
  assert(interrupted.next(false,false));
  assert(!interrupted.next(true,true) && !interrupted.next(true,false));
  std::puts("PASS Steam store destinations, client focus, fallback, one-shot routing and session locks");
}

/* test_guest_window.cpp — src/guest_window.h: which windows are Guesthouse's (Show Screen by its app id or, on X11 without one,
   by `guesthouse-screen MACHINE`; app windows by their prefix), the generic VM and opted-in host profiles and the controller hook of the future VM bridge.
   g++ -std=c++17 -O1 -Isrc tools/test_guest_window.cpp -o /tmp/test_guest_window && /tmp/test_guest_window */
#include "guest_window.h"
#include "guest_game_depth.h"
#include "guest_parallax.h"
#include "guest_weft.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

using namespace guestwin;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(c)                                                                     \
  do {                                                                               \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), failures++; \
  } while (0)

static std::string cmd(std::initializer_list<const char *> words) {
  std::string s;
  for (const char *w : words) s += std::string(w) + '\0';
  return s;
}

int main() {
  /* by the app id */
  CHECK(kindOf("io.github.xnixy.Guesthouse.Screen") == Kind::Screen);
  CHECK(kindOf("IO.GITHUB.XNIXY.GUESTHOUSE.SCREEN") == Kind::Screen);
  CHECK(kindOf("guesthouse-screen") == Kind::Screen);   /* an X11 class named after the program */
  CHECK(kindOf("guesthouse-w11-notepad") == Kind::AppWindow);
  CHECK(kindOf("guesthouse-w11-steam") == Kind::AppWindow);
  CHECK(kindOf("guesthouse-") == Kind::None);
  CHECK(kindOf("io.github.xnixy.Guesthouse") == Kind::None);   /* Guesthouse's own window is not a machine's */
  CHECK(kindOf("firefox") == Kind::None && kindOf("steam_app_1091500") == Kind::None && kindOf("gamescope") == Kind::None);
  CHECK(kindOf("my-guesthouse-thing") == Kind::None);
  /* an app id rules over the command line */
  CHECK(kindOf("firefox", cmd({"guesthouse-screen", "w11"})) == Kind::None);

  /* no app id: the command line */
  CHECK(kindOf("", cmd({"guesthouse-screen", "w11"})) == Kind::Screen);
  CHECK(kindOf("", cmd({"/usr/bin/guesthouse-screen", "w11", "--fullscreen"})) == Kind::Screen);
  CHECK(kindOf("", cmd({"guesthouse-screen", "--app-windows", "w11"})) == Kind::AppWindow);
  CHECK(kindOf("", cmd({"guesthouse-screen"})) == Kind::None);
  CHECK(kindOf("", cmd({"guesthouse-screen", "--verbose"})) == Kind::None);
  CHECK(kindOf("", cmd({"guesthouse-screen", "a/b"})) == Kind::None);
  CHECK(kindOf("", cmd({"guesthouse-screen", ""})) == Kind::None);
  CHECK(kindOf("", cmd({"guesthouse-screenx", "w11"})) == Kind::None);
  CHECK(kindOf("", cmd({"/opt/notguesthouse-screen", "w11"})) == Kind::None);
  CHECK(kindOf("", cmd({"mpv", "guesthouse-screen"})) == Kind::None);
  CHECK(kindOf("", "") == Kind::None);
  CHECK(kindOf("", std::string("guesthouse-screen\0w11", 21)) == Kind::Screen);   /* without the last NUL */

  /* /proc is read only for a window without an app id */
  {
    const std::string proc = "/tmp/test_guest_window." + std::to_string(::getpid());
    fs::remove_all(proc);
    fs::create_directories(proc + "/77");
    fs::create_directories(proc + "/78");
    std::ofstream(proc + "/77/cmdline") << cmd({"guesthouse-screen", "w11"});
    std::ofstream(proc + "/78/cmdline") << cmd({"/usr/bin/mpv", "film.mkv"});
    CHECK(commandOf(77, proc) == cmd({"guesthouse-screen", "w11"}));
    CHECK(kindOfWindow("", 77, proc) == Kind::Screen && isGuestWindow("", 77, proc));
    CHECK(kindOfWindow("", 78, proc) == Kind::None && !isGuestWindow("", 78, proc));
    CHECK(kindOfWindow("", 79, proc) == Kind::None);   /* gone */
    CHECK(kindOfWindow("", 0, proc) == Kind::None && commandOf(-1, proc).empty());
    CHECK(kindOfWindow("mpv", 77, proc) == Kind::None);   /* an app id rules */
    CHECK(kindOfWindow("io.github.xnixy.Guesthouse.Screen", 78, proc) == Kind::Screen);
    const std::string guest = cmd({"/opt/guesthouse-screen","--app-windows","w11-lab"});
    const std::string app = "guesthouse-w11-lab-alicegame-a0b15f";
    std::ofstream(proc + "/77/cmdline") << guest;
    CHECK(gameLease(app, guest) == "spatialhub-vm.w11-lab.alicegame");
    CHECK(gameLease(app, cmd({"guesthouse-screen","w11-lab"})).empty());
    CHECK(gameLease(app, cmd({"guesthouse-screen","--app-windows"})).empty());
    CHECK(gameLease(app, cmd({"guesthouse-screen","--app-windows","../lab"})).empty());
    CHECK(gameLease("guesthouse-w11-lab-../etc", guest).empty());
    CHECK(!gameDepth(app,77,proc,proc));
    const auto token = proc + "/" + gameLease(app, guest);
    const int fd = ::open(token.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    CHECK(fd >= 0 && ::flock(fd, LOCK_EX | LOCK_NB) == 0);
    CHECK(gameDepth(app,77,proc,proc));
    CHECK(selection(app,77,proc,proc).renderPci.empty());
    CHECK(::write(fd, "pci=0000:01:00.0", 16) == 16);
    CHECK(selection(app,77,proc,proc).renderPci == "0000:01:00.0");
    CHECK(::pwrite(fd, "x", 1, 15) == 1);
    CHECK(gameDepth(app,77,proc,proc) && selection(app,77,proc,proc).renderPci.empty());
    CHECK(!gameDepth(app,78,proc,proc));
    CHECK(!gameDepth("guesthouse-w11-alicegame-a0b15f",77,proc,proc));
    CHECK(!gameDepth("guesthouse-w11-lab-steam-fb9518",77,proc,proc));
    CHECK(!gameDepth(kScreenAppId,77,proc,proc));
    CHECK(autoGameDepth(true,false,false));
    CHECK(!autoGameDepth(true,true,false) && !autoGameDepth(true,false,true) && !autoGameDepth(false,false,false));
    ::close(fd);
    CHECK(!gameDepth(app,77,proc,proc));
    std::ofstream(proc + "/77/cmdline") << cmd({"guesthouse-screen","w11-lab"});
    CHECK(!gameDepth(kScreenAppId,77,proc,proc));
    const int screen = ::open((proc + "/spatialhub-vm.w11-lab.@screen").c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    CHECK(screen >= 0 && ::flock(screen, LOCK_EX | LOCK_NB) == 0);
    CHECK(::write(screen, "pci=0000:02:00.0", 16) == 16);
    CHECK(gameDepth(kScreenAppId,77,proc,proc) && selection("",77,proc,proc).renderPci == "0000:02:00.0");
    CHECK(!gameDepth(app,77,proc,proc) && !gameDepth("mpv",77,proc,proc));
    ::close(screen);
    CHECK(!gameDepth(kScreenAppId,77,proc,proc));
    const auto follow = proc + "/spatialhub-vm.w11-lab.@screen.follow";
    const int control = ::open(follow.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    CHECK(control >= 0 && ::flock(control, LOCK_EX | LOCK_NB) == 0);
    const auto route = [&](const std::string &value) {
      auto record = "route=" + value;
      record.resize(118, ' ');
      CHECK(::pwrite(control, record.data(), record.size(), 0) == 118);
      return selection(kScreenAppId, 77, proc, proc);
    };
    const auto idle = route("");
    CHECK(idle.waiting() && !idle.enabled && !idle.video);
    const auto video = route("V 0 msedge");
    CHECK(video.video && !video.enabled && video.providerLease.empty());
    CHECK(videoModelAllowed(false, Kind::Screen, video.video));
    CHECK(!videoModelAllowed(true, Kind::Screen, video.video));
    const auto shortcut = route("G S alicegame");
    CHECK(shortcut.enabled && shortcut.steam.empty());
    const auto game = route("G 123456 alicegame");
    CHECK(game.enabled && !game.video && game.steam == "123456" && game.providerLease.empty());
    CHECK(game.gamePreset() == "123456" && shortcut.gamePreset() == "*");
    CHECK(idle.gamePreset().empty() && video.gamePreset().empty());
    // The viewer and its pill should agree on a name, even when the
    // host uses a path with different letter case or a different model.
    const auto preset = weftprofile::parse("weft on x4 adaptive");
    std::map<std::string, weftprofile::Game> profiles{{"AliceGame.EXE", preset}};
    CHECK(weftKey(game.key, game.steam, profiles) == "AliceGame.EXE");
    CHECK(weftKey(game.key, "", profiles) == "AliceGame.EXE");
    profiles["AliceGame.EXE"] = weftprofile::parse("other on x2");
    const auto own = weftKey(game.key, game.steam, profiles);
    CHECK(own != "AliceGame.EXE" && !own.empty());
    CHECK(weftKey("alicegame", "234567", profiles) != own);
    CHECK(weftKey("", "", profiles) != weftKey(game.key, "", profiles));
    profiles["AliceGame.EXE"] = preset;
    profiles["alicegame.exe"] = preset;
    CHECK(weftKey(game.key, game.steam, profiles) == own);
    profiles[own] = preset;
    profiles.erase("alicegame.exe");
    CHECK(weftKey(game.key, game.steam, profiles) == own);
    CHECK(weftKey("game-launcher", "", {{"game_launcher.exe", preset}}) == "game_launcher.exe");
    CHECK(game.viewLease == follow && !game.sameProfile(video));
    CHECK(game.sameProfile(route("G 123456 alicegame")));
    CHECK(!game.sameProfile(route("G 123456 other")));
    CHECK(route("G S ../bad").waiting() && route("G ??? unknown").waiting());
    CHECK(route("G 123456 alicegame").enabled);
    std::ofstream(proc + "/77/cmdline") << guest;
    CHECK(selection(app,77,proc,proc).steam == "123456");
    CHECK(!selection("guesthouse-w11-lab-mpv",77,proc,proc).enabled);
    CHECK(!selection("steam_app_123456",77,proc,proc).selected());
    ::close(control);
    CHECK(!selection(app,77,proc,proc).selected());
    using Action = FollowWindow::Action;
    FollowWindow state;
    CHECK(state.update(game, false, false) == Action::None);
    CHECK(state.update(game, false, true) == Action::Enter);
    CHECK(state.update(game, true, true) == Action::None);
    CHECK(state.update(video, true, true) == Action::None);
    CHECK(state.update(idle, true, true) == Action::Leave);
    CHECK(state.update(game, true, true) == Action::None);
    CHECK(state.update(idle, true, true) == Action::None);
    CHECK(state.update(game, false, true) == Action::Enter);
    CHECK(state.update(game, true, true) == Action::None);
    CHECK(state.update(game, false, true) == Action::None);
    CHECK(state.update(game, false, true) == Action::None);
    CHECK(state.update({}, false, true) == Action::None);
    CHECK(state.update(game, false, true) == Action::Enter);
    CHECK(state.update({}, true, true) == Action::Leave);
    CHECK(state.requested);
    // A rejected or delayed Wayland request leaves fullscreen unchanged.
    CHECK(state.update({}, true, false) == Action::Leave);
    CHECK(state.update({}, false, false) == Action::None);
    CHECK(!state.requested);
    CHECK(state.update({}, true, false) == Action::None);  // manual fullscreen afterwards

    CHECK(state.update(game, false, true) == Action::Enter);
    CHECK(state.update(game, true, true) == Action::None);
    for (unsigned i = 0; i < FollowWindow::maxLeaves; ++i)
      CHECK(state.update(idle, true, false) == Action::Leave);
    CHECK(state.update(idle, true, false) == Action::Unconfirmed);
    CHECK(!state.requested);
    CHECK(state.update(idle, true, false) == Action::None);

    // Do not carry a retry into a different fullscreen session.
    CHECK(state.update(game, false, true) == Action::Enter);
    CHECK(state.update(game, true, true) == Action::None);
    CHECK(state.update({}, true, true) == Action::Leave);
    CHECK(state.update(video, true, true) == Action::None);
    CHECK(!state.requested && state.update({}, true, true) == Action::None);
    fs::remove_all(proc);
  }

  // Parallax starts at the first valid Linux pose. Even small motion
  // moves both axes, without snapping when the camera loses the face.
  Parallax motion;
  motion.step(0, false, 0, 0, 0, 1, 1);
  motion.step(1, true, 7, 11, 65, 1, 1);
  CHECK(motion.horizontal == 0 && motion.vertical.now == 0);
  motion.step(1.1, true, 7.01, 11.01, 65, 1, 1);
  CHECK(motion.horizontal > 0 && motion.vertical.now > 0);
  motion.step(1.2, true, 150, -100, 65, 1, 1);
  CHECK(motion.horizontal < 1 && motion.vertical.now > -attract::kDesktopVerticalLimit);
  const auto before = motion.horizontal;
  motion.step(1.3, true, NAN, 0, 50, 1, 1);
  CHECK(motion.horizontal > 0 && motion.horizontal < before);
  motion.step(1.4, true, 1, 2, 65, 0, 1);
  CHECK(motion.horizontal == 0 && motion.vertical.now == 0 && !motion.ready);

  /* the class */
  CHECK(classify(false, Kind::Screen) == Content::Vm);
  CHECK(classify(true, Kind::Screen) == Content::Vm);   /* even if its process looks like a game */
  CHECK(classify(false, Kind::AppWindow) == Content::Vm);
  CHECK(classify(true, Kind::None) == Content::Game);
  CHECK(classify(false, Kind::None) == Content::Video);
  CHECK(std::string(word(Content::Vm)) == "vm");
  /* the video depth network: only a video, and a window not known yet counts as one, as before */
  CHECK(videoModelAllowed(false, Kind::None));
  CHECK(!videoModelAllowed(true, Kind::None));
  CHECK(!videoModelAllowed(false, Kind::Screen));
  CHECK(!videoModelAllowed(false, Kind::AppWindow));
  /* never a priority game */
  CHECK(priorityGameAllowed(Kind::None));
  CHECK(!priorityGameAllowed(Kind::Screen) && !priorityGameAllowed(Kind::AppWindow));

  /* the controller: with no bridge (today) nothing changes */
  CHECK(!bridgeForwarding());
  CHECK(!padGoesToGuest("io.github.xnixy.Guesthouse.Screen", 1));
  CHECK(!padGoesToGuest(false, Kind::Screen));
  setBridgeForwarding(true);
  CHECK(padGoesToGuest("io.github.xnixy.Guesthouse.Screen", 1));
  CHECK(padGoesToGuest("guesthouse-w11-notepad", 1));
  CHECK(!padGoesToGuest("firefox", 1));
  CHECK(padGoesToGuest(true, Kind::Screen) && !padGoesToGuest(true, Kind::None));
  setBridgeForwarding(false);
  CHECK(!padGoesToGuest("io.github.xnixy.Guesthouse.Screen", 1));

  std::printf("%s\n", failures ? "FAILED" : "all the guest window checks pass");
  return failures ? 1 : 0;
}

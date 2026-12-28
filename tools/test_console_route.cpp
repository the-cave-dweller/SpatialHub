// Build with c++ -std=c++17 -Isrc tools/test_console_route.cpp -o test_console_route
#include "console_route.h"
#include <cstdio>

static int failures;
static void check(bool ok, const char *description) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", description);
  if (!ok) ++failures;
}

int main() {
  using namespace consoleroute;
  const Window panel{"panel", true, true, false, false, true};
  const Window app{"editor", true, true};
  const Window active{"game", true, true, false, true};
  const Window idle{"game", false, true, false, true};
  const Window minimized{"game", false, true, true, true};
  const Window closed{"game", true, false, false, true};
  const Window windowed{"game", true, true};
  const Window replacement{"game2", true, true, false, true};
  const Window checkout{"payment", true, true};

  const Window unidentified{"", true, true, false, true};
  Watch launch(Target::Game, 5, {panel, idle});
  check(launch.step(6, {idle, app}) == Result::Wait && launch.step(7, {closed}) == Result::Wait &&
        launch.step(8, {unidentified}) == Result::Wait &&
        launch.step(124, {}) == Result::Wait && launch.step(125, {app}) == Result::Leave &&
        launch.timedOut() && launch.step(126, {active}) == Result::Leave,
        "unfocused, unmapped and unidentified windows cannot arm a late return");
  Watch steamTimeout(Target::Steam, 10, {panel});
  check(steamTimeout.step(54, {checkout}) == Result::Wait &&
        steamTimeout.step(55, {checkout}) == Result::Leave && steamTimeout.timedOut(),
        "a failed Big Picture launch leaves the current task in front");

  Watch play(Target::Game, 0, {app});
  check(play.step(1, {active}) == Result::Wait && play.step(200, {windowed}) == Result::Wait &&
        play.step(201, {windowed, panel}) == Result::Wait && play.step(202, {closed, app}) == Result::Wait &&
        play.step(203, {app}) == Result::Return && !play.timedOut(),
        "a game survives app id changes and returns after closing over the original desktop");
  Watch running(Target::Game, 0, {active});
  check(running.step(1, {}) == Result::Wait && running.step(2, {panel}) == Result::Return,
        "a game already active at handoff can exit before the next snapshot");
  Watch hidden(Target::Game, 0, {active});
  check(hidden.step(1, {minimized}) == Result::Wait && hidden.step(20, {minimized}) == Result::Wait &&
        hidden.step(21, {}) == Result::Leave && !hidden.timedOut(),
        "closing a minimized game does not resurface the console");
  Watch switched(Target::Game, 0, {app});
  check(switched.step(1, {active}) == Result::Wait && switched.step(2, {idle, app}) == Result::Wait &&
        switched.step(3, {app}) == Result::Leave,
        "switching back to the original task before exit cancels the return");
  Watch resumed(Target::Game, 0, {active});
  check(resumed.step(1, {idle, app}) == Result::Wait && resumed.step(2, {active}) == Result::Wait &&
        resumed.step(3, {}) == Result::Wait && resumed.step(4, {}) == Result::Return,
        "explicitly resuming the game allows a later return");
  Watch splash(Target::Game, 0, {active});
  check(splash.step(1, {}) == Result::Wait && splash.step(1.5, {replacement}) == Result::Wait &&
        splash.step(3, {replacement}) == Result::Wait && splash.step(4, {}) == Result::Wait &&
        splash.step(5, {}) == Result::Return,
        "a replacement game window restarts the close grace period");
  Watch lateTask(Target::Game, 0, {active});
  check(lateTask.step(1, {}) == Result::Wait && lateTask.step(2, {app}) == Result::Leave,
        "a new task appearing during the grace period keeps focus");

  Watch steam(Target::Steam, 0, {active});
  check(steam.step(60, {windowed}) == Result::Wait && steam.step(61, {windowed}) == Result::Return,
        "Big Picture can end while the same Steam window remains open");
  Watch popup(Target::Steam, 0, {active});
  check(popup.step(1, {idle, checkout}) == Result::Wait && popup.step(80, {idle, checkout}) == Result::Wait &&
        popup.step(81, {checkout}) == Result::Leave,
        "closing Big Picture behind a payment window never interrupts checkout");
  Watch pending(Target::Steam, 0, {active});
  check(pending.step(1, {windowed}) == Result::Wait && pending.step(2, {checkout}) == Result::Leave,
        "a checkout dialog may arrive after fullscreen was cleared");
  Watch paid(Target::Steam, 0, {panel});
  check(paid.step(1, {active}) == Result::Wait && paid.step(2, {checkout, idle}) == Result::Wait &&
        paid.step(40, {active}) == Result::Wait && paid.step(41, {}) == Result::Wait &&
        paid.step(42, {}) == Result::Return,
        "a dialog can give focus back to Big Picture before a normal exit");

  const Window otherGuest{"another-app-in-w11", true, true, false, false, false, true};
  const Window store{"steam-dialog", true, true, false, false, false, true};
  const Window sibling{"game2", false, true, false, true};
  Watch coldVm(Target::Guesthouse, 0, {app});
  check(coldVm.step(75, {otherGuest}) == Result::Wait && coldVm.step(112, {idle}) == Result::Wait &&
        coldVm.step(119, {active}) == Result::Wait && coldVm.step(300, {windowed}) == Result::Wait &&
        coldVm.step(301, {app}) == Result::Wait && coldVm.step(302, {app}) == Result::Return,
        "the exact guest application can take focus after a cold start and return over the previous desktop");
  Watch noGuest(Target::Guesthouse, 0, {idle});
  check(noGuest.step(3, {otherGuest, idle}) == Result::Wait && noGuest.step(5, {}) == Result::Wait &&
        noGuest.step(120, {otherGuest}) == Result::Leave && noGuest.timedOut(),
        "an inactive guest game and another window of the same VM cannot arm a return");
  Watch guestDialog(Target::Guesthouse, 0, {active, sibling});
  check(guestDialog.step(2, {sibling}) == Result::Wait && guestDialog.step(20, {sibling}) == Result::Wait &&
        guestDialog.step(21, {replacement}) == Result::Wait && guestDialog.step(22, {}) == Result::Wait &&
        guestDialog.step(23, {}) == Result::Return,
        "closing a guest dialog waits for the remaining application window to close");
  Watch guestCheckout(Target::Guesthouse, 0, {store});
  check(guestCheckout.step(1, {active}) == Result::Wait && guestCheckout.step(2, {store}) == Result::Leave,
        "Steam keeps focus after a guest game closes even if it was already open");
  Watch guestSwitch(Target::Guesthouse, 0, {otherGuest});
  check(guestSwitch.step(1, {active}) == Result::Wait && guestSwitch.step(2, {}) == Result::Wait &&
        guestSwitch.step(2.5, {otherGuest}) == Result::Leave,
        "a different guest app appearing during the return delay keeps focus");
  Watch guestMinimized(Target::Guesthouse, 0, {active});
  check(guestMinimized.step(1, {minimized}) == Result::Wait && guestMinimized.step(2, {}) == Result::Leave,
        "a minimized guest game cannot reopen Console on exit");
  Watch guestReuse(Target::Guesthouse, 0, {active});
  check(guestReuse.step(1, {Window{"game", true, true, false, false, false, true}}) == Result::Leave,
        "a guest UUID reassigned to a different application ends the handoff");
  return failures != 0;
}

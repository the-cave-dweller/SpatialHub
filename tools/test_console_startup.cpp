// Build with c++ -std=c++17 -Isrc tools/test_console_startup.cpp -o test_console_startup
#include "console_login.h"
#include <cassert>
#include <iostream>
#include <fstream>

using namespace consolestart;

int main() {
  char scratch[] = "/tmp/spatialhub-login-XXXXXX";
  if (!::mkdtemp(scratch)) return 1;
  ::setenv("XDG_CONFIG_HOME", scratch, 1);
  ::setenv("XDG_RUNTIME_DIR", scratch, 1);
  ::setenv("WAYLAND_DISPLAY", "wayland-test", 1);
  const std::string root = scratch, last = root + "/last-mode", hook = loginPath();
  const std::string program = root + "/Hub 100%/spatialhub";
  assert(hook == root + "/autostart/spatialhub-console.desktop");
  for (Mode m : {Mode::Desktop, Mode::Console, Mode::Remember}) assert(parse(name(m)) == m);
  for (auto text : {"", "Desktop", "CONSOLE", "1", "unknown"}) assert(parse(text) == Mode::Desktop);
  assert(lastMode(last) == Mode::Desktop);
  assert(wantsConsole(Mode::Console, Mode::Desktop));
  assert(!wantsConsole(Mode::Desktop, Mode::Console));
  assert(!wantsConsole(Mode::Remember, lastMode(last)));
  assert(remember(last, Mode::Console) && wantsConsole(Mode::Remember, lastMode(last)));
  assert(remember(last, Mode::Desktop) && !wantsConsole(Mode::Remember, lastMode(last)));
  assert(!remember(last, Mode::Remember));
  assert(replace(last, "console\ninvalid") && lastMode(last) == Mode::Desktop);
  std::string value;
  auto save = [&](const char *s) { value = s; return true; };
  auto fail = [](const char *) { return false; };
  assert(!setMode(Mode::Console, program, fail) && !std::filesystem::exists(hook));
  assert(!setMode(Mode::Console, "/tmp/a\nInvalid=path", save) && value.empty());
  assert(!setMode(Mode::Console, "relative-path", save) && value.empty());
  assert(setMode(Mode::Console, program, save) && value == "console");
  const auto entry = readSmall(hook);
  assert(entry.find("/Hub 100%%/spatialhub\" service console-login\n") != std::string::npos);
  assert(!setMode(Mode::Remember, "/tmp/other", fail) && readSmall(hook) == entry);
  assert(setMode(Mode::Remember, program, save) && value == "remember" && readSmall(hook) == entry);
  assert(!setMode(Mode::Desktop, program, fail) && readSmall(hook) == entry);
  assert(setMode(Mode::Desktop, program, save) && value == "desktop" && !std::filesystem::exists(hook));
  assert(replace(hook, "unrelated"));
  assert(!setMode(Mode::Console, program, save) && removeLogin() && readSmall(hook) == "unrelated");
  assert(::unlink(hook.c_str()) == 0 && ::symlink(last.c_str(), hook.c_str()) == 0);
  assert(!setMode(Mode::Console, program, save) && readSmall(last) == "console\ninvalid");

  // Use a file fixture for ticket delivery. No compositor, input or authentication is involved.
  assert(requestPath().empty() && !requestLogin());
  std::ofstream(root + "/wayland-test") << "not a socket";
  assert(requestPath().empty() && !requestLogin());
  const auto request = root + "/login-request";
  assert(!takeLogin(request, bootSeconds()));
  assert(replace(request, std::to_string(bootSeconds())));
  assert(!takeLogin(root + "/other-request", bootSeconds()));
  assert(takeLogin(request, bootSeconds()) && !takeLogin(request, bootSeconds()));
  for (const char *bad : {"4", "36", "-1", "abc", "22\n", "112211221122112211221122"})
    assert(replace(request, bad) && !takeLogin(request, 35));
  assert(replace(request, "5") && takeLogin(request, 35));
  auto issue = [&] { assert(replace(request, std::to_string(bootSeconds()))); };
  LoginWindow first(request);
  issue();
  assert(!first.poll(10) && !first.poll(11.49) && first.poll(11.5));
  LoginWindow restart(request);
  assert(!restart.poll(12) && !restart.poll(14));
  issue();
  assert(!first.poll(14.5) && restart.poll(14.5));
  LoginWindow late(request);
  assert(!late.poll(20) && !late.poll(21.5));
  issue();
  assert(!late.poll(51));
  std::filesystem::remove_all(root);
  std::cout << "Startup choices, state, rollback, login scope, expiry and one-shot delivery passed\n";
}

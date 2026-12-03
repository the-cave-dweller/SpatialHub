/* prueba_ownlist.cpp — the pieces the user adds to the Steam line (src/ownlist.h): parameters, commands, game options and
   gamescope's. How what is set is cut into pieces, how one enters and leaves, which can be added and how the lists are stored.
   g++ -std=c++17 -O1 -Isrc tools/prueba_ownlist.cpp -o /tmp/ownlist && /tmp/ownlist   */
#include "ownlist.h"

#include <cstdio>

static int failures = 0;
#define CHECK(c, what)                                         \
  do {                                                         \
    const bool ok_ = (c);                                      \
    if (!ok_) ++failures;                                      \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what);    \
  } while (0)

using namespace ownlist;

static std::string cut(Kind k, const std::string &value, const std::vector<std::string> &list = {}) {
  std::string t;
  for (const Piece &p : pieces(k, value, list)) t += (t.empty() ? "" : " | ") + p.text + (p.listed ? "*" : "");
  return t;
}

int main() {
  /* cutting */
  CHECK(cut(kVariables, "DXVK_HUD=fps  PROTON_LOG=1") == "DXVK_HUD=fps | PROTON_LOG=1", "variables: one per word");
  CHECK(cut(kVariables, "WINEDLLOVERRIDES=\"dinput8=n,b;version=n\" A=1") == "WINEDLLOVERRIDES=\"dinput8=n,b;version=n\" | A=1", "variables: what is in quotes is not split");
  CHECK(cut(kCommands, "gamemoderun mangohud --dlsym") == "gamemoderun | mangohud --dlsym", "commands: each known wrapper starts one, its options stay with it");
  CHECK(cut(kCommands, "taskset -c 0-7 /usr/bin/gamemoderun") == "taskset -c 0-7 | /usr/bin/gamemoderun", "commands: with their values and with a path");
  CHECK(cut(kCommands, "mine --x 3 other") == "mine --x 3 other", "commands: an unknown one stays whole");
  CHECK(cut(kCommands, "mine --x 3 other", {"other"}) == "mine --x 3 | other*", "commands: one of the list starts its own piece");
  CHECK(cut(kOptions, "--launcher-skip -w 2560 -h 1440 +exec a.cfg -dx12") == "--launcher-skip | -w 2560 | -h 1440 | +exec a.cfg | -dx12", "options: each flag with its value");
  CHECK(cut(kOptions, "-pos -1 -5") == "-pos -1 -5", "options: a negative number is a value");
  CHECK(cut(kOptions, "-w 2560", {"-w"}) == "-w 2560", "options: one of the list does not take half of another");
  CHECK(cut(kOptions, "skipintro -x", {"skipintro"}) == "skipintro* | -x", "options: without a dash too");
  CHECK(cut(kGamescope, "-r 60 --sharpness 5 -e") == "-r 60 | --sharpness 5 | -e", "gamescope: each flag with its value");
  CHECK(cut(kOptions, "a | b") == "a | b" && pieces(kOptions, "a | b", {}).size() == 1, "what cannot be read stays whole");
  CHECK(pieces(kCommands, "", {}).empty() && pieces(kCommands, "  ", {}).empty(), "nothing set, no pieces");

  /* on and off */
  CHECK(with(kCommands, "gamemoderun", {"gamemoderun"}, "mangohud --dlsym", true) == "gamemoderun mangohud --dlsym", "on: at the end");
  CHECK(with(kCommands, "gamemoderun mangohud --dlsym", {}, "gamemoderun", false) == "mangohud --dlsym", "off: only that one leaves");
  CHECK(with(kCommands, "taskset -c 0-7 gamemoderun", {}, "taskset -c 8-15", true) == "gamemoderun taskset -c 8-15", "the same program, not twice");
  CHECK(with(kVariables, "FOO=1 BAR=x", {}, "FOO=2", true) == "BAR=x FOO=2", "the same variable, not twice");
  CHECK(with(kVariables, "FOO=2 BAR=x", {}, "FOO=1", false) == "FOO=2 BAR=x", "FOO=1 off does not remove FOO=2");
  CHECK(with(kOptions, "-w 2560 -dx12", {}, "-w 1920", true) == "-dx12 -w 1920", "the same option with another value, not twice");
  CHECK(with(kOptions, "+exec a.cfg", {}, "+exec b.cfg", true) == "+exec a.cfg +exec b.cfg", "a + order, as many as wanted");
  CHECK(with(kGamescope, "-r 60 -e", {}, "-r 75", true) == "-e -r 75", "gamescope: the same flag, not twice");
  CHECK(with(kOptions, with(kOptions, "", {}, "-dx12", true), {}, "-dx12", false).empty(), "on and off leaves nothing");
  CHECK(with(kOptions, "-dx12", {}, "a | b", true) == "-dx12", "what cannot be carried does not go in");
  CHECK(isSet(kCommands, "gamemoderun mangohud --dlsym", {}, "mangohud  --dlsym") && !isSet(kCommands, "gamemoderun mangohud --dlsym", {}, "mangohud"), "set: the whole piece");
  CHECK(isSet(kOptions, "-dx12 -w 2560", {"-dx12"}, "-dx12") && !isSet(kOptions, "-dx12 -w 2560", {}, "-w"), "set: not a bit of another one");

  /* which can be added */
  CHECK(check(kVariables, "A_b9=/opt/x.so:/y") == kOk && check(kVariables, "W=\"a=n;b=n\"") == kOk, "variable: ok, with quotes too");
  CHECK(check(kVariables, "FOO") == kNotVariable && check(kVariables, "FOO=") == kNotVariable && check(kVariables, "9X=1") == kNotVariable && check(kVariables, "gamemoderun a=1") == kNotVariable,
        "variable: not without a value, with a digit first or more than one");
  CHECK(check(kVariables, "MANGOHUD=1") == kHasRow && check(kVariables, "MANGOHUD_CONFIG=fps") == kOk, "variable: not the ones with a checkbox of their own");
  CHECK(check(kVariables, "FOO=a;rm") == kCannotCarry && check(kCommands, "a | b") == kCannotCarry && check(kOptions, "$(x)") == kCannotCarry && check(kOptions, "%command%") == kCannotCarry &&
            check(kOptions, "\"open") == kCannotCarry && check(kCommands, "") == kCannotCarry,
        "nothing the line cannot carry");
  CHECK(check(kCommands, "gamemoderun") == kOk && check(kCommands, "taskset -c 0-7") == kOk, "command: ok");
  CHECK(check(kCommands, "FOO=1") == kIsVariable && check(kCommands, "--x") == kNotCommand && check(kCommands, "gamescope -f") == kHasRow &&
            check(kCommands, "/usr/bin/odysseyvk juego") == kHasRow && check(kCommands, "/usr/bin/spatialhub game") == kHasRow,
        "command: not a variable, an option or one with a place of its own");
  CHECK(check(kGamescope, "-r 60") == kOk && check(kGamescope, "60") == kNotFlag && check(kGamescope, "-W 1920") == kHasRow && check(kGamescope, "--adaptive-sync") == kHasRow && check(kGamescope, "-e --") == kNotFlag,
        "gamescope: options only, and not the ones with a row");
  CHECK(check(kOptions, "--launcher-skip") == kOk && check(kOptions, "skipintro") == kOk && check(kOptions, std::string(201, 'x')) == kCannotCarry, "option: any, up to 200");
  CHECK(typed(kVariables, "DXVK_HUD=fps PROTON_LOG=1 DXVK_HUD=fps").size() == 2 && typed(kCommands, "gamemoderun mangohud").size() == 2 && typed(kOptions, "-w 2560 -h 1440").size() == 2,
        "several typed at once are added one by one");

  CHECK(check(kCommands, "'/usr/bin/spatialhub' juego") == kHasRow && check(kCommands, "'/opt/Game Tools/odysseyvk' game") == kHasRow,
        "quoted executable paths still belong to their dedicated command row");

  /* uninstalling */
  CHECK(withoutUs("ODYSSEYVK=1 ENABLE_MAKO=1 MAKO_FG_HOST=/home/u/.local/share/odysseyvk/mako-fg/mako-fg-host odysseyvk juego %command%", false) == "ENABLE_MAKO=1 %command%", "without us: the wrapper, our variables and our generator");
  CHECK(withoutUs("ODYSSEYVK=1 ENABLE_MAKO=1 DISABLE_LSFGVK=1 MAKO_FG_HOST=/opt/x odysseyvk juego %command%", true).empty(), "and MAKO's: nothing is left");
  CHECK(withoutUs("gamescope -f -- env ODYSSEYVK=1 DXVK_HUD=fps /usr/local/bin/odysseyvk juego gamemoderun %command% -dx12 odysseyvk juego", false) ==
            "gamescope -f -- env DXVK_HUD=fps gamemoderun %command% -dx12 odysseyvk juego",
        "the rest stays as it was, and what the game is handed is not touched");
  CHECK(withoutUs("gamescope -f -- env ODYSSEYVK=1 MANGOHUD=1 spatialhub game %command%", false, "3840x2160") == "gamescope -W 3840 -H 2160 -f -- env MANGOHUD=1 %command%",
        "a gamescope that went at the monitor's because of us is left with a size");
  CHECK(withoutUs("gamescope -w 1280 -h 720 -f -- odysseyvk juego %command%", false, "3840x2160") == "gamescope -w 1280 -h 720 -f -- %command%" &&
            withoutUs("gamescope -f -- MANGOHUD=1 %command%", false, "3840x2160") == "gamescope -f -- MANGOHUD=1 %command%" &&
            withoutUs("gamescope -F fsr -f -- odysseyvk juego %command%", false, "3840x2160") == "gamescope -F fsr -f -- %command%" &&
            withoutUs("gamescope -S fit -f -- odysseyvk juego %command%", false, "3840x2160") == "gamescope -S fit -f -- %command%",
        "not one that has its size, one that upscales or one that did not go through us");
  CHECK(withoutUs("MANGOHUD=1 %command% --x", true) == "MANGOHUD=1 %command% --x" && withoutUs("", true).empty() && withoutUs("%command%", true).empty(), "a line without us stays the same");
  CHECK(withoutUs("odysseyvk juego %command%; echo hi", false) == "%command%; echo hi", "one that cannot be read only loses the wrapper");
  CHECK(withoutUs("/usr/bin/spatialhub game %command%; echo hi", false) == "%command%; echo hi", "a compound launch line also loses the canonical wrapper");
  CHECK(withoutUs("WINEDLLOVERRIDES=\"a=n;b=n\" ODYSSEYVK_FPS=60 odysseyvk juego %command%", false) == "WINEDLLOVERRIDES=\"a=n;b=n\" %command%", "with its quotes");

  for (bool removeMako : {false, true}) {
    CHECK(withoutUs("/usr/bin/nice -n 5 spatialhub game %command%", removeMako) == "/usr/bin/nice -n 5 %command%" &&
          withoutUs("nice --adjustment='5' -- '/opt/Game Tools/odysseyvk' juego -- %command%", removeMako) ==
              "nice --adjustment='5' -- %command%", "uninstall keeps nice and its adjustment, removing only its child wrapper");
    CHECK(withoutUs("ODYSSEYVK=1 SDL_VIDEODRIVER=wayland  '/usr/bin/gamescope' -f -- env ODYSSEYVK_FPS=60 nice -n 5 spatialhub game %command%",
                    removeMako, "3840x2160") ==
              "SDL_VIDEODRIVER=wayland  '/usr/bin/gamescope' -W 3840 -H 2160 -f -- env nice -n 5 %command%",
          "size insertion stays on Gamescope after removing assignments on both sides");
    CHECK(withoutUs("/usr/bin/env -- 'NOTE=outer  value' gamescope -W 800 -H 600 -- odysseyvk juego %command% --title 'spatialhub game'",
                    removeMako, "3840x2160") ==
              "/usr/bin/env -- 'NOTE=outer  value' gamescope -W 800 -H 600 -- %command% --title 'spatialhub game'",
          "an outer env and explicit Gamescope size survive uninstall");
    CHECK(withoutUs("NEURAL_FORGE_ENABLE=1 '/usr/bin/spatialhub' game -- %command% -dx12", removeMako) ==
              "NEURAL_FORGE_ENABLE=1 %command% -dx12", "uninstall consumes the wrapper's own separator");
    CHECK(withoutUs("/opt/games/bin/spatialhub juego %command% | tee launch.log", removeMako) ==
              "%command% | tee launch.log", "uninstall removes the complete executable path before an opaque suffix");
    CHECK(withoutUs("env NOTE='x y' gamemoderun '/opt/Game Tools/spatialhub' game -- %command%; echo 'spatialhub game profile'", removeMako) ==
              "env NOTE='x y' gamemoderun %command%; echo 'spatialhub game profile'", "only the quoted executable in the first command is removed");
    CHECK(withoutUs("gamescope --title 'spatialhub game profile' -- env ODYSSEYVK=1 gamemoderun '/usr/bin/spatialhub' game -- %command% --windowed",
                    removeMako, "3840x2160") ==
              "gamescope -W 3840 -H 2160 --title 'spatialhub game profile' -- env gamemoderun %command% --windowed",
          "native cleanup uses the child executable and preserves the quoted Gamescope title");
  }
  for (const char *line : {"./launcher  --profile spatialhub game --windowed %command%",
                           "gamescope --title 'spatialhub game profile' -- ./launcher --profile spatialhub game %command%",
                           "gamescope -- ./launcher ODYSSEYVK=1 --profile /usr/bin/spatialhub game %command%",
                           "%command% --title 'spatialhub game profile' | tee log",
                           "%command% | /opt/games/bin/spatialhub juego -- tee log",
                           "echo $(spatialhub game foo) && spatialhub game %command%",
                           "$launcher_dir/spatialhub juego %command% | tee log",
                           "spatialhub game \"%command%\" | tee log",
                           "echo before\nspatialhub game %command%",
                           "--title 'spatialhub game profile' --profile spatialhub game --windowed"}) {
    CHECK(withoutUs(line, true, "3840x2160") == line, "unrelated arguments and shell commands survive uninstall byte for byte");
  }

  /* what was changed in Steam */
  auto all = [](const std::vector<std::string> &v) {
    std::string t;
    for (const std::string &p : v) t += (t.empty() ? "" : " | ") + p;
    return t;
  };
  CHECK(all(added(kCommands, "gamemoderun", "gamemoderun mangohud --dlsym")) == "mangohud --dlsym", "a command that was added");
  CHECK(all(added(kOptions, "", "-dx12 -w 2560")) == "-dx12 | -w 2560" && all(added(kOptions, "-w 2560", "-w 1920")) == "-w 1920", "options: from nothing, and another value");
  CHECK(all(added(kVariables, "A=1", "B=2 A=1")) == "B=2" && added(kVariables, "A=1 B=2", "B=2 A=1").empty() && added(kVariables, "A=1", "").empty(), "variables: only what is new; another order or taking one away is nothing to add");
  CHECK(added(kVariables, "", "MANGOHUD=0").empty() && added(kGamescope, "", "-f").empty() && added(kOptions, "", "a | b").empty(), "not what has its own setting, nor what cannot be carried");
  CHECK(previousSteamPiece(kVariables, "A=\"before edit\" B=2", "A=new B=2", "A=new") == "A=\"before edit\"" &&
        restoreSteamPiece(kVariables, "A=new B=3", "A=new", "A=\"before edit\"") == "A=\"before edit\" B=3",
        "undo restores just the previous variable, preserving a later unrelated edit");
  CHECK(previousSteamPiece(kOptions, "-dx12", "-dx12 --launcher-skip", "--launcher-skip") == "" &&
        restoreSteamPiece(kOptions, "-dx12 --launcher-skip", "--launcher-skip", "") == "-dx12",
        "undo removes an addition without changing the other options");
  CHECK(restoreSteamPiece(kCommands, "taskset -c 8-15 gamemoderun", "taskset -c 8-15", "taskset -c 0-7") ==
        "taskset -c 0-7 gamemoderun", "undo preserves the order of wrappers");
  CHECK(!restoreSteamPiece(kVariables, "A=new A=another", "A=new", "A=old") &&
        !restoreSteamPiece(kVariables, "A=changed-again", "A=new", "A=old") &&
        !previousSteamPiece(kVariables, "A=1 A=2", "A=3", "A=3"), "ambiguous or stale changes cannot overwrite Steam");

  /* the lists */
  const std::vector<std::string> l = fromText(kCommands, "# note\ngamemoderun\n\n  taskset   -c 0-7  \nbad | one\ngamemoderun\n");
  CHECK(l.size() == 2 && l[0] == "gamemoderun" && l[1] == "taskset -c 0-7", "the list: without comments, what cannot be carried or repeats");
  for (int k = 0; k < kKinds; k++) {
    const std::vector<std::string> v = k == kVariables ? std::vector<std::string>{"A=1", "B=\"x y\""} : std::vector<std::string>{"-a 1", "b"};
    CHECK(fromText((Kind)k, toText((Kind)k, v)) == v, "and it comes back the same from its file");
  }
  CHECK(fromText(kVariables, "ENABLE_LSFG=1\nnope\n").size() == 1, "the list of before is read as it was");
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}

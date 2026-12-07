// One game per launch (src/game_copies.h).
// g++ -std=c++20 -O1 -o /tmp/test_game_copies tools/test_game_copies.cpp && /tmp/test_game_copies
//
// The rules on made-up process lists, then real processes: a launcher that exits at once and starts the game a second later
// (the game must stay, and only once), the same launcher starting the game again while it runs (the copy is stopped, the first
// stays), a game that starts itself again and exits (the new one stays), and the same program outside the launch (left alone).
#include "../src/game_copies.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <sys/wait.h>
#include <thread>

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

static std::string cmd(const char *a, const char *b = nullptr) {
  std::string s = a;
  if (b) s += std::string(1, '\0') + b;
  return s;
}

static void rules() {
  using gamecopies::Proc;
  const std::string game = cmd("S:\\Games\\Cyberpunk 2077\\bin\\x64\\Cyberpunk2077.exe", "-launchedWithGamepad=\"Xbox360\"");
  const std::vector<Proc> three = {{10, 100.0, game}, {11, 123.0, game}, {12, 124.0, game}};
  auto stop = gamecopies::copiesToStop(three, "Cyberpunk2077.exe", 130.0);
  check(stop == std::vector<long>({11, 12}), "two later copies of a running game are stopped, the first stays");
  check(gamecopies::copiesToStop(three, "Cyberpunk2077.exe", 125.5) == std::vector<long>({11}), "a copy younger than the grace waits");
  check(gamecopies::copiesToStop({{10, 100.0, game}}, "cyberpunk2077.EXE", 200.0).empty(), "one copy is the game");
  check(gamecopies::copiesToStop({{11, 123.0, game}}, "Cyberpunk2077.exe", 200.0).empty(),
        "the first copy gone (a game that started itself again): the new one stays");
  check(gamecopies::copiesToStop({{10, 100.0, game}, {11, 100.3, game}}, "Cyberpunk2077.exe", 200.0).empty(),
        "two started together (a game whose first process waits for the second): both stay");
  check(gamecopies::copiesToStop({{10, 100.0, game}, {11, 120.0, cmd("S:\\x\\Cyberpunk2077.exe", "-other")}}, "Cyberpunk2077.exe", 200.0).empty(),
        "another command line is not a copy");
  check(gamecopies::copiesToStop({{10, 100.0, cmd("/opt/QtWebEngineProcess.exe", "--type=renderer")},
                                  {11, 120.0, cmd("/opt/QtWebEngineProcess.exe", "--type=renderer")}}, "Cyberpunk2077.exe", 200.0).empty(),
        "copies of another program (a launcher's helpers) are not touched");
  check(gamecopies::copiesToStop(three, "", 200.0).empty(), "without a known game nothing is stopped");
  check(gamecopies::programOf(cmd("/home/u/Game/bin/Game")) == "game" && gamecopies::programOf(cmd("C:\\A\\B.EXE")) == "b.exe",
        "the program of Unix and Windows command lines");
}

/* a game process: `sleep` under the game's name, started from a launcher process that exits at once (double fork: the game is
   not our child, as with Wine or pressure-vessel) */
static void launch(const std::string &dir, double after, int seconds, const char *session) {
  const pid_t p = ::fork();
  if (p == 0) {
    if (session) ::setenv(gamecopies::kSessionVar, session, 1);
    else ::unsetenv(gamecopies::kSessionVar);
    if (::fork() == 0) {
      ::setsid();
      std::this_thread::sleep_for(std::chrono::duration<double>(after));
      const std::string name = dir + "/Game.exe", secs = std::to_string(seconds);
      ::execlp("sleep", name.c_str(), secs.c_str(), (char *)nullptr);
      ::_exit(127);
    }
    ::_exit(0);   /* the launcher exits before the game is there */
  }
  int st = 0;
  ::waitpid(p, &st, 0);
}

static std::vector<long> alive(const std::string &session) {
  std::vector<long> out;
  for (const auto &p : gamecopies::scan("Game.exe", session)) out.push_back(p.pid);
  std::sort(out.begin(), out.end());
  return out;
}

static void runFor(gamecopies::Guard &guard, double seconds, std::vector<long> *stopped) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
  while (std::chrono::steady_clock::now() < end) {
    for (long pid : guard.step()) stopped->push_back(pid);
    ::waitpid(-1, nullptr, WNOHANG);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
}

static void processes() {
  const std::string session = "test-" + std::to_string(::getpid());
  char tmpl[] = "/tmp/game-copies-XXXXXX";
  const std::string dir = ::mkdtemp(tmpl);
  gamecopies::Guard guard("Game.exe", session);
  std::vector<long> stopped;

  /* the first process exits at once and the game comes a second later: one game, nothing stopped */
  launch(dir, 1.0, 12, session.c_str());
  runFor(guard, 4.0, &stopped);
  const std::vector<long> first = alive(session);
  check(first.size() == 1 && stopped.empty(), "a launcher that exits before the game: the game starts once and stays");

  /* the launcher starts it again while it runs: that copy is stopped and the first one stays */
  launch(dir, 0.0, 12, session.c_str());
  launch(dir, 0.5, 12, session.c_str());
  runFor(guard, 4.0, &stopped);
  check(alive(session) == first && stopped.size() == 2, "two more copies while the game runs: both stopped, the first one stays");

  /* the same program outside this launch is not ours */
  launch(dir, 0.0, 12, nullptr);
  launch(dir, 0.0, 12, "another-launch");
  runFor(guard, 3.0, &stopped);
  check(stopped.size() == 2, "the same program from another launch or outside one is left alone");

  /* a game that starts itself again: the first copy exits within the grace, the new one stays */
  for (long pid : first) ::kill((pid_t)pid, SIGTERM);
  const std::string again = "again-" + std::to_string(::getpid());
  gamecopies::Guard guard2("Game.exe", again);
  std::vector<long> stopped2;
  launch(dir, 0.0, 12, again.c_str());
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  const std::vector<long> old = alive(again);
  launch(dir, 0.3, 12, again.c_str());
  runFor(guard2, 0.8, &stopped2);
  for (long pid : old) ::kill((pid_t)pid, SIGTERM);   /* it exits after starting the new one */
  runFor(guard2, 3.0, &stopped2);
  check(alive(again).size() == 1 && stopped2.empty(), "a game that starts itself again and exits: the new copy stays");

  for (const std::string &s : {session, again, std::string("another-launch")})
    for (long pid : alive(s)) ::kill((pid_t)pid, SIGKILL);
  /* the ones outside a launch */
  for (const auto &p : gamecopies::scan("Game.exe", "")) ::kill((pid_t)p.pid, SIGKILL);
  std::string cmdline;
  DIR *d = ::opendir("/proc");
  while (dirent *e = d ? ::readdir(d) : nullptr)
    if (gamecopies::readFile(std::string("/proc/") + e->d_name + "/cmdline", cmdline) && cmdline.rfind(dir + "/Game.exe", 0) == 0)
      ::kill((pid_t)std::atol(e->d_name), SIGKILL);
  if (d) ::closedir(d);
  ::rmdir(dir.c_str());
}

int main() {
  rules();
  processes();
  std::printf("%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}

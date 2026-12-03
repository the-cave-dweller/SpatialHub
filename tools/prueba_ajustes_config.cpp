/* prueba_ajustes_config.cpp — what the user chooses lives in ~/.config/spatialhub, and what was in ~/.local/state/odysseyvk is moved
   there once (rutaAjusteOdyssey and moveSettingsToConfig, src/util.cpp). In homes of its own, made and deleted here: never the real
   one. Without windows or card. Run it from the repository root (it looks for the names in src/).

     g++ -std=c++17 -O1 -Isrc tools/prueba_ajustes_config.cpp src/ajuste.cpp src/mako.cpp src/util.cpp src/idioma.cpp -o /tmp/ajustes_config -lpthread
     /tmp/ajustes_config */
#include "ajuste.h"
#include "aspect.h"
#include "depth_memory.h"
#include "fg_memory.h"

#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <filesystem>
#include <regex>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

static int bad = 0;
static void check(bool ok, const std::string &what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what.c_str());
  bad += !ok;
}
static std::string text(const fs::path &p) {
  std::string t;
  readSmallFile(p.string(), t);
  return t;
}
static void write(const fs::path &p, const std::string &t) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << t;
}

static std::vector<fs::path> made;
/* a home nobody has used; with `state`, the state goes to that folder instead of the home's */
static fs::path newHome(const std::string &state = {}) {
  std::string t = (fs::temp_directory_path() / "ajustes-config-XXXXXX").string();
  if (!mkdtemp(t.data())) std::exit(2);
  made.push_back(t);
  ::setenv("HOME", t.c_str(), 1);
  ::unsetenv("XDG_STATE_HOME");
  if (!state.empty()) ::setenv("XDG_STATE_HOME", state.c_str(), 1);
  return t;
}
static fs::path config(const fs::path &home) { return home / ".config/spatialhub"; }
static fs::path state(const fs::path &home) { return home / ".local/state/odysseyvk"; }

/* nothing was left half way (the temporary of a copy) */
static bool clean(const fs::path &dir) {
  for (const auto &e : fs::directory_iterator(dir))
    if (e.path().filename().string().find(".tmp") != std::string::npos) return false;
  return true;
}

int main() {
  const bool root = ::geteuid() == 0;   /* the permissions say nothing to it */

  {
    const auto home = newHome();
    const auto configFile = config(home) / "serve.conf";
    const std::string original = std::string(128 << 10, '#') + "\noriginal = yes\n";
    write(configFile, original);
    constexpr int writers = 16;
    int start[2];
    if (::pipe(start) != 0) return 2;
    std::vector<pid_t> children;
    for (int index = 0; index < writers; ++index) {
      const pid_t pid = ::fork();
      if (pid < 0) return 2;
      if (pid == 0) {
        ::close(start[1]);
        char signal;
        if (::read(start[0], &signal, 1) != 1) ::_exit(2);
        ::_exit(ajuste::fijarEnServeConf("section_" + std::to_string(index), "saved", nullptr) ? 0 : 1);
      }
      children.push_back(pid);
    }
    ::close(start[0]);
    const char release[writers]{};
    if (::write(start[1], release, sizeof release) != sizeof release) return 2;
    ::close(start[1]);
    bool saved = true;
    for (pid_t child : children) {
      int status = 0;
      const pid_t reaped = ::waitpid(child, &status, 0);
      saved = saved && reaped == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }
    const std::string contents = text(configFile);
    const auto values = ajuste::leerServeConf();
    check(saved && values.size() == writers + 1 && contents.rfind(original, 0) == 0 && clean(config(home)),
          "simultaneous saves from separate processes keep every change and the original comments");

    const auto backup = config(home) / "serve.conf.auterior";
    const std::string beforeBackup = text(backup);
    rlimit before{}, limited{};
    ::getrlimit(RLIMIT_FSIZE, &before);
    limited = before;
    limited.rlim_cur = 64 << 10;
    const auto oldSignal = std::signal(SIGXFSZ, SIG_IGN);
    if (::setrlimit(RLIMIT_FSIZE, &limited) != 0) return 2;
    const bool shortWrite = !ajuste::fijarEnServeConf("original", "changed", nullptr);
    ::setrlimit(RLIMIT_FSIZE, &before);
    std::signal(SIGXFSZ, oldSignal);
    check(shortWrite && text(configFile) == contents && text(backup) == beforeBackup && clean(config(home)),
          "a short write keeps both the working settings and their backup intact");
  }

  { /* the list is the one in the code */
    std::set<std::string> used, known, state;
    const std::regex re("ruta(Ajuste|Estado)Odyssey\\(\"([A-Za-z0-9._-]+)\"\\)");
    int files = 0;
    for (const auto &e : fs::recursive_directory_iterator("src")) {
      const std::string ext = e.path().extension().string();
      if (ext != ".cpp" && ext != ".h") continue;
      const std::string t = text(e.path());
      files++;
      for (std::sregex_iterator i(t.begin(), t.end(), re), end; i != end; ++i) ((*i)[1] == "Ajuste" ? used : state).insert((*i)[2]);
    }
    for (const char *n : settingsOnceInState()) known.insert(n);
    check(files > 50 && used == known, "settingsOnceInState() has the names the code asks for, and no other");
    for (const std::string &n : used) check(!state.count(n), n + " is not also asked for in the state");
  }

  struct File {
    const char *name;
    std::string (*path)();
    const char *old;
  };
  const File files[] = {
      {"profundidad-juegos", depthmem::path, "# note\n* = dlss\n730390 = neural\n"},
      {"oem-aceptado", depthmem::oemNoticePath, "# accepted\n"},
      {"generacion-juegos", fgmem::path, "Stray-Win64-Shipping.exe = si\n"},
      {"proporcion-juegos", aspect::path, "730390 = 4:3 no fijo\n"},
      {"panel-secciones", [] { return rutaAjusteOdyssey("panel-secciones"); }, "integ-hdr\nefx:SMAA\n"},
  };
  for (const File &f : files) {
    const std::string n = f.name, old = f.old;
    {
      const fs::path h = newHome();
      check(f.path() == (config(h) / n).string() && !fs::exists(f.path()) && fs::is_directory(config(h)), n + ", a new home: its place, and the folder to write it");
    }
    {
      const fs::path h = newHome();
      write(state(h) / n, old);
      write(state(h) / "hub", "x");
      check(f.path() == (config(h) / n).string() && text(f.path()) == old && !fs::exists(state(h) / n), n + ", in the state: moved whole");
      check(fs::exists(state(h) / "hub"), n + ": the rest of the state stays");
      write(config(h) / n, "changed");
      check(text(f.path()) == "changed" && !fs::exists(state(h) / n), n + ": only once");
    }
    {
      const fs::path h = newHome();
      write(state(h) / n, old);
      write(config(h) / n, "newer");
      check(text(f.path()) == "newer" && text(state(h) / n) == old, n + ", in both: the one in .config rules and the other stays");
    }
    if (!root) {
      const fs::path h = newHome();
      write(state(h) / n, old);
      ::chmod((state(h) / n).c_str(), 0);
      f.path();
      check(!fs::exists(state(h) / n) && fs::exists(config(h) / n), n + ", unreadable: moved as it is");
      ::chmod((config(h) / n).c_str(), 0600);
      check(text(config(h) / n) == old, n + ": and nothing of it lost");
    }
  }

  { /* through the memories themselves */
    const fs::path h = newHome();
    for (const File &f : files) write(state(h) / f.name, f.old);
    check(depthmem::modeOf("730390") == "neural" && depthmem::modeOf("*") == "dlss" && depthmem::oemAccepted(), "the depth of each game, read after moving it");
    check(fgmem::choiceOf("Stray-Win64-Shipping.exe") == 1 && aspect::of("730390").choice == aspect::k43 && aspect::of("730390").rigid == 1, "and the generation and the shape");
    check(depthmem::store("5", "nativa") && depthmem::modeOf("730390") == "neural" && depthmem::modeOf("5") == "nativa", "a new one goes with those that were");
    check(std::distance(fs::directory_iterator(state(h)), fs::directory_iterator()) == 1 && fs::exists(state(h) / "panel-secciones"), "and only what nobody asked for yet is left in the state");
  }
  {
    newHome();
    check(depthmem::store("5", "oem") && depthmem::modeOf("5") == "oem" && fgmem::store("A.exe", true) && fgmem::choiceOf("A.exe") == 1 &&
              aspect::choose("5", aspect::k1610) && aspect::of("5").choice == aspect::k1610 && depthmem::acceptOem() && depthmem::oemAccepted(),
          "a new home: the first thing chosen is kept");
  }

  if (!root) { /* what cannot be moved is not lost */
    const fs::path h = newHome();
    write(state(h) / "profundidad-juegos", "5 = dlss\n");
    ::chmod(state(h).c_str(), 0500);
    check(depthmem::modeOf("5") == "dlss" && fs::exists(state(h) / "profundidad-juegos") && clean(config(h)), "a state that cannot be written to: copied");
    ::chmod(state(h).c_str(), 0700);
    const fs::path h2 = newHome();
    write(state(h2) / "profundidad-juegos", "5 = dlss\n");
    write(state(h2) / "perfiles", "x\n");
    fs::create_directories(config(h2));
    ::chmod(config(h2).c_str(), 0500);
    const std::vector<std::string> left = moveSettingsToConfig();
    check(left == std::vector<std::string>{"perfiles", "profundidad-juegos"} && text(state(h2) / "profundidad-juegos") == "5 = dlss\n", "a .config that cannot be written to: both stay where they were, and they are said");
    ::chmod(config(h2).c_str(), 0700);
    check(moveSettingsToConfig().empty() && depthmem::modeOf("5") == "dlss" && fs::is_empty(state(h2)), "and the next time they are moved");
  }

  { /* what the uninstaller does before deleting the state */
    const fs::path h = newHome();
    for (const char *n : settingsOnceInState()) write(state(h) / n, std::string(n) + "\n");
    write(state(h) / "estado", "x");
    const bool all = moveSettingsToConfig().empty();
    bool same = true;
    for (const char *n : settingsOnceInState()) same = same && text(config(h) / n) == std::string(n) + "\n";
    check(all && same && fs::exists(state(h) / "estado") && std::distance(fs::directory_iterator(state(h)), fs::directory_iterator()) == 1, "all of them at once, and only them");
    newHome();
    check(moveSettingsToConfig().empty(), "with nothing to move, nothing is left");
  }

  { /* the state in another file system: there rename does not work */
    char shm[] = "/dev/shm/ajustes-config-XXXXXX";
    struct stat a{}, b{};
    const bool other = mkdtemp(shm) && ::stat(shm, &a) == 0 && ::stat(newHome().c_str(), &b) == 0 && a.st_dev != b.st_dev;
    if (!other) std::printf("--   another file system: not tried (/dev/shm and the temporary folder are the same)\n");
    else {
      const fs::path st = fs::path(shm) / "odysseyvk";
      fs::path h = newHome(shm);
      write(st / "generacion-juegos", "A.exe = si\n");
      check(fgmem::choiceOf("A.exe") == 1 && !fs::exists(st / "generacion-juegos") && clean(config(h)), "another file system: moved");
      const std::string big(1 << 20, 'x');
      h = newHome(shm);
      write(st / "perfiles", big);
      rlimit before{}, small{};
      ::getrlimit(RLIMIT_FSIZE, &before);
      small = before, small.rlim_cur = 64 << 10;   /* as with the disk full: the copy stops half way */
      std::signal(SIGXFSZ, SIG_IGN);
      ::setrlimit(RLIMIT_FSIZE, &small);
      const std::vector<std::string> left = moveSettingsToConfig();
      ::setrlimit(RLIMIT_FSIZE, &before);
      check(left == std::vector<std::string>{"perfiles"} && text(st / "perfiles") == big && clean(config(h)) && !fs::exists(config(h) / "perfiles"), "a copy cut half way: no setting cut short, and the whole one stays");
      check(moveSettingsToConfig().empty() && text(config(h) / "perfiles") == big && !fs::exists(st / "perfiles"), "and with room again it is moved");
      if (!root) {
        h = newHome(shm);
        write(st / "generacion-juegos", "A.exe = si\n");
        ::chmod((st / "generacion-juegos").c_str(), 0);
        check(moveSettingsToConfig() == std::vector<std::string>{"generacion-juegos"} && fs::exists(st / "generacion-juegos") && clean(config(h)), "unreadable in another file system: it stays, and it is said");
      }
    }
    std::error_code ec;
    fs::remove_all(shm, ec);
  }

  for (const fs::path &p : made) {
    std::error_code ec;
    fs::remove_all(p, ec);
  }
  std::printf("%d wrong\n", bad);
  return bad ? 1 : 0;
}

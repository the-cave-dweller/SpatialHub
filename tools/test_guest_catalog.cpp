// c++ -std=c++17 -Isrc tools/test_guest_catalog.cpp -o test_guest_catalog
// Only inspect metadata and argument vectors. Never run Guesthouse or a desktop entry.
#include "guest_catalog.h"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace guestcatalog;
using std::string;

static void check(bool condition, const string &message) {
  if (!condition) throw std::runtime_error(message);
}

static void put(const fs::path &path, const string &text) {
  fs::create_directories(path.parent_path());
  std::ofstream file(path);
  file << text;
  file.close();
  check(file.good(), "write fixture");
  fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write);
}

static void test(const fs::path &home) {
  const auto data = home / "data elsewhere";
  const auto launcher = home / ".local/bin/guesthouse";
  const auto fallback = home / ".local/lib/guesthouse/current/guesthouse";
  const auto machine = data / "guesthouse/machines/Alpha/machine.json";
  const string app = "guesthouse-alpha-glide", id = "guesthouse:" + app;
  const auto shortcut = data / "applications" / (app + ".desktop");
  const auto icon = data / "icons/hicolor/64x64/apps" / (app + ".png");
  ::setenv("XDG_DATA_HOME", data.c_str(), 1);
  ::setenv("XDG_STATE_HOME", (home / "state").c_str(), 1);
  ::setenv("XDG_RUNTIME_DIR", home.c_str(), 1);
  ::unsetenv("HOME");
  check(!installed() && games().empty(), "missing HOME");
  ::setenv("HOME", home.c_str(), 1);
  const auto systemLauncher = executable();  // Some hosts install Guesthouse system-wide.
  put(launcher, "fixture");
  check(executable() == systemLauncher, "ignore a non-executable file");
  fs::permissions(launcher, fs::perms::all);
  check(executable() == systemLauncher, "ignore a writable launcher");
  put(fallback, "fixture");
  fs::permissions(fallback, fs::perms::owner_all);
  check(installed() && executable() == fallback, "versioned installation");
  fs::permissions(launcher, fs::perms::owner_all);
  check(installed() && executable() == launcher && games().empty(), "user launcher takes precedence");

  const string header = "[Desktop Entry]\nType=Application\nCategories=ActionGame;Game;\n"
                        "Exec=/bin/false %U\nTryExec=/bin/false\n";
  const string first = header + "StartupWMClass=" + app + "\nX-Guesthouse-Machine=Alpha\n";
  const string base = first + "Name=Glide\nX-Guesthouse-Program=";
  const string valid = base + R"(C:\\New Games\\Glide.exe)" "\n";
  put(icon, "fixture");
  put(shortcut, valid + "Icon=" + icon.string() + "\n[Desktop Action other]\nName=Other\nHidden=true\n");
  Entry entry;
  check(!resolve(id, entry), "missing machine");
  put(machine, "{}");
  const string other = "guesthouse-beta-glide";
  const auto second = data / "applications" / (other + ".desktop");
  put(data / "guesthouse/machines/Beta/machine.json", "{}");
  put(second, header + "StartupWMClass=" + other + "\nX-Guesthouse-Machine=Beta\nName=Glide (Beta)\n"
                       "X-Guesthouse-Start-Menu=true\nX-Guesthouse-Program=Arcade/Glide\\sDeluxe\n");
  const auto both = games();
  check(both.size() == 2 && both[0].id == id && both[1].id == "guesthouse:" + other, "distinct, sorted IDs");
  check(both[0].name == "Glide (Alpha)" && both[1].name == "Glide (Beta)", "one suffix per machine");
  check(both[0].icon == icon && both[1].icon.empty(), "optional game artwork");
  check(both[0].argv == std::vector<string>{launcher, "--app", "Alpha", R"(C:\New Games\Glide.exe)"}, "direct app");
  check(both[1].argv == std::vector<string>{launcher, "--app", "Beta", "--start-menu", "Arcade/Glide Deluxe"},
        "Start menu shortcut");
  check(matches(id, "Guesthouse-Alpha-Glide") && !matches(id, other) && !matches(id, app + "-helper") &&
        !matches(id, "glide") && !matches(id, "guesthouse-alpha"), "match only the complete application ID");
  for (const auto &alias : {app, id + ".desktop", "guesthouse:../applications/" + app, "steam:" + app})
    check(!resolve(alias, entry), "reject alias " + alias);
  fs::remove(second);
  fs::rename(icon, home / "external.png");
  fs::create_symlink(home / "external.png", icon);
  check(resolve(id, entry) && entry.icon.empty(), "ignore a linked icon");
  put(shortcut, base + R"(shell:AppsFolder\\Vendor.Glide_123!Game)" "\n");
  check(resolve(id, entry) && entry.argv.back() == R"(shell:AppsFolder\Vendor.Glide_123!Game)", "packaged app");

  auto reject = [&](const string &text, const string &reason) {
    put(shortcut, text);
    check(!resolve(id, entry) && entry.argv.empty() && games().empty(), reason);
  };
  for (const string flag : {"Hidden=true", "NoDisplay=true", "Terminal=true", "Name=Duplicate",
                            "X-Guesthouse-Machine=Beta", R"(X-Guesthouse-Target=C:\\Steam\\SteamWebHelper.exe)"})
    reject(valid + flag + "\n", flag);
  reject(first + "Name=\nX-Guesthouse-Program=Glide.exe\n", "empty name");
  auto replace = [&](const string &from, const string &to) {
    return string(valid).replace(valid.find(from), from.size(), to);
  };
  reject(replace("ActionGame;Game;", "ActionGame;"), "category must contain an exact Game token");
  reject(replace(app, other), "StartupWMClass disagrees with the filename");
  reject(replace("Machine=Alpha", "Machine=Beta"), "machine disagrees with the application ID");
  reject(replace("Name=Glide", "Name=Glide\n[Desktop Action other]"), "action cannot supply the main program");
  reject(base + "Arcade/../Glide\nX-Guesthouse-Start-Menu=true\n", "Start menu traversal");
  for (const string program : {"--app", "Glide.exe --extra", "Glide.cmd", R"(C:\\..\\Glide.exe)",
                               R"(\\\\server\\Glide.exe)", "shell:AppsFolder\\\\Bad!App!More", "bad\\q.exe"})
    reject(base + program + "\n", program);
  reject(valid + '\0', "embedded NUL");
  reject(valid + "#" + string(16384, 'x'), "oversized file");
  put(shortcut, valid);
  fs::permissions(shortcut, fs::perms::group_write, fs::perm_options::add);
  check(!resolve(id, entry), "group-writable shortcut");
  put(home / "external.desktop", valid);
  fs::remove(shortcut);
  fs::create_symlink(home / "external.desktop", shortcut);
  check(!resolve(id, entry), "linked shortcut");
  fs::remove(shortcut);
  check(::mkfifo(shortcut.c_str(), 0600) == 0 && games().empty(), "ignore a pipe without blocking");
  fs::remove(shortcut);
  put(shortcut, valid);
  check(resolve(id, entry) && entry.argv == both[0].argv, "restore shortcut");
  fs::remove(machine);
  check(!resolve(id, entry) && entry.argv.empty(), "withdrawn machine invalidates saved launch");
  fs::remove(launcher);
  fs::remove(fallback);
  check(installed() == !systemLauncher.empty(), "removing the user installation");
}

int main() {
  char root[] = "/tmp/spatialhub-guest-catalog-XXXXXX";
  if (!::mkdtemp(root)) return 1;
  try {
    test(root);
  } catch (const std::exception &error) {
    std::cerr << "test_guest_catalog: " << error.what() << '\n';
    fs::remove_all(root);
    return 1;
  }
  fs::remove_all(root);
  std::cout << "test_guest_catalog: all passed\n";
}

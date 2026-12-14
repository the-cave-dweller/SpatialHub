/* test_game_library.cpp — Steam's library as the hub lists it (src/game_library.h), on fixtures and without Steam: the text
   VDF with Windows' doubled backslashes, the libraries of libraryfolders.vdf, the appmanifests (tools, half-installed games and
   a second copy left out), the three layouts of the cover cache, and the binary shortcuts.vdf of the games added by hand
   (newer entries with their appid, older ones whose appid is worked out, hidden ones, tags) with their grid covers.

   tools/test_game_library.sh builds and runs it on Linux; the Windows CI runs it with the fixtures' folder:
     test_game_library tools/fixtures/steam_library */
#include "../src/game_library.h"

#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

namespace fs = std::filesystem;

namespace {

/* a shortcuts.vdf as Steam writes it: 0x00 an object, 0x01 a string, 0x02 a 32-bit number, 0x08 an object's end */
struct Vdf {
  std::string b;
  void object(const std::string &k) { b += '\0', b += k, b += '\0'; }
  void text(const std::string &k, const std::string &v) { b += '\x01', b += k, b += '\0', b += v, b += '\0'; }
  void number(const std::string &k, uint32_t v) {
    b += '\x02', b += k, b += '\0';
    for (int i = 0; i < 4; i++) b += (char)((v >> (8 * i)) & 0xff);
  }
  void end() { b += '\x08'; }
};

std::string shortcutsFile() {
  Vdf v;
  v.object("shortcuts");
  /* a newer client's entry, with every field it writes */
  v.object("0");
  v.number("appid", 3000000001u);
  v.text("AppName", "Mi Juego Ñandú");
  v.text("Exe", "\"C:\\Games\\Mi Juego\\game.exe\"");
  v.text("StartDir", "\"C:\\Games\\Mi Juego\\\"");
  v.text("icon", "");
  v.text("ShortcutPath", "");
  v.text("LaunchOptions", "-windowed");
  v.number("IsHidden", 0);
  v.number("AllowDesktopConfig", 1);
  v.number("AllowOverlay", 1);
  v.number("OpenVR", 0);
  v.number("Devkit", 0);
  v.text("DevkitGameID", "");
  v.number("DevkitOverrideAppID", 0);
  v.number("LastPlayTime", 1705000000u);
  v.text("FlatpakAppID", "");
  v.object("tags");
  v.text("0", "favorite");
  v.end();
  v.end();
  /* an older client's: lower-case keys and no appid */
  v.object("1");
  v.text("appname", "Old Game");
  v.text("exe", "\"C:\\Games\\Old Game\\old.exe\"");
  v.text("StartDir", "\"C:\\Games\\Old Game\\\"");
  v.object("tags");
  v.end();
  v.end();
  /* hidden by the user: not listed */
  v.object("2");
  v.number("appid", 3000000003u);
  v.text("AppName", "Hidden Tool");
  v.text("Exe", "\"C:\\Tools\\tool.exe\"");
  v.number("IsHidden", 1);
  v.end();
  v.end();   /* shortcuts */
  v.end();   /* the file */
  return v.b;
}

void writeFile(const fs::path &p, const std::string &bytes) {
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary);
  f << bytes;
}

std::string escapedForVdf(const std::string &path) {
  std::string out;
  for (char c : path) {
    out += c;
    if (c == '\\') out += '\\';   /* Steam doubles them */
  }
  return out;
}

void textVdf() {
  const std::string lib = "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n\t}\n"
                          "\t\"1\"\n\t{\n\t\t\"path\"\t\t\"D:\\\\SteamLibrary\"\n\t}\n}\n";
  const std::vector<std::string> paths = gamelib::vdfValues(lib, "path");
  CHECK(paths.size() == 2);
  CHECK(paths.size() == 2 && paths[0] == "C:\\Program Files (x86)\\Steam");
  CHECK(paths.size() == 2 && paths[1] == "D:\\SteamLibrary");
  CHECK(gamelib::vdfValue(lib, "path") == "C:\\Program Files (x86)\\Steam");
  CHECK(gamelib::vdfValue(lib, "missing").empty());
  CHECK(gamelib::vdfValue("\"name\"\t\t\"Say \\\"hi\\\"\"", "name") == "Say \"hi\"");

  gamelib::SteamApp a;
  CHECK(gamelib::parseAppManifest("\"AppState\"\n{\n\t\"appid\"\t\t\"70\"\n\t\"name\"\t\t\"Half-Life\"\n\t\"StateFlags\"\t\t\"4\"\n"
                                  "\t\"installdir\"\t\t\"Half-Life\"\n\t\"LastPlayed\"\t\t\"1600000000\"\n}\n",
                                  a));
  CHECK(a.appid == "70" && a.name == "Half-Life" && a.installdir == "Half-Life" && a.lastPlayed == 1600000000 && a.stateFlags == 4);
  CHECK(gamelib::playable(a));
  CHECK(!gamelib::parseAppManifest("\"AppState\" { }", a));

  CHECK(gamelib::isTool("Proton 9.0"));
  CHECK(gamelib::isTool("Proton"));
  CHECK(gamelib::isTool("Proton Experimental"));
  CHECK(gamelib::isTool("Steam Linux Runtime 3.0 (sniper)"));
  CHECK(gamelib::isTool("Steamworks Common Redistributables"));
  CHECK(gamelib::isTool(""));
  CHECK(!gamelib::isTool("Protonaut"));
  CHECK(!gamelib::isTool("Portal 2"));
}

void shortcutIds() {
  CHECK(gamelib::shortcutGameId(3000000001u) == 12884901892328521728ull);
  CHECK(gamelib::isShortcutGameId("12884901892328521728"));
  CHECK(gamelib::shortcutAppidOf("12884901892328521728") == 3000000001u);
  CHECK(!gamelib::isShortcutGameId("620"));
  CHECK(!gamelib::isShortcutGameId("4294967296"));   /* above 32 bits but not a shortcut's */
  CHECK(!gamelib::isShortcutGameId("heroic:gog:1"));
  CHECK(!gamelib::isShortcutGameId(""));
  /* the CRC-32 of the executable as written plus the name, top bit set (checked against zlib's crc32) */
  CHECK(gamelib::legacyShortcutAppid("\"C:\\Games\\Old Game\\old.exe\"", "Old Game") == 2835063349u);
}

void shortcutsParse() {
  std::vector<gamelib::Shortcut> list;
  CHECK(gamelib::parseShortcuts(shortcutsFile(), list));
  CHECK(list.size() == 3);
  if (list.size() == 3) {
    CHECK(list[0].appid == 3000000001u);
    CHECK(list[0].name == "Mi Juego Ñandú");
    CHECK(list[0].exe == "\"C:\\Games\\Mi Juego\\game.exe\"");
    CHECK(list[0].launchOptions == "-windowed");
    CHECK(list[0].lastPlayed == 1705000000);
    CHECK(!list[0].hidden);
    CHECK(list[1].name == "Old Game" && list[1].appid == 2835063349u);
    CHECK(list[2].hidden);
  }
  /* cut short or not a shortcuts file: no crash, what was read until then */
  std::string cut = shortcutsFile();
  cut.resize(cut.size() / 2);
  std::vector<gamelib::Shortcut> partial;
  CHECK(!gamelib::parseShortcuts(cut, partial));
  CHECK(partial.size() <= 1);
  std::vector<gamelib::Shortcut> none;
  CHECK(!gamelib::parseShortcuts("\"libraryfolders\" {}", none) && none.empty());
  CHECK(!gamelib::parseShortcuts(std::string(), none) && none.empty());
  /* random bytes after the header never read out of bounds */
  std::mt19937 rng(7);
  for (int k = 0; k < 200; k++) {
    std::string junk = std::string("\0shortcuts\0", 11);
    for (int i = 0; i < 64; i++) junk += (char)(rng() & 0xff);
    std::vector<gamelib::Shortcut> j;
    gamelib::parseShortcuts(junk, j);
  }
  CHECK(true);
}

void onFixtures(const fs::path &fixtures) {
  std::error_code ec;
  const fs::path tmp = fs::temp_directory_path(ec) / ("spatialhub-game-library-" + std::to_string(std::random_device{}()));
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);
  fs::copy(fixtures, tmp, fs::copy_options::recursive, ec);
  CHECK(!ec);
  if (ec) std::printf("could not copy %s: %s\n", gamelib::textOf(fixtures).c_str(), ec.message().c_str());
  /* the libraries' paths, as Steam writes them on this system (doubled backslashes on Windows) */
  const fs::path folders = tmp / "steam" / "steamapps" / "libraryfolders.vdf";
  std::string vdf;
  CHECK(gamelib::readFile(folders, vdf));
  const std::string root = escapedForVdf(gamelib::textOf(tmp / ""));
  for (size_t p; (p = vdf.find("@ROOT@")) != std::string::npos;) vdf.replace(p, 6, root);
  writeFile(folders, vdf);
  const std::string steam = gamelib::textOf(tmp / "steam");

  const std::vector<std::string> libs = gamelib::steamLibraries({steam});
  CHECK(libs.size() == 2);   /* the root and library2; the root listed again in the file counts once */

  const std::vector<gamelib::SteamApp> apps = gamelib::installedApps({steam});
  CHECK(apps.size() == 3);
  if (apps.size() == 3) {
    CHECK(apps[0].appid == "1245620" && apps[0].name == "ELDEN RING");   /* the most recently played first */
    CHECK(apps[1].appid == "620" && apps[1].name == "Portal 2");          /* the root's copy, not library2's */
    CHECK(apps[2].appid == "1091500" && apps[2].stateFlags == 6);         /* installed with an update waiting: listed */
    CHECK(fs::equivalent(gamelib::pathOf(apps[0].library), tmp / "library2", ec));
  }
  for (const gamelib::SteamApp &a : apps) CHECK(a.appid != "1086940" && a.appid != "228980" && a.appid != "1493710");

  /* covers: a folder per game, a hash folder with the capsule, the old flat cache, none */
  CHECK(gamelib::libraryCover(steam, "620").find("library_600x900.jpg") != std::string::npos);
  CHECK(gamelib::libraryCover(steam, "1091500").find("library_capsule.jpg") != std::string::npos);
  CHECK(gamelib::libraryCover(steam, "1245620").find("1245620_library_600x900.jpg") != std::string::npos);
  CHECK(gamelib::libraryCover(steam, "70").empty());
  CHECK(gamelib::libraryCover("", "620").empty());

  /* shortcuts: two users' files, the hidden one out, the same game in both users listed once, the grid cover */
  writeFile(tmp / "steam" / "userdata" / "12345678" / "config" / "shortcuts.vdf", shortcutsFile());
  writeFile(tmp / "steam" / "userdata" / "87654321" / "config" / "shortcuts.vdf", shortcutsFile());
  writeFile(tmp / "steam" / "userdata" / "12345678" / "config" / "grid" / "3000000001p.png", "png");
  writeFile(tmp / "steam" / "userdata" / "anonymous" / "config" / "shortcuts.vdf", shortcutsFile());
  const std::vector<gamelib::Shortcut> cuts = gamelib::steamShortcuts(steam);
  CHECK(cuts.size() == 2);
  for (const gamelib::Shortcut &s : cuts) {
    CHECK(!s.hidden);
    CHECK(s.user == "12345678" || s.user == "87654321");
    if (s.appid == 3000000001u) CHECK(s.cover.find("3000000001p.png") != std::string::npos);
    if (s.appid == 2835063349u) CHECK(s.cover.empty());
  }
  CHECK(gamelib::steamShortcuts("").empty());
  CHECK(gamelib::installedApps({}).empty());
  fs::remove_all(tmp, ec);
}

}  // namespace

int main(int argc, char **argv) {
  textVdf();
  shortcutIds();
  shortcutsParse();
  const fs::path fixtures = gamelib::pathOf(argc > 1 ? argv[1] : "tools/fixtures/steam_library");
  std::error_code ec;
  if (!fs::is_directory(fixtures / "steam" / "steamapps", ec)) {
    std::printf("FAIL no fixtures in %s\n", gamelib::textOf(fixtures).c_str());
    return 1;
  }
  onFixtures(fixtures);
  std::printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "all ok", g_checks, g_failed);
  return g_failed ? 1 : 0;
}

/* prueba_anticheat.cpp — recognising a game's anticheat (capa/anticheat.h): by the names in its folder and, for VAC, by
   Steam's cache (appinfo.vdf, here a fake one in its three formats). Without Steam or games: everything in a temporary
   folder that is deleted at the end. g++ -std=c++17 -O1 -Icapa tools/prueba_anticheat.cpp -o /tmp/anticheat &&
   /tmp/anticheat   (the temporary folder, in $TMPDIR or /tmp).
   The second half is the Windows side (docs/PORT-WINDOWS.md, M-A): the same core on the layouts of Windows games (Unreal's
   <root>\<Project>\Binaries\Win64 with EasyAntiCheat\ or BattlEye\ at the root, steamapps\common, a second library, VAC,
   the catalog) and the one question, hookAllowed. The paths use the host's separator; nothing here needs Windows. */
#include "anticheat.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace fs = std::filesystem;

static int fallos = 0;
#define MIRA(c, que)                                           \
  do {                                                         \
    const bool bien_ = (c);                                    \
    if (!bien_) ++fallos;                                      \
    std::printf("%s  %s\n", bien_ ? "bien " : "MAL  ", que);   \
  } while (0)

static void toca(const fs::path &p) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << "x";
}

/* ---- a fake appinfo.vdf ---- */
static void u32(std::string &s, uint32_t v) { s.append((const char *)&v, 4); }
static void u64(std::string &s, uint64_t v) { s.append((const char *)&v, 8); }
struct Hace {
  bool conTabla;
  std::vector<std::string> tabla;
  void clave(std::string &s, const std::string &k) {
    if (!conTabla) {
      s += k, s.push_back('\0');
      return;
    }
    size_t i = 0;
    while (i < tabla.size() && tabla[i] != k) i++;
    if (i == tabla.size()) tabla.push_back(k);
    u32(s, (uint32_t)i);
  }
  /* appinfo { appid, common { name, category { category_N = 1 ... }, other { category_8 = 1 } } } */
  std::string arbol(uint32_t appid, const std::vector<int> &categorias, bool trampa) {
    std::string s;
    s.push_back(0), clave(s, "appinfo");
    s.push_back(2), clave(s, "appid"), u32(s, appid);
    s.push_back(0), clave(s, "common");
    s.push_back(1), clave(s, "name"), s += "Un juego", s.push_back('\0');
    s.push_back(7), clave(s, "grande"), u64(s, 1234567890123ULL);
    s.push_back(0), clave(s, "category");
    for (int c : categorias) s.push_back(2), clave(s, "category_" + std::to_string(c)), u32(s, 1);
    s.push_back(8);
    if (trampa) {   /* the same key outside «category» does not count */
      s.push_back(0), clave(s, "otro");
      s.push_back(2), clave(s, "category_8"), u32(s, 1);
      s.push_back(8);
    }
    s.push_back(8);   /* common */
    s.push_back(8);   /* appinfo */
    s.push_back(8);   /* the root */
    return s;
  }
};
static std::string appinfo(uint32_t formato) {
  Hace h{formato == 0x07564429u, {}};
  const size_t cab = formato == 0x07564427u ? 40 : 60;
  std::string entradas;
  auto entrada = [&](uint32_t appid, const std::vector<int> &cats, bool trampa) {
    const std::string a = h.arbol(appid, cats, trampa);
    u32(entradas, appid), u32(entradas, (uint32_t)(cab + a.size()));
    entradas.append(cab, '\7');   /* dates and hashes: any bytes */
    entradas += a;
  };
  entrada(730, {1, 8, 27}, false);     /* with VAC */
  entrada(1002, {2, 22}, false);       /* without */
  entrada(1003, {2}, true);            /* a category_8 that is not in «category» */
  entrada(440, {8}, false);            /* with */
  u32(entradas, 0);
  std::string s;
  u32(s, formato), u32(s, 1);
  if (formato == 0x07564429u) {
    u64(s, 16 + entradas.size());
    s += entradas;
    u32(s, (uint32_t)h.tabla.size());
    for (const std::string &k : h.tabla) s += k, s.push_back('\0');
  } else {
    s += entradas;
  }
  return s;
}


/* ---- Windows layouts: where the executable is not where the anticheat is ---- */
static void manifest(const fs::path &steamapps, const std::string &appid, const std::string &installdir) {
  fs::create_directories(steamapps);
  std::ofstream(steamapps / ("appmanifest_" + appid + ".acf"))
      << "\"AppState\"\n{\n\t\"appid\"\t\t\"" << appid << "\"\n\t\"installdir\"\t\t\"" << installdir << "\"\n}\n";
}

static void windowsLayouts(const fs::path &base) {
  using namespace anticheat;
  const fs::path steam = base / "Steam";
  const fs::path common = steam / "steamapps" / "common";
  auto verdict = [&](const fs::path &exe, const std::string &appid = "", const fs::path &root = fs::path(), const fs::path &catalog = fs::path()) {
    Query q;
    q.exe = exe, q.appid = appid, q.steamRoot = root, q.catalogFile = catalog;
    return hookAllowed(q);
  };

  /* Unreal: the executable in <root>\Game\Binaries\Win64, the anticheat at <root> */
  toca(common / "UeEac/Game/Binaries/Win64/Game-Win64-Shipping.exe"), toca(common / "UeEac/Engine/Binaries/ThirdParty/x.dll");
  toca(common / "UeEac/EasyAntiCheat/Settings.json"), toca(common / "UeEac/start_protected_game.exe");
  manifest(steam / "steamapps", "1111", "UeEac");
  const fs::path ueExe = common / "UeEac/Game/Binaries/Win64/Game-Win64-Shipping.exe";
  MIRA(enCarpeta(ueExe.parent_path()).empty(), "the old scan of the executable's folder alone sees nothing in an Unreal layout");
  Verdict v = verdict(ueExe);
  MIRA(!v.allowed && v.anticheat == "EasyAntiCheat" && v.source == "files", "Unreal under steamapps/common: EasyAntiCheat/ above Binaries/Win64 is found from the path alone");
  v = verdict(ueExe, "1111", steam);
  MIRA(!v.allowed && v.anticheat == "EasyAntiCheat", "the same, with the appid and Steam's folder given");
  v = verdict(common / "UeEac/UeEac.exe");
  MIRA(!v.allowed && v.anticheat == "EasyAntiCheat", "the launcher stub at the game's root");

  toca(common / "UeBe/Game/Binaries/Win64/Game-Win64-Shipping.exe"), toca(common / "UeBe/BattlEye/BEService_x64.exe");
  v = verdict(common / "UeBe/Game/Binaries/Win64/Game-Win64-Shipping.exe");
  MIRA(!v.allowed && v.anticheat == "BattlEye", "Unreal: BattlEye/ at the root");
  toca(common / "UeBe2/Game/Binaries/Win64/Game-Win64-Shipping.exe"), toca(common / "UeBe2/Game/Binaries/Win64/BattlEye/BEClient_x64.dll");
  v = verdict(common / "UeBe2/Game/Binaries/Win64/Game-Win64-Shipping.exe");
  MIRA(!v.allowed && v.anticheat == "BattlEye", "Unreal: BattlEye/ next to the executable");

  toca(common / "Clean/bin/x64/Game.exe"), toca(common / "Clean/archive/pc/content/basegame.archive");
  manifest(steam / "steamapps", "2222", "Clean");
  v = verdict(common / "Clean/bin/x64/Game.exe", "2222", steam);
  MIRA(v.allowed && v.anticheat.empty() && v.reason.empty(), "a game without anything: allowed, no reason");
  v = verdict(common / "Clean/bin/x64/Game.exe");
  MIRA(v.allowed, "the same from the path alone: another game's EasyAntiCheat/ in the same steamapps/common does not count");

  /* not from Steam: no steamapps/common in the path */
  const fs::path games = base / "games";
  toca(games / "UeFree/Game/Binaries/Win64/x.exe"), toca(games / "UeFree/EasyAntiCheat/Settings.json");
  v = verdict(games / "UeFree/Game/Binaries/Win64/x.exe");
  MIRA(!v.allowed && v.anticheat == "EasyAntiCheat", "outside Steam: Unreal's root is the folder above the project's");
  toca(games / "Plain/bin/x64/x.exe"), toca(games / "Plain/BattlEye/BEService_x64.exe");
  v = verdict(games / "Plain/bin/x64/x.exe");
  MIRA(!v.allowed && v.anticheat == "BattlEye", "outside Steam: <root>\\bin\\x64, the anticheat at the root");
  toca(games / "Fine/bin/x64/x.exe"), toca(games / "Fine2/Game/Binaries/Win64/x.exe"), toca(games / "Fine2/Engine/Content/x.uasset");
  toca(games / "Neighbour/EasyAntiCheat/Settings.json");
  MIRA(verdict(games / "Fine/bin/x64/x.exe").allowed && verdict(games / "Fine2/Game/Binaries/Win64/x.exe").allowed,
       "outside Steam: a neighbour's EasyAntiCheat/ is not this game's");
  toca(games / "Shallow/Binaries/Win64/x.exe");
  MIRA(verdict(games / "Shallow/Binaries/Win64/x.exe").allowed, "Binaries/ straight under the root: the folder of games above it is only read one level deep");
  toca(games / "Flat/x.exe"), toca(games / "Flat/Tools/AntiCheatHelper.dll");
  v = verdict(games / "Flat/x.exe");
  MIRA(!v.allowed && v.anticheat == "anticheat", "only a name that says so: «anticheat»");
  toca(games / "Müller Spiel/Game/Binaries/Win64/x.exe"), toca(games / "Müller Spiel/EasyAntiCheat/Settings.json");
  v = verdict(games / "Müller Spiel/Game/Binaries/Win64/x.exe");
  MIRA(!v.allowed && v.anticheat == "EasyAntiCheat", "a folder name that is not ASCII");
  MIRA(verdict(fs::path()).allowed && verdict(games / "no-such/x.exe").allowed, "no executable, or one that is nowhere: allowed");

  /* case does not matter in steamapps\Common (Windows) */
  const fs::path odd = base / "Odd" / "SteamApps" / "Common";
  toca(odd / "Ue/Game/Binaries/Win64/x.exe"), toca(odd / "Ue/EasyAntiCheat/Settings.json");
  MIRA(!verdict(odd / "Ue/Game/Binaries/Win64/x.exe").allowed, "SteamApps\\Common in any case");

  /* a second library, found by the appid alone (what the viewer has) */
  const fs::path lib2 = base / "Library2";
  toca(lib2 / "steamapps/common/Second/Binaries/Win64/x.exe"), toca(lib2 / "steamapps/common/Second/EasyAntiCheat/Settings.json");
  manifest(lib2 / "steamapps", "3333", "Second");
  fs::create_directories(steam / "steamapps");
  {
    std::string p = lib2.string();
    std::string doubled;
    for (char c : p) doubled += c == '\\' ? "\\\\" : std::string(1, c);
    std::ofstream(steam / "steamapps/libraryfolders.vdf") << "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"" << doubled << "\"\n\t}\n}\n";
  }
  MIRA(vdfUnescapePath("D:\\\\SteamLibrary\\\\Games") == "D:\\SteamLibrary\\Games", "libraryfolders.vdf doubles the backslashes");
  const std::vector<fs::path> libs = steamLibraries(steam);
  MIRA(libs.size() == 2 && libs[0] == steam && libs[1] == lib2, "Steam's own folder and the one in libraryfolders.vdf");
  MIRA(steamGameFolder(steam, "3333") == lib2 / "steamapps" / "common" / "Second", "an installed game's folder, in the second library");
  MIRA(steamGameFolder(steam, "9999").empty() && steamGameFolder(steam, "").empty() && steamGameFolder(steam, "12x").empty(), "an appid that is not installed or not one");
  v = verdict(fs::path(), "3333", steam);
  MIRA(!v.allowed && v.anticheat == "EasyAntiCheat", "the appid alone is enough: the install folder comes from the manifest");
  manifest(steam / "steamapps", "4444", "..");
  MIRA(steamGameFolder(steam, "4444").empty(), "an installdir with «..» is refused");
  manifest(steam / "steamapps", "4445", "a/b");
  MIRA(steamGameFolder(steam, "4445").empty(), "an installdir with a separator is refused");
  MIRA(steamAppidOfInstallDir(steam / "steamapps", "Clean") == "2222" && steamAppidOfInstallDir(steam / "steamapps", "clean") == "2222" &&
           steamAppidOfInstallDir(steam / "steamapps", "Nothing").empty(),
       "the appid of an install folder, whatever the case");

  /* VAC: Steam's cache, with the appid from SteamAppId or from the install folder */
  fs::create_directories(steam / "appcache");
  std::ofstream(steam / "appcache/appinfo.vdf", std::ios::binary) << appinfo(0x07564429u);
  toca(common / "Vac/bin/x64/Game.exe");
  manifest(steam / "steamapps", "730", "Vac");
  v = verdict(common / "Vac/bin/x64/Game.exe", "730", steam);
  MIRA(!v.allowed && v.anticheat == "VAC" && v.source == "vac", "VAC leaves no files: Steam's cache says it (appid given)");
  v = verdict(common / "Vac/bin/x64/Game.exe", "", steam);
  MIRA(!v.allowed && v.anticheat == "VAC", "VAC, the appid found from the install folder's manifest");
  v = verdict(common / "Clean/bin/x64/Game.exe", "1002", steam);
  MIRA(v.allowed, "a game the cache lists without category 8: allowed");
  v = verdict(common / "Vac/bin/x64/Game.exe", "730");
  MIRA(v.allowed, "without Steam's folder there is no VAC check");
  fs::create_directories(common / "Mix/Tools");
  toca(common / "Mix/Tools/AntiCheatHelper.dll"), toca(common / "Mix/Game.exe");
  manifest(steam / "steamapps", "440", "Mix");
  v = verdict(common / "Mix/Game.exe", "440", steam);
  MIRA(!v.allowed && v.anticheat == "VAC", "a generic name and VAC: VAC is the better answer");
  v = verdict(common / "UeEac/Game/Binaries/Win64/Game-Win64-Shipping.exe", "730", steam);
  MIRA(!v.allowed && v.anticheat == "EasyAntiCheat", "files and VAC: the files' name first");

  /* the catalog */
  const fs::path ids = base / "anticheat-catalog.ids";
  std::ofstream(ids) << "570\n5555\n730\n";
  MIRA(catalogListed(ids, "5555") && !catalogListed(ids, "555") && !catalogListed(ids, "55555") && !catalogListed(ids, "") && !catalogListed(base / "none.ids", "5555"),
       "the catalog's ids: whole numbers only, no file no answer");
  v = verdict(common / "Clean/bin/x64/Game.exe", "5555", steam, ids);
  MIRA(!v.allowed && v.source == "catalog" && v.reason.find("catalog") != std::string::npos, "listed by the catalog and nothing else: refused, with the reason");
  MIRA(verdict(common / "Clean/bin/x64/Game.exe", "5556", steam, ids).allowed, "not in the catalog: allowed");

  /* the lever: SPATIALHUB_DX=0 */
  Query q;
  q.exe = common / "Clean/bin/x64/Game.exe", q.forceCapture = true;
  v = hookAllowed(q);
  MIRA(!v.allowed && v.source == "forced" && v.anticheat.empty(), "SPATIALHUB_DX=0 forces capture even in a game with nothing");

  /* what is scanned, as a list */
  const std::vector<Scan> s = foldersToScan(games / "UeFree/Game/Binaries/Win64/x.exe");
  MIRA(s.size() == 3 && s[0].dir == games / "UeFree/Game" && s[0].levels == 4 && s[2].dir == games / "UeFree" && s[2].levels == 1,
       "Unreal outside Steam: the project's folder, the executable's own and the root one level");
  MIRA(foldersToScan(fs::path()).empty() && foldersToScan(common / "Clean/bin/x64/Game.exe").size() == 1, "nothing for no executable; one folder (the install's) under steamapps/common");
}

int main() {
  using namespace anticheat;
  auto es = [](const char *nombre, const char *cual) {
    const char *a = deNombre(nombre);
    return cual ? (a && std::string(a) == cual) : a == nullptr;
  };
  MIRA(es("EasyAntiCheat", "EasyAntiCheat") && es("easyanticheat_x64.so", "EasyAntiCheat") && es("EasyAntiCheat_EOS_Setup.exe", "EasyAntiCheat") &&
           es("start_protected_game.exe", "EasyAntiCheat"),
       "EasyAntiCheat: su carpeta, su biblioteca, su instalador y su lanzador");
  MIRA(es("BattlEye", "BattlEye") && es("BEService_x64.exe", "BattlEye") && es("BEClient_x64.dll", "BattlEye"), "BattlEye: su carpeta y sus archivos");
  MIRA(es("EAAntiCheat.GameServiceLauncher.exe", "EA AntiCheat") && es("GameGuard.des", "nProtect GameGuard") && es("x3.xem", "XIGNCODE3") &&
           es("PnkBstrA.exe", "PunkBuster") && es("AntiCheatExpert", "Anti-Cheat Expert") && es("mhyprot2.sys", "mhyprot"),
       "los demas conocidos: EA, GameGuard, XIGNCODE3, PunkBuster, ACE, mhyprot");
  MIRA(es("MiJuegoAntiCheat.dll", "anticheat") && es("anti-cheat.cfg", "anticheat"), "un nombre que lo dice sin ser de los conocidos: «anticheat»");
  MIRA(es("Cyberpunk2077.exe", nullptr) && es("bin", nullptr) && es("battle.pak", nullptr) && es("beta.dll", nullptr) && es("gameguide.pdf", nullptr) &&
           es("denuvo.dll", nullptr) && es("steam_api64.dll", nullptr),
       "lo que no lo es: el ejecutable, battle.pak, beta.dll, gameguide.pdf, la proteccion de copia");

  std::error_code ec;
  const fs::path base = fs::temp_directory_path(ec) / ("odysseyvk-prueba-anticheat-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  if (ec || !fs::create_directories(base, ec)) {
    std::printf("no se pudo crear la carpeta temporal\n");
    return 1;
  }
  toca(base / "limpio/bin/x64/Juego.exe"), toca(base / "limpio/archive/pc/content/basegame.archive");
  MIRA(enCarpeta((base / "limpio").string()).empty(), "un juego sin nada: vacio");
  toca(base / "eac/Juego.exe"), toca(base / "eac/EasyAntiCheat/Settings.json");
  MIRA(enCarpeta((base / "eac").string()) == "EasyAntiCheat", "con la carpeta EasyAntiCheat arriba");
  toca(base / "be/Game/Binaries/Win64/BattlEye/BEClient_x64.dll");
  MIRA(enCarpeta((base / "be").string()) == "BattlEye", "BattlEye a cuatro carpetas de hondo, junto al ejecutable");
  toca(base / "hondo/a/b/c/d/e/EasyAntiCheat/x");
  MIRA(enCarpeta((base / "hondo").string()).empty(), "a seis de hondo ya no se mira");
  toca(base / "dos/mi_anticheat.cfg"), toca(base / "dos/z/BattlEye/x");
  MIRA(enCarpeta((base / "dos").string()) == "BattlEye", "con un nombre generico y uno conocido, gana el conocido");
  toca(base / "generico/Tools/AntiCheatHelper.dll");
  MIRA(enCarpeta((base / "generico").string()) == "anticheat", "solo el generico: «anticheat»");
  MIRA(enCarpeta((base / "no-esta").string()).empty() && enCarpeta("").empty(), "una carpeta que no esta, o ninguna: vacio");

  for (uint32_t formato : {0x07564427u, 0x07564428u, 0x07564429u}) {
    const fs::path f = base / ("appinfo-" + std::to_string(formato & 0xff) + ".vdf");
    std::ofstream(f, std::ios::binary) << appinfo(formato);
    bool leida = false;
    const std::set<uint32_t> con = vacDeAppinfo(f.string(), &leida);
    char que[96];
    std::snprintf(que, sizeof que, "appinfo.vdf en el formato 0x%08x: 730 y 440 con VAC, los otros dos no", formato);
    MIRA(leida && con == std::set<uint32_t>({440, 730}), que);
  }
  {
    const std::string entera = appinfo(0x07564429u);
    const fs::path f = base / "cortada.vdf";
    std::ofstream(f, std::ios::binary) << entera.substr(0, entera.size() / 2);
    bool leida = true;
    MIRA(vacDeAppinfo(f.string(), &leida).empty() && !leida, "cortada por la mitad: no se lee y no dice nada");
    std::ofstream(base / "otra.vdf", std::ios::binary) << "esto no es una appinfo de Steam";
    leida = true;
    MIRA(vacDeAppinfo((base / "otra.vdf").string(), &leida).empty() && !leida, "otro archivo cualquiera: no se lee");
    leida = true;
    MIRA(vacDeAppinfo((base / "no-esta.vdf").string(), &leida).empty() && !leida, "sin archivo: no se lee");
  }
  windowsLayouts(base);
  fs::remove_all(base, ec);
  std::printf("%s\n", fallos ? "HAY FALLOS" : "todo bien");
  return fallos ? 1 : 0;
}

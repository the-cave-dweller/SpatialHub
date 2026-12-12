// Build with -std=c++17 -Isrc -ffunction-sections -fdata-sections -Wl,--gc-sections
// and link this file with src/integraciones.cpp and src/util.cpp.
#include "integraciones.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;
static void check(bool ok, const std::string &message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message.c_str());
    std::exit(1);
  }
}

static std::string read(const fs::path &file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

int main() {
  char temp[] = "/tmp/spatialhub-steam-guide-XXXXXX";
  check(mkdtemp(temp), "create test home");
  fs::path home = temp, root = home / "Steam";
  setenv("HOME", temp, 1);
  setenv("XDG_STATE_HOME", (home / "state").c_str(), 1);
  setenv("ODYSSEYVK_STEAM_RAIZ", root.c_str(), 1);
  setenv("ODYSSEYVK_STEAM_ABIERTO", "0", 1);
  unsetenv("ODYSSEYVK_STEAM_LOCALCONFIG");
  const std::string g0 = "\t\"Controller_CheckGuideButton\"\t\t\"0\"\r\n";
  const std::string g1 = "\t\"Controller_CheckGuideButton\"\t\t\"1\"\r\n";
  const std::string c0 = "\t\"SteamController_Enable_Chord\"\t\t\"0\"\r\n";
  const std::string c1 = "\t\"SteamController_Enable_Chord\"\t\t\"1\"\r\n";
  auto vdf = [](const std::string &keys) {
    return "\"UserLocalConfigStore\"\r\n{\r\n\t\"apps\" { \"12\" { \"SteamController_Enable_Chord\" \"7\" } } // keep\r\n" + keys + "}\r\n";
  };
  auto account = [&](const std::string &id, const std::string &data) {
    const fs::path file = root / "userdata" / id / "config/localconfig.vdf";
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << data;
    return file;
  };
  auto select = [](const fs::path &file) { setenv("ODYSSEYVK_STEAM_LOCALCONFIG", file.c_str(), 1); };
  const auto a = account("101", vdf(g0 + c1)), b = account("202", vdf(g0)), c = account("303", vdf(g0 + c0));
  std::string backup, error;
  auto sync = [&](const char *want) {
    const bool ok = integ::syncSteamGuide(want, &backup, &error);
    check(ok, "service sync: " + error);
  };
  // (3.2.24) what the service syncs when serve.conf has no guia_a_steam line: the hub's Guide (chords reserved) while the
  // controller is on, the panel's default; nothing claimed with the controller off; an explicit line always wins
  check(integ::guidePreference(false, "", false, "") == "no", "no lines: the controller is on by default, the hub keeps Guide");
  check(integ::guidePreference(false, "", true, "si") == "no", "controller on, no guia_a_steam: the hub keeps Guide");
  check(integ::guidePreference(false, "", true, "no") == "", "controller off: nothing is claimed");
  check(integ::guidePreference(true, "si", true, "si") == "si", "explicit si gives Guide to Steam");
  check(integ::guidePreference(true, "no", true, "no") == "no", "explicit no keeps it with the hub");
  // (3.2.28) the question the service asks with Steam open, on the text alone: does the file lack what is wanted? Same
  // wanted values as the write below, nothing read or written.
  {
    std::string found;
    check(!integ::steamGuideDiffers(vdf(g0 + c0), "no"), "hub's Guide already reserved: nothing waits");
    check(integ::steamGuideDiffers(vdf(g0 + c1), "no", "", &found) && found.find("SteamController_Enable_Chord \"1\" (wanted \"0\")") != std::string::npos,
          "chords still Steam's (Rodolfo's file on 12 Dec): the reservation waits, and the log says what the file has");
    check(integ::steamGuideDiffers(vdf(g1 + c0), "no"), "Guide focus still Steam's: waits");
    check(integ::steamGuideDiffers(vdf(""), "no", "", &found) && found.find("Controller_CheckGuideButton absent (wanted \"0\")") != std::string::npos &&
          found.find("SteamController_Enable_Chord absent (wanted \"0\")") != std::string::npos,
          "a file without either key (Steam's defaults): the reservation waits");
    check(!integ::steamGuideDiffers(vdf(""), "si"), "a file without either key is already Steam's Guide");
    check(!integ::steamGuideDiffers(vdf(g1), "si") && !integ::steamGuideDiffers(vdf(g1 + c0), "si"),
          "Steam's Guide and nothing reserved: the chord value is the account's own, not ours to change");
    check(integ::steamGuideDiffers(vdf(g0 + c1), "si"), "Guide focus still the hub's: giving it back waits");
    check(integ::steamGuideDiffers(vdf(g1 + c0), "si", "+1") && integ::steamGuideDiffers(vdf(g1 + c0), "si", "-") &&
          !integ::steamGuideDiffers(vdf(g1 + c0), "si", "+0") && !integ::steamGuideDiffers(vdf(g1 + c1), "si", "+1") &&
          !integ::steamGuideDiffers(vdf(g1), "si", "-"),
          "giving Guide back waits until the reserved chords have the saved value (1, 0 or absent)");
    check(!integ::steamGuideDiffers(vdf(g0 + c1), "") && !integ::steamGuideDiffers(vdf(g0), "") && integ::steamGuideDiffers(vdf(g1 + c1), "") &&
          integ::steamGuideDiffers(vdf(""), ""), "controller off: only Guide focus is asked for, the chords are left alone");
    check(!integ::steamGuideDiffers(vdf(g0 + c0), "no", "+1"), "reserved with its record: nothing waits");
    check(!integ::steamGuideDiffers("", "no") && !integ::steamGuideDiffers("not a vdf {", "no") && !integ::steamGuideDiffers("\"Other\" { }", "no") &&
          !integ::steamGuideDiffers("\"UserLocalConfigStore\" { \"SteamController_Enable_Chord\" { } }", "no") &&
          !integ::steamGuideDiffers(vdf(g1 + c1), "si", "garbage"),
          "a file or record the sync could not edit is not a pending change");
    check(integ::steamGuideDiffers("\"UserLocalConfigStore\" { \"untouched\" \"value\" }", "no") &&
          !integ::steamGuideDiffers("\"UserLocalConfigStore\" { \"Controller_CheckGuideButton\" \"0\" \"SteamController_Enable_Chord\" \"0\" }", "no"),
          "compact VDF reads the same");
    // the nested apps key of the fixture is another game's, never the account's
    check(integ::steamGuideDiffers("\"UserLocalConfigStore\" { \"apps\" { \"12\" { \"SteamController_Enable_Chord\" \"0\" } } \"Controller_CheckGuideButton\" \"0\" }", "no"),
          "a chord key inside a game's block does not count");
  }
  const auto legacy = account("100", vdf(g1 + c1));
  select(legacy);
  sync("");
  check(read(legacy) == vdf(g0 + c1) && !fs::exists(home / "state/odysseyvk/steam/guide-chord-100.state"),
        "implicit default still sets Guide focus without claiming this account's chords");
  select(a);
  sync("");
  check(backup.empty() && read(a) == vdf(g0 + c1), "implicit Hub focus leaves Steam chords alone");
  setenv("ODYSSEYVK_STEAM_ABIERTO", "1", 1);
  sync("no");
  check(!integ::guiaASteam(false, &backup, &error) && read(a) == vdf(g0 + c1) &&
        !fs::exists(home / "state/odysseyvk/steam/guide-chord-101.state"), "running Steam defers service and rejects explicit writes");
  // (3.2.28) the same file, read with Steam open: the reservation is seen waiting, and looking writes nothing
  check(!integ::steamGuidePending("no").empty() && integ::steamGuidePending("").empty() && !integ::steamGuidePending("si").empty() &&
        read(a) == vdf(g0 + c1) && !fs::exists(home / "state/odysseyvk/steam/guide-chord-101.state"),
        "running Steam: the pending reservation is reported from the file, nothing is written");
  {
    const auto bare = account("606", vdf(""));
    select(bare);
    check(!integ::steamGuidePending("no").empty() && integ::steamGuidePending("si").empty() && read(bare) == vdf(""),
          "running Steam, a file without either key: the hub's Guide waits, Steam's does not");
    select(home / "missing/localconfig.vdf");
    check(integ::steamGuidePending("no").empty(), "no Steam file: nothing waits");
    select(a);
  }
  setenv("ODYSSEYVK_STEAM_ABIERTO", "0", 1);
  sync("no");
  check(!backup.empty() && read(backup) == vdf(g0 + c1) && read(a) == vdf(g0 + c0), "Guide already zero, only root chords change with backup");
  check(integ::steamGuidePending("no").empty() && !integ::steamGuidePending("si").empty(),
        "after the write nothing waits; giving Guide back would (chords saved as 1)");
  const auto t = fs::last_write_time(a);
  sync("no");
  check(backup.empty() && fs::last_write_time(a) == t, "repeated reservation is a no-op");

  select(b);
  fs::last_write_time(b, t);
  sync("no");
  check(read(b) == vdf(g0 + c0), "add absent chord to the selected account");
  sync("no");  // Cache the timestamp and size of B after its write.
  select(c);
  fs::last_write_time(c, fs::last_write_time(b));
  sync("no");
  check(backup.empty() && read(c) == vdf(g0 + c0) && fs::exists(home / "state/odysseyvk/steam/guide-chord-303.state"),
        "same timestamp and bytes as B: claim C's original zero without rewriting");
  // A client/user changed both settings while this account was reserved.
  std::ofstream(c) << vdf(g1 + c1);
  sync("no");
  check(read(c) == vdf(g0 + c0), "reapply both settings without replacing the saved zero");
  sync("si");
  check(read(c) == vdf(g1 + c0), "restore the original zero");
  select(b);
  std::ofstream(b) << vdf(g1 + c0);
  setenv("ODYSSEYVK_STEAM_ABIERTO", "1", 1);
  sync("si");
  check(read(b) == vdf(g1 + c0), "release also waits for Steam to close");
  setenv("ODYSSEYVK_STEAM_ABIERTO", "0", 1);
  sync("si");
  check(read(b) == vdf(g1) && read(a) == vdf(g0 + c0), "remove a previously absent key even if Guide is already one");
  select(a);
  sync("si");
  check(read(a) == vdf(g1 + c1), "account A gets its own original one");
  std::ofstream(a) << vdf(g1 + c0);
  sync("si");
  check(read(a) == vdf(g1 + c0), "leave subsequent Steam chord changes alone after release");

  // Two independent claimants must keep a single original value and produce valid VDF.
  const std::string compact = "\"UserLocalConfigStore\" { \"untouched\" \"value\" }";
  const auto d = account("404", compact);
  select(d);
  pid_t children[2];
  for (auto &pid : children) {
    pid = fork();
    check(pid >= 0, "fork fixture");
    if (pid == 0) _exit(integ::guiaASteam(false, &backup, &error) ? 0 : 1);
  }
  for (pid_t pid : children) {
    int status = 0;
    check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0, "concurrent reservations");
  }
  check(integ::guiaDeSteam() == 0 && read(d).find("SteamController_Enable_Chord") != std::string::npos, "reserve compact VDF");
  const std::string reserved = read(d);
  std::ofstream(d) << "\"UserLocalConfigStore\" { \"SteamController_Enable_Chord\" { } }";
  const std::string broken = read(d);
  check(!integ::guiaASteam(true, &backup, &error) && read(d) == broken, "invalid chord type leaves file and restoration record untouched");
  std::ofstream(d) << reserved;
  check(integ::guiaASteam(true, &backup, &error) && integ::guiaDeSteam() == 1 &&
        read(d).find("SteamController_Enable_Chord") == std::string::npos && read(d).find("\"untouched\" \"value\"") != std::string::npos,
        "a different process can restore an absent key without touching neighbors");

  // Force the atomic writer to fail before rename, then retry without changing the VDF or preference.
  const auto e = account("505", vdf(g0 + c1));
  select(e);
  const fs::path blockedTemp = e.string() + ".odysseyvk-nuevo";
  fs::create_directory(blockedTemp);
  check(!integ::syncSteamGuide("no", &backup, &error) && read(e) == vdf(g0 + c1) &&
        !fs::exists(home / "state/odysseyvk/steam/guide-chord-505.state"), "failed claim leaves original file and ownership intact");
  fs::remove(blockedTemp);
  sync("no");
  check(read(e) == vdf(g0 + c0), "service retries a failed write");
  sync("si");
  check(read(e) == vdf(g1 + c1), "release after retry restores original chords");
  fs::remove_all(home);
  std::puts("Steam Guide sync passed: explicit ownership, closed Steam, the change seen waiting with Steam open, independent accounts, 1/0/absent restoration, retries and concurrent writers.");
}

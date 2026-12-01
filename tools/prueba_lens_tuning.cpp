/* g++ -std=c++17 -Isrc tools/prueba_lens_tuning.cpp src/util.cpp -o /tmp/p && /tmp/p */
#include <cstdlib>
#include <unistd.h>

#include "lens_tuning.h"

static int bad = 0;
#define OK(c) ((c) ? (void)0 : (void)(bad++, std::printf("WRONG line %d: %s\n", __LINE__, #c)))

int main() {
  namespace fs = std::filesystem;
  const std::string text = "# rampa_x = 1\nfase_temblor = 0\nrampa_x = -0,00124  # v0.74\n rampa_y=0,0006\nfase = 0,059\nfiltro = 10\ncrosstalk_base = 0,1000\nrampa_x_teclas = 0\n\nultima = si";
  std::string out;
  const std::string r = lenstuning::retire(text, &out);
  OK(out == "rampa_x = -0,00124, rampa_y=0,0006, fase = 0,059, crosstalk_base = 0,1000");
  OK(r.find("\n# (1.63: it made up for the lens field's error) rampa_x = -0,00124  # v0.74\n") != std::string::npos);
  OK(r.find("\nfase_temblor = 0\n") != std::string::npos && r.find("\nfiltro = 10\n") != std::string::npos);
  OK(r.find("\nrampa_x_teclas = 0\n\nultima = si") != std::string::npos && r.rfind("# rampa_x = 1\n", 0) == 0);
  std::string none;
  OK(lenstuning::retire(r, &none) == r && none.empty());

  char dir[] = "/tmp/lens-tuning-XXXXXX";
  if (!mkdtemp(dir)) return 2;
  const std::string conf = std::string(dir) + "/serve.conf", mark = std::string(dir) + "/state/lens-field";
  { std::ofstream(conf) << text; }
  std::string err, now;
  OK(!lenstuning::retireOnce(conf, mark, &err).empty() && err.empty());
  readSmallFile(conf, now);
  OK(now == r);
  readSmallFile(conf + ".antes-1.63", now);
  OK(now == text);
  { std::ofstream(conf) << "fase = 0,01\n"; }   /* set again by the user: not touched */
  OK(lenstuning::retireOnce(conf, mark, &err).empty());
  readSmallFile(conf, now);
  OK(now == "fase = 0,01\n");
  fs::remove(mark);
  fs::remove(conf);
  OK(lenstuning::retireOnce(conf, mark, &err).empty() && fs::exists(mark));   /* a new install */

  /* where the mark is kept, in a home of its own: never the real one */
  const fs::path home = fs::path(dir) / "home", now2 = home / ".config/spatialhub" / lenstuning::kMark, before = home / ".local/state/odysseyvk" / lenstuning::kMark;
  const std::string serve = (home / ".config/spatialhub/serve.conf").string();
  ::setenv("HOME", home.c_str(), 1);
  ::unsetenv("XDG_STATE_HOME");
  const auto chosen = [&] { fs::create_directories(fs::path(serve).parent_path()); std::ofstream(serve) << "fase = 0,01\n"; };
  OK(lenstuning::markPath() == now2.string() && !fs::exists(now2));   /* a new home */
  chosen();
  fs::create_directories(before.parent_path());
  { std::ofstream(before) << "# done\n"; }
  OK(lenstuning::retireOnce(serve, lenstuning::markPath(), &err).empty());   /* done in an earlier version */
  readSmallFile(serve, now);
  OK(now == "fase = 0,01\n");
  readSmallFile(now2.string(), now);
  OK(now == "# done\n" && fs::exists(before));   /* both: going back to a version that looks for the old one does not do it again */
  fs::remove_all(home / ".local");   /* uninstalled */
  OK(lenstuning::retireOnce(serve, lenstuning::markPath(), &err).empty());
  readSmallFile(serve, now);
  OK(now == "fase = 0,01\n");   /* and installed again: what the user chose stays */
  if (::geteuid() != 0) {   /* the permissions say nothing to root */
    fs::remove(now2);
    fs::create_directories(before.parent_path());
    { std::ofstream(before) << "# done\n"; }
    fs::permissions(now2.parent_path(), fs::perms(0500));
    OK(lenstuning::markPath() == before.string() && lenstuning::retireOnce(serve, lenstuning::markPath(), &err).empty());   /* cannot be copied: it counts */
    fs::permissions(now2.parent_path(), fs::perms(0700));
    readSmallFile(serve, now);
    OK(now == "fase = 0,01\n");
    fs::permissions(before, fs::perms::none);   /* unreadable: it is there */
    OK(lenstuning::markPath() == now2.string() && fs::exists(now2));
  }
  fs::remove_all(dir);
  std::printf(bad ? "%d wrong\n" : "all right\n", bad);
  return bad != 0;
}

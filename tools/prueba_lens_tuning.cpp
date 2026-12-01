/* g++ -std=c++17 -Isrc tools/prueba_lens_tuning.cpp src/util.cpp -o /tmp/p && /tmp/p */
#include <cstdlib>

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
  fs::remove_all(dir);
  std::printf(bad ? "%d wrong\n" : "all right\n", bad);
  return bad != 0;
}

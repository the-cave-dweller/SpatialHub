/* Where the calibration is looked for and what happens without it: each installation's own comes first, then the default one
   (calib.cpp). Everything in a made-up home, with made-up numbers.
   g++ -std=c++17 -Isrc tools/prueba_calib.cpp src/calib.cpp src/util.cpp src/idioma.cpp -o /tmp/p && /tmp/p */
#include "calib.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;

static int bad = 0;
#define OK(c) ((c) ? (void)0 : (void)(bad++, std::printf("WRONG line %d: %s\n", __LINE__, #c)))

/* a blob with the header the board gives, and `first` as its first number */
static void blob(const fs::path &p, uint32_t size, double first, uint32_t version = 1) {
  std::vector<char> b(256, 0);
  std::memcpy(&b[0], &size, 4);
  std::memcpy(&b[4], &version, 4);
  for (size_t o = 8; o + 8 <= size; o += 8) std::memcpy(&b[o], &first, 8);
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary).write(b.data(), (std::streamsize)b.size());
}
static void pair(const fs::path &dir, double first) {
  blob(dir / "SR+CALCAM.bin", 248, first);
  blob(dir / "SR+CALET.bin", 56, first);
}

int main() {
  char tmpl[] = "/tmp/prueba-calib-XXXXXX";
  if (!mkdtemp(tmpl)) return 2;
  const fs::path base = tmpl, home = base / "home", own = home / ".config/spatialhub/calib";
  fs::create_directories(home);
  ::setenv("HOME", home.c_str(), 1);
  const fs::path dflt = base / "default";
  ::setenv("ODYSSEYVK_DEFAULT_CALIB", dflt.c_str(), 1);   /* empty until the end */
  CameraCalibration cam;
  TrackerTransform tr;
  std::string err;

  /* nothing: false, with the order that gets it in the notice */
  OK(ownCalibDir() == own.string());
  OK(!loadFactoryCalib({}, &cam, &tr, &err) && err.find("spatialhub ctl calib") != std::string::npos);
  OK(!cam.valid && !tr.valid && cameraCalibDir().empty());

  /* what is in the current folder or next to it is nobody's */
  const fs::path clone = base / "clone";
  for (const char *d : {"calib", "build/calib", "."}) pair(clone / d, 7.0);
  fs::create_directories(clone / "build");
  fs::current_path(clone / "build");
  OK(!loadFactoryCalib({}, &cam, &tr, &err));
  fs::current_path(clone);
  OK(!loadFactoryCalib({}, &cam, &tr, &err));

  /* unless it is asked for */
  OK(loadFactoryCalib((clone / "calib").string(), &cam, &tr, &err) && err.empty() && cam.leftIntrinsics[0] == 7.0);
  OK(cameraCalibDir((clone / "calib").string()) == (clone / "calib").string());

  /* where `ctl calib` left them from the home folder */
  pair(home / "calib", 3.0);
  OK(loadFactoryCalib({}, &cam, &tr, &err) && cam.leftIntrinsics[0] == 3.0 && tr.translationCentimetres[0] == 3.0);

  /* half in one folder and half in another are not mixed: the folder with the two rules */
  blob(own / "SR+CALCAM.bin", 248, 5.0);
  OK(loadFactoryCalib({}, &cam, &tr, &err) && cam.leftIntrinsics[0] == 3.0 && cameraCalibDir() == (home / "calib").string());
  fs::remove(home / "calib/SR+CALCAM.bin");
  OK(!loadFactoryCalib({}, &cam, &tr, &err) && !cam.valid && !tr.valid && !err.empty());

  /* a folder that is asked for and has nothing leaves the installation's own */
  blob(own / "SR+CALET.bin", 56, 5.0);
  OK(loadFactoryCalib((base / "nothing").string(), &cam, &tr, &err) && cam.leftIntrinsics[0] == 5.0 && err.empty());
  OK(cameraCalibDir() == own.string());

  /* a file cut short, of another size or of another version */
  fs::resize_file(own / "SR+CALCAM.bin", 100);
  OK(!loadFactoryCalib({}, &cam, &tr, &err));
  blob(own / "SR+CALCAM.bin", 248, 5.0, 2);
  OK(!loadFactoryCalib({}, &cam, &tr, &err));
  blob(own / "SR+CALCAM.bin", 248, 5.0);
  OK(loadFactoryCalib({}, &cam, &tr, &err));

  /* whose it is: the chip.bin `ctl calib` leaves next to it, against the board that is connected */
  const std::vector<uint8_t> mine{'0', '1', 'A', 'B'}, other{'F', 'F', '0', '0'};
  OK(calibOfThisBoard(own.string(), mine) == -1);
  std::ofstream(own / "chip.bin") << "01AB";
  OK(calibOfThisBoard(own.string(), {}) == -1 && calibOfThisBoard(own.string(), mine) == 1);
  OK(calibOfThisBoard(own.string(), other) == 0);

  /* the default one, for whoever has none: the two of them, never half of it with half of one's own */
  blob(own / "SR+CALCAM.bin", 248, 5.0);
  blob(own / "SR+CALET.bin", 56, 5.0);
  pair(dflt, 9.0);
  OK(loadFactoryCalib({}, &cam, &tr, &err) && cam.leftIntrinsics[0] == 5.0 && !isDefaultCalib(cameraCalibDir()));
  fs::remove(own / "SR+CALET.bin");
  OK(loadFactoryCalib({}, &cam, &tr, &err) && cam.leftIntrinsics[0] == 9.0 && tr.translationCentimetres[0] == 9.0 && err.empty());
  OK(cameraCalibDir() == dflt.string() && isDefaultCalib(cameraCalibDir()) && calibOfThisBoard(dflt.string(), mine) == -1);
  OK(calibDirs("/x").front() == "/x" && calibDirs().front() == own.string() && calibDirs().back() == dflt.string());
  ::unsetenv("ODYSSEYVK_DEFAULT_CALIB");
  for (const std::string &d : defaultCalibDirs()) OK(d[0] == '/');   /* never the current folder */

  fs::current_path("/");
  fs::remove_all(base);
  std::printf(bad ? "%d wrong\n" : "all right\n", bad);
  return bad != 0;
}

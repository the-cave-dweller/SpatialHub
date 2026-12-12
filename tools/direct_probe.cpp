/* direct_probe.cpp — (3.2.34) a reader of the direct frames for the bench: stands in for the viewer (src/direct_frames.h) next
   to a game or vkcube that runs with the layer armed (SPATIALHUB_DIRECT_FRAMES=1), and says what arrives.

     direct_probe PID [--seconds N] [--refresh HZ] [--stop-asking-after S] [--ppm FILE] [--quiet]

   Each second: frames taken, what the game presented, torn copies, the frames' age when taken and the time of the copy out of
   the region. At the end a line `RESULT …` for scripts. --stop-asking-after stops asking after S seconds (the game must go back
   to its window); --ppm writes the last whole frame as a picture.

   Build: c++ -O2 -std=c++17 tools/direct_probe.cpp -o direct_probe -lrt */
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/direct_frames.h"

int main(int argc, char **argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: direct_probe PID [--seconds N] [--refresh HZ] [--stop-asking-after S] [--ppm FILE] [--quiet]\n");
    return 2;
  }
  const long pid = std::atol(argv[1]);
  double seconds = 5.0, refresh = 60.0, stopAfter = -1.0;
  std::string ppm;
  bool quiet = false;
  for (int i = 2; i < argc; i++) {
    const std::string a = argv[i];
    if (a == "--seconds" && i + 1 < argc) seconds = std::atof(argv[++i]);
    else if (a == "--refresh" && i + 1 < argc) refresh = std::atof(argv[++i]);
    else if (a == "--stop-asking-after" && i + 1 < argc) stopAfter = std::atof(argv[++i]);
    else if (a == "--ppm" && i + 1 < argc) ppm = argv[++i];
    else if (a == "--quiet") quiet = true;
  }
  directframes::Reader rd;
  const uint64_t t0 = directframes::nowNs();
  auto since = [&](uint64_t t) { return (double)(t - t0) / 1e9; };
  while (!rd.open(pid)) {
    if (since(directframes::nowNs()) > 10.0) {
      std::printf("RESULT no-region pid=%ld\n", pid);
      return 1;
    }
    usleep(20000);
  }
  std::vector<uint8_t> px;
  ShDirectFrame last{};
  bool have = false;
  uint64_t taken0 = 0, presents0 = rd.presents(), tick = directframes::nowNs(), copyNs = 0, ageNs = 0, firstOn = 0, lastOn = 0;
  uint64_t sum = 0;
  bool wasOn = false, backToWindow = false;
  for (;;) {
    const uint64_t now = directframes::nowNs();
    const double t = since(now);
    if (t >= seconds) break;
    const bool ask = stopAfter < 0.0 || t < stopAfter;
    if (!rd.open(pid)) break;   /* the game is gone */
    rd.beat(ask, refresh);
    if (rd.on()) {
      if (!firstOn) firstOn = now;
      lastOn = now;
      wasOn = true;
    } else if (wasOn && !ask) {
      backToWindow = true;
    }
    ShDirectFrame f{};
    if (rd.latest(&f)) {
      const uint64_t c0 = directframes::nowNs();
      px.resize((size_t)f.stride * f.height);
      std::memcpy(px.data(), f.pixels, px.size());
      const uint64_t c1 = directframes::nowNs();
      if (rd.done(f)) {
        copyNs += c1 - c0, ageNs += c0 > f.presentNs ? c0 - f.presentNs : 0;
        for (size_t k = 0; k < px.size(); k += 4099) sum += px[k];
        last = f, have = true;
      }
    } else {
      usleep(300);
    }
    if (now - tick >= 1000000000ull) {
      const uint64_t n = rd.taken() - taken0, p = rd.presents() - presents0;
      if (!quiet)
        std::printf("%5.1f s  %s  %ux%u %s mode %d  taken %llu/s  presented %llu/s  torn %llu  age %.2f ms  copy out %.2f ms  waits %llu\n", t,
                    rd.on() ? "direct" : "window", rd.width(), rd.height(), directframes::surfaceText(rd.surface()), rd.presentMode(), (unsigned long long)n,
                    (unsigned long long)p, (unsigned long long)rd.torn(), n ? (double)ageNs / n / 1e6 : 0.0, n ? (double)copyNs / n / 1e6 : 0.0,
                    (unsigned long long)rd.waits());
      std::fflush(stdout);
      taken0 = rd.taken(), presents0 = rd.presents(), tick = now, copyNs = 0, ageNs = 0;
    }
  }
  if (have && !ppm.empty()) {
    if (FILE *o = std::fopen(ppm.c_str(), "wb")) {
      std::fprintf(o, "P6\n%u %u\n255\n", last.width, last.height);
      std::vector<uint8_t> row((size_t)last.width * 3);
      const int r = last.format == SH_DIRECT_BGRA8 ? 2 : 0, b = 2 - r;
      for (uint32_t y = 0; y < last.height; y++) {
        const uint8_t *s = px.data() + (size_t)y * last.stride;
        for (uint32_t x = 0; x < last.width; x++) row[x * 3] = s[x * 4 + r], row[x * 3 + 1] = s[x * 4 + 1], row[x * 3 + 2] = s[x * 4 + b];
        std::fwrite(row.data(), 1, row.size(), o);
      }
      std::fclose(o);
    }
  }
  /* (3.2.38) what is in the last frame, for a test to tell a picture from a blank or a scrambled one: its top-left pixel as
     red, green, blue, and how far apart the darkest and the brightest of some four thousand sampled pixels are */
  int corner[3] = {0, 0, 0}, spread = 0;
  if (have && !px.empty()) {
    const int r = last.format == SH_DIRECT_BGRA8 ? 2 : 0, b = 2 - r;
    corner[0] = px[(size_t)r], corner[1] = px[1], corner[2] = px[(size_t)b];
    int lo = 255, hi = 0;
    const uint32_t stepY = last.height / 64 + 1, stepX = last.width / 64 + 1;
    for (uint32_t y = 0; y < last.height; y += stepY)
      for (uint32_t x = 0; x < last.width; x += stepX) {
        const uint8_t *q = px.data() + (size_t)y * last.stride + (size_t)x * 4;
        const int l = (q[0] + q[1] + q[2]) / 3;
        lo = l < lo ? l : lo, hi = l > hi ? l : hi;
      }
    spread = hi - lo;
  }
  const double onFor = firstOn ? (double)(lastOn - firstOn) / 1e9 : 0.0;
  std::printf("RESULT taken=%llu torn=%llu skipped=%llu presents=%llu waits=%llu switches=%llu on_after=%.2f on_for=%.2f fps=%.1f size=%ux%u surface=%s "
              "state=%s reason=\"%s\" back_to_window=%d corner=%d,%d,%d spread=%d sum=%llu\n",
              (unsigned long long)rd.taken(), (unsigned long long)rd.torn(), (unsigned long long)rd.skipped(), (unsigned long long)rd.presents(),
              (unsigned long long)rd.waits(), (unsigned long long)rd.switches(), firstOn ? since(firstOn) : -1.0, onFor, onFor > 0.2 ? (double)rd.taken() / onFor : 0.0,
              have ? last.width : 0, have ? last.height : 0, directframes::surfaceText(rd.surface()), rd.on() ? "direct" : "window",
              directframes::reasonText(rd.reason()), backToWindow ? 1 : 0, corner[0], corner[1], corner[2], spread, (unsigned long long)sum);
  return rd.taken() > 0 ? 0 : 1;
}

/* motion_listen.cpp — (3.1.4) what the layer sends Weft as the game's motion vectors (capa/motion_share.h), without the viewer:
   it says it reads (so the layer starts copying), and prints each field that arrives whole for SECONDS seconds: its game
   frame, size, source format and where the layer took it from, and the median vector. With a game running with
   ODYSSEYVK=1 and DLSS, or with a test that stands in for one.
     g++ -std=c++17 -O1 -Isrc tools/motion_listen.cpp -o /tmp/motion_listen && /tmp/motion_listen [SECONDS]
   SPATIALHUB_MOTION_SHM names another region (the layer reads the same variable). */
#include "game_motion.h"

#include <chrono>
#include <thread>

int main(int argc, char **argv) {
  const double seconds = argc > 1 ? std::atof(argv[1]) : 5.0;
  gamemotion::Reader reader;
  const auto start = std::chrono::steady_clock::now();
  auto clock = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
  uint64_t last = 0;
  long fields = 0, steps1 = 0, gaps = 0;
  float steps = 0.0f;
  while (clock() < seconds) {
    const double t = clock();
    reader.poll(t, true);
    if (reader.seen() != last) {
      const gamemotion::Field *f = reader.take(t, 1.0 / 30.0, &steps);
      last = reader.seen();
      if (f) {
        fields++;
        steps1 += steps == 1.0f, gaps += steps > 1.0f;
        std::vector<float> xs, ys;
        for (size_t i = 0; i + 1 < f->xy.size(); i += 2) xs.push_back(f->xy[i]), ys.push_back(f->xy[i + 1]);
        std::nth_element(xs.begin(), xs.begin() + (long)xs.size() / 2, xs.end());
        std::nth_element(ys.begin(), ys.begin() + (long)ys.size() / 2, ys.end());
        if (fields <= 5 || fields % 50 == 0)
          std::printf("field %llu · game frame %llu · %ux%u from %ux%u (VkFormat %u, %s) · %.0f game frames since the last · median vector %.4f %.4f\n",
                      (unsigned long long)f->seq, (unsigned long long)f->presents, f->w, f->h, f->renderW, f->renderH, f->format,
                      f->flags == SH_MOTION_FROM_NEURAL ? "the neural hook's" : f->flags == SH_MOTION_FROM_LAUNCH ? "the launch's" : "?", steps, xs[xs.size() / 2],
                      ys[ys.size() / 2]);
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  std::printf("%s · %ld fields one game frame apart, %ld after a gap\n", reader.opened() ? "the layer's region was found" : "NO region from the layer", steps1, gaps);
  return fields > 0 ? 0 : 1;
}

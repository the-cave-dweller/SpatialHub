/* weft_record: records a window's frames, as KWin gives them to the viewer, to raw RGBA files for `weft_test replay` (and `clip`).
   Usage: weft_record UUID OUTDIR SECONDS [SHRINK]
   Every frame whose pixels differ from the last one is kept as OUTDIR/NNN.rgba (RGBA, shrunk SHRINK times on each axis with a
   box filter, 2 by default), with its arrival time in OUTDIR/times.txt. A frame equal to the last one (the compositor sent it
   again, the game did not draw) is not kept: the clip is the game's own frames, one after another.
   Built on request: `ninja -C build weft_record`. The window id is `ventana` in ~/.local/state/odysseyvk/hub while a game runs.
   Local tests only: the clips (about 8 MB a frame at 1920x1080) stay out of the repository. */
#include "capture.h"

#include <poll.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {
struct Shot {
  std::vector<uint8_t> rgba;
  double at = 0.0;
};

std::mutex lock;
std::condition_variable wake;
std::deque<Shot> queue;
std::atomic<bool> done{false};
int outW = 0, outH = 0;
}  // namespace

int main(int argc, char **argv) {
  if (argc < 4) {
    std::fprintf(stderr, "usage: weft_record UUID OUTDIR SECONDS [SHRINK]\n");
    return 2;
  }
  const std::string uuid = argv[1], dir = argv[2];
  const double seconds = std::atof(argv[3]);
  const int shrink = argc > 4 ? std::max(1, std::atoi(argv[4])) : 2;
  const auto start = std::chrono::steady_clock::now();
  std::vector<uint8_t> last;
  uint64_t seen = 0, kept = 0, same = 0, sequence = 0;

  WindowCapture capture;
  /* the frames in normal memory, read after each arrival (the bounded consumer only takes BGRA, and a game's window is BGRx) */
  capture.soloMemoria(true);
  const auto take = [&](const uint8_t *px, int w, int h, int stride, uint32_t fourcc) {
    if (!px || w <= 0 || h <= 0) return;
    seen++;
    const int ow = w / shrink, oh = h / shrink;
    /* XR24/AR24 (B, G, R in memory) to R, G, B; anything else as it comes */
    const bool bgr = fourcc == 0x34325258 || fourcc == 0x34325241;
    Shot shot;
    shot.at = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    shot.rgba.resize((size_t)ow * oh * 4);
    const float norm = 1.0f / (float)(shrink * shrink);
    for (int y = 0; y < oh; y++)
      for (int x = 0; x < ow; x++) {
        unsigned sum[3] = {0, 0, 0};
        for (int j = 0; j < shrink; j++) {
          const uint8_t *row = px + (size_t)(y * shrink + j) * stride + (size_t)x * shrink * 4;
          for (int i = 0; i < shrink; i++)
            for (int c = 0; c < 3; c++) sum[c] += row[i * 4 + c];
        }
        uint8_t *o = &shot.rgba[((size_t)y * ow + x) * 4];
        o[0] = (uint8_t)(sum[bgr ? 2 : 0] * norm + 0.5f), o[1] = (uint8_t)(sum[1] * norm + 0.5f), o[2] = (uint8_t)(sum[bgr ? 0 : 2] * norm + 0.5f), o[3] = 255;
      }
    if (shot.rgba == last) {
      same++;
      return;
    }
    last = shot.rgba;
    std::lock_guard<std::mutex> g(lock);
    outW = ow, outH = oh;
    queue.push_back(std::move(shot));
    wake.notify_one();
  };

  std::thread writer([&] {
    FILE *times = std::fopen((dir + "/times.txt").c_str(), "w");
    for (;;) {
      std::unique_lock<std::mutex> g(lock);
      wake.wait(g, [] { return !queue.empty() || done.load(); });
      if (queue.empty()) break;
      Shot shot = std::move(queue.front());
      queue.pop_front();
      g.unlock();
      kept++;
      char name[600];
      std::snprintf(name, sizeof name, "%s/%03llu.rgba", dir.c_str(), (unsigned long long)kept);
      if (FILE *f = std::fopen(name, "wb")) {
        std::fwrite(shot.rgba.data(), 1, shot.rgba.size(), f);
        std::fclose(f);
      }
      if (times) std::fprintf(times, "%llu %.6f\n", (unsigned long long)kept, shot.at);
    }
    if (times) std::fclose(times);
  });

  std::string err;
  if (!capture.start(uuid, &err)) {
    std::fprintf(stderr, "weft_record: %s\n", err.c_str());
    done = true, wake.notify_all(), writer.join();
    return 1;
  }
  while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < seconds) {
    pollfd p{capture.fd(), POLLIN, 0};
    ::poll(&p, 1, 20);
    capture.pump();
    if (!capture.running()) break;
    const uint64_t now = capture.currentFrameCount();
    if (now != sequence) sequence = now, capture.conCuadro(take);
  }
  std::printf("weft_record: %s\n", capture.describe().c_str());
  capture.stop();
  done = true;
  wake.notify_all();
  writer.join();
  std::printf("weft_record: %llu frames arrived, %llu repeated, %llu kept at %dx%d in %s\n", (unsigned long long)seen, (unsigned long long)same,
              (unsigned long long)kept, outW, outH, dir.c_str());
  return 0;
}
